export module hxlings.mcpp.client;

import std;
import mcpplibs.os;
import xlings.types;
import xlings.process;
import hxlings.mcpp.types;
export import hxlings.mcpp.parser;

namespace hxlings::mcpp_detail {

namespace os = mcpplibs::os;

inline bool ContainsRegistrySegment(std::string_view value) {
    return value.find("/.mcpp/registry") != std::string_view::npos ||
           value.find("\\.mcpp\\registry") != std::string_view::npos;
}

inline bool IsRunnableFile(const std::filesystem::path& path) {
    if (path.empty()) return false;
    std::error_code ec;
    const std::filesystem::file_status st = std::filesystem::status(path, ec);
    if (ec || !std::filesystem::is_regular_file(st)) return false;
    if constexpr (os::is_posix) {
        constexpr auto exec_bits = std::filesystem::perms::owner_exec |
                                   std::filesystem::perms::group_exec |
                                   std::filesystem::perms::others_exec;
        if ((st.permissions() & exec_bits) == std::filesystem::perms::none) {
            return false;
        }
    }
    return true;
}

inline std::string TrimCopy(std::string_view text) {
    std::size_t begin = 0;
    while (begin < text.size() && std::isspace(static_cast<unsigned char>(text[begin])) != 0) ++begin;
    std::size_t end = text.size();
    while (end > begin && std::isspace(static_cast<unsigned char>(text[end - 1])) != 0) --end;
    return std::string(text.substr(begin, end - begin));
}

inline std::string ToLowerCopy(std::string_view text) {
    std::string out(text);
    for (char& ch : out) {
        if (ch >= 'A' && ch <= 'Z') ch = static_cast<char>(ch - 'A' + 'a');
    }
    return out;
}

inline std::string ReadSmallFile(const std::filesystem::path& path, std::size_t max_bytes = 262144) {
    if (path.empty()) return {};
    std::ifstream in(path, std::ios::binary);
    if (!in) return {};
    std::string buf(max_bytes, '\0');
    in.read(buf.data(), static_cast<std::streamsize>(max_bytes));
    buf.resize(static_cast<std::size_t>(in.gcount()));
    return buf;
}

inline std::string ExtractJsonFieldFast(const std::filesystem::path& path, std::string_view key) {
    if (path.empty()) return {};
    std::ifstream in(path, std::ios::binary);
    if (!in) return {};
    const std::string needle = "\"" + std::string(key) + "\"";
    std::string line;
    std::size_t lines_read = 0;
    while (std::getline(in, line)) {
        ++lines_read;
        if (lines_read > 50000) break;
        const std::size_t pos = line.find(needle);
        if (pos == std::string::npos) continue;
        const std::size_t colon = line.find(':', pos + needle.size());
        if (colon == std::string::npos) continue;
        const std::size_t q1 = line.find('"', colon + 1);
        if (q1 == std::string::npos) continue;
        const std::size_t q2 = line.find('"', q1 + 1);
        if (q2 == std::string::npos) continue;
        return line.substr(q1 + 1, q2 - q1 - 1);
    }
    return {};
}

inline std::string ResolveMcppExecutablePath() {
    const std::string bin_name = std::string("mcpp") + std::string(os::conventions().exe_suffix);
    const std::string bundle_dir = os::env::get("MCPP_BUNDLE_DIR").value_or(std::string{});

    if (const auto over = os::env::get("HXLINGS_MCPP_BIN"); over.has_value() && !over->empty()) {
        const std::filesystem::path p = os::fs::from_utf8(*over);
        if (IsRunnableFile(p)) return os::fs::native(p);
    }

    for (const auto& dir : os::env::search_path()) {
        if (dir.empty() || PathMatchesPrefixOrRegistry(os::fs::utf8(dir), bundle_dir)) continue;
        const std::filesystem::path candidate = dir / bin_name;
        if (IsRunnableFile(candidate)) return os::fs::native(candidate);
    }

    if (const auto xlings_home = os::env::get("XLINGS_HOME");
        xlings_home.has_value() && !xlings_home->empty() && !ContainsRegistrySegment(*xlings_home)) {
        const std::filesystem::path xh = os::fs::from_utf8(*xlings_home);
        for (const auto& candidate : {xh / "subos" / "current" / "bin" / bin_name, xh / "bin" / bin_name}) {
            if (IsRunnableFile(candidate)) return os::fs::native(candidate);
        }
    }

    if (const auto home = os::dirs::home(); home.has_value() && !home->empty()) {
        for (const auto& candidate : {*home / ".xlings" / "subos" / "current" / "bin" / bin_name,
                                      *home / ".xlings" / "bin" / bin_name}) {
            if (IsRunnableFile(candidate)) return os::fs::native(candidate);
        }
    }

    if constexpr (os::is_macos) {
        for (const char* brew_dir : {"/opt/homebrew/bin", "/usr/local/bin"}) {
            const std::filesystem::path candidate = std::filesystem::path(brew_dir) / bin_name;
            if (IsRunnableFile(candidate)) return os::fs::native(candidate);
        }
    }

    return {};
}

inline std::string ExtractFirstErrorLine(std::string_view raw) {
    std::istringstream iss{std::string(raw)};
    std::string line;
    std::string fallback;
    while (std::getline(iss, line)) {
        const std::string t = TrimCopy(line);
        if (t.empty()) continue;
        if (fallback.empty()) fallback = t;
        const std::string low = ToLowerCopy(t);
        if (low.starts_with("error:") || low.find("error:") != std::string::npos ||
            low.starts_with("failed") || low.find("cannot ") != std::string::npos) {
            return t;
        }
    }
    return fallback;
}

} // namespace hxlings::mcpp_detail

