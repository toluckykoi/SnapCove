// @Author      ：幸运锦鲤
// @Time        : 2026-11-12
// @version     : C++
// @Update time : 2026-12-23
// @Description : 屏幕捕获服务接口

#pragma once

#include <snapcove/SnapCoveCaptureTypes.h>
#include <snapcove/SnapCoveService.h>

#include <QString>
#include <QStringList>
#include <QVector>

namespace snapcove
{

class SnapCoveCaptureServiceInterface : public SnapCoveService
{
  public:
    ~SnapCoveCaptureServiceInterface() override = default;

    virtual QVector<SnapCoveScreenInfo> screens() const = 0;
    virtual bool refreshScreens(QString* error) = 0;

    virtual QVector<SnapCoveCaptureFrame> captureAll(const SnapCoveCaptureOptions& options,
                                                     QString* error) = 0;

    virtual QVector<SnapCoveCaptureFrame> captureScreens(const QVector<SnapCoveScreenInfo>& screens,
                                                         const SnapCoveCaptureOptions& options,
                                                         QString* error)
    {
        Q_UNUSED(screens)
        return captureAll(options, error);
    }

    virtual SnapCoveWindowCaptureResult captureWindow(quintptr nativeHandle,
                                                      const SnapCoveCaptureOptions& options)
    {
        Q_UNUSED(nativeHandle)
        Q_UNUSED(options)
        SnapCoveWindowCaptureResult result;
        result.error = QStringLiteral("当前采集服务不支持窗口采集");
        return result;
    }

    virtual void prepareWindowCapture(quintptr nativeHandle, bool includeCursor)
    {
        Q_UNUSED(nativeHandle)
        Q_UNUSED(includeCursor)
    }

    virtual bool prewarm(QString* error) = 0;
    virtual void release() = 0;
    virtual QStringList backendDiagnostics() const = 0;
};

}
