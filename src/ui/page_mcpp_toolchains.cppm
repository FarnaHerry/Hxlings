export module hxlings.page.mcpp.toolchains;

import std;
import huxerui;
import hxlings.theme;
import hxlings.icons;
import hxlings.store;
import hxlings.components;
import hxlings.mcpp.types;
import hxlings.page.mcpp.env_dialogs;

using namespace huxerui;

namespace hxlings::mcpp_tc_detail {

inline std::string ToLowerCopy(std::string_view sv) {
    std::string out(sv);
    for (char& ch : out) {
        if (ch >= 'A' && ch <= 'Z') ch = static_cast<char>(ch - 'A' + 'a');
    }
    return out;
}

inline std::string TargetStatusLabel(std::string_view status) {
    if (status == "installed") return "已安装";
    if (status == "available") return "可安装";
    if (status == "via dependency graph") return "依赖图按需";
    if (status == "planned") return "规划中";
    return std::string(status);
}

} // namespace hxlings::mcpp_tc_detail

export namespace hxlings {

[[huxerui::composable]]
View McppToolchainsTabView(
    std::shared_ptr<XlingsStore> store,
    TaskScope tasks,
    ToastHandle toast,
    DialogHandle dialog,
    ViewHandle filter_handle
) {
    const ThemeSpec& theme = UseTheme();
    const StatusPalette sp = ResolveStatusPalette(theme);

    const auto& env = store->mcpp_env.Get();
    const auto& tc_snap = store->mcpp_toolchains.Get();
    auto target_filter = UseState(TextEditingValue::FromText(""));
    auto status_tab = UseState<std::size_t>(0); // 0=全部 1=已安装 2=可安装 3=其他

    std::size_t installed_targets = 0;
    for (const auto& t : tc_snap.targets) {
        if (t.status == "installed") ++installed_targets;
    }

    View summary_strip = Row {
        Flow {
            StatusBadge(
                env.mcpp_version.empty() ? std::string("mcpp") : ("mcpp " + env.mcpp_version),
                sp.info,
                sp.info_bg
            ),
            !tc_snap.host.empty()
                ? StatusBadge("Host: " + tc_snap.host, theme.colors.on_surface_variant, sp.muted_bg)
                : View{},
            !env.default_toolchain.empty()
                ? StatusBadge("默认: " + env.default_toolchain, sp.success, sp.success_bg)
                : View{},
            StatusBadge(
                std::to_string(tc_snap.toolchains.size()) + " 工具链 · " +
                    std::to_string(installed_targets) + " 已装目标",
                theme.colors.on_surface_variant,
                sp.muted_bg
            ),
            ActionButton(
                "安装工具链",
                ButtonTone::Primary,
                [dialog, store, tasks, toast] {
                    dialog.Show([store, tasks, toast](DialogContext ctx) {
                        return McppInstallToolchainDialogContent(ctx, store, tasks, toast);
                    });
                },
                true,
                icons::PlusIcon(),
                true
            ).Key("mcpp-open-install-tc-btn"),
        }.With(Spacing(6.0F)).With(Grow(1.0F)),
    }.With(
        Padding(EdgeInsets::Symmetric(16.0F, 8.0F)),
        Background(sp.card_elevated_bg),
        CrossAlign(CrossAxisAlignment::Center)
    );

    // Installed toolchains
    std::vector<View> installed_rows;
    for (std::size_t i = 0; i < tc_snap.toolchains.size(); ++i) {
        const auto& tc = tc_snap.toolchains[i];
        const std::string spec = tc.Spec();
        std::vector<View> badges;
        if (tc.is_default) {
            badges.push_back(StatusBadge("默认", sp.success, sp.success_bg));
        }
        badges.push_back(StatusBadge(
            tc.usable ? "可用" : "不可用",
            tc.usable ? sp.info : sp.danger,
            tc.usable ? sp.info_bg : sp.danger_bg
        ));
        if (tc.HasRevisionUpdate()) {
            badges.push_back(StatusBadge(
                "修订 rev " + std::to_string(tc.installed_revision) + " → " + std::to_string(tc.available_revision),
                sp.warning,
                sp.warning_bg
            ));
        }

        std::vector<View> row_actions;
        if (tc.HasRevisionUpdate()) {
            row_actions.push_back(
                ActionButton(
                    "升级修订",
                    ButtonTone::Secondary,
                    [store, tasks, toast, fam = tc.family, ver = tc.version] {
                        store->InstallMcppToolchainAsync(tasks, toast, fam, ver);
                    },
                    true,
                    icons::DownloadIcon(),
                    true
                )
            );
        }
        if (!tc.is_default) {
            row_actions.push_back(
                ActionButton(
                    "设为默认",
                    ButtonTone::Primary,
                    [store, tasks, toast, spec] {
                        store->SetMcppDefaultToolchainAsync(tasks, toast, spec);
                    },
                    true,
                    icons::CheckIcon(),
                    true
                )
            );
        }
        row_actions.push_back(
            ActionButton(
                "卸载",
                ButtonTone::Danger,
                [dialog, store, tasks, toast, spec] {
                    dialog.Show(
                        "卸载 mcpp 工具链",
                        "确定卸载工具链 `" + spec + "`？（对应 `mcpp toolchain remove " + spec + "`）",
                        "确认卸载",
                        "取消",
                        [store, tasks, toast, spec] {
                            store->RemoveMcppToolchainAsync(tasks, toast, spec);
                        },
                        {}
                    );
                },
                true,
                icons::TrashIcon(),
                true
            )
        );

        installed_rows.push_back(
            Column {
                Row {
                    Text(spec, TextRole::Title)
                        .Style(TextStyle{
                            .font = Font::Monospace(14.0F).WithWeight(FontWeight::Bold),
                            .foreground = tc.is_default ? theme.colors.primary : theme.colors.on_surface,
                        })
                        .With(Grow(1.0F)),
                    Flow(std::move(row_actions)).With(Spacing(6.0F)),
                }.With(Spacing(8.0F), CrossAlign(CrossAxisAlignment::Center)),
                Flow(std::move(badges)).With(Spacing(6.0F)),
            }.With(
                Padding(12.0F),
                Spacing(8.0F),
                Background(sp.card_elevated_bg),
                Border{tc.is_default ? WithAlpha(theme.colors.primary, 0.45F) : sp.border_soft, 1.0F},
                CornerRadius(10.0F),
                CrossAlign(CrossAxisAlignment::Stretch)
            ).Key("mcpp-tc-" + spec + "-" + std::to_string(i))
        );
    }

    View installed_card = Card(
        Column {
            SectionHeader(
                "已安装私有工具链 (" + std::to_string(tc_snap.toolchains.size()) + ")",
                "由 mcpp 私有 xlings 仓库托管，互不干扰系统编译器"
            ),
            installed_rows.empty()
                ? EmptyState(
                      icons::McppIcon(),
                      "尚未安装 mcpp 私有工具链",
                      "点击「安装工具链」或从下方可用版本列表一键安装 llvm / gcc"
                  )
                : Column(std::move(installed_rows)).With(Spacing(8.0F), CrossAlign(CrossAxisAlignment::Stretch)),
        }.With(Spacing(12.0F), CrossAlign(CrossAxisAlignment::Stretch))
    );

    // Available toolchains quick install
    View available_card = View{};
    if (!tc_snap.available_families.empty()) {
        std::vector<View> fam_rows;
        for (std::size_t fi = 0; fi < tc_snap.available_families.size(); ++fi) {
            const auto& fam = tc_snap.available_families[fi];
            std::vector<View> ver_btns;
            for (std::size_t vi = 0; vi < fam.versions.size(); ++vi) {
                const std::string& ver = fam.versions[vi];
                ver_btns.push_back(
                    ActionButton(
                        fam.family + "@" + ver,
                        ButtonTone::Secondary,
                        [dialog, store, tasks, toast, f = fam.family, v = ver] {
                            dialog.Show(
                                "安装工具链 " + f + "@" + v,
                                "将执行 `mcpp toolchain install " + f + " " + v + "` 下载并安装此私有工具链。",
                                "开始安装",
                                "取消",
                                [store, tasks, toast, f, v] {
                                    store->InstallMcppToolchainAsync(tasks, toast, f, v);
                                },
                                {}
                            );
                        },
                        true,
                        icons::DownloadIcon(),
                        true
                    ).Key("mcpp-avail-" + fam.family + "-" + ver + "-" + std::to_string(vi))
                );
            }
            fam_rows.push_back(
                Column {
                    Text(fam.family + " 可安装版本", TextRole::Label)
                        .Style(TextStyle{
                            .font = Font::System(12.5F).WithWeight(FontWeight::SemiBold),
                            .foreground = theme.colors.on_surface_variant,
                        }),
                    Flow(std::move(ver_btns)).With(Spacing(6.0F)),
                }.With(Spacing(6.0F), CrossAlign(CrossAxisAlignment::Stretch))
                    .Key("mcpp-fam-" + fam.family + "-" + std::to_string(fi))
            );
        }
        available_card = Card(
            Column {
                SectionHeader("可用工具链目录", "点击版本号即可通过 mcpp 私有 xlings 安装"),
                Column(std::move(fam_rows)).With(Spacing(10.0F), CrossAlign(CrossAxisAlignment::Stretch)),
            }.With(Spacing(12.0F), CrossAlign(CrossAxisAlignment::Stretch))
        );
    }

    // Targets table/cards
    const std::string needle = mcpp_tc_detail::ToLowerCopy(target_filter.Get().text);
    const std::size_t st_idx = status_tab.Get();
    std::vector<View> target_rows;
    for (std::size_t i = 0; i < tc_snap.targets.size(); ++i) {
        const auto& tgt = tc_snap.targets[i];
        if (st_idx == 1 && tgt.status != "installed") continue;
        if (st_idx == 2 && tgt.status != "available") continue;
        if (st_idx == 3 && (tgt.status == "installed" || tgt.status == "available")) continue;
        if (!needle.empty()) {
            const std::string hay = mcpp_tc_detail::ToLowerCopy(
                tgt.target + " " + tgt.note + " " + tgt.toolchain + " " + tgt.platform + " " + tgt.status
            );
            if (hay.find(needle) == std::string::npos) continue;
        }

        Color st_fg = theme.colors.on_surface_variant;
        Color st_bg = sp.muted_bg;
        if (tgt.status == "installed") {
            st_fg = sp.success;
            st_bg = sp.success_bg;
        } else if (tgt.status == "available") {
            st_fg = sp.info;
            st_bg = sp.info_bg;
        } else if (tgt.status == "via dependency graph") {
            st_fg = sp.warning;
            st_bg = sp.warning_bg;
        }

        std::vector<View> t_badges;
        t_badges.push_back(StatusBadge(mcpp_tc_detail::TargetStatusLabel(tgt.status), st_fg, st_bg));
        if (tgt.is_default) {
            t_badges.push_back(StatusBadge("默认目标", sp.success, sp.success_bg));
        }
        if (!tgt.note.empty()) {
            t_badges.push_back(StatusBadge(tgt.note, theme.colors.on_surface_variant, sp.muted_bg));
        }
        if (!tgt.toolchain.empty() && tgt.toolchain != "—") {
            t_badges.push_back(StatusBadge(tgt.toolchain, sp.info, sp.info_bg));
        }
        if (!tgt.platform.empty()) {
            t_badges.push_back(StatusBadge(tgt.platform, theme.colors.on_surface_variant, sp.muted_bg));
        }

        std::vector<View> t_actions;
        if (tgt.status == "available") {
            t_actions.push_back(
                ActionButton(
                    "安装目标",
                    ButtonTone::Secondary,
                    [store, tasks, toast, triple = tgt.target, plat = tgt.platform] {
                        store->InstallMcppTargetAsync(tasks, toast, triple, plat);
                    },
                    true,
                    icons::DownloadIcon(),
                    true
                )
            );
        } else if (tgt.status == "installed") {
            if (!tgt.is_default) {
                t_actions.push_back(
                    ActionButton(
                        "设为默认",
                        ButtonTone::Secondary,
                        [store, tasks, toast, triple = tgt.target] {
                            store->SetMcppDefaultTargetAsync(tasks, toast, triple);
                        },
                        true,
                        icons::CheckIcon(),
                        true
                    )
                );
            }
            if (tgt.note != "host") {
                t_actions.push_back(
                    ActionButton(
                        "卸载",
                        ButtonTone::Danger,
                        [dialog, store, tasks, toast, triple = tgt.target] {
                            dialog.Show(
                                "卸载目标平台",
                                "确定卸载交叉目标 `" + triple + "`？（对应 `mcpp toolchain remove --target " + triple + "`）",
                                "确认卸载",
                                "取消",
                                [store, tasks, toast, triple] {
                                    store->RemoveMcppTargetAsync(tasks, toast, triple);
                                },
                                {}
                            );
                        },
                        true,
                        icons::TrashIcon(),
                        true
                    )
                );
            }
        }

        target_rows.push_back(
            Column {
                Row {
                    Text(tgt.target, TextRole::Title)
                        .Style(TextStyle{
                            .font = Font::Monospace(13.0F).WithWeight(FontWeight::SemiBold),
                            .foreground = tgt.is_default ? theme.colors.primary : theme.colors.on_surface,
                        })
                        .With(Grow(1.0F)),
                    Flow(std::move(t_actions)).With(Spacing(6.0F)),
                }.With(Spacing(8.0F), CrossAlign(CrossAxisAlignment::Center)),
                Flow(std::move(t_badges)).With(Spacing(6.0F)),
            }.With(
                Padding(EdgeInsets::Symmetric(12.0F, 9.0F)),
                Spacing(6.0F),
                Background(sp.card_elevated_bg),
                CornerRadius(8.0F),
                CrossAlign(CrossAxisAlignment::Stretch)
            ).Key("mcpp-tgt-" + tgt.target + "-" + std::to_string(i))
        );
    }

    View targets_card = Card(
        Column {
            SectionHeader(
                "构建目标平台 Targets (" + std::to_string(target_rows.size()) + "/" +
                    std::to_string(tc_snap.targets.size()) + ")",
                "支持宿主与多架构交叉编译目标（musl / Android / Windows GNU / 裸机 / Wasm）"
            ),
            Row {
                SearchBox(target_filter, SearchBoxOptions{
                    .placeholder = "筛选目标三元组 / 编译器 / 平台...",
                    .focus_handle = filter_handle,
                    .input_key = "mcpp-target-filter",
                }).With(Grow(1.0F)),
                Tabs({"全部", "已安装", "可安装", "其他"}, st_idx)
                    .OnChanged([status_tab](std::size_t idx) mutable { status_tab = idx; }),
            }.With(Spacing(10.0F), CrossAlign(CrossAxisAlignment::Center)),
            target_rows.empty()
                ? EmptyState(icons::SearchIcon(), "无匹配的目标平台", "尝试清空筛选词或切换状态标签")
                : Column(std::move(target_rows)).With(Spacing(6.0F), CrossAlign(CrossAxisAlignment::Stretch)),
        }.With(Spacing(12.0F), CrossAlign(CrossAxisAlignment::Stretch))
    );

    return Column {
        std::move(summary_strip),
        Divider(),
        ScrollView(
            Column {
                std::move(installed_card),
                std::move(available_card),
                std::move(targets_card),
            }.With(
                Padding(20.0F),
                Spacing(14.0F),
                CrossAlign(CrossAxisAlignment::Stretch)
            )
        ).With(Grow(1.0F)),
    }.With(Grow(1.0F), CrossAlign(CrossAxisAlignment::Stretch));
}

} // namespace hxlings
