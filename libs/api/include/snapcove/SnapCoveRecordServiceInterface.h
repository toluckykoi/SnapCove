// @Author      ：幸运锦鲤
// @Time        : 2026-11-17
// @version     : C++
// @Update time : 2026-12-23
// @Description : 录屏服务接口

#pragma once

#include <snapcove/SnapCoveCaptureTypes.h>
#include <snapcove/SnapCoveService.h>

#include <QRect>
#include <QString>

namespace snapcove
{

class SnapCoveRecordServiceInterface : public SnapCoveService
{
  public:
    ~SnapCoveRecordServiceInterface() override = default;

    virtual bool isActive() const = 0;

    virtual bool begin(const QRect& selectionPhysical, const QRect& selectionDip, qreal screenDpr,
                       QString* error) = 0;

    virtual void cancelActive() = 0;
};

}
