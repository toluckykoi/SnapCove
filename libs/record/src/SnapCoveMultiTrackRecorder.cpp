// @Author      ：幸运锦鲤
// @Time        : 2026-11-17
// @version     : C++
// @Update time : 2026-12-23
// @Description : 多轨道录制协调实现

#include <snapcove/SnapCoveMultiTrackRecorder.h>

#include <QDebug>
#include <snapcove/SnapCoveAudioCapture.h>
#include <snapcove/SnapCoveAudioSegmentWriter.h>
#include <snapcove/SnapCoveCameraCapture.h>
#include <snapcove/SnapCoveCaptureServiceInterface.h>
#include <snapcove/SnapCoveCoordinateMapper.h>
#include <snapcove/SnapCoveEventTrack.h>
#include <snapcove/SnapCoveGifExporter.h>
#include <snapcove/SnapCoveInputEventHook.h>
#include <snapcove/SnapCoveIntermediateTrack.h>
#include <snapcove/SnapCoveLog.h>
#include <snapcove/SnapCoveMemory.h>
#include <snapcove/SnapCoveVideoExporter.h>

#include <QBuffer>
#include <QTimerEvent>

#if defined(Q_OS_WIN)
#include <objbase.h>
#include <timeapi.h>
#include <windows.h>
#endif
#include <QDateTime>
#include <QDir>
#include <QFileInfo>
#include <QImage>
#include <QPainter>

#include <QFile>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <memory>
#include <thread>

