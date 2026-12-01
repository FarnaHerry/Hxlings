module hxlings.store;

import std;
import mcpplibs.os;
import huxerui;
import xlings.types;
import xlings.process;
import xlings.client;
import hxlings.mcpp.types;
import hxlings.mcpp.client;

using namespace huxerui;

namespace hxlings {

void XlingsStore::RefreshMcpp(TaskScope tasks, bool force) {
    if (skip_initial_refresh) return;
    if (loading_mcpp.Get()) return;
    if (!force && mcpp_loaded.Get()) return;

    loading_mcpp = true;
    auto self = shared_from_this();
    tasks.Launch([self]() -> Task<void> {
        McppOverviewSnapshot snap = co_await RunWorker([]() -> McppOverviewSnapshot {
            McppClient cli;
            McppOverviewSnapshot out;
            out.available = cli.IsAvailable();
            out.binary_path = cli.BinaryPath();
            if (out.available) {
                out.env = cli.QueryEnv();
                out.config = cli.QueryConfig(out.env);
                out.toolchains = cli.QueryToolchains();
                out.indexes = cli.QueryIndexes();

                if (!out.toolchains.host.empty() && out.env.host_triple.empty()) {
                    out.env.host_triple = out.toolchains.host;
                }
                for (const auto& tc : out.toolchains.toolchains) {
                    if (tc.is_default) {
                        out.env.default_toolchain = tc.Spec();
                        if (out.config.default_toolchain.empty()) {
                            out.config.default_toolchain = tc.Spec();
                        }
                        break;
                    }
                }
                if (out.env.default_target.empty()) {
                    out.env.default_target = out.config.default_target;
                }
            }
            return out;
        });

        self->mcpp_client_ = McppClient(snap.binary_path);
        self->mcpp_available = snap.available;
        self->mcpp_env = std::move(snap.env);
        self->mcpp_config = std::move(snap.config);
        self->mcpp_toolchains = std::move(snap.toolchains);
        self->mcpp_indexes = std::move(snap.indexes);
        self->loading_mcpp = false;
        self->mcpp_loaded = true;
    });
}

void XlingsStore::RefreshMcppCache(TaskScope tasks, bool force) {
    if (skip_initial_refresh) return;
    if (loading_mcpp_cache.Get()) return;
    if (!force && mcpp_cache_loaded.Get()) return;

    mcpp_cache_task_.Cancel();
    loading_mcpp_cache = true;
    auto self = shared_from_this();
    McppClient cli = mcpp_client_;
    if (!cli.IsAvailable()) cli.RefreshDiscoveredPath();

    mcpp_cache_task_ = tasks.Launch([self, cli]() -> Task<void> {
        McppCacheSnapshot snap = co_await RunWorker([cli]() -> McppCacheSnapshot {
            if (!cli.IsAvailable()) return {};
            return cli.QueryCacheSummary();
        });
        self->mcpp_cache = std::move(snap);
        self->mcpp_cache_loaded = true;
        self->loading_mcpp_cache = false;
    });
}

void XlingsStore::SearchMcppPackagesAsync(TaskScope tasks, std::string keyword, bool all_versions) {
    if (skip_initial_refresh) return;
    mcpp_search_task_.Cancel();

    if (keyword.empty()) {
        mcpp_search_results = std::vector<McppSearchPackage>{};
        has_searched_mcpp = false;
        searching_mcpp = false;
        return;
    }

    searching_mcpp = true;
    auto self = shared_from_this();
    McppClient cli = mcpp_client_;
    if (!cli.IsAvailable()) cli.RefreshDiscoveredPath();

    mcpp_search_task_ = tasks.Launch([self, cli, kw = std::move(keyword), all_versions]() -> Task<void> {
        auto ctrl = std::make_shared<ActiveProcessControl>();
        std::vector<McppSearchPackage> results = co_await RunWorker([cli, kw, all_versions, ctrl]() {
            if (!cli.IsAvailable()) return std::vector<McppSearchPackage>{};
            return cli.SearchPackages(kw, all_versions, ctrl);
        });
        self->mcpp_search_results = std::move(results);
        self->has_searched_mcpp = true;
        self->searching_mcpp = false;
    });
}

void XlingsStore::RunMcppDoctorAsync(TaskScope tasks, ToastHandle toast) {
    if (skip_initial_refresh) return;
    McppClient cli = mcpp_client_;
    if (!cli.IsAvailable()) cli.RefreshDiscoveredPath();

    running_mcpp_doctor = true;
    auto shared_report = std::make_shared<McppDoctorReport>();
    ExecuteOperation(
        tasks,
        toast,
        "诊断 mcpp 环境 (self doctor)",
        [cli, shared_report](auto on_ev, auto, auto ctrl) -> CommandOutcome {
            *shared_report = cli.QueryDoctor(std::move(on_ev), std::move(ctrl));
            CommandOutcome out;
            out.exit_code = shared_report->exit_code;
            out.raw_output = shared_report->raw_output;
            out.ok = (!shared_report->checks.empty() || shared_report->exit_code == 0);
            if (!out.ok) {
                out.error_message = "mcpp self doctor 未返回有效诊断结果";
            }
            return out;
        },
        [shared_report](const std::shared_ptr<XlingsStore>& s, TaskScope, const CommandOutcome&) {
            s->mcpp_doctor_report = *shared_report;
            s->running_mcpp_doctor = false;
        }
    );
}

void XlingsStore::InstallMcppViaXlingsAsync(TaskScope tasks, ToastHandle toast) {
    const XlingsClient xclient = client_;
    ExecuteOperation(
        tasks,
        toast,
        "通过 xlings 安装/更新 mcpp (xim:mcpp)",
        [xclient](auto on_ev, auto, auto ctrl) {
            return xclient.InstallPackages(
                {"xim:mcpp"}, true, true, std::string{}, false, std::move(on_ev), std::move(ctrl)
            );
        },
        [](const std::shared_ptr<XlingsStore>& s, TaskScope t, const CommandOutcome& out) {
            if (out.ok) {
                s->RefreshCore(t, true);
                s->RefreshMcpp(t, true);
            }
        }
    );
}

void XlingsStore::InstallMcppToolchainAsync(
    TaskScope tasks,
    ToastHandle toast,
    std::string family,
    std::string version
) {
    McppClient cli = mcpp_client_;
    if (!cli.IsAvailable()) cli.RefreshDiscoveredPath();
    const std::string label = version.empty() ? family : (family + "@" + version);
    ExecuteOperation(
        tasks,
        toast,
        "安装 mcpp 工具链: " + label,
        [cli, family = std::move(family), version = std::move(version)](auto on_ev, auto, auto ctrl) {
            return cli.InstallToolchain(family, version, std::move(on_ev), std::move(ctrl));
        },
        [](const std::shared_ptr<XlingsStore>& s, TaskScope t, const CommandOutcome& out) {
            if (out.ok) s->RefreshMcpp(t, true);
        }
    );
}

void XlingsStore::InstallMcppTargetAsync(
    TaskScope tasks,
    ToastHandle toast,
    std::string triple,
    std::string platform
) {
    McppClient cli = mcpp_client_;
    if (!cli.IsAvailable()) cli.RefreshDiscoveredPath();
    ExecuteOperation(
        tasks,
        toast,
        "安装 mcpp 目标平台: " + triple,
        [cli, triple = std::move(triple), platform = std::move(platform)](auto on_ev, auto, auto ctrl) {
            return cli.InstallTarget(triple, platform, std::move(on_ev), std::move(ctrl));
        },
        [](const std::shared_ptr<XlingsStore>& s, TaskScope t, const CommandOutcome& out) {
            if (out.ok) s->RefreshMcpp(t, true);
        }
    );
}

void XlingsStore::SetMcppDefaultToolchainAsync(TaskScope tasks, ToastHandle toast, std::string spec) {
    McppClient cli = mcpp_client_;
    if (!cli.IsAvailable()) cli.RefreshDiscoveredPath();
    ExecuteOperation(
        tasks,
        toast,
        "设置 mcpp 默认工具链: " + spec,
        [cli, spec = std::move(spec)](auto on_ev, auto, auto ctrl) {
            return cli.SetDefaultToolchain(spec, std::move(on_ev), std::move(ctrl));
        },
        [](const std::shared_ptr<XlingsStore>& s, TaskScope t, const CommandOutcome& out) {
            if (out.ok) s->RefreshMcpp(t, true);
        }
    );
}

void XlingsStore::SetMcppDefaultTargetAsync(TaskScope tasks, ToastHandle toast, std::string triple) {
    McppClient cli = mcpp_client_;
    if (!cli.IsAvailable()) cli.RefreshDiscoveredPath();
    const std::string label = triple.empty() ? std::string("主机默认") : triple;
    ExecuteOperation(
        tasks,
        toast,
        "设置 mcpp 默认目标: " + label,
        [cli, triple = std::move(triple)](auto on_ev, auto, auto ctrl) {
            return cli.SetDefaultTarget(triple, std::move(on_ev), std::move(ctrl));
        },
        [](const std::shared_ptr<XlingsStore>& s, TaskScope t, const CommandOutcome& out) {
            if (out.ok) s->RefreshMcpp(t, true);
        }
    );
}

void XlingsStore::RemoveMcppToolchainAsync(TaskScope tasks, ToastHandle toast, std::string spec) {
    McppClient cli = mcpp_client_;
    if (!cli.IsAvailable()) cli.RefreshDiscoveredPath();
    ExecuteOperation(
        tasks,
        toast,
        "卸载 mcpp 工具链: " + spec,
        [cli, spec = std::move(spec)](auto on_ev, auto, auto ctrl) {
            return cli.RemoveToolchain(spec, std::move(on_ev), std::move(ctrl));
        },
        [](const std::shared_ptr<XlingsStore>& s, TaskScope t, const CommandOutcome& out) {
            if (out.ok) s->RefreshMcpp(t, true);
        }
    );
}

void XlingsStore::RemoveMcppTargetAsync(TaskScope tasks, ToastHandle toast, std::string triple) {
    McppClient cli = mcpp_client_;
    if (!cli.IsAvailable()) cli.RefreshDiscoveredPath();
    ExecuteOperation(
        tasks,
        toast,
        "卸载 mcpp 目标平台: " + triple,
        [cli, triple = std::move(triple)](auto on_ev, auto, auto ctrl) {
            return cli.RemoveTarget(triple, std::move(on_ev), std::move(ctrl));
        },
        [](const std::shared_ptr<XlingsStore>& s, TaskScope t, const CommandOutcome& out) {
            if (out.ok) s->RefreshMcpp(t, true);
        }
    );
}

void XlingsStore::AddMcppIndexAsync(TaskScope tasks, ToastHandle toast, std::string name, std::string url) {
    McppClient cli = mcpp_client_;
    if (!cli.IsAvailable()) cli.RefreshDiscoveredPath();
    ExecuteOperation(
        tasks,
        toast,
        "添加 mcpp 索引仓库: " + name,
        [cli, name = std::move(name), url = std::move(url)](auto on_ev, auto, auto ctrl) {
            return cli.AddIndex(name, url, std::move(on_ev), std::move(ctrl));
        },
        [](const std::shared_ptr<XlingsStore>& s, TaskScope t, const CommandOutcome& out) {
            if (out.ok) s->RefreshMcpp(t, true);
        }
    );
}

void XlingsStore::RemoveMcppIndexAsync(TaskScope tasks, ToastHandle toast, std::string name) {
    McppClient cli = mcpp_client_;
    if (!cli.IsAvailable()) cli.RefreshDiscoveredPath();
    ExecuteOperation(
        tasks,
        toast,
        "移除 mcpp 索引仓库: " + name,
        [cli, name = std::move(name)](auto on_ev, auto, auto ctrl) {
            return cli.RemoveIndex(name, std::move(on_ev), std::move(ctrl));
        },
        [](const std::shared_ptr<XlingsStore>& s, TaskScope t, const CommandOutcome& out) {
            if (out.ok) s->RefreshMcpp(t, true);
        }
    );
}

void XlingsStore::UpdateMcppIndexAsync(TaskScope tasks, ToastHandle toast, std::string name) {
    McppClient cli = mcpp_client_;
    if (!cli.IsAvailable()) cli.RefreshDiscoveredPath();
    const std::string title = name.empty() ? std::string("更新全部 mcpp 索引仓库") : ("更新 mcpp 索引: " + name);
    ExecuteOperation(
        tasks,
        toast,
        title,
        [cli, name = std::move(name)](auto on_ev, auto, auto ctrl) {
            return cli.UpdateIndex(name, std::move(on_ev), std::move(ctrl));
        },
        [](const std::shared_ptr<XlingsStore>& s, TaskScope t, const CommandOutcome& out) {
            if (out.ok) s->RefreshMcpp(t, true);
        }
    );
}

void XlingsStore::RunMcppCacheGcAsync(
    TaskScope tasks,
    ToastHandle toast,
    std::string max_size,
    std::string older_than,
    bool dry_run
) {
    McppClient cli = mcpp_client_;
    if (!cli.IsAvailable()) cli.RefreshDiscoveredPath();
    ExecuteOperation(
        tasks,
        toast,
        dry_run ? "预演 mcpp 构建缓存 GC" : "回收 mcpp 构建缓存 (GC)",
        [cli, max_size = std::move(max_size), older_than = std::move(older_than), dry_run](auto on_ev, auto, auto ctrl) {
            return cli.RunCacheGc(max_size, older_than, dry_run, std::move(on_ev), std::move(ctrl));
        },
        [dry_run](const std::shared_ptr<XlingsStore>& s, TaskScope t, const CommandOutcome& out) {
            if (out.ok && !dry_run) s->RefreshMcppCache(t, true);
        }
    );
}

void XlingsStore::RunMcppCachePruneAsync(TaskScope tasks, ToastHandle toast, std::string older_than) {
    McppClient cli = mcpp_client_;
    if (!cli.IsAvailable()) cli.RefreshDiscoveredPath();
    ExecuteOperation(
        tasks,
        toast,
        "清理过期 mcpp 缓存 (" + older_than + ")",
        [cli, older_than = std::move(older_than)](auto on_ev, auto, auto ctrl) {
            return cli.RunCachePrune(older_than, std::move(on_ev), std::move(ctrl));
        },
        [](const std::shared_ptr<XlingsStore>& s, TaskScope t, const CommandOutcome& out) {
            if (out.ok) s->RefreshMcppCache(t, true);
        }
    );
}

void XlingsStore::RunMcppCacheCleanAsync(TaskScope tasks, ToastHandle toast, std::string mode) {
    McppClient cli = mcpp_client_;
    if (!cli.IsAvailable()) cli.RefreshDiscoveredPath();
    ExecuteOperation(
        tasks,
        toast,
        "清空 mcpp 缓存 (--" + mode + ")",
        [cli, mode = std::move(mode)](auto on_ev, auto, auto ctrl) {
            return cli.RunCacheClean(mode, std::move(on_ev), std::move(ctrl));
        },
        [](const std::shared_ptr<XlingsStore>& s, TaskScope t, const CommandOutcome& out) {
            if (out.ok) s->RefreshMcppCache(t, true);
        }
    );
}

void XlingsStore::RunMcppCacheVerifyAsync(TaskScope tasks, ToastHandle toast) {
    McppClient cli = mcpp_client_;
    if (!cli.IsAvailable()) cli.RefreshDiscoveredPath();
    ExecuteOperation(
        tasks,
        toast,
        "校验 mcpp 构建缓存完整性",
        [cli](auto on_ev, auto, auto ctrl) {
            return cli.RunCacheVerify(std::move(on_ev), std::move(ctrl));
        },
        [](const std::shared_ptr<XlingsStore>&, TaskScope, const CommandOutcome&) {}
    );
}

void XlingsStore::SetMcppSelfConfigAsync(
    TaskScope tasks,
    ToastHandle toast,
    std::string mirror,
    std::optional<int> cache_days,
    std::optional<int> keep_days
) {
    McppClient cli = mcpp_client_;
    if (!cli.IsAvailable()) cli.RefreshDiscoveredPath();
    ExecuteOperation(
        tasks,
        toast,
        "更新 mcpp 全局配置",
        [cli, mirror = std::move(mirror), cache_days, keep_days](auto on_ev, auto, auto ctrl) {
            return cli.SetSelfConfig(mirror, cache_days, keep_days, std::move(on_ev), std::move(ctrl));
        },
        [](const std::shared_ptr<XlingsStore>& s, TaskScope t, const CommandOutcome& out) {
            if (out.ok) s->RefreshMcpp(t, true);
        }
    );
}

void XlingsStore::RunMcppSelfInitAsync(TaskScope tasks, ToastHandle toast, std::string home_path, bool force) {
    McppClient cli = mcpp_client_;
    if (!cli.IsAvailable()) cli.RefreshDiscoveredPath();
    ExecuteOperation(
        tasks,
        toast,
        force ? "强制初始化/修复 mcpp 沙箱" : "初始化/修复 mcpp 沙箱",
        [cli, home_path = std::move(home_path), force](auto on_ev, auto, auto ctrl) {
            return cli.RunSelfInit(home_path, force, std::move(on_ev), std::move(ctrl));
        },
        [](const std::shared_ptr<XlingsStore>& s, TaskScope t, const CommandOutcome& out) {
            if (out.ok) s->RefreshMcpp(t, true);
        }
    );
}

void XlingsStore::RunMcppStoreDedupeAsync(TaskScope tasks, ToastHandle toast, bool apply) {
    McppClient cli = mcpp_client_;
    if (!cli.IsAvailable()) cli.RefreshDiscoveredPath();
    ExecuteOperation(
        tasks,
        toast,
        apply ? "应用 mcpp 上游载荷去重" : "预览 mcpp 上游载荷去重",
        [cli, apply](auto on_ev, auto, auto ctrl) {
            return cli.RunStoreDedupe(apply, std::move(on_ev), std::move(ctrl));
        },
        [](const std::shared_ptr<XlingsStore>& s, TaskScope, const CommandOutcome& out) {
            if (!out.raw_output.empty()) {
                s->mcpp_store_dedupe_output = out.raw_output;
            }
        }
    );
}

void XlingsStore::RepairMcppPrivateXlingsAsync(TaskScope tasks, ToastHandle toast) {
    McppClient cli = mcpp_client_;
    if (!cli.IsAvailable()) cli.RefreshDiscoveredPath();
    const McppEnvInfo cur_env = mcpp_env.Get();
    ExecuteOperation(
        tasks,
        toast,
        "修复 mcpp 私有 xlings 环境 (doctor --fix)",
        [cli, cur_env](auto on_ev, auto, auto ctrl) {
            return cli.RepairPrivateXlingsHome(cur_env, std::move(on_ev), std::move(ctrl));
        },
        [](const std::shared_ptr<XlingsStore>& s, TaskScope t, const CommandOutcome& out) {
            if (out.ok) {
                s->RefreshMcpp(t, true);
            }
        }
    );
}

bool XlingsStore::OpenMcppDirectory(const std::string& path_utf8) {
    if (path_utf8.empty()) return false;
    if (skip_initial_refresh) return true;
    const std::filesystem::path dir = mcpplibs::os::fs::from_utf8(path_utf8);
    std::error_code ec;
    if (!std::filesystem::exists(dir, ec)) return false;
    return OpenLocalPath(dir);
}

} // namespace hxlings
