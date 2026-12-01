#include <cassert>
#include <iostream>
#include <string>
#include <vector>

import hxlings.mcpp.types;
import hxlings.mcpp.client;

using namespace hxlings;

namespace {

void TestEnvParsing() {
    constexpr const char* kEnvJson = R"json({
  "data": {
    "buildCache": "/home/dev/.mcpp/build-cache/v1",
    "config": "/home/dev/.mcpp/config.toml",
    "defaultToolchain": "gcc@16.2.0",
    "engineModules": "/home/dev/.mcpp/engine/2026.11.27.1/modules",
    "homeSource": "user",
    "initialized": true,
    "mcppHome": "/home/dev/.mcpp",
    "mcppVersion": "2026.11.27.1",
    "originalHome": "/home/dev/.mcpp",
    "program": "/home/dev/.xlings/data/xpkgs/xim-x-mcpp/2026.11.27.1/bin/mcpp",
    "registry": "/home/dev/.mcpp/registry",
    "xlingsBinary": "/home/dev/.mcpp/registry/bin/xlings",
    "xlingsHome": "/home/dev/.mcpp/registry"
  },
  "kind": "mcpp.env"
})json";

    constexpr const char* kEnvText = R"(MCPP_HOME           = /home/dev/.mcpp
xlings binary       = /home/dev/.mcpp/registry/bin/xlings
xlings pinned       = 2026.11.23.1
xlings home         = /home/dev/.mcpp/registry
config              = /home/dev/.mcpp/config.toml
build cache         = /home/dev/.mcpp/build-cache/v1
meta cache          = /home/dev/.mcpp/cache
default toolchain   = llvm@22.1.8

Toolchain       = gcc 16.2.1 (x86_64-redhat-linux)
std module src  = /usr/include/c++/16/bits/std.cc
)";

    McppEnvInfo env = ParseMcppEnvJson(kEnvJson);
    assert(env.initialized);
    assert(env.mcpp_version == "2026.11.27.1");
    assert(env.mcpp_home == "/home/dev/.mcpp");
    assert(env.xlings_binary == "/home/dev/.mcpp/registry/bin/xlings");
    assert(env.default_toolchain == "gcc@16.2.0");

    ParseMcppEnvTextOverlay(kEnvText, env);
    assert(env.xlings_pinned == "2026.11.23.1");
    assert(env.meta_cache_dir == "/home/dev/.mcpp/cache");
    assert(env.default_toolchain == "llvm@22.1.8");
    assert(env.host_compiler == "gcc 16.2.1 (x86_64-redhat-linux)");
    assert(env.std_module_src == "/usr/include/c++/16/bits/std.cc");
}

void TestConfigTomlAndSelfConfig() {
    constexpr const char* kToml = R"toml(
# mcpp global config
[xlings]
binary = "bundled"
home   = ""
upstream = "/opt/mcpp-shared"

[index]
default = "mcpplibs"
auto_refresh = false

[cache]
unused_days = 45

[build]
default_jobs    = 8
default_backend = "ninja"
keep_days       = 7

[toolchain]
default_target = "x86_64-linux-musl"
default = "llvm@22.1.8"
)toml";

    McppConfigInfo cfg = ParseMcppConfigToml(kToml);
    assert(cfg.xlings_binary_mode == "bundled");
    assert(cfg.upstream == "/opt/mcpp-shared");
    assert(cfg.default_index == "mcpplibs");
    assert(!cfg.auto_refresh);
    assert(cfg.cache_retention_days == 45);
    assert(cfg.default_jobs == 8);
    assert(cfg.default_backend == "ninja");
    assert(cfg.build_keep_days == 7);
    assert(cfg.default_toolchain == "llvm@22.1.8");
    assert(cfg.default_target == "x86_64-linux-musl");

    constexpr const char* kSelfCfgOut = R"(        Home /home/dev/.mcpp
   Retention build cache: entries unused for 14 days ([cache] unused_days); a project's build directories: unused for 5 days ([build] keep_days)
{
  "mirror": "CN"
}
)";
    ParseMcppSelfConfigOutput(kSelfCfgOut, cfg);
    assert(cfg.mirror == "CN");
    assert(cfg.cache_retention_days == 14);
    assert(cfg.build_keep_days == 5);
}

