// @Author      ：幸运锦鲤
// @Time        : 2026-12-20
// @version     : C++
// @Update time : 2026-12-23
// @Description : 翻译服务实现与请求处理

#pragma once

#include <snapcove/SnapCoveTranslateTypes.h>

#include <QDateTime>
#include <QHash>
#include <QNetworkAccessManager>
#include <QObject>
#include <QPointer>
#include <QUrl>
#include <QVariant>
#include <QVector>

#include <functional>
#include <memory>

class QNetworkReply;
class QNetworkRequest;
class QTimer;

namespace snapcove
{

class SnapCoveConfigServiceInterface;

struct SnapCoveTranslateRequest
{
    QString requestId;
    QString text;
    QImage image;
    QString sourceLanguage = QStringLiteral("auto");
    QString targetLanguage = QStringLiteral("auto");
    QString provider;
    QString scene = QStringLiteral("general");
};

class SnapCoveTranslateService final : public QObject
{
    Q_OBJECT

  public:
    explicit SnapCoveTranslateService(SnapCoveConfigServiceInterface* config,
                                      QObject* parent = nullptr);
    ~SnapCoveTranslateService() override;

    QString snapCoveRequestText(const SnapCoveTranslateRequest& request);
    QString snapCoveRequestImage(const SnapCoveTranslateRequest& request);
    void snapCoveCancel(const QString& requestId);
    void snapCoveCancelAll();

    SnapCoveTranslateProvider snapCoveProvider() const;
    QString snapCoveProviderName() const;
    bool snapCoveProviderConfigured(QString* reason = nullptr) const;
    bool snapCoveProviderConfiguredFor(SnapCoveTranslateProvider provider,
                                       QString* reason = nullptr) const;
    int snapCoveTimeoutMs(SnapCoveTranslateKind kind) const;

  signals:
    void snapCoveFinished(const snapcove::SnapCoveTranslateResult& result);
    void snapCoveProgress(const QString& requestId, const QString& stage);

  private:
    struct RequestState;
    struct AuthState;

    void snapCoveDispatch(const std::shared_ptr<RequestState>& state);
    void snapCoveArmTimeout(const std::shared_ptr<RequestState>& state);
    void snapCoveSendNetwork(const std::shared_ptr<RequestState>& state,
                             const QNetworkRequest& request, const QByteArray& body,
                             const QByteArray& contentType);
    void snapCoveFinish(const std::shared_ptr<RequestState>& state, bool ok,
                        const SnapCoveTranslateResult& result, const QString& error = {});
    void snapCoveRequestCloud(const std::shared_ptr<RequestState>& state);
    QString snapCoveCloudAuthScope() const;
    void snapCoveSyncCloudAuthScope();
    void snapCoveEnsureCloudAuth(const std::function<void()>& ready,
                                 const std::function<void(const QString&)>& failed,
                                 bool forceRefresh = false);
    void snapCoveStartCloudLogin();
    void snapCoveStartCloudRefresh();
    void snapCoveHandleCloudAuthReply(QNetworkReply* reply, bool refresh);
    void snapCoveResolveCloudAuth(const QString& error = {});
    void snapCoveOnConfigChanged(const QString& key, const QVariant& value);
    void snapCoveFailCloudRequestsForConfigChange();
    int snapCoveRemainingAuthTimeoutMs() const;

    QString snapCoveConfigString(const char* key, const QString& fallback = {}) const;
    bool snapCoveConfigBool(const char* key, bool fallback = false) const;
    int snapCoveConfigInt(const char* key, int fallback = 0) const;
    QString snapCoveSanitizeText(QString text) const;
    QUrl snapCoveConfiguredBaseUrl(const char* key, const QString& fallback,
                                   QString* error = nullptr) const;
    QByteArray snapCovePrepareImage(const QImage& image, int maxBytes, QString* error) const;
    bool snapCoveBuildYoudaoText(const std::shared_ptr<RequestState>& state,
                                 QNetworkRequest* request, QByteArray* body);
    bool snapCoveBuildYoudaoImage(const std::shared_ptr<RequestState>& state,
                                  QNetworkRequest* request, QByteArray* body);
    bool snapCoveBuildBaiduText(const std::shared_ptr<RequestState>& state,
                                QNetworkRequest* request, QByteArray* body);
    bool snapCoveBuildBaiduImage(const std::shared_ptr<RequestState>& state,
                                 QNetworkRequest* request, QByteArray* body);
    bool snapCoveBuildCloud(const std::shared_ptr<RequestState>& state, QNetworkRequest* request,
                            QByteArray* body);
    void snapCoveParseResponse(const std::shared_ptr<RequestState>& state,
                               const QByteArray& responseBody, int httpStatus,
                               const QString& networkError);

    SnapCoveConfigServiceInterface* snapCoveConfig_ = nullptr;
    QNetworkAccessManager snapCoveNetwork_;
    QHash<QString, std::shared_ptr<RequestState>> snapCoveRequests_;
    QHash<QNetworkReply*, QString> snapCoveReplyRequests_;
    std::unique_ptr<AuthState> snapCoveAuth_;
    int snapCoveConfigObserver_ = -1;
};

} // namespace snapcove
