# macOS 内置第三方依赖

macOS 的 OpenCV / FFmpeg 不链接 Homebrew 或系统副本，必须由本仓库内的源码构建，
保证不同机器拿到完全一致的版本与编译选项（尤其是 `-mmacosx-version-min`、
VideoToolbox 开关和 x264 静态链接方式）。

## 目录约定

目录结构与 `third_party/windows`、`third_party/linux` 一致：每个依赖一个目录，
源码放在该目录的 `src/` 下，构建产物（`include/`、`lib/`）直接落在同一层。

| 路径 | 内容 | 是否入库 |
| --- | --- | --- |
| `ffmpeg/src/` | FFmpeg 7.1 源码树 | 是 |
| `ffmpeg/include/`、`ffmpeg/lib/` | 构建产物：头文件 + `libav*.dylib` / `libsw*.dylib` | 否（本机构建生成） |
| `opencv/src/` | OpenCV 4.14.0 源码树 | 是 |
| `opencv/lib/cmake/opencv4/`、`opencv/lib/*.dylib` | 构建产物 | 否（本机构建生成） |
| `x264/src/` | x264 stable 源码树 | 是 |
| `x264/`（`libx264.a`） | 构建产物，静态链进 `libavcodec` | 否（本机构建生成） |
| `BUILD-INFO.txt` | 记录架构、版本与构建时间 | 否（本机构建生成） |

`include/` 与 `lib/` 不在版本库里：dylib 必须由 macOS 本机编译，无法在
Linux / Windows 上交叉产出（也不允许这样做）。源码树随仓库分发，因此在无网络或
下载极慢的环境下也能直接构建。

## 构建

```bash
# 本机架构
scripts/build-macos-deps.sh

# Intel + Apple Silicon 通用二进制（M1–M5 与 x86_64 通用）
scripts/build-macos-deps.sh --arch universal

# 只构建某一个架构
scripts/build-macos-deps.sh --arch arm64
scripts/build-macos-deps.sh --arch x86_64
```

脚本优先使用仓库内的 `third_party/macos/<name>/src` 源码树；只有该目录缺失时才
回落到官方地址下载并解压到 `build/deps-src/`（已被 `.gitignore` 忽略），可用
`SNAPCOVE_DEPS_CACHE` 改到别处。

## 源码树

| 目录 | 版本 | 用途 |
| --- | --- | --- |
| `ffmpeg/src/` | FFmpeg 7.1 | 录屏与视频导出；开 `--enable-videotoolbox`，M 系列走 `h264_videotoolbox` 硬编 |
| `opencv/src/` | OpenCV 4.14.0 | 长截图位移匹配；只编 `core` + `imgproc` |
| `x264/src/` | x264 stable | H.264 软编兜底，静态链进 `libavcodec`（GPL） |

替换版本时同时更新源码树与脚本里的版本变量（`FFMPEG_VERSION` / `OPENCV_VERSION` /
`X264_REF`）。
