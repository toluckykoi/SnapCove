# 构建与打包指南

本文档是 [README](../README.md) 的补充，包含三端的环境要求、构建脚本、打包方式与平台注意事项。

## 通用要求

- **CMake** ≥ 3.21，**Ninja**，**C++20** 编译器。
- **Qt 6.5.3**：Core / Gui / Widgets / Network / Sql / PrintSupport / Concurrent / Qml；测试构建另需 Test，Linux 录屏另需 Multimedia，Linux 另需 DBus（以及 Qt Wayland 平台插件）。
- 第三方依赖按平台存放在 `third_party/<platform>/`（`windows` / `linux` / `macos`），CMake 只查找当前平台目录，不探测系统 OpenCV / FFmpeg。
- OCR 模型位于 `third_party/ocr-models/rapidocr/`，随仓库分发并复制到运行目录 `models/rapidocr/`；缺少模型时配置直接失败，不会降级使用低精度模型。模型缺失或损坏时可重新下载：

```powershell
.\scripts\download-ocr-models.ps1   # Windows：带 SHA-256 校验与无限重试
```

```bash
scripts/download-ocr-models.sh      # macOS / Linux
```

- 三端构建脚本均为三种模式：不带参数只编译正式主程序（`SNAPCOVE_BUILD_TESTS=OFF`）；`-Test` / `--test` 编译测试与调试工具并运行 `ctest`；`-Package` / `--package` 在正式构建后调用对应打包脚本。测试与打包互斥，同时传入会报错退出。

## Linux / X11 与 Wayland

Linux 同时适配 **X11 会话**（Xorg 或 XWayland 的 X11 后端）与 **Wayland 会话**（GNOME / KDE Plasma / Sway、Hyprland 等 wlroots 系 / 任意实现 XDG 门户的桌面）。GNOME 42 路径已在 Ubuntu 22.04 + Qt 6.5.3 + GCC 11 下实测验证；KDE 与 wlroots 路径按对应接口实现（KWin ScreenShot2、grim），尚未在实机环境验证。

Wayland 会话下程序自动切换到 Wayland 采集后端，按桌面能力探测优先级选择：① KDE `org.kde.KWin.ScreenShot2`（`CaptureArea` 经管道读原始像素）；② `grim`（wlroots 系，按 `-g` 取区域）；③ 门户常驻 ScreenCast 流——**默认关闭**，仅在显式设置 `SNAPCOVE_WAYLAND_FAST_CAPTURE=1` 时启用（`org.freedesktop.portal.ScreenCast` + PipeWire，首次以 `persist_mode=2` 请求一次授权并记住选择，`restore_token` 存于配置目录 `screencast.token`，之后复用常驻流取最新帧，截图采集约 2ms，空闲 10 秒自动关闭共享（`SNAPCOVE_WAYLAND_FAST_IDLE` 可调），拒绝授权后写入 `screencast.declined` 不再弹窗；GNOME 上活跃期间顶栏会显示屏幕共享指示，且 token 失效后会重新弹出授权对话框，因此不作为默认）；④ GNOME Shell `org.gnome.Shell.Screenshot`（`flash=false`，不闪屏、无共享指示，默认 GNOME 路径，约 550–760ms）；⑤ `gnome-screenshot` 命令行；⑥ 门户 `Screenshot`。可用 `SNAPCOVE_WAYLAND_CAPTURE=auto|fast|shell|gnome-screenshot|portal|portal-screenshot` 强制采集方式。全局热键在 GNOME 下写入自定义快捷键（`gsettings`，使用 `--trigger-action <actionId>` 触发已运行实例），其它桌面需自行绑定该命令。

### 环境要求

