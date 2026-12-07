module hxlings.store;

import std;
import mcpplibs.os;
import huxerui;
import xlings.types;
import xlings.parser;
import xlings.process;
import xlings.client;
import hxlings.theme;
import hxlings.settings;
import hxlings.updater;
import hxlings.single_instance;
import hxlings.luban.types;
import hxlings.luban.client;
import hxlings.luban.stack;

using namespace huxerui;

namespace hxlings {

void XlingsStore::RunScriptAsync(
    TaskScope tasks,
    ToastHandle toast,
    std::string script_file,
    std::vector<std::string> script_args
) {
    if (script_file.empty()) {
        toast.Show("请输入脚本路径");
        return;
    }
    if (running_script.Get()) {
        toast.Show("脚本正在执行中");
        return;
    }
    running_script = true;
    script_output = std::string{"正在运行脚本: " + script_file + "\n"};
    auto self = shared_from_this();
    const XlingsClient client = client_;
    tasks.Launch([self, client, toast, script_file, script_args = std::move(script_args)]() mutable -> Task<void> {
        CommandOutcome out = co_await RunWorker([client, script_file, script_args = std::move(script_args)]() {
            return client.RunScript(script_file, script_args);
        });
        std::string rendered = out.raw_output;
        if (!out.ok && !out.error_message.empty()) {
            if (!rendered.empty() && rendered.back() != '\n') rendered.push_back('\n');
            rendered += "[exit " + std::to_string(out.exit_code) + "] " + out.error_message;
        }
        self->script_output = rendered.empty() ? std::string{"(脚本完成，无输出)"} : std::move(rendered);
        self->running_script = false;
        toast.Show(out.ok ? "脚本运行完成" : ("脚本退出码 " + std::to_string(out.exit_code)));
    });
}

void XlingsStore::SetConfigThemeAsync(TaskScope tasks, ToastHandle toast, std::string theme_name) {
    const XlingsClient client = client_;
    ExecuteOperation(
        tasks,
        toast,
        "设置 CLI 主题 -> " + theme_name,
        [client, theme_name](auto, auto on_line, auto ctrl) {
            return client.SetConfigTheme(theme_name, std::move(on_line), std::move(ctrl));
        },
        [](const std::shared_ptr<XlingsStore>& s, TaskScope t, const CommandOutcome&) {
            s->RefreshXlingsConfig(t, true);
            s->RefreshConfigThemes(t, true);
        }
    );
}

void XlingsStore::SetConfigRuntimeAsync(TaskScope tasks, ToastHandle toast, std::string runtime_spec) {
    const XlingsClient client = client_;
    ExecuteOperation(
        tasks,
        toast,
        "设置默认运行时 -> " + runtime_spec,
        [client, runtime_spec](auto, auto on_line, auto ctrl) {
            return client.SetConfigRuntime(runtime_spec, std::move(on_line), std::move(ctrl));
        },
        [](const std::shared_ptr<XlingsStore>& s, TaskScope t, const CommandOutcome&) {
            s->RefreshXlingsConfig(t, true);
        }
    );
}

void XlingsStore::AddArchiveDirAsync(TaskScope tasks, ToastHandle toast, std::string dir_path) {
    const XlingsClient client = client_;
    ExecuteOperation(
        tasks,
        toast,
        "添加离线归档目录",
        [client, dir_path](auto, auto on_line, auto ctrl) {
            return client.AddArchiveDir(dir_path, std::move(on_line), std::move(ctrl));
        },
        [](const std::shared_ptr<XlingsStore>& s, TaskScope t, const CommandOutcome&) {
            s->RefreshXlingsConfig(t, true);
        }
    );
}

void XlingsStore::RemoveArchiveDirAsync(TaskScope tasks, ToastHandle toast, std::string dir_path) {
    const XlingsClient client = client_;
    ExecuteOperation(
        tasks,
        toast,
        "移除离线归档目录",
        [client, dir_path](auto, auto on_line, auto ctrl) {
            return client.RemoveArchiveDir(dir_path, std::move(on_line), std::move(ctrl));
        },
        [](const std::shared_ptr<XlingsStore>& s, TaskScope t, const CommandOutcome&) {
            s->RefreshXlingsConfig(t, true);
        }
    );
}

void XlingsStore::ClearLocalXpkgsAsync(TaskScope tasks, ToastHandle toast, std::string mode) {
    const XlingsClient client = client_;
    const std::string title = (mode == "all")
        ? "清空所有本地配方"
        : (mode == "refused" ? "清理被拒本地配方" : "清理过期本地配方");
    ExecuteOperation(
        tasks,
        toast,
        title,
        [client, mode](auto, auto on_line, auto ctrl) {
            return client.ClearLocalXpkgs(mode, std::move(on_line), std::move(ctrl));
        },
        [](const std::shared_ptr<XlingsStore>& s, TaskScope t, const CommandOutcome&) {
            s->RefreshIndexes(t, true);
        }
    );
}

void XlingsStore::RunSelfMigrateAsync(TaskScope tasks, ToastHandle toast) {
    const XlingsClient client = client_;
    ExecuteOperation(
        tasks,
        toast,
        "迁移旧目录布局 (self migrate)",
        [client](auto, auto on_line, auto ctrl) {
            return client.RunSelfMigrate(std::move(on_line), std::move(ctrl));
        },
        [](const std::shared_ptr<XlingsStore>& s, TaskScope t, const CommandOutcome&) {
            s->RefreshCore(t, true);
            if (s->xlings_config_loaded.Get()) s->RefreshXlingsConfig(t, true);
        }
    );
}

void XlingsStore::RunSelfInitAsync(TaskScope tasks, ToastHandle toast, std::string home_dir, bool force) {
    const XlingsClient client = client_;
    ExecuteOperation(
        tasks,
        toast,
        "初始化 xlings 目录 (self init)",
        [client, home_dir, force](auto, auto on_line, auto ctrl) {
            return client.RunSelfInit(home_dir, force, std::move(on_line), std::move(ctrl));
        },
        [](const std::shared_ptr<XlingsStore>& s, TaskScope t, const CommandOutcome&) {
            s->RefreshCore(t, true);
            if (s->xlings_config_loaded.Get()) s->RefreshXlingsConfig(t, true);
        }
    );
}

void XlingsStore::SetMirrorAsync(TaskScope tasks, ToastHandle toast, std::string mirror) {
    const XlingsClient client = client_;
    ExecuteOperation(
        tasks,
        toast,
        "设置镜像源 -> " + mirror,
        [client, mirror](auto, auto on_line, auto ctrl) {
            return client.SetConfigMirror(mirror, std::move(on_line), std::move(ctrl));
        },
        [](const std::shared_ptr<XlingsStore>& s, TaskScope t, const CommandOutcome&) {
            s->RefreshXlingsConfig(t, true);
        }
    );
}

void XlingsStore::SetLangAsync(TaskScope tasks, ToastHandle toast, std::string lang) {
    const XlingsClient client = client_;
    ExecuteOperation(
        tasks,
        toast,
        "设置语言 -> " + lang,
        [client, lang](auto, auto on_line, auto ctrl) {
            return client.SetConfigLang(lang, std::move(on_line), std::move(ctrl));
        },
        [](const std::shared_ptr<XlingsStore>& s, TaskScope t, const CommandOutcome&) {
            s->RefreshXlingsConfig(t, true);
        }
    );
}

void XlingsStore::SetUiModeAsync(TaskScope tasks, ToastHandle toast, std::string mode) {
    const XlingsClient client = client_;
    ExecuteOperation(
        tasks,
        toast,
        "设置 CLI 界面模式 -> " + mode,
        [client, mode](auto, auto on_line, auto ctrl) {
            return client.SetConfigUiMode(mode, std::move(on_line), std::move(ctrl));
        },
        [](const std::shared_ptr<XlingsStore>& s, TaskScope t, const CommandOutcome&) {
            s->RefreshXlingsConfig(t, true);
        }
    );
}

void XlingsStore::SetInteractiveAsync(TaskScope tasks, ToastHandle toast, bool enabled) {
    const XlingsClient client = client_;
    ExecuteOperation(
        tasks,
        toast,
        std::string("设置交互模式 -> ") + (enabled ? "开启" : "关闭"),
        [client, enabled](auto, auto on_line, auto ctrl) {
            return client.SetConfigInteractive(enabled, std::move(on_line), std::move(ctrl));
        },
        [](const std::shared_ptr<XlingsStore>& s, TaskScope t, const CommandOutcome&) {
            s->RefreshXlingsConfig(t, true);
        }
    );
}

void XlingsStore::RunDoctorAsync(TaskScope tasks, ToastHandle toast, bool deep, bool fix, bool dry_run, bool isolation) {
    const XlingsClient client = client_;
    std::string title = "环境诊断 (self doctor)";
    if (fix && dry_run) title = "预演修复 (doctor --fix --dry-run)";
    else if (fix) title = "执行修复 (doctor --fix)";
    else if (isolation) title = "沙箱隔离检查 (doctor --isolation)";
    else if (deep) title = "深度诊断 (doctor --deep)";

    ExecuteOperation(
        tasks,
        toast,
        title,
        [client, deep, fix, dry_run, isolation](auto, auto on_line, auto ctrl) {
            return client.RunDoctor(deep, fix, dry_run, isolation, std::move(on_line), std::move(ctrl));
        },
        [fix, dry_run](const std::shared_ptr<XlingsStore>& s, TaskScope t, const CommandOutcome& out) {
            if (!out.raw_output.empty()) {
                s->doctor_output = out.raw_output;
            } else if (!out.error_message.empty()) {
                s->doctor_output = out.error_message;
            } else if (!out.status_message.empty()) {
                s->doctor_output = out.status_message;
            }
            if (fix && !dry_run) {
                s->RefreshCore(t, true);
                if (s->xlings_config_loaded.Get()) s->RefreshXlingsConfig(t, true);
            }
        }
    );
}

void XlingsStore::RunSelfCleanAsync(TaskScope tasks, ToastHandle toast, bool dry_run) {
    const XlingsClient client = client_;
    ExecuteOperation(
        tasks,
        toast,
        dry_run ? "缓存清理预演 (self clean --dry-run)" : "清理缓存 (self clean)",
        [client, dry_run](auto, auto on_line, auto ctrl) {
            return client.RunSelfClean(dry_run, std::move(on_line), std::move(ctrl));
        },
        [dry_run](const std::shared_ptr<XlingsStore>& s, TaskScope t, const CommandOutcome& out) {
            s->clean_output = out.raw_output;
            if (!dry_run) {
                s->RefreshCore(t, true);
                if (s->xlings_config_loaded.Get()) s->RefreshXlingsConfig(t, true);
            }
        }
    );
}

void XlingsStore::RunSelfUpdateAsync(TaskScope tasks, ToastHandle toast) {
    const XlingsClient client = client_;
    ExecuteOperation(
        tasks,
        toast,
        "更新 xlings 自身 (self update)",
        [client](auto, auto on_line, auto ctrl) {
            return client.RunSelfUpdate(std::move(on_line), std::move(ctrl));
        },
        [](const std::shared_ptr<XlingsStore>& s, TaskScope t, const CommandOutcome&) {
            s->RefreshCore(t, true);
            if (s->xlings_config_loaded.Get()) s->RefreshXlingsConfig(t, true);
        }
    );
}

void XlingsStore::CommitProfileAsync(TaskScope tasks, ToastHandle toast, std::string reason) {
    const XlingsClient client = client_;
    ExecuteOperation(
        tasks,
        toast,
        "提交 Profile 代际快照",
        [client, reason](auto, auto on_line, auto ctrl) {
            return client.CommitProfile(reason, std::move(on_line), std::move(ctrl));
        },
        [](const std::shared_ptr<XlingsStore>& s, TaskScope t, const CommandOutcome&) {
            s->RefreshProfiles(t, true);
        }
    );
}

void XlingsStore::RollbackProfileAsync(TaskScope tasks, ToastHandle toast, std::string generation) {
    const XlingsClient client = client_;
    ExecuteOperation(
        tasks,
        toast,
        "回滚 Profile -> " + generation,
        [client, generation](auto, auto on_line, auto ctrl) {
            return client.RollbackProfile(generation, std::move(on_line), std::move(ctrl));
        },
        [](const std::shared_ptr<XlingsStore>& s, TaskScope t, const CommandOutcome&) {
            s->RefreshProfiles(t, true);
            s->RefreshCore(t, true);
        }
    );
}

void XlingsStore::LoadSelfLogTrace(TaskScope tasks, std::string trace) {
    self_log_trace_task_.Cancel();
    self_log_trace_id = trace;
    if (trace.empty()) {
        self_log_trace_detail = std::string{};
        loading_self_log_trace = false;
        return;
    }
    if (skip_initial_refresh) {
        if (self_log_trace_detail.Get().empty()) {
            self_log_trace_detail = "00:00:00  ▸ xlings self log " + trace + "\n00:00:01  exit 0\n";
        }
        loading_self_log_trace = false;
        return;
    }

    loading_self_log_trace = true;
    self_log_trace_detail = std::string{};
    const XlingsClient client = client_;
    std::weak_ptr<XlingsStore> weak_self = shared_from_this();
    self_log_trace_task_ = tasks.Launch([weak_self, client, trace = std::move(trace)]() -> Task<void> {
        std::string detail = co_await RunWorker([client, trace]() {
            return client.QuerySelfLogTrace(trace);
        });
        if (auto self = weak_self.lock()) {
            self->self_log_trace_detail = detail.empty() ? std::string("（无详细 trace 记录）") : std::move(detail);
            self->loading_self_log_trace = false;
        }
    });
}

void XlingsStore::RefreshXlingsLogs(TaskScope tasks, bool force) {
    if (skip_initial_refresh) return;
    if (!force && (xlings_logs_loaded.Get() || loading_xlings_logs.Get())) return;

    xlings_logs_task_.Cancel();
    loading_xlings_logs = true;

    const std::string xlings_home = env.Get().xlings_home;
    const std::string prev_selected = selected_xlings_log_path.Get();
    std::weak_ptr<XlingsStore> weak_self = shared_from_this();

    struct LogsScanResult {
        std::string dir_utf8;
        std::vector<XlingsLogFileEntry> files;
        std::string selected_path;
        std::string content;
    };

    xlings_logs_task_ = tasks.Launch([weak_self, xlings_home, prev_selected]() -> Task<void> {
        LogsScanResult res = co_await RunWorker([xlings_home, prev_selected]() {
            LogsScanResult out;
            const std::filesystem::path dir = ResolveXlingsLogsDir(xlings_home);
            out.dir_utf8 = mcpplibs::os::fs::utf8(dir);
            out.files = ListXlingsLogFiles(dir, 40);

            if (!out.files.empty()) {
                bool keep_prev = false;
                if (!prev_selected.empty()) {
                    for (const auto& f : out.files) {
                        if (f.full_path == prev_selected) {
                            keep_prev = true;
                            break;
                        }
                    }
                }
                out.selected_path = keep_prev ? prev_selected : out.files.front().full_path;
                out.content = ReadXlingsLogFileTail(mcpplibs::os::fs::from_utf8(out.selected_path));
            }
            return out;
        });

        if (auto self = weak_self.lock()) {
            self->xlings_logs_dir = std::move(res.dir_utf8);
            self->xlings_log_files = std::move(res.files);
            self->selected_xlings_log_path = std::move(res.selected_path);
            self->selected_xlings_log_content = std::move(res.content);
            self->xlings_logs_loaded = true;
            self->loading_xlings_logs = false;
        }
    });
}

void XlingsStore::SelectXlingsLogFile(TaskScope tasks, std::string full_path) {
    xlings_log_content_task_.Cancel();
    selected_xlings_log_path = full_path;
    if (full_path.empty()) {
        selected_xlings_log_content = std::string{};
        loading_xlings_log_content = false;
        return;
    }
    if (skip_initial_refresh) {
        loading_xlings_log_content = false;
        return;
    }

    loading_xlings_log_content = true;
    std::weak_ptr<XlingsStore> weak_self = shared_from_this();
    xlings_log_content_task_ = tasks.Launch([weak_self, full_path = std::move(full_path)]() -> Task<void> {
        std::string content = co_await RunWorker([full_path]() {
            return ReadXlingsLogFileTail(mcpplibs::os::fs::from_utf8(full_path));
        });
        if (auto self = weak_self.lock()) {
            self->selected_xlings_log_content = std::move(content);
            self->loading_xlings_log_content = false;
        }
    });
}

bool XlingsStore::OpenXlingsLogsDir() {
    const std::filesystem::path dir = ResolveXlingsLogsDir(env.Get().xlings_home);
    if (dir.empty()) return false;
    xlings_logs_dir = mcpplibs::os::fs::utf8(dir);
    if (skip_initial_refresh) return true;

    std::error_code ec;
    if (!std::filesystem::is_directory(dir, ec)) return false;
    return OpenLocalPath(dir);
}

void XlingsStore::ShowToastSafe(std::string message, std::optional<ToastHandle> fallback) const {
    if (message.empty()) return;
    if (main_window.has_value() && !main_window->IsOpen()) {
        return;
    }
    const auto target = active_toast.has_value() ? active_toast : fallback;
    if (!target.has_value()) {
        return;
    }
    try {
        target->Show(std::move(message));
    } catch (...) {
    }
}

bool XlingsStore::ConsumeFocusSearchNonce() {
    const std::uint64_t val = focus_search_nonce.Get();
    if (val <= consumed_focus_search_nonce_) return false;
    consumed_focus_search_nonce_ = val;
    return true;
}

bool XlingsStore::ConsumeBatchUpdateNonce() {
    const std::uint64_t val = open_batch_update_nonce.Get();
    if (val <= consumed_batch_update_nonce_) return false;
    consumed_batch_update_nonce_ = val;
    return true;
}

bool XlingsStore::ConsumeBatchCleanupNonce() {
    const std::uint64_t val = open_batch_cleanup_nonce.Get();
    if (val <= consumed_batch_cleanup_nonce_) return false;
    consumed_batch_cleanup_nonce_ = val;
    return true;
}

void XlingsStore::CancelCurrentOperation() {
    if (active_process_) {
        active_process_->Cancel();
        AppendConsoleLine("[操作] 已请求取消当前任务...");
    }
}

void XlingsStore::InitAppSettings(const AppSettings& loaded) {
    ApplyAppSettings(loaded, false);
}

void XlingsStore::ApplyAppSettings(AppSettings next, bool persist) {
    const auto presets = BrandPresets();
    const int max_idx = static_cast<int>(presets.size()) - 1;
    next.brand_preset_index = std::clamp(next.brand_preset_index, 0, max_idx);
    app_settings = next;
    theme_mode = next.theme_mode;
    if (next.theme_mode == ThemeMode::Dark) {
        dark_mode = true;
    } else if (next.theme_mode == ThemeMode::Light) {
        dark_mode = false;
    }
    brand_color = presets[static_cast<std::size_t>(next.brand_preset_index)];
    if (persist && !skip_initial_refresh) {
        (void)SaveAppSettings(next);
    }
    NotifyThemeChanged(next.theme_mode, dark_mode.Get());
    NotifyTrayStateChanged();
}

void XlingsStore::SetThemeMode(ThemeMode mode) {
    AppSettings next = app_settings.Get();
    next.theme_mode = mode;
    ApplyAppSettings(std::move(next), true);
}

void XlingsStore::SetDarkMode(bool enabled) {
    SetThemeMode(enabled ? ThemeMode::Dark : ThemeMode::Light);
}

void XlingsStore::ToggleEffectiveDark(bool current_effective_dark) {
    SetThemeMode(current_effective_dark ? ThemeMode::Light : ThemeMode::Dark);
}

void XlingsStore::SetBrandPresetIndex(int index) {
    AppSettings next = app_settings.Get();
    next.brand_preset_index = index;
    ApplyAppSettings(std::move(next), true);
}

void XlingsStore::SetTrayEnabled(bool enabled) {
    AppSettings next = app_settings.Get();
    next.tray_enabled = enabled;
    ApplyAppSettings(std::move(next), true);
}

void XlingsStore::SetCloseToTray(bool enabled) {
    AppSettings next = app_settings.Get();
    next.close_to_tray = enabled;
    if (!enabled) {
        next.lightweight_mode = false;
    }
    ApplyAppSettings(std::move(next), true);
}

void XlingsStore::SetLightweightMode(bool enabled) {
    AppSettings next = app_settings.Get();
    next.lightweight_mode = enabled;
    if (enabled && next.tray_enabled) {
        next.close_to_tray = true;
    }
    ApplyAppSettings(std::move(next), true);
}

} // namespace hxlings