export namespace hxlings {

class McppClient {
public:
    McppClient() : binary_path_(mcpp_detail::ResolveMcppExecutablePath()) {}

    explicit McppClient(std::string binary_path) : binary_path_(std::move(binary_path)) {}

    [[nodiscard]] bool IsAvailable() const noexcept {
        return !binary_path_.empty();
    }

    [[nodiscard]] const std::string& BinaryPath() const noexcept {
        return binary_path_;
    }

    void RefreshDiscoveredPath() {
        binary_path_ = mcpp_detail::ResolveMcppExecutablePath();
    }

    [[nodiscard]] McppEnvInfo QueryEnv() const {
        if (binary_path_.empty()) return {};
        const ProcessResult json_res = RunProcessStreaming({binary_path_, "--no-color", "self", "env", "--format", "json"});
        McppEnvInfo info = ParseMcppEnvJson(json_res.raw_output);
        if (info.program_path.empty()) info.program_path = binary_path_;

        const ProcessResult text_res = RunProcessStreaming({binary_path_, "--no-color", "self", "env"});
        ParseMcppEnvTextOverlay(text_res.raw_output, info);
        return info;
    }

    [[nodiscard]] McppConfigInfo QueryConfig(const McppEnvInfo& env) const {
        namespace os = mcpplibs::os;
        McppConfigInfo cfg;
        if (!env.config_path.empty()) {
            const std::string toml_text = mcpp_detail::ReadSmallFile(os::fs::from_utf8(env.config_path));
            if (!toml_text.empty()) {
                cfg = ParseMcppConfigToml(toml_text);
            }
        }
        if (!env.xlings_home.empty()) {
            const std::filesystem::path xlings_cfg = os::fs::from_utf8(env.xlings_home) / ".xlings.json";
            const std::string mirror = mcpp_detail::ExtractJsonFieldFast(xlings_cfg, "mirror");
            if (!mirror.empty()) {
                cfg.mirror = mirror;
            }
        }
        return cfg;
    }

    [[nodiscard]] McppToolchainSnapshot QueryToolchains() const {
        if (binary_path_.empty()) return {};
        const ProcessResult json_res = RunProcessStreaming({binary_path_, "--no-color", "toolchain", "list", "--format", "json"});
        McppToolchainSnapshot snap = ParseMcppToolchainListJson(json_res.raw_output);
        const ProcessResult text_res = RunProcessStreaming({binary_path_, "--no-color", "toolchain", "list"});
        snap.available_families = ParseMcppAvailableToolchainsText(text_res.raw_output);
        return snap;
    }

    [[nodiscard]] std::vector<McppIndexRepo> QueryIndexes() const {
        if (binary_path_.empty()) return {};
        const ProcessResult list_res = RunProcessStreaming({binary_path_, "--no-color", "index", "list", "--format", "json"});
        std::vector<McppIndexRepo> repos = ParseMcppIndexListJson(list_res.raw_output);
        const ProcessResult status_res = RunProcessStreaming({binary_path_, "--no-color", "index", "status"});
        MergeMcppIndexStatusText(status_res.raw_output, repos);
        return repos;
    }