| 依赖 | 说明 |
|------|------|
| 操作系统 | Ubuntu 22.04 / 同类发行版；X11 会话（`DISPLAY` 可用）或 Wayland 会话（GNOME，`WAYLAND_DISPLAY` 可用） |
| 编译器 | GCC 11+ / Clang 14+，C++20 |
| Qt | 6.5.3（`gcc_64`），需 Core / Gui / Widgets / Network / Sql / PrintSupport / Concurrent / Qml / Multimedia / DBus |
| CMake / Ninja | CMake ≥ 3.21（发行版 3.22 即可） |
| OpenCV | 内置 `third_party/linux/opencv`（当前为 4.14.0），不使用系统包 |
| FFmpeg | 内置 `third_party/linux/ffmpeg`（当前为 7.1），不使用系统开发库 |
| X11 | libX11 / Xext / Xrandr / Xfixes / Xi / Xtst / Xcomposite / Xrender / Xinerama / XShm 开发包 |
| Wayland | Qt Wayland 平台插件（随 Qt 安装）；`libpipewire-0.3-dev`（门户 ScreenCast 常驻流，毫秒级截图，推荐）；`grim`（wlroots 桌面）或 `gnome-screenshot`（GNOME 自带）按桌面可选 |
| 音频 | PulseAudio 开发包（`libpulse-dev`，系统音用 sink monitor，麦克风用 source） |
| 无障碍 | AT-SPI2（`libatspi2.0-dev` + 运行中的 `at-spi-bus-launcher`），元素检测需要 |
| 其他 | `libxkbcommon-dev`、`libxkbcommon-x11-dev`、Qt xcb 平台插件运行依赖 |

Qt 建议使用官方在线安装器安装 6.5.3（Ubuntu 22.04 自带的 Qt 6.2 低于项目要求）。`scripts/build-linux.sh` 会自动检测下列系统依赖，缺失时通过 `apt-get install` 自动安装（`--no-install-deps` 可关闭）；也可手动一次安装：

```bash
sudo apt install build-essential cmake ninja-build pkg-config glslang-tools \
  libpulse-dev libatspi2.0-dev \
  libx11-dev libxext-dev libxrandr-dev libxfixes-dev libxi-dev libxtst-dev \
  libxcomposite-dev libxrender-dev libxinerama-dev \
  libxkbcommon-dev libxkbcommon-x11-dev \
  libxcb-cursor0 libxcb-icccm4 libxcb-image0 libxcb-keysyms1 libxcb-render-util0 \
  libxcb-shape0 libxcb-xinerama0 libxcb-xkb1 libxcb-sync1 libxcb-randr0 \
  libxcb-xfixes0 libxcb-shm0 libxcb-util1 libx11-xcb1 libgl1 libegl1
# Wayland 门户 ScreenCast 常驻流（毫秒级截图；缺失时回退 Shell / gnome-screenshot）
sudo apt install libpipewire-0.3-dev
# wlroots / Sway / Hyprland 桌面可选安装 grim
sudo apt install grim
```

Wayland 会话下的限制：无法枚举 / 直采其他应用窗口，悬停高亮与元素检测、滚轮注入、长截图不可用；全局快捷键自动配置仅支持 GNOME 自定义快捷键（只支持带 Ctrl / Alt / Super 修饰键的组合），其它桌面可手动绑定 `--trigger-action <actionId>`；Wayland 无全局光标坐标，`QCursor::pos()` 仅在指针位于本应用窗口（全屏遮罩）时等价于全局坐标，多屏下光标定位尚未验证；取消键 `Esc` 在选区期间由遮罩窗口自身接收（不注册全局 Esc）；贴图窗口的初始位置由合成器决定（以当前活动窗口为锚居中放置，随后脱离锚窗口独立存在，应用启动后无参照窗口时由合成器自行放置）。安装包已随包携带 Qt Wayland 平台插件与 `libQt6WaylandClient`。

GNOME 下如元素检测始终为空，确认无障碍总线已启用：`gsettings set org.gnome.desktop.interface toolkit-accessibility true`（重新登录后生效）。

### 构建与打包

