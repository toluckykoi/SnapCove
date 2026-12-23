// @Author      ：幸运锦鲤
// @Time        : 2026-11-12
// @version     : C++
// @Update time : 2026-12-23
// @Description : 屏幕捕获协调与捕获后端选择

#pragma once

#include <snapcove/SnapCoveCaptureBackendInterface.h>

#include <QString>
#include <QStringList>
#include <QVector>

#include <memory>
#include <mutex>
#include <vector>

namespace snapcove
{

class SnapCoveCaptureCoordinator final
{
  public:
    SnapCoveCaptureCoordinator();
    ~SnapCoveCaptureCoordinator();

    void addBackend(std::unique_ptr<SnapCoveCaptureBackendInterface> backend);
    int initialize(QString* error);

    QVector<SnapCoveScreenCaptureResult> captureScreens(const QVector<SnapCoveScreenInfo>& screens,
                                                        const SnapCoveCaptureOptions& options,
                                                        QString* error);

    SnapCoveWindowCaptureResult captureWindow(quintptr nativeHandle,
                                              const SnapCoveCaptureOptions& options);
    void prepareWindowCapture(quintptr nativeHandle, bool includeCursor);

    bool prewarm(const QVector<SnapCoveScreenInfo>& screens, QString* error);
    void release();
    void invalidate();
    QStringList diagnostics() const;

  private:
    struct BackendState
    {
        std::unique_ptr<SnapCoveCaptureBackendInterface> backend;
        bool available = false;
        QString reason;
    };

    mutable std::mutex snapCoveMutex_;
    std::vector<BackendState> snapCoveBackends_;
    bool snapCoveInitialized_ = false;
};

}
