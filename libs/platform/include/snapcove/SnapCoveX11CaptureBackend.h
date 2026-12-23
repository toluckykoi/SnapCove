// @Author      ：幸运锦鲤
// @Time        : 2026-11-30
// @version     : C++
// @Update time : 2026-12-23
// @Description : X11 屏幕捕获后端

#pragma once

#include <snapcove/SnapCoveCaptureBackendInterface.h>

#include <QMutex>

struct _XDisplay;

namespace snapcove
{

class SnapCoveX11CaptureBackend final : public SnapCoveCaptureBackendInterface
{
  public:
    SnapCoveX11CaptureBackend() = default;
    ~SnapCoveX11CaptureBackend() override;

    QString id() const override;
    int priority() const override;
    bool isAvailable(QString* reason) const override;

    bool prewarm(const QVector<SnapCoveScreenInfo>& screens, QString* error) override;
    void release() override;
    void invalidate() override;

    QVector<SnapCoveScreenCaptureResult>
    captureScreens(const QVector<SnapCoveScreenInfo>& screens,
                   const SnapCoveCaptureOptions& options) override;

    bool supportsWindowCapture() const override;
    SnapCoveWindowCaptureResult captureWindow(quintptr nativeHandle,
                                              const SnapCoveCaptureOptions& options) override;

  private:
    mutable QMutex snapCoveMutex_;
    _XDisplay* snapCoveDisplay_ = nullptr;
    bool snapCoveShmAvailable_ = false;
};

}
