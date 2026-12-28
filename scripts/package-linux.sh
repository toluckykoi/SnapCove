#!/bin/bash

# @Author      ：幸运锦鲤
# @Time        : 2026-11-12
# @version     : bash
# @Update time : 2026-12-21
# @Description : SnapCove Linux 打包脚本，生成 TGZ / DEB / RPM / AppImage 安装包

set -euo pipefail

if [[ "$(uname -s)" != "Linux" ]]; then
    echo "package-linux.sh 仅用于 Linux。" >&2
    echo "Windows 打包请执行 scripts/package-windows.ps1。" >&2
    exit 1
fi

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
ROOT="$(cd "$SCRIPT_DIR/.." && pwd)"
BUILD_DIR="${SNAPCOVE_BUILD_DIR:-$ROOT/build/linux-release}"
AUTO_BUILD=1

usage() {
    cat <<'EOF'
SnapCove Linux 打包脚本（TGZ/DEB/RPM/AppImage）

用法：
  scripts/package-linux.sh                   打包已有构建目录（缺少构建配置时自动执行 build-linux.sh）
  scripts/package-linux.sh --no-build        只打包，不自动构建
  scripts/package-linux.sh --build-dir DIR   指定构建目录（默认 build/linux-release）

选项：
  -h, --help                显示本帮助
      --no-build            构建目录缺少 CPackConfig.cmake 时直接报错，不自动构建
      --build-dir DIR       指定构建目录

说明：
  安装包只包含正式程序 SnapCove 及其运行资源，不包含测试与调试工具。
EOF
}

while [[ $# -gt 0 ]]; do
    case "$1" in
        -h|--help) usage; exit 0 ;;
        --no-build) AUTO_BUILD=0; shift ;;
        --build-dir)
            [[ $# -ge 2 ]] || { echo "--build-dir 缺少目录参数" >&2; exit 2; }
            BUILD_DIR="$2"; shift 2 ;;
        --build-dir=*) BUILD_DIR="${1#--build-dir=}"; shift ;;
        *) echo "未知参数：$1（见 --help）" >&2; exit 2 ;;
    esac
done

if [[ ! -f "$BUILD_DIR/CPackConfig.cmake" ]]; then
    if [[ "$AUTO_BUILD" == "1" ]]; then
        echo "==> 未找到构建产物，先执行 build-linux.sh"
        "$SCRIPT_DIR/build-linux.sh" --build-dir "$BUILD_DIR"
    else
        echo "未找到打包配置：$BUILD_DIR/CPackConfig.cmake" >&2
        echo "请先执行：scripts/build-linux.sh" >&2
        exit 1
    fi
fi

command -v cmake >/dev/null 2>&1 || { echo "找不到 cmake" >&2; exit 1; }

version="$(sed -n 's/^project(SnapCove VERSION \([0-9.]*\).*/\1/p' "$ROOT/CMakeLists.txt")"
[[ -n "$version" ]] || { echo "无法从 CMakeLists.txt 解析版本号" >&2; exit 1; }


case "$(uname -m)" in
    x86_64|amd64|x64)  arch="x86_64" ;;
    aarch64|arm64)     arch="aarch64" ;;
    armv7l|armv6l|armhf) arch="armv7l" ;;
    *) arch="$(uname -m)" ;;
esac

cd "$ROOT"

configured_generators="$(sed -n 's/^set(CPACK_GENERATOR "\(.*\)")$/\1/p' \
    "$BUILD_DIR/CPackConfig.cmake" | head -n 1)"
[[ -n "$configured_generators" ]] || configured_generators="TGZ;DEB;RPM"

generators=()
skipped=()
IFS=';' read -r -a requested_generators <<< "$configured_generators"
for generator in "${requested_generators[@]}"; do
    case "$generator" in
        DEB)
            if command -v dpkg-deb >/dev/null 2>&1; then
                generators+=(DEB)
            else
                skipped+=("DEB（缺少 dpkg-deb）")
            fi
            ;;
        RPM)
            if command -v rpmbuild >/dev/null 2>&1; then
                generators+=(RPM)
            else
                skipped+=("RPM（缺少 rpmbuild）")
            fi
            ;;
        *) generators+=("$generator") ;;
    esac
