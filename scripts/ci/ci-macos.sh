#!/usr/bin/env bash
# @Author      ：幸运锦鲤
# @Time        : 2026-12-23
# @version     : bash
# @Update time : 2026-12-23
# @Description : SnapCove macOS CI 构建：Qt 安装 + 依赖编译 + 正式构建 + 打包（GitHub Actions macos-14 用，arm64 / x86_64 / universal）

set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
cd "$ROOT"

JOBS="${JOBS:-$(sysctl -n hw.ncpu 2>/dev/null || echo 4)}"
ARCH="${ARCH:-universal}"

# aqt 安装 Qt 6.5.3（macOS 官方构建已含 x86_64 + arm64 切片，universal 链接可用）
if [[ -z "${CMAKE_PREFIX_PATH:-}" ]]; then
    export CMAKE_PREFIX_PATH="$ROOT/qt/6.5.3/macos"
fi
if [[ ! -f "$CMAKE_PREFIX_PATH/lib/cmake/Qt6/Qt6Config.cmake" ]]; then
    echo "==> 安装 Qt 6.5.3（aqtinstall）"
    pip3 install --quiet aqtinstall
    aqt install-qt mac desktop 6.5.3 macos \
        -O "$ROOT/qt" \
        -m qtmultimedia qtsvg qtimageformats qttranslations
fi

# 内置依赖：仓库已带源码树 third_party/macos/{ffmpeg,opencv,x264}/src，
# 编译产物（include/lib）不入库，需在 CI 上现编译
if [[ ! -f "$ROOT/third_party/macos/ffmpeg/include/libavcodec/avcodec.h" ]]; then
    echo "==> 编译第三方依赖（x264 / FFmpeg / OpenCV，$ARCH）"
    scripts/build-macos-deps.sh --arch "$ARCH" -j "$JOBS"
fi

echo "==> 正式构建 + 打包"
scripts/build-macos.sh --package --arch "$ARCH" -j "$JOBS"

echo "==> 产物："
ls -1 "build/macos-release-$ARCH"/SnapCove-*-macOS-* 2>/dev/null || true
