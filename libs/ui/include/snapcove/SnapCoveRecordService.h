// @Author      ：幸运锦鲤
// @Time        : 2026-11-17
// @version     : C++
// @Update time : 2026-12-23
// @Description : 录屏服务实现

#pragma once

#include <snapcove/SnapCoveRecordServiceInterface.h>
#include <snapcove/SnapCoveRecordTypes.h>

#include <QObject>
#include <QPointer>
#include <QRect>
#include <QTimer>
#include <QWidget>

#include <memory>

namespace snapcove
{

class SnapCoveCaptureServiceInterface;
class SnapCoveConfigServiceInterface;
class SnapCoveMultiTrackRecorder;
class SnapCovePlatformServiceInterface;
class SnapCoveRecordExportDialog;
class SnapCoveRecordWindow;
class SnapCoveTranslationInterface;

class SnapCoveRecordService final : public QObject, public SnapCoveRecordServiceInterface
{
    Q_OBJECT

  public:
    SnapCoveRecordService(SnapCovePlatformServiceInterface* platform,
                          SnapCoveCaptureServiceInterface* capture,
                          SnapCoveTranslationInterface* translation,
                          SnapCoveConfigServiceInterface* config, QObject* parent = nullptr);
    ~SnapCoveRecordService() override;

    bool isActive() const override;
    bool begin(const QRect& selectionPhysical, const QRect& selectionDip, qreal screenDpr,
               QString* error) override;
    void cancelActive() override;

    SnapCoveMultiTrackRecorder* recorder()
    {
        return snapCoveRecorder_.get();
    }

  private:
    void snapCoveCloseWindows();
    void snapCoveRegisterConfigSchema();
    QString snapCoveText(const QString& key, const QString& fallback) const;
    SnapCoveRecordConfig snapCoveLoadConfig() const;
    void snapCoveSaveConfig(const SnapCoveRecordConfig& config);
    void snapCoveStartCountdown();
    void snapCoveStartRecording();
    void snapCoveUpdateCameraPreview();
    void snapCovePositionCameraPreview();
    void snapCoveSuppressCameraPreview();
    void snapCoveHandleStopped();
    void snapCoveShowExportError(const QString& message);
    QString snapCoveQuickExportPath(const QString& extension) const;

    SnapCovePlatformServiceInterface* snapCovePlatform_ = nullptr;
    SnapCoveCaptureServiceInterface* snapCoveCapture_ = nullptr;
    SnapCoveTranslationInterface* snapCoveTranslation_ = nullptr;
    SnapCoveConfigServiceInterface* snapCoveConfig_ = nullptr;

    std::unique_ptr<SnapCoveMultiTrackRecorder> snapCoveRecorder_;
    QPointer<SnapCoveRecordWindow> snapCoveWindow_;
    QPointer<SnapCoveRecordExportDialog> snapCoveExportDialog_;
    QPointer<QWidget> snapCoveFrame_;
    QPointer<QWidget> snapCoveCameraPreview_;

    QRect snapCoveSelectionPhysical_;
    QRect snapCoveSelectionDip_;
    QString snapCoveLastExportPath_;
    qreal snapCoveScreenDpr_ = 1.0;
    bool snapCoveActive_ = false;
    bool snapCoveRecording_ = false;
    bool snapCoveCountingDown_ = false;
    bool snapCoveQuickExport_ = false;
    bool snapCoveCancelPending_ = false;
    bool snapCoveRecordingFailed_ = false;
    bool snapCoveCameraTrackKnown_ = false;
    bool snapCoveCameraTrackActive_ = false;
    bool snapCoveCameraPreviewLogged_ = false;
    bool snapCoveCameraPreviewSuppressed_ = false;
    QString snapCoveRecordingFailure_;
    int snapCoveCountdownRemaining_ = 0;
    QTimer snapCoveCountdownTimer_;
    QTimer snapCoveTopmostTimer_;
    QTimer snapCoveCameraPreviewTimer_;
    QTimer snapCoveCameraPreviewMoveTimer_;
};

}
