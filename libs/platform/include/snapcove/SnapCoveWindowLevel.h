// @Author      ：幸运锦鲤
// @Time        : 2026-12-05
// @version     : C++
// @Update time : 2026-12-23
// @Description : 窗口置顶层级设置

#pragma once

#include <QtGlobal>

namespace snapcove
{

bool setWindowTopmost(quintptr nativeWindow, bool topmost = true);

}
