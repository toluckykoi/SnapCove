#!/usr/bin/env bash
# @Author      ：幸运锦鲤
# @Time        : 2026-12-24
# @version     : bash
# @Update time : 2026-12-24
# @Description : 下载从 Git 中"外置"的大体积二进制（第三方依赖 / OCR 模型），
#                还原到仓库内原路径并逐个校验 SHA-256。
#
# 背景：GitHub 单文件上限 100MB，这些文件（128MB / 117MB ...）无法进入 Git 历史，
#       因此改由 Gitee Release v1.0.0 资产分发，仓库内保留 .gitignore 规则。
#
# 用法：
#   scripts/download-big-assets.sh                     # 下载并校验全部 6 项
#   scripts/download-big-assets.sh --verify            # 只校验本地已有文件，不下载
#   scripts/download-big-assets.sh --dry-run           # 只打印计划，不联网
#   scripts/download-big-assets.sh --only avcodec-63.dll
#   scripts/download-big-assets.sh --base-url <url>     # 覆盖资产基址（见 BASE_URL）
#
# 环境变量：
#   MAX_ATTEMPTS      每个资产的下载重试次数（默认 3）
#   SNAPCOVE_ASSET_BASE_URL  资产基址
#
# 清单中"分卷"条目（*.part00 / *.part01）会自动按序拼接为原始文件后再校验。

set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
BASE_URL="${SNAPCOVE_ASSET_BASE_URL:-https://gitee.com/snapcove/SnapCove/releases/download/v1.0.0}"
MAX_ATTEMPTS="${MAX_ATTEMPTS:-3}"
DRY_RUN=0
VERIFY_ONLY=0
ONLY=""

while [ $# -gt 0 ]; do
  case "$1" in
    --verify) VERIFY_ONLY=1 ;;
    --dry-run) DRY_RUN=1 ;;
    --only) ONLY="${2:-}"; shift ;;
    --base-url) BASE_URL="${2:-}"; shift ;;
    -h|--help) grep '^#' "$0" | sed 's/^#//'; exit 0 ;;
    *) echo "unknown arg: $1" >&2; exit 2 ;;
  esac
  shift
done

sha256_of() {
  if command -v sha256sum >/dev/null 2>&1; then
    sha256sum "$1" | awk '{print $1}'
  else
    shasum -a 256 "$1" | awk '{print $1}'
  fi
}

# 清单：每行一条  <目标相对路径>|<整文件期望 SHA-256>|<资产名1> [<资产名2> ...]
# 资产名多于 1 个 = 分卷，需按顺序 cat 拼接。
MANIFEST='
third_party/windows/opencv/build/x64/vc16/bin/opencv_world4140d.dll|09d4facfdc12388620e7fa39302bcf97b9a61485a29c181bf3f22bd35d2da148|opencv_world4140d.dll.part00 opencv_world4140d.dll.part01
third_party/windows/ffmpeg/bin/avcodec-63.dll|d4419b75fb51d42cff71932feedbb343b813e1509fc537d70d005bebcdb81eaa|avcodec-63.dll.part00 avcodec-63.dll.part01
third_party/windows/opencv/build/x64/vc16/bin/opencv_world4140.dll|a192cbf006faf48c054468fa2a2e56e3f680b401c23b8f7fb24373ff75654c46|opencv_world4140.dll
third_party/ocr-models/rapidocr/PP-OCRv6_rec_medium.onnx|eef444829dbbe18d7fea59a3f6eb75647518d2b3a9568d27c92e42940204894b|PP-OCRv6_rec_medium.onnx
third_party/ocr-models/rapidocr/PP-OCRv6_det_medium.onnx|92078b7355007ccfffcd4c8cd441a3afd4538904d06881b29a155e1e679907c2|PP-OCRv6_det_medium.onnx
third_party/windows/ffmpeg/bin/avfilter-12.dll|8890aca7b25b2d70f585a0566ee04f1c51de862b54dee2ffe81eed7ec6c6e73c|avfilter-12.dll
'

fetch() { # $1=url  $2=dest(.part 临时文件)
  local attempt=1
  while true; do
    if curl -L --fail --retry 5 --retry-all-errors --connect-timeout 30 --max-time 3600 \
        -o "$2" "$1"; then
      return 0
    fi
    if [ "${attempt}" -ge "${MAX_ATTEMPTS}" ]; then
      echo "Failed to download $1 after ${MAX_ATTEMPTS} attempts" >&2
      return 1
    fi
    attempt=$((attempt + 1))
    echo "Retry ${attempt}/${MAX_ATTEMPTS} for $(basename "$1")"
    sleep $((attempt * 2 < 30 ? attempt * 2 : 30))
  done
}

printf 'SnapCove 大文件外置还原  (base=%s)\n' "${BASE_URL}"

ok=0; skipped=0; failed=0
while IFS= read -r line; do
  [ -z "${line}" ] && continue
  target_rel="${line%%|*}"; rest="${line#*|}"
  expected="${rest%%|*}"; assets="${rest#*|}"
  name="$(basename "${target_rel}")"
  if [ -n "${ONLY}" ] && [ "${ONLY}" != "${name}" ]; then
    continue
  fi
  target="${ROOT}/${target_rel}"

  if [ "${VERIFY_ONLY}" -eq 1 ]; then
    if [ -f "${target}" ]; then
      actual="$(sha256_of "${target}")"
      if [ "${actual}" = "${expected}" ]; then
        echo "OK   ${target_rel}"
        ok=$((ok + 1))
      else
        echo "FAIL ${target_rel} (got ${actual})"
        failed=$((failed + 1))
      fi
    else
      echo "MISS ${target_rel}"
      failed=$((failed + 1))
    fi
    continue
  fi

  if [ -f "${target}" ]; then
    actual="$(sha256_of "${target}")"
    if [ "${actual}" = "${expected}" ]; then
      echo "SKIP ${name} (already valid)"
      skipped=$((skipped + 1))
      continue
    fi
    echo "WARN ${name} 本地校验和不符，将重新下载"
  fi

  mkdir -p "$(dirname "${target}")"
  tmp="${target}.part"; mkdir -p "$(dirname "${tmp}")"

  if [ "${DRY_RUN}" -eq 1 ]; then
    echo "DRY  ${name}: curl ${assets} -> ${target_rel}"
    continue
  fi

  # 逐个下载资产（分卷则依次）
  n=0
  : > "${tmp}"
  for a in ${assets}; do
    partfile="${tmp}.${n}"
    echo "GET  ${a}"
    if ! fetch "${BASE_URL}/${a}" "${partfile}"; then
      rm -f "${tmp}".*; continue
    fi
    cat "${partfile}" >> "${tmp}"
    rm -f "${partfile}"
    n=$((n + 1))
  done
  if [ ! -f "${tmp}" ] || [ ! -s "${tmp}" ]; then
    echo "FAIL ${name} (no data)" >&2
    failed=$((failed + 1)); continue
  fi

  actual="$(sha256_of "${tmp}")"
  if [ "${actual}" = "${expected}" ]; then
    mv "${tmp}" "${target}"
    echo "OK   ${target_rel} ($(wc -c < "${target}") bytes)"
    ok=$((ok + 1))
  else
    echo "FAIL ${name}: sha256 ${actual} != ${expected}" >&2
    rm -f "${tmp}"
    failed=$((failed + 1))
  fi
done <<< "${MANIFEST}"

echo "---- 汇总: ok=${ok} skipped=${skipped} failed=${failed}"
[ "${failed}" -eq 0 ]