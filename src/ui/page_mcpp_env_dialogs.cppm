export module hxlings.page.mcpp.env_dialogs;

import std;
import huxerui;
import hxlings.theme;
import hxlings.icons;
import hxlings.store;
import hxlings.components;
import hxlings.mcpp.types;

using namespace huxerui;

namespace hxlings::mcpp_ui_detail {

inline std::string TrimText(std::string_view sv) {
    std::size_t b = 0;
    while (b < sv.size() && std::isspace(static_cast<unsigned char>(sv[b])) != 0) ++b;
    std::size_t e = sv.size();
    while (e > b && std::isspace(static_cast<unsigned char>(sv[e - 1])) != 0) --e;
    return std::string(sv.substr(b, e - b));
}

inline std::optional<int> ParseNonNegInt(std::string_view sv) {
    const std::string s = TrimText(sv);
    if (s.empty()) return std::nullopt;
    int v = -1;
    const auto [ptr, ec] = std::from_chars(s.data(), s.data() + s.size(), v);
    if (ec == std::errc{} && ptr == s.data() + s.size() && v >= 0) return v;
    return std::nullopt;
}

} // namespace hxlings::mcpp_ui_detail

export namespace hxlings {

[[huxerui::composable]]
View McppInstallToolchainDialogContent(
    DialogContext ctx,
    std::shared_ptr<XlingsStore> store,
    TaskScope tasks,
    ToastHandle toast
) {
    const ThemeSpec& theme = UseTheme();
    auto family_idx = UseState<std::size_t>(0);
    auto version_input = UseState(TextEditingValue::FromText(""));

    const std::vector<std::string> families{"llvm", "gcc"};
    const std::string cur_family = families[std::min(family_idx.Get(), families.size() - 1)];

    View body = Column {
        Text("选择编译器家族并输入版本号（留空安装默认最新可用版本）：", TextRole::Label)
            .Style(TextStyle{.foreground = theme.colors.on_surface_variant}),
        Tabs({"llvm", "gcc"}, family_idx.Get())
            .OnChanged([family_idx](std::size_t idx) mutable { family_idx = idx; }),
        TextField(version_input)
            .Label("版本号 (可选)")
            .Placeholder("例如: 22.1.8 或 16.2.0")
            .Variant(TextFieldVariant::Outlined)
            .OnChanged([version_input](const TextEditingValue& v) mutable { version_input = v; }),
    }.With(Spacing(12.0F), CrossAlign(CrossAxisAlignment::Stretch));

    View actions = Row {
        Spacer{}.With(Grow(1.0F)),
        ActionButton("取消", ButtonTone::Ghost, [ctx] { ctx.Dismiss(); }),
        ActionButton(
            "开始安装",
            ButtonTone::Primary,
            [ctx, store, tasks, toast, cur_family, version_input] {
                const std::string ver = mcpp_ui_detail::TrimText(version_input.Get().text);
                ctx.Dismiss();
                store->InstallMcppToolchainAsync(tasks, toast, cur_family, ver);
            },
            true,
            icons::DownloadIcon()
        ),
    }.With(Spacing(8.0F));

    return DialogCardShell("安装 mcpp 私有工具链", std::move(body), std::move(actions), 440.0F)
        .Key("mcpp-install-toolchain-dialog");
}

[[huxerui::composable]]
View McppAddIndexDialogContent(
    DialogContext ctx,
    std::shared_ptr<XlingsStore> store,
    TaskScope tasks,
    ToastHandle toast
) {
    const ThemeSpec& theme = UseTheme();
    auto name_input = UseState(TextEditingValue::FromText(""));
    auto url_input = UseState(TextEditingValue::FromText(""));

    const std::string name_val = mcpp_ui_detail::TrimText(name_input.Get().text);
    const std::string url_val = mcpp_ui_detail::TrimText(url_input.Get().text);
    const bool valid = !name_val.empty() && !url_val.empty();

    View body = Column {
        Text("向 mcpp 全局配置添加自定义 C++23 包索引仓库：", TextRole::Label)
            .Style(TextStyle{.foreground = theme.colors.on_surface_variant}),
        TextField(name_input)
            .Label("索引名称")
            .Placeholder("例如: my-index")
            .Variant(TextFieldVariant::Outlined)
            .OnChanged([name_input](const TextEditingValue& v) mutable { name_input = v; }),
        TextField(url_input)
            .Label("Git 仓库地址")
            .Placeholder("https://github.com/org/mcpp-index.git")
            .Variant(TextFieldVariant::Outlined)
            .OnChanged([url_input](const TextEditingValue& v) mutable { url_input = v; }),
    }.With(Spacing(12.0F), CrossAlign(CrossAxisAlignment::Stretch));

    View actions = Row {
        Spacer{}.With(Grow(1.0F)),
        ActionButton("取消", ButtonTone::Ghost, [ctx] { ctx.Dismiss(); }),
        ActionButton(
            "添加索引",
            ButtonTone::Primary,
            [ctx, store, tasks, toast, name_val, url_val] {
                ctx.Dismiss();
                store->AddMcppIndexAsync(tasks, toast, name_val, url_val);
            },
            valid,
            icons::PlusIcon()
        ),
    }.With(Spacing(8.0F));

    return DialogCardShell("添加 mcpp 索引仓库", std::move(body), std::move(actions), 460.0F)
        .Key("mcpp-add-index-dialog");
}

[[huxerui::composable]]
View McppCacheGcDialogContent(
    DialogContext ctx,
    std::shared_ptr<XlingsStore> store,
    TaskScope tasks,
    ToastHandle toast
) {
    const ThemeSpec& theme = UseTheme();
    auto max_size_input = UseState(TextEditingValue::FromText("4GiB"));
    auto older_than_input = UseState(TextEditingValue::FromText("30d"));

    const std::string max_sz = mcpp_ui_detail::TrimText(max_size_input.Get().text);
    const std::string older = mcpp_ui_detail::TrimText(older_than_input.Get().text);
    const bool valid = !max_sz.empty() || !older.empty();

    View body = Column {
        Text("按 LRU 策略回收构建缓存至指定空间或时长预算（对应 `mcpp cache gc`）：", TextRole::Label)
            .Style(TextStyle{.foreground = theme.colors.on_surface_variant}),
        TextField(max_size_input)
            .Label("最大空间上限 (--max-size)")
            .Placeholder("例如: 4GiB / 512MiB（可留空）")
            .Variant(TextFieldVariant::Outlined)
            .OnChanged([max_size_input](const TextEditingValue& v) mutable { max_size_input = v; }),
        TextField(older_than_input)
            .Label("未访问时长阈值 (--older-than)")
            .Placeholder("例如: 30d / 7d / 12h（可留空）")
            .Variant(TextFieldVariant::Outlined)
            .OnChanged([older_than_input](const TextEditingValue& v) mutable { older_than_input = v; }),
    }.With(Spacing(12.0F), CrossAlign(CrossAxisAlignment::Stretch));

    View actions = Row {
        Spacer{}.With(Grow(1.0F)),
        ActionButton("取消", ButtonTone::Ghost, [ctx] { ctx.Dismiss(); }),
        ActionButton(
            "预演 (--dry-run)",
            ButtonTone::Secondary,
            [ctx, store, tasks, toast, max_sz, older] {
                ctx.Dismiss();
                store->RunMcppCacheGcAsync(tasks, toast, max_sz, older, true);
            },
            valid
        ),
        ActionButton(
            "执行回收",
            ButtonTone::Danger,
            [ctx, store, tasks, toast, max_sz, older] {
                ctx.Dismiss();
                store->RunMcppCacheGcAsync(tasks, toast, max_sz, older, false);
            },
            valid,
            icons::TrashIcon()
        ),
    }.With(Spacing(8.0F));

    return DialogCardShell("构建缓存 GC 回收", std::move(body), std::move(actions), 460.0F)
        .Key("mcpp-cache-gc-dialog");
}

[[huxerui::composable]]
View McppCacheCleanDialogContent(
    DialogContext ctx,
    std::shared_ptr<XlingsStore> store,
    TaskScope tasks,
    ToastHandle toast
) {
    const ThemeSpec& theme = UseTheme();
    auto mode_idx = UseState<std::size_t>(0);
    const std::vector<std::string> modes{"deps", "std", "tools", "all", "legacy"};
    const std::vector<std::string> descs{
        "仅清理依赖包构建缓存（--deps，默认安全）",
        "仅清理 std 模块预编译缓存（--std）",
        "仅清理宿主构建工具缓存（--tools）",
        "清空所有类型构建缓存（--all，下次构建需重新编译）",
        "移除 v1 之前的旧版 $MCPP_HOME/bmi 缓存（--legacy）",
    };
    const std::size_t idx = std::min(mode_idx.Get(), modes.size() - 1);

    View body = Column {
        Text("选择需要清理的构建缓存类别：", TextRole::Label)
            .Style(TextStyle{.foreground = theme.colors.on_surface_variant}),
        Tabs({"deps", "std", "tools", "all", "legacy"}, idx)
            .OnChanged([mode_idx](std::size_t next) mutable { mode_idx = next; }),
        Text(descs[idx], TextRole::Body)
            .Style(TextStyle{.font = Font::System(13.0F), .foreground = theme.colors.on_surface}),
    }.With(Spacing(12.0F), CrossAlign(CrossAxisAlignment::Stretch));

    View actions = Row {
        Spacer{}.With(Grow(1.0F)),
        ActionButton("取消", ButtonTone::Ghost, [ctx] { ctx.Dismiss(); }),
        ActionButton(
            "确认清理",
            ButtonTone::Danger,
            [ctx, store, tasks, toast, mode = modes[idx]] {
                ctx.Dismiss();
                store->RunMcppCacheCleanAsync(tasks, toast, mode);
            },
            true,
            icons::TrashIcon()
        ),
    }.With(Spacing(8.0F));

    return DialogCardShell("分类清理构建缓存", std::move(body), std::move(actions), 460.0F)
        .Key("mcpp-cache-clean-dialog");
}

[[huxerui::composable]]
View McppSelfInitDialogContent(
    DialogContext ctx,
    std::shared_ptr<XlingsStore> store,
    TaskScope tasks,
    ToastHandle toast
) {
    const ThemeSpec& theme = UseTheme();
    auto home_input = UseState(TextEditingValue::FromText(""));
    auto force_init = UseState<bool>(false);

    View body = Column {
        Text("初始化或修复 mcpp 沙箱环境（留空路径则操作当前 MCPP_HOME）：", TextRole::Label)
            .Style(TextStyle{.foreground = theme.colors.on_surface_variant}),
        TextField(home_input)
            .Label("自定义 MCPP_HOME 路径 (可选)")
            .Placeholder("留空使用默认 ~/.mcpp")
            .Variant(TextFieldVariant::Outlined)
            .OnChanged([home_input](const TextEditingValue& v) mutable { home_input = v; }),
        Row {
            Checkbox(force_init.Get())
                .OnChanged([force_init](bool v) mutable { force_init = v; }),
            Text("强制重建 registry/缓存 (--force)", TextRole::Body)
                .Style(TextStyle{.font = Font::System(13.0F), .foreground = theme.colors.on_surface})
                .With(Grow(1.0F)),
        }.With(Spacing(8.0F), CrossAlign(CrossAxisAlignment::Center)),
    }.With(Spacing(12.0F), CrossAlign(CrossAxisAlignment::Stretch));

    View actions = Row {
        Spacer{}.With(Grow(1.0F)),
        ActionButton("取消", ButtonTone::Ghost, [ctx] { ctx.Dismiss(); }),
        ActionButton(
            "执行初始化",
            ButtonTone::Primary,
            [ctx, store, tasks, toast, home_input, force_init] {
                const std::string hp = mcpp_ui_detail::TrimText(home_input.Get().text);
                const bool f = force_init.Get();
                ctx.Dismiss();
                store->RunMcppSelfInitAsync(tasks, toast, hp, f);
            },
            true,
            icons::WrenchIcon()
        ),
    }.With(Spacing(8.0F));

    return DialogCardShell("初始化 / 修复 mcpp 沙箱", std::move(body), std::move(actions), 460.0F)
        .Key("mcpp-self-init-dialog");
}

[[huxerui::composable]]
View McppEnvDoctorTabView(
    std::shared_ptr<XlingsStore> store,
    TaskScope tasks,
    ToastHandle toast,
    DialogHandle dialog
) {
    const ThemeSpec& theme = UseTheme();
    const StatusPalette sp = ResolveStatusPalette(theme);

    const auto& env = store->mcpp_env.Get();
    const auto& cfg = store->mcpp_config.Get();
    const auto& doctor = store->mcpp_doctor_report.Get();
    const bool running_doctor = store->running_mcpp_doctor.Get();
    const std::string& dedupe_out = store->mcpp_store_dedupe_output.Get();

    const std::size_t initial_mirror = (cfg.mirror == "CN") ? 1 : (cfg.mirror == "GLOBAL" ? 2 : 0);
    auto mirror_idx = UseState(initial_mirror);
    auto cache_days_input = UseState(TextEditingValue::FromText(std::to_string(cfg.cache_retention_days)));
    auto keep_days_input = UseState(TextEditingValue::FromText(std::to_string(cfg.build_keep_days)));

    const std::string cfg_sig = cfg.mirror + "|" + std::to_string(cfg.cache_retention_days) + "|" +
                                std::to_string(cfg.build_keep_days);
    const std::size_t cfg_hash = std::hash<std::string>{}(cfg_sig);
    Lifecycle([initial_mirror, cfg, mirror_idx, cache_days_input, keep_days_input]() mutable {
        mirror_idx = initial_mirror;
        cache_days_input = TextEditingValue::FromText(std::to_string(cfg.cache_retention_days));
        keep_days_input = TextEditingValue::FromText(std::to_string(cfg.build_keep_days));
    }, cfg_hash);

    const std::vector<std::string> mirror_vals{"auto", "CN", "GLOBAL"};
    const std::string selected_mirror = mirror_vals[std::min(mirror_idx.Get(), mirror_vals.size() - 1)];

    // Card 1: mcpp <-> xlings Binding & Paths
    View binding_card = Card(
        Column {
            SectionHeader(
                "mcpp 与 xlings 绑定环境",
                "mcpp 内置私有 xlings 仓库隔离管理编译器与依赖，与全局 xlings 协同运行",
                Flow {
                    StatusBadge(
                        env.initialized ? "沙箱已初始化" : "未初始化",
                        env.initialized ? sp.success : sp.warning,
                        env.initialized ? sp.success_bg : sp.warning_bg
                    ),
                    !env.xlings_pinned.empty()
                        ? StatusBadge("xlings pinned " + env.xlings_pinned, sp.info, sp.info_bg)
                        : View{},
                    ActionButton(
                        "打开 MCPP_HOME",
                        ButtonTone::Secondary,
                        [store, toast, dir = env.mcpp_home] {
                            if (!store->OpenMcppDirectory(dir)) {
                                store->ShowToastSafe("无法打开 MCPP_HOME 目录", toast);
                            }
                        },
                        !env.mcpp_home.empty(),
                        icons::ExternalLinkIcon(),
                        true
                    ),
                }.With(Spacing(6.0F))
            ),
            KeyValueRow("mcpp 版本", env.mcpp_version.empty() ? std::string("未知") : env.mcpp_version),
            KeyValueRow("mcpp 程序路径", env.program_path, false, true),
            KeyValueRow("MCPP_HOME", env.mcpp_home, false, true),
            KeyValueRow("私有 xlings 程序", env.xlings_binary + " (" + cfg.xlings_binary_mode + ")", false, true),
            KeyValueRow("私有 xlings 仓库", env.xlings_home, false, true),
            KeyValueRow("全局配置文件", env.config_path, false, true),
            KeyValueRow("构建缓存目录", env.build_cache_dir, false, true),
            KeyValueRow("默认工具链", env.default_toolchain.empty() ? std::string("未设置") : env.default_toolchain),
            KeyValueRow("宿主编译器", env.host_compiler.empty() ? std::string("—") : env.host_compiler),
            KeyValueRow("std 模块源码", env.std_module_src.empty() ? std::string("—") : env.std_module_src, true, true),
        }.With(Spacing(10.0F), CrossAlign(CrossAxisAlignment::Stretch))
    );

    // Card 2: Global Configuration (mcpp self config)
    View config_card = Card(
        Column {
            SectionHeader(
                "全局配置 (mcpp self config)",
                "调整私有 xlings 下载镜像与构建缓存/产物自动保留周期",
                Flow {
                    !cfg.default_backend.empty()
                        ? StatusBadge("Backend: " + cfg.default_backend, sp.info, sp.info_bg)
                        : View{},
                    StatusBadge(
                        cfg.auto_refresh ? "索引自动刷新: 开" : "索引自动刷新: 关",
                        cfg.auto_refresh ? sp.success : theme.colors.on_surface_variant,
                        cfg.auto_refresh ? sp.success_bg : sp.muted_bg
                    ),
                }.With(Spacing(6.0F))
            ),
            Row {
                Column {
                    Text("私有 xlings 镜像源 (--mirror)", TextRole::Label)
                        .Style(TextStyle{.foreground = theme.colors.on_surface_variant}),
                    Tabs({"auto", "CN", "GLOBAL"}, mirror_idx.Get())
                        .OnChanged([mirror_idx](std::size_t idx) mutable { mirror_idx = idx; }),
                }.With(Spacing(6.0F)),
                Spacer{}.With(Grow(1.0F)),
            }.With(CrossAlign(CrossAxisAlignment::Center)),
            Row {
                TextField(cache_days_input)
                    .Label("缓存保留天数 (0=永久)")
                    .Variant(TextFieldVariant::Outlined)
                    .OnChanged([cache_days_input](const TextEditingValue& v) mutable { cache_days_input = v; })
                    .With(Grow(1.0F)),
                TextField(keep_days_input)
                    .Label("构建目录保留天数 (0=永久)")
                    .Variant(TextFieldVariant::Outlined)
                    .OnChanged([keep_days_input](const TextEditingValue& v) mutable { keep_days_input = v; })
                    .With(Grow(1.0F)),
            }.With(Spacing(12.0F)),
            Flow {
                ActionButton(
                    "保存配置",
                    ButtonTone::Primary,
                    [store, tasks, toast, selected_mirror, cache_days_input, keep_days_input] {
                        const auto cd = mcpp_ui_detail::ParseNonNegInt(cache_days_input.Get().text);
                        const auto kd = mcpp_ui_detail::ParseNonNegInt(keep_days_input.Get().text);
                        if (!cd.has_value() || !kd.has_value()) {
                            store->ShowToastSafe("保留天数须为非负整数", toast);
                            return;
                        }
                        store->SetMcppSelfConfigAsync(tasks, toast, selected_mirror, cd, kd);
                    },
                    true,
                    icons::CheckIcon(),
                    true
                ),
                ActionButton(
                    "同步全局 xlings 镜像",
                    ButtonTone::Secondary,
                    [store, tasks, toast] {
                        const std::string xm = store->env.Get().mirror;
                        const std::string target_m = xm.empty() ? std::string("auto") : xm;
                        store->SetMcppSelfConfigAsync(tasks, toast, target_m, std::nullopt, std::nullopt);
                    },
                    true,
                    icons::GlobeIcon(),
                    true
                ),
            }.With(Spacing(8.0F)),
        }.With(Spacing(12.0F), CrossAlign(CrossAxisAlignment::Stretch))
    );

    // Card 3: Diagnostics & Maintenance
    std::vector<View> check_rows;
    for (std::size_t i = 0; i < doctor.checks.size(); ++i) {
        const auto& chk = doctor.checks[i];
        Color fg = sp.info;
        Color bg = sp.info_bg;
        if (chk.severity == "ok") {
            fg = sp.success;
            bg = sp.success_bg;
        } else if (chk.severity == "warning") {
            fg = sp.warning;
            bg = sp.warning_bg;
        } else if (chk.severity == "error") {
            fg = sp.danger;
            bg = sp.danger_bg;
        }
        check_rows.push_back(
            Column {
                Row {
                    StatusBadge(chk.severity, fg, bg),
                    Text(chk.section, TextRole::Label)
                        .Style(TextStyle{
                            .font = Font::System(12.0F).WithWeight(FontWeight::SemiBold),
                            .foreground = theme.colors.on_surface_variant,
                        }),
                    Text(chk.message, TextRole::Body)
                        .Style(TextStyle{
                            .font = Font::System(12.5F),
                            .foreground = theme.colors.on_surface,
                        })
                        .With(Grow(1.0F)),
                }.With(Spacing(8.0F), CrossAlign(CrossAxisAlignment::Center)),
                chk.help.empty()
                    ? View{}
                    : Text("建议: " + chk.help, TextRole::Label)
                          .Style(TextStyle{
                              .font = Font::Monospace(11.5F),
                              .foreground = sp.warning,
                          }),
            }.With(
                Padding(EdgeInsets::Symmetric(10.0F, 8.0F)),
                Spacing(4.0F),
                Background(chk.severity == "warning" ? sp.warning_bg
                           : (chk.severity == "error" ? sp.danger_bg : sp.card_elevated_bg)),
                CornerRadius(8.0F),
                CrossAlign(CrossAxisAlignment::Stretch)
            ).Key("mcpp-doctor-chk-" + std::to_string(i))
        );
    }

    View doctor_card = Card(
        Column {
            SectionHeader(
                "环境诊断与维护 (self doctor / init / store)",
                "检测网络连通性、工具链、std 模块、私有 xlings 仓库绑定与缓存健康状态",
                Flow {
                    !doctor.checks.empty()
                        ? StatusBadge("通过 " + std::to_string(doctor.ok_count), sp.success, sp.success_bg)
                        : View{},
                    doctor.warning_count > 0
                        ? StatusBadge("告警 " + std::to_string(doctor.warning_count), sp.warning, sp.warning_bg)
                        : View{},
                    doctor.error_count > 0
                        ? StatusBadge("错误 " + std::to_string(doctor.error_count), sp.danger, sp.danger_bg)
                        : View{},
                }.With(Spacing(6.0F))
            ),
            Flow {
                ActionButton(
                    "运行 self doctor",
                    ButtonTone::Primary,
                    [store, tasks, toast] { store->RunMcppDoctorAsync(tasks, toast); },
                    true,
                    icons::ShieldIcon(),
                    true,
                    running_doctor
                ).Key("mcpp-run-doctor-btn"),
                ActionButton(
                    "修复私有 xlings 仓库",
                    doctor.has_package_home_warning ? ButtonTone::Danger : ButtonTone::Secondary,
                    [dialog, store, tasks, toast] {
                        dialog.Show(
                            "修复 mcpp 私有 xlings 仓库",
                            "将在 MCPP 私有注册表目录执行 `xlings self doctor --fix --yes`，修复悬空包记录与绑定。",
                            "执行修复",
                            "取消",
                            [store, tasks, toast] { store->RepairMcppPrivateXlingsAsync(tasks, toast); },
                            {}
                        );
                    },
                    !env.xlings_binary.empty() && !env.xlings_home.empty(),
                    icons::WrenchIcon(),
                    true
                ),
                ActionButton(
                    "初始化/修复沙箱",
                    ButtonTone::Secondary,
                    [dialog, store, tasks, toast] {
                        dialog.Show([store, tasks, toast](DialogContext ctx) {
                            return McppSelfInitDialogContent(ctx, store, tasks, toast);
                        });
                    },
                    true,
                    icons::WrenchIcon(),
                    true
                ),
                ActionButton(
                    "上游去重预览",
                    ButtonTone::Secondary,
                    [store, tasks, toast] { store->RunMcppStoreDedupeAsync(tasks, toast, false); },
                    true,
                    std::nullopt,
                    true
                ),
                ActionButton(
                    "应用上游去重",
                    ButtonTone::Secondary,
                    [dialog, store, tasks, toast] {
                        dialog.Show(
                            "应用上游载荷去重",
                            "将执行 `mcpp self store dedupe --apply`，把与上游一致的载荷链接复用以节省磁盘空间。",
                            "立即应用",
                            "取消",
                            [store, tasks, toast] { store->RunMcppStoreDedupeAsync(tasks, toast, true); },
                            {}
                        );
                    },
                    true,
                    std::nullopt,
                    true
                ),
            }.With(Spacing(8.0F)),
            check_rows.empty()
                ? EmptyState(
                      icons::ShieldIcon(),
                      "尚未执行 mcpp 环境诊断",
                      "点击上方「运行 self doctor」检查工具链、网络镜像、私有 xlings 仓库与构建缓存状态"
                  )
                : Column(std::move(check_rows)).With(Spacing(6.0F), CrossAlign(CrossAxisAlignment::Stretch)),
            !dedupe_out.empty()
                ? Column {
                      Text("上游载荷去重输出 (self store dedupe)", TextRole::Label)
                          .Style(TextStyle{.foreground = theme.colors.on_surface_variant}),
                      CodeBox(dedupe_out, 72.0F, 180.0F),
                  }.With(Spacing(6.0F), CrossAlign(CrossAxisAlignment::Stretch))
                : View{},
        }.With(Spacing(12.0F), CrossAlign(CrossAxisAlignment::Stretch))
    );

    return ScrollView(
        Column {
            std::move(binding_card),
            std::move(config_card),
            std::move(doctor_card),
        }.With(
            Padding(20.0F),
            Spacing(14.0F),
            CrossAlign(CrossAxisAlignment::Stretch)
        )
    ).With(Grow(1.0F));
}

} // namespace hxlings
