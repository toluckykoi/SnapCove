// @Author      ：幸运锦鲤
// @Time        : 2026-11-12
// @version     : C++
// @Update time : 2026-12-23
// @Description : 贴图插件入口

#pragma once

#include <snapcove/SnapCoveCaptureTypes.h>
#include <snapcove/SnapCoveOcrTypes.h>
#include <snapcove/SnapCovePinStore.h>
#include <snapcove/SnapCovePluginApi.h>
#include <snapcove/SnapCovePluginInterface.h>

#include <QColor>
#include <QFutureWatcherBase>
#include <QHash>
#include <QImage>
#include <QPoint>
#include <QRect>
#include <QSet>
#include <QString>
#include <QStringList>
#include <QVector>

class QScreen;
class QTimer;

namespace snapcove
{

class SnapCovePinHost;
class SnapCovePinWindow;
class SnapCovePluginContext;
class SnapCoveOcrService;

struct SnapCovePinCreateSpec
{
    QImage baseImage;
    QImage displayImage;
    QString annotationJson;
    QRect geometryDip;
    QString groupId;
    QString kind = QStringLiteral("image");
    QString title;
    QString sourceText;
    QString filePath;
    QString animationPath;
};

class SnapCovePinPlugin final : public SnapCovePluginInterface
{
  public:
    SnapCovePinPlugin() = default;
    ~SnapCovePinPlugin() override;

    static SnapCovePluginManifest staticManifest();

    bool initialize(SnapCovePluginContext* context, QString* error) override;
    bool start(QString* error) override;
    bool stop(QString* error) override;
    void shutdown() noexcept override;

  private:
    struct SnapCovePinCaptureTaskResult
    {
        QVector<SnapCoveCaptureFrame> frames;
        QString error;
        qint64 elapsedMs = 0;
    };

    void snapCovePinRegion();
    void snapCoveStartPinRegionOverlay(const QVector<SnapCoveCaptureFrame>& frames,
                                       qint64 captureElapsedMs);
    void snapCoveCancelCaptureTask();
    void snapCoveCreatePinFromFreshCapture(const QImage& fallback,
                                           const QRect& selectionPhysical,
                                           const QRect& geometryDip);
    void snapCovePinClipboard();
    void snapCovePinFiles();
    void snapCoveToggleAll();
    void snapCoveRestoreLastClosed();
    void snapCoveShowGroupMenu();
    void snapCoveCloseAll();
    void snapCoveDisableMouseThroughAll();

    bool snapCoveAddWindow(const SnapCovePinRecord& record, const QImage& baseImage,
                           const QImage& displayImage, bool animateFade = false);
    void snapCoveCreatePin(const SnapCovePinCreateSpec& spec);
    void snapCoveAddPinsFromMime(const QImage& image, const QStringList& files, const QString& text,
                                 const QPoint& dropGlobalPos, bool hasImage);
    void snapCoveRemovePin(const QString& id, bool rememberClosed);
    void snapCoveDestroyPin(const QString& id);
    void snapCoveDeleteAllWindows();
    SnapCovePinHost* snapCovePinHostForGeometry(const QRect& geometryDip);
    void snapCoveApplyGroupFilter();

    void snapCoveCopyPin(const QString& id);
    void snapCoveCopyPinText(const QString& id);
    void snapCoveSavePin(const QString& id);
    void snapCoveQuickSavePin(const QString& id);
    void snapCovePrintPin(const QString& id);
    void snapCoveOpenPinFile(const QString& id);
    void snapCoveAnnotatePin(const QString& id);
    void snapCoveTranslatePin(const QString& id);
    void snapCoveShowContextMenu(const QString& id, const QPoint& globalPos);
    void snapCoveEditTitle(const QString& id);
    void snapCoveHideOtherPins(const QString& id);
    void snapCoveSwitchToNextPin(const QString& id);
    void snapCoveMoveToGroup(const QString& id, const QString& groupId);
    void snapCoveSetActiveGroup(const QString& groupId);
    QStringList snapCoveGroupIds() const;

