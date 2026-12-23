// @Author      ：幸运锦鲤
// @Time        : 2026-11-12
// @version     : C++
// @Update time : 2026-12-23
// @Description : 屏幕捕获后端接口与捕获结果结构

#pragma once

#include <snapcove/SnapCoveCaptureTypes.h>

#include <QImage>
#include <QString>
#include <QVector>

namespace snapcove
{

struct SnapCoveScreenCaptureResult
{
    SnapCoveScreenInfo screen;
    QImage image;
    QString backendId;
    QString error;
    qint64 elapsedMs = 0;

    bool isOk() const
    {
        return !image.isNull() && error.isEmpty();
    }
};

class SnapCoveCaptureBackendInterface
{
  public:
    virtual ~SnapCoveCaptureBackendInterface() = default;

    virtual QString id() const = 0;
    virtual int priority() const = 0;
    virtual bool isAvailable(QString* reason) const = 0;

    virtual bool prewarm(const QVector<SnapCoveScreenInfo>& screens, QString* error) = 0;
    virtual void release() = 0;
    virtual void invalidate() = 0;

    virtual QVector<SnapCoveScreenCaptureResult>
    captureScreens(const QVector<SnapCoveScreenInfo>& screens,
                   const SnapCoveCaptureOptions& options) = 0;

    virtual bool supportsWindowCapture() const
    {
        return false;
    }

    virtual SnapCoveWindowCaptureResult captureWindow(quintptr nativeHandle,
                                                      const SnapCoveCaptureOptions& options)
    {
        Q_UNUSED(nativeHandle)
        Q_UNUSED(options)
        SnapCoveWindowCaptureResult result;
        result.error = QStringLiteral("当前采集后端不支持窗口采集");
        return result;
    }

    virtual void prepareWindowCapture(quintptr nativeHandle, bool includeCursor)
    {
        Q_UNUSED(nativeHandle)
        Q_UNUSED(includeCursor)
    }
};

}