    [[nodiscard]] McppCacheSnapshot QueryCacheSummary() const {
        if (binary_path_.empty()) return {};
        const ProcessResult res = RunProcessStreaming({binary_path_, "--no-color", "cache", "list", "--format", "json"});
        return ParseMcppCacheListJson(res.raw_output, 80);
    }

    [[nodiscard]] std::vector<McppSearchPackage> SearchPackages(
        const std::string& keyword,
        bool all_versions = false,
        std::shared_ptr<ActiveProcessControl> control = nullptr
    ) const {
        if (binary_path_.empty()) return {};
        const std::string kw = mcpp_detail::TrimCopy(keyword);
        if (kw.empty()) return {};
        std::vector<std::string> args{binary_path_, "--no-color", "search", kw, "--format", "json"};
        if (all_versions) args.push_back("--all-versions");
        const ProcessResult res = RunProcessStreaming(args, {}, std::move(control));
        return ParseMcppSearchJson(res.raw_output);
    }

    [[nodiscard]] McppDoctorReport QueryDoctor(
        std::function<void(const NdjsonEvent&)> on_event = {},
        std::shared_ptr<ActiveProcessControl> control = nullptr
    ) const {
        if (binary_path_.empty()) return {};
        const std::vector<std::string> args{binary_path_, "--no-color", "self", "doctor"};
        if (on_event) {
            NdjsonEvent cmd_ev;
            cmd_ev.kind = "raw";
            cmd_ev.message = "$ " + FormatCliCommandLine(args);
            on_event(cmd_ev);
        }
        const ProcessResult res = RunProcessStreaming(
            args,
            [&](const std::string& line) {
                if (on_event && !line.empty()) {
                    NdjsonEvent ev;
                    ev.kind = "raw";
                    ev.message = line;
                    on_event(ev);
                }
            },
            std::move(control)
        );
        return ParseMcppDoctorOutput(res.raw_output, res.exit_code);
    }

    [[nodiscard]] CommandOutcome InstallToolchain(
        const std::string& family,
        const std::string& version,
        std::function<void(const NdjsonEvent&)> on_event = {},
        std::shared_ptr<ActiveProcessControl> control = nullptr
    ) const {
        std::vector<std::string> args{"toolchain", "install", family};
        if (!version.empty()) args.push_back(version);
        return RunMcppCommand(args, std::move(on_event), std::move(control));
    }

    [[nodiscard]] CommandOutcome InstallTarget(
        const std::string& triple,
        const std::string& platform = {},
        std::function<void(const NdjsonEvent&)> on_event = {},
        std::shared_ptr<ActiveProcessControl> control = nullptr
    ) const {
        std::vector<std::string> args{"toolchain", "install", "--target", triple};
        if (!platform.empty()) {
            args.push_back("--platform");
            args.push_back(platform);
        }
        return RunMcppCommand(args, std::move(on_event), std::move(control));
    }

    [[nodiscard]] CommandOutcome SetDefaultToolchain(
        const std::string& spec,
        std::function<void(const NdjsonEvent&)> on_event = {},
        std::shared_ptr<ActiveProcessControl> control = nullptr
    ) const {
        return RunMcppCommand({"toolchain", "default", spec}, std::move(on_event), std::move(control));
    }

    [[nodiscard]] CommandOutcome SetDefaultTarget(
        const std::string& triple,
        std::function<void(const NdjsonEvent&)> on_event = {},
        std::shared_ptr<ActiveProcessControl> control = nullptr
    ) const {
        std::vector<std::string> args{"toolchain", "default", "--target"};
        if (!triple.empty()) args.push_back(triple);
        return RunMcppCommand(args, std::move(on_event), std::move(control));
    }

    [[nodiscard]] CommandOutcome RemoveToolchain(
        const std::string& spec,
        std::function<void(const NdjsonEvent&)> on_event = {},
        std::shared_ptr<ActiveProcessControl> control = nullptr
    ) const {
        return RunMcppCommand({"toolchain", "remove", spec}, std::move(on_event), std::move(control));
    }

    [[nodiscard]] CommandOutcome RemoveTarget(
        const std::string& triple,
        std::function<void(const NdjsonEvent&)> on_event = {},
        std::shared_ptr<ActiveProcessControl> control = nullptr
    ) const {
        return RunMcppCommand({"toolchain", "remove", "--target", triple}, std::move(on_event), std::move(control));
    }