```bash
# 指定 Qt 6.5.3 安装前缀（CMAKE_PREFIX_PATH 或 QTDIR）
export CMAKE_PREFIX_PATH=$HOME/Qt/6.5.3/gcc_64

# 正式构建：只编译主程序 SnapCove（不含测试与调试工具）
scripts/build-linux.sh

# 测试构建：编译主程序、测试与 SnapCoveLongShotTarget / ocr_probe + 单元测试
scripts/build-linux.sh --test

# 正式发布：编译主程序并生成 TGZ/DEB/RPM/AppImage 安装包
scripts/build-linux.sh --package

# 仅对已有正式构建目录打包（不重新编译）
scripts/package-linux.sh --no-build

# 保留已有构建目录，增量编译
scripts/build-linux.sh --no-clean

# 长截图官方验收（需先执行 scripts/build-linux.sh --test 生成 SnapCoveLongShotTarget）
./build/linux-release/bin/SnapCove --longshot-e2e-selftest --repeat 2
```

脚本等价的手动 CMake 流程：

```bash
cmake -S . -B build/linux-release -G Ninja \
  -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_INSTALL_PREFIX=/opt/snapcove \
  -DCMAKE_PREFIX_PATH=$HOME/Qt/6.5.3/gcc_64
cmake --build build/linux-release --parallel --target SnapCove

# 测试与调试构建需显式开启，并全量编译测试与测试辅助工具
cmake -S . -B build/linux-release -DSNAPCOVE_BUILD_TESTS=ON
cmake --build build/linux-release --parallel
ctest --test-dir build/linux-release --output-on-failure

# 安装到 /opt/snapcove
sudo cmake --install build/linux-release

# 手动 cmake --install 不经过包管理器 postinst，需要自行创建用户级菜单入口
/opt/snapcove/bin/snapcove-desktop-entry install
```

产物：

```text
build/linux-release/bin/SnapCove                      # Linux 主程序（正式构建 / --package）
build/linux-release/bin/tests/*                       # Linux 单元测试与基准（仅 --test）
build/linux-release/bin/SnapCoveLongShotTarget        # 长截图滚动目标（仅 --test）
build/linux-release/bin/tools/snapcove_ocr_probe      # OCR 调试工具（仅 --test）
build/linux-release/SnapCove-1.1.0-Linux-x86_64.tar.gz    # scripts/package-linux.sh（TGZ）
build/linux-release/SnapCove-1.1.0-Linux-x86_64.deb       # scripts/package-linux.sh（需 dpkg-deb）
build/linux-release/SnapCove-1.1.0-Linux-x86_64.rpm       # scripts/package-linux.sh（需 rpmbuild）
build/linux-release/SnapCove-1.1.0-Linux-x86_64.AppImage  # scripts/package-linux.sh（需 appimagetool）
build/linux-release/snapcove_1.1.0-1_amd64.deb            # 星火商店投稿副本（与原 deb 内容一致，仅文件名不同）
```

### 构建要点

