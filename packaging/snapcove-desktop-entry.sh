#!/bin/sh

# @Author      ：幸运锦鲤
# @Time        : 2026-11-30
# @version     : sh
# @Update time : 2026-12-21
# @Description : 为 Linux 用户安装或移除用户级桌面菜单入口 snapcove.desktop

set -eu

script_dir=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
prefix=$(CDPATH= cd -- "$script_dir/.." && pwd)
source_file="$prefix/share/applications/snapcove.desktop"

if [ -z "${HOME:-}" ]; then
    echo "SnapCove: HOME 未设置，无法定位用户数据目录。" >&2
    exit 1
fi

data_home="${XDG_DATA_HOME:-$HOME/.local/share}"
applications_dir="$data_home/applications"
target_file="$applications_dir/snapcove.desktop"

usage()
{
    cat <<EOF
用法: $(basename -- "$0") [install|remove]

  install  将 SnapCove 菜单入口写入 ${applications_dir}/snapcove.desktop
  remove   删除该用户级菜单入口
EOF
}

update_database()
{
    if command -v update-desktop-database >/dev/null 2>&1; then
        update-desktop-database "$applications_dir" >/dev/null 2>&1 || true
    fi
}

case "${1:-install}" in
    install)
        if [ "$(id -u)" -eq 0 ] && [ -z "${SUDO_USER:-}" ]; then
            echo "SnapCove: 请以普通用户运行，或通过安装包由 sudo 调用者身份创建。" >&2
            exit 1
        fi
        if [ ! -f "$source_file" ]; then
            echo "SnapCove: 找不到菜单模板: $source_file" >&2
            exit 1
        fi
        mkdir -p "$applications_dir"
        cp -f "$source_file" "$target_file"
        chmod 0644 "$target_file"
        update_database
        printf '已创建用户级菜单入口: %s\n' "$target_file"
        ;;
    remove|uninstall)
        rm -f "$target_file"
        update_database
        printf '已删除用户级菜单入口: %s\n' "$target_file"
        ;;
    -h|--help|help)
        usage
        ;;
    *)
        usage >&2
        exit 2
        ;;
esac
