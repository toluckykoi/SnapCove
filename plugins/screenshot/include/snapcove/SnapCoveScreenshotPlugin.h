// @Author      ：幸运锦鲤
// @Time        : 2026-11-12
// @version     : C++
// @Update time : 2026-12-23
// @Description : 截图插件入口

#pragma once

#include <snapcove/SnapCoveCaptureTypes.h>
#include <snapcove/SnapCoveFileNaming.h>
#include <snapcove/SnapCoveHistoryTypes.h>
#include <snapcove/SnapCoveLongShotServiceInterface.h>
#include <snapcove/SnapCoveOverlayServiceInterface.h>
#include <snapcove/SnapCovePluginInterface.h>
#include <snapcove/SnapCoveRecordServiceInterface.h>
#include <snapcove/SnapCoveScreenshotTranslateFlow.h>

#include <QFutureWatcherBase>
#include <QImage>
#include <QRect>
#include <QString>
#include <QVariant>
#include <QVector>

#include <functional>
#include <memory>
#include <utility>

class QThreadPool;

namespace snapcove
{

class SnapCoveActionRegistryInterface;
class SnapCoveCaptureServiceInterface;
class SnapCoveConfigServiceInterface;
struct SnapCoveEditorRequest;
class SnapCoveEditorServiceInterface;
class SnapCoveEventBusInterface;
class SnapCoveHistoryServiceInterface;
class SnapCoveLoggerInterface;
class SnapCoveLongShotServiceInterface;
class SnapCoveLongShotFileWriter;
class SnapCoveOutputServiceInterface;
class SnapCoveOverlayServiceInterface;
class SnapCovePlatformServiceInterface;
class SnapCovePluginContext;
class SnapCoveTranslationInterface;

class SnapCoveScreenshotPlugin final : public SnapCovePluginInterface
{
  public:
    SnapCoveScreenshotPlugin();
    ~SnapCoveScreenshotPlugin() override;

    static SnapCovePluginManifest staticManifest();

    bool initialize(SnapCovePluginContext* context, QString* error) override;
    bool start(QString* error) override;
    bool stop(QString* error) override;
    void shutdown() noexcept override;

  private:
    enum class SnapCoveCapturePurpose
    {
        None,
        Region,
        FullDesktop,
        CurrentScreen,
        LongShot,
        Translate
    };

    struct SnapCoveCaptureTaskResult
    {
        QVector<SnapCoveCaptureFrame> frames;
        QString error;
        qint64 elapsedMs = 0;
    };

    bool snapCoveRegisterActions(QString* error);
    bool snapCoveRegisterConfig(QString* error);
    void snapCoveCaptureRegion();
    void snapCoveCaptureFullDesktop();
    void snapCoveCaptureCurrentScreen();
    void snapCoveCaptureLongShot();
    void snapCoveCaptureTranslate();
    bool snapCoveCanStartTranslateCapture(bool clearStale);
    void snapCoveHandleTranslateRetakeRequested(const QVariantMap& payload);
    void snapCoveBeginRecord(const QRect& selectionPhysical, const QRect& selectionDip, qreal dpr);
    void snapCoveBeginLongShot(const QRect& selectionPhysical, const QRect& selectionDip,
                               qreal screenDpr);
    void snapCoveHandleLongShotResult(const SnapCoveLongShotResult& result);
    void snapCoveSaveLongShotFile(const SnapCoveLongShotResult& result);
    void snapCoveOnLongShotFileWritten(const SnapCoveLongShotResult& result, const QString& format,
                                       bool ok, const QString& path, const QString& error);
    QString snapCoveLongShotQuickPath(const SnapCoveLongShotResult& result,
                                      const QString& format) const;
    void snapCoveScheduleCapture(const std::function<void()>& action);
    void snapCoveStartCapture(SnapCoveCapturePurpose purpose,
                              const SnapCoveCaptureOptions& options);
    void snapCoveFinishCapture(SnapCoveCapturePurpose purpose,
                               const SnapCoveCaptureTaskResult& result);
    void snapCoveCancelCapture();
    void snapCoveHandleOverlayResult(const SnapCoveOverlayResult& result);
    void snapCoveHandleTranslateOverlayResult(quint64 generation,
                                              const SnapCoveOverlayResult& result);
    void snapCoveDeliverImage(const QImage& image, const QString& source);
    bool snapCoveOpenEditor(const QImage& image, const QString& source);
    bool snapCoveOpenInlineEditor(const SnapCoveOverlayResult& result, const QString& source);
    bool snapCoveSwitchShotHistoryToOverlay(qint64 recordId);
    void snapCoveCopyImage(const QImage& image, const QString& source, const QString& logContext,
                           bool recordHistory = true);
    QString snapCoveAfterCaptureMode() const;
    bool snapCoveSaveImageWithDialog(const QImage& image, const QString& source);
    bool snapCoveQuickSaveImage(const QImage& image, const QString& source, QString* savedPath,
                                QString* error);
    void snapCoveRecordHistory(const QImage& image, const QString& source);
    bool snapCoveConfigBool(const char* key) const;
    SnapCoveOverlayOptions snapCoveBuildOverlayOptions() const;
    void snapCoveApplyShotHistoryOptions(SnapCoveEditorRequest& request) const;
    QVariant snapCoveConfigValue(const QString& key, const QVariant& fallback = {}) const;
    QVariant snapCoveRawConfigValue(const char* key, const QVariant& fallback = {}) const;
    QString snapCoveText(const QString& key, const QString& fallback) const;

