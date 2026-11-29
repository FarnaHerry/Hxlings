---
name: cross-platform-packaging-icons
description: >-
  Use this skill when regenerating or changing application/tray icons, modifying
  mcpp.toml packaging or resource metadata, updating build.mcpp packaging logic,
  adjusting Linux/macOS/Windows native window icon behavior in
  src/platform_icon.cppm, editing .github/workflows/ci.yml or release.yml, or
  cutting/publishing releases and updating Casks/hxlings.rb.
---

# Cross-Platform Packaging, Logo Assets & Release Skill

本指南说明 Hxlings 品牌 Logo 资产管线、`mcpp.toml` 声明、三端原生任务栏/Dock 图标适配以及打包与 CI/Release 验证步骤。

## 1. Logo 资产源文件与派生生成

唯一设计源为矢量文件 [hxlings.svg](../../platform/linux/package/hxlings.svg)，修改 Logo 后需同步重新生成 4 个派生文件（使用本机 `python3` + `cairosvg` + `Pillow`）：
- `resources/images/hxlings.png`：256×256 RGBA PNG（供窗口标题栏 `app::images::hxlings`、macOS `NSImage` 及 Linux GTK 主题检索）
- `resources/images/tray_icon.png`：64×64 RGBA PNG（供 `SystemTrayHandle::Show(app::images::tray_icon, ...)`）
- `platform/windows/app.ico`：包含 16、24、32、48、64、128、256 多分辨率 PNG-in-ICO（嵌入 PE 序号 1 资源，并供 MSI / Burn Setup 安装器使用）
- `platform/macos/AppIcon.icns`：`icns` 容器写入 `icp4`(16)、`icp5`(32)、`icp6`(64)、`ic07`(128)、`ic08`(256)、`ic09`(512)、`ic10`(1024) PNG 块（`huxerui.rules` 自动打包进 `Hxlings.app/Contents/Resources/AppIcon.icns`）

校验生成的资产：
```bash
file resources/images/hxlings.png resources/images/tray_icon.png platform/windows/app.ico platform/macos/AppIcon.icns
```

## 2. `mcpp.toml` 与三端运行时图标契约

1. **`mcpp.toml` 关键字段**：
   - `[package.metadata.huxerui]`：`name = "Hxlings"`、`id = "io.github.farnaherry.hxlings"`、`resources = "resources"`（触发 `hrc` 编译与 `app.resources` 模块导出）。
   - `[resources]`：`icon = "platform/windows/app.ico"`（嵌入 Windows PE 序号 1 图标）。
   - `[targets.hxlings]`：`kind = "app"`、`main = "src/main.cpp"`、`windows_subsystem = "windows"`、`windows_entry = "main"`。
2. **`src/platform_icon.cppm` 运行时行为**：
   - **Linux**：`PreparePlatformStartup()` 调用 `g_set_prgname("hxlings")` 并处理混合 Wayland 会话回退；`ApplyPlatformApplicationIcon()` 在 `InstallApplication` 阶段调用 `gtk_icon_theme_add_search_path` 添加 `<resources>/huxerui/app/images` 并调用 `gtk_window_set_default_icon_name("hxlings")`。
   - **macOS**：`ApplyPlatformApplicationIcon()` 通过 `mcpplibs::os::macos::objc` 将 `hxlings.png` 设为 `[NSApplication sharedApplication].applicationIconImage`（弥补无 bundle 直接 `mcpp run` 时的 Dock 图标）。
   - **Windows**：`ApplyPlatformWindowIcon()` 在窗口创建后动态查找当前线程顶层窗口，从 PE 序号 1 通过 `LoadImageW` 读取大小图标并发送 `WM_SETICON`（解决 HuxerUI 默认 `WNDCLASSEXW` 未设置 `hIcon`/`hIconSm` 的问题）。

## 3. 多平台打包、CI 检查与安全释放原则

