export module xlings.process;

import std;
import mcpplibs.os;
import xlings.types;
export import xlings.process.env;
import xlings.process.win32;

namespace hxlings::process_detail {

namespace os = mcpplibs::os;

bool SpawnDetachedPosixProcess(
    const std::filesystem::path& program,
    const std::vector<std::string>& args,
    bool sanitize_env,
    bool clear_appimage_env
) {
    os::process::spawn_options opts;
    opts.program = program;
    opts.args = args;
    opts.in = os::process::stdio::null;
    opts.out = os::process::stdio::null;
    opts.err = os::process::stdio::null;
    opts.own_unit = false;
    opts.bound_lifetime = false;
    if (sanitize_env) {
        opts.env = BuildSanitizedEnvOverrides();
    }
    if (clear_appimage_env) {
        for (const char* var_name : {"APPIMAGE", "APPDIR", "ARGV0", "OWD"}) {
            opts.env.emplace_back(var_name, std::nullopt);
        }
    }
    auto spawned = os::process::process::spawn(opts);
    if (!spawned) return false;
    spawned->detach();
    return true;
}

} // namespace hxlings::process_detail

export namespace hxlings {

ProcessResult RunProcessStreaming(
    const std::vector<std::string>& args,
    std::function<void(const std::string&)> on_line = {},
    std::shared_ptr<ActiveProcessControl> control = nullptr,
    const std::vector<std::pair<std::string, std::optional<std::string>>>& extra_env = {}
) {
    namespace os = mcpplibs::os;

    ProcessResult result;
    if (args.empty()) {
        result.error_message = "empty command arguments";
        return result;
    }
    if (control && control->cancel_requested.load(std::memory_order_acquire)) {
        result.cancelled = true;
        result.error_message = "Operation cancelled";
        return result;
    }

    if constexpr (os::is_windows) {
        return process_detail::RunWindowsProcessStreamingImpl<os::is_windows>(
            args,
            std::move(on_line),
            std::move(control),
            extra_env
        );
    }

    os::process::spawn_options opts;
    opts.program = os::fs::from_utf8(args[0]);
    opts.args.assign(args.begin() + 1, args.end());
    opts.in = os::process::stdio::null;
    opts.out = os::process::stdio::pipe;
    opts.err = os::process::stdio::output;
    opts.own_unit = true;
    opts.bound_lifetime = true;
    const std::filesystem::path program_dir = process_detail::ExtractExecutableParentDir(args[0]);
    opts.env = process_detail::BuildSanitizedEnvOverrides(program_dir);
    for (const auto& kv : extra_env) {
        opts.env.push_back(kv);
    }

    auto spawned = os::process::process::spawn(opts);
    if (!spawned) {
        result.error_message = "spawn failed for '" + args[0] + "': " + spawned.error().message();
        return result;
    }

    os::process::process proc = std::move(*spawned);
    if (control) {
        control->pid.store(static_cast<std::int64_t>(proc.id()), std::memory_order_release);
    }
    process_detail::PidResetGuard pid_guard{control};

    std::string pending;
    bool term_sent = false;
    bool kill_sent = false;
    std::chrono::steady_clock::time_point cancel_time;

    auto emit_chunk = [&](std::string_view chunk) {
        result.raw_output.append(chunk);
        pending.append(chunk);
        std::size_t nl = std::string::npos;
        while ((nl = pending.find('\n')) != std::string::npos) {
            std::string line = pending.substr(0, nl);
            pending.erase(0, nl + 1);
            if (!line.empty() && line.back() == '\r') line.pop_back();
            if (on_line) on_line(line);
        }
    };

    auto check_cancel = [&]() {
        if (!control || !control->cancel_requested.load(std::memory_order_acquire)) return;
        result.cancelled = true;
        if (!term_sent) {
            term_sent = true;
            cancel_time = std::chrono::steady_clock::now();
            proc.terminate();
        } else if (!kill_sent &&
                   std::chrono::steady_clock::now() - cancel_time > std::chrono::milliseconds(1500)) {
            kill_sent = true;
            proc.kill();
            proc.end_unit();
        }
    };

    check_cancel();

    while (true) {
        check_cancel();
        auto chunk = proc.read_output_for(std::chrono::milliseconds(100));
        if (!chunk) {
            break;
        }
        if (!chunk->has_value()) {
            auto st = proc.try_wait();
            if (st && st->has_value()) {
                auto tail = proc.read_output_for(std::chrono::milliseconds(20));
                if (tail && tail->has_value() && !(*tail)->empty()) {
                    emit_chunk(**tail);
                    continue;
                }
                break;
            }
            continue;
        }
        if ((*chunk)->empty()) {
            break;
        }
        emit_chunk(**chunk);
    }

    if (!pending.empty()) {
        if (pending.back() == '\r') pending.pop_back();
        if (!pending.empty() && on_line) on_line(pending);
    }

    while (true) {
        check_cancel();
        if (result.cancelled && !kill_sent &&
            std::chrono::steady_clock::now() - cancel_time > std::chrono::milliseconds(500)) {
            kill_sent = true;
            proc.kill();
            proc.end_unit();
        }
        auto waited = proc.wait_for(std::chrono::milliseconds(100));
        if (!waited) {
            if (result.error_message.empty()) {
                result.error_message = waited.error().message();
            }
            break;
        }
        if (waited->has_value()) {
            result.exit_code = (*waited)->shell_code();
            break;
        }
    }

    if (result.cancelled && result.error_message.empty()) {
        result.error_message = "Operation cancelled";
    }
    return result;
}

std::string NormalizeBrowserUrl(std::string_view raw_url) {
    std::size_t start = 0;
    while (start < raw_url.size() &&
           (raw_url[start] == ' ' || raw_url[start] == '\t' || raw_url[start] == '\r' || raw_url[start] == '\n')) {
        ++start;
    }
    std::size_t end = raw_url.size();
    while (end > start &&
           (raw_url[end - 1] == ' ' || raw_url[end - 1] == '\t' || raw_url[end - 1] == '\r' || raw_url[end - 1] == '\n')) {
        --end;
    }
    const std::string_view sv = raw_url.substr(start, end - start);
    if (sv.empty()) return {};

    auto ascii_lower = [](char ch) -> char {
        return (ch >= 'A' && ch <= 'Z') ? static_cast<char>(ch - 'A' + 'a') : ch;
    };
    auto starts_with_ci = [&](std::string_view prefix) -> bool {
        if (sv.size() < prefix.size()) return false;
        for (std::size_t i = 0; i < prefix.size(); ++i) {
            if (ascii_lower(sv[i]) != prefix[i]) return false;
        }
        return true;
    };

    std::string scheme;
    std::size_t rest_pos = 0;
    if (starts_with_ci("https://")) {
        scheme = "https://";
        rest_pos = 8;
    } else if (starts_with_ci("http://")) {
        scheme = "http://";
        rest_pos = 7;
    } else {
        return {};
    }

    const std::string_view rest = sv.substr(rest_pos);
    if (rest.empty()) return {};
    if (rest[0] == '/' || rest[0] == '?' || rest[0] == '#') return {};
    for (const unsigned char ch : sv) {
        if (ch <= 0x20u || ch == 0x7Fu || ch == '"' || ch == '\'' || ch == '<' || ch == '>') {
            return {};
        }
    }
    return scheme + std::string(rest);
}

bool IsSafeExternalUrl(std::string_view raw_url) {
    return !NormalizeBrowserUrl(raw_url).empty();
}

bool OpenExternalUrl(std::string_view raw_url) {
    const std::string url = NormalizeBrowserUrl(raw_url);
    if (url.empty()) return false;

    namespace os = mcpplibs::os;
    if constexpr (os::is_windows) {
        return process_detail::ShellExecuteOpenWindowsImpl<os::is_windows>(url);
    } else if constexpr (os::is_macos) {
        return process_detail::SpawnDetachedPosixProcess(os::fs::from_utf8("/usr/bin/open"), {url}, false, false);
    } else {
        return process_detail::SpawnDetachedPosixProcess(os::fs::from_utf8("xdg-open"), {url}, true, false);
    }
}

bool OpenLocalPath(const std::filesystem::path& path) {
    if (path.empty()) return false;
    namespace os = mcpplibs::os;
    const std::string path_utf8 = os::fs::utf8(path);
    if (path_utf8.empty()) return false;

    if constexpr (os::is_windows) {
        return process_detail::ShellExecuteOpenWindowsImpl<os::is_windows>(path_utf8);
    } else if constexpr (os::is_macos) {
        return process_detail::SpawnDetachedPosixProcess(os::fs::from_utf8("/usr/bin/open"), {path_utf8}, false, false);
    } else {
        return process_detail::SpawnDetachedPosixProcess(os::fs::from_utf8("xdg-open"), {path_utf8}, true, false);
    }
}

bool LaunchDetachedExecutable(
    const std::filesystem::path& exe_path,
    const std::vector<std::string>& args = {}
) {
    if (exe_path.empty()) return false;
    namespace os = mcpplibs::os;
    if constexpr (os::is_windows) {
        os::process::spawn_options opts;
        opts.program = exe_path;
        opts.args = args;
        opts.in = os::process::stdio::null;
        opts.out = os::process::stdio::null;
        opts.err = os::process::stdio::null;
        opts.own_unit = false;
        opts.bound_lifetime = false;
        auto spawned = os::process::process::spawn(opts);
        if (!spawned) return false;
        spawned->detach();
        return true;
    } else {
        return process_detail::SpawnDetachedPosixProcess(exe_path, args, os::is_linux, os::is_linux);
    }
}

std::string FormatCliCommandLine(const std::vector<std::string>& cmd) {
    if (cmd.empty()) return {};
    const std::filesystem::path exe = mcpplibs::os::fs::from_utf8(cmd[0]);
    std::string out = mcpplibs::os::fs::utf8(exe.filename());
    if (out.empty()) out = cmd[0];

    for (std::size_t i = 1; i < cmd.size(); ++i) {
        out.push_back(' ');
        const std::string& arg = cmd[i];
        if (arg.empty()) {
            out += "\"\"";
            continue;
        }
        bool needs_quote = false;
        for (const char ch : arg) {
            if (ch == ' ' || ch == '\t' || ch == '\n' || ch == '\r' || ch == '"' || ch == '\'') {
                needs_quote = true;
                break;
            }
        }
        if (!needs_quote) {
            out += arg;
            continue;
        }
        out.push_back('"');
        for (const char ch : arg) {
            if (ch == '\\' || ch == '"') out.push_back('\\');
            out.push_back(ch);
        }
        out.push_back('"');
    }
    return out;
}

std::filesystem::path ResolveXlingsLogsDir(std::string_view xlings_home = {}) {
    namespace os = mcpplibs::os;
    if (!xlings_home.empty()) {
        return os::fs::from_utf8(xlings_home) / "logs";
    }
    if (const auto val = os::env::get("XLINGS_HOME");
        val.has_value() && !val->empty() && !process_detail::ContainsMcppRegistry(*val)) {
        return os::fs::from_utf8(*val) / "logs";
    }
    if (const auto home = os::dirs::home(); home.has_value() && !home->empty()) {
        return *home / ".xlings" / "logs";
    }
    return {};
}

std::vector<XlingsLogFileEntry> ListXlingsLogFiles(
    const std::filesystem::path& logs_dir,
    std::size_t max_files = 40
) {
    namespace os = mcpplibs::os;
    std::vector<XlingsLogFileEntry> files;
    if (logs_dir.empty()) return files;

    std::error_code ec;
    if (!std::filesystem::is_directory(logs_dir, ec)) return files;

    auto is_supported_log_ext = [](const std::filesystem::path& path) {
        std::string ext = os::fs::utf8(path.extension());
        for (char& ch : ext) {
            if (ch >= 'A' && ch <= 'Z') ch = static_cast<char>(ch - 'A' + 'a');
        }
        return ext == ".log" || ext == ".ndjson" || ext == ".jsonl" || ext == ".txt" || ext == ".json";
    };

    const auto now_sys = std::chrono::system_clock::now();
    const auto now_file = std::filesystem::file_time_type::clock::now();

    for (auto it = std::filesystem::recursive_directory_iterator(
             logs_dir, std::filesystem::directory_options::skip_permission_denied, ec);
         !ec && it != std::filesystem::recursive_directory_iterator();
         it.increment(ec)) {
        if (it.depth() >= 3) {
            it.disable_recursion_pending();
        }
        std::error_code entry_ec;
        if (it->is_symlink(entry_ec) || !it->is_regular_file(entry_ec)) continue;
        const std::filesystem::path& path = it->path();
        if (!is_supported_log_ext(path)) continue;

        XlingsLogFileEntry entry;
        entry.name = os::fs::utf8(path.filename());
        std::error_code rel_ec;
        const std::filesystem::path rel = std::filesystem::relative(path, logs_dir, rel_ec);
        entry.relative_path = rel_ec ? entry.name : rel.generic_string();
        entry.full_path = os::fs::utf8(path);

        const auto fsize = std::filesystem::file_size(path, entry_ec);
        if (!entry_ec) entry.size_bytes = static_cast<std::uint64_t>(fsize);

        const auto ftime = std::filesystem::last_write_time(path, entry_ec);
        if (!entry_ec) {
            const auto sys_tp = now_sys + std::chrono::duration_cast<std::chrono::system_clock::duration>(ftime - now_file);
            entry.modified_epoch = std::chrono::duration_cast<std::chrono::seconds>(sys_tp.time_since_epoch()).count();
        }
        files.push_back(std::move(entry));
    }

    std::sort(files.begin(), files.end(), [](const XlingsLogFileEntry& a, const XlingsLogFileEntry& b) {
        if (a.modified_epoch != b.modified_epoch) return a.modified_epoch > b.modified_epoch;
        return a.relative_path < b.relative_path;
    });
    if (max_files > 0 && files.size() > max_files) {
        files.resize(max_files);
    }
    return files;
}

std::string ReadXlingsLogFileTail(
    const std::filesystem::path& file_path,
    std::size_t max_bytes = 65536
) {
    if (file_path.empty()) return "（无法读取日志文件）";
    std::ifstream in(file_path, std::ios::binary | std::ios::ate);
    if (!in) return "（无法读取日志文件）";

    const auto end_pos = in.tellg();
    if (end_pos < 0) return "（无法读取日志文件）";
    const std::size_t total = static_cast<std::size_t>(end_pos);
    if (total == 0) return "（空日志文件）";

    if (total > max_bytes && max_bytes > 0) {
        in.seekg(static_cast<std::streamoff>(total - max_bytes), std::ios::beg);
        std::string buf(max_bytes, '\0');
        if (!in.read(buf.data(), static_cast<std::streamsize>(max_bytes))) {
            buf.resize(static_cast<std::size_t>(in.gcount()));
        }
        const std::size_t first_nl = buf.find('\n');
        if (first_nl != std::string::npos && first_nl < 512 && first_nl + 1 < buf.size()) {
            buf.erase(0, first_nl + 1);
        }
        return "[文件共 " + std::to_string((total + 1023) / 1024) + " KB，仅显示末尾约 " +
               std::to_string(max_bytes / 1024) + " KB]\n" + buf;
    }

    in.seekg(0, std::ios::beg);
    std::string buf(total, '\0');
    if (!in.read(buf.data(), static_cast<std::streamsize>(total))) {
        buf.resize(static_cast<std::size_t>(in.gcount()));
    }
    return buf;
}

} // namespace hxlings
