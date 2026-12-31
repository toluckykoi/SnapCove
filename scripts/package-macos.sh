#!/bin/bash

# @Author      ：幸运锦鲤
# @Time        : 2026-11-12
# @version     : bash
# @Update time : 2026-12-21
# @Description : SnapCove macOS 打包脚本，生成 DMG / TGZ / PKG，支持签名与公证

set -euo pipefail

if [[ "$(uname -s)" != "Darwin" ]]; then
    echo "package-macos.sh 仅用于 macOS。" >&2
    echo "Linux 打包请执行 scripts/package-linux.sh，Windows 请执行 scripts/package-windows.ps1。" >&2
    exit 1
fi

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
ROOT="$(cd "$SCRIPT_DIR/.." && pwd)"

HOST_ARCH="$(uname -m)"
ARCH="$HOST_ARCH"
BUILD_DIR=""
DO_BUILD=1
DO_SIGN=0
DO_NOTARIZE=0

usage() {
    cat <<'EOF'
SnapCove macOS 打包脚本（DMG / TGZ / PKG）

用法：
  scripts/package-macos.sh                             打包已有构建目录
  scripts/package-macos.sh --no-build                  只打包，不重新编译
  scripts/package-macos.sh --build-dir DIR --arch ARCH 指定构建目录与架构
  scripts/package-macos.sh --sign                      使用 SNAPCOVE_CODESIGN_IDENTITY 签名
  scripts/package-macos.sh --notarize                  签名并提交公证（需 SNAPCOVE_NOTARY_PROFILE）

说明：
  自动构建时只编译正式程序 SnapCove，不启用测试与调试工具。
EOF
}

while [[ $# -gt 0 ]]; do
    case "$1" in
        -h|--help) usage; exit 0 ;;
        --arch)
            [[ $# -ge 2 ]] || { echo "--arch 缺少架构参数" >&2; exit 2; }
            ARCH="$2"; shift 2 ;;
        --arch=*) ARCH="${1#--arch=}"; shift ;;
        --build-dir)
            [[ $# -ge 2 ]] || { echo "--build-dir 缺少目录参数" >&2; exit 2; }
            BUILD_DIR="$2"; shift 2 ;;
        --build-dir=*) BUILD_DIR="${1#--build-dir=}"; shift ;;
        --no-build) DO_BUILD=0; shift ;;
        --sign) DO_SIGN=1; shift ;;
        --notarize) DO_SIGN=1; DO_NOTARIZE=1; shift ;;
        *) echo "未知参数：$1（见 --help）" >&2; exit 2 ;;
    esac
done

case "$ARCH" in

    universal|universal2) OSX_ARCHITECTURES="arm64;x86_64"; ARCH_LABEL="universal"; ARCH_TAG="universal" ;;
    arm64|aarch64)        OSX_ARCHITECTURES="arm64";       ARCH_LABEL="arm64";     ARCH_TAG="aarch64" ;;
    x86_64|amd64|x64)     OSX_ARCHITECTURES="x86_64";      ARCH_LABEL="x86_64";    ARCH_TAG="x86_64" ;;
    *) echo "--arch 只接受 arm64 / x86_64 / universal：$ARCH" >&2; exit 2 ;;
esac

if [[ -z "$BUILD_DIR" ]]; then
    BUILD_DIR="$ROOT/build/macos-release-$ARCH_LABEL"
fi

VERSION="$(sed -n 's/^project(SnapCove VERSION \([0-9.]*\).*/\1/p' "$ROOT/CMakeLists.txt")"
[[ -n "$VERSION" ]] || { echo "无法从 CMakeLists.txt 解析版本号" >&2; exit 1; }

if [[ -z "${CMAKE_PREFIX_PATH:-}" && -n "${QTDIR:-}" ]]; then
    export CMAKE_PREFIX_PATH="${QTDIR}"
fi

cd "$ROOT"

if [[ "$DO_BUILD" == "1" ]]; then
    DEPLOYMENT_TARGET="${SNAPCOVE_MACOS_DEPLOYMENT_TARGET:-12.0}"
    echo "==> 配置并编译（Release，${OSX_ARCHITECTURES}）"
    GENERATOR_ARGS=()
    command -v ninja >/dev/null 2>&1 && GENERATOR_ARGS=(-G Ninja)
    PREFIX_ARGS=()
    [[ -n "${CMAKE_PREFIX_PATH:-}" ]] && PREFIX_ARGS=(-DCMAKE_PREFIX_PATH="${CMAKE_PREFIX_PATH}")
    cmake -S "$ROOT" -B "$BUILD_DIR" ${GENERATOR_ARGS[@]+"${GENERATOR_ARGS[@]}"} \
        -DCMAKE_BUILD_TYPE=Release \
        -DCMAKE_OSX_ARCHITECTURES="$OSX_ARCHITECTURES" \
        -DCMAKE_OSX_DEPLOYMENT_TARGET="$DEPLOYMENT_TARGET" \
        -DSNAPCOVE_BUILD_TESTS=OFF \
        ${PREFIX_ARGS[@]+"${PREFIX_ARGS[@]}"}
    cmake --build "$BUILD_DIR" --parallel --target SnapCove
