#!/usr/bin/env bash

# @Author      ：幸运锦鲤
# @Time        : 2026-12-05
# @version     : bash
# @Update time : 2026-12-21
# @Description : 下载并校验 PP-OCRv6 / PP-OCRv5 OCR 模型（macOS / Linux）

set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
DEST="${1:-${ROOT}/third_party/ocr-models/rapidocr}"
MAX_ATTEMPTS="${MAX_ATTEMPTS:-0}"
mkdir -p "${DEST}"

names=(
  "PP-OCRv6_det_medium.onnx"
  "PP-OCRv6_rec_medium.onnx"
  "ppocrv6_dict.txt"
  "ch_PP-LCNet_x1_0_textline_ori_cls_server.onnx"
)
urls=(
  "https://www.modelscope.cn/models/RapidAI/RapidOCR/resolve/v3.10.0/onnx/PP-OCRv6/det/PP-OCRv6_det_medium.onnx"
  "https://www.modelscope.cn/models/RapidAI/RapidOCR/resolve/v3.10.0/onnx/PP-OCRv6/rec/PP-OCRv6_rec_medium.onnx"
  "https://www.modelscope.cn/models/RapidAI/RapidOCR/resolve/v3.10.0/paddle/PP-OCRv6/rec/PP-OCRv6_rec_medium/ppocrv6_dict.txt"
  "https://www.modelscope.cn/models/RapidAI/RapidOCR/resolve/v3.9.2/onnx/PP-OCRv5/cls/ch_PP-LCNet_x1_0_textline_ori_cls_server.onnx"
)
shas=(
  "92078b7355007ccfffcd4c8cd441a3afd4538904d06881b29a155e1e679907c2"
  "eef444829dbbe18d7fea59a3f6eb75647518d2b3a9568d27c92e42940204894b"
  "b5f2bfe2bdd9448429e3e82b51c789775d9b42f2403d082b00662eb77e401c5d"
  "7d3c02ef6c7da8ae08b4347cc7695b2081aae68c325d64375724ecf39c99e743"
)

sha256_of() {
  if command -v sha256sum >/dev/null 2>&1; then
    sha256sum "$1" | awk '{print $1}'
  else
    shasum -a 256 "$1" | awk '{print $1}'
  fi
}

for i in "${!names[@]}"; do
  name="${names[$i]}"
  url="${urls[$i]}"
  expected="${shas[$i]}"
  target="${DEST}/${name}"
  if [[ -f "${target}" ]]; then
    actual="$(sha256_of "${target}")"
    if [[ -z "${expected}" || "${actual}" == "${expected}" ]]; then
      echo "Verified ${name}"
      continue
    fi
  fi

  attempt=0
  while true; do
    attempt=$((attempt + 1))
    if [[ "${MAX_ATTEMPTS}" -gt 0 && "${attempt}" -gt "${MAX_ATTEMPTS}" ]]; then
      echo "Failed to download ${name} after ${MAX_ATTEMPTS} attempts" >&2
      exit 1
    fi
    echo "Downloading ${name} (attempt ${attempt})..."
    if curl -L --fail --retry 5 --retry-all-errors --connect-timeout 30 --max-time 1800 \
        -o "${target}.part" "${url}"; then
      if [[ -n "${expected}" ]]; then
        actual="$(sha256_of "${target}.part")"
        if [[ "${actual}" != "${expected}" ]]; then
          echo "SHA-256 mismatch: got ${actual}, expected ${expected}" >&2
          rm -f "${target}.part"
          sleep $((attempt * 2 < 30 ? attempt * 2 : 30))
          continue
        fi
      fi
      mv "${target}.part" "${target}"
      break
    fi
    rm -f "${target}.part"
    sleep $((attempt * 2 < 30 ? attempt * 2 : 30))
  done
  echo "OK ${name} ($(wc -c < "${target}") bytes, SHA-256 $(sha256_of "${target}"))"
done