    [[nodiscard]] CommandOutcome AddIndex(
        const std::string& name,
        const std::string& url,
        std::function<void(const NdjsonEvent&)> on_event = {},
        std::shared_ptr<ActiveProcessControl> control = nullptr
    ) const {
        return RunMcppCommand({"index", "add", name, url}, std::move(on_event), std::move(control));
    }

    [[nodiscard]] CommandOutcome RemoveIndex(
        const std::string& name,
        std::function<void(const NdjsonEvent&)> on_event = {},
        std::shared_ptr<ActiveProcessControl> control = nullptr
    ) const {
        return RunMcppCommand({"index", "remove", name}, std::move(on_event), std::move(control));
    }

    [[nodiscard]] CommandOutcome UpdateIndex(
        const std::string& name = {},
        std::function<void(const NdjsonEvent&)> on_event = {},
        std::shared_ptr<ActiveProcessControl> control = nullptr
    ) const {
        std::vector<std::string> args{"index", "update"};
        if (!name.empty()) args.push_back(name);
        return RunMcppCommand(args, std::move(on_event), std::move(control));
    }

    [[nodiscard]] CommandOutcome RunCacheGc(
        const std::string& max_size,
        const std::string& older_than,
        bool dry_run,
        std::function<void(const NdjsonEvent&)> on_event = {},
        std::shared_ptr<ActiveProcessControl> control = nullptr
    ) const {
        std::vector<std::string> args{"cache", "gc"};
        if (!max_size.empty()) {
            args.push_back("--max-size");
            args.push_back(max_size);
        }
        if (!older_than.empty()) {
            args.push_back("--older-than");
            args.push_back(older_than);
        }
        if (dry_run) args.push_back("--dry-run");
        return RunMcppCommand(args, std::move(on_event), std::move(control));
    }

    [[nodiscard]] CommandOutcome RunCachePrune(
        const std::string& older_than,
        std::function<void(const NdjsonEvent&)> on_event = {},
        std::shared_ptr<ActiveProcessControl> control = nullptr
    ) const {
        std::vector<std::string> args{"cache", "prune"};
        if (!older_than.empty()) {
            args.push_back("--older-than");
            args.push_back(older_than);
        }
        return RunMcppCommand(args, std::move(on_event), std::move(control));
    }

    [[nodiscard]] CommandOutcome RunCacheClean(
        const std::string& mode,
        std::function<void(const NdjsonEvent&)> on_event = {},
        std::shared_ptr<ActiveProcessControl> control = nullptr
    ) const {
        std::vector<std::string> args{"cache", "clean"};
        if (mode == "deps" || mode == "std" || mode == "tools" || mode == "all" || mode == "legacy") {
            args.push_back("--" + mode);
        }
        return RunMcppCommand(args, std::move(on_event), std::move(control));
    }

    [[nodiscard]] CommandOutcome RunCacheVerify(
        std::function<void(const NdjsonEvent&)> on_event = {},
        std::shared_ptr<ActiveProcessControl> control = nullptr
    ) const {
        return RunMcppCommand({"cache", "verify"}, std::move(on_event), std::move(control));
    }

    [[nodiscard]] CommandOutcome SetSelfConfig(
        const std::string& mirror,
        std::optional<int> cache_retention_days,
        std::optional<int> build_keep_days,
        std::function<void(const NdjsonEvent&)> on_event = {},
        std::shared_ptr<ActiveProcessControl> control = nullptr
    ) const {
        std::vector<std::string> args{"self", "config"};
        if (!mirror.empty()) {
            args.push_back("--mirror");
            args.push_back(mirror);
        }
        if (cache_retention_days.has_value() && *cache_retention_days >= 0) {
            args.push_back("--cache-unused-days");
            args.push_back(std::to_string(*cache_retention_days));
        }
        if (build_keep_days.has_value() && *build_keep_days >= 0) {
            args.push_back("--keep-days");
            args.push_back(std::to_string(*build_keep_days));
        }
        return RunMcppCommand(args, std::move(on_event), std::move(control));
    }

