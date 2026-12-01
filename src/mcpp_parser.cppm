export module hxlings.mcpp.parser;

import std;
import nlohmann.json;
import hxlings.mcpp.types;

namespace hxlings::mcpp_parse_detail {

inline std::string TrimCopy(std::string_view text) {
    std::size_t begin = 0;
    while (begin < text.size() && std::isspace(static_cast<unsigned char>(text[begin])) != 0) {
        ++begin;
    }
    std::size_t end = text.size();
    while (end > begin && std::isspace(static_cast<unsigned char>(text[end - 1])) != 0) {
        --end;
    }
    return std::string(text.substr(begin, end - begin));
}

inline std::string UnquoteTomlValue(std::string_view raw) {
    std::string s = TrimCopy(raw);
    if (s.find('#') != std::string::npos) {
        bool in_quotes = false;
        for (std::size_t i = 0; i < s.size(); ++i) {
            if (s[i] == '"') in_quotes = !in_quotes;
            if (s[i] == '#' && !in_quotes) {
                s = TrimCopy(std::string_view(s).substr(0, i));
                break;
            }
        }
    }
    if (s.size() >= 2 && s.front() == '"' && s.back() == '"') {
        return s.substr(1, s.size() - 2);
    }
    return s;
}

inline std::string JsonString(const nlohmann::json& obj, std::string_view key, std::string fallback = {}) {
    if (!obj.is_object()) return fallback;
    const auto it = obj.find(std::string(key));
    if (it == obj.end() || it->is_null()) return fallback;
    if (it->is_string()) return it->get<std::string>();
    if (it->is_boolean()) return it->get<bool>() ? "true" : "false";
    if (it->is_number_integer()) return std::to_string(it->get<std::int64_t>());
    return fallback;
}

inline int JsonInt(const nlohmann::json& obj, std::string_view key, int fallback = 0) {
    if (!obj.is_object()) return fallback;
    const auto it = obj.find(std::string(key));
    if (it != obj.end() && it->is_number_integer()) return it->get<int>();
    return fallback;
}

inline std::int64_t JsonInt64(const nlohmann::json& obj, std::string_view key, std::int64_t fallback = 0) {
    if (!obj.is_object()) return fallback;
    const auto it = obj.find(std::string(key));
    if (it != obj.end() && it->is_number_integer()) return it->get<std::int64_t>();
    return fallback;
}

inline std::uint64_t JsonUint64(const nlohmann::json& obj, std::string_view key, std::uint64_t fallback = 0) {
    if (!obj.is_object()) return fallback;
    const auto it = obj.find(std::string(key));
    if (it != obj.end() && it->is_number_unsigned()) return it->get<std::uint64_t>();
    if (it != obj.end() && it->is_number_integer()) {
        const auto v = it->get<std::int64_t>();
        return v > 0 ? static_cast<std::uint64_t>(v) : 0ULL;
    }
    return fallback;
}

inline bool JsonBool(const nlohmann::json& obj, std::string_view key, bool fallback = false) {
    if (!obj.is_object()) return fallback;
    const auto it = obj.find(std::string(key));
    if (it != obj.end() && it->is_boolean()) return it->get<bool>();
    return fallback;
}

inline std::vector<std::string> JsonStringArray(const nlohmann::json& obj, std::string_view key) {
    std::vector<std::string> out;
    if (!obj.is_object()) return out;
    const auto it = obj.find(std::string(key));
    if (it == obj.end() || !it->is_array()) return out;
    for (const auto& item : *it) {
        if (item.is_string()) {
            out.push_back(item.get<std::string>());
        }
    }
    return out;
}

inline std::optional<nlohmann::json> ExtractJsonEnvelope(std::string_view raw) {
    const std::string trimmed = TrimCopy(raw);
    if (trimmed.empty()) return std::nullopt;
    if (nlohmann::json direct = nlohmann::json::parse(trimmed, nullptr, false); !direct.is_discarded()) {
        return direct;
    }
    for (std::size_t pos = trimmed.find('{'); pos != std::string::npos; pos = trimmed.find('{', pos + 1)) {
        const bool line_start = (pos == 0 || trimmed[pos - 1] == '\n' || trimmed[pos - 1] == '\r');
        if (!line_start) continue;
        if (nlohmann::json parsed = nlohmann::json::parse(trimmed.substr(pos), nullptr, false);
            !parsed.is_discarded() && parsed.is_object()) {
            return parsed;
        }
    }
    return std::nullopt;
}

inline const nlohmann::json& UnwrapMcppData(const nlohmann::json& root) {
    if (root.is_object()) {
        const auto it = root.find("data");
        if (it != root.end() && it->is_object()) {
            return *it;
        }
    }
    return root;
}

inline int ParseIntSafe(std::string_view sv, int fallback) {
    const std::string s = TrimCopy(sv);
    if (s.empty()) return fallback;
    int value = fallback;
    const auto [ptr, ec] = std::from_chars(s.data(), s.data() + s.size(), value);
    if (ec == std::errc{} && ptr == s.data() + s.size()) {
        return value;
    }
    return fallback;
}

} // namespace hxlings::mcpp_parse_detail

