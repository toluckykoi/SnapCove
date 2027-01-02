# 更新日志

本文件记录 SnapCove 的重要变更。

## [1.1.1] - 2027-01-02

### 修复
- 修复 macOS / Windows 构建期失败：`SnapCoveOverlayManager.cpp` 中 `snapcove::x11::*` 调用补齐 `Q_OS_LINUX` 编译期守卫；`SnapCoveApplication.cpp`、`SnapCoveEditorService.cpp`、`SnapCoveTranslatePlugin.cpp` 中未守卫的 `snapCoveIsWaylandSession()` 调用一并补齐（非 Linux 不再引用仅 Linux 实现的符号），功能语义不变。

### 变更
- 版本号由 1.1.0 升级为 1.1.1。

## [1.1.0] - 2027-01-02

### 新增
- Linux Wayland 会话适配扩展到**所有 Wayland 桌面**（GNOME / KDE Plasma / Sway、Hyprland 等 wlroots 系 / 任何实现 XDG 门户的合成器），新增 `SnapCoveWaylandCaptureBackend`（优先级 80），按能力探测自动选择采集方式：① KDE `org.kde.KWin.ScreenShot2`（`CaptureArea` + 管道直读，KWin 系）② `grim`（wlroots 系，按 `-g x,y wxh` 取区域）③ 门户**常驻 ScreenCast 流**（`org.freedesktop.portal.ScreenCast` + PipeWire，取最新帧，所有实现门户的桌面，含 GNOME）④ GNOME Shell `org.gnome.Shell.Screenshot`（`flash=false`，不闪屏）⑤ `gnome-screenshot` 命令行 ⑥ 门户 `Screenshot`；可用 `SNAPCOVE_WAYLAND_CAPTURE=auto|fast|shell|gnome-screenshot|portal|portal-screenshot` 强制来源，`SNAPCOVE_WAYLAND_FAST_CAPTURE=0` 关闭常驻流。Wayland 下 `X11` 后端自动跳过。
- Wayland 常驻共享的空闲自动关闭：常驻 ScreenCast 会话活跃时，GNOME 等桌面会在顶栏常驻显示「正在共享屏幕」指示，容易被误认为后台窃取屏幕。现最后一次采集后 10 秒无新的采集即自动 `Session.Close()` 释放共享（指示灯随之消失），下次截图凭 `restore_token` 重新建立会话（实测冷启动采集约 150–165ms）；连续截图（间隔 < 10 秒）仍保持 2ms 热路径。可用 `SNAPCOVE_WAYLAND_FAST_IDLE=<秒>` 调整空闲时间，`0` 表示不自动关闭（录屏/连续取帧场景保持常驻）。**常驻屏幕共享默认关闭**，需显式设置 `SNAPCOVE_WAYLAND_FAST_CAPTURE=1` 开启（GNOME 上会显示共享指示，且 token 重复使用后可能再次弹出授权对话框，默认改为静默采集通道）。
- Wayland 毫秒级截图（常驻屏幕共享，需显式开启 `SNAPCOVE_WAYLAND_FAST_CAPTURE=1`）：首次以 `persist_mode=2` 请求持久化授权，把返回的 `restore_token` 存到 `<配置目录>/screencast.token`，之后每次截图复用该 token 直接建立会话；采集改为复用常驻 PipeWire 流的最新帧，实测区域截图采集耗时由 763ms（`gnome-screenshot` 路径）降至 **2ms**（首次启动会话约 120ms，之后均为毫秒级），全屏截图端到端（含打开标注编辑器）约 65ms。用户拒绝授权时写入 `screencast.declined` 标记，此后不再弹窗；有 token 时忽略该标记；常驻流建立失败自动回退其它采集方式并记录警告。录屏仍使用「等待新帧」语义，取帧等待预算与截图分别控制。
- GNOME 自定义快捷键通道：Wayland 会话下全局热键写入 `org.gnome.settings-daemon.plugins.media-keys custom-keybindings`，命令为 `<可执行文件> --trigger-action <actionId>`，转发到已运行实例执行对应动作；退出时自动清理条目。
- 遮罩层 Wayland 兼容：Wayland 下跳过 X11 背景图与 XShape 输入穿透，改用 `Qt::WA_TransparentForMouseEvents` 与 `showFullScreen`；窗口置顶 / 窗口枚举 / 滚轮注入 / 全局鼠标键盘钩 / 剪贴板自动粘贴 / AT-SPI 元素检测 / 长截图在 Wayland 会话下安全降级（不再触发 X11 调用）。
- 安装包随包携带 Qt Wayland 平台插件与 `libQt6WaylandClient` / `libQt6WaylandEglClientHwIntegration`，Linux 构建新增 `Qt6::DBus` 依赖与可选 `libpipewire-0.3` 探测。

