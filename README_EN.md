<div align="center">

<img src="packaging/branding/png/snapcove-256.png" width="112" alt="SnapCove icon">

# SnapCove

*Screenshot, annotation, scrolling capture, screen recording, OCR, translation and clipboard tool for Windows, Linux (X11 / Wayland) and macOS, built with C++20 and Qt 6 Widgets.*

[English](./README_EN.md) | [简体中文](./README.md)

[![License](https://img.shields.io/badge/license-Apache%202.0-blue)](./LICENSE)
[![Version](https://img.shields.io/badge/version-1.1.0-blue)](CHANGELOG.md)
[![Platform](https://img.shields.io/badge/platform-Windows%2010%20%2F%2011%20x64%20%7C%20Linux%20X11%2FWayland%20%7C%20macOS%2012%2B-blue)]()
[![C++](https://img.shields.io/badge/C%2B%2B-20-00599C?logo=cplusplus&logoColor=white)]()
[![Qt](https://img.shields.io/badge/Qt-6.5.3-41CD52?logo=qt&logoColor=white)]()

</div>

## 📖 Overview

SnapCove is a system-tray desktop tool that covers the full capture → annotate → export → pin → history workflow, and adds scrolling capture, screen recording, OCR, translation and clipboard history. All three platforms share one C++20 codebase, with platform-specific code isolated in `libs/platform`:

- **Smart selection**: hover to highlight windows and inner elements. Windows uses Win32 child-control drill-down and UI Automation; Linux/X11 uses the EWMH window stack, XQueryTree drill-down and AT-SPI2. Click to capture, and occluded windows are captured without the occluder.
- **Scrolling capture**: OpenCV grayscale SAD displacement detection with parallel candidate scanning, bidirectional auto-scroll, periodic-content disambiguation and streaming encoding for very long pages.
- **Screen recording**: separated multi-track recording (screen / mouse / keyboard / audio / camera) exported to MP4 or GIF.
- **Pins and OCR**: image, text, color, file-card and animated pins, with background OCR and character/word-level text selection.
- **Translation**: screenshot translation and two-pane text translation, with Youdao, Baidu and self-hosted cloud engines.
- **Clipboard history**: standalone clipboard history with quick view, paste, groups, search and copy buffers.

## ✨ Features

### Capture

- **Region capture** — Multi-monitor, mixed DPI and negative coordinates; cross-screen selections are composed from each screen's intersection; 8-way resize, move and arrow-key nudging; magnifier, crosshair guides, size / color readout; releasing the mouse opens inline annotation immediately.
- **Smart window / element detection** — Three modes (off / window only / element detection, default element detection): hover highlights the window under the cursor, and classic Win32 apps drill down to buttons and input fields. UIA probing (dedicated MTA thread, 200 ms timeout) reaches custom-drawn UI without child HWNDs; Linux/X11 uses the EWMH window stack, `_NET_FRAME_EXTENTS`, XQueryTree child drill-down and the AT-SPI2 element tree. `Tab` / `Shift+Tab` switch between an element and its owning window; click to capture.
- **Direct window capture** — On Windows, confirming a window selection uses WGC `CreateForWindow` to capture the window's own content, so occluders are excluded; systems before Win10 1903 fall back to GDI `PrintWindow`. Linux/X11 uses `XCompositeNameWindowPixmap` with an `XGetImage` fallback.
- **Fullscreen / current-screen capture** — Writes the result to the clipboard as `QImage` + PNG.
- **Low-latency capture** — Windows uses a persistent WGC session plus worker thread with hover warm-up; Linux/X11 grabs frames with shared-memory `XShmGetImage` and reuses a background capture thread; macOS prefers ScreenCaptureKit and falls back to CoreGraphics.
- **Delayed capture** — 0–10 seconds, with a per-second countdown in the tray.
- **History browsing** — `[` / `]` step through full capture history in the overlay or editor, while `,` / `.` step through region history; region history is restored from the full-screen base image plus the selection box.

### Scrolling capture

- **Displacement detection** — `matchImageFast` performs per-pixel SAD (differences > 10 count as mismatches), and `calcOffsetScoreMat` scans a 1 px candidate grid in parallel with `cv::parallel_for_` plus ±2 px refinement. Strong-gradient point pairs compare only pixels that carry displacement information, so gradient backgrounds and antialiased text still align. Pass `-DSNAPCOVE_WITH_OPENCV=OFF` to fall back to an equivalent pure-Qt matcher.
- **Four-stage guard** — Absolute failure threshold, static guard, featureless guard (per-row median difference) and relative significance threshold prevent periodic content from "rolling back".
- **Bidirectional auto-scroll** — The toolbar direction buttons double as the auto-scroll switch; auto-scroll can be disabled and driven manually by a global wheel hook.
- **Robust finish** — AutoCrop trims overlap (optional), repeated match failures stop the session, top / bottom edges stop the session, and content taller than 29000 px switches to streaming row-by-row encoding (JPEG height limit 65500).
- **Cross-screen support** — Selections can span monitors; each frame is composed from the intersection of all intersecting screens.
- **Input injection ladder** — Windows: wheel message → SendInput → `WM_VSCROLL`; Linux/X11: coordinate XTest wheel → `sendScrollWheelInput` (with self-window avoidance) → line-scroll equivalent. The target window is brought to the foreground before injection.

### Annotation

- **Tools** — Rectangle, ellipse, line, arrow, polyline, brush, marker, highlighter, text, number, magnifier, mosaic, auto mosaic, path mosaic, blur, watermark, object eraser, pixel eraser and rectangle eraser. Brush / highlighter / marker support `Shift` for straight-line constraint.
- **Interaction** — Select / multi-select, click an existing annotation to edit it again, drag to move, 8-way resize, vertex handles for lines / arrows / polylines, pan with Space or middle mouse, arrow-key nudging.
- **Mouse wheel** — The wheel adjusts the current tool's parameter (stroke width / font size / mosaic block size); hovering a magnifier zooms its content (1–8×); `Ctrl+wheel` zooms the canvas view.
- **Styles** — Color, fill, stroke width, opacity, font and outline update live and are remembered per tool in the config; text supports inline IME editing.
- **Undo / redo** — Covers add, delete, clear, move / resize, vertex editing, magnifier zoom, style and text edits; consecutive edits merge within a 1-second window.
- **Resumable editing** — Annotations are saved as JSON v1 in `<image>.snapcove.json`; reopen the image with `--edit-image` or from the editor to continue.

### Screen recording

- **Separated multi-track recording** — Screen track (Windows WGC/GDI; Linux XShm/XComposite; macOS ScreenCaptureKit), mouse track, keyboard track, audio track (Windows WASAPI; Linux PulseAudio; macOS 13+ system audio) and camera track (Windows MF Source Reader; Linux Qt Multimedia).
- **Recording and export are decoupled** — Export decodes the intermediate track frame by frame, overlays mouse trails / click ripples / wheel indicators / keyboard captions / camera picture-in-picture on a timeline, then resamples to the target frame rate and encodes.
- **Two output formats** — MP4 (FFmpeg libx264 / NVENC / QSV / AMF with AAC mixdown; hardware-encoder failure falls back to software) and GIF (segment-wide adaptive palette + Bayer dithering + inter-frame diff + quality-based frame dropping / scaling). Both run asynchronously and report progress.
- **Recording UI** — A pre-record control bar (mode / frame rate / countdown / format / quality / track toggles) switches to an in-recording status bar (pause / resume + timer + live FPS). Normal mode shows export progress and saves to the pictures directory after stopping; Quick mode saves silently to a preset directory. GIF mode hides the audio and camera toggles.

### Pins and OCR

- **Pin windows** — Always-on-top, borderless, with move, 8-way resize, 90° rotation, flip, opacity, lock and mouse-through.
- **Pin types** — Image, text, color, file card and GIF / WebP animation; create by dragging files / images / text onto a pin.
- **Interaction** — Double-click a pin to annotate inline (same engine as screenshot annotation); middle-click closes, arrow keys nudge, `Delete` destroys, and the context menu offers copy text / open file / quick save / print / image processing and more.
- **Automatic OCR** — RapidOCR PP-OCRv6 medium (det + rec + line orientation) runs in the background; the cursor becomes an I-beam over text. Drag across text to select by character / word; the blue highlight remains after release and is not copied automatically. `Shift+C` or "Copy text" copies the selection first, or all text when nothing is selected. Results are stored in `pins.json`.
- **GPU inference** — Windows uses bundled ONNX Runtime DirectML (auto-selects the hardware adapter, preferring the discrete GPU), macOS uses Metal and Linux uses Vulkan; CPU is the fallback when no GPU is available. See the [build guide](./docs/build.md) for diagnostic environment variables.
- **Persistence** — Saved to `pins.json`; open pins are restored after restart, with group filtering, hide / show all and restore-last-closed (up to 200 entries).

### Translation

- **Screenshot translation** — `Ctrl+Alt+Y` or the tray's "Translate screenshot" opens the fullscreen overlay; after selecting a region, SnapCove recognizes, translates and opens the result window. The editor's "More → Translate" and the pin context menu's "Translate" reuse the same pipeline.
- **Two-pane text translation** — `Ctrl+Alt+Q` opens a left / right window with translate-as-you-type, language swap, copy translation, `Ctrl+Enter` / `Ctrl+R` to retranslate and `Esc` to close. Screenshot and image translation result windows can save the translated image.
- **Three engines** — Settings → Translation switches between Youdao Open Platform, Baidu Translate Open Platform and a self-hosted SnapCove cloud service. Screenshot translation defaults to "layout translation": it calls image translation first to preserve layout and falls back to local PP-OCRv6 recognition + text translation on failure; it can also be set to local OCR + text translation only.
- **Self-hosted cloud** — Enter a self-hosted `SnapCove_Service` URL; it supports automatic account/password login and a single token refresh on 401. Development keys are stored only in local config and never written to source, logs or config exports.
- **Security and recovery** — Key fields are masked by default; requests can be cancelled and time out, and errors or retries never leave stale translations behind. Changing the cloud URL or account discards the old token immediately, and official endpoints only allow HTTPS (loopback test addresses excepted).

### Clipboard history

- **Capture and storage** — A standalone SQLite database `snapcove_cut.db` listens to all common formats (text / HTML / RTF / DIB / PNG / JPEG / file list / custom formats), deduplicates by CRC32 and moves repeats to the top. It supports groups, pinned items, never-expire, copy buffers, search (simple / contains / wildcard / regex), text transforms, import / export and database backup / restore. Snapshots copied by SnapCove itself also enter history.
- **Quick clipboard history view** — `` Ctrl+` `` opens the quick paste window; groups are collapsed by default, with a title drag handle and dragging from non-interactive areas, a group sidebar, two-line previews, image thumbnails and quick-paste tags. Enter pastes / Shift+Enter pastes plain text / Ctrl+Enter copies / Ctrl+1..5 copy buffers. The window hides automatically when switching to another window and restores focus to the target after pasting.
- **Advanced capabilities** — Multi-select merged paste, move up / down / to top / to bottom, replace top pinned item, per-item hotkeys, properties panel, compare with current clipboard, delete item data, import file-list contents, export images, database cleanup / compact / pinned-item sort repair; per-app paste key overrides, three paste anchors (target window / caret / mouse position), and JavaScript copy / paste scripts.

### History, output and system integration

- **Screenshot history** — SQLite index plus separate image / thumbnail directories, with search, re-edit, delete, clear and automatic count-based cleanup. Region captures keep the full-screen base image, and history browsing restores "full screen + selection box".
- **Output** — Clipboard or PNG / JPEG / WebP files; filename template placeholders, `unique` / `overwrite` conflict strategies, quality settings and copy / open-folder after save.
- **Shortcuts** — All shortcuts are editable; conflicts report the exact combination in use and block saving.
- **Theme and language** — Light / dark / follow-system, with live system theme changes. The UI ships in Simplified Chinese, Traditional Chinese, English, Japanese, Korean, Russian and German.
- **Display and plugins** — Monitor hot-plug and resolution / DPI changes refresh the topology automatically. The plugin host supports static registration and dynamic `QPluginLoader`, manifest validation, dependency topological sorting, lifecycle management and exception isolation.
- **Diagnostics** — The crash handler writes `crash-*.log`, and the About page can export diagnostic JSON (without screenshot content).

## 🚀 Quick Start

### Requirements

| Platform | OS | Compiler | Qt | Bundled third-party dependencies |
|----------|----|----------|----|----------------------------------|
| Windows | 10 / 11 x64 | MSVC v143 (VS2022 BuildTools) | 6.5.3 `msvc2019_64` | OpenCV 4.14.0, FFmpeg 7.x (prebuilt) |
| Linux | Ubuntu 22.04 or similar, X11 session | GCC 11+ / Clang 14+ | 6.5.3 `gcc_64` | OpenCV 4.14.0, FFmpeg 7.1 (prebuilt) |
| macOS | 12.0+ (Intel / Apple Silicon) | Xcode 15+ / CLT | 6.5.3 `macos` | OpenCV 4.14.0, FFmpeg 7.1, x264 (source tree, built locally) |

Common requirements: CMake ≥ 3.21, Ninja, C++20. Qt needs Core / Gui / Widgets / Network / Sql / PrintSupport / Concurrent / Qml; Linux also needs Multimedia.

### Get the source

```bash
git clone git@gitee.com:snapcove/SnapCove.git
cd SnapCove
```

> ⚠️ **Large third-party binaries are external to Git**: GitHub rejects single files over 100MB, so `opencv_world4140d.dll` (128MB), `avcodec-63.dll` (117MB) and others are no longer tracked. They are distributed as **Gitee Release v1.0.0 assets** (<https://gitee.com/snapcove/SnapCove/releases/tag/v1.0.0>). After cloning, run the restore script to download, join split parts and verify SHA-256:

```bash
scripts/download-big-assets.sh          # macOS / Linux (all; optional --only <file> / --verify / --dry-run)
```

```powershell
.\scripts\download-big-assets.ps1       # Windows
```

Externalized files (the script embeds checksums and verifies each file):

| Restore target (repo path) | File | Size | Form |
|------|------|------|------|
| `third_party/windows/opencv/build/x64/vc16/bin/opencv_world4140d.dll` | Windows OpenCV 4.14.0 Debug | 128MB | 2 parts |
| `third_party/windows/opencv/build/x64/vc16/bin/opencv_world4140.dll` | Windows OpenCV 4.14.0 Release | 76MB | single |
| `third_party/windows/ffmpeg/bin/avcodec-63.dll` | FFmpeg 7.x decoder | 117MB | 2 parts |
| `third_party/windows/ffmpeg/bin/avfilter-12.dll` | FFmpeg filter | 36MB | single |
| `third_party/ocr-models/rapidocr/PP-OCRv6_det_medium.onnx` | OCR detection model | 59MB | single |
| `third_party/ocr-models/rapidocr/PP-OCRv6_rec_medium.onnx` | OCR recognition model | 73MB | single |

OCR models can also be fetched directly from ModelScope (with SHA-256 verification and retries; checksums match the table above):

```bash
scripts/download-ocr-models.sh      # macOS / Linux
```

```powershell
.\scripts\download-ocr-models.ps1   # Windows
```

### Build and run

<details>
<summary><b>🪟 Windows</b></summary>

```powershell
# Release build: compiles only the main SnapCove.exe (no tests or debug tools)
.\scripts\build-windows.ps1

# Test build: main app, tests, SnapCoveLongShotTarget / ocr_probe and unit tests
.\scripts\build-windows.ps1 -Test

# Package: release build plus NSIS / ZIP installers
.\scripts\build-windows.ps1 -Package

# Run
.\build\ninja-release\bin\SnapCove.exe
```

If script execution is restricted, run `Set-ExecutionPolicy -Scope Process Bypass` first. Toolchain versions are pinned in `scripts/env-windows.ps1`; run `. .\scripts\env-windows.ps1` during development to add Qt's `bin` directory to `PATH`.

</details>

<details>
<summary><b>🐧 Linux / X11 · Wayland</b></summary>

```bash
export CMAKE_PREFIX_PATH=$HOME/Qt/6.5.3/gcc_64

# Release build: compiles only the main SnapCove binary (no tests or debug tools)
scripts/build-linux.sh

# Test build: main app, tests, SnapCoveLongShotTarget / ocr_probe and unit tests
scripts/build-linux.sh --test

# Package: release build plus TGZ / DEB / RPM / AppImage
scripts/build-linux.sh --package

# Run
./build/linux-release/bin/SnapCove
```

Linux supports both X11 sessions (including the X11 backend of XWayland) and Wayland sessions (GNOME / KDE Plasma / Sway, Hyprland and other wlroots compositors / any desktop implementing the XDG portal): on Wayland the capture source is picked by desktop capability — KDE KWin ScreenShot2, `grim`, GNOME Shell D-Bus (silent, no flash, no share indicator), `gnome-screenshot` or the portal Screenshot; optionally a persistent portal ScreenCast stream (`SNAPCOVE_WAYLAND_FAST_CAPTURE=1`, millisecond-scale: one authorization is remembered, region capture measured at ~2ms vs ~763ms via `gnome-screenshot`, share indicator auto-closes after 10s idle). Global hotkeys are registered as GNOME custom shortcuts on GNOME; other desktops can bind `--trigger-action <actionId>` manually. The script installs missing system dependencies with `apt-get` automatically (`--no-install-deps` disables this). See the [build guide](./docs/build.md) for the full dependency list and installation notes.

</details>

<details>
<summary><b>🍎 macOS</b></summary>

```bash
# First-time setup: build bundled dependencies (once; compiles OpenCV and FFmpeg)
scripts/build-macos-deps.sh --arch universal

export CMAKE_PREFIX_PATH=$HOME/Qt/6.5.3/macos

# Release build: main app only (host architecture)
scripts/build-macos.sh

# Universal binary (one .app for Intel and Apple Silicon)
scripts/build-macos.sh --arch universal

# Test build / package
scripts/build-macos.sh --test
scripts/build-macos.sh --arch universal --package

# Run
open build/macos-release-arm64/bin/SnapCove.app
```

On first launch, grant Screen Recording and Accessibility permissions; fully quit and restart SnapCove after granting. Requires macOS 12+, with 12.0 as the default deployment target. See the [build guide](./docs/build.md) for details.

</details>

### Command line

A second instance forwards commands to the running tray instance over a local socket:

```bash
SnapCove.exe --ping                     # liveness check
SnapCove.exe --capture-region           # region capture
SnapCove.exe --capture-fullscreen       # fullscreen capture
SnapCove.exe --capture-current-screen   # current-screen capture
SnapCove.exe --capture-translate        # select a region and translate it
SnapCove.exe --translate-text           # open the two-pane text translator
SnapCove.exe --pin-clipboard            # pin clipboard content
SnapCove.exe --settings                 # open settings
SnapCove.exe --open-history             # open history
SnapCove.exe --edit-image <path>        # open an image and continue annotating
SnapCove.exe --diagnostics              # export diagnostics
SnapCove.exe --quit                     # quit the tray instance
```

On Linux, replace `SnapCove.exe` with `./build/linux-release/bin/SnapCove`; on macOS, use `build/macos-release-arm64/bin/SnapCove.app/Contents/MacOS/SnapCove`. Self-test and end-to-end commands are listed in the [build guide](./docs/build.md).

## ⌨️ Default shortcuts

| Action | Shortcut |
|--------|----------|
| Region capture | `Ctrl+Alt+W` |
| Fullscreen capture | `Ctrl+Alt+F` |
| Current-screen capture | `Ctrl+Alt+D` |
| Screenshot translation | `Ctrl+Alt+Y` |
| Scrolling capture | `Ctrl+Alt+L` |
| Text translation window | `Ctrl+Alt+Q` |
| Quick view clipboard history | `` Ctrl+` `` |
| Previous / next capture area | `,` / `.` (in the selection overlay) |
| Previous / next capture record | `[` / `]` (in the selection overlay or editor) |
| Region capture → pin | `Ctrl+Alt+P` |
| Clipboard → pin | `Ctrl+Alt+X` |
| File → pin | `Ctrl+Alt+I` |
| Show / hide all pins | `Ctrl+Alt+H` |
| Restore last closed pin | `Ctrl+Alt+Shift+P` |
| Disable mouse-through for all pins | `Ctrl+Alt+Shift+T` |

Every shortcut can be changed in settings; global hotkeys support single-modifier combinations only.

## ⚙️ Configuration and data directory

Data directories:

- Windows: `%APPDATA%\SnapCove`
- Linux: `$XDG_DATA_HOME/SnapCove` (default `~/.local/share/SnapCove`)
- macOS: `~/Library/Application Support/SnapCove`

```text
SnapCove/
├── config/config.json     # configuration and shortcuts
├── logs/snapcove.log      # runtime log
├── plugins/               # dynamic plugins (Windows *.dll, Linux *.so)
├── history/               # history.db + images/ + thumbs/ (screenshot history)
├── selection-history.json # selection history kept across processes
└── cache/                 # cache
```

The settings dialog is generated from the configuration schema and supports search, per-page / full reset and multiple UI languages. Selected keys:

| Key | Description |
|-----|-------------|
| `overlay.uiAutomationEnabled` | Enable element probing (Windows UIA / Linux AT-SPI2, default on) |
| `overlay.elementDetectionPadding` | Padding around element rectangles (0–24, default 0) |
| `PixMovie.record.fps` / `.delay` / `.mouse` / `.keyboard` | Recording frame rate, countdown, mouse / keyboard track toggles |
| `PixMovie.record.recordSystemAudio` / `.recordMicrophone` / `.enableHardwareAcceleration` | Audio tracks and hardware acceleration |
| `PixMovie.encode.qualityLevel` / `.gif.playLoop` | Encoding quality and GIF loop |
| `PixMovie.playback.encodeFormat` | Export format |
| `snapcove.record.quickDirectory` | Save directory for Quick recordings |

## 🏗️ Project structure

```text
SnapCove/
├── apps/SnapCove/        # entry point, service wiring, CLI and tray
├── libs/
│   ├── api/              # plugin and cross-layer interfaces
│   ├── clipboard/        # clipboard listener, storage, search, quick paste
│   ├── core/             # config, logging, actions, events, plugin host, single instance, i18n
│   ├── ocr/              # RapidOCR engine and async recognition service
│   ├── platform/         # screen topology, WGC/GDI/X11/SCK capture, hotkeys, UIA/AT-SPI2
│   ├── record/           # multi-track recording orchestration and MP4/GIF export
│   ├── translate/        # Youdao / Baidu / self-hosted providers, signing, auth, image rendering
│   └── ui/               # overlay, output, themes, settings, annotation editor, clipboard windows
├── plugins/
│   ├── screenshot/       # screenshot plugin (actions, hotkeys, workflow)
│   ├── annotation/       # annotation plugin (items, tools, editor service integration)
│   ├── pin/              # pin plugin
│   └── translate/        # translation plugin (two-pane window, result window, events)
├── tests/                # Qt Test unit tests and benchmarks
├── tools/                # scrolling target, OCR probe, plugin template
├── cmake/                # build helpers and version header template
├── scripts/              # build-{windows,linux,macos}, build-macos-deps.sh, package-*
├── packaging/            # Windows / macOS / Linux packaging assets and brand icons
├── third_party/          # platform prebuilt deps, macOS dep source trees, OCR models and RapidOCR
└── docs/                 # build guide and project documentation
```

## 🧪 Testing

```bash
# Windows (run automatically after scripts/build-windows.ps1 -Test; offscreen mode)
ctest --test-dir build/ninja-release --output-on-failure

# Linux/X11 (run automatically after scripts/build-linux.sh --test)
ctest --test-dir build/linux-release --output-on-failure

# macOS (run automatically after scripts/build-macos.sh --test)
ctest --test-dir build/macos-release-arm64 --output-on-failure
```

Coverage includes config service, plugin host, mixed-DPI coordinate composition, selection controller (including cross-screen drag), output service, single-instance forwarding and early command queue, annotation engine (styles / document / undo / inline editor / golden images), history (SQLite / file consistency / cleanup), filename templates and conflict strategies, settings search and About page, scrolling-capture stitching, pins, recording, window detection, clipboard storage and round trip, OCR, translation and the translation plugin.

Annotation golden images live in `tests/golden/`; set `SNAPCOVE_UPDATE_GOLDEN=1` to regenerate them.

## 📚 Documentation

- [Project introduction](./ORG_INTRO_EN.md) — positioning, highlights, screenshots and quick start (also available in [简体中文](./ORG_INTRO.md) and [繁體中文](./ORG_INTRO_ZH_TW.md))
- [Build & packaging guide](./docs/build.md) (Chinese) — per-platform requirements, dependency installation, build scripts, packaging and platform notes

## ⚠️ Known limitations

- The default region shortcut `Ctrl+Alt+W` may be taken by another application in some environments; SnapCove reports the conflict and the shortcut must be changed in settings.
- Copying a 4K/6K fullscreen capture to the clipboard includes PNG encoding and measures about 0.43–0.78 s in Release; the hotkey-to-overlay latency is unaffected.
- Global hotkeys support single-modifier combinations only; the shortcut editor enforces this and provides a clear button.
- The annotation document is JSON version 1; text appearance depends on system fonts, and IME and mixed-DPI behavior still need manual verification on real hardware.
- Windows packages use NSIS (requires makensis); Linux TGZ / DEB / RPM / AppImage are built with `scripts/package-linux.sh` on Linux, skipping any format whose tool is missing.
- Linux supports both X11 and Wayland sessions (GNOME / KDE Plasma / Sway, Hyprland and other wlroots compositors / any XDG-portal desktop). On Wayland, other application windows cannot be enumerated or captured directly (hover highlight, element detection, scroll injection and scrolling capture are unavailable); automatic global-hotkey setup only covers GNOME custom shortcuts (which require Ctrl / Alt / Super), other desktops can bind `--trigger-action <actionId>` manually; cancelling a selection with `Esc` is handled by the overlay window itself; set `SNAPCOVE_WAYLAND_CAPTURE=auto|fast|shell|gnome-screenshot|portal|portal-screenshot` to force the capture source, and `SNAPCOVE_WAYLAND_FAST_CAPTURE=0` to disable the persistent portal stream.
- Linux element detection depends on AT-SPI2; applications that do not expose the accessibility bus (some Electron apps, terminals and custom-drawn UI) are only recognized at the window level.
- Linux direct window capture uses the XComposite client area: server-side decorated (SSD) windows omit the WM title bar, while client-side decorated (CSD) windows include it.
- Linux global hotkeys grab root-window combinations via `XGrabKey` and may conflict with desktop shortcuts; the settings page reports conflicts.
- Linux terminal paste keys default to `Shift+Insert` (GNOME Terminal / Konsole / Kitty / xterm, etc.) and can still be overridden under per-app paste keys.
- On macOS, CLI end-to-end self-tests that rely on Win32 / X11 window enumeration print "Windows and Linux/X11 only" and exit; scrolling capture itself is unaffected.
- Multi-monitor mixed DPI, USB cameras and PulseAudio multi-device switching have not been manually verified on every hardware combination.
- The `ask` conflict strategy currently behaves like `unique`; no overwrite / save-as dialog is shown yet.

## 🤝 Contributing

Issues and pull requests are welcome.

1. Fork the repository
2. Create a branch: `git checkout -b feature/<name>`
3. Commit your changes: `git commit -m "feat: <description>"`
4. Push and open a pull request

Build and test: Windows uses `scripts/build-windows.ps1`, Linux/X11 uses `scripts/build-linux.sh` and macOS uses `scripts/build-macos.sh`; make sure `ctest` passes before submitting.

## 📄 License

Released under the [Apache License 2.0](./LICENSE).

Copyright © 2026 luckykoi

## 🙏 Acknowledgements

- Thanks to [PixPin](https://pixpin.cn/): SnapCove's screenshot, pin, scrolling-capture and recording interactions were inspired by PixPin. Because PixPin has limitations in platform support and customization, this project implements those needs independently — with thanks for the inspiration.
- Thanks to Ditto: clipboard history groups, pinned items and quick paste are modeled after Ditto's design.
