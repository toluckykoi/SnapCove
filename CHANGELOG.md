# 更新日志

本文件记录 SnapCove 的重要变更。

## [1.0.7] - 2026-12-29

### 修复
- macOS：修复 macOS 26 上窗口选择与窗口截图失效的问题（`CGWindowListCreateDescriptionFromArray` 返回空，改用 `CGWindowListCopyWindowInfo`）。
- macOS：修复 HiDPI 屏幕（如 1792×1008@2x）下区域截图选区、悬停命中与截图坐标偏移 2 倍的问题，按显示模式像素尺寸计算缩放比例。
- macOS：区域截图与内联标注阶段遮罩保持在程序坞、菜单栏之上，修复程序坞与菜单栏未被压暗及快捷键提示被程序坞遮挡的问题；本进程工具栏、样式面板与弹窗同步提升层级以保证正常交互。
- 区域截图：移除拖拽框选、单击窗口截取与选区调整阶段的文字提示条。

### 变更
- docs：新增设置关于、剪贴板历史、区域截图、翻译窗口宣传截图（剪贴板历史替换为 macOS 新图）。
- 版本号由 1.0.6 升级为 1.0.7。

## [1.0.6] - 2026-12-28

### 修复
- Linux：运行包（deb/rpm/tar.gz/AppImage）补齐 Qt `offscreen` 平台插件 `plugins/platforms/libqoffscreen.so`，修复无头环境 `QT_QPA_PLATFORM=offscreen` 启动时因缺少平台插件在应用初始化前退出的问题；`xcb` 桌面启动保持不变。
- 翻译窗口：译文标题栏不再显示翻译引擎内部标识与字数（如 `selfHosted · 16`）。

### 变更
- 版本号由 1.0.5 升级为 1.0.6。

## [1.0.5] - 2026-12-28

### 新增
- Linux：为星火应用商店投稿，DEB 额外安装 `/usr/share/applications/snapcove.desktop` 与 `/usr/share/icons/hicolor` 下的各尺寸图标（原有 `/opt/snapcove` 布局与 desktop 模板保留）。
- Linux：`scripts/package-linux.sh` 与 Release 工作流额外输出符合星火命名规范的投稿副本 `snapcove_<版本>-1_<架构>.deb`（`x86_64` → `amd64`、`aarch64` → `arm64`），内容与原 `SnapCove-<版本>-Linux-<架构>.deb` 一致，原产物文件名不变。

### 变更
- Linux DEB：Maintainer 与联系人改为 `luckykoi <toluckykoi@163.com>`，新增 `Homepage: https://github.com/toluckykoi/SnapCove`，`Description` 改为中英双语（中文在前、英文在后）。
- 版本号由 1.0.4 升级为 1.0.5。

## [1.0.4] - 2026-12-28

### 新增
- 关于页：在 Gitee 主页按钮旁新增「GitHub 主页」按钮，点击打开 <https://github.com/toluckykoi/SnapCove>；新增 `aboutGithub` 圆形 GH 字标图标与 7 种语言文案（`settings.about.github`）。

### 变更
- 版本号由 1.0.3 升级为 1.0.4。

## [1.0.3] - 2026-12-28

### 修复
- 关于页：版本号不再显示 “Beta” 标识（版本胶囊显示 `v<version>`，页脚版本段同步去掉 “Beta”），与当前正式版发布状态一致。

### 变更
- 版本号由 1.0.2 升级为 1.0.3。

## [1.0.2] - 2026-12-27

### 修复
- 剪贴板快速粘贴窗口：修复 QSS 模板多传了未使用的首参 `theme.surface`，9 个占位符按出现顺序依次错吃 `surface..pressed`（整体前移一位）的问题（标题/分组/状态文字不可见、搜索框黑底、预览面板蓝底、按钮黑底、默认“粘贴”按钮消失）；多余参数同时触发 `QString::arg: 1 argument(s) missing` 启动告警。占位符统一重编号为 `%1..%9` 并移除未使用的 `surface` 参数，浅色/深色主题配色恢复设计稿。
- 新增快速粘贴 QSS 回归测试，覆盖浅色/深色主题的残留占位符、关键色值与参数告警检查。

### 变更
- 版本号由 1.0.1 升级为 1.0.2。

## [1.0.1] - 2026-12-27

### 修复
- Linux：修复开机自启动后 SnapCove 窗口鼠标指针与系统光标主题/尺寸不一致的问题。启动时在构造 `QApplication` 之前从 XSETTINGS、X 资源管理器（Xrm）、GTK `settings.ini`、`gsettings` 依次解析光标主题与尺寸并写入 `XCURSOR_THEME` / `XCURSOR_SIZE`（已有环境变量不覆盖，Wayland 跳过 Xlib）；进入交互模式前清理可能残留的全局 override cursor。
- 右键菜单：统一所有右键菜单（托盘、剪贴板快速粘贴、标注工具栏/属性面板、贴图插件及其动态子菜单）为 8px 圆角风格，消除圆角与直角混存；`SnapCovePopupLayer` 全局事件过滤器为运行期动态创建的 QMenu/子菜单兜底。

### 变更
- 版本号由 1.0.0 升级为 1.0.1。

## [1.0.0] - 2026-12-25

SnapCove 首个正式稳定版。

### 新增
- 截图与标注：区域/窗口/全屏截图、滚动长截图，以及形状、文字、画笔、马赛克、序号等标注工具和属性面板。
- 贴图与 OCR：截图贴图置顶、分组、不透明度与图像处理，OCR 文字识别。
- 翻译：截图/文本翻译窗口与翻译插件。
- 录屏：屏幕录制与音视频采集输出。
- 剪贴板快速粘贴：剪贴板历史记录、搜索、分组、固定、文本转换与导入导出。
- 历史、输出与系统集成：历史记录、输出服务、全局快捷键、托盘菜单与开机自启动。
- 多平台构建：Windows、Linux、macOS 构建与发布流程。