- 三个静态插件库在 Linux 上通过 `-Wl,--whole-archive` 链入，因此不要求 CMake 3.24。
- `libs/platform` 的源文件按平台自适应：`if(APPLE)` 只加入四个 Objective-C++ 桥接文件，`elseif(UNIX)` 加入 Wayland 后端（门户 / gnome-screenshot）、X11 后端与 GNOME 自定义快捷键同步，其余平台加入 WGC/GDI 后端；三个分支互斥。
- 构建会把 OpenCV 固定到 `third_party/linux/opencv/lib/cmake/opencv4`，并把 FFmpeg / OpenCV 的 `.so` 写入构建产物的 RUNPATH；安装时复制到 `lib/`，以 `$ORIGIN/../lib` 定位。
- 如需重新生成 Linux 依赖，运行 `scripts/build-linux-deps.sh`（无系统 nasm 时会在缓存目录自行构建，启用 x264/FFmpeg 汇编优化），产物写入 `third_party/linux`，版本记录在 `BUILD-INFO.txt`。
- 缺少当前平台内置依赖时配置会直接报错；可 `-DSNAPCOVE_WITH_OPENCV=OFF` 改用纯 Qt 匹配器。
- 安装时除 Qt 部署脚本生成的合并 `qt_<locale>.qm` 外，还会复制未合并的 `qtbase_<locale>.qm` 到运行目录的 `translations/`（Windows 为 `bin/translations/`，macOS 为 `SnapCove.app/Contents/Resources/translations/`），用于标准控件右键菜单跟随界面语言；请确保构建机 Qt 安装了 `qttranslations` 模块。
- Linux 安装前缀默认为 `/opt/snapcove`：主程序位于 `/opt/snapcove/bin/SnapCove`，Qt 运行库与插件位于 `/opt/snapcove/lib`、`/opt/snapcove/plugins`，图标位于 `/opt/snapcove/share/icons`。桌面菜单入口写入当前用户的 `~/.local/share/applications/snapcove.desktop`，卸载时由 `postrm` 清理；无法识别登录用户时可运行 `/opt/snapcove/bin/snapcove-desktop-entry install`，`remove` 可删除。可用 `SNAPCOVE_INSTALL_PREFIX` 或 `-DCMAKE_INSTALL_PREFIX` 覆盖前缀。
- `scripts/package-linux.sh` 可生成 TGZ / DEB / RPM，并在存在 `appimagetool` 时生成 AppImage；缺少 `dpkg-deb`、`rpmbuild` 或 `appimagetool` 时只跳过对应格式。DEB/RPM 会打包 `/opt/snapcove` 内容、desktop 模板与 `snapcove-desktop-entry`；AppImage 自包含在 `AppDir/opt/snapcove`，通过根目录 `AppRun` 启动。
- Linux 打包工具：DEB 需要 `dpkg-deb`（Ubuntu 自带），RPM 需要 `rpmbuild`（Ubuntu/Debian 安装 `rpm`，Fedora/RHEL 安装 `rpm-build`），AppImage 需要 `appimagetool`（可用 `APPIMAGETOOL=/path/to/appimagetool` 指定）。
- `scripts/build-linux.sh` 默认构建目录为 `build/linux-release`，可用 `SNAPCOVE_BUILD_DIR` 或 `--build-dir` 覆盖；未设置 `CMAKE_PREFIX_PATH` / `QTDIR` 时会自动探测 `$HOME/Qt/6.*/gcc_64` 与 `/opt/Qt/6.*/gcc_64`。
- 自检里的热键注入在 Linux 使用 `Ctrl+Shift+F9`，避免 `Ctrl+Alt+F1–F12` 触发虚拟终端切换。

## Windows

### 环境要求

| 依赖 | 版本 | 说明 |
|------|------|------|
| 操作系统 | Windows 10 / 11 x64 | WGC 采集建议 Win10 1903+，旧系统自动回退 GDI |
| 编译器 | MSVC v143（VS2022 BuildTools） | VS2026 的 STL 移除了 Qt 6.5.3 依赖的 `stdext`，根 CMake 会显式拒绝 |
| Windows SDK | 10.0.26100.0 | |
| Qt | 6.5.3（`msvc2019_64` 官方安装版） | |
| CMake / Ninja | 随 VS2022 自带即可 | |
| OpenCV | 4.14.0 | 已内置预编译包 `third_party/windows/opencv`，无需单独安装 |
| NSIS | 任意近期版本 | 仅打安装包需要，`winget install NSIS.NSIS` |

### 构建与打包

构建入口是 `scripts/build-windows.ps1`（PowerShell），工具链版本固定在 `scripts/env-windows.ps1`，打包由 `scripts/package-windows.ps1` 完成。项目路径含中文时脚本会自动 `subst` 映射为 ASCII 盘符。

```powershell
git clone git@gitee.com:snapcove/SnapCove.git
cd SnapCove

# 正式构建：只编译主程序 SnapCove.exe（不含测试与调试工具）
.\scripts\build-windows.ps1

# 测试构建：编译主程序、测试与 SnapCoveLongShotTarget / ocr_probe + 单元测试
.\scripts\build-windows.ps1 -Test

# 正式发布：编译主程序并生成 NSIS/ZIP 安装包
.\scripts\build-windows.ps1 -Package

# 仅对已有正式构建目录打包（不重新编译）
.\scripts\package-windows.ps1

# 刷新环境变量
. .\scripts\env-windows.ps1
```

如果系统限制脚本执行，可先执行 `Set-ExecutionPolicy -Scope Process Bypass`，再运行上述命令。

产物：

