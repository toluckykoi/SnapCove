// @Author      ：幸运锦鲤
// @Time        : 2026-11-16
// @version     : C++
// @Update time : 2026-12-23
// @Description : 长截图服务接口及请求 / 结果类型

#pragma once

#include <snapcove/SnapCoveCaptureTypes.h>
#include <snapcove/SnapCoveService.h>

#include <QImage>
#include <QRect>
#include <QString>
#include <QVector>

#include <functional>

namespace snapcove
{

enum class SnapCoveLongShotAction
{
    Cancel,
    Copy,
    Save,
    Edit
};

struct SnapCoveLongShotRequest
{
    QRect selectionPhysical;
    QRect selectionDip;
    qreal screenDpr = 1.0;

    bool autoScroll = true;
    int autoDirection = 1;
    bool horizontal = false;
    bool autoCrop = false;
    int scrollStepDip = 120;
    int maxHeight = 20000;

    QVector<QRect> exclusionRects;

    quintptr captureFrameHandle = 0;
    quintptr captureBarHandle = 0;
};

struct SnapCoveLongShotResult
{
    QImage image;
    SnapCoveLongShotAction action = SnapCoveLongShotAction::Cancel;
    int frameCount = 0;
    QString error;
    QSize pixelSize;
    bool superLong = false;
    std::function<bool(const QString& path, QString* error)> exportToFile;

    bool isOk() const
    {
        return !image.isNull() || superLong;
    }
};

using SnapCoveLongShotCallback = std::function<void(const SnapCoveLongShotResult&)>;

class SnapCoveLongShotServiceInterface : public SnapCoveService
{
  public:
    ~SnapCoveLongShotServiceInterface() override = default;

    virtual bool isActive() const = 0;

    virtual bool begin(const SnapCoveLongShotRequest& request, SnapCoveLongShotCallback onFinished,
                       QString* error) = 0;

    virtual void cancelActive() = 0;

    virtual void finishWithAction(SnapCoveLongShotAction action) = 0;
};

}
