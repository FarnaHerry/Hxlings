export module hxlings.page.mcpp;

import std;
import huxerui;
import hxlings.theme;
import hxlings.icons;
import hxlings.store;
import hxlings.components;
import hxlings.mcpp.types;
import hxlings.page.mcpp.toolchains;
import hxlings.page.mcpp.index_cache;
import hxlings.page.mcpp.env_dialogs;

using namespace huxerui;

namespace hxlings::mcpp_page_detail {

[[huxerui::composable]]
View McppNotInstalledView(
    std::shared_ptr<XlingsStore> store,
    TaskScope tasks,
    ToastHandle toast
) {
    const ThemeSpec& theme = UseTheme();
    return Column {
        Spacer{}.With(Grow(1.0F)),
        Card(
            Column {
                EmptyState(
                    icons::McppIcon(),
                    "未检测到 mcpp 构建工具",
                    "mcpp 是与 xlings 深度绑定的现代 C++23 模块构建工具；可通过 xlings 一键安装 xim:mcpp。"
                ),
                Row {
                    Spacer{}.With(Grow(1.0F)),
                    ActionButton(
                        "通过 xlings 安装 mcpp (xim:mcpp)",
                        ButtonTone::Primary,
                        [store, tasks, toast] { store->InstallMcppViaXlingsAsync(tasks, toast); },
                        true,
                        icons::DownloadIcon()
                    ).Key("mcpp-install-via-xlings-btn"),
                    ActionButton(
                        "重新检测",
                        ButtonTone::Secondary,
                        [store, tasks] { store->RefreshMcpp(tasks, true); },
                        true,
                        icons::RefreshIcon()
                    ),
                    Spacer{}.With(Grow(1.0F)),
                }.With(Spacing(10.0F)),
            }.With(Spacing(14.0F), CrossAlign(CrossAxisAlignment::Stretch))
        ).With(Frame{.width = 520.0F}),
        Spacer{}.With(Grow(1.0F)),
    }.With(
        Padding(24.0F),
        Grow(1.0F),
        Background(theme.colors.background),
        CrossAlign(CrossAxisAlignment::Center)
    );
}

} // namespace hxlings::mcpp_page_detail

export namespace hxlings {

[[huxerui::composable]]
View McppPage() {
    const auto store = UseService<XlingsStore>();
    const TaskScope tasks = UseApplicationTaskScope();
    const TaskScope ui_tasks = UseTaskScope();
    const ToastHandle toast = UseToast();
    const DialogHandle dialog = UseDialog();
    const ThemeSpec& theme = UseTheme();

    const ViewHandle filter_handle = UseViewHandle();
    const ViewHandle search_handle = UseViewHandle();

    const std::size_t tab_idx = store->mcpp_tab.Get();
    const bool mcpp_avail = store->mcpp_available.Get();
    const bool loading_mcpp = store->loading_mcpp.Get();

    Lifecycle([store, tasks, tab_idx] {
        if (store->skip_initial_refresh || store->active_nav.Get() != 5) return;
        store->RefreshMcpp(tasks, false);
        if (tab_idx == 2) {
            store->RefreshMcppCache(tasks, false);
        }
    }, store->active_nav.Get(), tab_idx);

    Lifecycle([store, ui_tasks, filter_handle, search_handle, tab_idx] {
        if (store->active_nav.Get() == 5 && store->ConsumeFocusSearchNonce()) {
            const ViewHandle target = (tab_idx == 1) ? search_handle : filter_handle;
            ui_tasks.Post([target] {
                (void)target.RequestFocus(true);
            });
        }
    }, store->focus_search_nonce.Get(), tab_idx);

    View header = Row {
        Column {
            Text("mcpp 工具链与生态管理", TextRole::Title)
                .Style(TextStyle{
                    .font = Font::System(18.0F).WithWeight(FontWeight::Bold),
                    .foreground = theme.colors.on_surface,
                }),
            Text("C++23 私有工具链、目标平台、模块索引、全局构建缓存与私有 xlings 绑定治理", TextRole::Label)
                .Style(TextStyle{.foreground = theme.colors.on_surface_variant}),
        }.With(Spacing(2.0F), Grow(1.0F)),
        Flow {
            ActionButton(
                "通过 xlings 更新",
                ButtonTone::Secondary,
                [dialog, store, tasks, toast] {
                    dialog.Show(
                        "通过 xlings 更新 mcpp",
                        "将通过全局 xlings 安装或升级 `xim:mcpp` 软件包。",
                        "立即更新",
                        "取消",
                        [store, tasks, toast] { store->InstallMcppViaXlingsAsync(tasks, toast); },
                        {}
                    );
                },
                true,
                icons::DownloadIcon(),
                true
            ),
            RefreshButton(
                "刷新 mcpp",
                [store, tasks, tab_idx] {
                    store->RefreshMcpp(tasks, true);
                    if (tab_idx == 2) store->RefreshMcppCache(tasks, true);
                },
                loading_mcpp
            ).Key("mcpp-refresh-btn"),
        }.With(Spacing(8.0F)),
    }.With(
        Padding(EdgeInsets::Symmetric(20.0F, 10.0F)),
        Spacing(12.0F),
        Background(theme.colors.surface),
        CrossAlign(CrossAxisAlignment::Center)
    );

    View tab_bar = Row {
        Tabs({"工具链与目标", "索引与包搜索", "构建缓存", "环境与诊断"}, tab_idx)
            .OnChanged([store](std::size_t idx) { store->mcpp_tab = idx; }),
        Spacer{}.With(Grow(1.0F)),
    }.With(
        Padding(EdgeInsets::Symmetric(20.0F, 6.0F)),
        Background(theme.colors.surface),
        CrossAlign(CrossAxisAlignment::Center)
    );

    View content = View{};
    if (!mcpp_avail && !loading_mcpp) {
        content = mcpp_page_detail::McppNotInstalledView(store, tasks, toast);
    } else if (tab_idx == 0) {
        content = McppToolchainsTabView(store, tasks, toast, dialog, filter_handle);
    } else if (tab_idx == 1) {
        content = McppIndexesSearchTabView(store, tasks, toast, dialog, search_handle);
    } else if (tab_idx == 2) {
        content = McppCacheTabView(store, tasks, toast, dialog);
    } else {
        content = McppEnvDoctorTabView(store, tasks, toast, dialog);
    }

    return Column {
        std::move(header),
        Divider(),
        std::move(tab_bar),
        Divider(),
        std::move(content),
    }.With(Grow(1.0F), CrossAlign(CrossAxisAlignment::Stretch));
}

} // namespace hxlings
