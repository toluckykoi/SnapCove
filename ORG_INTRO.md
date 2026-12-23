<div align="center">

<img src="packaging/branding/png/snapcove-256.png" width="112" alt="SnapCove 图标">

# SnapCove — 项目介绍

**简体中文** | [English](./ORG_INTRO_EN.md) | [繁體中文](./ORG_INTRO_ZH_TW.md)

*截图、标注、长截图、录屏、OCR、翻译与剪贴板，一个托盘工具全部搞定*

</div>

## 🏢 项目介绍

SnapCove 是一款常驻系统托盘的桌面效率工具，面向 Windows、Linux/X11 与 macOS，覆盖「截取 → 标注 → 输出 → 贴图 → 历史管理」的完整截图链路，并集成录屏、OCR、翻译与剪贴板历史。核心业务使用 C++20 + Qt 6 Widgets 实现，三端共用一套代码，平台能力统一收敛在 `libs/platform`。

**我们的定位**：用一套轻量、原生、跨平台的小工具，把日常办公、教学演示与内容创作里最常用的截图和剪贴板工作流装进系统托盘——

- 📸 **截图采集**：区域 / 全屏 / 当前屏 / 延迟截图，智能窗口与元素检测，悬停高亮、单击即截；被遮挡的窗口也能直接采集自身内容
- ✏️ **标注编辑**：矩形、椭圆、箭头、文字、序号、荧光笔、马赛克、模糊、放大镜等标注工具，支持撤销 / 重做、样式记忆与 `<image>.snapcove.json` 继续编辑
- 📜 **长截图**：OpenCV 灰度 SAD 位移检测 + 双向自动滚动，周期性内容智能消歧，超过 29000px 自动进入超长流式编码
- 🎬 **录屏**：屏幕 / 鼠标 / 键盘 / 音频 / 摄像头多轨分离录制，导出 MP4 或 GIF
- 🔤 **贴图 · OCR · 翻译**：图片、文本、颜色、文件卡片与动图贴图；后台 OCR 支持按字符 / 单词框选；支持截图翻译与双栏文本翻译
- 📋 **剪贴板历史**：独立 SQLite 存储、CRC32 去重置顶、分组 / 固定 / 搜索 / 复制缓冲，`` Ctrl+` `` 快速粘贴
- 🌍 **多语言与主题**：简体中文、繁體中文、English、日本語、한국어、Русский、Deutsch 七种界面语言，浅色 / 深色 / 跟随系统
- 🛡️ **本地优先**：配置、历史、贴图与剪贴板数据全部保存在本机数据目录，无需账号即可使用

| 标注编辑器 | 剪贴板历史 |
|------------|--------------|
| ![标注编辑器](./docs/annotation_editor.png) | ![剪贴板历史](./docs/clipboard_history.png) |

## 🚀 快速开始

### 获取源码

```bash
git clone git@gitee.com:snapcove/SnapCove.git
cd SnapCove
```

### 构建与运行

```bash
# Linux / X11
export CMAKE_PREFIX_PATH=$HOME/Qt/6.5.3/gcc_64
scripts/build-linux.sh
./build/linux-release/bin/SnapCove
```

```powershell
# Windows
.\scripts\build-windows.ps1
.\build\ninja-release\bin\SnapCove.exe
```

```bash
# macOS
export CMAKE_PREFIX_PATH=$HOME/Qt/6.5.3/macos
scripts/build-macos.sh
open build/macos-release-arm64/bin/SnapCove.app
```

OCR 模型已随仓库分发；缺失时可执行 `scripts/download-ocr-models.sh`（macOS / Linux）或 `.\scripts\download-ocr-models.ps1`（Windows）重新下载。完整的依赖安装、打包与平台注意事项见 [README](./README.md) 与[构建指南](./docs/build.md)。

### 常用快捷键

| 功能 | 默认快捷键 |
|------|------------|
| 区域截图 | `Ctrl+Alt+W` |
| 长截图 | `Ctrl+Alt+L` |
| 截图翻译 | `Ctrl+Alt+Y` |
| 文本翻译窗口 | `Ctrl+Alt+Q` |
| 快速查看剪贴板历史 | `` Ctrl+` `` |
| 显示 / 隐藏全部贴图 | `Ctrl+Alt+H` |

所有快捷键均可在设置中修改。

## 🤝 参与贡献

欢迎提交 Issue 与 Pull Request，也欢迎参与文档、翻译与测试。参与方式：

1. Fork 本仓库
2. 创建分支：`git checkout -b feature/<name>`
3. 提交更改：`git commit -m "feat: <描述>"`
4. 推送并发起 Pull Request

提交前请确保 `ctest` 全部通过。如果你有明确想参与的方向（截图采集 / 标注编辑 / 录屏 / 文档 / 测试），也欢迎先通过邮件说明。

## 📮 联系我们

- 仓库：<https://gitee.com/snapcove/SnapCove>
- 邮箱：toluckykoi@163.com
- 问题反馈：请提交到 Gitee 仓库 Issue，并附上系统版本、SnapCove 版本与复现步骤

## 📄 开源协议

本项目基于 [Apache License 2.0](./LICENSE) 协议开源。

Copyright © 2026 luckykoi

## 🙏 致谢

- 感谢 [PixPin](https://pixpin.cn/)：SnapCove 的截图、贴图、长截图与录屏等交互体验参考了 PixPin，本项目以独立实现补齐跨平台与功能定制需求。
- 感谢 Ditto：剪贴板历史的分组、固定项与快速粘贴等设计参考了 Ditto。