```text
build/ninja-release/bin/SnapCove.exe                    # Windows 主程序（正式构建 / -Package）
build/ninja-release/bin/tests/*.exe                     # Windows 单元测试与基准（仅 -Test）
build/ninja-release/bin/SnapCoveLongShotTarget.exe      # 长截图滚动目标（仅 -Test）
build/ninja-release/SnapCove-1.1.0-Windows-x86_64.exe   # -Package（NSIS 安装包）
build/ninja-release/SnapCove-1.1.0-Windows-x86_64.zip   # -Package（便携 ZIP）
```

### 构建要点

- `-Test` 会同时开启 `SNAPCOVE_BUILD_TESTS`、构建测试与测试辅助工具（`SnapCoveLongShotTarget`、`snapcove_ocr_probe`）并执行 `ctest`；不加该参数时这些目标不会进入配置。`-Test` 与 `-Package` 互斥。
- `SNAPCOVE_BUILD_TESTS` 在 CMake 中默认 `OFF`，正式构建与正式安装包不包含任何测试或调试程序。
- `-Package` 通过 `qt_generate_deploy_app_script` 自动调用 `windeployqt` 收集 Qt 运行库，`opencv_world DLL` 也会自动复制进包。
- 开发运行时需把 Qt 的 `bin` 目录加入 `PATH`：`. .\scripts\env-windows.ps1` 已处理。
- 构建脚本始终使用 `cmake --fresh`：在已有构建目录上二次配置会以 `0xC0000409` 静默崩溃，全新配置不受影响。
- 长截图位移检测使用当前平台内置 OpenCV；`-DSNAPCOVE_WITH_OPENCV=OFF` 时改用纯 Qt 等价实现（同一接口、同一守卫）。
- Windows 只编译 WGC/GDI 采集后端，不编译 X11 或 AppKit 桥接代码。

## macOS

macOS 适配覆盖 **Intel（x86_64）与 Apple Silicon（arm64）**，默认最低系统版本 **macOS 12.0**（`SNAPCOVE_MACOS_DEPLOYMENT_TARGET` 可覆盖）。屏幕采集优先走 **ScreenCaptureKit**（macOS 12.3+），更早系统或权限未生效时自动回落 CoreGraphics。

### 环境要求

| 依赖 | 版本 | 说明 |
|------|------|------|
| 操作系统 | macOS 12.0+ | 系统声音采集需要 macOS 13+（ScreenCaptureKit audio），更早系统只有麦克风 |
| 编译器 | Xcode 15+ / Command Line Tools | 需要 `clang`、`clang++` 与 Objective-C++ 支持 |
| Qt | 6.5.3（`macos` 目录） | 官方在线安装器版；Core / Gui / Widgets / Network / Sql / PrintSupport / Concurrent / Qml |
| CMake / Ninja | CMake ≥ 3.21，Ninja | `brew install cmake ninja` |
| OpenCV | 4.14.0 | 源码树已入库 `third_party/macos/opencv/src`，由 `scripts/build-macos-deps.sh` 在本机编译 |
| FFmpeg | 7.1 | 源码树已入库 `third_party/macos/ffmpeg/src`，启用 VideoToolbox 硬编 + 静态 x264 软编 |
| nasm | 任意近期版本 | 仅构建 x86_64 切片需要（arm64 用 clang 内置汇编器），`brew install nasm` |

### 权限

首次运行 SnapCove 会主动请求屏幕录制权限：

- **屏幕录制**（系统设置 → 隐私与安全性 → 屏幕录制）：截图、长截图、录屏、窗口直采的前提。
- **辅助功能**（系统设置 → 隐私与安全性 → 辅助功能）：全局鼠标/键盘监听（长截图滚轮、录制输入轨）与向目标应用注入 Cmd+V / 滚轮事件的前提。

屏幕录制缺失时，SnapCove 会显示权限说明并提供“继续授权 / 打开系统设置”入口；授权后需要**完全退出并重启 SnapCove**（macOS 的 TCC 权限在进程启动时快照）。辅助功能未授权时，依赖全局输入监听的功能不可用。全局快捷键走 Carbon `RegisterEventHotKey`，不需要任何权限。

