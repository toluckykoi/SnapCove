<div align="center">

<img src="packaging/branding/png/snapcove-256.png" width="112" alt="SnapCove icon">

# SnapCove — Project Introduction

[简体中文](./ORG_INTRO.md) | **English** | [繁體中文](./ORG_INTRO_ZH_TW.md)

*Screenshots, annotation, scrolling capture, screen recording, OCR, translation and clipboard history — all in one tray tool*

</div>

## 🏢 About the Project

SnapCove is a lightweight desktop utility that lives in the system tray on Windows, Linux/X11 and macOS. It covers the complete capture workflow — capture → annotate → export → pin → history — and also includes screen recording, OCR, translation and clipboard history. The core is written in C++20 with Qt 6 Widgets, sharing one codebase across all three platforms, with platform-specific capabilities isolated in `libs/platform`.

**Our goal**: put the screenshot and clipboard workflows people use every day for office work, teaching and content creation into a fast, native, cross-platform tray tool —

- 📸 **Capture** — Region, fullscreen, current-screen and delayed capture; smart window and element detection highlights what's under the cursor and captures with a click, and occluded windows can still be captured directly
- ✏️ **Annotation** — Rectangle, ellipse, arrow, text, number, highlighter, mosaic, blur, magnifier and more, with undo / redo, remembered styles and editable `<image>.snapcove.json` annotation files
- 📜 **Scrolling capture** — OpenCV grayscale SAD displacement detection with automatic bidirectional scrolling, periodic-content disambiguation, and streaming encoding beyond 29000 px
- 🎬 **Screen recording** — Separate screen / mouse / keyboard / audio / camera tracks, exported to MP4 or GIF
- 🔤 **Pin · OCR · Translation** — Pin images, text, colors, file cards and animated images; background OCR with character / word selection; screenshot translation and a two-column text translator
- 📋 **Clipboard history** — Standalone SQLite storage, CRC32 deduplication and bump-to-top, groups, pinned items, search and copy buffers; quick paste with `` Ctrl+` ``
- 🌍 **Languages & themes** — Simplified Chinese, Traditional Chinese, English, Japanese, Korean, Russian and German; light / dark / follow-system themes
- 🛡️ **Local-first** — Config, history, pins and clipboard data all stay in your local data directory; no account required

| Annotation editor | Clipboard history |
|-------------------|-------------------|
| ![Annotation editor](./docs/annotation_editor.png) | ![Clipboard history](./docs/clipboard_history.png) |

## 🚀 Quick Start

### Get the source

```bash
git clone git@gitee.com:snapcove/SnapCove.git
cd SnapCove
```

### Build and run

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

OCR models ship with the repository. If they are missing, run `scripts/download-ocr-models.sh` (macOS / Linux) or `.\scripts\download-ocr-models.ps1` (Windows) to download them again. See the [README](./README_EN.md) and the [build guide](./docs/build.md) (Chinese) for full dependency installation, packaging and platform notes.

### Default shortcuts

| Action | Default shortcut |
|--------|------------------|
| Region capture | `Ctrl+Alt+W` |
| Scrolling capture | `Ctrl+Alt+L` |
| Screenshot translation | `Ctrl+Alt+Y` |
| Text translation window | `Ctrl+Alt+Q` |
| Clipboard history | `` Ctrl+` `` |
| Show / hide all pins | `Ctrl+Alt+H` |

All shortcuts can be changed in Settings.

## 🤝 Contributing

Issues and Pull Requests are welcome — contributions to docs, translations and tests are welcome too:

1. Fork this repository
2. Create a branch: `git checkout -b feature/<name>`
3. Commit your changes: `git commit -m "feat: <description>"`
4. Push and open a Pull Request

Please make sure `ctest` passes before submitting. If you have a specific area you'd like to work on (capture, annotation, screen recording, docs or tests), feel free to email us first.

## 📮 Contact

- Repository: <https://gitee.com/snapcove/SnapCove>
- Email: toluckykoi@163.com
- Issues: please file them on the Gitee repository with your OS version, SnapCove version and reproduction steps

## 📄 License

Released under the [Apache License 2.0](./LICENSE).

Copyright © 2026 luckykoi

## 🙏 Acknowledgements

- Thanks to [PixPin](https://pixpin.cn/): SnapCove's capture, pin, scrolling capture and recording interactions were inspired by PixPin; this project provides an independent implementation with cross-platform support and customization.
- Thanks to Ditto: clipboard history groups, pinned items and quick paste were inspired by Ditto.
