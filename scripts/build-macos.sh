#!/bin/bash

# @Author      ：幸运锦鲤
# @Time        : 2026-12-01
# @version     : bash
# @Update time : 2026-12-21
# @Description : SnapCove macOS 构建入口：构建 SnapCove.app，可选测试、打包与多架构

set -euo pipefail

if [[ "$(uname -s)" != "Darwin" ]]; then
    echo "build-macos.sh 仅用于 macOS。" >&2
    echo "Linux 构建请执行 scripts/build-linux.sh，Windows 构建请执行 scripts/build-windows.ps1。" >&2
    exit 1
fi

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
ROOT="$(cd "$SCRIPT_DIR/.." && pwd)"

HOST_ARCH="$(uname -m)"
case "$HOST_ARCH" in
    arm64|x86_64) ;;
    *) echo "无法识别的本机架构：$HOST_ARCH" >&2; exit 1 ;;
esac

ARCH="$HOST_ARCH"
RUN_PACKAGE=0
CLEAN=1
RUN_TESTS=0
JOBS=""
BUILD_DIR=""
EXTRA_ARGS=()

usage() {
    cat <<'EOF'
SnapCove macOS 构建脚本（Ninja Release）

用法：
  scripts/build-macos.sh                    正式构建：只编译主程序 SnapCove.app
  scripts/build-macos.sh --test             测试构建：编译主程序、测试与调试工具，并运行 ctest
  scripts/build-macos.sh --package          正式构建 + 调用 scripts/package-macos.sh 打包
  scripts/build-macos.sh --arch universal   指定目标架构（arm64 / x86_64 / universal）

（--test 与 --package 互斥：测试构建不会被打包。）

选项：
  -h, --help                显示本帮助
  -j, --jobs N              并行任务数
      --arch ARCH           目标架构：arm64 / x86_64 / universal（默认本机架构）
  -t, --test, --tests       构建测试与调试工具（SNAPCOVE_BUILD_TESTS=ON）并运行 ctest
      --no-tests            关闭测试（默认行为）
      --package             构建完成后调用 scripts/package-macos.sh 生成 DMG/TGZ
      --clean               删除旧构建目录后全量重建（默认）
      --no-clean            保留旧构建目录，增量编译
      --build-dir DIR       指定构建目录（默认 build/macos-release-<arch>）
  -- <cmake 参数>           追加任意 CMake 参数
EOF
}

while [[ $# -gt 0 ]]; do
    case "$1" in
        -h|--help) usage; exit 0 ;;
        -j|--jobs)
            [[ $# -ge 2 ]] || { echo "参数 $1 缺少任务数" >&2; exit 2; }
            JOBS="$2"; shift 2 ;;
        -j=*)     JOBS="${1#-j=}"; shift ;;
        -j*)      JOBS="${1#-j}"; shift ;;
        --jobs=*) JOBS="${1#--jobs=}"; shift ;;
        --arch)
            [[ $# -ge 2 ]] || { echo "--arch 缺少架构参数" >&2; exit 2; }
            ARCH="$2"; shift 2 ;;
        --arch=*) ARCH="${1#--arch=}"; shift ;;
        --package) RUN_PACKAGE=1; shift ;;
        --clean)   CLEAN=1; shift ;;
        --no-clean|--incremental) CLEAN=0; shift ;;
        -t|--test|--tests) RUN_TESTS=1; shift ;;
        --no-tests) RUN_TESTS=0; shift ;;
        --build-dir)
            [[ $# -ge 2 ]] || { echo "--build-dir 缺少目录参数" >&2; exit 2; }
            BUILD_DIR="$2"; shift 2 ;;
        --build-dir=*) BUILD_DIR="${1#--build-dir=}"; shift ;;
        --) shift; EXTRA_ARGS=("$@"); break ;;
        *) echo "未知参数：$1（见 --help）" >&2; exit 2 ;;
    esac
done

if [[ "$RUN_TESTS" == "1" && "$RUN_PACKAGE" == "1" ]]; then
    echo "参数冲突：--test 与 --package 不能同时使用。" >&2
    echo "  测试与调试请用：scripts/build-macos.sh --test" >&2
    echo "  正式发布请用：scripts/build-macos.sh --package" >&2
    exit 2
fi

case "$ARCH" in
    universal|universal2) OSX_ARCHITECTURES="arm64;x86_64"; ARCH_LABEL="universal" ;;
    arm64|aarch64)        OSX_ARCHITECTURES="arm64";       ARCH_LABEL="arm64" ;;
    x86_64|amd64|x64)     OSX_ARCHITECTURES="x86_64";      ARCH_LABEL="x86_64" ;;
    *) echo "--arch 只接受 arm64 / x86_64 / universal：$ARCH" >&2; exit 2 ;;
esac

if [[ "$OSX_ARCHITECTURES" == *";"* || "$OSX_ARCHITECTURES" != "$HOST_ARCH" ]]; then
    if [[ "$OSX_ARCHITECTURES" == *";"* ]]; then
        echo "==> 目标架构：通用二进制（arm64 + x86_64）"
    else
        echo "==> 目标架构：${OSX_ARCHITECTURES}（本机 ${HOST_ARCH}，交叉切片）"
    fi
    echo "    注意：third_party/macos 下的 FFmpeg / OpenCV 必须是同一组架构，"
    echo "          否则链接阶段会报 architecture mismatch。用 scripts/build-macos-deps.sh --arch $ARCH_LABEL 重新生成。"
else
    echo "==> 目标架构：$OSX_ARCHITECTURES"
fi

