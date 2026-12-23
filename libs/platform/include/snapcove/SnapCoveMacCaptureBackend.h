// @Author      ：幸运锦鲤
// @Time        : 2026-12-01
// @version     : C++
// @Update time : 2026-12-23
// @Description : macOS 屏幕捕获后端

#pragma once

#include <snapcove/SnapCoveCaptureBackendInterface.h>

#include <memory>

namespace snapcove
{

class SnapCoveMacCaptureBackend final : public SnapCoveCaptureBackendInterface
{
  public:
    SnapCoveMacCaptureBackend();
    ~SnapCoveMacCaptureBackend() override;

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
    void prepareWindowCapture(quintptr nativeHandle, bool includeCursor) override;

  private:
    class Impl;
    std::unique_ptr<Impl> snapCoveImpl_;
};

}