1. **打包产物矩阵**：
   - Linux（`.deb` / `.rpm` 使用 `mcpp pack hxlings --release --mode system --pkg-format <fmt>`）：直接依赖发行版原生库（`deb` 声明 `libgtk-4-1 (>= 4.14)` / `libepoxy0 (>= 1.5)` / `libsoup-3.0-0 (>= 3.0)` 等，`rpm` 声明 `lib*.so.*()(64bit)`）。[build.mcpp](../../build.mcpp) 通过生成 `glibc_compat_x86_64.c`（`--wrap=sqrtf/atan2f/remainder` 绑定 `GLIBC_2.2.5`）将可执行文件最高符号版本压到 `GLIBC_2.38`。
   - Linux（`.tar.xz` / `.AppImage` 使用 `mcpp pack hxlings --release --mode self-contained --pkg-format <fmt>`）：随附 `lib/ld-linux-x86-64.so.2`、`lib/libc.so.6`、`lib/libm.so.6` 与 `lib/gconv/`；必须在随附加载器 `--library-path` 中将宿主 GPU 搜索路径追加在 `$here/lib` 之后（`AppImage` 由 `build.mcpp` 自动修补 `stage/hxlings` 与 `stage/run.sh`，`tar.xz` 由 CI 重封装修补），否则 `libepoxy` 无法 `dlopen` 宿主 OpenGL 驱动导致 GTK4 退化为 `GskCairoRenderer` 粉色块；同时 `src/platform_icon.cppm` 通过 `MCPP_BUNDLE_DIR` 自动设置 `HUXERUI_RESOURCES_DIR`。为控制自包含压缩包体积，[build.mcpp](../../build.mcpp)（`strip_linux_self_contained_stage`）与 CI 均会对 `lib/` 内未 strip 的非软链 ELF 共享库执行安全裁剪（`ld-linux-*.so*` / `libc.so*` 用 `--strip-debug`，其余用 `--strip-unneeded`），且便携包采用 `xz -T0 -6` 输出 `.tar.xz`。
   - Windows：`zip`、`msi`、`setup`（WiX v5 Burn，无需 `--mode`）：
     - `build.mcpp` 在 Windows 下调用 `mcpp::dist::wix::generate` 并传入自定义 `Hxlings-package.wxs`（含 `<MediaTemplate EmbedCab="yes" />`、`app.ico` / `ARPPRODUCTICON`、开始菜单与条件桌面快捷方式 `CREATE_DESKTOP_SHORTCUT = 1`）。
     - `platform/windows/package/` 为独立 HuxerUI 安装器 UI 子包（`hxlings-installer.exe`，使用 `xim:wix@5.0.2-1` 的 `balutil.lib` / `dutil.lib` / `mbanative.dll` 与 10 种语言资源）；`HXLINGS_WINDOWS_INSTALLER_DIR` 将其产物注入 `Hxlings-bundle.wxs` 的 `<BootstrapperApplication>` + `HxlingsInstallerPayloads`，替代 WiX 默认界面。
   - macOS：`tar.xz`（CI 将 `mcpp pack --pkg-format tar` 产物重封装为 `.tar.xz`）、`dmg`（无需 `--mode`）
2. **CI 归档检查要点（`.github/workflows/ci.yml`）**：
   - `set -o pipefail` 下禁止 `tar -tJf ... | grep -q`（会触发 SIGPIPE 141），应先存入变量再过滤检查。
   - Linux `tar.xz`/`deb`、macOS `tar.xz`/`dmg`、Windows `msi` 文件表必须同时包含 `huxerui/resources.bin`、`app/images/hxlings.png`、`app/images/tray_icon.png`。
   - macOS CI 门禁：使用 `ruby -c Casks/hxlings.rb` 校验 Cask 语法；对 `.tar.xz` 解出的 `bin/hxlings` 执行 `codesign --verify --strict`；只读挂载 `.dmg` 验证 `Hxlings.app`、`Applications` 软链、`Info.plist`、`AppIcon.icns`、`resources.bin` 与 `codesign --verify --deep --strict`。
   - Windows `.msi` 与 `-setup.exe` 门禁：校验 `.msi >= 2MB`、`Media.Cabinet` 以 `#` 开头、快捷方式与 `ARPPRODUCTICON` 齐全，并将孤立 `.msi` 拷入空目录执行 `msiexec /a` 验证可解出 `hxlings.exe` + 运行时 DLL + `resources.bin`；对 `-setup.exe` 执行 `wix burn extract <bundle> -out ... -outba ...` 验证内置 `hxlings-installer.exe`、`mbanative.dll`、CRT DLL 与安装器资源且不含 `WixStandardBootstrapperApplication`。
   - Linux `.deb`/`.rpm` 原生依赖门禁：校验不打包 `libc.so.6`/`libgtk-4.so.1`、声明了发行版依赖，且在 `ubuntu-24.04` 实装 `.deb` 并确认 `readelf -V` 无 `GLIBC_2.39+`、`/usr/bin/ldd` 全部正常解析。
   - Linux 自包含 `.tar.xz`/`.AppImage` 门禁：校验 `lib/ld-linux-x86-64.so.2`、`lib/libc.so.6`、`lib/libm.so.6`、`lib/gconv/`、`MCPP_BUNDLE_DIR` 与 `/usr/lib/x86_64-linux-gnu:/usr/lib64` 均存在，且随附链接器 `--list` 全量解析无 `not found`，并校验压缩后体积阈值（`.tar.xz < 25MB`、`.AppImage < 26MB`）。