    void snapCoveScheduleAutoOcr(const QString& id, int delayMs = 500);
    void snapCoveEnqueueAutoOcr(const QString& id);
    void snapCoveProcessAutoOcrQueue();
    void snapCoveFinishOcr(const QString& id);
    void snapCoveCancelOcr(const QString& id);
    bool snapCoveRequestOcr(const QString& id, bool force);
    void snapCoveApplyOcrResult(const QString& id, const snapcove::SnapCoveOcrResult& result);
    void snapCoveOcrReady(bool ready, const QString& message);
    void snapCoveOcrFailed(const QString& id, const QString& error, bool userRequested);

    QImage snapCoveRenderTextPin(const QString& text) const;
    QImage snapCoveRenderColorPin(const QColor& color) const;
    QImage snapCoveRenderFilePin(const QString& path) const;

    bool snapCoveRegisterConfig(QString* error);
    bool snapCoveConfigBool(const QString& key, bool fallback) const;
    int snapCoveConfigInt(const QString& key, int fallback) const;
    qreal snapCoveConfigDouble(const QString& key, qreal fallback) const;
    QString snapCoveConfigString(const QString& key, const QString& fallback) const;

    bool snapCoveWritePinImages(SnapCovePinRecord* record, const QImage& baseImage,
                                const QImage& displayImage);
    void snapCovePersistNewPinImages(const QString& id, const QImage& baseImage,
                                     const QImage& displayImage, const QString& animationSource,
                                     const QString& animationName);
    void snapCoveFlushImageWrites();
    void snapCoveSyncRecord(const QString& id);
    void snapCoveScheduleSave();
    void snapCoveSaveNow();
    bool snapCoveLoadDocument();
    void snapCoveScheduleRestore();
    void snapCoveRestoreNextPin();

    QRect snapCoveGeometryForImage(const QImage& image, const QPoint& positionDip, bool useCursor,
                                   int cascadeIndex) const;
    QString snapCoveText(const QString& key, const QString& fallback) const;
    QString snapCoveGroupName(const QString& groupId) const;
    void snapCoveToast(const QString& key, const QString& fallback) const;

    SnapCovePluginContext* snapCoveContext_ = nullptr;
    SnapCovePinStore* snapCoveStore_ = nullptr;
    SnapCoveOcrService* snapCoveOcrService_ = nullptr;
    QTimer* snapCoveSaveTimer_ = nullptr;
    QObject* snapCoveTaskContext_ = nullptr;
    QVector<QFutureWatcherBase*> snapCovePinImageWrites_;
    QFutureWatcherBase* snapCoveCaptureWatcher_ = nullptr;
    QFutureWatcherBase* snapCoveRecaptureWatcher_ = nullptr;
    bool snapCoveCaptureCursorSet_ = false;

    QHash<QString, SnapCovePinRecord> snapCoveRecords_;
    QHash<QString, SnapCovePinWindow*> snapCoveWindows_;
    QHash<QScreen*, SnapCovePinHost*> snapCovePinHosts_;
    QHash<QString, quint64> snapCoveOcrGenerations_;
    QStringList snapCoveOcrAutoQueue_;
    QString snapCoveOcrInFlight_;
    QSet<QString> snapCoveOcrUserRequested_;
    QSet<QString> snapCoveOcrCopyWhenDone_;
    QVector<SnapCovePinRecord> snapCoveClosed_;
    QVector<SnapCovePinRecord> snapCovePendingRestore_;
    int snapCoveRestoreIndex_ = 0;
    int snapCoveRestoredCount_ = 0;
    QString snapCoveActiveGroupId_;
    int snapCoveEventSubscription_ = -1;
    int snapCoveCreatedCount_ = 0;
    bool snapCoveStarted_ = false;
};

}
