// @Author      ：幸运锦鲤
// @Time        : 2026-11-12
// @version     : C++
// @Update time : 2026-12-23
// @Description : 窗口安全置前

#pragma once

#include <QString>

class QWidget;

namespace snapcove
{

bool snapCoveBringToForeground(QWidget* window, QString* detail = nullptr, bool topMost = true);

}
