export module hxlings.page.mcpp.index_cache;

import std;
import huxerui;
import hxlings.theme;
import hxlings.icons;
import hxlings.store;
import hxlings.components;
import hxlings.mcpp.types;
import hxlings.mcpp.client;
import hxlings.page.mcpp.env_dialogs;

using namespace huxerui;

namespace hxlings::mcpp_ic_detail {

inline std::string TrimText(std::string_view sv) {
    std::size_t b = 0;
    while (b < sv.size() && std::isspace(static_cast<unsigned char>(sv[b])) != 0) ++b;
    std::size_t e = sv.size();
    while (e > b && std::isspace(static_cast<unsigned char>(sv[e - 1])) != 0) --e;
    return std::string(sv.substr(b, e - b));
}

inline std::string CacheKindLabel(std::string_view kind) {
    if (kind == "pkg") return "依赖包 (pkg)";
    if (kind == "std") return "std 模块 (std)";
    if (kind == "tool") return "宿主工具 (tool)";
    if (kind == "unit") return "编译单元 (unit)";
    if (kind == "program-out") return "程序输出 (program-out)";
    if (kind == "work") return "工作目录 (work)";
    return std::string(kind);
}

} // namespace hxlings::mcpp_ic_detail

export namespace hxlings {

[[huxerui::composable]]
View McppIndexesSearchTabView(
    std::shared_ptr<XlingsStore> store,
    TaskScope tasks,
    ToastHandle toast,
    DialogHandle dialog,
    ViewHandle search_handle
) {
    const ThemeSpec& theme = UseTheme();
    const StatusPalette sp = ResolveStatusPalette(theme);

    const auto& repos = store->mcpp_indexes.Get();
    const auto& results = store->mcpp_search_results.Get();
    const bool searching = store->searching_mcpp.Get();
    const bool has_searched = store->has_searched_mcpp.Get();

    auto query_input = UseState(TextEditingValue::FromText(""));
    auto all_versions = UseState<bool>(false);

    auto trigger_search = [store, tasks, query_input, all_versions] {
        const std::string kw = mcpp_ic_detail::TrimText(query_input.Get().text);
        store->SearchMcppPackagesAsync(tasks, kw, all_versions.Get());
    };

    // Card 1: Configured Registries
    std::vector<View> repo_rows;
    for (std::size_t i = 0; i < repos.size(); ++i) {
        const auto& r = repos[i];
        std::vector<View> badges;
        if (r.is_default) {
            badges.push_back(StatusBadge("默认索引", sp.success, sp.success_bg));
        }
        if (!r.state.empty()) {
            const bool is_fresh = (r.state == "fresh" || r.state == "ok");
            badges.push_back(StatusBadge(
                r.state + (r.refreshed.empty() ? std::string{} : (" · " + r.refreshed)),
                is_fresh ? sp.success : sp.warning,
                is_fresh ? sp.success_bg : sp.warning_bg
            ));
        }
        if (!r.revision.empty()) {
            badges.push_back(StatusBadge("rev " + r.revision, sp.info, sp.info_bg));
        }

        std::vector<View> r_actions;
        r_actions.push_back(
            ActionButton(
                "更新",
                ButtonTone::Secondary,
                [store, tasks, toast, name = r.name] {
                    store->UpdateMcppIndexAsync(tasks, toast, name);
                },
                true,
                icons::RefreshIcon(),
                true
            )
        );
        if (!r.local_path.empty()) {
            r_actions.push_back(
                ActionButton(
                    "打开目录",
                    ButtonTone::Ghost,
                    [store, toast, p = r.local_path] {
                        if (!store->OpenMcppDirectory(p)) {
                            store->ShowToastSafe("无法打开本地索引目录", toast);
                        }
                    },
                    true,
                    icons::ExternalLinkIcon(),
                    true
                )
            );
        }
        if (!r.is_default && r.name != "xim") {
            r_actions.push_back(
                ActionButton(
                    "移除",
                    ButtonTone::Danger,
                    [dialog, store, tasks, toast, name = r.name] {
                        dialog.Show(
                            "移除 mcpp 索引仓库",
                            "确定移除索引 `" + name + "`？（对应 `mcpp index remove " + name + "`）",
                            "确认移除",
                            "取消",
                            [store, tasks, toast, name] {
                                store->RemoveMcppIndexAsync(tasks, toast, name);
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

        repo_rows.push_back(
            Column {
                Row {
                    Text(r.name, TextRole::Title)
                        .Style(TextStyle{
                            .font = Font::Monospace(14.0F).WithWeight(FontWeight::Bold),
                            .foreground = r.is_default ? theme.colors.primary : theme.colors.on_surface,
                        })
                        .With(Grow(1.0F)),
                    Flow(std::move(r_actions)).With(Spacing(6.0F)),
                }.With(Spacing(8.0F), CrossAlign(CrossAxisAlignment::Center)),
                Flow(std::move(badges)).With(Spacing(6.0F)),
                !r.url.empty()
                    ? Text(r.url, TextRole::Label)
                          .Style(TextStyle{
                              .font = Font::Monospace(12.0F),
                              .foreground = theme.colors.on_surface_variant,
                          })
                    : View{},
                !r.local_path.empty()
                    ? Text("本地路径: " + r.local_path, TextRole::Label)
                          .Style(TextStyle{
                              .font = Font::Monospace(11.5F),
                              .foreground = theme.colors.on_surface_variant,
                          })
                    : View{},
            }.With(
                Padding(12.0F),
                Spacing(6.0F),
                Background(sp.card_elevated_bg),
                Border{r.is_default ? WithAlpha(theme.colors.primary, 0.4F) : sp.border_soft, 1.0F},
                CornerRadius(10.0F),
                CrossAlign(CrossAxisAlignment::Stretch)
            ).Key("mcpp-idx-" + r.name + "-" + std::to_string(i))
        );
    }

    View index_card = Card(
        Column {
            SectionHeader(
                "已配置包索引仓库 (" + std::to_string(repos.size()) + ")",
                "管理 mcpp 全局 C++23 模块索引（默认同步 mcpplibs 与 xim-pkgindex）",
                Flow {
                    ActionButton(
                        "添加索引",
                        ButtonTone::Secondary,
                        [dialog, store, tasks, toast] {
                            dialog.Show([store, tasks, toast](DialogContext ctx) {
                                return McppAddIndexDialogContent(ctx, store, tasks, toast);
                            });
                        },
                        true,
                        icons::PlusIcon(),
                        true
                    ).Key("mcpp-open-add-index-btn"),
                    ActionButton(
                        "全部更新",
                        ButtonTone::Primary,
                        [store, tasks, toast] { store->UpdateMcppIndexAsync(tasks, toast, {}); },
                        true,
                        icons::RefreshIcon(),
                        true
                    ),
                }.With(Spacing(6.0F))
            ),
            repo_rows.empty()
                ? EmptyState(icons::IndexIcon(), "暂无已配置的 mcpp 索引", "点击「添加索引」或先执行 `mcpp self init`")
                : Column(std::move(repo_rows)).With(Spacing(8.0F), CrossAlign(CrossAxisAlignment::Stretch)),
        }.With(Spacing(12.0F), CrossAlign(CrossAxisAlignment::Stretch))
    );

    // Card 2: Package Search
    std::vector<View> pkg_rows;
    for (std::size_t i = 0; i < results.size(); ++i) {
        const auto& pkg = results[i];
        std::vector<View> meta_badges;
        if (!pkg.index_name.empty()) {
            meta_badges.push_back(StatusBadge(pkg.index_name, sp.info, sp.info_bg));
        }
        for (const auto& lic : pkg.licenses) {
            if (!lic.empty()) {
                meta_badges.push_back(StatusBadge(lic, theme.colors.on_surface_variant, sp.muted_bg));
            }
        }
        const std::size_t ver_limit = std::min<std::size_t>(pkg.versions.size(), 6);
        for (std::size_t vi = 0; vi < ver_limit; ++vi) {
            meta_badges.push_back(StatusBadge("v" + pkg.versions[vi], sp.success, sp.success_bg));
        }
        if (pkg.versions.size() > ver_limit) {
            meta_badges.push_back(StatusBadge(
                "+" + std::to_string(pkg.versions.size() - ver_limit) + " 版本",
                theme.colors.on_surface_variant,
                sp.muted_bg
            ));
        }

        const std::string add_spec =
            (!pkg.ns.empty() ? (pkg.ns + ".") : std::string{}) +
            pkg.name +
            (!pkg.versions.empty() ? ("@" + pkg.versions.front()) : std::string{});

        std::vector<View> pkg_actions;
        if (!pkg.repo_url.empty()) {
            pkg_actions.push_back(
                ActionButton(
                    "打开仓库",
                    ButtonTone::Ghost,
                    [store, toast, url = pkg.repo_url] {
                        store->OpenUrl(toast, url);
                    },
                    true,
                    icons::ExternalLinkIcon(),
                    true
                )
            );
        }

        pkg_rows.push_back(
            Column {
                Row {
                    Text(pkg.id.empty() ? pkg.name : pkg.id, TextRole::Title)
                        .Style(TextStyle{
                            .font = Font::Monospace(13.5F).WithWeight(FontWeight::Bold),
                            .foreground = theme.colors.on_surface,
                        })
                        .With(Grow(1.0F)),
                    Flow(std::move(pkg_actions)).With(Spacing(6.0F)),
                }.With(Spacing(8.0F), CrossAlign(CrossAxisAlignment::Center)),
                !pkg.description.empty()
                    ? Text(pkg.description, TextRole::Body)
                          .Style(TextStyle{
                              .font = Font::System(12.5F),
                              .foreground = theme.colors.on_surface_variant,
                          })
                    : View{},
                Flow(std::move(meta_badges)).With(Spacing(6.0F)),
                Text("添加依赖: mcpp add " + add_spec, TextRole::Label)
                    .Style(TextStyle{
                        .font = Font::Monospace(11.5F),
                        .foreground = theme.colors.primary,
                    }),
            }.With(
                Padding(12.0F),
                Spacing(6.0F),
                Background(sp.card_elevated_bg),
                CornerRadius(8.0F),
                CrossAlign(CrossAxisAlignment::Stretch)
            ).Key("mcpp-pkg-" + pkg.id + "-" + std::to_string(i))
        );
    }

    View search_card = Card(
        Column {
            SectionHeader(
                "搜索 C++23 模块包 (mcpp search)",
                "在已配置的 mcpp 索引中检索模块库与版本列表"
            ),
            Row {
                SearchBox(query_input, SearchBoxOptions{
                    .placeholder = "输入包名或关键词（如 huxerui、nlohmann、os）...",
                    .focus_handle = search_handle,
                    .input_key = "mcpp-search-input",
                    .on_submitted = trigger_search,
                    .on_clear = [store, tasks] { store->SearchMcppPackagesAsync(tasks, {}, false); },
                }).With(Grow(1.0F)),
                ActionButton(
                    "搜索",
                    ButtonTone::Primary,
                    trigger_search,
                    true,
                    icons::SearchIcon(),
                    true,
                    searching
                ).Key("mcpp-search-submit-btn"),
            }.With(Spacing(8.0F), CrossAlign(CrossAxisAlignment::Center)),
            Row {
                Checkbox(all_versions.Get())
                    .OnChanged([all_versions](bool v) mutable { all_versions = v; }),
                Text("显示全部历史版本 (--all-versions)", TextRole::Label)
                    .Style(TextStyle{.foreground = theme.colors.on_surface_variant})
                    .With(Grow(1.0F)),
            }.With(Spacing(6.0F), CrossAlign(CrossAxisAlignment::Center)),
            pkg_rows.empty()
                ? EmptyState(
                      icons::SearchIcon(),
                      has_searched ? "未找到匹配的 mcpp 包" : "输入关键词搜索 mcpp 生态包",
                      has_searched ? "尝试更换关键词或先点击上方「全部更新」刷新本地索引" : "按回车或点击「搜索」发起检索"
                  )
                : Column(std::move(pkg_rows)).With(Spacing(8.0F), CrossAlign(CrossAxisAlignment::Stretch)),
        }.With(Spacing(12.0F), CrossAlign(CrossAxisAlignment::Stretch))
    );

    return ScrollView(
        Column {
            std::move(index_card),
            std::move(search_card),
        }.With(
            Padding(20.0F),
            Spacing(14.0F),
            CrossAlign(CrossAxisAlignment::Stretch)
        )
    ).With(Grow(1.0F));
}

[[huxerui::composable]]
View McppCacheTabView(
    std::shared_ptr<XlingsStore> store,
    TaskScope tasks,
    ToastHandle toast,
    DialogHandle dialog
) {
    const ThemeSpec& theme = UseTheme();
    const StatusPalette sp = ResolveStatusPalette(theme);

    const auto& cache = store->mcpp_cache.Get();
    const bool loading_cache = store->loading_mcpp_cache.Get();
    auto kind_tab = UseState<std::size_t>(0); // 0=全部 1=pkg 2=std 3=tool 4=unit 5=work

    const std::vector<std::string> kind_filters{"", "pkg", "std", "tool", "unit", "work"};
    const std::size_t k_idx = std::min(kind_tab.Get(), kind_filters.size() - 1);
    const std::string active_kind = kind_filters[k_idx];

    View stats_row = Row {
        StatCard(
            "缓存总占用",
            FormatMcppByteSize(cache.total_bytes),
            cache.root.empty() ? std::string("等待加载缓存统计") : cache.root,
            icons::PackagesIcon(),
            theme.colors.primary,
            [store, toast, dir = cache.root] {
                if (!dir.empty()) (void)store->OpenMcppDirectory(dir);
            }
        ).With(Grow(1.0F)),
        StatCard(
            "缓存条目数",
            std::to_string(cache.total_entries),
            "共 " + std::to_string(cache.kind_summaries.size()) + " 类缓存条目",
            icons::IndexIcon(),
            sp.info,
            [store, tasks] { store->RefreshMcppCache(tasks, true); }
        ).With(Grow(1.0F)),
    }.With(Spacing(14.0F));

    // Kind breakdown
    std::vector<View> kind_rows;
    for (std::size_t i = 0; i < cache.kind_summaries.size(); ++i) {
        const auto& ks = cache.kind_summaries[i];
        const float ratio = (cache.total_bytes > 0)
                                ? static_cast<float>(static_cast<double>(ks.total_bytes) /
                                                     static_cast<double>(cache.total_bytes))
                                : 0.0F;
        const int pct = static_cast<int>(std::round(ratio * 100.0F));
        kind_rows.push_back(
            Row {
                StatusBadge(mcpp_ic_detail::CacheKindLabel(ks.kind), sp.info, sp.info_bg),
                Text(std::to_string(ks.entry_count) + " 条", TextRole::Label)
                    .Style(TextStyle{.foreground = theme.colors.on_surface_variant}),
                Spacer{}.With(Grow(1.0F)),
                Text(FormatMcppByteSize(ks.total_bytes) + " (" + std::to_string(pct) + "%)", TextRole::Label)
                    .Style(TextStyle{
                        .font = Font::Monospace(12.5F).WithWeight(FontWeight::SemiBold),
                        .foreground = theme.colors.on_surface,
                    }),
            }.With(
                Padding(EdgeInsets::Symmetric(10.0F, 7.0F)),
                Spacing(8.0F),
                Background(sp.card_elevated_bg),
                CornerRadius(8.0F),
                CrossAlign(CrossAxisAlignment::Center)
            ).Key("mcpp-cache-kind-" + ks.kind + "-" + std::to_string(i))
        );
    }

    View actions_card = Card(
        Column {
            SectionHeader(
                "缓存治理与分类分布",
                "支持按容量/时间预算回收（GC）、过期清理（Prune）、分类清空与磁盘完整性校验",
                RefreshButton(
                    "刷新缓存",
                    [store, tasks] { store->RefreshMcppCache(tasks, true); },
                    loading_cache
                ).Key("mcpp-cache-refresh-btn")
            ),
            Flow {
                ActionButton(
                    "按预算 GC 回收",
                    ButtonTone::Primary,
                    [dialog, store, tasks, toast] {
                        dialog.Show([store, tasks, toast](DialogContext ctx) {
                            return McppCacheGcDialogContent(ctx, store, tasks, toast);
                        });
                    },
                    true,
                    icons::TrashIcon(),
                    true
                ).Key("mcpp-open-cache-gc-btn"),
                ActionButton(
                    "清理 30 天未访问 (Prune)",
                    ButtonTone::Secondary,
                    [dialog, store, tasks, toast] {
                        dialog.Show(
                            "清理过期构建缓存",
                            "将执行 `mcpp cache prune --older-than 30d`，移除 30 天内未被构建访问的缓存条目。",
                            "立即清理",
                            "取消",
                            [store, tasks, toast] { store->RunMcppCachePruneAsync(tasks, toast, "30d"); },
                            {}
                        );
                    },
                    true,
                    icons::TrashIcon(),
                    true
                ),
                ActionButton(
                    "分类清理 Clean",
                    ButtonTone::Secondary,
                    [dialog, store, tasks, toast] {
                        dialog.Show([store, tasks, toast](DialogContext ctx) {
                            return McppCacheCleanDialogContent(ctx, store, tasks, toast);
                        });
                    },
                    true,
                    icons::WrenchIcon(),
                    true
                ).Key("mcpp-open-cache-clean-btn"),
                ActionButton(
                    "校验完整性 Verify",
                    ButtonTone::Secondary,
                    [store, tasks, toast] { store->RunMcppCacheVerifyAsync(tasks, toast); },
                    true,
                    icons::ShieldIcon(),
                    true
                ),
                ActionButton(
                    "打开缓存目录",
                    ButtonTone::Ghost,
                    [store, toast, dir = cache.root] {
                        if (!store->OpenMcppDirectory(dir)) {
                            store->ShowToastSafe("无法打开构建缓存目录", toast);
                        }
                    },
                    !cache.root.empty(),
                    icons::ExternalLinkIcon(),
                    true
                ),
            }.With(Spacing(8.0F)),
            kind_rows.empty()
                ? EmptyState(
                      icons::PackagesIcon(),
                      loading_cache ? "正在扫描全局构建缓存..." : "构建缓存为空或尚未加载",
                      "点击「刷新缓存」统计 $MCPP_HOME/build-cache/v1 的分类占用"
                  )
                : Column(std::move(kind_rows)).With(Spacing(6.0F), CrossAlign(CrossAxisAlignment::Stretch)),
        }.With(Spacing(12.0F), CrossAlign(CrossAxisAlignment::Stretch))
    );

    // Top largest cache entries
    std::vector<View> entry_rows;
    for (std::size_t i = 0; i < cache.top_entries.size(); ++i) {
        const auto& e = cache.top_entries[i];
        if (!active_kind.empty() && e.kind != active_kind) continue;
        if (entry_rows.size() >= 40) break;

        entry_rows.push_back(
            Column {
                Row {
                    StatusBadge(e.kind, sp.info, sp.info_bg),
                    Text(e.label.empty() ? e.key : e.label, TextRole::Body)
                        .Style(TextStyle{
                            .font = Font::Monospace(12.0F).WithWeight(FontWeight::Medium),
                            .foreground = theme.colors.on_surface,
                        })
                        .With(Grow(1.0F)),
                    Text(FormatMcppByteSize(e.bytes), TextRole::Label)
                        .Style(TextStyle{
                            .font = Font::Monospace(12.0F).WithWeight(FontWeight::SemiBold),
                            .foreground = theme.colors.primary,
                        }),
                }.With(Spacing(8.0F), CrossAlign(CrossAxisAlignment::Center)),
                Row {
                    Text(
                        "key: " + e.key + " · " + std::to_string(e.files) + " 文件 · 最近访问: " +
                            FormatMcppRelativeAge(e.accessed),
                        TextRole::Label
                    ).Style(TextStyle{
                        .font = Font::System(11.5F),
                        .foreground = theme.colors.on_surface_variant,
                    }).With(Grow(1.0F)),
                    !e.complete
                        ? StatusBadge("未完整", sp.warning, sp.warning_bg)
                        : View{},
                }.With(Spacing(6.0F), CrossAlign(CrossAxisAlignment::Center)),
            }.With(
                Padding(EdgeInsets::Symmetric(10.0F, 8.0F)),
                Spacing(4.0F),
                Background(sp.card_elevated_bg),
                CornerRadius(8.0F),
                CrossAlign(CrossAxisAlignment::Stretch)
            ).Key("mcpp-ce-" + e.key + "-" + std::to_string(i))
        );
    }

    View entries_card = Card(
        Column {
            SectionHeader(
                "最大缓存条目 Top 40",
                "按体积倒序展示最占空间的缓存项，便于定位清理目标"
            ),
            Row {
                Tabs({"全部", "pkg", "std", "tool", "unit", "work"}, k_idx)
                    .OnChanged([kind_tab](std::size_t idx) mutable { kind_tab = idx; }),
                Spacer{}.With(Grow(1.0F)),
            }.With(CrossAlign(CrossAxisAlignment::Center)),
            entry_rows.empty()
                ? EmptyState(icons::PackagesIcon(), "当前分类下暂无高占用条目", "切换其他分类或点击「刷新缓存」")
                : Column(std::move(entry_rows)).With(Spacing(6.0F), CrossAlign(CrossAxisAlignment::Stretch)),
        }.With(Spacing(12.0F), CrossAlign(CrossAxisAlignment::Stretch))
    );

    return ScrollView(
        Column {
            std::move(stats_row),
            std::move(actions_card),
            std::move(entries_card),
        }.With(
            Padding(20.0F),
            Spacing(14.0F),
            CrossAlign(CrossAxisAlignment::Stretch)
        )
    ).With(Grow(1.0F));
}

} // namespace hxlings