if [[ -n "$JOBS" ]]; then
    [[ "$JOBS" =~ ^[0-9]+$ ]] || { echo "并行任务数必须为正整数：JOBS=$JOBS" >&2; exit 2; }
    JOBS=$((10#$JOBS))
    (( JOBS >= 1 )) || { echo "并行任务数必须为正整数：JOBS=$JOBS" >&2; exit 2; }
fi

if [[ -z "$BUILD_DIR" ]]; then
    BUILD_DIR="${SNAPCOVE_BUILD_DIR:-$ROOT/build/macos-release-$ARCH_LABEL}"
fi

if [[ "$CLEAN" == "1" && -e "$BUILD_DIR" ]]; then
    echo "==> 删除旧构建目录（默认全量重建；--no-clean 可保留增量）"
    rm -rf "$BUILD_DIR"
fi

if [[ -z "${CMAKE_PREFIX_PATH:-}" && -n "${QTDIR:-}" ]]; then
    export CMAKE_PREFIX_PATH="${QTDIR}"
fi
if [[ -z "${CMAKE_PREFIX_PATH:-}" ]]; then
    for candidate in "$HOME"/Qt/6.*/macos /Applications/Qt/6.*/macos /opt/Qt/6.*/macos; do
        if [[ -f "$candidate/lib/cmake/Qt6/Qt6Config.cmake" ]]; then
            export CMAKE_PREFIX_PATH="$candidate"
            echo "==> 自动检测到 Qt：$candidate"
            break
        fi
    done
fi
if [[ -z "${CMAKE_PREFIX_PATH:-}" ]]; then
    echo "提示：未设置 CMAKE_PREFIX_PATH / QTDIR，将由 CMake 自行查找 Qt 6.5.3。" >&2
fi

_snapCoveDepsHint() {
    echo "      依赖 dylib 必须在 macOS 本机编译，先执行：" >&2
    echo "        scripts/build-macos-deps.sh --arch $ARCH_LABEL" >&2
    echo "      源码树已在 third_party/macos/{ffmpeg,opencv,x264}/src 内，脚本会直接使用，不会联网下载。" >&2
}

if [[ ! -f "$ROOT/third_party/macos/ffmpeg/include/libavcodec/avcodec.h" ]]; then
    echo "错误：缺少 third_party/macos/ffmpeg（录屏与视频导出必需）。" >&2
    _snapCoveDepsHint
    exit 1
fi
if [[ ! -f "$ROOT/third_party/macos/opencv/lib/cmake/opencv4/OpenCVConfig.cmake" ]]; then
    echo "警告：缺少 third_party/macos/opencv，长截图位移匹配将退化。" >&2
    echo "      补齐依赖后重新构建；或显式关闭：scripts/build-macos.sh -- -DSNAPCOVE_WITH_OPENCV=OFF" >&2
    _snapCoveDepsHint
fi

GENERATOR_ARGS=()
if command -v ninja >/dev/null 2>&1; then
    GENERATOR_ARGS=(-G Ninja)
else
    echo "提示：未找到 ninja，使用 CMake 默认生成器（建议 brew install ninja）。" >&2
fi

PREFIX_ARGS=()
if [[ -n "${CMAKE_PREFIX_PATH:-}" ]]; then
    PREFIX_ARGS=(-DCMAKE_PREFIX_PATH="${CMAKE_PREFIX_PATH}")
fi

DEPLOYMENT_TARGET="${SNAPCOVE_MACOS_DEPLOYMENT_TARGET:-12.0}"

echo "==> 配置（Release）：$BUILD_DIR"
cmake -S "$ROOT" -B "$BUILD_DIR" ${GENERATOR_ARGS[@]+"${GENERATOR_ARGS[@]}"} \
    -DCMAKE_BUILD_TYPE=Release \
    -DCMAKE_OSX_ARCHITECTURES="$OSX_ARCHITECTURES" \
    -DCMAKE_OSX_DEPLOYMENT_TARGET="$DEPLOYMENT_TARGET" \
    -DSNAPCOVE_BUILD_TESTS="$([[ "$RUN_TESTS" == "1" ]] && echo ON || echo OFF)" \
    ${PREFIX_ARGS[@]+"${PREFIX_ARGS[@]}"} \
    ${EXTRA_ARGS[@]+"${EXTRA_ARGS[@]}"}

BUILD_TARGET_ARGS=()
if [[ "$RUN_TESTS" != "1" ]]; then
    BUILD_TARGET_ARGS=(--target SnapCove)
fi

if [[ -n "$JOBS" ]]; then
    echo "==> 编译（-j ${JOBS}）"
else
    echo "==> 编译"
fi
if [[ -n "$JOBS" ]]; then
    cmake --build "$BUILD_DIR" --parallel "$JOBS" ${BUILD_TARGET_ARGS[@]+"${BUILD_TARGET_ARGS[@]}"}
else
    cmake --build "$BUILD_DIR" --parallel ${BUILD_TARGET_ARGS[@]+"${BUILD_TARGET_ARGS[@]}"}
fi

if [[ "$RUN_TESTS" == "1" ]]; then
    echo "==> 测试"
    ctest --test-dir "$BUILD_DIR" --output-on-failure
fi

if [[ "$RUN_PACKAGE" == "1" ]]; then
    echo "==> 打包（DMG / TGZ）"
    "$SCRIPT_DIR/package-macos.sh" --no-build --build-dir "$BUILD_DIR" --arch "$ARCH_LABEL"
fi

echo "==> 完成：$BUILD_DIR/bin/SnapCove.app"
