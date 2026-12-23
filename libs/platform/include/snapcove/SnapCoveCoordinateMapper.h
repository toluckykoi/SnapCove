// @Author      ：幸运锦鲤
// @Time        : 2026-11-12
// @version     : C++
// @Update time : 2026-12-23
// @Description : 逻辑坐标与物理坐标映射

#pragma once

#include <snapcove/SnapCoveCaptureTypes.h>

#include <QImage>
#include <QRect>
#include <QString>
#include <QStringList>
#include <QVector>

namespace snapcove
{

class SnapCoveCoordinateMapper final
{
  public:
    static QRect screenIntersection(const QRect& selectionPhysical,
                                    const SnapCoveScreenInfo& screen);

    static QImage composeSelection(const QVector<SnapCoveCaptureFrame>& frames,
                                   const QRect& selectionPhysical, QStringList* usedBackends,
                                   QString* error);

    static QImage composeDesktop(const QVector<SnapCoveCaptureFrame>& frames,
                                 QRect* geometryPhysical, QString* error);

    static QImage cropWindowCapture(const SnapCoveWindowCaptureResult& capture,
                                    const QRect& selectionPhysical, QString* error);

    static int screenIndexAt(const QVector<SnapCoveScreenInfo>& screens,
                             const QPoint& physicalPoint);

    static QPoint clampToVirtualDesktop(const QVector<SnapCoveScreenInfo>& screens,
                                        const QPoint& physicalPoint);

  private:
    SnapCoveCoordinateMapper() = delete;
};

}
