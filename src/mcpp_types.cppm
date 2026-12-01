export module hxlings.mcpp.types;

import std;

export namespace hxlings {

struct McppEnvInfo {
    bool initialized = false;
    std::string mcpp_version;
    std::string program_path;
    std::string mcpp_home;
    std::string original_home;
    std::string home_source;
    std::string home_locator;
    std::string registry_path;
    std::string xlings_binary;
    std::string xlings_home;
    std::string xlings_pinned;
    std::string config_path;
    std::string build_cache_dir;
    std::string meta_cache_dir;
    std::string engine_modules_dir;
    std::string default_toolchain;
    std::string default_target;
    std::string host_triple;
    std::string host_compiler;
    std::string std_module_src;

    bool operator==(const McppEnvInfo&) const = default;
};

struct McppToolchainItem {
    std::string family;
    std::string version;
    bool is_default = false;
    bool usable = true;
    int installed_revision = 0;
    int available_revision = 0;

    bool operator==(const McppToolchainItem&) const = default;

    [[nodiscard]] std::string Spec() const {
        if (family.empty()) return version;
        if (version.empty()) return family;
        return family + "@" + version;
    }

    [[nodiscard]] bool HasRevisionUpdate() const noexcept {
        return available_revision > installed_revision;
    }
};

struct McppAvailableFamily {
    std::string family;
    std::vector<std::string> versions;

    bool operator==(const McppAvailableFamily&) const = default;
};

struct McppTargetItem {
    std::string target;
    std::string note;
    std::string toolchain;
    std::string pin;
    std::string platform;
    std::string status;
    bool is_default = false;

    bool operator==(const McppTargetItem&) const = default;
};

struct McppToolchainSnapshot {
    std::string host;
    std::vector<McppToolchainItem> toolchains;
    std::vector<McppTargetItem> targets;
    std::vector<McppAvailableFamily> available_families;

    bool operator==(const McppToolchainSnapshot&) const = default;
};

struct McppIndexRepo {
    std::string name;
    std::string url;
    bool is_default = false;
    std::string state;
    std::string refreshed;
    std::string revision;
    std::string local_path;

    bool operator==(const McppIndexRepo&) const = default;
};

struct McppSearchPackage {
    std::string id;
    std::string ns;
    std::string name;
    std::string index_name;
    std::string description;
    std::string repo_url;
    std::vector<std::string> licenses;
    std::vector<std::string> versions;

    bool operator==(const McppSearchPackage&) const = default;
};

struct McppCacheKindSummary {
    std::string kind;
    std::size_t entry_count = 0;
    std::uint64_t total_bytes = 0;

    bool operator==(const McppCacheKindSummary&) const = default;
};

struct McppCacheEntry {
    std::string kind;
    std::string key;
    std::string label;
    std::string dir;
    std::uint64_t bytes = 0;
    std::size_t files = 0;
    std::int64_t accessed = 0;
    bool complete = true;

    bool operator==(const McppCacheEntry&) const = default;
};

struct McppCacheSnapshot {
    std::string root;
    std::size_t total_entries = 0;
    std::uint64_t total_bytes = 0;
    std::vector<McppCacheKindSummary> kind_summaries;
    std::vector<McppCacheEntry> top_entries;

    bool operator==(const McppCacheSnapshot&) const = default;
};

struct McppConfigInfo {
    std::string mirror = "auto";
    int cache_retention_days = 30;
    int build_keep_days = 3;
    std::string xlings_binary_mode = "bundled";
    std::string xlings_home_override;
    std::string upstream;
    std::string default_index;
    bool auto_refresh = true;
    int default_jobs = 0;
    std::string default_backend;
    std::string default_toolchain;
    std::string default_target;

    bool operator==(const McppConfigInfo&) const = default;
};

struct McppDoctorCheck {
    std::string section;
    std::string severity; // ok | warning | error | info
    std::string message;
    std::string help;

    bool operator==(const McppDoctorCheck&) const = default;
};

struct McppDoctorReport {
    std::string raw_output;
    std::vector<McppDoctorCheck> checks;
    std::size_t ok_count = 0;
    std::size_t warning_count = 0;
    std::size_t error_count = 0;
    bool has_package_home_warning = false;
    bool has_cache_warning = false;
    int exit_code = 0;

    bool operator==(const McppDoctorReport&) const = default;
};

} // namespace hxlings
