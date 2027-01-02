// @Author      ：幸运锦鲤
// @Time        : 2027-01-01
// @version     : C++
// @Update time : 2027-01-01
// @Description : Wayland 屏幕捕获后端（gnome-screenshot / 门户 ScreenCast / 门户 Screenshot）

#pragma once

#include <snapcove/SnapCoveCaptureBackendInterface.h>

#include <memory>

namespace snapcove
{

class SnapCoveWaylandCaptureBackend final : public SnapCoveCaptureBackendInterface
{
  public:
    SnapCoveWaylandCaptureBackend();
    ~SnapCoveWaylandCaptureBackend() override;

    QString id() const override;
    int priority() const override;
    bool isAvailable(QString* reason) const override;

    bool prewarm(const QVector<SnapCoveScreenInfo>& screens, QString* error) override;
    void release() override;
    void invalidate() override;

    QVector<SnapCoveScreenCaptureResult>
    captureScreens(const QVector<SnapCoveScreenInfo>& screens,
                   const SnapCoveCaptureOptions& options) override;

  private:
    struct Impl;
    std::unique_ptr<Impl> snapCoveImpl_;
};

}
