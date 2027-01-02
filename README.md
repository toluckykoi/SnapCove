<div align="center">

<img src="packaging/branding/png/snapcove-256.png" width="112" alt="SnapCove 图标">

# SnapCove

*面向 Windows、Linux（X11 / Wayland）与 macOS 的截图、标注、长截图、录屏、OCR、翻译与剪贴板工具，C++20 + Qt 6 Widgets。*

[简体中文](./README.md) | [English](./README_EN.md)

[![License](https://img.shields.io/badge/license-Apache%202.0-blue)](./LICENSE)
[![Version](https://img.shields.io/badge/version-1.1.1-blue)](CHANGELOG.md)
[![Platform](https://img.shields.io/badge/platform-Windows%2010%20%2F%2011%20x64%20%7C%20Linux%20X11%2FWayland%20%7C%20macOS%2012%2B-blue)]()
[![C++](https://img.shields.io/badge/C%2B%2B-20-00599C?logo=cplusplus&logoColor=white)]()
[![Qt](https://img.shields.io/badge/Qt-6.5.3-41CD52?logo=qt&logoColor=white)]()

</div>

## 📖 简介

SnapCove 是常驻系统托盘的桌面工具，覆盖「截取 → 标注 → 输出 → 贴图 → 历史管理」完整链路，并提供长截图、录屏、OCR、翻译与剪贴板历史。三端共用一套 C++20 业务代码，平台能力统一收敛在 `libs/platform`：

- **智能选区**：悬停高亮窗口与内部元素。Windows 使用 Win32 子控件下钻与 UI Automation，Linux/X11 使用 EWMH 窗口栈、XQueryTree 下钻与 AT-SPI2；单击直接截取，窗口被遮挡也能取到自身内容。
- **长截图**：OpenCV 灰度 SAD 位移检测 + 并行候选位移扫描，双向自动滚动、周期性内容消歧与超长流式编码。
- **录屏**：多轨分离录制（屏幕 / 鼠标 / 键盘 / 音频 / 摄像头独立轨道），导出 MP4 或 GIF。
- **贴图与 OCR**：图片、文本、颜色、文件卡片与动图贴图，后台 OCR 识别后可按字符 / 单词框选文字。
- **翻译**：截图翻译与双栏文本翻译，支持有道、百度与自建云端三套引擎。
- **剪贴板历史**：独立剪贴板历史，支持快速查看、粘贴、分组、搜索与复制缓冲。

## ✨ 功能特性

### 截图采集

- **区域截图** — 多显示器、混合 DPI、负坐标；跨屏框选按各屏交集合成；8 向缩放、移动、方向键微调；放大镜、十字辅助线、尺寸 / 颜色信息；松开鼠标立即进入内联标注。
- **智能窗口 / 元素检测** — 三档设置（不检测 / 仅窗口 / 检测元素，默认检测元素）：悬停高亮鼠标下的窗口，经典 Win32 程序可细选到按钮 / 输入框；UIA 探测（独立 MTA 线程 + 200ms 超时）可命中无子 HWND 的自绘 UI；Linux/X11 用 EWMH 窗口栈、`_NET_FRAME_EXTENTS`、XQueryTree 下钻与 AT-SPI2 元素树。`Tab` / `Shift+Tab` 在元素与所属窗口间切换；单击直接截取。
- **窗口直采** — Windows 确认窗口选区时用 WGC `CreateForWindow` 采集窗口自身内容，被遮挡也不含遮挡物；Win10 1903 之前回退 GDI `PrintWindow`。Linux/X11 用 `XCompositeNameWindowPixmap`，失败回退 `XGetImage`。
- **全屏 / 当前屏截图** — 结果写入剪贴板（`QImage` + PNG）。
- **低延迟采集** — Windows 使用 WGC 持久会话 + worker 线程，悬停时预热；Linux/X11 使用共享内存 `XShmGetImage` 并复用后台采集线程；macOS 优先 ScreenCaptureKit，回退 CoreGraphics。
- **延迟截图** — 0–10 秒，托盘逐秒倒计时提示。
- **历史翻找** — 选区遮罩与编辑器内用 `[` / `]` 翻找完整截图记录，`,` / `.` 翻找区域历史；区域历史按「整屏底图 + 选区框」还原。

### 长截图

- **位移检测** — `matchImageFast` 逐像素 SAD（差值 > 10 计不匹配），`calcOffsetScoreMat` 用 `cv::parallel_for_` 并行扫 1px 全网格候选 + ±2px 精修；强梯度点对只比较携带位移信息的像素，渐变背景与抗锯齿文字均可对齐。`-DSNAPCOVE_WITH_OPENCV=OFF` 时回退纯 Qt 等价实现。
- **四级守卫** — 绝对失败门槛、静止守卫、无特征守卫（逐行中位差）、相对显著门槛，杜绝周期性内容「行号倒退」。
- **双向自动滚动** — 工具条方向按钮即自动滚动开关；也可关闭自动滚动，由全局滚轮钩子驱动手动滚。
- **稳健收尾** — AutoCrop 自动裁剪重叠区（可关）、连续匹配失败自停、到顶 / 底自停、超过 29000px 进入超长模式逐行流式编码（JPEG 高度上限 65500）。
- **跨屏支持** — 长截图选区可跨屏，每帧从所有相交屏幕按交集合成。
- **注入阶梯** — Windows：滚轮消息 → SendInput → `WM_VSCROLL`；Linux/X11：按坐标 XTest 滚轮 → `sendScrollWheelInput`（带自身窗口避让）→ 行滚动等价滚轮。发送前恢复目标窗口前台。

### 标注编辑

- **工具** — 矩形、椭圆、直线、箭头、折线、画笔、记号笔、荧光笔、文字、序号、放大镜、马赛克、自动马赛克、路径马赛克、模糊、水印、对象橡皮擦、像素橡皮擦、矩形橡皮擦；画笔 / 荧光笔 / 记号笔支持 `Shift` 直线约束。
- **操作** — 选择 / 多选、点击已有标注二次编辑、拖动移动、八向缩放、直线 / 箭头 / 折线顶点手柄、空格或中键平移、方向键微调。
- **滚轮** — 普通滚轮调整当前工具参数（笔宽 / 字号 / 马赛克块）；停在放大镜上可缩放镜内内容（1–8 倍）；`Ctrl+滚轮` 缩放画布视图。
- **样式** — 颜色、填充、线宽、透明度、字体、描边实时生效并按工具记忆到配置；文字支持输入法内联编辑。
- **撤销 / 重做** — 覆盖添加、删除、清空、移动 / 缩放、顶点编辑、放大镜缩放、样式与文字编辑，连续修改按 1 秒窗口自动合并。
- **可继续编辑** — 标注以 JSON v1 保存为 `<image>.snapcove.json`，之后可用 `--edit-image` 或重新打开图片继续编辑。

### 录屏

- **多轨分离录制** — 屏幕轨（Windows WGC/GDI；Linux XShm/XComposite；macOS ScreenCaptureKit）、鼠标轨、键盘轨、音频轨（Windows WASAPI；Linux PulseAudio；macOS 13+ 系统声音）、摄像头轨（Windows MF Source Reader；Linux Qt Multimedia）。
- **录制与导出解耦** — 导出时逐帧解码中间轨，按时间轴叠加鼠标轨迹 / 点击涟漪 / 滚轮指示 / 键盘字幕 / 摄像头画中画，再按目标帧率重采样编码。
- **双格式输出** — MP4（FFmpeg libx264/NVENC/QSV/AMF + AAC 混音，硬编失败自动回退软编）与 GIF（整段自适应调色板 + Bayer 抖动 + 帧间差分 + 按画质降帧 / 缩放），均异步执行并回调进度。
- **录制 UI** — 录制前控制栏（模式 / 帧率 / 倒计时 / 格式 / 画质 / 各轨开关）与录制中状态栏（暂停 / 继续 + 计时 + 实时 FPS）；Normal 停止后显示导出进度并保存到图片目录，Quick 静默保存到预设目录；GIF 模式自动隐藏音频 / 摄像头开关。

### 贴图与 OCR

- **贴图窗口** — 置顶无边框，支持移动、八向缩放、90° 旋转、翻转、透明度、锁定、鼠标穿透。
- **类型** — 图片、文本、颜色、文件卡片、GIF / WebP 动图；支持拖放文件 / 图片 / 文本创建。
- **交互** — 双击贴图进入内联标注（与截图标注同一引擎）；中键关闭、方向键微调、`Delete` 销毁、右键菜单（复制文本 / 打开文件 / 快速保存 / 打印 / 图像处理等）。
- **自动 OCR** — RapidOCR PP-OCRv6 medium（det + rec + 方向分类）在后台识别，鼠标在文字上变为 I 形光标；按住拖动按字符 / 单词框选，松开后保持蓝色高亮，不自动写入剪贴板。`Shift+C` 或右键「复制文本」优先复制选中文字，没有选区时复制全部文字；识别结果写入 `pins.json`。
- **GPU 识别** — Windows 使用内置 ONNX Runtime DirectML（自动选择硬件适配器，优先独显），macOS 使用 Metal，Linux 使用 Vulkan；没有可用 GPU 时回退 CPU。诊断环境变量见[构建指南](./docs/build.md#ocr-模型与-gpu-依赖)。
- **持久化** — 保存到 `pins.json`，重启恢复未关闭贴图；分组过滤、隐藏 / 显示全部、最近关闭恢复（最多 200 条）。

### 翻译

- **截图翻译** — `Ctrl+Alt+Y` 或托盘「截图翻译」唤起全屏遮罩，框选松手后自动识别、翻译并打开结果窗口；编辑器工具栏「更多 → 翻译」和贴图右键「翻译」复用同一链路。
- **双栏文本翻译** — `Ctrl+Alt+Q` 打开左右双栏窗口，支持输入时自动翻译、语言交换、复制译文、`Ctrl+Enter` / `Ctrl+R` 重译与 `Esc` 关闭；截图和图片翻译结果窗口支持保存译文图。
- **三套引擎** — 设置 → 翻译可在有道开放平台、百度翻译开放平台、SnapCove 自建云端之间切换。截图默认「版式翻译」：先调用图片翻译并保留排版，失败时回退为本地 PP-OCRv6 识别 + 文本翻译；也可改为仅本地 OCR + 文本翻译。
- **自建云端** — 填写自建 `SnapCove_Service` 服务地址，支持账号密码自动登录与 401 单次令牌刷新；开发密钥只保存在本机配置，不写入源码、日志或配置导出。
- **安全与恢复** — 密钥输入框默认掩码；请求可取消、超时，错误与重试不会残留旧译文；云端地址或账号切换会立即丢弃旧令牌，官方接口仅允许 HTTPS（回环测试地址除外）。

### 剪贴板历史

- **采集与存储** — 独立 SQLite 数据库 `snapcove_cut.db`，监听全部常用格式（文本 / HTML / RTF / DIB / PNG / JPEG / 文件列表 / 自定义格式），CRC32 去重并置顶；支持分组、固定项、永不过期、复制缓冲、搜索（简单 / 包含 / 通配符 / 正则）、文本转换、导入导出、数据库备份还原。SnapCove 自身截图复制也会入历史。
- **快速查看剪贴板历史** — `` Ctrl+` `` 唤起快速粘贴窗口；分组默认收起，支持标题拖动把手与非交互区域拖动、分组侧栏、双行预览、图片缩略图、快速粘贴标签；Enter 粘贴 / Shift+Enter 纯文本 / Ctrl+Enter 复制 / Ctrl+1..5 复制缓冲；切换到其他窗口后自动隐藏，粘贴后恢复目标窗口焦点。
- **高级能力** — 多选合并粘贴、手动上移 / 下移 / 置顶 / 置底、替换顶部固定项、单条热键、属性面板、与当前剪贴板比较、删除单项数据、导入文件列表内容、导出图片、数据库清理 / 压缩 / 固定项排序修复；支持按应用覆盖粘贴键、目标窗口 / 插入点 / 鼠标位置三种粘贴锚点，以及基于 JavaScript 的复制 / 粘贴脚本。

### 历史、输出与系统集成

- **截图历史** — SQLite 索引 + 独立图片 / 缩略图目录，支持搜索、重新编辑、删除、清空与按条数自动清理；区域截图保存整屏底图，历史列表与翻找按「整屏 + 选区框」还原。
- **输出** — 剪贴板或 PNG / JPEG / WebP 文件；文件名模板占位符、`unique` / `overwrite` 冲突策略、质量参数、保存后复制 / 打开目录。
- **快捷键** — 均可修改，冲突时提示具体被占用的组合并阻止保存。
- **主题与语言** — 浅色 / 深色 / 跟随系统，系统主题变化即时生效；界面支持简体中文、繁体中文、English、日本語、한국어、Русский、Deutsch 七种语言。
- **显示与插件** — 显示器热插拔、分辨率 / DPI 变化自动刷新拓扑；插件宿主支持静态注册 + 动态 `QPluginLoader`、清单校验、依赖拓扑排序、生命周期管理与异常隔离。
- **诊断** — 崩溃处理器写入 `crash-*.log`；关于页可导出诊断 JSON（不含截图内容）。

## 🚀 快速开始

### 环境要求

| 平台 | 系统 | 编译器 | Qt | 内置第三方依赖 |
|------|------|--------|----|----------------|
| Windows | 10 / 11 x64 | MSVC v143（VS2022 BuildTools） | 6.5.3 `msvc2019_64` | OpenCV 4.14.0、FFmpeg 7.x（预编译包） |
| Linux | Ubuntu 22.04 等，X11 会话 | GCC 11+ / Clang 14+ | 6.5.3 `gcc_64` | OpenCV 4.14.0、FFmpeg 7.1（预编译包） |
| macOS | 12.0+（Intel / Apple Silicon） | Xcode 15+ / CLT | 6.5.3 `macos` | OpenCV 4.14.0、FFmpeg 7.1、x264（源码树，本机编译） |

通用要求：CMake ≥ 3.21、Ninja、C++20。Qt 需包含 Core / Gui / Widgets / Network / Sql / PrintSupport / Concurrent / Qml 组件，Linux 另需 Multimedia。

### 获取源码

```bash
git clone git@gitee.com:snapcove/SnapCove.git
cd SnapCove
```

> ⚠️ **大体积第三方二进制已外置（不入 Git）**：GitHub 单文件上限 100MB，`opencv_world4140d.dll`（128MB）、`avcodec-63.dll`（117MB）等文件已从仓库移除，改由 **Gitee Release v1.0.0 资产**分发（<https://gitee.com/snapcove/SnapCove/releases/tag/v1.0.0>）。克隆后请先运行还原脚本，自动下载、拼接分卷并校验 SHA-256：

```bash
scripts/download-big-assets.sh          # macOS / Linux（全部；可选 --only <文件名> / --verify / --dry-run）
```

```powershell
.\scripts\download-big-assets.ps1       # Windows
```

外置清单（还原脚本内置校验和，下载后逐文件核对）：

| 还原目标（仓库内路径） | 文件 | 大小 | 形态 |
|------|------|------|------|
| `third_party/windows/opencv/build/x64/vc16/bin/opencv_world4140d.dll` | Windows OpenCV 4.14.0 Debug | 128MB | 分卷 2 片 |
| `third_party/windows/opencv/build/x64/vc16/bin/opencv_world4140.dll` | Windows OpenCV 4.14.0 Release | 76MB | 单文件 |
| `third_party/windows/ffmpeg/bin/avcodec-63.dll` | FFmpeg 7.x 解码库 | 117MB | 分卷 2 片 |
| `third_party/windows/ffmpeg/bin/avfilter-12.dll` | FFmpeg 滤镜库 | 36MB | 单文件 |
| `third_party/ocr-models/rapidocr/PP-OCRv6_det_medium.onnx` | OCR 检测模型 | 59MB | 单文件 |
| `third_party/ocr-models/rapidocr/PP-OCRv6_rec_medium.onnx` | OCR 识别模型 | 73MB | 单文件 |

OCR 模型也可从 ModelScope 直连下载（带 SHA-256 校验与重试，校验和与上表一致）：

```bash
scripts/download-ocr-models.sh      # macOS / Linux
```

```powershell
.\scripts\download-ocr-models.ps1   # Windows
```

### 构建与运行

<details>
<summary><b>🪟 Windows</b></summary>

```powershell
# 正式构建：只编译主程序 SnapCove.exe（不含测试与调试工具）
.\scripts\build-windows.ps1

# 测试构建：编译主程序、测试与 SnapCoveLongShotTarget / ocr_probe + 单元测试
.\scripts\build-windows.ps1 -Test

# 正式发布：编译主程序并生成 NSIS/ZIP 安装包
.\scripts\build-windows.ps1 -Package

# 运行
.\build\ninja-release\bin\SnapCove.exe
```

系统限制脚本执行时，先执行 `Set-ExecutionPolicy -Scope Process Bypass`。工具链版本固定在 `scripts/env-windows.ps1`，开发运行时执行 `. .\scripts\env-windows.ps1` 把 Qt `bin` 加入 `PATH`。

</details>

<details>
<summary><b>🐧 Linux / X11 · Wayland</b></summary>

```bash
export CMAKE_PREFIX_PATH=$HOME/Qt/6.5.3/gcc_64

# 正式构建：只编译主程序 SnapCove（不含测试与调试工具）
scripts/build-linux.sh

# 测试构建：编译主程序、测试与 SnapCoveLongShotTarget / ocr_probe + 单元测试
scripts/build-linux.sh --test

# 正式发布：编译主程序并生成 TGZ/DEB/RPM/AppImage
scripts/build-linux.sh --package

# 运行
./build/linux-release/bin/SnapCove
```

Linux 同时适配 X11 会话（含 XWayland 的 X11 后端）与 Wayland 会话（GNOME / KDE Plasma / Sway、Hyprland 等 wlroots 系 / 任意实现 XDG 门户的桌面）：Wayland 下按桌面能力自动选择采集方式——KDE KWin ScreenShot2、`grim`、门户常驻 ScreenCast 流（毫秒级，首次授权一次即可记住选择；实测区域截图采集约 2ms，较 `gnome-screenshot` 的 ~763ms 提速约 380 倍）、GNOME Shell D-Bus、`gnome-screenshot` 或门户 Screenshot；全局热键在 GNOME 下自动写入自定义快捷键，其它桌面可用 `--trigger-action <actionId>` 自行绑定。脚本会在缺少系统依赖时自动 `apt-get install`（`--no-install-deps` 可关闭），完整依赖列表与安装说明见[构建指南](./docs/build.md#linux--x11-与-wayland)。

</details>

<details>
<summary><b>🍎 macOS</b></summary>

```bash
# 首次准备内置依赖（只做一次；会编译 OpenCV 与 FFmpeg，耗时较长）
scripts/build-macos-deps.sh --arch universal

export CMAKE_PREFIX_PATH=$HOME/Qt/6.5.3/macos

# 正式构建：只编译主程序（本机架构）
scripts/build-macos.sh

# 通用二进制（Intel + Apple Silicon 同一个 .app）
scripts/build-macos.sh --arch universal

# 测试构建 / 正式发布
scripts/build-macos.sh --test
scripts/build-macos.sh --arch universal --package

# 运行
open build/macos-release-arm64/bin/SnapCove.app
```

首次运行需授予「屏幕录制」与「辅助功能」权限；授权后需完全退出并重启 SnapCove。macOS 12+，默认最低系统版本 12.0，详见[构建指南](./docs/build.md#macos)。

</details>

### 命令行

第二实例会通过本地套接字把命令转发给常驻实例：

```bash
SnapCove.exe --ping                     # 探活
SnapCove.exe --capture-region           # 区域截图
SnapCove.exe --capture-fullscreen       # 全屏截图
SnapCove.exe --capture-current-screen   # 当前屏截图
SnapCove.exe --capture-translate        # 框选后立即截图翻译
SnapCove.exe --translate-text           # 打开左右双栏文本翻译窗口
SnapCove.exe --pin-clipboard            # 剪贴板内容贴图
SnapCove.exe --settings                 # 打开设置
SnapCove.exe --open-history             # 打开历史
SnapCove.exe --edit-image <图片路径>     # 打开图片并继续标注
SnapCove.exe --diagnostics              # 导出诊断信息
SnapCove.exe --quit                     # 退出常驻实例
```

Linux 下把 `SnapCove.exe` 换成 `./build/linux-release/bin/SnapCove`，macOS 下换成 `build/macos-release-arm64/bin/SnapCove.app/Contents/MacOS/SnapCove`。自检与端到端命令见[构建指南](./docs/build.md#自检与端到端测试)。

## ⌨️ 默认快捷键

| 功能 | 快捷键 |
|------|--------|
| 区域截图 | `Ctrl+Alt+W` |
| 全屏截图 | `Ctrl+Alt+F` |
| 当前屏截图 | `Ctrl+Alt+D` |
| 截图翻译 | `Ctrl+Alt+Y` |
| 长截图 | `Ctrl+Alt+L` |
| 文本翻译窗口 | `Ctrl+Alt+Q` |
| 快速查看剪贴板历史 | `` Ctrl+` `` |
| 上一个截图区域 / 下一个截图区域 | `,` / `.`（选区遮罩内） |
| 上一个截图记录 / 下一个截图记录 | `[` / `]`（选区遮罩或编辑器内） |
| 区域截图 → 贴图 | `Ctrl+Alt+P` |
| 剪贴板 → 贴图 | `Ctrl+Alt+X` |
| 文件 → 贴图 | `Ctrl+Alt+I` |
| 显示 / 隐藏全部贴图 | `Ctrl+Alt+H` |
| 恢复最近关闭的贴图 | `Ctrl+Alt+Shift+P` |
| 取消全部贴图鼠标穿透 | `Ctrl+Alt+Shift+T` |

所有快捷键均可在设置中修改；全局热键仅支持单段组合键。

## ⚙️ 配置与数据目录

数据目录：

- Windows：`%APPDATA%\SnapCove`
- Linux：`$XDG_DATA_HOME/SnapCove`（默认 `~/.local/share/SnapCove`）
- macOS：`~/Library/Application Support/SnapCove`

```text
SnapCove/
├── config/config.json     # 配置与快捷键
├── logs/snapcove.log      # 运行日志
├── plugins/               # 动态插件目录（Windows *.dll，Linux *.so）
├── history/               # history.db + images/ + thumbs/（截图历史）
├── selection-history.json # 跨进程保留的截图区域历史
└── cache/                 # 缓存
```

设置对话框由配置 Schema 自动生成，支持中英文界面、搜索过滤、按页 / 全部恢复默认。部分关键配置项：

| 配置项 | 说明 |
|--------|------|
| `overlay.uiAutomationEnabled` | 是否启用元素探测（Windows UIA / Linux AT-SPI2，默认开） |
| `overlay.elementDetectionPadding` | 元素矩形外扩像素（0–24，默认 0） |
| `PixMovie.record.fps` / `.delay` / `.mouse` / `.keyboard` | 录屏帧率、倒计时、鼠标 / 键盘轨开关 |
| `PixMovie.record.recordSystemAudio` / `.recordMicrophone` / `.enableHardwareAcceleration` | 音频轨与硬件加速开关 |
| `PixMovie.encode.qualityLevel` / `.gif.playLoop` | 编码质量与 GIF 循环 |
| `PixMovie.playback.encodeFormat` | 导出格式 |
| `snapcove.record.quickDirectory` | Quick 录屏的保存目录 |

## 🏗️ 项目结构

```text
SnapCove/
├── apps/SnapCove/        # 应用入口、服务装配、CLI 与托盘
├── libs/
│   ├── api/              # 插件与跨层接口
│   ├── clipboard/        # 剪贴板监听、存储、搜索、快速粘贴
│   ├── core/             # 配置、日志、动作、事件、插件宿主、单实例、翻译服务
│   ├── ocr/              # RapidOCR 引擎与异步识别服务
│   ├── platform/         # 屏幕拓扑、WGC/GDI/X11/SCK 采集、全局热键、UIA/AT-SPI2
│   ├── record/           # 录屏多轨编排与 MP4/GIF 导出
│   ├── translate/        # 有道 / 百度 / 自建云端 Provider、签名、鉴权与译文图渲染
│   └── ui/               # 选区遮罩、输出、主题、设置对话框、标注编辑器、剪贴板窗口
├── plugins/
│   ├── screenshot/       # 截图插件（动作、热键、流程编排）
│   ├── annotation/       # 标注插件（图元、工具、编辑器服务接入）
│   ├── pin/              # 贴图插件
│   └── translate/        # 翻译插件（双栏窗口、截图结果、配置与事件桥接）
├── tests/                # Qt Test 单元测试与基准
├── tools/                # 长截图滚动目标、OCR 探针、插件模板
├── cmake/                # 构建辅助函数与版本头模板
├── scripts/              # build-{windows,linux,macos}（构建）、build-macos-deps.sh、package-*（打包）
├── packaging/            # Windows / macOS / Linux 打包资源与品牌图标
├── third_party/          # 平台预编译依赖、macOS 依赖源码树、OCR 模型与 RapidOCR 引擎
└── docs/                 # 构建指南与项目文档
```

## 🧪 测试

```bash
# Windows（scripts/build-windows.ps1 -Test 构建后自动执行；离屏模式）
ctest --test-dir build/ninja-release --output-on-failure

# Linux/X11（scripts/build-linux.sh --test 构建后自动执行）
ctest --test-dir build/linux-release --output-on-failure

# macOS（scripts/build-macos.sh --test 构建后自动执行）
ctest --test-dir build/macos-release-arm64 --output-on-failure
```

测试覆盖：配置服务、插件宿主、混合 DPI 坐标合成、选区控制器（含跨屏拖动框选）、输出服务、单实例转发与早期命令队列、标注引擎（样式 / 文档 / 撤销 / 内联编辑器 / 金样图）、历史记录（SQLite / 文件一致性 / 清理）、文件名模板与冲突策略、设置搜索与关于页、长截图拼接、贴图、录屏、窗口检测、剪贴板存储与往返、OCR、翻译与翻译插件。

标注测试的金样图基准位于 `tests/golden/`，设置 `SNAPCOVE_UPDATE_GOLDEN=1` 可重新生成。

## 📚 文档

- [项目介绍](./ORG_INTRO.md) — 项目定位、核心特性、界面截图与快速上手
- [构建与打包指南](./docs/build.md) — 三端环境要求、依赖安装、构建脚本、打包与平台注意事项

## 🔄 CI / CD

项目内置两套持续集成，均以推送 `v*` 标签自动触发正式构建并发布软件包：

| 平台 | GitHub Actions | Gitee Go |
| --- | --- | --- |
| Linux x86_64 | ✅ 云端构建（Ubuntu 22.04） | ✅ 云端构建（build@gcc） |
| Windows x86_64 | ✅ 云端构建（windows-2022） | ⚠️ 自托管主机组 |
| macOS | ✅ 云端构建（macos-14） | ⚠️ 自托管主机组 |
| 发布 | GitHub Release 草稿 | Gitee 发行版（需 `GITEE_TOKEN`） |

- GitHub Actions：`.github/workflows/release.yml`，支持推送 `v*` 标签或手动运行
- Gitee Go：`.workflow/release-linux.yml`（云端），Windows / macOS 示例见 `.workflow/release-*.yml.example`
- 共享构建脚本：`scripts/ci/ci-linux.sh` / `ci-macos.sh` / `ci-windows.ps1` / `gitee-release.sh`
- 详细配置与使用步骤见 [CI / CD 配置说明](./.github/CI-README.md)

## ⚠️ 已知限制

- 默认区域热键 `Ctrl+Alt+W` 在部分环境会被其他程序占用；应用会给出冲突提示，需在设置中改键。
- 4K/6K 全屏复制到剪贴板包含 PNG 编码，Release 实测约 0.43–0.78s；热键到遮罩的目标延迟不受影响。
- 全局热键只支持单段组合键；快捷键编辑器已限制为单段并提供清除按钮。
- 标注文档当前为 JSON version 1；文字外观依赖系统字体，输入法与混合 DPI 下的手感需真机人工验收。
- Windows 安装包使用 NSIS（需要 makensis）；Linux TGZ/DEB/RPM/AppImage 用 `scripts/package-linux.sh` 在 Linux 上构建，对应工具缺失时只跳过该格式。
- Linux 同时支持 X11 与 Wayland 会话（GNOME / KDE Plasma / Sway、Hyprland 等 wlroots 系 / 任意实现 XDG 门户的桌面）。Wayland 下无法枚举 / 直采其他应用窗口（悬停高亮、元素检测、滚轮注入、长截图不可用）；全局快捷键自动配置仅支持 GNOME 自定义快捷键（且必须带 Ctrl / Alt / Super 修饰键），其它桌面可用 `--trigger-action <actionId>` 手动绑定；选区取消的 `Esc` 由遮罩窗口自身接收；默认走静默通道（GNOME 为 `org.gnome.Shell.Screenshot` 无闪光无指示灯，KDE / wlroots 为 KWin ScreenShot2 / grim），可用 `SNAPCOVE_WAYLAND_CAPTURE=auto|fast|shell|gnome-screenshot|portal|portal-screenshot` 强制采集方式；需要毫秒级截图可设置 `SNAPCOVE_WAYLAND_FAST_CAPTURE=1` 启用门户常驻 ScreenCast 流（首次需在系统对话框授权一次，之后约 2ms，共享指示会在最后采集 10 秒后自动关闭，`SNAPCOVE_WAYLAND_FAST_IDLE` 可调；token 失效时可能再次弹出授权框）。
- Linux 元素检测依赖 AT-SPI2；未开启无障碍总线的应用（部分 Electron / 终端 / 自绘 UI）只能识别到窗口层级。
- Linux 窗口直采取 XComposite 客户区，服务端装饰（SSD）窗口不含 WM 标题栏；客户端装饰（CSD）窗口的标题栏属于客户区，会被包含。
- Linux 全局热键通过 `XGrabKey` 占用根窗口组合键，可能与桌面环境快捷键冲突，冲突时设置页会提示改键。
- Linux 终端默认粘贴键已内置为 `Shift+Insert`（GNOME Terminal / Konsole / Kitty / xterm 等），仍可在「按应用粘贴键」中覆盖。
- macOS 的 CLI 端到端自检中依赖 Win32 / X11 窗口枚举的部分会提示「仅支持 Windows 与 Linux/X11」并退出，长截图本体功能不受影响。
- 多显示器混合 DPI、USB 摄像头、PulseAudio 多声卡切换尚未在全部硬件组合上人工验收。
- `ask` 冲突策略当前与 `unique` 一致，尚未弹出覆盖 / 另存对话框。

## 🤝 贡献指南

欢迎提交 Issue 与 Pull Request。

1. Fork 本仓库
2. 创建分支：`git checkout -b feature/<name>`
3. 提交更改：`git commit -m "feat: <描述>"`
4. 推送并发起 Pull Request

构建与测试：Windows 使用 `scripts/build-windows.ps1`，Linux/X11 使用 `scripts/build-linux.sh`，macOS 使用 `scripts/build-macos.sh`；提交前确保 `ctest` 全部通过。

## 📄 许可证

本项目基于 [Apache License 2.0](./LICENSE) 开源。

Copyright © 2026 luckykoi

## 🙏 致谢

- 感谢 [PixPin](https://pixpin.cn/)：SnapCove 的截图、贴图、长截图与录屏等交互体验参考了 PixPin。由于 PixPin 在平台支持与功能定制上存在限制，本项目以独立实现补齐这些需求，但仍感谢它带来的启发。
- 感谢 Ditto：剪贴板历史的分组、固定项与快速粘贴等设计参考了 Ditto。
