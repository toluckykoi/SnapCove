// @Author      ：幸运锦鲤
// @Time        : 2026-11-12
// @version     : C++
// @Update time : 2026-12-23
// @Description : 窗口检测

#pragma once

#include <snapcove/SnapCoveCaptureTypes.h>

#include <QPoint>

namespace snapcove
{

class SnapCoveWindowDetector final
{
  public:
    static bool windowAtPhysical(const QPoint& point, SnapCoveWindowInfo* window,
                                 bool includeOwnProcess = false, bool detectElements = true,
                                 bool uiAutomation = true);

    static QRect framePhysical(quintptr nativeHandle);
};

}