### 构建与打包

macOS 构建由 `scripts/build-macos.sh` 负责，打包由 `scripts/package-macos.sh` 负责。脚本开头会校验 `uname -s == Darwin`，在 Linux / Windows 上直接退出。

```bash
# 1. 首次准备内置依赖（只做一次；会编译 OpenCV 与 FFmpeg，耗时较长）
scripts/build-macos-deps.sh --arch universal    # arm64 + x86_64 通用二进制

# 2. 指定 Qt 6.5.3（也可用 QTDIR，脚本会自动探测 $HOME/Qt/6.*/macos）
export CMAKE_PREFIX_PATH=$HOME/Qt/6.5.3/macos

# 3. 正式构建：只编译主程序（本机架构，不含测试与调试工具）
scripts/build-macos.sh

# 通用二进制（Intel + Apple Silicon 同一个 .app）
scripts/build-macos.sh --arch universal

# 测试构建：编译主程序、测试与 SnapCoveLongShotTarget / ocr_probe + 单元测试
scripts/build-macos.sh --test

# 正式发布：编译主程序并生成 DMG / TGZ
scripts/build-macos.sh --arch universal --package

# 保留已有构建目录，增量编译
scripts/build-macos.sh --no-clean

# 只对已有正式构建目录打包
scripts/package-macos.sh --no-build --build-dir build/macos-release-universal --arch universal

# 发布：签名 + 公证 + 装订票据
export SNAPCOVE_CODESIGN_IDENTITY="Developer ID Application: Your Name (TEAMID)"
export SNAPCOVE_NOTARY_PROFILE="snapcove-notary"
scripts/package-macos.sh --no-build --build-dir build/macos-release-universal \
    --arch universal --notarize
```

脚本等价的手动 CMake 流程：

```bash
cmake -S . -B build/macos-release-universal -G Ninja \
  -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_OSX_ARCHITECTURES="arm64;x86_64" \
  -DCMAKE_OSX_DEPLOYMENT_TARGET=12.0 \
  -DCMAKE_PREFIX_PATH=$HOME/Qt/6.5.3/macos
cmake --build build/macos-release-universal --parallel --target SnapCove

# 测试与调试构建需显式开启，并全量编译测试与测试辅助工具
cmake -S . -B build/macos-release-universal -DSNAPCOVE_BUILD_TESTS=ON
cmake --build build/macos-release-universal --parallel
ctest --test-dir build/macos-release-universal --output-on-failure
```

### 构建要点