    [[nodiscard]] CommandOutcome RunSelfInit(
        const std::string& home_path,
        bool force,
        std::function<void(const NdjsonEvent&)> on_event = {},
        std::shared_ptr<ActiveProcessControl> control = nullptr
    ) const {
        std::vector<std::string> args{"self", "init"};
        if (!home_path.empty()) {
            args.push_back("--home");
            args.push_back(home_path);
        }
        if (force) args.push_back("--force");
        return RunMcppCommand(args, std::move(on_event), std::move(control));
    }

    [[nodiscard]] CommandOutcome RunStoreDedupe(
        bool apply,
        std::function<void(const NdjsonEvent&)> on_event = {},
        std::shared_ptr<ActiveProcessControl> control = nullptr
    ) const {
        std::vector<std::string> args{"self", "store", "dedupe"};
        if (apply) args.push_back("--apply");
        return RunMcppCommand(args, std::move(on_event), std::move(control));
    }

    [[nodiscard]] CommandOutcome RepairPrivateXlingsHome(
        const McppEnvInfo& env,
        std::function<void(const NdjsonEvent&)> on_event = {},
        std::shared_ptr<ActiveProcessControl> control = nullptr
    ) const {
        CommandOutcome out;
        if (env.xlings_binary.empty() || env.xlings_home.empty()) {
            out.error_message = "未检测到 mcpp 私有 xlings 路径，请先刷新环境信息";
            return out;
        }
        const std::vector<std::string> args{env.xlings_binary, "self", "doctor", "--fix", "--yes"};
        const std::vector<std::pair<std::string, std::optional<std::string>>> extra_env{
            {"XLINGS_HOME", env.xlings_home},
            {"XLINGS_PROJECT_DIR", std::nullopt},
            {"XLINGS_ACTIVE_SUBOS", std::nullopt},
        };
        if (on_event) {
            NdjsonEvent cmd_ev;
            cmd_ev.kind = "raw";
            cmd_ev.message = "$ XLINGS_HOME=" + env.xlings_home + " " + FormatCliCommandLine(args);
            on_event(cmd_ev);
        }
        const ProcessResult res = RunProcessStreaming(
            args,
            [&](const std::string& line) {
                if (on_event && !line.empty()) {
                    NdjsonEvent ev;
                    ev.kind = "raw";
                    ev.message = line;
                    on_event(ev);
                }
            },
            std::move(control),
            extra_env
        );
        out.exit_code = res.exit_code;
        out.raw_output = res.raw_output;
        out.ok = (!res.cancelled && res.exit_code == 0);
        if (!out.ok) {
            out.error_message = !res.error_message.empty()
                                    ? res.error_message
                                    : mcpp_detail::ExtractFirstErrorLine(res.raw_output);
            if (out.error_message.empty()) {
                out.error_message = "命令退出码 " + std::to_string(res.exit_code);
            }
        }
        return out;
    }

private:
    [[nodiscard]] CommandOutcome RunMcppCommand(
        const std::vector<std::string>& sub_args,
        std::function<void(const NdjsonEvent&)> on_event,
        std::shared_ptr<ActiveProcessControl> control
    ) const {
        CommandOutcome out;
        if (binary_path_.empty()) {
            out.error_message = "未找到 mcpp 可执行文件，请先通过 xlings 安装 xim:mcpp";
            return out;
        }
        std::vector<std::string> args;
        args.reserve(sub_args.size() + 2);
        args.push_back(binary_path_);
        args.push_back("--no-color");
        args.insert(args.end(), sub_args.begin(), sub_args.end());

        if (on_event) {
            NdjsonEvent cmd_ev;
            cmd_ev.kind = "raw";
            cmd_ev.message = "$ " + FormatCliCommandLine(args);
            on_event(cmd_ev);
        }

        const ProcessResult res = RunProcessStreaming(
            args,
            [&](const std::string& line) {
                if (on_event && !line.empty()) {
                    NdjsonEvent ev;
                    ev.kind = "raw";
                    ev.message = line;
                    on_event(ev);
                }
            },
            std::move(control)
        );
        out.exit_code = res.exit_code;
        out.raw_output = res.raw_output;
        out.ok = (!res.cancelled && res.exit_code == 0);
        if (!out.ok) {
            out.error_message = !res.error_message.empty()
                                    ? res.error_message
                                    : mcpp_detail::ExtractFirstErrorLine(res.raw_output);
            if (out.error_message.empty()) {
                out.error_message = "mcpp 命令退出码 " + std::to_string(res.exit_code);
            }
        }
        return out;
    }

    std::string binary_path_;
};

} // namespace hxlings
