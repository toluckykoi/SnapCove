// @Author      ：幸运锦鲤
// @Time        : 2026-11-16
// @version     : C++
// @Update time : 2026-12-23
// @Description : 长截图服务实现

#pragma once

#include <snapcove/SnapCoveLongShotServiceInterface.h>
#include <snapcove/SnapCovePlatformServiceInterface.h>

#include <QElapsedTimer>
#include <QImage>
#include <QObject>
#include <QPoint>
#include <QPointer>
#include <QRect>
#include <QString>
#include <QThread>
#include <QTimer>
#include <QVector>

#include <atomic>
#include <memory>

namespace snapcove
{

QString snapCoveLongShotCancelActionId();

class SnapCoveCaptureServiceInterface;
class SnapCoveLongShotBar;
class SnapCoveLongShotFrame;
class SnapCoveLongShotPreview;
class SnapCoveLongShotStitcher;
class SnapCovePlatformServiceInterface;
class SnapCoveTranslationInterface;

struct SnapCoveLongShotWorkerState
{
    std::atomic<bool> alive{true};
    std::atomic<bool> running{false};
    std::atomic<bool> paused{false};
    std::atomic<quint64> stopGeneration{0};
};

class SnapCoveLongShotCaptureWorker final : public QObject
{
    Q_OBJECT

  public:
    explicit SnapCoveLongShotCaptureWorker(std::shared_ptr<SnapCoveCaptureServiceInterface> capture,
                                           std::shared_ptr<SnapCoveLongShotWorkerState> state,
                                           QObject* parent = nullptr);

  public slots:
    void snapCoveStart(quint64 generation, const SnapCoveLongShotRequest& request,
                       const QVector<QRect>& sessionExclusions,
                       std::shared_ptr<std::atomic<int>> directionHint,
                       std::shared_ptr<SnapCoveLongShotStitcher> stitcher);
    void snapCoveStop(quint64 generation);

  public:
    void snapCoveSetPaused(bool paused);

  signals:
    void snapCoveReady(quint64 generation);
    void snapCoveStartRejected(quint64 generation, const QString& reason);
    void snapCoveFrameProcessed(int status, int displacement, double score, int width, int height,
                                int frameCount, const QString& detail);
    void snapCoveCaptureError(const QString& error);
    void snapCovePreviewReady(const QImage& image);
    void snapCoveLimitReached(int width, int height);
    void snapCoveLoopExited(bool captureFailed, quint64 generation);

  private:
    void snapCoveProcessFrame(const QImage& grabbed);
    bool snapCoveMayCapture(quint64 generation) const;
    bool snapCoveSleepUnlessStopped(quint64 generation, int delayMs) const;
    bool snapCoveOwnerAlive() const;

    std::shared_ptr<SnapCoveCaptureServiceInterface> snapCoveCapture_;
    std::shared_ptr<SnapCoveLongShotWorkerState> snapCoveState_;
    SnapCoveLongShotRequest snapCoveRequest_;
    QVector<QRect> snapCoveSessionExclusions_;
    std::shared_ptr<std::atomic<int>> snapCoveDirectionHint_;
    std::shared_ptr<SnapCoveLongShotStitcher> snapCoveStitcher_;
    QImage snapCoveLastFrame_;
    QImage snapCoveLastGrayFrame_;
    QVector<qreal> snapCoveRowActivity_;
    QVector<qreal> snapCoveColumnActivity_;
    int snapCoveStaticMaskStreak_ = 0;
    int snapCoveFailureStreak_ = 0;
    int snapCoveCaptureFailureStreak_ = 0;
    bool snapCoveSearchNarrowed_ = false;
    bool snapCoveLastShiftStable_ = false;
    QElapsedTimer snapCovePreviewClock_;
};

class SnapCoveLongShotService final : public QObject, public SnapCoveLongShotServiceInterface
{
    Q_OBJECT