    SnapCovePluginContext* snapCoveContext_ = nullptr;
    SnapCoveLoggerInterface* snapCoveLogger_ = nullptr;
    SnapCoveConfigServiceInterface* snapCoveConfig_ = nullptr;
    SnapCoveActionRegistryInterface* snapCoveActions_ = nullptr;
    SnapCoveCaptureServiceInterface* snapCoveCapture_ = nullptr;
    SnapCoveOverlayServiceInterface* snapCoveOverlay_ = nullptr;
    SnapCoveOutputServiceInterface* snapCoveOutput_ = nullptr;
    SnapCoveEditorServiceInterface* snapCoveEditor_ = nullptr;
    SnapCoveHistoryServiceInterface* snapCoveHistory_ = nullptr;
    SnapCovePlatformServiceInterface* snapCovePlatform_ = nullptr;
    SnapCoveTranslationInterface* snapCoveTranslation_ = nullptr;
    SnapCoveLongShotServiceInterface* snapCoveLongShot_ = nullptr;
    SnapCoveRecordServiceInterface* snapCoveRecord_ = nullptr;
    SnapCoveEventBusInterface* snapCoveEvents_ = nullptr;
    int snapCoveLongShotSubscription_ = -1;
    int snapCoveRecordSubscription_ = -1;
    int snapCoveTranslateRetakeSubscription_ = -1;
    std::unique_ptr<SnapCoveLongShotFileWriter> snapCoveLongShotWriter_;
    bool snapCoveRegionEditFlow_ = false;
    bool snapCoveKeepOverlayOnEditorClose_ = false;
    SnapCoveHistorySnapshot snapCovePendingSnapshot_;
    qint64 snapCovePendingShotRecordId_ = 0;
    bool snapCoveLongShotSelecting_ = false;
    SnapCoveTranslateSelectionState snapCoveTranslateSelection_;
    bool snapCoveStarted_ = false;
    class QTimer* snapCoveDelayTimer_ = nullptr;
    int snapCoveDelayRemaining_ = 0;
    std::function<void()> snapCoveDelayAction_;
    QFutureWatcherBase* snapCoveCaptureWatcher_ = nullptr;
    QThreadPool* snapCoveHistoryPool_ = nullptr;
    SnapCoveCapturePurpose snapCoveCapturePurpose_ = SnapCoveCapturePurpose::None;
    bool snapCoveCaptureCursorSet_ = false;
    void snapCoveCancelDelayedCapture();
    void snapCoveOnDelayTimeout();
};

}
