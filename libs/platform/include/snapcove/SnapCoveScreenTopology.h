// @Author      ：幸运锦鲤
// @Time        : 2026-11-12
// @version     : C++
// @Update time : 2026-12-23
// @Description : 屏幕拓扑与布局管理

#pragma once

#include <snapcove/SnapCoveCaptureTypes.h>

#include <QPoint>
#include <QRect>
#include <QVector>

namespace snapcove
{

class SnapCoveScreenTopology final
{
  public:
    static QVector<SnapCoveScreenInfo> currentScreens();
    static QRect virtualDesktopPhysical(const QVector<SnapCoveScreenInfo>& screens);
    static bool screenAtPhysical(const QVector<SnapCoveScreenInfo>& screens,
                                 const QPoint& physicalPoint, SnapCoveScreenInfo* screen = nullptr);
    static int indexAtPhysical(const QVector<SnapCoveScreenInfo>& screens,
                               const QPoint& physicalPoint);

    static QRect mapDipRectToPhysical(const SnapCoveScreenInfo& screen, const QRectF& dipRect);
    static QRectF mapPhysicalRectToDip(const SnapCoveScreenInfo& screen, const QRect& physicalRect);
    static QPoint mapDipPointToPhysical(const QVector<SnapCoveScreenInfo>& screens,
                                        const QPointF& dipPoint, bool* ok = nullptr);

  private:
    SnapCoveScreenTopology() = delete;
};

}