  public:
    SnapCoveLongShotService(SnapCovePlatformServiceInterface* platform,
                            std::shared_ptr<SnapCoveCaptureServiceInterface> capture,
                            SnapCoveTranslationInterface* translation, QObject* parent = nullptr);
    ~SnapCoveLongShotService() override;

    bool isActive() const override;
    bool begin(const SnapCoveLongShotRequest& request, SnapCoveLongShotCallback onFinished,
               QString* error) override;
    void cancelActive() override;
    void finishWithAction(SnapCoveLongShotAction action) override;
    void simulateManualWheel(int delta, const QPoint& physicalPoint);

  private:
    void snapCoveShowWindows();
    void snapCoveCloseWindows();
    void snapCoveEnsureControlsVisible(bool reposition);
    void snapCoveRaiseControls();
    void snapCoveRefreshSessionExclusions();
    void snapCoveStartLoop();
    void snapCoveStopLoop();
    void snapCoveTeardownLoop();
    void snapCoveTick();
    void snapCoveSendScroll(int direction = +1);
    bool snapCoveStitchFrame(const QImage& frame);
    void snapCoveRequestStableCapture();
    void snapCoveStablePoll();
    void snapCoveSettleWatchPoll();
    void snapCoveBeginSettleWatch();
    void snapCoveContinueAfterStitch();
    void snapCoveResolveScrollTarget();
    QImage snapCoveGrabSelection(QString* error);
    void snapCoveFinish(SnapCoveLongShotAction action);
    void snapCoveFinishWithError(const QString& error);
    bool snapCoveTargetStillValid() const;
    void snapCoveUpdateProgress(const QString& status = QString());
    void snapCoveSetHint(const QString& hint);
    QString snapCoveText(const QString& key, const QString& fallback) const;

    void snapCoveInstallWheelHook();
    void snapCoveUninstallWheelHook();
    void snapCoveUpdatePreview();
    void snapCoveRequestManualRestart();
    void snapCoveOnWheel(int delta, const QPoint& point, SnapCoveScrollAxis axis);
    void snapCoveFlushPendingWheel();
    void snapCoveScheduleStablePoll(int delayMs);
#if defined(Q_OS_WIN)
    void snapCoveRestoreCursor();
#endif

    void snapCoveStartManualWorker();
    bool snapCoveStopManualWorker();
    bool snapCoveRestartManualWorker();
    bool snapCovePrepareManualCaptureControls();
    void snapCoveRestoreManualCaptureControls();
    void snapCoveHandleWorkerResult(int status, int displacement, double score, int width,
                                    int height, int frameCount, const QString& detail);
    void snapCoveHandleWorkerCaptureError(const QString& error);

    SnapCovePlatformServiceInterface* snapCovePlatform_ = nullptr;
    std::shared_ptr<SnapCoveCaptureServiceInterface> snapCoveCaptureOwner_;
    SnapCoveCaptureServiceInterface* snapCoveCapture_ = nullptr;
    SnapCoveTranslationInterface* snapCoveTranslation_ = nullptr;

    std::shared_ptr<SnapCoveLongShotStitcher> snapCoveStitcher_;
    QPointer<SnapCoveLongShotFrame> snapCoveFrame_;
    QPointer<SnapCoveLongShotBar> snapCoveBar_;
    QPointer<SnapCoveLongShotPreview> snapCovePreview_;
    QElapsedTimer snapCovePreviewClock_;
    bool snapCovePreviewDirty_ = false;
    QVector<QRect> snapCoveSessionExclusionRects_;
    SnapCoveLongShotCallback snapCoveCallback_;
    SnapCoveLongShotRequest snapCoveRequest_;