- **平台能力全部用 Objective-C++ 实现**，只在 `if(APPLE)` 时把 `SnapCoveMacSupport.mm` / `SnapCoveMacMedia.mm` / `SnapCoveMacCaptureBackend.mm` / `SnapCoveMacInput.mm` 加入 `libs/platform`，并只对这四个文件开 `-fobjc-arc`；顶层 `CMakeLists.txt` 也只在 `APPLE` 下 `enable_language(OBJCXX)`。
- 采集后端优先级：Windows WGC=100 / GDI=50，Linux Wayland（KWin ScreenShot2 / grim / 门户常驻流 / Shell D-Bus / gnome-screenshot / 门户 Screenshot）=80、X11=50，macOS ScreenCaptureKit=100。macOS 只注册 `SnapCoveMacCaptureBackend` 一个后端，内部按「SCK → CoreGraphics」自行回落。
- macOS 用 **Bundle 内 `Contents/Frameworks`**：`apps/SnapCove` 的 POST_BUILD 调用 `cmake/SnapCoveBundleMacDylibs.cmake` 把 FFmpeg / OpenCV 的 `.dylib` 拷进包内，用 `install_name_tool` 改写为 `@rpath/`，并补 `@executable_path/../Frameworks` 与 `@loader_path`。
- 本地构建会做 ad-hoc 签名，并写入稳定的 designated requirement（`identifier "com.snapcove.app"`），避免每次重建改变 `cdhash` 后 TCC 不再授权。若历史上已产生旧 `cdhash` 授权记录，执行 `tccutil reset ScreenCapture com.snapcove.app` 后重新授权一次。
- 打包元数据来自 `packaging/macos/Info.plist.in`（含 `NSScreenCaptureUsageDescription` / `NSCameraUsageDescription` / `NSMicrophoneUsageDescription`）。权限声明在 `packaging/macos/SnapCove.entitlements`（非沙盒 + hardened runtime + `disable-library-validation`）。
- 图标：`packaging/branding/macos/SnapCove.icns` 由 `scripts/make-macos-icon.sh` 从 `packaging/branding/snapcove-app-icon.svg` 生成（需要 macOS 的 `sips` / `iconutil`）。icns 只能包含标准 iconset 尺寸（16/32/128/256/512 及对应 `@2x`）。文件不存在时构建不会失败，只是包内使用系统默认图标。
- CPack 生成 `DragNDrop`（DMG）+ `TGZ`，包名 `SnapCove-<版本>-macOS-<aarch64|x86_64|universal>`。
- `third_party/macos` 的 FFmpeg / OpenCV 必须与目标架构一致：编 `--arch universal` 时依赖也要是 universal，否则链接阶段报 `architecture mismatch`。
- 长截图验收命令：`build/macos-release-*/bin/SnapCove.app/Contents/MacOS/SnapCove --longshot-e2e-selftest --repeat 2`。CLI 自检中依赖 Win32 / X11 窗口枚举的部分在 macOS 上会直接提示「仅支持 Windows 与 Linux/X11」并退出，属已知降级；长截图本体功能不受影响。

## OCR 模型与 GPU 依赖

SnapCove 使用 RapidOCR 的 **PP-OCRv6 medium** 检测 / 识别模型与 PP-OCRv5 server 方向分类模型，不做 lite / 低精度降级。模型位于 `third_party/ocr-models/rapidocr/`，构建时复制到运行目录 `models/rapidocr/`，安装包同步携带。

GPU 构建依赖：

- **Windows**：仓库内 `third_party/windows/onnxruntime-directml/1.24.4/`（DirectML 运行库与导入库）以及 `third_party/windows/rapidocr-glslang/bin/glslang.exe`，无需系统 Vulkan SDK。
- **Linux**：安装 `glslang-tools`（提供 `glslangValidator`）后启用 Vulkan；`scripts/build-linux.sh` 会自动安装；缺失时构建仍可完成，但运行时会使用 CPU。
- **macOS**：`brew install glslang spirv-cross` 后启用 Metal；缺失时运行时会使用 CPU。

OCR 引擎自检：

```powershell
SnapCove.exe --ocr-selftest [可选图片路径]
```

诊断环境变量：`SNAPCOVE_OCR_CPU=1` 强制 CPU，`SNAPCOVE_OCR_RAPID_VULKAN=1` 在 Windows 上绕过 DirectML 改用 RapidOCR Vulkan/CPU，`SNAPCOVE_OCR_HYBRID=1` 强制 Vulkan 混合后端，`SNAPCOVE_OCR_REPROBE_GPU=1` 忽略 7 天 GPU 预检缓存重新探测（驱动更新后使用）。

## 自检与端到端测试

```bash
SnapCove.exe --version
SnapCove.exe --screens
SnapCove.exe --plugins
SnapCove.exe --selftest-capture
SnapCove.exe --selftest-hotkey
SnapCove.exe --selftest-window-capture
SnapCove.exe --overlay-selftest [--out DIR]
SnapCove.exe --longshot-selftest
SnapCove.exe --longshot-e2e-selftest    # 真机端到端：真实滚动目标 + 逐像素比对
SnapCove.exe --record-e2e-selftest      # 真机端到端：多轨录制 → MP4/GIF 导出回读
SnapCove.exe --soak-capture [--count N] [--out DIR]
SnapCove.exe --soak-history [--count N] [--duration SECONDS]
```

Linux 下把 `SnapCove.exe` 换成 `./build/linux-release/bin/SnapCove`；macOS 下换成 `build/macos-release-*/bin/SnapCove.app/Contents/MacOS/SnapCove`。
