#!/usr/bin/env bash
# @Author      ：幸运锦鲤
# @Time        : 2026-12-23
# @version     : bash
# @Update time : 2026-12-23
# @Description : SnapCove Linux CI 构建：系统依赖 + Qt 安装 + 正式构建 + 打包 + 可选上传 Gitee 发行版（GitHub Actions / Gitee Go 通用）

set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
cd "$ROOT"

JOBS="${JOBS:-$(nproc)}"
ARCH="$(uname -m)"

SUDO=""
if [[ "$(id -u)" != "0" ]]; then
    SUDO="sudo"
fi

# ---- 1. 系统依赖（root 容器跳过 sudo）----
APT_PACKAGES=(
    ninja-build pkg-config glslang-tools rpm
    libpulse-dev libatspi2.0-dev
    libx11-dev libxext-dev libxrandr-dev libxfixes-dev libxi-dev libxtst-dev
    libxcomposite-dev libxrender-dev libxinerama-dev
    libxkbcommon-dev libxkbcommon-x11-dev
    libxcb-cursor0 libxcb-icccm4 libxcb-image0 libxcb-keysyms1 libxcb-render-util0
    libxcb-shape0 libxcb-xinerama0 libxcb-xkb1 libxcb-sync1 libxcb-randr0
    libxcb-xfixes0 libxcb-shm0 libxcb-util1 libx11-xcb1 libgl1 libegl1
)
$SUDO apt-get update
$SUDO apt-get install -y --no-install-recommends "${APT_PACKAGES[@]}"

# ---- 2. cmake ≥ 3.21 / ninja 兜底（Gitee Go 容器 apt cmake 为 3.16）----
if ! command -v cmake >/dev/null 2>&1 || [[ "$(cmake --version | sed -n 's/.*version \([0-9]*\)\..*/\1/p')" -lt 21 ]]; then
    echo "==> 安装新版 cmake（pip）"
    pip3 install --quiet cmake
    export PATH="$(python3 -m site --user-base)/bin:$PATH"
fi
if ! command -v ninja >/dev/null 2>&1; then
    echo "==> 安装 ninja（pip）"
    pip3 install --quiet ninja
    export PATH="$(python3 -m site --user-base)/bin:$PATH"
fi

# ---- 3. Qt 6.5.3（CMAKE_PREFIX_PATH 已设则跳过，否则 aqt 安装）----
if [[ -z "${CMAKE_PREFIX_PATH:-}" ]]; then
    export CMAKE_PREFIX_PATH="$ROOT/qt/6.5.3/gcc_64"
fi
if [[ ! -f "$CMAKE_PREFIX_PATH/lib/cmake/Qt6/Qt6Config.cmake" ]]; then
    echo "==> 安装 Qt 6.5.3（aqtinstall）"
    pip3 install --quiet aqtinstall
    python3 -m aqt install-qt linux desktop 6.5.3 linux_gcc_64 \
        -O "$ROOT/qt" \
        -m qtmultimedia qtsvg qtimageformats qttranslations
    export CMAKE_PREFIX_PATH="$ROOT/qt/6.5.3/gcc_64"
fi
export QT_QPA_PLATFORM="${QT_QPA_PLATFORM:-offscreen}"

# ---- 4. 正式构建 + 打包 ----
echo "==> 正式构建 + 打包"
scripts/build-linux.sh --package --no-install-deps -j "$JOBS"

# ---- 5. 收集产物到 dist/ ----
mkdir -p dist
cp -f build/linux-release/SnapCove-*-Linux-* dist/ 2>/dev/null || true
ls -lh dist/

# ---- 6. 上传 Gitee 发行版（未配置 GITEE_TOKEN 则跳过）----
export GITEE_RELEASE_VERSION="${GITEE_RELEASE_VERSION:-$(sed -n 's/^project(SnapCove VERSION \([0-9.]*\).*/\1/p' CMakeLists.txt)}"
scripts/ci/gitee-release.sh dist