fi

[[ -f "$BUILD_DIR/CPackConfig.cmake" ]] || {
    echo "构建目录里没有 CPackConfig.cmake：$BUILD_DIR" >&2
    echo "先执行 scripts/build-macos.sh --arch $ARCH_LABEL 完成配置。" >&2
    exit 1
}

echo "==> 生成 DMG / TGZ / PKG"
cpack --config "$BUILD_DIR/CPackConfig.cmake" -C Release -G "DragNDrop;TGZ" -B "$BUILD_DIR"

DMG_PATH="$BUILD_DIR/SnapCove-$VERSION-macOS-$ARCH_TAG.dmg"
if [[ ! -f "$DMG_PATH" ]]; then
    echo "错误：未生成 DMG：$DMG_PATH" >&2
    exit 1
fi

SIGNED_APP_DIR="$BUILD_DIR/signed"
SIGNED_APP_PATH=""

sign_bundle() {
    local bundle="$1"
    local identity="${SNAPCOVE_CODESIGN_IDENTITY:--}"
    local entitlements="$ROOT/packaging/macos/SnapCove.entitlements"

    echo "==> 签名（identity=${identity}）：$bundle"
    while IFS= read -r -d '' item; do
        case "$item" in
            *.dylib|*.so)
                codesign --force --timestamp --options runtime \
                    --sign "$identity" "$item" >/dev/null
                ;;
        esac
    done < <(find "$bundle/Contents" \( -name "*.dylib" -o -name "*.so" \) -print0 2>/dev/null)

    while IFS= read -r -d '' framework; do
        codesign --force --timestamp --options runtime \
            --sign "$identity" "$framework" >/dev/null
    done < <(find "$bundle/Contents/Frameworks" -maxdepth 1 -name "*.framework" -print0 2>/dev/null)

    codesign --force --timestamp --options runtime \
        --entitlements "$entitlements" \
        --sign "$identity" "$bundle/Contents/MacOS/SnapCove" >/dev/null
    codesign --force --timestamp --options runtime \
        --entitlements "$entitlements" \
        --sign "$identity" "$bundle" >/dev/null

    codesign --verify --deep --strict --verbose=2 "$bundle"
}

extract_app_from_dmg() {
    local dmg="$1"
    local dest_dir="$2"
    if [[ ! -f "$dmg" ]]; then
        echo "错误：找不到 DMG：$dmg" >&2
        exit 1
    fi
    local work
    work="$(mktemp -d)"
    local mount="$work/mnt"
    mkdir -p "$mount"

    echo "==> 挂载 $dmg 以取出 .app" >&2
    hdiutil attach "$dmg" -mountpoint "$mount" -nobrowse -quiet
    local app
    app="$(find "$mount" -maxdepth 1 -name "*.app" -print -quit)"
    if [[ -z "$app" ]]; then
        hdiutil detach "$mount" -quiet || true
        rm -rf "$work"
        echo "错误：DMG 内没有 .app：$dmg" >&2
        exit 1
    fi
    local app_name
    app_name="$(basename "$app")"
    mkdir -p "$dest_dir"
    rm -rf "$dest_dir/$app_name"
    cp -R "$app" "$dest_dir/"
    hdiutil detach "$mount" -quiet
    rm -rf "$work"
    printf '%s\n' "$dest_dir/$app_name"
}

# 统一生成带拖拽安装布局的 DMG：卷根只有 SnapCove.app 与 /Applications 快捷方式。
# 不依赖 Finder/AppleScript，CI 无界面环境同样稳定生效。
create_install_dmg() {
    local app_path="$1"
    local dmg="$2"
    if [[ ! -d "$app_path" ]]; then
        echo "错误：找不到 .app：$app_path" >&2
        exit 1
    fi
    local staging
    staging="$(mktemp -d)"
    cp -R "$app_path" "$staging/"
    ln -s /Applications "$staging/Applications"
    rm -f "$dmg"
    echo "==> 生成 DMG 安装布局（$(basename "$app_path") + Applications 快捷方式）：$dmg"
    if ! hdiutil create -volname "SnapCove" -srcfolder "$staging" -ov -format UDZO \
        -fs HFS+ "$dmg" >/dev/null; then
        rm -rf "$staging"
        echo "错误：hdiutil 生成 DMG 失败：$dmg" >&2
        exit 1
    fi
    rm -rf "$staging"
    if [[ ! -s "$dmg" ]]; then
        echo "错误：DMG 生成失败：$dmg" >&2
        exit 1
    fi
}