void TestToolchainAndTargetsParsing() {
    constexpr const char* kTcJson = R"json({
  "data": {
    "host": "x86_64-linux-gnu",
    "toolchains": [
      {
        "availableRevision": 1,
        "default": false,
        "family": "gcc",
        "installedRevision": 0,
        "usable": true,
        "version": "16.1.0"
      },
      {
        "availableRevision": 1,
        "default": true,
        "family": "llvm",
        "installedRevision": 1,
        "usable": true,
        "version": "22.1.8"
      }
    ],
    "targets": [
      {
        "default": true,
        "note": "host",
        "pin": "",
        "platform": null,
        "status": "installed",
        "target": "x86_64-linux-gnu",
        "toolchain": "llvm 22.1.8"
      },
      {
        "default": false,
        "note": "PE, static, cross",
        "pin": "gcc@16.2.0",
        "platform": null,
        "status": "available",
        "target": "x86_64-windows-gnu",
        "toolchain": "gcc 16.2.0"
      }
    ]
  },
  "kind": "mcpp.toolchain.list"
})json";

    McppToolchainSnapshot snap = ParseMcppToolchainListJson(kTcJson);
    assert(snap.host == "x86_64-linux-gnu");
    assert(snap.toolchains.size() == 2);
    assert(snap.toolchains[0].Spec() == "gcc@16.1.0");
    assert(snap.toolchains[0].HasRevisionUpdate());
    assert(!snap.toolchains[0].is_default);
    assert(snap.toolchains[1].Spec() == "llvm@22.1.8");
    assert(!snap.toolchains[1].HasRevisionUpdate());
    assert(snap.toolchains[1].is_default);
    assert(snap.targets.size() == 2);
    assert(snap.targets[0].target == "x86_64-linux-gnu");
    assert(snap.targets[0].is_default);
    assert(snap.targets[1].status == "available");

    constexpr const char* kAvailText = R"(
Available toolchains (run `mcpp toolchain install <family> <version>`):
     gcc 17.0.0-20261108 / 16.2.0 / 15.1.0
     llvm 23.1.6 / 23.1.3 / 20.1.7
)";
    const auto avail = ParseMcppAvailableToolchainsText(kAvailText);
    assert(avail.size() == 2);
    assert(avail[0].family == "gcc");
    assert(avail[0].versions.size() == 3);
    assert(avail[0].versions[1] == "16.2.0");
    assert(avail[1].family == "llvm");
    assert(avail[1].versions[0] == "23.1.6");
}

void TestIndexAndSearchParsing() {
    constexpr const char* kIdxJson = R"json({
  "data": {
    "registries": [
      {"default": false, "name": "xim", "url": "https://github.com/openxlings/xim-pkgindex.git"},
      {"default": true, "name": "mcpplibs", "url": "https://github.com/mcpplibs/mcpp-index.git"}
    ]
  },
  "kind": "mcpp.index"
})json";

    constexpr const char* kStatusText = R"(
  index      state    refreshed    revision     path
  xim        stale    14h ago      3c564827     /home/dev/.mcpp/registry/data/xim-pkgindex
  mcpplibs   fresh    2m ago       f48f348      /home/dev/.mcpp/indices/mcpplibs

  Up to date locally.
)";

    auto repos = ParseMcppIndexListJson(kIdxJson);
    assert(repos.size() == 2);
    assert(repos[1].name == "mcpplibs" && repos[1].is_default);
    MergeMcppIndexStatusText(kStatusText, repos);
    assert(repos[0].state == "stale");
    assert(repos[0].refreshed == "14h ago");
    assert(repos[0].revision == "3c564827");
    assert(repos[1].state == "fresh");
    assert(repos[1].local_path == "/home/dev/.mcpp/indices/mcpplibs");

    constexpr const char* kSearchOut = R"(    Updating package index (auto-refresh)
    Updating package index xim done in 2.6s
{
  "data": {
    "keyword": "huxerui",
    "packages": [
      {
        "description": "Archive library for HuxerUI",
        "id": "huxerui:archive",
        "index": "mcpplibs",
        "licenses": ["MIT"],
        "name": "archive",
        "namespace": "huxerui",
        "repo": "https://github.com/HuxerUI/Lib-Archive",
        "versions": ["0.1.1", "0.1.0"]
      }
    ]
  },
  "kind": "mcpp.search"
})";

    const auto pkgs = ParseMcppSearchJson(kSearchOut);
    assert(pkgs.size() == 1);
    assert(pkgs[0].id == "huxerui:archive");
    assert(pkgs[0].ns == "huxerui");
    assert(pkgs[0].versions.size() == 2);
    assert(pkgs[0].licenses.size() == 1 && pkgs[0].licenses[0] == "MIT");
}

