// @Author      ：幸运锦鲤
// @Time        : 2026-11-12
// @version     : C++
// @Update time : 2026-12-23
// @Description : 平台捕获服务实现

#pragma once

#include <snapcove/SnapCoveCaptureServiceInterface.h>

#include <QMutex>
#include <QStringList>
#include <QVector>

#include <memory>

namespace snapcove
{

class SnapCoveCaptureCoordinator;
struct SnapCoveScreenCaptureResult;

class SnapCovePlatformCaptureService final : public SnapCoveCaptureServiceInterface
{
  public:
    SnapCovePlatformCaptureService();
    ~SnapCovePlatformCaptureService() override;

    bool initialize(QString* error);

    QVector<SnapCoveScreenInfo> screens() const override;
    bool refreshScreens(QString* error) override;

    QVector<SnapCoveCaptureFrame> captureAll(const SnapCoveCaptureOptions& options,
                                             QString* error) override;
    QVector<SnapCoveCaptureFrame> captureScreens(const QVector<SnapCoveScreenInfo>& screens,
                                                 const SnapCoveCaptureOptions& options,
                                                 QString* error) override;

    SnapCoveWindowCaptureResult captureWindow(quintptr nativeHandle,
                                              const SnapCoveCaptureOptions& options) override;
    void prepareWindowCapture(quintptr nativeHandle, bool includeCursor) override;

    bool prewarm(QString* error) override;
    void release() override;
    QStringList backendDiagnostics() const override;

  private:
    static QVector<SnapCoveCaptureFrame>
    snapCoveBuildFrames(const QVector<SnapCoveScreenCaptureResult>& results,
                        const QString& captureError, QString* error);
    std::unique_ptr<SnapCoveCaptureCoordinator> snapCoveCoordinator_;
    mutable QMutex snapCoveScreensMutex_;
    QVector<SnapCoveScreenInfo> snapCoveScreens_;
};

}
