// @Author      ：幸运锦鲤
// @Time        : 2026-11-17
// @version     : C++
// @Update time : 2026-12-23
// @Description : 多轨道录制协调

#pragma once

#include <snapcove/SnapCoveRecordTypes.h>

#include <QElapsedTimer>
#include <QFile>
#include <QImage>
#include <QMutex>
#include <QObject>
#include <QRect>
#include <QString>
#include <QThread>

#include <atomic>
#include <memory>
#include <thread>

namespace snapcove
{

class SnapCoveCaptureServiceInterface;
class SnapCoveIntermediateTrackWriter;
class SnapCoveEventTrackWriter;
class SnapCoveAudioSegmentWriter;
class SnapCoveAudioCapture;
class SnapCoveCameraCapture;
class SnapCoveInputEventHook;

class SnapCoveMultiTrackRecorder final : public QObject
{
    Q_OBJECT

  public:
    explicit SnapCoveMultiTrackRecorder(SnapCoveCaptureServiceInterface* capture,
                                        QObject* parent = nullptr);
    ~SnapCoveMultiTrackRecorder() override;

    void setRecordArea(const QRect& selectionPhysical);
    void setRecordConfig(const SnapCoveRecordConfig& config);
    void setOverlayMask(const QRect& localRect, bool circular);

    bool startRecording(QString* error = nullptr);
    void pauseRecording();
    void resumeRecording();
    void stopRecording();

    bool isRecording() const;
    bool isPaused() const;
    qint64 elapsedMs() const;
    double actualFps() const;

    const SnapCoveRecordSession& session() const;
    const SnapCoveRecordConfig& config() const;
    const SnapCoveEventTrackWriter& eventTrack() const;
    QImage latestCameraFrame() const;

    bool exportToGif(const QString& path, int qualityLevel);
    bool exportToVideo(const QString& path, int qualityLevel);
    bool exportToVideoWithTrim(const QString& path, int qualityLevel, qint64 startMs, qint64 endMs);

    void cancelExport();

    bool isExporting() const;

  signals:
    void recordingStarted();
    void trackStatusesChanged(const QVector<SnapCoveRecordTrackStatus>& statuses);
    void recordingPaused();
    void recordingResumed();
    void recordingStopped();
    void recordingError(const QString& message);
    void recordingTick();

    void exportProgress(int percent, int stage);
    void exportFinished(bool ok, const QString& error);

  protected:
    void timerEvent(QTimerEvent* event) override;

  private:
    void snapCoveCaptureLoop();
    QImage snapCoveGrabRegion(QString* error) const;
    qint64 snapCoveTimelineNow() const;
    void snapCoveAccumulatePause();
    void snapCoveStoreCameraFrame(const QImage& frame, qint64 timestampMs);
    bool snapCoveFlushCameraTrack(QString* error);
    void snapCoveCleanupSessionDirectory();
    SnapCoveRecordConfig snapCoveConfigSnapshot() const;
    void snapCoveRunExport(const QString& path, int qualityLevel, qint64 startMs, qint64 endMs,
                           bool gif, int gifFps, bool playLoop);
    void snapCoveEnsureExportLaunched(std::thread& thread, std::atomic_bool& exporting,
                                      std::atomic_bool& cancel, bool threadStarted);

    SnapCoveCaptureServiceInterface* snapCoveCapture_ = nullptr;
    mutable QMutex snapCoveConfigMutex_;
    mutable QMutex snapCoveSelectionMutex_;
    SnapCoveRecordConfig snapCoveConfig_;
    QRect snapCoveSelection_;

    std::unique_ptr<SnapCoveIntermediateTrackWriter> snapCoveFrameWriter_;
    std::unique_ptr<SnapCoveEventTrackWriter> snapCoveEventTrack_;
    std::unique_ptr<SnapCoveAudioSegmentWriter> snapCoveMicWriter_;
    std::unique_ptr<SnapCoveAudioSegmentWriter> snapCoveSystemWriter_;
    std::unique_ptr<SnapCoveAudioCapture> snapCoveMicCapture_;
    std::unique_ptr<SnapCoveAudioCapture> snapCoveSystemCapture_;
    std::unique_ptr<SnapCoveCameraCapture> snapCoveCameraCapture_;
    std::unique_ptr<SnapCoveInputEventHook> snapCoveMouseHook_;
    std::unique_ptr<SnapCoveInputEventHook> snapCoveKeyboardHook_;

    std::thread snapCoveCaptureThread_;
    std::thread snapCoveCameraThread_;
    std::thread snapCoveExportThread_;
    std::atomic_bool snapCoveRecording_{false};
    std::atomic_bool snapCovePaused_{false};
    std::atomic_bool snapCoveStopping_{false};
    std::atomic_bool snapCoveTimelineStarted_{false};

    QElapsedTimer snapCoveWallClock_;
    std::atomic<qint64> snapCovePausedAccumMs_{0};
    std::atomic<qint64> snapCovePauseStartMs_{-1};

    QString snapCoveDirectory_;
    SnapCoveRecordSession snapCoveSession_;
    std::unique_ptr<QFile> snapCoveCameraFile_;
    QVector<SnapCoveCameraFrameEntry> snapCoveCameraEntries_;
    mutable QMutex snapCoveCameraMutex_;
    QImage snapCoveLatestCameraFrame_;
    bool snapCoveCameraWriteFailed_ = false;
    mutable QMutex snapCoveOverlayMaskMutex_;
    QRect snapCoveOverlayMask_;
    bool snapCoveOverlayMaskCircular_ = false;
    int snapCoveMicSampleRate_ = 0;
    int snapCoveMicChannels_ = 0;
    int snapCoveSystemSampleRate_ = 0;
    int snapCoveSystemChannels_ = 0;
    int snapCoveTimerId_ = 0;

    std::atomic<double> snapCoveActualFps_{0.0};

    std::atomic_bool snapCoveExporting_{false};
    std::atomic_bool snapCoveExportCancel_{false};

    static constexpr int snapCoveExportWatchdogIntervalMs = 1000;
    static constexpr qint64 snapCoveExportWatchdogTimeoutMs = 30000;
    int snapCoveExportWatchdogId_ = 0;
    qint64 snapCoveExportWatchdogStartMs_ = 0;
    qint64 snapCoveExportWatchdogLastProgressMs_ = 0;
};

}