resign_dmg() {
    local dmg="$1"
    if [[ ! -f "$dmg" ]]; then
        echo "错误：找不到 DMG：$dmg" >&2
        exit 1
    fi

    # 已签名 .app 必须保留在临时目录之外：extract_app_from_dmg 只负责挂载并拷出。
    rm -rf "$SIGNED_APP_DIR"
    mkdir -p "$SIGNED_APP_DIR"
    SIGNED_APP_PATH="$(extract_app_from_dmg "$dmg" "$SIGNED_APP_DIR")"

    sign_bundle "$SIGNED_APP_PATH"

    echo "==> 重新生成 DMG（已签名）"
    create_install_dmg "$SIGNED_APP_PATH" "$dmg"

    echo "==> 重新生成 TGZ（含已签名 .app）"
    local tgz="$BUILD_DIR/SnapCove-$VERSION-macOS-$ARCH_TAG.tar.gz"
    ( cd "$SIGNED_APP_DIR" && tar czf "$tgz" "$(basename "$SIGNED_APP_PATH")" )

    if [[ "$DO_NOTARIZE" == "1" ]]; then
        echo "==> 提交公证（notarytool）"
        : "${SNAPCOVE_NOTARY_PROFILE:?--notarize 需要设置 SNAPCOVE_NOTARY_PROFILE}"
        xcrun notarytool submit "$dmg" \
            --keychain-profile "$SNAPCOVE_NOTARY_PROFILE" --wait
        echo "==> 装订公证票据"
        xcrun stapler staple "$dmg"
        spctl --assess --type open --context context:primary-signature -v "$dmg" || true
    fi
}

SIGNED_APP=""
if [[ "$DO_SIGN" == "1" ]]; then
    resign_dmg "$DMG_PATH"
    if [[ -z "${SIGNED_APP_PATH:-}" || ! -d "$SIGNED_APP_PATH" ]]; then
        echo "错误：签名后未找到已签名 .app：${SIGNED_APP_PATH:-<未设置>}" >&2
        exit 1
    fi
    SIGNED_APP="$SIGNED_APP_PATH"
else
    echo "提示：未签名（--sign 可用 SNAPCOVE_CODESIGN_IDENTITY 签名，--notarize 追加公证）。"
    # 未签名路径不能直接交付 CPack 的原始 DMG：必须同样用 stage 重建，
    # 保证包含 SnapCove.app + Applications 快捷方式的拖拽安装布局。
    UNSIGNED_STAGE="$(mktemp -d)"
    UNSIGNED_APP="$(extract_app_from_dmg "$DMG_PATH" "$UNSIGNED_STAGE")"
    create_install_dmg "$UNSIGNED_APP" "$DMG_PATH"
    rm -rf "$UNSIGNED_STAGE"
fi

# 生成 .pkg 安装包：优先使用已签名 .app（若本轮签名过），否则使用构建产物。
generate_pkg() {
    local app="${1:-}"
    local pkg="$BUILD_DIR/SnapCove-$VERSION-macOS-$ARCH_TAG.pkg"
    if [[ -z "$app" || ! -d "$app" ]]; then
        echo "错误：找不到 SnapCove.app（$app），无法生成 PKG" >&2
        exit 1
    fi
    local work
    work="$(mktemp -d)"
    mkdir -p "$work/root"
    cp -R "$app" "$work/root/"
    local component="$work/SnapCove-component.pkg"
    echo "==> 生成 PKG（pkgbuild + productbuild）：$pkg"
    pkgbuild --root "$work/root" \
        --install-location /Applications \
        --identifier com.snapcove.app \
        --version "$VERSION" \
        --ownership recommended \
        "$component"
    rm -f "$pkg"
    if [[ -n "${SNAPCOVE_INSTALLER_IDENTITY:-}" ]]; then
        productbuild --package "$component" \
            --sign "$SNAPCOVE_INSTALLER_IDENTITY" "$pkg"
    else
        productbuild --package "$component" "$pkg"
    fi
    rm -rf "$work"
    if [[ ! -s "$pkg" ]]; then
        echo "错误：PKG 生成失败：$pkg" >&2
        exit 1
    fi
    if [[ "$DO_NOTARIZE" == "1" && -f "$pkg" ]]; then
        : "${SNAPCOVE_NOTARY_PROFILE:?--notarize 需要设置 SNAPCOVE_NOTARY_PROFILE}"
        echo "==> 提交 PKG 公证（notarytool）"
        xcrun notarytool submit "$pkg" \
            --keychain-profile "$SNAPCOVE_NOTARY_PROFILE" --wait
        xcrun stapler staple "$pkg"
    fi
}

PKG_APP="${SIGNED_APP:-$BUILD_DIR/bin/SnapCove.app}"
generate_pkg "$PKG_APP"

echo "==> 校验安装包输出"
for ext in dmg pkg tar.gz; do
    out="$BUILD_DIR/SnapCove-$VERSION-macOS-$ARCH_TAG.$ext"
    [[ -s "$out" ]] || { echo "错误：缺少或为空的产物：$out" >&2; exit 1; }
    ls -lh "$out"
done
