// @Author      ：幸运锦鲤
// @Time        : 2026-12-20
// @version     : C++
// @Update time : 2026-12-23
// @Description : 翻译插件入口

#pragma once

#include <snapcove/SnapCoveOcrTypes.h>
#include <snapcove/SnapCovePluginInterface.h>
#include <snapcove/SnapCoveTranslateTypes.h>

#include <QHash>
#include <QImage>
#include <QPointer>
#include <QString>
#include <QStringList>
#include <QVariantMap>

class QScreen;

namespace snapcove
{

class SnapCoveOcrService;
class SnapCovePluginContext;
class SnapCoveTranslateHost;
class SnapCoveTranslateService;
class SnapCoveTranslateWindow;

class SnapCoveTranslatePlugin final : public SnapCovePluginInterface
{
  public:
    SnapCoveTranslatePlugin() = default;
    ~SnapCoveTranslatePlugin() override;

    static SnapCovePluginManifest staticManifest();

    bool initialize(SnapCovePluginContext* context, QString* error) override;
    bool start(QString* error) override;
    bool stop(QString* error) override;
    void shutdown() noexcept override;

  private:
    bool snapCoveRegisterConfig(QString* error);
    bool snapCoveRegisterActions(QString* error);
    void snapCoveOpenTextWindow(const QString& initialText = {}, bool focus = true,
                                bool stayOnTop = false);
    void snapCoveOpenImageWindow(const QImage& image, const QString& source = {});
    void snapCoveStartInlineTranslation(const QString& requestId, const QImage& image,
                                        const QString& source, const QVariantMap& payload);
    void snapCoveHandleInlineServiceFinished(const SnapCoveTranslateResult& result);
    void snapCoveHandleInlineOcrFinished(const QString& jobId, quint64 generation,
                                         const SnapCoveOcrResult& result);
    void snapCoveHandleInlineOcrFailed(const QString& jobId, quint64 generation,
                                       const QString& error);
    void snapCoveStartInlineTextRequest(const QString& requestId);
    void snapCoveTryInlineFallback(const QString& requestId);
    void snapCoveFinishInlineTranslation(const QString& requestId, bool ok, const QImage& image,
                                         const QString& error);
    void snapCoveCancelInlineRequest(const QString& requestId);
    void snapCovePublishInlineResult(const QString& requestId, const QString& source, bool ok,
                                     const QImage& image, const QString& error);
    void snapCoveHandleImageRequested(const QVariantMap& payload);
    void snapCoveHandleTextRequested(const QVariantMap& payload);
    void snapCoveHandleRetakeResult(const QVariantMap& payload);
    void snapCoveHandleCaptureSessionStarted(const QVariantMap& payload);
    void snapCoveEnsureOcrService();
    void snapCoveTriggerSettings();
    bool snapCoveTriggerCapture();
    void snapCoveReloadWindows();
    SnapCoveTranslateHost* snapCoveTranslateHostForGeometry(const QRect& geometryDip);
    QString snapCoveText(const QString& key, const QString& fallback) const;

    SnapCovePluginContext* snapCoveContext_ = nullptr;
    SnapCoveTranslateService* snapCoveService_ = nullptr;
    SnapCoveOcrService* snapCoveOcrService_ = nullptr;
    QPointer<SnapCoveTranslateWindow> snapCoveTextWindow_;
    QHash<QString, QPointer<SnapCoveTranslateWindow>> snapCoveImageWindows_;
    QStringList snapCoveImageWindowOrder_;
    QHash<QScreen*, SnapCoveTranslateHost*> snapCoveTranslateHosts_;

    struct SnapCoveInlineTranslation
    {
        QString requestId;
        QString source;
        QImage image;
        SnapCoveOcrResult ocrResult;
        QString ocrJobId;
        quint64 ocrGeneration = 0;
        QString imageServiceRequestId;
        QString textServiceRequestId;
        QString sourceText;
        QString error;
        QString ocrError;
        QString sourceLanguage;
        QString targetLanguage;
        bool ocrFinished = false;
        bool imageAttempted = false;
        bool imageFinished = false;
        bool textAttempted = false;
        bool fallbackAttempted = false;
    };

    QHash<QString, SnapCoveInlineTranslation> snapCoveInlineRequests_;
    QHash<QString, QString> snapCoveInlineServiceRequests_;
    QHash<QString, QString> snapCoveInlineOcrJobs_;
    quint64 snapCoveInlineOcrGeneration_ = 0;
    int snapCoveImageSubscription_ = -1;
    int snapCoveTextSubscription_ = -1;
    int snapCoveRetakeResultSubscription_ = -1;
    int snapCoveCaptureSessionSubscription_ = -1;
    int snapCoveConfigObserver_ = -1;
    QString snapCovePendingRetakeToken_;
    bool snapCoveRetakeAccepted_ = false;
    bool snapCoveStarted_ = false;
};

} // namespace snapcove
