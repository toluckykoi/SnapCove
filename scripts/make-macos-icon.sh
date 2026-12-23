#!/bin/bash

# @Author      ：幸运锦鲤
# @Time        : 2026-12-01
# @version     : bash
# @Update time : 2026-12-21
# @Description : 由 SVG 源图标生成 macOS SnapCove.icns 图标包

set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
ROOT="$(cd "$SCRIPT_DIR/.." && pwd)"
SVG_MAIN="$ROOT/packaging/branding/snapcove-app-icon.svg"
SVG_SMALL="$ROOT/packaging/branding/snapcove-app-icon-small.svg"
OUT="$ROOT/packaging/branding/macos/SnapCove.icns"

while [[ $# -gt 0 ]]; do
    case "$1" in
        -h|--help)
            sed -n '3,7p' "${BASH_SOURCE[0]}" | sed 's/^# \{0,1\}//'
            exit 0 ;;
        --out)
            [[ $# -ge 2 ]] || { echo "--out 缺少路径" >&2; exit 2; }
            OUT="$2"; shift 2 ;;
        --out=*) OUT="${1#--out=}"; shift ;;
        *) echo "未知参数：$1" >&2; exit 2 ;;
    esac
done

if [[ "$(uname -s)" != "Darwin" ]]; then
    echo "make-macos-icon.sh 只能在 macOS 上运行（需要 sips / iconutil）。" >&2
    echo "也可以在任意 macOS 机器上手动生成后把 SnapCove.icns 放进 packaging/branding/macos/。" >&2
    exit 1
fi
[[ -f "$SVG_MAIN" ]] || { echo "找不到源图标：$SVG_MAIN" >&2; exit 1; }
[[ -f "$SVG_SMALL" ]] || { echo "找不到小尺寸源图标：$SVG_SMALL" >&2; exit 1; }

WORK="$(mktemp -d)"
trap 'rm -rf "$WORK"' EXIT
MASTER="$WORK/master.png"
MASTER_SMALL="$WORK/master-small.png"

render_svg() {
    local svg="$1"
    local out="$2"
    if command -v rsvg-convert >/dev/null 2>&1; then
        echo "==> rsvg-convert 光栅化 $(basename "$svg")"
        rsvg-convert -w 1024 -h 1024 "$svg" -o "$out"
    elif command -v inkscape >/dev/null 2>&1; then
        echo "==> inkscape 光栅化 $(basename "$svg")"
        inkscape "$svg" --export-type=png --export-filename="$out" \
            --export-width=1024 --export-height=1024
    else
        echo "==> qlmanage 光栅化 $(basename "$svg")（建议安装 librsvg 以获得更清晰的结果）"
        qlmanage -t -s 1024 -o "$WORK" "$svg" >/dev/null 2>&1
        if [[ -f "$WORK/$(basename "$svg").png" ]]; then
            mv "$WORK/$(basename "$svg").png" "$out"
        else
            echo "qlmanage 未能生成 PNG，请安装 librsvg（brew install librsvg）后重试。" >&2
            exit 1
        fi
    fi
    sips --resampleHeightWidth 1024 1024 "$out" --out "$out" >/dev/null
}

render_svg "$SVG_MAIN" "$MASTER"
render_svg "$SVG_SMALL" "$MASTER_SMALL"

ICONSET="$WORK/SnapCove.iconset"
mkdir -p "$ICONSET"
for spec in "16 icon_16x16" "32 icon_16x16@2x" "32 icon_32x32" \
            "64 icon_32x32@2x" "128 icon_128x128" "256 icon_128x128@2x" \
            "256 icon_256x256" "512 icon_256x256@2x" "512 icon_512x512" \
            "1024 icon_512x512@2x"; do
    size="${spec%% *}"
    name="${spec#* }"
    source="$MASTER"
    if [[ "$size" -le 32 ]]; then
        source="$MASTER_SMALL"
    fi
    sips -z "$size" "$size" "$source" --out "$ICONSET/$name.png" >/dev/null
done

mkdir -p "$(dirname "$OUT")"
iconutil -c icns "$ICONSET" -o "$OUT"
echo "==> 已生成：$OUT"