namespace snapcove
{

namespace
{

void snapCoveRemoveSessionDirectory(const QString& directory)
{
    if (directory.isEmpty())
    {
        return;
    }
    const QFileInfo info(directory);
    const QString directoryPath = QDir::cleanPath(info.absoluteFilePath());
    const QString tempRoot = QDir::cleanPath(QDir::tempPath());
    if (info.fileName().startsWith(QStringLiteral("SnapCove-record-")) &&
        QDir::cleanPath(info.absolutePath()) == tempRoot)
    {
        QDir(directoryPath).removeRecursively();
    }
}

}

SnapCoveMultiTrackRecorder::SnapCoveMultiTrackRecorder(SnapCoveCaptureServiceInterface* capture,
                                                       QObject* parent)
    : QObject(parent), snapCoveCapture_(capture), snapCoveEventTrack_(new SnapCoveEventTrackWriter),
      snapCoveMicWriter_(new SnapCoveAudioSegmentWriter(QStringLiteral("microphone"))),
      snapCoveSystemWriter_(new SnapCoveAudioSegmentWriter(QStringLiteral("system"))),
      snapCoveMicCapture_(new SnapCoveAudioCapture),
      snapCoveSystemCapture_(new SnapCoveAudioCapture),
      snapCoveCameraCapture_(new SnapCoveCameraCapture)
{
    qRegisterMetaType<SnapCoveRecordTrackStatus>("snapcove::SnapCoveRecordTrackStatus");
    qRegisterMetaType<QVector<SnapCoveRecordTrackStatus>>(
        "QVector<snapcove::SnapCoveRecordTrackStatus>");
}

SnapCoveMultiTrackRecorder::~SnapCoveMultiTrackRecorder()
{
    if (snapCoveRecording_.load())
    {
        stopRecording();
    }
    snapCoveExportCancel_.store(true);
    if (snapCoveExportThread_.joinable())
    {
        snapCoveExportThread_.join();
    }
    snapCoveCleanupSessionDirectory();
}

void SnapCoveMultiTrackRecorder::snapCoveCleanupSessionDirectory()
{
    snapCoveRemoveSessionDirectory(snapCoveDirectory_);
    snapCoveDirectory_.clear();
    setOverlayMask(QRect(), false);
    {
        QMutexLocker locker(&snapCoveCameraMutex_);
        snapCoveLatestCameraFrame_ = QImage();
    }
}

void SnapCoveMultiTrackRecorder::setRecordArea(const QRect& selectionPhysical)
{
    QMutexLocker locker(&snapCoveSelectionMutex_);
    snapCoveSelection_ = selectionPhysical;
}

void SnapCoveMultiTrackRecorder::setRecordConfig(const SnapCoveRecordConfig& config)
{
    QMutexLocker locker(&snapCoveConfigMutex_);
    snapCoveConfig_ = config;
}

void SnapCoveMultiTrackRecorder::setOverlayMask(const QRect& localRect, bool circular)
{
    QMutexLocker locker(&snapCoveOverlayMaskMutex_);
    snapCoveOverlayMask_ = localRect.normalized();
    snapCoveOverlayMaskCircular_ = circular;
}

SnapCoveRecordConfig SnapCoveMultiTrackRecorder::snapCoveConfigSnapshot() const
{
    QMutexLocker locker(&snapCoveConfigMutex_);
    return snapCoveConfig_;
}

bool SnapCoveMultiTrackRecorder::isRecording() const
{
    return snapCoveRecording_.load();
}

bool SnapCoveMultiTrackRecorder::isPaused() const
{
    return snapCovePaused_.load();
}

qint64 SnapCoveMultiTrackRecorder::elapsedMs() const
{
    return snapCoveTimelineNow();
}

double SnapCoveMultiTrackRecorder::actualFps() const
{
    return snapCoveActualFps_;
}

void SnapCoveMultiTrackRecorder::cancelExport()
{
    snapCoveExportCancel_.store(true);
}

const SnapCoveRecordSession& SnapCoveMultiTrackRecorder::session() const
{
    return snapCoveSession_;
}

const SnapCoveRecordConfig& SnapCoveMultiTrackRecorder::config() const
{
    return snapCoveConfig_;
}

const SnapCoveEventTrackWriter& SnapCoveMultiTrackRecorder::eventTrack() const
{
    return *snapCoveEventTrack_;
}

qint64 SnapCoveMultiTrackRecorder::snapCoveTimelineNow() const
{
    if (!snapCoveWallClock_.isValid())
    {
        return 0;
    }
    const qint64 now = snapCoveWallClock_.elapsed();
    const qint64 pauseStart = snapCovePauseStartMs_.load();
    const qint64 paused = snapCovePausedAccumMs_.load() + (pauseStart >= 0 ? now - pauseStart : 0);
    return std::max<qint64>(0, now - paused);
}

void SnapCoveMultiTrackRecorder::snapCoveAccumulatePause()
{
    const qint64 pauseStart = snapCovePauseStartMs_.load();
    if (pauseStart >= 0 && snapCoveWallClock_.isValid())
    {
        snapCovePausedAccumMs_.fetch_add(snapCoveWallClock_.elapsed() - pauseStart);
        snapCovePauseStartMs_.store(-1);
    }
}

QImage SnapCoveMultiTrackRecorder::snapCoveGrabRegion(QString* error) const
{
    if (!snapCoveCapture_)
    {
        if (error)
        {
            *error = QStringLiteral("采集服务不可用");
        }
        return {};
    }
    QRect selection;
    {
        QMutexLocker locker(&snapCoveSelectionMutex_);
        selection = snapCoveSelection_;
    }
    SnapCoveCaptureOptions options;
    options.includeCursor = false;
    options.requireFreshFrame = false;
    options.keepLatest = true;
    options.timeoutMs = 120;
    const QVector<SnapCoveScreenInfo> screens = snapCoveCapture_->screens();
    QVector<SnapCoveScreenInfo> relevantScreens;
    for (const SnapCoveScreenInfo& screen : screens)
    {
        if (screen.geometryPx.intersects(selection))
        {
            relevantScreens.append(screen);
        }
    }
    const QVector<SnapCoveCaptureFrame> frames =
        relevantScreens.isEmpty()
            ? snapCoveCapture_->captureAll(options, error)
            : snapCoveCapture_->captureScreens(relevantScreens, options, error);
    if (frames.isEmpty())
    {
        return {};
    }
    QString composeError;
    QImage grabbed =
        SnapCoveCoordinateMapper::composeSelection(frames, selection, nullptr, &composeError);
    if (!grabbed.isNull())
    {
        QRect mask;
        bool circular = false;
        {
            QMutexLocker locker(&snapCoveOverlayMaskMutex_);
            mask = snapCoveOverlayMask_;
            circular = snapCoveOverlayMaskCircular_;
        }
        if (!mask.isEmpty())
        {
            mask = mask.intersected(QRect(QPoint(0, 0), grabbed.size()));
            if (!mask.isEmpty())
            {
                QPainter painter(&grabbed);
                painter.setRenderHint(QPainter::Antialiasing, true);
                painter.setPen(Qt::NoPen);
                painter.setBrush(Qt::black);
                if (circular)
                {
                    painter.drawEllipse(mask);
                }
                else
                {
                    painter.drawRect(mask);
                }
            }
        }
    }
    if (grabbed.isNull() && error)
    {
        *error = composeError.isEmpty() ? QStringLiteral("选区不在任何屏幕内") : composeError;
    }
    return grabbed;
}

bool SnapCoveMultiTrackRecorder::startRecording(QString* error)
{
    if (snapCoveRecording_.load())
    {
        if (error)
        {
            *error = QStringLiteral("录制已在进行中");
        }
        return false;
    }
    if (snapCoveExporting_.load())
    {
        if (error)
        {
            *error = QStringLiteral("导出进行中，无法开始录制");
        }
        return false;
    }
    QRect selection;
    {
        QMutexLocker locker(&snapCoveSelectionMutex_);
        selection = snapCoveSelection_;
    }
    if (selection.width() < 8 || selection.height() < 8)
    {
        if (error)
        {
            *error = QStringLiteral("录制选区太小");
        }
        return false;
    }
    selection.setWidth(selection.width() & ~1);
    selection.setHeight(selection.height() & ~1);
    const SnapCoveRecordConfig startConfig = snapCoveConfigSnapshot();
    if (startConfig.fps < 1 || startConfig.fps > 120)
    {
        if (error)
        {
            *error = QStringLiteral("录制帧率无效");
        }
        return false;
    }
    {
        QMutexLocker locker(&snapCoveSelectionMutex_);
        snapCoveSelection_ = selection;
    }

    const QString previousDirectory = snapCoveDirectory_;
    snapCoveDirectory_ =
        QDir(QDir::tempPath())
            .filePath(
                QStringLiteral("SnapCove-record-%1").arg(QDateTime::currentMSecsSinceEpoch()));
    if (!QDir().mkpath(snapCoveDirectory_))
    {
        snapCoveDirectory_ = previousDirectory;
        if (error)
        {
            *error = QStringLiteral("无法创建录制目录");
        }
        return false;
    }

    snapCoveEventTrack_->clear();
    snapCoveMicWriter_->reset();
    snapCoveSystemWriter_->reset();
    snapCoveCameraFile_.reset();
    snapCoveCameraEntries_.clear();
    setOverlayMask(QRect(), false);
    snapCoveLatestCameraFrame_ = QImage();
    snapCoveCameraWriteFailed_ = false;
    snapCoveMicSampleRate_ = 0;
    snapCoveMicChannels_ = 0;
    snapCoveSystemSampleRate_ = 0;
    snapCoveSystemChannels_ = 0;
    snapCoveTimelineStarted_.store(false);
    snapCoveSession_ = SnapCoveRecordSession{};
    snapCoveSession_.rect = snapCoveSelection_;

    snapCoveFrameWriter_.reset(new SnapCoveIntermediateTrackWriter);
    QString storeError;
    if (!snapCoveFrameWriter_->open(snapCoveDirectory_, snapCoveSelection_.size(), startConfig.fps,
                                    startConfig.qualityLevel, startConfig.hardwareAcceleration,
                                    &storeError))
    {
        snapCoveFrameWriter_.reset();
        const QString failedDirectory = snapCoveDirectory_;
        snapCoveDirectory_ = previousDirectory;
        snapCoveRemoveSessionDirectory(failedDirectory);
        if (error)
        {
            *error = storeError;
        }
        return false;
    }
    if (previousDirectory != snapCoveDirectory_)
    {
        snapCoveRemoveSessionDirectory(previousDirectory);
    }
    snapCovePaused_.store(false);

    QVector<SnapCoveRecordTrackStatus> trackStatuses;
    const auto addTrackStatus =
        [&trackStatuses](SnapCoveRecordTrack track, bool active, const QString& detail = QString())
    {
        SnapCoveRecordTrackStatus status;
        status.track = track;
        status.requested = true;
        status.active = active;
        status.detail = detail;
        trackStatuses.append(status);
    };

    if (startConfig.recordMicrophone)
    {
        int rate = 48000;
        int channels = 2;
        QString audioError;
        const bool segmentStarted =
            snapCoveMicWriter_->startSegment(snapCoveDirectory_, 0, rate, channels, &audioError);
        const bool captureStarted =
            segmentStarted &&
            snapCoveMicCapture_->start(
                SnapCoveAudioCapture::Source::Microphone,
                [this](const qint16* samples, int frames, int channels)
                {
                    if (!snapCoveTimelineStarted_.load() || snapCovePaused_.load())
                    {
                        return;
                    }
                    if (!snapCoveMicWriter_->isOpen())
                    {
                        return;
                    }
                    if (!snapCoveMicWriter_->writeSamples(samples, frames, channels))
                    {
                        SNAPCOVE_LOG_WARN(logcategory::Capture,
                                          QStringLiteral("麦克风音频样本写入失败"));
                    }
                },
                &rate, &channels, &audioError);
        if (captureStarted)
        {
            snapCoveMicWriter_->updateFormat(rate, channels);
            snapCoveMicSampleRate_ = rate;
            snapCoveMicChannels_ = channels;
            SnapCoveAudioCapture::saveAndBoostMicrophoneVolume(&audioError);
            if (!audioError.isEmpty())
            {
                SNAPCOVE_LOG_INFO(logcategory::Capture, audioError);
            }
            addTrackStatus(SnapCoveRecordTrack::Microphone, true);
        }
        else
        {
            const QString reason = segmentStarted ? QStringLiteral("音频采集启动失败")
                                                  : QStringLiteral("音频分段写入初始化失败");
            const QString detail =
                audioError.isEmpty() ? reason : QStringLiteral("%1: %2").arg(reason, audioError);
            SNAPCOVE_LOG_WARN(logcategory::Capture, QStringLiteral("麦克风不可用: %1").arg(detail));
            addTrackStatus(SnapCoveRecordTrack::Microphone, false, detail);
        }
    }
    if (startConfig.recordSystemAudio)
    {
        int rate = 48000;
        int channels = 2;
        QString audioError;
        const bool segmentStarted =
            snapCoveSystemWriter_->startSegment(snapCoveDirectory_, 0, rate, channels, &audioError);
        const bool captureStarted =
            segmentStarted &&
            snapCoveSystemCapture_->start(
                SnapCoveAudioCapture::Source::SystemAudio,
                [this](const qint16* samples, int frames, int channels)
                {
                    if (!snapCoveTimelineStarted_.load() || snapCovePaused_.load())
                    {
                        return;
                    }
                    if (!snapCoveSystemWriter_->isOpen())
                    {
                        return;
                    }
                    if (!snapCoveSystemWriter_->writeSamples(samples, frames, channels))
                    {
                        SNAPCOVE_LOG_WARN(logcategory::Capture,
                                          QStringLiteral("系统音频样本写入失败"));
                    }
                },
                &rate, &channels, &audioError);
        if (captureStarted)
        {
            snapCoveSystemWriter_->updateFormat(rate, channels);
            snapCoveSystemSampleRate_ = rate;
            snapCoveSystemChannels_ = channels;
            addTrackStatus(SnapCoveRecordTrack::SystemAudio, true);
        }
        else
        {
            const QString reason = segmentStarted ? QStringLiteral("音频采集启动失败")
                                                  : QStringLiteral("音频分段写入初始化失败");
            const QString detail =
                audioError.isEmpty() ? reason : QStringLiteral("%1: %2").arg(reason, audioError);
            SNAPCOVE_LOG_WARN(logcategory::Capture,
                              QStringLiteral("系统音频不可用: %1").arg(detail));
            addTrackStatus(SnapCoveRecordTrack::SystemAudio, false, detail);
        }
    }

    snapCovePausedAccumMs_.store(0);
    snapCovePauseStartMs_.store(-1);
    snapCoveWallClock_.start();
    snapCoveRecording_.store(true);
    snapCovePaused_.store(false);
    snapCoveStopping_.store(false);
    snapCoveTimelineStarted_.store(true);
    snapCoveActualFps_.store(0.0);

    if (startConfig.cameraEnabled)
    {
        QSize actual;
        QString cameraError;
        if (!snapCoveCameraCapture_->start(startConfig.cameraDeviceIndex, QSize(640, 480), &actual,
                                           &cameraError))
        {
            SNAPCOVE_LOG_WARN(logcategory::Capture,
                              QStringLiteral("摄像头不可用: %1").arg(cameraError));
            addTrackStatus(SnapCoveRecordTrack::Camera, false, cameraError);
        }
        else
        {
            SNAPCOVE_LOG_INFO(logcategory::Capture,
                              QStringLiteral("摄像头已启动: %1x%2")
                                  .arg(actual.isValid() ? actual.width() : 0)
                                  .arg(actual.isValid() ? actual.height() : 0));
            snapCoveCameraThread_ = std::thread(
                [this]
                {
                    bool loggedFrame = false;
                    while (snapCoveRecording_.load() && !snapCoveStopping_.load())
                    {
                        QImage frame;
                        qint64 timestamp = 0;
                        if (!snapCovePaused_.load() &&
                            snapCoveCameraCapture_->latestFrame(&frame, &timestamp) &&
                            !frame.isNull())
                        {
                            if (!loggedFrame)
                            {
                                loggedFrame = true;
                                SNAPCOVE_LOG_INFO(logcategory::Capture,
                                                  QStringLiteral("摄像头首帧已就绪: %1x%2")
                                                      .arg(frame.width())
                                                      .arg(frame.height()));
                            }
                            snapCoveStoreCameraFrame(frame, snapCoveTimelineNow());
                        }
                        std::this_thread::sleep_for(std::chrono::milliseconds(66));
                    }
                });
            addTrackStatus(SnapCoveRecordTrack::Camera, true);
        }
    }

    if (startConfig.recordMouse)
    {
        snapCoveMouseHook_ = std::make_unique<SnapCoveInputEventHook>();
        QString hookError;
        const auto mouseSink = [this](const SnapCoveTrackEvent& event)
        {
            if (snapCovePaused_.load() || snapCoveStopping_.load())
            {
                return;
            }
            SnapCoveTrackEvent stamped = event;
            stamped.timestampMs = snapCoveTimelineNow();
            snapCoveEventTrack_->append(stamped);
        };
        if (!snapCoveMouseHook_->installMouse(mouseSink, &hookError))
        {
            SNAPCOVE_LOG_WARN(logcategory::Capture,
                              QStringLiteral("鼠标事件钩子安装失败: %1").arg(hookError));
            snapCoveMouseHook_.reset();
            addTrackStatus(SnapCoveRecordTrack::Mouse, false, hookError);
        }
        else
        {
            addTrackStatus(SnapCoveRecordTrack::Mouse, true);
        }
    }
    if (startConfig.recordKeyboard)
    {
        snapCoveKeyboardHook_ = std::make_unique<SnapCoveInputEventHook>();
        QString hookError;
        const auto keySink = [this](const SnapCoveTrackEvent& event)
        {
            if (snapCovePaused_.load() || snapCoveStopping_.load())
            {
                return;
            }
            SnapCoveTrackEvent stamped = event;
            stamped.timestampMs = snapCoveTimelineNow();
            snapCoveEventTrack_->append(stamped);
        };
        if (!snapCoveKeyboardHook_->installKeyboard(keySink, &hookError))
        {
            SNAPCOVE_LOG_WARN(logcategory::Capture,
                              QStringLiteral("键盘事件钩子安装失败: %1").arg(hookError));
            snapCoveKeyboardHook_.reset();
            addTrackStatus(SnapCoveRecordTrack::Keyboard, false, hookError);
        }
        else
        {
            addTrackStatus(SnapCoveRecordTrack::Keyboard, true);
        }
    }

    snapCoveCaptureThread_ = std::thread(&SnapCoveMultiTrackRecorder::snapCoveCaptureLoop, this);

    snapCoveTimerId_ = startTimer(200);

    emit recordingStarted();
    emit trackStatusesChanged(trackStatuses);
    return true;
}

void SnapCoveMultiTrackRecorder::pauseRecording()
{
    if (!snapCoveRecording_.load() || snapCovePaused_.load())
    {
        return;
    }
    snapCovePaused_.store(true);
    snapCoveMicWriter_->finishSegment();
    snapCoveSystemWriter_->finishSegment();
    snapCovePauseStartMs_.store(snapCoveWallClock_.isValid() ? snapCoveWallClock_.elapsed() : -1);
    emit recordingPaused();
}

void SnapCoveMultiTrackRecorder::resumeRecording()
{
    if (!snapCoveRecording_.load() || !snapCovePaused_.load())
    {
        return;
    }
    snapCoveAccumulatePause();
    const qint64 resumeOffset = elapsedMs();
    QString audioError;
    if (snapCoveMicCapture_ && snapCoveMicCapture_->isRunning())
    {
        const QVector<SnapCoveAudioSegment> segments = snapCoveMicWriter_->segments();
        const SnapCoveAudioSegment last =
            segments.isEmpty() ? SnapCoveAudioSegment{} : segments.last();
        const int rate = snapCoveMicSampleRate_ > 0
                             ? snapCoveMicSampleRate_
                             : (last.sampleRate > 0 ? last.sampleRate : 48000);
        const int channels = snapCoveMicChannels_ > 0 ? snapCoveMicChannels_
                                                      : (last.channels > 0 ? last.channels : 2);
        if (snapCoveMicWriter_->startSegment(snapCoveDirectory_, resumeOffset, rate, channels,
                                             &audioError))
        {
            snapCoveMicWriter_->updateFormat(rate, channels);
        }
    }
    if (snapCoveSystemCapture_ && snapCoveSystemCapture_->isRunning())
    {
        const QVector<SnapCoveAudioSegment> segments = snapCoveSystemWriter_->segments();
        const SnapCoveAudioSegment last =
            segments.isEmpty() ? SnapCoveAudioSegment{} : segments.last();
        const int rate = snapCoveSystemSampleRate_ > 0
                             ? snapCoveSystemSampleRate_
                             : (last.sampleRate > 0 ? last.sampleRate : 48000);
        const int channels = snapCoveSystemChannels_ > 0 ? snapCoveSystemChannels_
                                                         : (last.channels > 0 ? last.channels : 2);
        if (snapCoveSystemWriter_->startSegment(snapCoveDirectory_, resumeOffset, rate, channels,
                                                &audioError))
        {
            snapCoveSystemWriter_->updateFormat(rate, channels);
        }
    }
    snapCovePaused_.store(false);
    emit recordingResumed();
}

void SnapCoveMultiTrackRecorder::stopRecording()
{
    if (!snapCoveRecording_.load())
    {
        return;
    }
    snapCoveStopping_.store(true);
    snapCoveAccumulatePause();

    if (snapCoveCaptureThread_.joinable())
    {
        snapCoveCaptureThread_.join();
    }
    if (snapCoveCameraThread_.joinable())
    {
        snapCoveCameraThread_.join();
    }
    snapCoveCameraCapture_->stop();

    snapCoveMouseHook_.reset();
    snapCoveKeyboardHook_.reset();

    snapCoveMicCapture_->stop();
    snapCoveSystemCapture_->stop();
    snapCoveMicWriter_->finishSegment();
    snapCoveSystemWriter_->finishSegment();
    SnapCoveAudioCapture::restoreMicrophoneVolume();

    QString storeError;
    if (snapCoveFrameWriter_)
    {
        snapCoveFrameWriter_->finish(&storeError);
        if (!storeError.isEmpty())
        {
            SNAPCOVE_LOG_WARN(logcategory::Capture,
                              QStringLiteral("无损帧容器收尾失败: %1").arg(storeError));
        }
    }

    QString mouseError;
    QString keyboardError;
    snapCoveEventTrack_->writeMouseJson(snapCoveDirectory_, 0, &mouseError);
    snapCoveEventTrack_->writeKeyboardJson(snapCoveDirectory_, 0, &keyboardError);
    if (!mouseError.isEmpty() || !keyboardError.isEmpty())
    {
        SNAPCOVE_LOG_WARN(logcategory::Capture,
                          QStringLiteral("事件轨落盘失败: 鼠标=%1 键盘=%2")
                              .arg(mouseError.isEmpty() ? QStringLiteral("-") : mouseError)
                              .arg(keyboardError.isEmpty() ? QStringLiteral("-") : keyboardError));
    }

    QString cameraError;
    if (!snapCoveFlushCameraTrack(&cameraError))
    {
        SNAPCOVE_LOG_WARN(logcategory::Capture,
                          QStringLiteral("摄像头轨收尾失败: %1").arg(cameraError));
    }
    {

        QMutexLocker locker(&snapCoveCameraMutex_);
        snapCoveCameraEntries_.clear();
        snapCoveCameraEntries_.squeeze();
        snapCoveLatestCameraFrame_ = QImage();
    }

    snapCoveSession_.directory = snapCoveDirectory_;
    snapCoveSession_.rect = snapCoveSelection_;
    snapCoveSession_.frameSize = snapCoveSelection_.size();
    snapCoveSession_.durationMs = elapsedMs();
    snapCoveSession_.wallDurationMs =
        snapCoveWallClock_.isValid() ? snapCoveWallClock_.elapsed() : 0;
    snapCoveSession_.logicalFrames =
        snapCoveFrameWriter_ ? int(snapCoveFrameWriter_->logicalCount()) : 0;
    snapCoveSession_.physicalFrames =
        snapCoveFrameWriter_ ? int(snapCoveFrameWriter_->physicalCount()) : 0;
    snapCoveSession_.microphoneSegments = snapCoveMicWriter_->segments();
    snapCoveSession_.systemAudioSegments = snapCoveSystemWriter_->segments();

    if (snapCoveTimerId_ != 0)
    {
        killTimer(snapCoveTimerId_);
        snapCoveTimerId_ = 0;
    }
    snapCoveRecording_.store(false);

    snapCoveTrimProcessMemory();
    emit recordingStopped();
}

void SnapCoveMultiTrackRecorder::snapCoveCaptureLoop()
{
#if defined(Q_OS_WIN)
    const bool timerResolutionRaised = timeBeginPeriod(1) == TIMERR_NOERROR;
#endif
    const SnapCoveRecordConfig captureConfig = snapCoveConfigSnapshot();
    const qint64 frameIntervalUs =
        std::max<qint64>(1, qint64(1000000.0 / double(captureConfig.fps)));
    QString grabError;
    int grabFailures = 0;
    int writeFailures = 0;
    qint64 grabTotalMs = 0;
    qint64 encodeTotalMs = 0;
    int measuredFrames = 0;
    qint64 previousFrameStartUs = -1;

    while (!snapCoveStopping_.load())
    {
        const auto frameStart = std::chrono::steady_clock::now();
        const qint64 frameStartUs =
            std::chrono::duration_cast<std::chrono::microseconds>(frameStart.time_since_epoch())
                .count();
        if (snapCovePaused_.load())
        {
            previousFrameStartUs = -1;
            std::this_thread::sleep_for(std::chrono::milliseconds(20));
            continue;
        }

        grabError.clear();
        const auto grabStart = std::chrono::steady_clock::now();
        QImage frame = snapCoveGrabRegion(&grabError);
        const auto grabEnd = std::chrono::steady_clock::now();
        if (frame.isNull())
        {
            ++grabFailures;
            if (grabFailures > 30)
            {
                snapCoveStopping_.store(true);
                QMetaObject::invokeMethod(
                    this,
                    [this] { emit recordingError(QStringLiteral("屏幕采集连续失败，录制已停止")); },
                    Qt::QueuedConnection);
                break;
            }
        }
        else
        {
            grabFailures = 0;
            const qint64 timeline = snapCoveTimelineNow();
            QString writeError;
            if (snapCoveFrameWriter_->appendFrame(frame, timeline, &writeError) < 0)
            {
                ++writeFailures;
                SNAPCOVE_LOG_WARN(logcategory::Capture,
                                  QStringLiteral("无损帧写入失败: %1").arg(writeError));
                if (writeFailures > 30)
                {
                    snapCoveStopping_.store(true);
                    QMetaObject::invokeMethod(
                        this, [this]
                        { emit recordingError(QStringLiteral("录屏帧写入连续失败，录制已停止")); },
                        Qt::QueuedConnection);
                    break;
                }
            }
            else
            {
                writeFailures = 0;
            }
            const auto encodeEnd = std::chrono::steady_clock::now();
            grabTotalMs +=
                std::chrono::duration_cast<std::chrono::milliseconds>(grabEnd - grabStart).count();
            encodeTotalMs +=
                std::chrono::duration_cast<std::chrono::milliseconds>(encodeEnd - grabEnd).count();
            ++measuredFrames;
            if (measuredFrames == 60 || measuredFrames % 300 == 0)
            {
                SNAPCOVE_LOG_INFO(logcategory::Capture,
                                  QStringLiteral("录屏采帧耗时: 抓屏=%1ms 编码=%2ms 平均帧率=%3fps")
                                      .arg(double(grabTotalMs) / measuredFrames, 0, 'f', 1)
                                      .arg(double(encodeTotalMs) / measuredFrames, 0, 'f', 1)
                                      .arg(measuredFrames * 1000.0 /
                                               std::max<qint64>(1, snapCoveWallClock_.elapsed()),
                                           0, 'f', 1));
            }
        }

        const auto frameWorkEnd = std::chrono::steady_clock::now();
        const double instant = previousFrameStartUs >= 0 && frameStartUs > previousFrameStartUs
                                   ? 1000000.0 / double(frameStartUs - previousFrameStartUs)
                                   : 0.0;
        previousFrameStartUs = frameStartUs;
        const double previousFps = snapCoveActualFps_.load();
        if (instant > 0.0)
        {
            snapCoveActualFps_.store(previousFps > 0.0 ? previousFps * 0.9 + instant * 0.1
                                                       : instant);
        }

        const qint64 spentUs =
            std::chrono::duration_cast<std::chrono::microseconds>(frameWorkEnd - frameStart)
                .count();
        if (spentUs < frameIntervalUs)
        {
            std::this_thread::sleep_for(std::chrono::microseconds(frameIntervalUs - spentUs));
        }
    }
#if defined(Q_OS_WIN)
    if (timerResolutionRaised)
    {
        timeEndPeriod(1);
    }
#endif
}

void SnapCoveMultiTrackRecorder::snapCoveStoreCameraFrame(const QImage& frame, qint64 timestampMs)
{
    QMutexLocker locker(&snapCoveCameraMutex_);
    snapCoveLatestCameraFrame_ = frame;
    if (snapCoveCameraWriteFailed_)
    {
        return;
    }
    if (!snapCoveCameraEntries_.isEmpty() &&
        timestampMs - snapCoveCameraEntries_.last().timestampMs < 66)
    {
        return;
    }
    QByteArray jpeg;
    QBuffer buffer(&jpeg);
    if (!buffer.open(QIODevice::WriteOnly) || !frame.save(&buffer, "JPEG", 85) || jpeg.isEmpty())
    {
        SNAPCOVE_LOG_WARN(logcategory::Capture, QStringLiteral("摄像头帧 JPEG 编码失败"));
        return;
    }

    if (!snapCoveCameraFile_)
    {
        snapCoveCameraFile_ = std::make_unique<QFile>(
            QDir(snapCoveDirectory_).filePath(QStringLiteral("camera_record.dat")));
        if (!snapCoveCameraFile_->open(QIODevice::WriteOnly | QIODevice::Truncate))
        {
            snapCoveCameraFile_.reset();
            snapCoveCameraWriteFailed_ = true;
            SNAPCOVE_LOG_WARN(logcategory::Capture, QStringLiteral("摄像头轨文件打开失败"));
            return;
        }
        const qint64 zeroCount = 0;
        const bool headerOk =
            snapCoveCameraFile_->write("SLCM", 4) == 4 &&
            snapCoveCameraFile_->write(reinterpret_cast<const char*>(&zeroCount),
                                       sizeof(zeroCount)) == qint64(sizeof(zeroCount));
        if (!headerOk)
        {
            snapCoveCameraWriteFailed_ = true;
            const QString path = snapCoveCameraFile_->fileName();
            snapCoveCameraFile_->close();
            snapCoveCameraFile_.reset();
            QFile::remove(path);
            SNAPCOVE_LOG_WARN(logcategory::Capture, QStringLiteral("摄像头轨头写入失败"));
            return;
        }
        snapCoveCameraEntries_.clear();
    }

    SnapCoveCameraFrameEntry entry;
    entry.timestampMs = timestampMs;
    entry.offset = snapCoveCameraFile_->pos() + sizeof(SnapCoveCameraFrameEntry);
    entry.size = jpeg.size();
    entry.width = frame.width();
    entry.height = frame.height();
    const qint64 entryBytes = snapCoveCameraFile_->write(reinterpret_cast<const char*>(&entry),
                                                         sizeof(SnapCoveCameraFrameEntry));
    const qint64 jpegBytes = snapCoveCameraFile_->write(jpeg);
    if (entryBytes != qint64(sizeof(SnapCoveCameraFrameEntry)) ||
        jpegBytes != qint64(jpeg.size()) || snapCoveCameraFile_->error() != QFileDevice::NoError)
    {
        snapCoveCameraWriteFailed_ = true;
        snapCoveCameraEntries_.clear();
        const QString path = snapCoveCameraFile_->fileName();
        snapCoveCameraFile_->close();
        snapCoveCameraFile_.reset();
        QFile::remove(path);
        SNAPCOVE_LOG_WARN(logcategory::Capture, QStringLiteral("摄像头轨帧写入失败，已停止写入"));
        return;
    }
    snapCoveCameraEntries_.append(entry);
}

QImage SnapCoveMultiTrackRecorder::latestCameraFrame() const
{
    QMutexLocker locker(&snapCoveCameraMutex_);
    return snapCoveLatestCameraFrame_;
}

bool SnapCoveMultiTrackRecorder::snapCoveFlushCameraTrack(QString* error)
{
    QMutexLocker locker(&snapCoveCameraMutex_);
    if (snapCoveCameraWriteFailed_)
    {
        const QString path = snapCoveCameraFile_ ? snapCoveCameraFile_->fileName() : QString();
        snapCoveCameraEntries_.clear();
        snapCoveCameraFile_.reset();
        if (!path.isEmpty())
        {
            QFile::remove(path);
        }
        if (error)
        {
            *error = QStringLiteral("摄像头轨写入失败，轨道已丢弃");
        }
        return false;
    }
    if (!snapCoveCameraFile_)
    {
        return snapCoveCameraEntries_.isEmpty();
    }

    const qint64 count = snapCoveCameraEntries_.size();
    SNAPCOVE_LOG_INFO(logcategory::Capture, QStringLiteral("摄像头轨收尾: %1 帧").arg(count));
    const bool countWritten = snapCoveCameraFile_->seek(4) &&
                              snapCoveCameraFile_->write(reinterpret_cast<const char*>(&count),
                                                         sizeof(count)) == qint64(sizeof(count));
    const bool flushed = snapCoveCameraFile_->flush();
    const bool ok = countWritten && flushed && snapCoveCameraFile_->error() == QFileDevice::NoError;
    if (!ok && error)
    {
        *error = QStringLiteral("摄像头轨写入失败");
    }
    snapCoveCameraFile_->close();
    snapCoveCameraFile_.reset();
    return ok;
}

bool SnapCoveMultiTrackRecorder::isExporting() const
{
    return snapCoveExporting_.load();
}

void SnapCoveMultiTrackRecorder::snapCoveEnsureExportLaunched(std::thread& thread,
                                                              std::atomic_bool& exporting,
                                                              std::atomic_bool& cancel,
                                                              bool threadStarted)
{
    Q_UNUSED(thread)
    Q_UNUSED(exporting)
    Q_UNUSED(cancel)
    if (!threadStarted)
    {
        return;
    }
    if (snapCoveExportWatchdogId_ != 0)
    {
        killTimer(snapCoveExportWatchdogId_);
    }
    snapCoveExportWatchdogStartMs_ = QDateTime::currentMSecsSinceEpoch();
    snapCoveExportWatchdogLastProgressMs_ = snapCoveExportWatchdogStartMs_;
    snapCoveExportWatchdogId_ = startTimer(snapCoveExportWatchdogIntervalMs);
}

void SnapCoveMultiTrackRecorder::timerEvent(QTimerEvent* event)
{
    if (snapCoveExportWatchdogId_ == event->timerId())
    {
        const qint64 now = QDateTime::currentMSecsSinceEpoch();
        if (!snapCoveExporting_.load())
        {
            killTimer(snapCoveExportWatchdogId_);
            snapCoveExportWatchdogId_ = 0;
            return;
        }
        if (now - snapCoveExportWatchdogLastProgressMs_ >= snapCoveExportWatchdogTimeoutMs)
        {
            qWarning() << "SnapCoveMultiTrackRecorder: export watchdog timeout, cancelling export";
            snapCoveExportCancel_.store(true);
        }
        return;
    }
    if (snapCoveRecording_.load())
    {
        emit recordingTick();
    }
}

bool SnapCoveMultiTrackRecorder::exportToGif(const QString& path, int qualityLevel)
{
    if (snapCoveExporting_.load() || snapCoveRecording_.load())
    {
        return false;
    }
    snapCoveExporting_.store(true);
    snapCoveExportCancel_.store(false);
    const bool playLoop = snapCoveConfigSnapshot().gifPlayLoop;
    const qint64 duration = snapCoveSession_.durationMs;
    if (snapCoveExportThread_.joinable())
    {
        snapCoveExportThread_.join();
    }
    snapCoveExportThread_ =
        std::thread([this, path, qualityLevel, playLoop, duration]
                    { snapCoveRunExport(path, qualityLevel, 0, duration, true, 0, playLoop); });
    snapCoveEnsureExportLaunched(snapCoveExportThread_, snapCoveExporting_, snapCoveExportCancel_,
                                 snapCoveExportThread_.joinable());
    return snapCoveExporting_.load();
}

bool SnapCoveMultiTrackRecorder::exportToVideo(const QString& path, int qualityLevel)
{
    return exportToVideoWithTrim(path, qualityLevel, 0, snapCoveSession_.durationMs);
}

bool SnapCoveMultiTrackRecorder::exportToVideoWithTrim(const QString& path, int qualityLevel,
                                                       qint64 startMs, qint64 endMs)
{
    if (snapCoveExporting_.load() || snapCoveRecording_.load())
    {
        return false;
    }
    const qint64 sessionDuration = snapCoveSession_.durationMs;
    if (sessionDuration <= 0)
    {
        return false;
    }
    const qint64 clampedStart = qBound<qint64>(0, startMs, sessionDuration);
    const qint64 clampedEnd = qBound<qint64>(0, endMs, sessionDuration);
    if (clampedEnd <= clampedStart)
    {
        return false;
    }
    snapCoveExporting_.store(true);
    snapCoveExportCancel_.store(false);
    if (snapCoveExportThread_.joinable())
    {
        snapCoveExportThread_.join();
    }
    snapCoveExportThread_ = std::thread(
        [this, path, qualityLevel, clampedStart, clampedEnd]
        { snapCoveRunExport(path, qualityLevel, clampedStart, clampedEnd, false, 0, true); });
    snapCoveEnsureExportLaunched(snapCoveExportThread_, snapCoveExporting_, snapCoveExportCancel_,
                                 snapCoveExportThread_.joinable());
    return snapCoveExporting_.load();
}

void SnapCoveMultiTrackRecorder::snapCoveRunExport(const QString& path, int qualityLevel,
                                                   qint64 startMs, qint64 endMs, bool gif,
                                                   int gifFps, bool playLoop)
{
    const SnapCoveRecordConfig recordConfig = snapCoveConfigSnapshot();
    struct SnapCoveExportCom
    {
        bool initialized = false;
        SnapCoveExportCom()
        {
#if defined(Q_OS_WIN)
            initialized = SUCCEEDED(CoInitializeEx(nullptr, COINIT_MULTITHREADED));
#endif
        }
        ~SnapCoveExportCom()
        {
#if defined(Q_OS_WIN)
            if (initialized)
            {
                CoUninitialize();
            }
#endif
        }
    } exportCom;

    QString error;
    const auto progress = [this](int percent, int stage)
    {
        QMetaObject::invokeMethod(
            this,
            [this, percent, stage]
            {
                snapCoveExportWatchdogLastProgressMs_ = QDateTime::currentMSecsSinceEpoch();
                emit exportProgress(percent, stage);
            },
            Qt::QueuedConnection);
        return !snapCoveExportCancel_.load();
    };
    const auto cancelled = [this] { return snapCoveExportCancel_.load(); };

    bool ok = false;
    if (gif)
    {
        ok = SnapCoveGifExporter::exportGif(path, qualityLevel, playLoop, gifFps, snapCoveSession_,
                                            *snapCoveEventTrack_, recordConfig, progress, cancelled,
                                            &error);
    }
    else
    {
        ok = SnapCoveVideoExporter::exportVideo(path, qualityLevel, recordConfig, snapCoveSession_,
                                                *snapCoveEventTrack_, startMs, endMs, progress,
                                                cancelled, &error);
    }

    const QString message = error;
    const bool succeeded = ok;
    QMetaObject::invokeMethod(
        this,
        [this, succeeded, message]
        {
            if (snapCoveExportWatchdogId_ != 0)
            {
                killTimer(snapCoveExportWatchdogId_);
                snapCoveExportWatchdogId_ = 0;
            }
            snapCoveExporting_.store(false);
            emit exportFinished(succeeded, message);
        },
        Qt::QueuedConnection);
}

}