void TestCacheAndDoctorParsing() {
    constexpr const char* kCacheJson = R"json({
  "data": {
    "root": "/home/dev/.mcpp/build-cache/v1",
    "entries": [
      {"accessed": 1700000000, "bytes": 1048576, "complete": true, "dir": "/a", "files": 4, "key": "k1", "kind": "pkg", "label": "huxerui@0.5.0"},
      {"accessed": 1700001000, "bytes": 31457280, "complete": true, "dir": "/b", "files": 2, "key": "k2", "kind": "std", "label": "std-llvm-22"},
      {"accessed": 1700002000, "bytes": 524288, "complete": false, "dir": "/c", "files": 1, "key": "k3", "kind": "pkg", "label": "os@0.4.5"}
    ]
  },
  "kind": "mcpp.cache"
})json";

    const McppCacheSnapshot cache = ParseMcppCacheListJson(kCacheJson, 2);
    assert(cache.root == "/home/dev/.mcpp/build-cache/v1");
    assert(cache.total_entries == 3);
    assert(cache.total_bytes == 1048576ULL + 31457280ULL + 524288ULL);
    assert(cache.kind_summaries.size() == 2);
    assert(cache.kind_summaries[0].kind == "std");
    assert(cache.kind_summaries[1].kind == "pkg" && cache.kind_summaries[1].entry_count == 2);
    assert(cache.top_entries.size() == 2);
    assert(cache.top_entries[0].key == "k2");

    constexpr const char* kDoctorOut = R"(        Home /home/dev/.mcpp
     Network xim GLOBAL raw.githubusercontent.com: reachable
     Network mcpplibs CN raw.gitcode.com: unreachable
    Checking toolchain
          ok clang 22.1.8
    Checking package home
warning: 97 record(s) in mcpp's package home point at nothing
  help: xlings self doctor --fix repairs them
    Checking cache health
warning: build cache occupies 7.7 GiB (`mcpp cache gc --max-size 4GiB` to collect)
error: missing ninja binary
)";

    const McppDoctorReport doc = ParseMcppDoctorOutput(kDoctorOut, 1);
    assert(doc.ok_count == 2);
    assert(doc.warning_count == 3);
    assert(doc.error_count == 1);
    assert(doc.has_package_home_warning);
    assert(doc.has_cache_warning);
    assert(doc.checks.size() >= 6);

    assert(FormatMcppByteSize(512) == "512 B");
    assert(FormatMcppByteSize(2048) == "2.0 KiB");
    assert(FormatMcppByteSize(3ULL * 1024 * 1024) == "3.0 MiB");
    assert(FormatMcppRelativeAge(1000, 1030) == "刚刚");
    assert(FormatMcppRelativeAge(1000, 4600) == "1 小时前");
}

} // namespace

int main() {
    TestEnvParsing();
    TestConfigTomlAndSelfConfig();
    TestToolchainAndTargetsParsing();
    TestIndexAndSearchParsing();
    TestCacheAndDoctorParsing();
    std::cout << "mcpp_client_test passed." << std::endl;
    return 0;
}