export namespace hxlings {

std::string FormatMcppByteSize(std::uint64_t bytes) {
    constexpr double kKiB = 1024.0;
    constexpr double kMiB = 1024.0 * 1024.0;
    constexpr double kGiB = 1024.0 * 1024.0 * 1024.0;
    std::ostringstream oss;
    oss << std::fixed << std::setprecision(1);
    if (bytes >= static_cast<std::uint64_t>(kGiB)) {
        oss << (static_cast<double>(bytes) / kGiB) << " GiB";
    } else if (bytes >= static_cast<std::uint64_t>(kMiB)) {
        oss << (static_cast<double>(bytes) / kMiB) << " MiB";
    } else if (bytes >= static_cast<std::uint64_t>(kKiB)) {
        oss << (static_cast<double>(bytes) / kKiB) << " KiB";
    } else {
        return std::to_string(bytes) + " B";
    }
    return oss.str();
}

std::string FormatMcppRelativeAge(std::int64_t epoch_seconds, std::int64_t now_seconds = 0) {
    if (epoch_seconds <= 0) return "未知";
    if (now_seconds <= 0) {
        now_seconds = std::chrono::duration_cast<std::chrono::seconds>(
                          std::chrono::system_clock::now().time_since_epoch())
                          .count();
    }
    const std::int64_t diff = now_seconds - epoch_seconds;
    if (diff < 60) return "刚刚";
    if (diff < 3600) return std::to_string(diff / 60) + " 分钟前";
    if (diff < 86400) return std::to_string(diff / 3600) + " 小时前";
    return std::to_string(diff / 86400) + " 天前";
}

McppEnvInfo ParseMcppEnvJson(std::string_view raw) {
    McppEnvInfo info;
    const auto root_opt = mcpp_parse_detail::ExtractJsonEnvelope(raw);
    if (!root_opt.has_value()) return info;
    const nlohmann::json& d = mcpp_parse_detail::UnwrapMcppData(*root_opt);
    info.initialized = mcpp_parse_detail::JsonBool(d, "initialized", false);
    info.mcpp_version = mcpp_parse_detail::JsonString(d, "mcppVersion");
    info.program_path = mcpp_parse_detail::JsonString(d, "program");
    info.mcpp_home = mcpp_parse_detail::JsonString(d, "mcppHome");
    info.original_home = mcpp_parse_detail::JsonString(d, "originalHome");
    info.home_source = mcpp_parse_detail::JsonString(d, "homeSource");
    info.home_locator = mcpp_parse_detail::JsonString(d, "homeLocator");
    info.registry_path = mcpp_parse_detail::JsonString(d, "registry");
    info.xlings_binary = mcpp_parse_detail::JsonString(d, "xlingsBinary");
    info.xlings_home = mcpp_parse_detail::JsonString(d, "xlingsHome");
    info.config_path = mcpp_parse_detail::JsonString(d, "config");
    info.build_cache_dir = mcpp_parse_detail::JsonString(d, "buildCache");
    info.meta_cache_dir = mcpp_parse_detail::JsonString(d, "metaCache");
    info.engine_modules_dir = mcpp_parse_detail::JsonString(d, "engineModules");
    info.default_toolchain = mcpp_parse_detail::JsonString(d, "defaultToolchain");
    return info;
}

void ParseMcppEnvTextOverlay(std::string_view raw, McppEnvInfo& info) {
    std::istringstream iss{std::string(raw)};
    std::string line;
    while (std::getline(iss, line)) {
        const std::size_t eq = line.find('=');
        if (eq == std::string::npos) continue;
        const std::string key = mcpp_parse_detail::TrimCopy(std::string_view(line).substr(0, eq));
        const std::string val = mcpp_parse_detail::TrimCopy(std::string_view(line).substr(eq + 1));
        if (val.empty()) continue;
        if (key == "xlings pinned") {
            info.xlings_pinned = val;
        } else if (key == "meta cache") {
            info.meta_cache_dir = val;
        } else if (key == "default toolchain") {
            info.default_toolchain = val;
        } else if (key == "Toolchain") {
            info.host_compiler = val;
        } else if (key == "std module src") {
            info.std_module_src = val;
        } else if (key == "MCPP_HOME" && info.mcpp_home.empty()) {
            info.mcpp_home = val;
        } else if (key == "xlings binary" && info.xlings_binary.empty()) {
            info.xlings_binary = val;
        } else if (key == "xlings home" && info.xlings_home.empty()) {
            info.xlings_home = val;
        } else if (key == "config" && info.config_path.empty()) {
            info.config_path = val;
        } else if (key == "build cache" && info.build_cache_dir.empty()) {
            info.build_cache_dir = val;
        }
    }
}

McppConfigInfo ParseMcppConfigToml(std::string_view toml_text) {
    McppConfigInfo cfg;
    std::istringstream iss{std::string(toml_text)};
    std::string line;
    std::string section;
    while (std::getline(iss, line)) {
        const std::string t = mcpp_parse_detail::TrimCopy(line);
        if (t.empty() || t.front() == '#') continue;
        if (t.front() == '[' && t.back() == ']') {
            section = mcpp_parse_detail::TrimCopy(std::string_view(t).substr(1, t.size() - 2));
            continue;
        }
        const std::size_t eq = t.find('=');
        if (eq == std::string::npos) continue;
        const std::string key = mcpp_parse_detail::TrimCopy(std::string_view(t).substr(0, eq));
        const std::string val = mcpp_parse_detail::UnquoteTomlValue(std::string_view(t).substr(eq + 1));

        if (section == "xlings") {
            if (key == "binary") cfg.xlings_binary_mode = val;
            else if (key == "home") cfg.xlings_home_override = val;
            else if (key == "upstream") cfg.upstream = val;
        } else if (section == "index") {
            if (key == "default") cfg.default_index = val;
            else if (key == "auto_refresh") cfg.auto_refresh = (val != "false");
        } else if (section == "cache") {
            if (key == "unused_days") cfg.cache_retention_days = mcpp_parse_detail::ParseIntSafe(val, cfg.cache_retention_days);
        } else if (section == "build") {
            if (key == "default_jobs") cfg.default_jobs = mcpp_parse_detail::ParseIntSafe(val, cfg.default_jobs);
            else if (key == "default_backend") cfg.default_backend = val;
            else if (key == "keep_days") cfg.build_keep_days = mcpp_parse_detail::ParseIntSafe(val, cfg.build_keep_days);
        } else if (section == "toolchain") {
            if (key == "default") cfg.default_toolchain = val;
            else if (key == "default_target") cfg.default_target = val;
        }
    }
    return cfg;
}

void ParseMcppSelfConfigOutput(std::string_view raw, McppConfigInfo& cfg) {
    std::istringstream iss{std::string(raw)};
    std::string line;
    while (std::getline(iss, line)) {
        const std::string t = mcpp_parse_detail::TrimCopy(line);
        if (t.find("Retention") != std::string::npos) {
            if (const std::size_t p1 = t.find("unused for "); p1 != std::string::npos) {
                const std::size_t start = p1 + 11;
                const std::size_t end = t.find(' ', start);
                if (end != std::string::npos) {
                    cfg.cache_retention_days = mcpp_parse_detail::ParseIntSafe(
                        std::string_view(t).substr(start, end - start),
                        cfg.cache_retention_days
                    );
                }
            }
            if (const std::size_t p2 = t.rfind("unused for "); p2 != std::string::npos) {
                const std::size_t start = p2 + 11;
                const std::size_t end = t.find(' ', start);
                if (end != std::string::npos) {
                    cfg.build_keep_days = mcpp_parse_detail::ParseIntSafe(
                        std::string_view(t).substr(start, end - start),
                        cfg.build_keep_days
                    );
                }
            }
        } else if (t.find("\"mirror\"") != std::string::npos) {
            const std::size_t colon = t.find(':');
            if (colon != std::string::npos) {
                const std::size_t q1 = t.find('"', colon + 1);
                if (q1 != std::string::npos) {
                    const std::size_t q2 = t.find('"', q1 + 1);
                    if (q2 != std::string::npos) {
                        cfg.mirror = t.substr(q1 + 1, q2 - q1 - 1);
                    }
                }
            }
        }
    }
}

McppToolchainSnapshot ParseMcppToolchainListJson(std::string_view raw) {
    McppToolchainSnapshot snap;
    const auto root_opt = mcpp_parse_detail::ExtractJsonEnvelope(raw);
    if (!root_opt.has_value()) return snap;
    const nlohmann::json& d = mcpp_parse_detail::UnwrapMcppData(*root_opt);
    snap.host = mcpp_parse_detail::JsonString(d, "host");

    if (const auto it = d.find("toolchains"); it != d.end() && it->is_array()) {
        for (const auto& item : *it) {
            if (!item.is_object()) continue;
            McppToolchainItem tc;
            tc.family = mcpp_parse_detail::JsonString(item, "family");
            tc.version = mcpp_parse_detail::JsonString(item, "version");
            tc.is_default = mcpp_parse_detail::JsonBool(item, "default", false);
            tc.usable = mcpp_parse_detail::JsonBool(item, "usable", true);
            tc.installed_revision = mcpp_parse_detail::JsonInt(item, "installedRevision", 0);
            tc.available_revision = mcpp_parse_detail::JsonInt(item, "availableRevision", 0);
            if (!tc.family.empty() || !tc.version.empty()) {
                snap.toolchains.push_back(std::move(tc));
            }
        }
    }

    if (const auto it = d.find("targets"); it != d.end() && it->is_array()) {
        for (const auto& item : *it) {
            if (!item.is_object()) continue;
            McppTargetItem tgt;
            tgt.target = mcpp_parse_detail::JsonString(item, "target");
            tgt.note = mcpp_parse_detail::JsonString(item, "note");
            tgt.toolchain = mcpp_parse_detail::JsonString(item, "toolchain");
            tgt.pin = mcpp_parse_detail::JsonString(item, "pin");
            tgt.platform = mcpp_parse_detail::JsonString(item, "platform");
            tgt.status = mcpp_parse_detail::JsonString(item, "status");
            tgt.is_default = mcpp_parse_detail::JsonBool(item, "default", false);
            if (!tgt.target.empty()) {
                snap.targets.push_back(std::move(tgt));
            }
        }
    }

    return snap;
}

std::vector<McppAvailableFamily> ParseMcppAvailableToolchainsText(std::string_view raw) {
    std::vector<McppAvailableFamily> out;
    std::istringstream iss{std::string(raw)};
    std::string line;
    bool in_section = false;
    while (std::getline(iss, line)) {
        const std::string t = mcpp_parse_detail::TrimCopy(line);
        if (t.empty()) {
            if (in_section) break;
            continue;
        }
        if (t.starts_with("Available toolchains")) {
            in_section = true;
            continue;
        }
        if (!in_section) continue;
        const std::size_t sp = t.find(' ');
        if (sp == std::string::npos) continue;
        McppAvailableFamily fam;
        fam.family = t.substr(0, sp);
        std::string rest = mcpp_parse_detail::TrimCopy(std::string_view(t).substr(sp + 1));
        std::size_t pos = 0;
        while (pos < rest.size()) {
            const std::size_t slash = rest.find('/', pos);
            const std::string token = mcpp_parse_detail::TrimCopy(
                slash == std::string::npos
                    ? std::string_view(rest).substr(pos)
                    : std::string_view(rest).substr(pos, slash - pos)
            );
            if (!token.empty()) fam.versions.push_back(token);
            if (slash == std::string::npos) break;
            pos = slash + 1;
        }
        if (!fam.family.empty() && !fam.versions.empty()) {
            out.push_back(std::move(fam));
        }
    }
    return out;
}

std::vector<McppIndexRepo> ParseMcppIndexListJson(std::string_view raw) {
    std::vector<McppIndexRepo> out;
    const auto root_opt = mcpp_parse_detail::ExtractJsonEnvelope(raw);
    if (!root_opt.has_value()) return out;
    const nlohmann::json& d = mcpp_parse_detail::UnwrapMcppData(*root_opt);
    if (const auto it = d.find("registries"); it != d.end() && it->is_array()) {
        for (const auto& item : *it) {
            if (!item.is_object()) continue;
            McppIndexRepo repo;
            repo.name = mcpp_parse_detail::JsonString(item, "name");
            repo.url = mcpp_parse_detail::JsonString(item, "url");
            repo.is_default = mcpp_parse_detail::JsonBool(item, "default", false);
            if (!repo.name.empty()) {
                out.push_back(std::move(repo));
            }
        }
    }
    return out;
}

void MergeMcppIndexStatusText(std::string_view raw, std::vector<McppIndexRepo>& repos) {
    std::istringstream iss{std::string(raw)};
    std::string line;
    bool seen_header = false;
    while (std::getline(iss, line)) {
        const std::string t = mcpp_parse_detail::TrimCopy(line);
        if (t.empty()) continue;
        if (t.starts_with("index ") && t.find("state") != std::string::npos) {
            seen_header = true;
            continue;
        }
        if (!seen_header) continue;
        if (t.starts_with("Up to date") || t.starts_with("Refresh ")) break;

        std::vector<std::string> cols;
        std::size_t pos = 0;
        while (pos < t.size()) {
            while (pos < t.size() && t[pos] == ' ') ++pos;
            if (pos >= t.size()) break;
            std::size_t end = pos;
            while (end < t.size()) {
                if (t[end] == ' ' && end + 1 < t.size() && t[end + 1] == ' ') break;
                ++end;
            }
            cols.push_back(mcpp_parse_detail::TrimCopy(std::string_view(t).substr(pos, end - pos)));
            pos = end;
        }
        if (cols.size() < 4) continue;
        const std::string& name = cols[0];
        auto it = std::ranges::find_if(repos, [&](const McppIndexRepo& r) { return r.name == name; });
        if (it == repos.end()) {
            McppIndexRepo added;
            added.name = name;
            added.state = cols[1];
            added.refreshed = cols[2];
            added.revision = cols[3];
            if (cols.size() >= 5) added.local_path = cols[4];
            repos.push_back(std::move(added));
        } else {
            it->state = cols[1];
            it->refreshed = cols[2];
            it->revision = cols[3];
            if (cols.size() >= 5) it->local_path = cols[4];
        }
    }
}

std::vector<McppSearchPackage> ParseMcppSearchJson(std::string_view raw) {
    std::vector<McppSearchPackage> out;
    const auto root_opt = mcpp_parse_detail::ExtractJsonEnvelope(raw);
    if (!root_opt.has_value()) return out;
    const nlohmann::json& d = mcpp_parse_detail::UnwrapMcppData(*root_opt);
    if (const auto it = d.find("packages"); it != d.end() && it->is_array()) {
        for (const auto& item : *it) {
            if (!item.is_object()) continue;
            McppSearchPackage pkg;
            pkg.id = mcpp_parse_detail::JsonString(item, "id");
            pkg.ns = mcpp_parse_detail::JsonString(item, "namespace");
            pkg.name = mcpp_parse_detail::JsonString(item, "name");
            pkg.index_name = mcpp_parse_detail::JsonString(item, "index");
            pkg.description = mcpp_parse_detail::JsonString(item, "description");
            pkg.repo_url = mcpp_parse_detail::JsonString(item, "repo");
            pkg.licenses = mcpp_parse_detail::JsonStringArray(item, "licenses");
            pkg.versions = mcpp_parse_detail::JsonStringArray(item, "versions");
            if (!pkg.id.empty() || !pkg.name.empty()) {
                out.push_back(std::move(pkg));
            }
        }
    }
    return out;
}

McppCacheSnapshot ParseMcppCacheListJson(std::string_view raw, std::size_t max_top_entries = 80) {
    McppCacheSnapshot snap;
    const auto root_opt = mcpp_parse_detail::ExtractJsonEnvelope(raw);
    if (!root_opt.has_value()) return snap;
    const nlohmann::json& d = mcpp_parse_detail::UnwrapMcppData(*root_opt);
    snap.root = mcpp_parse_detail::JsonString(d, "root");

    std::map<std::string, McppCacheKindSummary> kind_map;
    std::vector<McppCacheEntry> all_entries;

    if (const auto it = d.find("entries"); it != d.end() && it->is_array()) {
        all_entries.reserve(std::min<std::size_t>(it->size(), 4096));
        for (const auto& item : *it) {
            if (!item.is_object()) continue;
            McppCacheEntry e;
            e.kind = mcpp_parse_detail::JsonString(item, "kind", "other");
            e.key = mcpp_parse_detail::JsonString(item, "key");
            e.label = mcpp_parse_detail::JsonString(item, "label");
            e.dir = mcpp_parse_detail::JsonString(item, "dir");
            e.bytes = mcpp_parse_detail::JsonUint64(item, "bytes", 0);
            e.files = static_cast<std::size_t>(mcpp_parse_detail::JsonUint64(item, "files", 0));
            e.accessed = mcpp_parse_detail::JsonInt64(item, "accessed", 0);
            e.complete = mcpp_parse_detail::JsonBool(item, "complete", true);

            ++snap.total_entries;
            snap.total_bytes += e.bytes;

            auto& ks = kind_map[e.kind];
            if (ks.kind.empty()) ks.kind = e.kind;
            ++ks.entry_count;
            ks.total_bytes += e.bytes;

            all_entries.push_back(std::move(e));
        }
    }

    for (auto& [k, ks] : kind_map) {
        snap.kind_summaries.push_back(std::move(ks));
    }
    std::sort(snap.kind_summaries.begin(), snap.kind_summaries.end(),
              [](const McppCacheKindSummary& a, const McppCacheKindSummary& b) {
                  if (a.total_bytes != b.total_bytes) return a.total_bytes > b.total_bytes;
                  return a.kind < b.kind;
              });

    std::sort(all_entries.begin(), all_entries.end(),
              [](const McppCacheEntry& a, const McppCacheEntry& b) {
                  if (a.bytes != b.bytes) return a.bytes > b.bytes;
                  return a.accessed > b.accessed;
              });
    if (max_top_entries > 0 && all_entries.size() > max_top_entries) {
        all_entries.resize(max_top_entries);
    }
    snap.top_entries = std::move(all_entries);
    return snap;
}

McppDoctorReport ParseMcppDoctorOutput(std::string_view raw, int exit_code) {
    McppDoctorReport report;
    report.raw_output = std::string(raw);
    report.exit_code = exit_code;

    std::istringstream iss{std::string(raw)};
    std::string line;
    std::string current_section = "环境与网络";

    while (std::getline(iss, line)) {
        const std::string t = mcpp_parse_detail::TrimCopy(line);
        if (t.empty()) continue;

        if (t.starts_with("Checking ")) {
            current_section = mcpp_parse_detail::TrimCopy(std::string_view(t).substr(9));
            continue;
        }
        if (t.starts_with("help:")) {
            const std::string help_msg = mcpp_parse_detail::TrimCopy(std::string_view(t).substr(5));
            if (!report.checks.empty()) {
                if (!report.checks.back().help.empty()) report.checks.back().help += "\n";
                report.checks.back().help += help_msg;
            }
            if (help_msg.find("self doctor --fix") != std::string::npos) {
                report.has_package_home_warning = true;
            }
            continue;
        }
        if (t.starts_with("ok ")) {
            report.checks.push_back(McppDoctorCheck{
                .section = current_section,
                .severity = "ok",
                .message = mcpp_parse_detail::TrimCopy(std::string_view(t).substr(3)),
            });
            ++report.ok_count;
            continue;
        }
        if (t.starts_with("warning:")) {
            const std::string msg = mcpp_parse_detail::TrimCopy(std::string_view(t).substr(8));
            if (msg.find("package home") != std::string::npos) {
                report.has_package_home_warning = true;
            }
            if (msg.find("build cache") != std::string::npos) {
                report.has_cache_warning = true;
            }
            report.checks.push_back(McppDoctorCheck{
                .section = current_section,
                .severity = "warning",
                .message = msg,
            });
            ++report.warning_count;
            continue;
        }
        if (t.starts_with("error:")) {
            report.checks.push_back(McppDoctorCheck{
                .section = current_section,
                .severity = "error",
                .message = mcpp_parse_detail::TrimCopy(std::string_view(t).substr(6)),
            });
            ++report.error_count;
            continue;
        }
        if (t.starts_with("Network ")) {
            const bool reachable = t.find("reachable") != std::string::npos &&
                                   t.find("unreachable") == std::string::npos;
            report.checks.push_back(McppDoctorCheck{
                .section = "网络连通性",
                .severity = reachable ? "ok" : "warning",
                .message = mcpp_parse_detail::TrimCopy(std::string_view(t).substr(8)),
            });
            if (reachable) ++report.ok_count;
            else ++report.warning_count;
            continue;
        }
        if (t.starts_with("Home ")) {
            report.checks.push_back(McppDoctorCheck{
                .section = "MCPP_HOME",
                .severity = "info",
                .message = mcpp_parse_detail::TrimCopy(std::string_view(t).substr(5)),
            });
            continue;
        }
    }

    return report;
}

} // namespace hxlings