### 修复
- Wayland 会话区域截图无法拖拽选区（松开鼠标得到 0x0 直接取消）：根因是 `SnapCovePlatformService::cursorPositionPhysical()` 只要 X11 可用就调用 `XQueryPointer`，而 Wayland 会话里 `DISPLAY`（XWayland）存在但指针位于 Wayland 原生窗口上时返回陈旧的 X11 坐标，遮罩管理器每个事件都取到同一个起点。现 Wayland 平台改用 `QCursor::pos()` 映射，X11 查询仅在 xcb 平台使用（多屏下仍有坐标局限，单屏验证通过）。
- Wayland 常驻屏幕共享授权成功瞬间进程崩溃：解析门户 `Start` 响应时 `QDBusArgument` 局部变量为非 const，`beginStructure()` 命中带写入检查的 const 重载（打印 `QDBusArgument: write from a read-only object` 后为空操作），随后按结构体位置读基本类型触发 libdbus 断言中止。现 `snapCoveParsePortalStreams` / `snapCovePointFromVariant` 改为 `const QDBusArgument` 以走反序列化重载，并删除调试输出。
- 贴图出现旧画面残影：Wayland 贴图承载宿主在贴图全部隐藏/关闭后再次显示时，窗口后缓冲里仍保留上一次贴图的像素（宿主是无背景透明窗口，Qt 只重绘被标记为脏的区域），表现为「贴图时新旧画面一起出现、拖动新贴图压过去旧画面才消失」。现在宿主记录当前遮罩区域与待清理的陈旧区域（`SnapCovePinHost::snapCoveMaskRegion_` / `snapCoveStaleRegion_`），隐藏时把遮罩并入陈旧区域，重新显示或遮罩变化时对「旧区域 ∪ 新区域」调用 `update()` 强制重绘透明。
- 贴图内容被擦除、只显示一小块：宿主窗口用 `QWidget::setMask()` 设置输入区域时，Qt 会把该遮罩同时用于绘制裁剪（`qwidget.cpp` 中 `toBePainted &= extra->mask`），遮罩未及时跟上贴图实际矩形，于是旧区域永远无法重绘成透明、贴图只剩一角的像素。现改为对 `QWindow::setMask()`（`windowHandle()->setMask()`）设置输入区域——平台窗口只把它交给 `wl_surface.set_input_region()` 做输入命中，控件层不再裁剪绘制，配合「旧区域 ∪ 新区域」重绘即可彻底清干净。
- 贴图内容滞后：区域贴图原先使用选区遮罩冻结的背景帧，而 Wayland 下采集一次需要 600–800ms（GNOME 走 `org.gnome.Shell.Screenshot`），因此「刚切换文件夹 / 刚移动窗口就贴图」会贴出约 0.7 秒前的画面。现在松手确认后延迟 150ms 再采集一次屏幕（`snapCoveCreatePinFromFreshCapture`），按同一物理选区用 `SnapCoveCoordinateMapper::composeSelection` 重新裁剪，成功则用新画面，失败才回退冻结帧，代价是贴图出现延迟约多 0.6 秒。
- Wayland 会话贴图位置异常：贴图总是出现在屏幕左上角。根因是 Wayland 没有窗口定位接口，而 mutter 42 的 `place.c` 只有 `META_WINDOW_DIALOG` 才按 transient 父窗口居中，xdg_toplevel 永远是 `META_WINDOW_NORMAL`（`meta-wayland-xdg-shell.c` 的 `xdg_toplevel_set_parent` 不改窗口类型），于是走普通窗口的级联放置（屏幕左上角）；原有的 transient 锚点方案因此从未生效。现改为「透明宿主」承载贴图：新增 `SnapCovePinHost`（`Qt::Tool`，每块屏幕一个），宿主以**最大化**状态铺满工作区（`Qt::WindowMaximized`），工作区原点由「屏幕尺寸 − 宿主实际尺寸」反推（`snapCoveGlobalOrigin()`），贴图作为宿主子控件按「全局坐标 − 工作区原点」摆放，创建、拖动、缩放、滚轮缩放、恢复持久化位置全部走全局坐标换算（`snapCoveGlobalGeometry` / `snapCoveSetGlobalGeometry` / `snapCoveMoveGlobal` / `snapCoveMapToGlobalPoint`）。不用全屏是因为全屏窗口会让 GNOME 自动隐藏顶栏与 Dock；不用「屏幕 3 倍尺寸的普通窗口」是因为 mutter 会把超出工作区的窗口强制缩回（1883×1124 → 1825×1097）并按级联位置摆放，而 xdg_toplevel 的 configure 不带坐标，Qt 无法得知真实位置，贴图会整体偏移约 (58,27) 并把内容撕裂成碎片。宿主不靠 `WA_TransparentForMouseEvents` 透传鼠标（Wayland 上该属性对顶层窗口无效，会导致整屏鼠标事件被宿主吞掉、桌面完全点不动），改为 `QWindow::setMask` 生成输入区域：只把可见且不穿透的子贴图矩形并入遮罩（`snapCoveRefreshMask()`），子控件移动 / 缩放 / 显示 / 隐藏时经事件过滤器刷新；无可见子贴图时宿主整体隐藏。拣选式置顶：合成器不保证置顶，其他窗口被激活后可能压住贴图。跨屏拖动贴图与窗口置顶仍受合成器限制。
- Wayland 会话在截图编辑器中点击「贴图」后没有任何反应：贴图窗口创建成功但随即消失。根因是 xdg-shell 下 transient 子窗口会随父窗口**销毁**一起消失（`hide()` 则不会），而编辑器在发布贴图请求后立即 `close()` 销毁内联工具栏，导致贴图窗口刚映射就被连带销毁。现贴图在设置为 transient 子窗口完成合成器居中放置后（320ms）主动解除 transient 关系独立存在；Wayland 会话下编辑器延迟 450ms 再关闭，确保放置与脱钩先于工具栏销毁。
- 录屏导出堆损坏：Wayland 会话录制停止后导出崩溃（`malloc(): corrupted top size`）。根因是中间轨解码将 `sws_scale` 输出直接写入按精确行宽分配的 `QImage` 缓冲，而 libswscale 的 SIMD 实现会在每行末尾写入超出 `width * 4` 的对齐填充，最后一行越过缓冲区末尾破坏堆元数据（valgrind 定位）。现为目标 `QImage` 预留 32 像素行尾冗余并在转换后裁剪回原尺寸。
- Wayland 会话区域截图 / 贴图标注界面错位：内联标注的工具栏、快捷键提示面板、样式面板与贴图选区均为按坐标定位的浮动窗口，而 Wayland 协议不允许应用定位顶层窗口，导致它们全部堆叠在屏幕左上角。现 Wayland 会话下改为「透明宿主窗口」承载内联标注：新增 `SnapCoveInlineHost`（透明、置顶、带 `snapCoveCaptureChrome` 标记），编辑器、工具栏、快捷键面板和样式面板作为其子控件，位置按「全局坐标 − 工作区原点」换算，遮罩层继续绘制冻结桌面，显示效果与 X11 会话一致；选区跨越多个屏幕时不启用宿主窗口。
- Wayland 会话内联标注键盘失效：内联编辑器成为宿主窗口的子控件后按键事件落在宿主上，标注快捷键（V / R / E / A / T、Ctrl + Z、Ctrl + Y、Delete、方向键、Esc、[ ]）无响应。现宿主窗口把按键转发给编辑器视图，编辑器同时安装应用级事件过滤器把其他窗口的按键转发给自身，并加入重入保护避免转发回路。
- Wayland 会话每次截图屏幕都会闪一下：原采集方式走 `gnome-screenshot` 命令行，它在 Wayland 下转发的正是 GNOME Shell 截图 D-Bus 接口，且开启了 Shell 的闪光反馈（命令行没有关闭选项）。现改为直接调用 `org.gnome.Shell.Screenshot` 并显式传入 `flash=false`，截图过程完全静默（借 `org.gnome.Screenshot` 总线名通过 Shell 的调用方白名单，调用后立即释放），Shell 接口不可用时仍回退 `gnome-screenshot` 命令行。
- Wayland 会话贴图右键打开标注后系统顶栏与 Dock 消失：内联标注宿主 `SnapCoveInlineHost` 原用 `showFullScreen()` 铺满屏幕，GNOME 会把它当作全屏应用自动隐藏顶栏与 Dock。现改为与贴图宿主一致的「最大化铺满工作区」方案（`Qt::WindowMaximized` + `setGeometry(screen->geometry())`），工作区原点由「屏幕尺寸 − 宿主实际尺寸」反推（`snapCoveGlobalOrigin()`），宿主位置/尺寸变化时经 `snapCoveHostGeometryChanged` 信号让编辑器重算选区、工具栏、快捷键面板与贴图编辑画布位置；内联工具栏可用区域改用宿主矩形（Wayland 上 Qt 拿不到工作区 struts），贴图编辑模式下的拖动、画布缩放、桌面记录视图切换与关闭还原同步适配。顶栏与 Dock 保持显示，区域截图内联标注与贴图右键标注均验证正常。
- Wayland 会话文本翻译 / 截图翻译窗口总是出现在屏幕左上角：`snapCovePlaceWindowOnCursorScreen` 依赖 `QWidget::move()`，而 Wayland 协议不允许客户端定位顶层窗口，`move()` 被合成器忽略。现新增 `SnapCoveTranslateHost`（与贴图 / 内联标注宿主同款：`Qt::WindowMaximized` 铺满工作区、工作区原点由「屏幕尺寸 − 宿主实际尺寸」反推、`QWindow::setMask` 仅把翻译窗口矩形并入输入区域，无窗口时自动隐藏），Wayland 下文本与图片翻译窗口作为宿主子控件按「全局坐标 − 工作区原点」摆放，沿用 X11 的「光标所在屏可用区域居中」算法；标题栏拖动在宿主下改为手动全局坐标移动（不再 `startSystemMove`），窗口关闭后宿主隐藏不影响桌面鼠标操作，顶栏与 Dock 保持显示。
- Wayland 会话设置窗口总是出现在屏幕左上角：`SnapCoveSettingsDialog` 是无父窗口的 `QDialog`，`QDialog::showEvent` 的 `adjustPosition()` 依赖 `move()`，Wayland 下被合成器忽略。现新增 `SnapCoveSettingsHost`（与贴图 / 翻译窗口同款：`Qt::WindowMaximized` 铺满工作区、工作区原点由「屏幕尺寸 − 宿主实际尺寸」反推、`QWindow::setMask` 仅把可见子控件矩形并入输入区域、无控件时宿主自动隐藏），设置对话框与内部下拉弹层 `SnapCoveSettingsComboPopup` 都作为宿主子控件按全局坐标摆放（弹层受击与悬挂判定改用宿主本地坐标），Wayland 下按与 X11 相同的算法在光标所在屏可用区域居中显示；关闭后宿主隐藏不影响桌面鼠标操作，顶栏与 Dock 保持显示。
- Wayland 会话设置窗口打开几次后打不开、无法拖动且没有窗口控制：①打开设置时若仍有未结束的区域截图 / 内联标注（遮罩处于保留状态），原逻辑直接静默返回，现改为先取消当前截图会话再打开；②`SnapCoveSettingsHost::snapCoveApplyHostGeometry()` 原判断 `!(WindowMaximized) || size() != area.size()` 因最大化尺寸小于屏幕尺寸恒为真，每次显示都在最大化与还原间往返（窗口闪烁、坐标跳动），现仅在未最大化时执行；③宿主化设置对话框新增自绘标题栏（标题 + 关闭按钮），按住标题栏拖动按全局坐标调用 `snapCoveSetGlobalGeometry` 移动窗口，非 Wayland 会话保持原 `QDialog` 外观与行为；标题栏光标改为自绘四向移动箭头（主机光标主题是 `Adwaita` → `DMZ-White`，缺少 Qt `Qt::SizeAllCursor` 映射的 `size_all` 光标名，会回退成普通箭头）。
- Wayland `gnome-screenshot` 采集在与其他截图调用并发时可能静默失败（进程退出码为 0 但未生成图像文件），现增加最多两次自动重试。