    QTimer snapCoveTickTimer_;
    bool snapCoveActive_ = false;
    bool snapCoveRunning_ = false;
    bool snapCoveFinishing_ = false;
    int snapCoveScrollStrategy_ = 0;
    bool snapCoveHideDuringCapture_ = true;
    bool snapCoveBackendConfirmed_ = false;
    bool snapCoveCancelShortcutBound_ = false;
    bool snapCoveWheelHookInstalled_ = false;
    bool snapCoveWheelPending_ = false;
    QPoint snapCoveWheelPoint_;
    QTimer snapCoveWheelTimer_;
    QTimer snapCoveStableTimer_;
    QElapsedTimer snapCoveStableClock_;
    QTimer snapCoveSettleWatchTimer_;
    QTimer snapCoveUiGuardTimer_;
    QImage snapCoveStableSample_;
    QImage snapCoveLastFrame_;
    QImage snapCoveLastGrayFrame_;
    QVector<qreal> snapCoveRowActivity_;
    QVector<qreal> snapCoveColumnActivity_;
    bool snapCoveStableInFlight_ = false;
    int snapCoveStablePollMs_ = 40;
    int snapCoveManualDirectionHint_ = 0;
    QElapsedTimer snapCoveLastCaptureClock_;
    QElapsedTimer snapCoveWorkerUiClock_;
    quintptr snapCoveScrollTarget_ = 0;
    QPoint snapCoveScrollPoint_;
    int snapCoveConsecutiveFailures_ = 0;
    int snapCoveSettleBoostMs_ = 0;
    int snapCoveSameViewRetries_ = 0;
    bool snapCoveRetryCurrentView_ = false;
    int snapCoveConsecutiveIdle_ = 0;
    int snapCoveDuplicateStreak_ = 0;
    int snapCoveAdaptiveStepDip_ = 0;
    int snapCoveAutoDirection_ = 1;
    int snapCoveConsecutiveAppends_ = 0;
    int snapCovePixelsPerNotch_ = 0;
    int snapCoveNotchesSinceAppend_ = 0;
    int snapCoveManualFailureStreak_ = 0;
    bool snapCoveManualSearchNarrowed_ = false;
    bool snapCoveLastShiftStable_ = false;
    int snapCoveStaticMaskStreak_ = 0;
    bool snapCoveTrimWindowChrome_ = false;
    bool snapCoveWindowChromeTrimmed_ = false;
    int snapCoveChromeBandRows_ = 0;
    QImage snapCoveLastRawFrame_;
    bool snapCoveUiGuardLogged_ = false;
    bool snapCoveManualCaptureControlsPrepared_ = false;
    bool snapCoveManualBarHidden_ = false;
    bool snapCoveManualBarMoved_ = false;
    bool snapCoveManualBarWasVisible_ = false;
    QPoint snapCoveManualBarSavedPos_;
    bool snapCoveManualPreviewHidden_ = false;
    bool snapCoveManualPreviewWasVisible_ = false;
#if defined(Q_OS_WIN)
    bool snapCoveCursorParked_ = false;
    QPoint snapCoveSavedCursor_;
#endif

    QThread* snapCoveWorkerThread_ = nullptr;
    SnapCoveLongShotCaptureWorker* snapCoveWorker_ = nullptr;
    std::shared_ptr<SnapCoveLongShotWorkerState> snapCoveWorkerState_;
    std::shared_ptr<std::atomic<int>> snapCoveWheelDirectionHint_ =
        std::make_shared<std::atomic<int>>(0);
    std::atomic<bool> snapCoveManualWorkerActive_{false};
    std::atomic<bool> snapCoveManualRestartPending_{false};
    std::atomic<quint64> snapCoveManualWorkerGeneration_{0};
    bool snapCoveManualWorkerReady_ = false;
    bool snapCoveManualWorkerDetached_ = false;
    QElapsedTimer snapCoveManualWorkerReadyClock_;
    int snapCoveManualWorkerRestartCount_ = 0;
    int snapCoveManualWorkerResults_ = 0;
    int snapCoveWorkerWidth_ = 0;
    int snapCoveWorkerHeight_ = 0;
    int snapCoveWorkerFrameCount_ = 0;
};

}