3. **本地打包烟测、GitHub Pages 软件源与发布**：
   ```bash
   mcpp pack hxlings --release --mode self-contained --pkg-format tar --output /tmp/hxlings-check.tar.gz
   tar -tzf /tmp/hxlings-check.tar.gz | grep -E 'resources\.bin|app/images/(hxlings|tray_icon)\.png|ld-linux-x86-64\.so\.2'
   rm -f /tmp/hxlings-check.tar.gz
   ```
   - `.github/workflows/release.yml` 由 `v*` Tag 触发，负责三端构建、校验全部 9 个平台产物、生成 `SHA256SUMS.txt` 并创建/更新 GitHub Release（自动附加 Linux 软件源与 macOS Ad-hoc Gatekeeper 放行说明）；发版全流程与 Release 后同步 `Casks/hxlings.rb` 见第 4 节。切勿强制改写既有已发布 Tag。
   - `.github/workflows/publish-linux-repo.yml` 为独立工作流，在默认分支 `main` 上下文运行（通过 `workflow_run` 监听 `Release` 成功完成、`push` 监听源站/脚本变更，或 `workflow_dispatch` 手动指定 `tag`），使用 `scripts/build-linux-repo.sh` 与项目专属 `GPG_PRIVATE_KEY` Secret 对 `.rpm`/`.deb` 及元数据签名，搭配 `docs/site/index.html`、`scripts/setup-repo.sh` 与 `resources/images/hxlings.png` 部署到 GitHub Pages。

## 4. 发版标准流程（含 Release 后同步 Homebrew Cask）

每次发布 `vX.Y.Z` 版本必须按以下顺序执行，切勿在 `.dmg` 实际产物生成前猜填 `Casks/hxlings.rb` 的 `sha256`：

1. **发版前版本号同步与主干绿灯验证**：
   - 同步更新 `mcpp.toml`、`platform/windows/package/mcpp.toml`、`src/app_updater.cppm` 中的版本号，并新增/更新 `docs/releases/vX.Y.Z.md`。
   - 推送到 `main` 并确认 `.github/workflows/ci.yml` 三端构建与测试全部通过。
2. **创建 Annotated Tag 并验证 Release 工作流**：
   - 确认工作区干净且 `HEAD` 指向已通过 CI 的提交后推送 Tag：
     ```bash
     git tag -a vX.Y.Z -m "Hxlings vX.Y.Z" HEAD
     git push origin refs/tags/vX.Y.Z
     ```
   - 确认 `.github/workflows/release.yml` 全部任务成功：三端构建打包与 `Publish GitHub release`（生成全部 9 个平台包及 `SHA256SUMS.txt`）；完成后确认由 `workflow_run` 自动在 `main` 触发的 `.github/workflows/publish-linux-repo.yml` 成功部署 Linux RPM/APT 源至 GitHub Pages。
   - 禁止覆盖或强推已经生成公开 GitHub Release 的既有 Tag。
3. **Release 完成后强制同步 `Casks/hxlings.rb`（不可遗漏）**：
   - 从已发布的 GitHub Release 拉取 `SHA256SUMS.txt`，提取 `hxlings-X.Y.Z-macos-arm64.dmg` 的真实 `sha256`：
     ```bash
     gh release download vX.Y.Z --pattern SHA256SUMS.txt -O - | grep 'macos-arm64\.dmg$'
     ```
   - 更新 `Casks/hxlings.rb` 中的 `version "X.Y.Z"` 与对应 `sha256`。
   - 若本机安装有 `ruby`，执行 `ruby -c Casks/hxlings.rb` 校验语法（否则在推送 `main` 后由 macOS CI 自动门禁校验）。
   - 仅向 `main` 提交并推送（**不要移动已发布的 `vX.Y.Z` Tag**）：
     ```bash
     git add Casks/hxlings.rb
     git commit -m "chore(cask): bump Homebrew Cask to vX.Y.Z"
     git push origin main
     ```