### 限制
- Wayland 下无法枚举 / 直采其他应用窗口；全局快捷键必须包含 Ctrl / Alt / Super 修饰键；选区取消的 `Esc` 由遮罩窗口自身接收；跨屏选区的内联标注仍受顶层窗口无法定位限制。

### 变更
- Wayland 默认采集策略调整：GNOME 等桌面默认不再启用常驻 ScreenCast 流（会持续显示「正在共享屏幕」指示，且 restore_token 复用次数耗尽后会再次弹出授权对话框，引起隐私疑虑），改为走 `org.gnome.Shell.Screenshot`（`flash=false`，静默、无指示灯、无授权框，实测约 550–760ms）；KDE / wlroots 桌面仍默认使用 `org.kde.KWin.ScreenShot2` / `grim` 等静默快速通道。需要毫秒级截图可显式设置 `SNAPCOVE_WAYLAND_FAST_CAPTURE=1`（10 秒空闲自动关闭共享）。
- 内存占用优化：通过 glibc `mallopt` 固定 `M_MMAP_THRESHOLD` / `M_TRIM_THRESHOLD` 为 128KB 并限制 `M_ARENA_MAX=4`，避免大尺寸截图画布进入线程 arena 后长期驻留——截图编辑器打开瞬间的常驻内存由约 314MB 降至约 155MB，关闭编辑器后回落至约 121MB（待机约 105MB）；OCR 引擎检测输入长边由 2000 降为 1280、识别结束立即 `malloc_trim(0)`、空闲 20 秒自动卸载（`SNAPCOVE_OCR_IDLE_UNLOAD_SECONDS` 可调）；释放门户常驻会话后主动 trim 堆内存。
- 版本号由 1.0.10 升级为 1.1.0。

