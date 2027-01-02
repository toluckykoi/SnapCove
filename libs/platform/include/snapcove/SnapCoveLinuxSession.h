// @Author      ：幸运锦鲤
// @Time        : 2027-01-01
// @version     : C++
// @Update time : 2027-01-01
// @Description : Linux 桌面会话类型判定

#pragma once

namespace snapcove
{

// 当前是否为 Wayland 会话（QT_QPA_PLATFORM 含 wayland / XDG_SESSION_TYPE=wayland /
// 仅 WAYLAND_DISPLAY 无 DISPLAY）。
bool snapCoveIsWaylandSession();

// 当前桌面是否为 GNOME 系（XDG_CURRENT_DESKTOP / XDG_SESSION_DESKTOP 含 gnome 或 ubuntu）。
bool snapCoveIsGnomeDesktop();

}
