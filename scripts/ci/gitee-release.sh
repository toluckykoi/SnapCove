#!/usr/bin/env bash
# @Author      ：幸运锦鲤
# @Time        : 2026-12-23
# @version     : bash
# @Update time : 2026-12-23
# @Description : 将构建产物上传到 Gitee 发行版（Release）。供 Gitee Go / GitHub Actions 调用；未配置 GITEE_TOKEN 时静默跳过。

set -euo pipefail

TOKEN="${GITEE_TOKEN:-}"
REPO="${GITEE_REPO:-}"
VERSION="${GITEE_RELEASE_VERSION:-}"
DIST_DIR="${1:-dist}"

[[ -n "$TOKEN" && -n "$REPO" && -n "$VERSION" ]] || { echo "跳过：未配置 GITEE_TOKEN / GITEE_REPO / GITEE_RELEASE_VERSION"; exit 0; }

API="https://gitee.com/api/v5/repos/${REPO}/releases"

# 已存在同名 tag 则复用，否则创建
RELEASE_ID="$(
    curl -fsSL -G "${API}" --data-urlencode "access_token=${TOKEN}" \
    --data-urlencode "tag_name=v${VERSION}" \
    | sed -n 's/.*"id":\([0-9]*\).*/\1/p' | head -n1
)"

if [[ -z "$RELEASE_ID" ]]; then
    echo "==> 创建 Gitee 发行版 v${VERSION}"
    RELEASE_ID="$(
        curl -fsSL -X POST "${API}" \
            --data-urlencode "access_token=${TOKEN}" \
            --data-urlencode "tag_name=v${VERSION}" \
            --data-urlencode "name=v${VERSION}" \
            --data-urlencode "body=由 CI 自动构建发布" \
            --data-urlencode "target_commitish=${GITEE_TARGET_COMMITISH:-main}" \
            | sed -n 's/.*"id":\([0-9]*\).*/\1/p' | head -n1
    )"
fi
[[ -n "$RELEASE_ID" ]] || { echo "错误：无法获取/创建 Gitee 发行版" >&2; exit 1; }
echo "==> Gitee 发行版 ID：${RELEASE_ID}"

# 上传 dist 下的所有文件
UPLOADED=0
for file in "${DIST_DIR}"/SnapCove-*; do
    [[ -f "$file" ]] || continue
    echo "==> 上传 $(basename "$file")"
    if curl -fsSL -X POST "${API}/${RELEASE_ID}/attach_files" \
        --data-urlencode "access_token=${TOKEN}" \
        -F "file=@${file}" >/dev/null; then
        UPLOADED=$((UPLOADED + 1))
    else
        echo "警告：上传 $(basename "$file") 失败" >&2
    fi
done

echo "==> 完成：上传 ${UPLOADED} 个文件到 Gitee 发行版 v${VERSION}"