done
(( ${#generators[@]} > 0 )) || generators=(TGZ)

for item in "${skipped[@]}"; do
    echo "未找到打包工具，跳过 $item" >&2
done

generator_list="${generators[0]}"
for generator in "${generators[@]:1}"; do
    generator_list+=";$generator"
done

if [[ -f "$BUILD_DIR/CMakeCache.txt" ]] && grep -q '^SNAPCOVE_BUILD_TESTS:BOOL=ON' "$BUILD_DIR/CMakeCache.txt"; then
    echo "警告：$BUILD_DIR 是测试构建（SNAPCOVE_BUILD_TESTS=ON）。正式发布请先执行 scripts/build-linux.sh --package 生成正式构建。" >&2
fi

echo "==> 生成 CPack 安装包（${generator_list}）"
cpack --config "$BUILD_DIR/CPackConfig.cmake" -C Release -G "$generator_list" \
    -B "$BUILD_DIR"

# 星火应用商店投稿副本：文件名遵循 <包名>_<版本>-<修订>_<架构>.deb，
# 内容与原 SnapCove-<版本>-Linux-<架构>.deb 完全一致（仅文件名不同）。
deb_arch=""
case "$arch" in
    x86_64) deb_arch="amd64" ;;
    aarch64) deb_arch="arm64" ;;
    armv7l) deb_arch="armhf" ;;
esac
if [[ -n "$deb_arch" && -f "$BUILD_DIR/SnapCove-${version}-Linux-${arch}.deb" ]]; then
    cp -f "$BUILD_DIR/SnapCove-${version}-Linux-${arch}.deb" \
        "$BUILD_DIR/snapcove_${version}-1_${deb_arch}.deb"
fi

echo "==> 生成 AppDir"
appdir="$BUILD_DIR/AppDir"
rm -rf "$appdir"
DESTDIR="$appdir" cmake --install "$BUILD_DIR" --config Release

install_prefix="$(sed -n 's/^set(CPACK_PACKAGING_INSTALL_PREFIX "\(.*\)")$/\1/p' \
    "$BUILD_DIR/CPackConfig.cmake" | head -n 1)"
[[ -n "$install_prefix" ]] || install_prefix="/opt/snapcove"
app_exec="$appdir${install_prefix}/bin/SnapCove"
if [[ ! -x "$app_exec" ]]; then
    echo "AppDir 中缺少可执行文件：$app_exec" >&2
    exit 1
fi

ln -sfn "${install_prefix#/}/bin/SnapCove" "$appdir/AppRun"

rm -f "$appdir${install_prefix}/share/applications/snapcove.desktop"
cp "$ROOT/packaging/snapcove.desktop" "$appdir/snapcove.desktop"

icon_file="$ROOT/packaging/branding/png/snapcove-256.png"
if [[ -f "$icon_file" ]]; then
    cp "$icon_file" "$appdir/snapcove.png"
else
    echo "警告：未找到 packaging/branding/png/snapcove-256.png，AppImage 可能因缺少图标失败。" >&2
fi

APPIMAGETOOL_BIN="${APPIMAGETOOL:-appimagetool}"
if command -v "$APPIMAGETOOL_BIN" >/dev/null 2>&1; then
    echo "==> 生成 AppImage"
    APPIMAGE_EXTRACT_AND_RUN=1 ARCH="$arch" "$APPIMAGETOOL_BIN" "$appdir" \
        "$BUILD_DIR/SnapCove-${version}-Linux-${arch}.AppImage"
else
    echo "未找到 appimagetool，跳过 AppImage；其余安装包已生成。" >&2
fi

echo "==> 安装包输出："
ls -1 "$BUILD_DIR"/SnapCove-*-Linux-* 2>/dev/null || true
ls -1 "$BUILD_DIR"/snapcove_*.deb 2>/dev/null || true
