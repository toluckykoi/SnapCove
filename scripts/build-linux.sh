#!/bin/bash

# @Author      ：幸运锦鲤
# @Time        : 2026-11-30
# @version     : bash
# @Update time : 2026-12-21
# @Description : SnapCove Linux 构建入口：正式/测试构建主程序，可选调用打包脚本

set -euo pipefail

if [[ "$(uname -s)" != "Linux" ]]; then
    echo "build-linux.sh 仅用于 Linux。" >&2
    echo "Windows 构建请执行 scripts/build-windows.ps1。" >&2
    exit 1
fi

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
ROOT="$(cd "$SCRIPT_DIR/.." && pwd)"
BUILD_DIR="${SNAPCOVE_BUILD_DIR:-$ROOT/build/linux-release}"

RUN_PACKAGE=0
CLEAN=1
RUN_TESTS=0
AUTO_INSTALL_DEPS=1
JOBS=""
EXTRA_ARGS=()

usage() {
    cat <<'EOF'
SnapCove Linux 构建脚本（Ninja Release）

用法：
  scripts/build-linux.sh                    正式构建：只编译主程序 SnapCove
  scripts/build-linux.sh --test             测试构建：编译主程序、测试与调试工具，并运行 ctest
  scripts/build-linux.sh --package          正式构建 + 调用 scripts/package-linux.sh 打包

（--test 与 --package 互斥：测试构建不会被打包。）

选项：
  -h, --help                显示本帮助
  -j, --jobs N              并行任务数（默认交给构建系统决定）
  -t, --test, --tests       构建测试与调试工具（SNAPCOVE_BUILD_TESTS=ON）并运行 ctest
      --no-tests            关闭测试（默认行为）
      --package             构建完成后调用 scripts/package-linux.sh 生成 TGZ/DEB/RPM/AppImage
      --clean               删除旧构建目录后全量重建（默认）
      --no-clean            保留旧构建目录，增量编译
      --build-dir DIR       指定构建目录（默认 build/linux-release）
      --no-install-deps     不自动安装缺失的系统依赖
  -- <cmake 参数>           追加任意 CMake 参数，例如 -- -DCMAKE_BUILD_TYPE=Debug

产物：
  正式构建   <build-dir>/bin/SnapCove
  测试构建   <build-dir>/bin/tests/*、<build-dir>/bin/SnapCoveLongShotTarget、<build-dir>/bin/tools/snapcove_ocr_probe
  打包       <build-dir>/SnapCove-<version>-Linux-<arch>.*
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
        --package) RUN_PACKAGE=1; shift ;;
        --clean)   CLEAN=1; shift ;;
        --no-clean|--incremental) CLEAN=0; shift ;;
        -t|--test|--tests) RUN_TESTS=1; shift ;;
        --no-tests) RUN_TESTS=0; shift ;;
        --no-install-deps|--skip-deps) AUTO_INSTALL_DEPS=0; shift ;;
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
    echo "  测试与调试请用：scripts/build-linux.sh --test" >&2
    echo "  正式发布请用：scripts/build-linux.sh --package" >&2
    exit 2
fi

LINUX_APT_PACKAGES=(
    build-essential cmake ninja-build pkg-config glslang-tools
    libpulse-dev libatspi2.0-dev
    libx11-dev libxext-dev libxrandr-dev libxfixes-dev libxi-dev libxtst-dev
    libxcomposite-dev libxrender-dev libxinerama-dev
    libxkbcommon-dev libxkbcommon-x11-dev
    libxcb-cursor0 libxcb-icccm4 libxcb-image0 libxcb-keysyms1 libxcb-render-util0
    libxcb-shape0 libxcb-xinerama0 libxcb-xkb1 libxcb-sync1 libxcb-randr0
    libxcb-xfixes0 libxcb-shm0 libxcb-util1 libx11-xcb1 libgl1 libegl1
)

apt_pkg_installed() {
    local pkg="$1"
    [[ "$(dpkg-query -W -f='${Status}' "$pkg" 2>/dev/null || true)" == *"install ok installed"* ]]
}

verify_linux_build_tools() {
    local missing=()
    local cmd
    for cmd in cmake ninja g++ pkg-config; do
        command -v "$cmd" >/dev/null 2>&1 || missing+=("命令 $cmd")
    done
    if command -v cmake >/dev/null 2>&1; then
        local cmake_version
        cmake_version="$(cmake --version | sed -n '1s/[^0-9]*\([0-9][0-9.]*\).*/\1/p')"
        if [[ -n "$cmake_version" && "$(printf '%s\n%s\n' "3.21" "$cmake_version" | sort -V | head -n 1)" != "3.21" ]]; then
            missing+=("cmake >= 3.21（当前 ${cmake_version}）")
        fi
    fi
    if ! command -v glslangValidator >/dev/null 2>&1 && ! command -v glslang >/dev/null 2>&1; then
        missing+=("命令 glslangValidator（Vulkan OCR 着色器编译需要）")
    fi
    if command -v pkg-config >/dev/null 2>&1; then
        local module
        for module in libpulse-simple libpulse atspi-2 x11 xext xrandr xfixes xi xtst xcomposite xrender xinerama xkbcommon xkbcommon-x11; do
            pkg-config --exists "$module" 2>/dev/null || missing+=("pkg-config 模块 $module")
        done
    fi
    if (( ${#missing[@]} == 0 )); then
        return 0
    fi
    printf '仍缺少构建依赖：%s\n' "${missing[*]}" >&2
    return 1
}

ensure_linux_dependencies() {
    local missing=()
    local pkg

    if command -v apt-get >/dev/null 2>&1 && command -v dpkg-query >/dev/null 2>&1; then
        for pkg in "${LINUX_APT_PACKAGES[@]}"; do
            apt_pkg_installed "$pkg" || missing+=("$pkg")
        done
        if (( ${#missing[@]} == 0 )); then
            echo "==> 系统依赖检测通过（apt 包齐全）"
            verify_linux_build_tools
            return $?
        fi

        echo "==> 检测到缺失系统依赖：${missing[*]}"
        if [[ "$AUTO_INSTALL_DEPS" != "1" ]]; then
            echo "已指定 --no-install-deps，请手动执行：" >&2
            echo "  sudo apt install -y ${missing[*]}" >&2
            return 1
        fi

        local sudo_cmd=()
        if (( EUID != 0 )); then
            if ! command -v sudo >/dev/null 2>&1; then
                echo "自动安装依赖需要 root 权限或 sudo。" >&2
                return 1
            fi
            sudo_cmd=(sudo)
        fi

        echo "==> 自动安装缺失依赖（apt-get install）"
        if ! "${sudo_cmd[@]}" env DEBIAN_FRONTEND=noninteractive apt-get install -y "${missing[@]}"; then
            echo "==> 直接安装失败，更新 apt 索引后重试" >&2
            "${sudo_cmd[@]}" apt-get update
            "${sudo_cmd[@]}" env DEBIAN_FRONTEND=noninteractive apt-get install -y "${missing[@]}"
        fi

        local still_missing=()
        for pkg in "${missing[@]}"; do
            apt_pkg_installed "$pkg" || still_missing+=("$pkg")
        done
        if (( ${#still_missing[@]} > 0 )); then
            echo "自动安装后仍缺少系统包：${still_missing[*]}" >&2
            return 1
        fi
        echo "==> 缺失系统依赖已安装完成"
        verify_linux_build_tools
        return $?
    fi

    echo "==> 未检测到 apt/dpkg，跳过自动安装，仅检测实际可用性"
    if ! verify_linux_build_tools; then
        echo "请按当前发行版手动安装对应依赖（Ubuntu/Debian 包名）：${LINUX_APT_PACKAGES[*]}" >&2
        return 1
    fi
    echo "==> 系统依赖检测通过"
}

if [[ -n "$JOBS" ]]; then
    [[ "$JOBS" =~ ^[0-9]+$ ]] || { echo "并行任务数必须为正整数：JOBS=$JOBS" >&2; exit 2; }
    JOBS=$((10#$JOBS))
    (( JOBS >= 1 )) || { echo "并行任务数必须为正整数：JOBS=$JOBS" >&2; exit 2; }
fi

ensure_linux_dependencies || exit 1

if [[ "$CLEAN" == "1" && -e "$BUILD_DIR" ]]; then
    echo "==> 删除旧构建目录（默认全量重建；--no-clean 可保留增量）"
    rm -rf "$BUILD_DIR"
fi

qt_prefix_has_qt6() {
    local prefix="$1"
    [[ -n "$prefix" && -f "$prefix/lib/cmake/Qt6/Qt6Config.cmake" ]]
}

qt_ready=0
if [[ -n "${CMAKE_PREFIX_PATH:-}" ]]; then
    IFS=':' read -r -a _qt_prefix_entries <<< "${CMAKE_PREFIX_PATH}"
    for entry in "${_qt_prefix_entries[@]}"; do
        if qt_prefix_has_qt6 "$entry"; then
            qt_ready=1
            break
        fi
    done
fi
if [[ "$qt_ready" != "1" && -n "${QTDIR:-}" ]] && qt_prefix_has_qt6 "$QTDIR"; then
    export CMAKE_PREFIX_PATH="${QTDIR}${CMAKE_PREFIX_PATH:+:$CMAKE_PREFIX_PATH}"
    echo "==> 使用 QTDIR 指定的 Qt：$QTDIR"
    qt_ready=1
fi
if [[ "$qt_ready" != "1" ]]; then
    for candidate in "$HOME"/Qt/6.*/gcc_64 /opt/Qt/6.*/gcc_64; do
        if qt_prefix_has_qt6 "$candidate"; then
            export CMAKE_PREFIX_PATH="${candidate}${CMAKE_PREFIX_PATH:+:$CMAKE_PREFIX_PATH}"
            echo "==> 自动检测到 Qt：$candidate"
            qt_ready=1
            break
        fi
    done
fi
if [[ "$qt_ready" != "1" ]]; then
    echo "警告：未在 CMAKE_PREFIX_PATH / QTDIR 或 ~/Qt、/opt/Qt 下找到 Qt 6.5.3（Qt6Config.cmake），将由 CMake 自行查找；如失败请安装 Qt 6.5.3 并设置 CMAKE_PREFIX_PATH 或 QTDIR。" >&2
fi

GENERATOR_ARGS=()
if command -v ninja >/dev/null 2>&1; then
    GENERATOR_ARGS=(-G Ninja)
else
    echo "提示：未找到 ninja，使用 CMake 默认生成器（建议安装 ninja-build）。" >&2
fi

PREFIX_ARGS=()
if [[ -n "${CMAKE_PREFIX_PATH:-}" ]]; then
    PREFIX_ARGS=(-DCMAKE_PREFIX_PATH="${CMAKE_PREFIX_PATH//:/;}")
fi

echo "==> 配置（Release）：$BUILD_DIR"
cmake -S "$ROOT" -B "$BUILD_DIR" "${GENERATOR_ARGS[@]}" \
    -DCMAKE_BUILD_TYPE=Release \
    -DCMAKE_INSTALL_PREFIX="${SNAPCOVE_INSTALL_PREFIX:-/opt/snapcove}" \
    -DSNAPCOVE_BUILD_TESTS="$([[ "$RUN_TESTS" == "1" ]] && echo ON || echo OFF)" \
    "${PREFIX_ARGS[@]}" \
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
    echo "==> 打包（TGZ/DEB/RPM/AppImage）"
    "$SCRIPT_DIR/package-linux.sh" --no-build --build-dir "$BUILD_DIR"
fi

if [[ "$RUN_PACKAGE" == "1" ]]; then
    echo "==> 完成：$BUILD_DIR/bin/SnapCove（安装包见上方输出列表）"
else
    echo "==> 完成：$BUILD_DIR/bin/SnapCove"
fi