## [1.0.10] - 2026-12-31

### 修复
- macOS DMG：签名与未签名两条打包路径统一重建为拖拽安装布局（SnapCove.app + Applications 快捷方式，卷名 SnapCove），打开 DMG 不再只显示可执行程序；PKG 与签名/公证流程保持不变。
- 右键菜单：修复标准编辑控件（文本框、翻译窗口输入框等）右键菜单始终显示英文的问题。Qt 部署脚本合并生成的 `qt_*.qm` 带有跨 catalog 依赖，`QTranslator` 加载失败导致标准菜单未翻译；现随安装包携带未合并的 `qtbase_*.qm`，并在运行时依次查找 Qt 翻译目录与可执行文件相对的 `translations` 目录，使撤销、重做、剪切、复制、粘贴、删除、全选等菜单项跟随设置中的语言。

### 变更
- 版本号由 1.0.9 升级为 1.0.10。

## [1.0.9] - 2026-12-31

### 修复
- 翻译：统一翻译源为设置中的翻译引擎（snapcove.translate.provider），取消文本翻译独立的 textProvider 配置；截图工具栏翻译、区域截图内联翻译与文本翻译窗口均读取设置中的引擎及其密钥/地址配置，不再出现文本与截图使用不同引擎或配置不一致的问题。

### 变更
- 版本号由 1.0.8 升级为 1.0.9。

## [1.0.8] - 2026-12-29

### 修复
- 剪贴板快速粘贴窗口：底部渐隐仅覆盖被视口截断的最末一行可见部分，不再遮挡完整可见行与选中高亮；滚动到底或最末一行完整可见时隐藏渐隐，列表底部补充留白避免紧贴状态行；滚动、筛选与窗口缩放后同步更新。

### 变更
- 版本号由 1.0.7 升级为 1.0.8。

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
