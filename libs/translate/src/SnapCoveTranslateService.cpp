// @Author      ：幸运锦鲤
// @Time        : 2026-12-20
// @version     : C++
// @Update time : 2026-12-23
// @Description : 翻译服务实现与请求处理

#include <snapcove/SnapCoveTranslateService.h>

#include <snapcove/SnapCoveConfigServiceInterface.h>

#include <QBuffer>
#include <QCryptographicHash>
#include <QElapsedTimer>
#include <QImageWriter>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonValue>
#include <QHostAddress>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QPainter>
#include <QRandomGenerator>
#include <QRegularExpression>
#include <QTimer>
#include <QUuid>
#include <QUrlQuery>

#include <algorithm>
#include <cmath>
#include <utility>

namespace snapcove
{

namespace
{

constexpr int snapCoveMaxImageWidth = 8000;
constexpr int snapCoveMaxImageHeight = 30000;
constexpr qint64 snapCoveMaxResponseBytes = 32 * 1024 * 1024;
constexpr qint64 snapCoveMaxAuthResponseBytes = 1024 * 1024;

QString snapCoveJsonString(const QJsonValue& value)
{
    if (value.isString())
    {
        return value.toString();
    }
    if (value.isDouble())
    {
        return QString::number(value.toInteger());
    }
    return {};
}

int snapCoveJsonInt(const QJsonValue& value, int fallback = -1)
{
    if (value.isDouble())
    {
        return value.toInt(fallback);
    }
    bool ok = false;
    const int parsed = value.toString().toInt(&ok);
    return ok ? parsed : fallback;
}

QString snapCoveMd5Hex(const QByteArray& data)
{
    return QString::fromLatin1(QCryptographicHash::hash(data, QCryptographicHash::Md5).toHex());
}

QString snapCoveMd5Hex(const QString& text)
{
    return snapCoveMd5Hex(text.toUtf8());
}

QString snapCoveSha256Hex(const QString& text)
{
    return QString::fromLatin1(
        QCryptographicHash::hash(text.toUtf8(), QCryptographicHash::Sha256).toHex());
}

QString snapCoveYoudaoTruncate(const QString& text)
{
    const QVector<uint> codepoints = text.toUcs4();
    if (codepoints.size() <= 20)
    {
        return text;
    }
    return QString::fromUcs4(reinterpret_cast<const char32_t*>(codepoints.constData()), 10) +
           QString::number(codepoints.size()) +
           QString::fromUcs4(
               reinterpret_cast<const char32_t*>(codepoints.constData() + codepoints.size() - 10),
               10);
}

QJsonObject snapCoveResponseData(const QJsonObject& root)
{
    const QJsonValue data = root.value(QStringLiteral("data"));
    return data.isObject() ? data.toObject() : root;
}

QString snapCoveResponseError(const QJsonObject& root, const QByteArray& raw, int httpStatus)
{
    Q_UNUSED(raw)
    QString message = root.value(QStringLiteral("message")).toString();
    if (message.isEmpty())
    {
        message = root.value(QStringLiteral("error_msg")).toString();
    }
    if (message.isEmpty())
    {
        message = root.value(QStringLiteral("errorMsg")).toString();
    }
    if (message.isEmpty())
    {
        const QString code = snapCoveJsonString(root.value(QStringLiteral("code")));
        if (!code.isEmpty())
        {
            message = QStringLiteral("翻译服务错误码 %1").arg(code);
        }
    }
    if (message.isEmpty())
    {
        message = httpStatus > 0 ? QStringLiteral("HTTP %1").arg(httpStatus)
                                 : QStringLiteral("网络请求失败");
    }
    return message;
}

QString snapCoveYoudaoErrorHint(const QString& code)
{
    if (code == QLatin1String("108"))
    {
        return QStringLiteral(
            "应用 ID 无效或未授权，请核对有道应用 ID（appKey）与应用密钥是否匹配，"
            "并确认应用已开通所请求的翻译服务");
    }
    if (code == QLatin1String("101"))
    {
        return QStringLiteral("缺少必填参数");
    }
    if (code == QLatin1String("102"))
    {
        return QStringLiteral("不支持的语言类型");
    }
    if (code == QLatin1String("103"))
    {
        return QStringLiteral("翻译文本过长");
    }
    if (code == QLatin1String("104"))
    {
        return QStringLiteral("不支持的 API 类型");
    }
    if (code == QLatin1String("105"))
    {
        return QStringLiteral("不支持的签名类型");
    }
    if (code == QLatin1String("106"))
    {
        return QStringLiteral("不支持的响应类型");
    }
    if (code == QLatin1String("110"))
    {
        return QStringLiteral("该应用未开通所请求的翻译服务，请在有道智云控制台开通");
    }
    if (code == QLatin1String("111"))
    {
        return QStringLiteral("开发者账号无效");
    }
    if (code == QLatin1String("112"))
    {
        return QStringLiteral("请求的服务无效");
    }
    if (code == QLatin1String("113"))
    {
        return QStringLiteral("请求文本不能为空");
    }
    if (code == QLatin1String("202"))
    {
        return QStringLiteral("签名校验失败，请检查有道应用密钥是否正确");
    }
    if (code == QLatin1String("203"))
    {
        return QStringLiteral("当前 IP 不在应用的可访问 IP 白名单内");
    }
    if (code == QLatin1String("205"))
    {
        return QStringLiteral("请求的应用 ID 与接口不匹配");
    }
    if (code == QLatin1String("206"))
    {
        return QStringLiteral("时间戳无效，请校准本机系统时间");
    }
    if (code == QLatin1String("207"))
    {
        return QStringLiteral("请求被判定为重放，请稍后重试");
    }
    if (code == QLatin1String("301"))
    {
        return QStringLiteral("辞典查询失败");
    }
    if (code == QLatin1String("302"))
    {
        return QStringLiteral("翻译查询失败");
    }
    if (code == QLatin1String("303"))
    {
        return QStringLiteral("有道服务端异常，请稍后重试");
    }
    if (code == QLatin1String("401"))
    {
        return QStringLiteral("账户已欠费，请在有道智云控制台充值后重试");
    }
    if (code == QLatin1String("411") || code == QLatin1String("412"))
    {
        return QStringLiteral("访问频率受限，请稍后重试");
    }
    return QString();
}

QString snapCoveBaiduErrorHint(const QString& code)
{
    if (code == QLatin1String("52001"))
    {
        return QStringLiteral("请求超时，请重试");
    }
    if (code == QLatin1String("52002"))
    {
        return QStringLiteral("百度服务端系统错误，请重试");
    }
    if (code == QLatin1String("52003"))
    {
        return QStringLiteral("未授权用户，请核对百度 App ID 与密钥是否正确");
    }
    if (code == QLatin1String("54000"))
    {
        return QStringLiteral("必填参数为空");
    }
    if (code == QLatin1String("54001"))
    {
        return QStringLiteral("签名校验失败，请核对百度 App ID 与密钥是否正确");
    }
    if (code == QLatin1String("54003"))
    {
        return QStringLiteral("访问频率受限，请稍后重试");
    }
    if (code == QLatin1String("54004"))
    {
        return QStringLiteral("账户余额不足，请充值后重试");
    }
    if (code == QLatin1String("54005"))
    {
        return QStringLiteral("长文本请求过于频繁，请稍后重试");
    }
    if (code == QLatin1String("58000"))
    {
        return QStringLiteral("当前 IP 不在应用的可访问 IP 白名单内");
    }
    if (code == QLatin1String("58001"))
    {
        return QStringLiteral("译文语言方向不支持");
    }
    if (code == QLatin1String("58002"))
    {
        return QStringLiteral("服务当前已关闭，请确认服务状态");
    }
    if (code == QLatin1String("90107"))
    {
        return QStringLiteral("认证未通过或未生效，请确认应用已开通对应服务");
    }
    return QString();
}

QString snapCoveProviderLabel(const QString& provider)
{
    const QString normalized = provider.trimmed().toLower();
    if (normalized == QLatin1String("youdao"))
    {
        return QStringLiteral("有道翻译");
    }
    if (normalized == QLatin1String("baidu"))
    {
        return QStringLiteral("百度翻译");
    }
    return normalized;
}

QString snapCoveProviderErrorHint(const QString& provider, const QString& code)
{
    const QString normalized = provider.trimmed().toLower();
    if (normalized == QLatin1String("youdao"))
    {
        return snapCoveYoudaoErrorHint(code);
    }
    if (normalized == QLatin1String("baidu"))
    {
        return snapCoveBaiduErrorHint(code);
    }
    return QString();
}

QString snapCoveCloudErrorMessage(const QJsonObject& root, const QByteArray& raw, int httpStatus)
{
    const QString code = snapCoveJsonString(root.value(QStringLiteral("code")));
    const QJsonObject details = root.value(QStringLiteral("details")).toObject();
    if (code == QLatin1String("TRANSLATION_PROVIDER_ERROR"))
    {
        QString provider = details.value(QStringLiteral("provider")).toString().trimmed().toLower();
        QString providerCode = snapCoveJsonString(details.value(QStringLiteral("providerCode")));
        if (providerCode.isEmpty())
        {
            const QString text = root.value(QStringLiteral("message")).toString() + QLatin1Char('\n')
                                 + QString::fromUtf8(raw);
            const QRegularExpression pattern(
                QStringLiteral("(Youdao|Baidu) error code\\s+([0-9]+)"));
            const QRegularExpressionMatch match = pattern.match(text);
            if (match.hasMatch())
            {
                provider = match.captured(1).toLower();
                providerCode = match.captured(2);
            }
        }
        const QString label = snapCoveProviderLabel(provider);
        const bool known = provider == QLatin1String("youdao")
                           || provider == QLatin1String("baidu");
        if (known)
        {
            const QString hint = snapCoveProviderErrorHint(provider, providerCode);
            if (!hint.isEmpty())
            {
                return QStringLiteral("云端翻译服务调用%1失败：错误码 %2，%3")
                    .arg(label, providerCode, hint);
            }
            if (!providerCode.isEmpty())
            {
                return QStringLiteral("云端翻译服务调用%1失败（错误码 %2），请检查服务端的%1配置")
                    .arg(label, providerCode);
            }
            return QStringLiteral("云端翻译服务调用%1失败，请检查服务端的%1配置").arg(label);
        }
    }
    if (code == QLatin1String("TRANSLATION_PROVIDER_NOT_CONFIGURED"))
    {
        const QString label = snapCoveProviderLabel(
            details.value(QStringLiteral("provider")).toString());
        return label.isEmpty()
                   ? QStringLiteral("云端翻译服务未配置翻译引擎")
                   : QStringLiteral("云端翻译服务未配置%1").arg(label);
    }
    if (code == QLatin1String("TRANSLATION_PROVIDER_DISABLED"))
    {
        const QString label = snapCoveProviderLabel(
            details.value(QStringLiteral("provider")).toString());
        return label.isEmpty() ? QStringLiteral("云端翻译服务的翻译引擎已被禁用")
                               : QStringLiteral("云端翻译服务已禁用%1").arg(label);
    }
    return snapCoveResponseError(root, raw, httpStatus);
}

SnapCoveTranslatedBlock snapCoveBlockFromObject(const QJsonObject& object,
                                                const QRectF& fallbackBox = {})
{
    QString source = object.value(QStringLiteral("source")).toString();
    if (source.isEmpty())
    {
        source = object.value(QStringLiteral("sourceText")).toString();
    }
    if (source.isEmpty())
    {
        source = object.value(QStringLiteral("src")).toString();
    }
    if (source.isEmpty())
    {
        source = object.value(QStringLiteral("context")).toString();
    }
    if (source.isEmpty())
    {
        source = object.value(QStringLiteral("text")).toString();
    }
    QString target = object.value(QStringLiteral("target")).toString();
    if (target.isEmpty())
    {
        target = object.value(QStringLiteral("translation")).toString();
    }
    if (target.isEmpty())
    {
        target = object.value(QStringLiteral("tranContent")).toString();
    }
    if (target.isEmpty())
    {
        target = object.value(QStringLiteral("dst")).toString();
    }
    SnapCoveTranslatedBlock block;
    block.sourceText = source;
    block.translatedText = target;
    block.box = fallbackBox;
    const QJsonValue posValue = object.value(QStringLiteral("pos"));
    if (posValue.isObject())
    {
        const QJsonObject pos = posValue.toObject();
        block.box = QRectF(pos.value(QStringLiteral("x")).toDouble(),
                           pos.value(QStringLiteral("y")).toDouble(),
                           pos.value(QStringLiteral("w")).toDouble(),
                           pos.value(QStringLiteral("h")).toDouble());
    }
    else
    {
        QString rect = object.value(QStringLiteral("rect")).toString();
        if (rect.isEmpty())
        {
            rect = object.value(QStringLiteral("boundingBox")).toString();
        }
        if (rect.isEmpty())
        {
            rect = object.value(QStringLiteral("bounding")).toString();
        }
        const QStringList fields =
            rect.split(QRegularExpression(QStringLiteral("[,|;\\s]+")), Qt::SkipEmptyParts);
        if (fields.size() >= 4)
        {
            bool ok = true;
            const qreal x = fields.at(0).toDouble(&ok);
            const qreal y = fields.at(1).toDouble(&ok);
            const qreal width = fields.at(2).toDouble(&ok);
            const qreal height = fields.at(3).toDouble(&ok);
            if (ok)
            {
                block.box = QRectF(x, y, width, height);
            }
        }
    }
    return block;
}

QVector<SnapCoveTranslatedBlock> snapCoveBlocksFromJson(const QJsonArray& array)
{
    QVector<SnapCoveTranslatedBlock> blocks;
    blocks.reserve(array.size());
    for (const QJsonValue& value : array)
    {
        if (!value.isObject())
        {
            continue;
        }
        const SnapCoveTranslatedBlock block = snapCoveBlockFromObject(value.toObject());
        if (!block.sourceText.isEmpty() || !block.translatedText.isEmpty())
        {
            blocks.append(block);
        }
    }
    return blocks;
}

QNetworkRequest snapCoveJsonRequest(const QUrl& url)
{
    QNetworkRequest request(url);
    request.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/json"));
    request.setRawHeader("Accept", "application/json");
    request.setTransferTimeout(0);
    return request;
}

QNetworkRequest snapCoveFormRequest(const QUrl& url)
{
    QNetworkRequest request(url);
    request.setHeader(QNetworkRequest::ContentTypeHeader,
                      QStringLiteral("application/x-www-form-urlencoded"));
    request.setRawHeader("Accept", "application/json");
    request.setTransferTimeout(0);
    return request;
}

QUrl snapCoveJoinUrl(const QUrl& base, const QString& path)
{
    QUrl result = base;
    QString basePath = result.path();
    while (basePath.endsWith(QLatin1Char('/')))
    {
        basePath.chop(1);
    }
    result.setPath(basePath + (path.startsWith(QLatin1Char('/')) ? path : QLatin1Char('/') + path));
    return result;
}

bool snapCoveIsLocalOrPrivateHost(const QString& host)
{
    const QString normalized = host.trimmed().toLower();
    if (normalized == QStringLiteral("localhost") || normalized == QStringLiteral("::1"))
    {
        return true;
    }
    QHostAddress address(normalized);
    if (address.isNull())
    {
        return false;
    }
    if (address.isLoopback() || address.isLinkLocal())
    {
        return true;
    }
    if (address.protocol() == QAbstractSocket::IPv4Protocol)
    {
        return address.isInSubnet(QHostAddress(QStringLiteral("10.0.0.0")), 8) ||
               address.isInSubnet(QHostAddress(QStringLiteral("172.16.0.0")), 12) ||
               address.isInSubnet(QHostAddress(QStringLiteral("192.168.0.0")), 16);
    }
    return address.isInSubnet(QHostAddress(QStringLiteral("fc00::")), 7);
}

bool snapCoveIsLoopbackHost(const QString& host)
{
    const QString normalized = host.trimmed().toLower();
    if (normalized == QStringLiteral("localhost") ||
        normalized.endsWith(QStringLiteral(".localhost")))
    {
        return true;
    }
    const QHostAddress address(normalized);
    return !address.isNull() && address.isLoopback();
}

QString snapCoveCloudProviderPath(const QString& provider)
{
    const QString normalized = provider.trimmed().toLower();
    if (normalized == QStringLiteral("youdao"))
    {
        return QStringLiteral("/api2/tr/youdao/translate");
    }
    if (normalized == QStringLiteral("baidu"))
    {
        return QStringLiteral("/api2/tr/baidu/translate");
    }
    if (normalized == QStringLiteral("ai"))
    {
        return QStringLiteral("/api2/tr/ai/translate");
    }
    return QStringLiteral("/api2/tr/translate");
}

} // namespace

struct SnapCoveTranslateService::RequestState
{
    QString requestId;
    SnapCoveTranslateKind kind = SnapCoveTranslateKind::Text;
    SnapCoveTranslateProvider provider = SnapCoveTranslateProvider::Youdao;
    QString text;
    QImage image;
    QString sourceLanguage;
    QString targetLanguage;
    QString scene;
    QElapsedTimer elapsed;
    int timeoutMs = 0;
    QPointer<QTimer> timeoutTimer;
    QPointer<QNetworkReply> reply;
    QByteArray contentType;
    QString rawImageContentType;
    QString error;
    bool retriedAuth = false;
    bool providerExplicit = false;
    bool completed = false;
    bool timedOut = false;
    bool responseTooLarge = false;
    bool canceled = false;
    quint64 authEpoch = 0;
    QString authScope;
};

struct SnapCoveTranslateService::AuthState
{
    QString accessToken;
    QString refreshToken;
    QDateTime expiresAt;
    bool pending = false;
    bool refreshInFlight = false;
    bool timedOut = false;
    bool responseTooLarge = false;
    QString scope;
    QString inFlightScope;
    quint64 tokenEpoch = 0;
    QPointer<QNetworkReply> reply;
    QPointer<QTimer> timer;
    QVector<std::function<void()>> readyCallbacks;
    QVector<std::function<void(const QString&)>> failedCallbacks;
};

SnapCoveTranslateService::SnapCoveTranslateService(SnapCoveConfigServiceInterface* config,
                                                   QObject* parent)
    : QObject(parent), snapCoveConfig_(config), snapCoveAuth_(std::make_unique<AuthState>())
{
    qRegisterMetaType<SnapCoveTranslateResult>();
    qRegisterMetaType<SnapCoveTranslatedBlock>();
    if (snapCoveConfig_)
    {
        snapCoveConfigObserver_ = snapCoveConfig_->addObserver(
            [this](const QString& key, const QVariant& value)
            { snapCoveOnConfigChanged(key, value); });
    }
}

SnapCoveTranslateService::~SnapCoveTranslateService()
{
    if (snapCoveConfig_ && snapCoveConfigObserver_ >= 0)
    {
        snapCoveConfig_->removeObserver(snapCoveConfigObserver_);
        snapCoveConfigObserver_ = -1;
    }
    snapCoveCancelAll();
    if (snapCoveAuth_ && snapCoveAuth_->reply)
    {
        snapCoveAuth_->reply->abort();
    }
}

QString SnapCoveTranslateService::snapCoveRequestText(const SnapCoveTranslateRequest& request)
{
    if (!request.requestId.isEmpty() && snapCoveRequests_.contains(request.requestId))
    {
        SnapCoveTranslateResult result;
        result.requestId = request.requestId;
        result.kind = SnapCoveTranslateKind::Text;
        result.provider = request.provider.trimmed().isEmpty()
                              ? snapCoveProvider()
                              : snapCoveTranslateProviderFromKey(request.provider);
        result.error = QStringLiteral("请求 ID 已在使用");
        QTimer::singleShot(0, this, [this, result] { emit snapCoveFinished(result); });
        return request.requestId;
    }
    auto state = std::make_shared<RequestState>();
    state->requestId = request.requestId.isEmpty()
                           ? QUuid::createUuid().toString(QUuid::WithoutBraces)
                           : request.requestId;
    state->kind = SnapCoveTranslateKind::Text;
    state->text = request.text;
    state->sourceLanguage = request.sourceLanguage;
    state->targetLanguage = request.targetLanguage;
    state->scene = snapCoveNormalizeTranslateScene(request.scene);
    if (!request.provider.trimmed().isEmpty())
    {
        state->provider = snapCoveTranslateProviderFromKey(request.provider);
        state->providerExplicit = true;
    }
    state->elapsed.start();
    state->timeoutMs = snapCoveTimeoutMs(state->kind);
    snapCoveRequests_.insert(state->requestId, state);
    snapCoveArmTimeout(state);
    snapCoveDispatch(state);
    return state->requestId;
}

QString SnapCoveTranslateService::snapCoveRequestImage(const SnapCoveTranslateRequest& request)
{
    if (!request.requestId.isEmpty() && snapCoveRequests_.contains(request.requestId))
    {
        SnapCoveTranslateResult result;
        result.requestId = request.requestId;
        result.kind = SnapCoveTranslateKind::Image;
        result.provider = request.provider.trimmed().isEmpty()
                              ? snapCoveProvider()
                              : snapCoveTranslateProviderFromKey(request.provider);
        result.error = QStringLiteral("请求 ID 已在使用");
        QTimer::singleShot(0, this, [this, result] { emit snapCoveFinished(result); });
        return request.requestId;
    }
    auto state = std::make_shared<RequestState>();
    state->requestId = request.requestId.isEmpty()
                           ? QUuid::createUuid().toString(QUuid::WithoutBraces)
                           : request.requestId;
    state->kind = SnapCoveTranslateKind::Image;
    state->image = request.image;
    state->text = request.text;
    state->sourceLanguage = request.sourceLanguage;
    state->targetLanguage = request.targetLanguage;
    state->scene = snapCoveNormalizeTranslateScene(request.scene);
    if (!request.provider.trimmed().isEmpty())
    {
        state->provider = snapCoveTranslateProviderFromKey(request.provider);
        state->providerExplicit = true;
    }
    state->elapsed.start();
    state->timeoutMs = snapCoveTimeoutMs(state->kind);
    snapCoveRequests_.insert(state->requestId, state);
    snapCoveArmTimeout(state);
    snapCoveDispatch(state);
    return state->requestId;
}

void SnapCoveTranslateService::snapCoveCancel(const QString& requestId)
{
    const auto it = snapCoveRequests_.find(requestId);
    if (it == snapCoveRequests_.end())
    {
        return;
    }
    const std::shared_ptr<RequestState> state = it.value();
    state->canceled = true;
    if (state->timeoutTimer)
    {
        state->timeoutTimer->stop();
    }
    const QPointer<QNetworkReply> reply = state->reply;
    if (reply)
    {
        snapCoveReplyRequests_.remove(reply);
        state->reply = nullptr;
    }
    SnapCoveTranslateResult result;
    result.requestId = requestId;
    result.kind = state->kind;
    result.provider = state->provider;
    result.targetLanguage = state->targetLanguage;
    snapCoveFinish(state, false, result, QStringLiteral("已取消"));
    if (reply)
    {
        QObject::disconnect(reply, nullptr, this, nullptr);
        reply->abort();
        reply->deleteLater();
    }
}

void SnapCoveTranslateService::snapCoveCancelAll()
{
    const QStringList requestIds = snapCoveRequests_.keys();
    for (const QString& requestId : requestIds)
    {
        snapCoveCancel(requestId);
    }
}

SnapCoveTranslateProvider SnapCoveTranslateService::snapCoveProvider() const
{
    return snapCoveTranslateProviderFromKey(
        snapCoveConfigString(translateconfig::Provider, QStringLiteral("youdao")));
}

QString SnapCoveTranslateService::snapCoveProviderName() const
{
    return snapCoveTranslateProviderKey(snapCoveProvider());
}

bool SnapCoveTranslateService::snapCoveProviderConfigured(QString* reason) const
{
    return snapCoveProviderConfiguredFor(snapCoveProvider(), reason);
}

bool SnapCoveTranslateService::snapCoveProviderConfiguredFor(SnapCoveTranslateProvider provider,
                                                             QString* reason) const
{
    if (provider == SnapCoveTranslateProvider::Youdao)
    {
        if (snapCoveConfigString(translateconfig::YoudaoAppKey).trimmed().isEmpty() ||
            snapCoveConfigString(translateconfig::YoudaoAppSecret).trimmed().isEmpty())
        {
            if (reason)
            {
                *reason = QStringLiteral("有道翻译未配置应用 ID 或应用密钥");
            }
            return false;
        }
        return true;
    }
    if (provider == SnapCoveTranslateProvider::Baidu)
    {
        if (snapCoveConfigString(translateconfig::BaiduAppId).trimmed().isEmpty() ||
            snapCoveConfigString(translateconfig::BaiduAppSecret).trimmed().isEmpty())
        {
            if (reason)
            {
                *reason = QStringLiteral("百度翻译未配置 App ID 或密钥");
            }
            return false;
        }
        return true;
    }
    if (snapCoveConfigString(translateconfig::CloudAccessToken).trimmed().isEmpty() &&
        (snapCoveConfigString(translateconfig::CloudEmail).trimmed().isEmpty() ||
         snapCoveConfigString(translateconfig::CloudPassword).isEmpty()))
    {
        if (reason)
        {
            *reason = QStringLiteral("自建云端翻译未配置访问令牌或账号密码");
        }
        return false;
    }
    QString urlError;
    snapCoveConfiguredBaseUrl(translateconfig::CloudBaseUrl, QString(), &urlError);
    if (!urlError.isEmpty())
    {
        if (reason)
        {
            *reason = urlError;
        }
        return false;
    }
    return true;
}

int SnapCoveTranslateService::snapCoveTimeoutMs(SnapCoveTranslateKind kind) const
{
    Q_UNUSED(kind)
    const int seconds = std::clamp(snapCoveConfigInt(translateconfig::TimeoutSeconds, 60), 5, 180);
    return seconds * 1000;
}

void SnapCoveTranslateService::snapCoveArmTimeout(const std::shared_ptr<RequestState>& state)
{
    if (!state || state->completed)
    {
        return;
    }
    state->timeoutTimer = new QTimer(this);
    state->timeoutTimer->setSingleShot(true);
    state->timeoutTimer->setInterval(std::max(1, state->timeoutMs));
    connect(state->timeoutTimer, &QTimer::timeout, this,
            [this, state]
            {
                if (state->completed)
                {
                    return;
                }
                state->timedOut = true;
                if (state->reply)
                {
                    state->reply->abort();
                    return;
                }
                SnapCoveTranslateResult result;
                result.requestId = state->requestId;
                result.kind = state->kind;
                result.provider = state->provider;
                result.sourceLanguage = state->sourceLanguage;
                result.targetLanguage = state->targetLanguage;
                snapCoveFinish(state, false, result,
                               QStringLiteral("请求超时，请检查网络后重试"));
            });
    state->timeoutTimer->start();
}

void SnapCoveTranslateService::snapCoveDispatch(const std::shared_ptr<RequestState>& state)
{
    if (!state->providerExplicit)
    {
        state->provider = snapCoveProvider();
    }
    QString source = snapCoveCanonicalTranslateLanguage(state->sourceLanguage.trimmed());
    if (source.isEmpty())
    {
        source = QStringLiteral("auto");
    }
    const QString target = snapCoveResolveTranslateTargetLanguage(
        source, state->targetLanguage.trimmed());
    state->sourceLanguage =
        snapCoveNormalizeTranslateLanguage(source, state->provider, false);
    state->targetLanguage =
        snapCoveNormalizeTranslateLanguage(target, state->provider, true);

    QString configurationError;
    if (!snapCoveProviderConfiguredFor(state->provider, &configurationError))
    {
        SnapCoveTranslateResult result;
        result.requestId = state->requestId;
        result.kind = state->kind;
        result.provider = state->provider;
        result.sourceLanguage = state->sourceLanguage;
        result.targetLanguage = state->targetLanguage;
        snapCoveFinish(state, false, result, configurationError);
        return;
    }
    if (state->kind == SnapCoveTranslateKind::Text && state->text.trimmed().isEmpty())
    {
        SnapCoveTranslateResult result;
        result.requestId = state->requestId;
        result.kind = state->kind;
        result.provider = state->provider;
        snapCoveFinish(state, false, result, QStringLiteral("请输入需要翻译的文本"));
        return;
    }
    if (state->kind == SnapCoveTranslateKind::Image)
    {
        if (state->image.isNull())
        {
            SnapCoveTranslateResult result;
            result.requestId = state->requestId;
            result.kind = state->kind;
            result.provider = state->provider;
            snapCoveFinish(state, false, result, QStringLiteral("图片为空"));
            return;
        }
        if (state->image.width() > snapCoveMaxImageWidth ||
            state->image.height() > snapCoveMaxImageHeight)
        {
            SnapCoveTranslateResult result;
            result.requestId = state->requestId;
            result.kind = state->kind;
            result.provider = state->provider;
            snapCoveFinish(state, false, result,
                           QStringLiteral("图片尺寸超过翻译服务限制（最大 8000×30000）"));
            return;
        }
        if (state->provider == SnapCoveTranslateProvider::Baidu)
        {
            const int width = state->image.width();
            const int height = state->image.height();
            const int shortSide = std::min(width, height);
            const int longSide = std::max(width, height);
            if (shortSide < 30 || longSide > 4096 ||
                (shortSide > 0 && longSide > shortSide * 3))
            {
                SnapCoveTranslateResult result;
                result.requestId = state->requestId;
                result.kind = state->kind;
                result.provider = state->provider;
                result.sourceLanguage = state->sourceLanguage;
                result.targetLanguage = state->targetLanguage;
                snapCoveFinish(
                    state, false, result,
                    QStringLiteral("百度图片翻译要求短边不小于 30、长边不超过 4096 且长宽比不超过 3:1"));
                return;
            }
        }
    }

    if (state->provider == SnapCoveTranslateProvider::SelfHosted)
    {
        snapCoveRequestCloud(state);
        return;
    }

    QNetworkRequest request;
    QByteArray body;
    bool built = false;
    if (state->provider == SnapCoveTranslateProvider::Youdao)
    {
        built = state->kind == SnapCoveTranslateKind::Text
                    ? snapCoveBuildYoudaoText(state, &request, &body)
                    : snapCoveBuildYoudaoImage(state, &request, &body);
    }
    else if (state->provider == SnapCoveTranslateProvider::Baidu)
    {
        built = state->kind == SnapCoveTranslateKind::Text
                    ? snapCoveBuildBaiduText(state, &request, &body)
                    : snapCoveBuildBaiduImage(state, &request, &body);
    }
    if (!built)
    {
        if (!state->completed)
        {
            SnapCoveTranslateResult result;
            result.requestId = state->requestId;
            result.kind = state->kind;
            result.provider = state->provider;
            result.sourceLanguage = state->sourceLanguage;
            result.targetLanguage = state->targetLanguage;
            snapCoveFinish(state, false, result,
                           state->error.isEmpty() ? QStringLiteral("无法构造翻译请求")
                                                  : state->error);
        }
        return;
    }
    snapCoveSendNetwork(state, request, body, state->contentType);
}

void SnapCoveTranslateService::snapCoveSendNetwork(const std::shared_ptr<RequestState>& state,
                                                   const QNetworkRequest& request,
                                                   const QByteArray& body,
                                                   const QByteArray& contentType)
{
    if (state->completed)
    {
        return;
    }
    QNetworkRequest outgoing = request;
    outgoing.setHeader(QNetworkRequest::ContentTypeHeader, QString::fromLatin1(contentType));
    outgoing.setTransferTimeout(0);
    QNetworkReply* reply = snapCoveNetwork_.post(outgoing, body);
    state->reply = reply;
    state->contentType = contentType;
    snapCoveReplyRequests_.insert(reply, state->requestId);
    connect(reply, &QNetworkReply::downloadProgress, this,
            [state, reply](qint64 received, qint64 total)
            {
                if (state && !state->completed &&
                    (received > snapCoveMaxResponseBytes || total > snapCoveMaxResponseBytes))
                {
                    state->responseTooLarge = true;
                    reply->abort();
                }
            });
    connect(
        reply, &QNetworkReply::finished, this,
        [this, reply, state]
        {
            snapCoveReplyRequests_.remove(reply);
            if (state->completed)
            {
                reply->deleteLater();
                return;
            }
            const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
            if (reply->bytesAvailable() > snapCoveMaxResponseBytes)
            {
                state->responseTooLarge = true;
            }
            const QByteArray responseBody =
                state->responseTooLarge ? QByteArray{} : reply->readAll();
            const QString networkError =
                state->timedOut
                    ? QStringLiteral("请求超时，请检查网络后重试")
                    : (state->responseTooLarge
                           ? QStringLiteral("翻译服务响应过大")
                           : (reply->error() == QNetworkReply::NoError ? QString()
                                                                      : reply->errorString()));
            reply->deleteLater();
            state->reply = nullptr;
            if (state->provider == SnapCoveTranslateProvider::SelfHosted && status == 401 &&
                !state->retriedAuth && !state->timedOut && !state->responseTooLarge)
            {
                state->retriedAuth = true;
                if (state->authScope != snapCoveCloudAuthScope())
                {
                    SnapCoveTranslateResult result;
                    result.requestId = state->requestId;
                    result.kind = state->kind;
                    result.provider = state->provider;
                    result.sourceLanguage = state->sourceLanguage;
                    result.targetLanguage = state->targetLanguage;
                    snapCoveFinish(state, false, result,
                                   QStringLiteral("云端翻译配置已变更，请重新提交请求"));
                    return;
                }
                bool failedTokenStillCurrent = false;
                if (snapCoveAuth_)
                {
                    failedTokenStillCurrent = snapCoveAuth_->tokenEpoch == state->authEpoch &&
                                              snapCoveCloudAuthScope() == state->authScope;
                    if (failedTokenStillCurrent)
                    {
                        snapCoveAuth_->accessToken.clear();
                        snapCoveAuth_->expiresAt = {};
                        ++snapCoveAuth_->tokenEpoch;
                    }
                }
                snapCoveEnsureCloudAuth([this, state] { snapCoveRequestCloud(state); },
                                        [this, state](const QString& error)
                                        {
                                            SnapCoveTranslateResult result;
                                            result.requestId = state->requestId;
                                            result.kind = state->kind;
                                            result.provider = state->provider;
                                            result.sourceLanguage = state->sourceLanguage;
                                            result.targetLanguage = state->targetLanguage;
                                            snapCoveFinish(state, false, result, error);
                                        },
                                        failedTokenStillCurrent);
                return;
            }
            if (state->timeoutTimer)
            {
                state->timeoutTimer->stop();
                state->timeoutTimer->deleteLater();
            }
            snapCoveParseResponse(state, responseBody, status, networkError);
        });
}

void SnapCoveTranslateService::snapCoveFinish(const std::shared_ptr<RequestState>& state, bool ok,
                                              const SnapCoveTranslateResult& baseResult,
                                              const QString& error)
{
    if (!state || state->completed)
    {
        return;
    }
    state->completed = true;
    if (state->timeoutTimer)
    {
        state->timeoutTimer->stop();
        state->timeoutTimer->deleteLater();
    }
    if (state->reply)
    {
        snapCoveReplyRequests_.remove(state->reply);
        QObject::disconnect(state->reply, nullptr, this, nullptr);
        state->reply->abort();
        state->reply->deleteLater();
        state->reply = nullptr;
    }
    snapCoveRequests_.remove(state->requestId);
    SnapCoveTranslateResult result = baseResult;
    result.ok = ok;
    result.requestId = state->requestId;
    result.kind = state->kind;
    result.provider = state->provider;
    if (result.sourceLanguage.isEmpty())
    {
        result.sourceLanguage = state->sourceLanguage;
    }
    if (result.targetLanguage.isEmpty())
    {
        result.targetLanguage = state->targetLanguage;
    }
    result.elapsedMs = state->elapsed.isValid() ? state->elapsed.elapsed() : 0;
    if (!ok)
    {
        result.error = snapCoveSanitizeText(error);
        if (result.error.size() > 2000)
        {
            result.error = result.error.left(2000) + QStringLiteral("…");
        }
    }
    emit snapCoveFinished(result);
}

void SnapCoveTranslateService::snapCoveRequestCloud(const std::shared_ptr<RequestState>& state)
{
    if (state->completed)
    {
        return;
    }
    const QDateTime now = QDateTime::currentDateTimeUtc();
    if (!snapCoveAuth_)
    {
        snapCoveAuth_ = std::make_unique<AuthState>();
    }
    snapCoveSyncCloudAuthScope();
    if (snapCoveAuth_->accessToken.isEmpty() &&
        !snapCoveConfigString(translateconfig::CloudAccessToken).trimmed().isEmpty())
    {
        snapCoveAuth_->accessToken =
            snapCoveConfigString(translateconfig::CloudAccessToken).trimmed();
        snapCoveAuth_->expiresAt = now.addYears(1);
        ++snapCoveAuth_->tokenEpoch;
    }
    if (snapCoveAuth_->accessToken.isEmpty() ||
        (snapCoveAuth_->expiresAt.isValid() && snapCoveAuth_->expiresAt <= now.addSecs(10)))
    {
        snapCoveEnsureCloudAuth([this, state] { snapCoveRequestCloud(state); },
                                [this, state](const QString& error)
                                {
                                    SnapCoveTranslateResult result;
                                    result.requestId = state->requestId;
                                    result.kind = state->kind;
                                    result.provider = state->provider;
                                    result.sourceLanguage = state->sourceLanguage;
                                    result.targetLanguage = state->targetLanguage;
                                    snapCoveFinish(state, false, result, error);
                                });
        return;
    }

    QNetworkRequest request;
    QByteArray body;
    if (!snapCoveBuildCloud(state, &request, &body))
    {
        if (!state->completed)
        {
            SnapCoveTranslateResult result;
            result.requestId = state->requestId;
            result.kind = state->kind;
            result.provider = state->provider;
            result.sourceLanguage = state->sourceLanguage;
            result.targetLanguage = state->targetLanguage;
            snapCoveFinish(state, false, result,
                           state->error.isEmpty()
                               ? QStringLiteral("自建云端翻译请求构造失败")
                               : state->error);
        }
        return;
    }
    request.setRawHeader("Authorization",
                         QByteArrayLiteral("Bearer ") + snapCoveAuth_->accessToken.toUtf8());
    state->authEpoch = snapCoveAuth_->tokenEpoch;
    state->authScope = snapCoveAuth_->scope;
    snapCoveSendNetwork(state, request, body, QByteArrayLiteral("application/json"));
}

QString SnapCoveTranslateService::snapCoveCloudAuthScope() const
{
    const QString baseUrl = snapCoveConfigString(translateconfig::CloudBaseUrl).trimmed();
    const QString email = snapCoveConfigString(translateconfig::CloudEmail).trimmed();
    const QString passwordHash =
        snapCoveMd5Hex(snapCoveConfigString(translateconfig::CloudPassword));
    const QString tokenHash =
        snapCoveMd5Hex(snapCoveConfigString(translateconfig::CloudAccessToken).trimmed());
    return QStringList{baseUrl, email, passwordHash, tokenHash}.join(QLatin1Char('|'));
}

int SnapCoveTranslateService::snapCoveRemainingAuthTimeoutMs() const
{
    int timeoutMs = 0;
    for (const std::shared_ptr<RequestState>& state : snapCoveRequests_)
    {
        if (!state || state->completed ||
            state->provider != SnapCoveTranslateProvider::SelfHosted)
        {
            continue;
        }
        const qint64 elapsed = state->elapsed.isValid() ? state->elapsed.elapsed() : 0;
        const int remaining = std::clamp(state->timeoutMs - int(elapsed), 1000,
                                         std::max(1000, state->timeoutMs));
        timeoutMs = std::max(timeoutMs, remaining);
    }
    if (timeoutMs <= 0)
    {
        timeoutMs = snapCoveTimeoutMs(SnapCoveTranslateKind::Text);
    }
    return std::clamp(timeoutMs, 1000, 20000);
}

void SnapCoveTranslateService::snapCoveSyncCloudAuthScope()
{
    if (!snapCoveAuth_)
    {
        snapCoveAuth_ = std::make_unique<AuthState>();
    }
    const QString scope = snapCoveCloudAuthScope();
    if (snapCoveAuth_->scope == scope)
    {
        return;
    }
    AuthState& auth = *snapCoveAuth_;
    const QPointer<QNetworkReply> oldReply = auth.reply;
    const QPointer<QTimer> oldTimer = auth.timer;
    const QVector<std::function<void(const QString&)>> failed = auth.failedCallbacks;
    const quint64 preservedEpoch = auth.tokenEpoch;
    auth = AuthState{};
    auth.scope = scope;
    auth.tokenEpoch = preservedEpoch;
    if (oldTimer)
    {
        oldTimer->stop();
        oldTimer->deleteLater();
    }
    if (oldReply)
    {
        QObject::disconnect(oldReply, nullptr, this, nullptr);
        oldReply->abort();
        oldReply->deleteLater();
    }
    for (const auto& callback : failed)
    {
        if (callback)
        {
            callback(QStringLiteral("云端翻译配置已变更，请重新提交请求"));
        }
    }
}

void SnapCoveTranslateService::snapCoveFailCloudRequestsForConfigChange()
{
    const QStringList requestIds = snapCoveRequests_.keys();
    for (const QString& requestId : requestIds)
    {
        const std::shared_ptr<RequestState> state = snapCoveRequests_.value(requestId);
        if (!state || state->completed ||
            state->provider != SnapCoveTranslateProvider::SelfHosted)
        {
            continue;
        }
        state->canceled = true;
        if (state->timeoutTimer)
        {
            state->timeoutTimer->stop();
        }
        const QPointer<QNetworkReply> reply = state->reply;
        if (reply)
        {
            snapCoveReplyRequests_.remove(reply);
            state->reply = nullptr;
            QObject::disconnect(reply, nullptr, this, nullptr);
            reply->abort();
            reply->deleteLater();
        }
        SnapCoveTranslateResult result;
        result.requestId = state->requestId;
        result.kind = state->kind;
        result.provider = state->provider;
        result.sourceLanguage = state->sourceLanguage;
        result.targetLanguage = state->targetLanguage;
        snapCoveFinish(state, false, result,
                       QStringLiteral("云端翻译配置已变更，请重新提交请求"));
    }
}

void SnapCoveTranslateService::snapCoveOnConfigChanged(const QString& key,
                                                        const QVariant& value)
{
    Q_UNUSED(value)
    const bool scopeKey =
        key == QString::fromLatin1(translateconfig::CloudBaseUrl) ||
        key == QString::fromLatin1(translateconfig::CloudEmail) ||
        key == QString::fromLatin1(translateconfig::CloudPassword) ||
        key == QString::fromLatin1(translateconfig::CloudAccessToken);
    if (!scopeKey)
    {
        return;
    }
    bool cloudInUse = snapCoveAuth_ && !snapCoveAuth_->scope.isEmpty();
    for (const std::shared_ptr<RequestState>& state : std::as_const(snapCoveRequests_))
    {
        if (state && !state->completed &&
            state->provider == SnapCoveTranslateProvider::SelfHosted)
        {
            cloudInUse = true;
            break;
        }
    }
    if (!cloudInUse)
    {
        return;
    }
    const QString previousScope = snapCoveAuth_ ? snapCoveAuth_->scope : QString();
    if (previousScope == snapCoveCloudAuthScope())
    {
        return;
    }
    snapCoveSyncCloudAuthScope();
    snapCoveFailCloudRequestsForConfigChange();
}

void SnapCoveTranslateService::snapCoveEnsureCloudAuth(
    const std::function<void()>& ready, const std::function<void(const QString&)>& failed,
    bool forceRefresh)
{
    if (!snapCoveAuth_)
    {
        snapCoveAuth_ = std::make_unique<AuthState>();
    }
    snapCoveSyncCloudAuthScope();
    AuthState& auth = *snapCoveAuth_;
    if (!forceRefresh && !auth.accessToken.isEmpty() &&
        (!auth.expiresAt.isValid() || auth.expiresAt > QDateTime::currentDateTimeUtc().addSecs(10)))
    {
        ready();
        return;
    }
    auth.readyCallbacks.append(ready);
    auth.failedCallbacks.append(failed);
    if (auth.pending)
    {
        return;
    }
    if (auth.accessToken.isEmpty() &&
        !snapCoveConfigString(translateconfig::CloudAccessToken).trimmed().isEmpty() &&
        !forceRefresh)
    {
        auth.accessToken = snapCoveConfigString(translateconfig::CloudAccessToken).trimmed();
        snapCoveResolveCloudAuth();
        return;
    }
    auth.pending = true;
    if (!auth.refreshToken.isEmpty() &&
        !snapCoveConfigString(translateconfig::CloudEmail).trimmed().isEmpty() &&
        !snapCoveConfigString(translateconfig::CloudPassword).isEmpty())
    {
        snapCoveStartCloudRefresh();
    }
    else if (!snapCoveConfigString(translateconfig::CloudEmail).trimmed().isEmpty() &&
             !snapCoveConfigString(translateconfig::CloudPassword).isEmpty())
    {
        snapCoveStartCloudLogin();
    }
    else if (!auth.refreshToken.isEmpty())
    {
        snapCoveStartCloudRefresh();
    }
    else
    {
        snapCoveResolveCloudAuth(
            QStringLiteral("自建云端翻译登录已失效，请重新配置账号或访问令牌"));
    }
}

void SnapCoveTranslateService::snapCoveStartCloudLogin()
{
    QString urlError;
    const QUrl base =
        snapCoveConfiguredBaseUrl(translateconfig::CloudBaseUrl, QString(), &urlError);
    if (!urlError.isEmpty())
    {
        snapCoveResolveCloudAuth(urlError);
        return;
    }
    QJsonObject device;
    device.insert(QStringLiteral("deviceId"), QStringLiteral("snapcove-desktop"));
    device.insert(QStringLiteral("deviceName"), QStringLiteral("SnapCove Desktop"));
    device.insert(QStringLiteral("platform"), QStringLiteral("desktop"));
    QJsonObject payload;
    payload.insert(QStringLiteral("channel"), QStringLiteral("email"));
    payload.insert(QStringLiteral("identifier"),
                   snapCoveConfigString(translateconfig::CloudEmail).trimmed());
    payload.insert(QStringLiteral("password"),
                   snapCoveConfigString(translateconfig::CloudPassword));
    payload.insert(QStringLiteral("device"), device);
    const QByteArray body = QJsonDocument(payload).toJson(QJsonDocument::Compact);
    const QString loginPath =
        QStringLiteral("/auth3/login/") + QStringLiteral("pass") + QStringLiteral("word");
    QNetworkReply* reply =
        snapCoveNetwork_.post(snapCoveJsonRequest(snapCoveJoinUrl(base, loginPath)), body);
    snapCoveAuth_->reply = reply;
    snapCoveAuth_->refreshInFlight = false;
    snapCoveAuth_->timedOut = false;
    snapCoveAuth_->responseTooLarge = false;
    snapCoveAuth_->inFlightScope = snapCoveCloudAuthScope();
    connect(reply, &QNetworkReply::downloadProgress, this,
            [this, reply](qint64 received, qint64 total)
            {
                if (snapCoveAuth_ && snapCoveAuth_->reply == reply &&
                    (received > snapCoveMaxAuthResponseBytes ||
                     total > snapCoveMaxAuthResponseBytes))
                {
                    snapCoveAuth_->responseTooLarge = true;
                    reply->abort();
                }
            });
    snapCoveAuth_->timer = new QTimer(this);
    snapCoveAuth_->timer->setSingleShot(true);
    snapCoveAuth_->timer->setInterval(snapCoveRemainingAuthTimeoutMs());
    connect(snapCoveAuth_->timer, &QTimer::timeout, this,
            [this, reply]
            {
                if (snapCoveAuth_ && snapCoveAuth_->reply == reply)
                {
                    snapCoveAuth_->timedOut = true;
                    reply->abort();
                }
            });
    snapCoveAuth_->timer->start();
    connect(reply, &QNetworkReply::finished, this,
            [this, reply] { snapCoveHandleCloudAuthReply(reply, false); });
}

void SnapCoveTranslateService::snapCoveStartCloudRefresh()
{
    if (!snapCoveAuth_ || snapCoveAuth_->refreshToken.isEmpty())
    {
        snapCoveStartCloudLogin();
        return;
    }
    QString urlError;
    const QUrl base =
        snapCoveConfiguredBaseUrl(translateconfig::CloudBaseUrl, QString(), &urlError);
    if (!urlError.isEmpty())
    {
        snapCoveResolveCloudAuth(urlError);
        return;
    }
    QJsonObject payload;
    payload.insert(QStringLiteral("refreshToken"), snapCoveAuth_->refreshToken);
    const QByteArray body = QJsonDocument(payload).toJson(QJsonDocument::Compact);
    QNetworkReply* reply = snapCoveNetwork_.post(
        snapCoveJsonRequest(snapCoveJoinUrl(base, QStringLiteral("/auth3/token/new_access_token"))),
        body);
    snapCoveAuth_->reply = reply;
    snapCoveAuth_->refreshInFlight = true;
    snapCoveAuth_->timedOut = false;
    snapCoveAuth_->responseTooLarge = false;
    snapCoveAuth_->inFlightScope = snapCoveCloudAuthScope();
    connect(reply, &QNetworkReply::downloadProgress, this,
            [this, reply](qint64 received, qint64 total)
            {
                if (snapCoveAuth_ && snapCoveAuth_->reply == reply &&
                    (received > snapCoveMaxAuthResponseBytes ||
                     total > snapCoveMaxAuthResponseBytes))
                {
                    snapCoveAuth_->responseTooLarge = true;
                    reply->abort();
                }
            });
    snapCoveAuth_->timer = new QTimer(this);
    snapCoveAuth_->timer->setSingleShot(true);
    snapCoveAuth_->timer->setInterval(snapCoveRemainingAuthTimeoutMs());
    connect(snapCoveAuth_->timer, &QTimer::timeout, this,
            [this, reply]
            {
                if (snapCoveAuth_ && snapCoveAuth_->reply == reply)
                {
                    snapCoveAuth_->timedOut = true;
                    reply->abort();
                }
            });
    snapCoveAuth_->timer->start();
    connect(reply, &QNetworkReply::finished, this,
            [this, reply] { snapCoveHandleCloudAuthReply(reply, true); });
}

void SnapCoveTranslateService::snapCoveHandleCloudAuthReply(QNetworkReply* reply, bool refresh)
{
    if (!snapCoveAuth_ || snapCoveAuth_->reply != reply)
    {
        reply->deleteLater();
        return;
    }
    const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    if (reply->bytesAvailable() > snapCoveMaxAuthResponseBytes)
    {
        snapCoveAuth_->responseTooLarge = true;
    }
    const QByteArray raw =
        snapCoveAuth_->responseTooLarge ? QByteArray{} : reply->readAll();
    const QString networkError =
        snapCoveAuth_->timedOut
            ? QStringLiteral("请求超时，请检查网络后重试")
            : (snapCoveAuth_->responseTooLarge
                   ? QStringLiteral("鉴权服务响应过大")
                   : (reply->error() == QNetworkReply::NoError ? QString()
                                                              : reply->errorString()));
    reply->deleteLater();
    snapCoveAuth_->reply = nullptr;
    if (snapCoveAuth_->timer)
    {
        snapCoveAuth_->timer->stop();
        snapCoveAuth_->timer->deleteLater();
        snapCoveAuth_->timer = nullptr;
    }
    if (snapCoveAuth_->inFlightScope != snapCoveCloudAuthScope())
    {
        snapCoveResolveCloudAuth(QStringLiteral("云端翻译配置已变更，请重新提交请求"));
        return;
    }

    QJsonParseError parseError{};
    const QJsonDocument document = QJsonDocument::fromJson(raw, &parseError);
    const QJsonObject root = document.isObject() ? document.object() : QJsonObject{};
    const QJsonObject data = snapCoveResponseData(root);
    const QString accessToken = data.value(QStringLiteral("accessToken")).toString();
    const QString refreshToken = data.value(QStringLiteral("refreshToken")).toString();
    const bool httpOk = status >= 200 && status < 300 && networkError.isEmpty();
    const bool businessOk = !root.contains(QStringLiteral("code")) ||
                            snapCoveJsonInt(root.value(QStringLiteral("code")), -1) == 0;
    if (httpOk && businessOk && !accessToken.isEmpty())
    {
        snapCoveAuth_->accessToken = accessToken;
        if (!refreshToken.isEmpty())
        {
            snapCoveAuth_->refreshToken = refreshToken;
        }
        const int expiresIn =
            std::clamp(snapCoveJsonInt(data.value(QStringLiteral("expiresIn")), 900), 30, 86400);
        snapCoveAuth_->expiresAt = QDateTime::currentDateTimeUtc().addSecs(expiresIn);
        ++snapCoveAuth_->tokenEpoch;
        snapCoveResolveCloudAuth();
        return;
    }
    const QString error =
        networkError.isEmpty() ? snapCoveResponseError(root, raw, status) : networkError;
    if (refresh && !snapCoveAuth_->timedOut && !snapCoveAuth_->responseTooLarge &&
        !snapCoveConfigString(translateconfig::CloudEmail).trimmed().isEmpty() &&
        !snapCoveConfigString(translateconfig::CloudPassword).isEmpty())
    {
        snapCoveAuth_->refreshToken.clear();
        snapCoveStartCloudLogin();
        return;
    }
    snapCoveResolveCloudAuth(error);
}

void SnapCoveTranslateService::snapCoveResolveCloudAuth(const QString& error)
{
    if (!snapCoveAuth_)
    {
        return;
    }
    AuthState& auth = *snapCoveAuth_;
    auth.pending = false;
    const QVector<std::function<void()>> ready = std::move(auth.readyCallbacks);
    const QVector<std::function<void(const QString&)>> failed = std::move(auth.failedCallbacks);
    auth.readyCallbacks.clear();
    auth.failedCallbacks.clear();
    if (!error.isEmpty())
    {
        const QString message = QStringLiteral("自建云端鉴权失败：%1").arg(error);
        for (const auto& callback : failed)
        {
            if (callback)
            {
                callback(message);
            }
        }
        return;
    }
    for (const auto& callback : ready)
    {
        if (callback)
        {
            callback();
        }
    }
}

QString SnapCoveTranslateService::snapCoveConfigString(const char* key,
                                                       const QString& fallback) const
{
    return snapCoveConfigValue(snapCoveConfig_, QString::fromLatin1(key), fallback).toString();
}

bool SnapCoveTranslateService::snapCoveConfigBool(const char* key, bool fallback) const
{
    return snapCoveConfigValue(snapCoveConfig_, QString::fromLatin1(key), fallback).toBool();
}

int SnapCoveTranslateService::snapCoveConfigInt(const char* key, int fallback) const
{
    return snapCoveConfigValue(snapCoveConfig_, QString::fromLatin1(key), fallback).toInt();
}

QString SnapCoveTranslateService::snapCoveSanitizeText(QString text) const
{
    QStringList secrets{snapCoveConfigString(translateconfig::YoudaoAppSecret).trimmed(),
                        snapCoveConfigString(translateconfig::BaiduAppSecret).trimmed(),
                        snapCoveConfigString(translateconfig::CloudPassword).trimmed(),
                        snapCoveConfigString(translateconfig::CloudAccessToken).trimmed()};
    if (snapCoveAuth_)
    {
        secrets.append(snapCoveAuth_->accessToken);
        secrets.append(snapCoveAuth_->refreshToken);
    }
    for (const QString& secret : secrets)
    {
        if (!secret.isEmpty())
        {
            text.replace(secret, QStringLiteral("***"));
        }
    }
    return text;
}

QUrl SnapCoveTranslateService::snapCoveConfiguredBaseUrl(const char* key, const QString& fallback,
                                                         QString* error) const
{
    const QString text = snapCoveConfigString(key, fallback).trimmed();
    if (text.isEmpty())
    {
        if (error)
        {
            *error = QStringLiteral("翻译服务地址未配置");
        }
        return {};
    }
    const QUrl url(text);
    if (!url.isValid() || url.host().isEmpty() ||
        (url.scheme() != QStringLiteral("http") && url.scheme() != QStringLiteral("https")))
    {
        if (error)
        {
            *error = QStringLiteral("翻译服务地址无效：%1").arg(text);
        }
        return {};
    }
    if (url.scheme() == QStringLiteral("http"))
    {
        const bool cloud =
            QString::fromLatin1(key) == QString::fromLatin1(translateconfig::CloudBaseUrl);
        const bool allowed = cloud ? snapCoveIsLocalOrPrivateHost(url.host())
                                   : snapCoveIsLoopbackHost(url.host());
        if (!allowed)
        {
            if (error)
            {
                *error = cloud ? QStringLiteral("公网翻译服务必须使用 HTTPS 地址")
                               : QStringLiteral("官方翻译接口必须使用 HTTPS 地址");
            }
            return {};
        }
    }
    return url;
}

QByteArray SnapCoveTranslateService::snapCovePrepareImage(const QImage& image, int maxBytes,
                                                          QString* error) const
{
    if (image.isNull())
    {
        if (error)
        {
            *error = QStringLiteral("图片为空");
        }
        return {};
    }
    const auto encode = [](const QImage& source, const QByteArray& format, int quality)
    {
        QByteArray bytes;
        QBuffer buffer(&bytes);
        buffer.open(QIODevice::WriteOnly);
        QImageWriter writer(&buffer, format);
        writer.setQuality(quality);
        writer.write(source);
        return bytes;
    };
    QByteArray best = encode(image, QByteArrayLiteral("png"), -1);
    if (best.size() <= maxBytes && !best.isEmpty())
    {
        return best;
    }
    const QImage jpegSource = image.hasAlphaChannel() ? [&image]
    {
        QImage flattened(image.size(), QImage::Format_RGB32);
        flattened.fill(Qt::white);
        QPainter painter(&flattened);
        painter.drawImage(0, 0, image);
        return flattened;
    }()
                                                      : image;
    for (int quality : {94, 88, 80, 72, 62})
    {
        const QByteArray candidate = encode(jpegSource, QByteArrayLiteral("jpg"), quality);
        if (candidate.isEmpty())
        {
            continue;
        }
        if (best.isEmpty() || candidate.size() < best.size())
        {
            best = candidate;
        }
        if (candidate.size() <= maxBytes)
        {
            return candidate;
        }
    }
    if (best.size() > maxBytes && error)
    {
        *error = QStringLiteral("图片过大，压缩后仍超过翻译接口限制");
    }
    return best.size() <= maxBytes ? best : QByteArray{};
}

bool SnapCoveTranslateService::snapCoveBuildYoudaoText(const std::shared_ptr<RequestState>& state,
                                                       QNetworkRequest* request, QByteArray* body)
{
    QString urlError;
    const QUrl base = snapCoveConfiguredBaseUrl(
        translateconfig::YoudaoBaseUrl, QStringLiteral("https://openapi.youdao.com"), &urlError);
    if (!urlError.isEmpty())
    {
        state->error = urlError;
        return false;
    }
    const QString appKey = snapCoveConfigString(translateconfig::YoudaoAppKey).trimmed();
    const QString appSecret = snapCoveConfigString(translateconfig::YoudaoAppSecret).trimmed();
    const QString salt = QUuid::createUuid().toString(QUuid::WithoutBraces);
    const QString curtime = QString::number(QDateTime::currentSecsSinceEpoch());
    const QString sign = snapCoveSha256Hex(appKey + snapCoveYoudaoTruncate(state->text) + salt +
                                           curtime + appSecret);
    QUrlQuery query;
    query.addQueryItem(QStringLiteral("q"), state->text);
    query.addQueryItem(QStringLiteral("from"), state->sourceLanguage);
    query.addQueryItem(QStringLiteral("to"), state->targetLanguage);
    query.addQueryItem(QStringLiteral("appKey"), appKey);
    query.addQueryItem(QStringLiteral("salt"), salt);
    query.addQueryItem(QStringLiteral("sign"), sign);
    query.addQueryItem(QStringLiteral("signType"), QStringLiteral("v3"));
    query.addQueryItem(QStringLiteral("curtime"), curtime);
    query.addQueryItem(QStringLiteral("scene"), state->scene);
    *request = snapCoveFormRequest(snapCoveJoinUrl(base, QStringLiteral("/api")));
    state->contentType = QByteArrayLiteral("application/x-www-form-urlencoded");
    *body = query.toString(QUrl::FullyEncoded).toUtf8();
    return true;
}

bool SnapCoveTranslateService::snapCoveBuildYoudaoImage(const std::shared_ptr<RequestState>& state,
                                                        QNetworkRequest* request, QByteArray* body)
{
    QString urlError;
    const QUrl base = snapCoveConfiguredBaseUrl(
        translateconfig::YoudaoBaseUrl, QStringLiteral("https://openapi.youdao.com"), &urlError);
    if (!urlError.isEmpty())
    {
        state->error = urlError;
        return false;
    }
    QString imageError;
    const QByteArray imageBytes = snapCovePrepareImage(state->image, 3500000, &imageError);
    if (imageBytes.isEmpty())
    {
        if (!state->completed)
        {
            SnapCoveTranslateResult result;
            result.requestId = state->requestId;
            result.provider = state->provider;
            snapCoveFinish(state, false, result, imageError);
        }
        return false;
    }
    const QString encoded = QString::fromLatin1(imageBytes.toBase64());
    const QString appKey = snapCoveConfigString(translateconfig::YoudaoAppKey).trimmed();
    const QString appSecret = snapCoveConfigString(translateconfig::YoudaoAppSecret).trimmed();
    const QString salt = QUuid::createUuid().toString(QUuid::WithoutBraces);
    const QString curtime = QString::number(QDateTime::currentSecsSinceEpoch());
    const QString sign =
        snapCoveSha256Hex(appKey + snapCoveYoudaoTruncate(encoded) + salt + curtime + appSecret);
    QUrlQuery query;
    query.addQueryItem(QStringLiteral("type"), QStringLiteral("1"));
    query.addQueryItem(QStringLiteral("from"), state->sourceLanguage);
    query.addQueryItem(QStringLiteral("to"), state->targetLanguage);
    query.addQueryItem(QStringLiteral("appKey"), appKey);
    query.addQueryItem(QStringLiteral("salt"), salt);
    query.addQueryItem(QStringLiteral("sign"), sign);
    query.addQueryItem(QStringLiteral("signType"), QStringLiteral("v3"));
    query.addQueryItem(QStringLiteral("curtime"), curtime);
    query.addQueryItem(QStringLiteral("docType"), QStringLiteral("json"));
    query.addQueryItem(QStringLiteral("render"), QStringLiteral("1"));
    query.addQueryItem(QStringLiteral("q"), encoded);
    query.addQueryItem(QStringLiteral("scene"), state->scene);
    *request = snapCoveFormRequest(snapCoveJoinUrl(base, QStringLiteral("/ocrtransapi/v2")));
    state->contentType = QByteArrayLiteral("application/x-www-form-urlencoded");
    *body = query.toString(QUrl::FullyEncoded).toUtf8();
    return true;
}

bool SnapCoveTranslateService::snapCoveBuildBaiduText(const std::shared_ptr<RequestState>& state,
                                                      QNetworkRequest* request, QByteArray* body)
{
    QString urlError;
    const QUrl base = snapCoveConfiguredBaseUrl(
        translateconfig::BaiduBaseUrl, QStringLiteral("https://fanyi-api.baidu.com"), &urlError);
    if (!urlError.isEmpty())
    {
        state->error = urlError;
        return false;
    }
    const QString appId = snapCoveConfigString(translateconfig::BaiduAppId).trimmed();
    const QString secret = snapCoveConfigString(translateconfig::BaiduAppSecret).trimmed();
    const QString salt = QString::number(QDateTime::currentMSecsSinceEpoch()) +
                         QString::number(QRandomGenerator::global()->bounded(1000, 9999));
    const QString sign = snapCoveMd5Hex(appId + state->text + salt + secret);
    QUrlQuery query;
    query.addQueryItem(QStringLiteral("q"), state->text);
    query.addQueryItem(QStringLiteral("from"), state->sourceLanguage);
    query.addQueryItem(QStringLiteral("to"), state->targetLanguage);
    query.addQueryItem(QStringLiteral("appid"), appId);
    query.addQueryItem(QStringLiteral("salt"), salt);
    query.addQueryItem(QStringLiteral("sign"), sign);
    query.addQueryItem(QStringLiteral("scene"), state->scene);
    *request =
        snapCoveFormRequest(snapCoveJoinUrl(base, QStringLiteral("/api/trans/vip/translate")));
    state->contentType = QByteArrayLiteral("application/x-www-form-urlencoded");
    *body = query.toString(QUrl::FullyEncoded).toUtf8();
    return true;
}

bool SnapCoveTranslateService::snapCoveBuildBaiduImage(const std::shared_ptr<RequestState>& state,
                                                       QNetworkRequest* request, QByteArray* body)
{
    QString urlError;
    const QUrl base = snapCoveConfiguredBaseUrl(
        translateconfig::BaiduBaseUrl, QStringLiteral("https://fanyi-api.baidu.com"), &urlError);
    if (!urlError.isEmpty())
    {
        state->error = urlError;
        return false;
    }
    QString imageError;
    const QByteArray imageBytes = snapCovePrepareImage(state->image, 4000000, &imageError);
    if (imageBytes.isEmpty())
    {
        if (!state->completed)
        {
            SnapCoveTranslateResult result;
            result.requestId = state->requestId;
            result.provider = state->provider;
            snapCoveFinish(state, false, result, imageError);
        }
        return false;
    }
    const QString appId = snapCoveConfigString(translateconfig::BaiduAppId).trimmed();
    const QString secret = snapCoveConfigString(translateconfig::BaiduAppSecret).trimmed();
    const QString salt = QUuid::createUuid().toString(QUuid::WithoutBraces);
    const QString cuid = QStringLiteral("APICUID");
    const QString mac = QStringLiteral("mac");
    const QString imageMd5 = snapCoveMd5Hex(imageBytes);
    const QString sign = snapCoveMd5Hex(appId + imageMd5 + salt + cuid + mac + secret);
    const bool pngImage = imageBytes.startsWith("\x89PNG\r\n\x1A\n");
    const QString imageFileName =
        pngImage ? QStringLiteral("image.png") : QStringLiteral("image.jpg");
    const QByteArray imageMime =
        pngImage ? QByteArrayLiteral("image/png") : QByteArrayLiteral("image/jpeg");
    const QString boundary =
        QStringLiteral("----SnapCoveBoundary%1").arg(QUuid::createUuid().toString(QUuid::Id128));
    QByteArray multipart;
    const auto appendField = [&multipart, &boundary](const QString& name, const QString& value)
    {
        multipart += QByteArrayLiteral("--") + boundary.toLatin1() + QByteArrayLiteral("\r\n");
        multipart += QByteArrayLiteral("Content-Disposition: form-data; name=\"") + name.toUtf8() +
                     QByteArrayLiteral("\"\r\n\r\n") + value.toUtf8() + QByteArrayLiteral("\r\n");
    };
    appendField(QStringLiteral("from"), state->sourceLanguage);
    appendField(QStringLiteral("to"), state->targetLanguage);
    appendField(QStringLiteral("appid"), appId);
    appendField(QStringLiteral("salt"), salt);
    appendField(QStringLiteral("cuid"), cuid);
    appendField(QStringLiteral("mac"), mac);
    appendField(QStringLiteral("version"), QStringLiteral("3"));
    appendField(QStringLiteral("paste"), QStringLiteral("1"));
    appendField(QStringLiteral("sign"), sign);
    appendField(QStringLiteral("scene"), state->scene);
    multipart += QByteArrayLiteral("--") + boundary.toLatin1() + QByteArrayLiteral("\r\n");
    multipart += QByteArrayLiteral("Content-Disposition: form-data; name=\"image\"; filename=\"") +
                 imageFileName.toUtf8() + QByteArrayLiteral("\"\r\n");
    multipart += QByteArrayLiteral("Content-Type: ") + imageMime + QByteArrayLiteral("\r\n\r\n");
    multipart += imageBytes;
    multipart += QByteArrayLiteral("\r\n--") + boundary.toLatin1() + QByteArrayLiteral("--\r\n");
    *request = QNetworkRequest(snapCoveJoinUrl(base, QStringLiteral("/api/trans/sdk/picture")));
    request->setRawHeader("Accept", "application/json,image/*");
    state->contentType = QByteArrayLiteral("multipart/form-data; boundary=") + boundary.toLatin1();
    *body = multipart;
    return true;
}

bool SnapCoveTranslateService::snapCoveBuildCloud(const std::shared_ptr<RequestState>& state,
                                                  QNetworkRequest* request, QByteArray* body)
{
    QString urlError;
    const QUrl base =
        snapCoveConfiguredBaseUrl(translateconfig::CloudBaseUrl, QString(), &urlError);
    if (!urlError.isEmpty())
    {
        state->error = urlError;
        return false;
    }
    const QString provider =
        snapCoveConfigString(translateconfig::CloudProvider, QStringLiteral("default"))
            .trimmed()
            .toLower();
    const QString prefix = snapCoveCloudProviderPath(provider);
    QJsonObject payload;
    payload.insert(QStringLiteral("sourceLang"), state->sourceLanguage);
    payload.insert(QStringLiteral("targetLang"), state->targetLanguage);
    payload.insert(QStringLiteral("scene"), state->scene);
    QString endpoint;
    if (state->kind == SnapCoveTranslateKind::Text)
    {
        QJsonObject block;
        block.insert(QStringLiteral("id"), QStringLiteral("snapcove-text"));
        block.insert(QStringLiteral("sourceText"), state->text);
        block.insert(QStringLiteral("text"), state->text);
        block.insert(QStringLiteral("type"), QStringLiteral("paragraph"));
        QJsonObject pos;
        pos.insert(QStringLiteral("x"), 0);
        pos.insert(QStringLiteral("y"), 0);
        pos.insert(QStringLiteral("w"), 100);
        pos.insert(QStringLiteral("h"), 24);
        block.insert(QStringLiteral("pos"), pos);
        payload.insert(QStringLiteral("translateTexts"), QJsonArray{block});
        endpoint = prefix + QStringLiteral("/text");
    }
    else
    {
        QString imageError;
        const QByteArray imageBytes = snapCovePrepareImage(state->image, 15000000, &imageError);
        if (imageBytes.isEmpty())
        {
            if (!state->completed)
            {
                SnapCoveTranslateResult result;
                result.requestId = state->requestId;
                result.kind = state->kind;
                result.provider = state->provider;
                snapCoveFinish(state, false, result, imageError);
            }
            return false;
        }
        payload.insert(QStringLiteral("content"), QString::fromLatin1(imageBytes.toBase64()));
        endpoint = prefix + QStringLiteral("/image");
    }
    *request = snapCoveJsonRequest(snapCoveJoinUrl(base, endpoint));
    *body = QJsonDocument(payload).toJson(QJsonDocument::Compact);
    return true;
}

void SnapCoveTranslateService::snapCoveParseResponse(const std::shared_ptr<RequestState>& state,
                                                     const QByteArray& responseBody, int httpStatus,
                                                     const QString& networkError)
{
    SnapCoveTranslateResult result;
    result.requestId = state->requestId;
    result.kind = state->kind;
    result.provider = state->provider;
    result.sourceLanguage = state->sourceLanguage;
    result.targetLanguage = state->targetLanguage;

    if (state->timedOut)
    {
        snapCoveFinish(state, false, result, QStringLiteral("请求超时，请检查网络后重试"));
        return;
    }
    if (state->responseTooLarge)
    {
        snapCoveFinish(state, false, result, QStringLiteral("翻译服务响应过大"));
        return;
    }
    if (!networkError.isEmpty() && httpStatus <= 0)
    {
        if (networkError.contains(QStringLiteral("timed out"), Qt::CaseInsensitive) ||
            networkError.contains(QStringLiteral("超时")))
        {
            snapCoveFinish(state, false, result, QStringLiteral("请求超时，请检查网络后重试"));
            return;
        }
        snapCoveFinish(state, false, result, QStringLiteral("网络请求失败：%1").arg(networkError));
        return;
    }

    if (state->provider == SnapCoveTranslateProvider::Baidu &&
        state->kind == SnapCoveTranslateKind::Image && httpStatus >= 200 && httpStatus < 300 &&
        networkError.isEmpty())
    {
        const QImage image = QImage::fromData(responseBody);
        if (!image.isNull())
        {
            result.ok = true;
            result.renderedImage = image;
            if (!state->text.trimmed().isEmpty())
            {
                result.sourceText = state->text;
            }
            snapCoveFinish(state, true, result);
            return;
        }
    }

    QJsonParseError parseError{};
    const QJsonDocument document = QJsonDocument::fromJson(responseBody, &parseError);
    if (parseError.error != QJsonParseError::NoError || !document.isObject())
    {
        snapCoveFinish(state, false, result,
                       httpStatus >= 400 ? QStringLiteral("翻译服务返回 HTTP %1").arg(httpStatus)
                                         : QStringLiteral("翻译服务返回了无法解析的数据"));
        return;
    }
    const QJsonObject root = document.object();

    if (state->provider == SnapCoveTranslateProvider::Youdao)
    {
        const QString errorCode = snapCoveJsonString(root.value(QStringLiteral("errorCode")));
        if ((httpStatus >= 400) || (!errorCode.isEmpty() && errorCode != QStringLiteral("0")))
        {
            const QString code = errorCode.isEmpty() ? QString::number(httpStatus) : errorCode;
            QString message = root.value(QStringLiteral("errorMsg")).toString();
            if (message.isEmpty())
            {
                const QString hint = snapCoveYoudaoErrorHint(code);
                message = hint.isEmpty() ? QStringLiteral("有道错误码 %1").arg(code)
                                         : QStringLiteral("有道错误码 %1：%2").arg(code, hint);
            }
            snapCoveFinish(state, false, result, message);
            return;
        }
        if (state->kind == SnapCoveTranslateKind::Text)
        {
            const QJsonArray translation = root.value(QStringLiteral("translation")).toArray();
            QStringList lines;
            for (const QJsonValue& value : translation)
            {
                lines.append(value.toString());
            }
            result.translatedText = lines.join(QLatin1Char('\n'));
            result.sourceText = state->text.isEmpty()
                                    ? root.value(QStringLiteral("query")).toString()
                                    : state->text;
            const QString detected = root.value(QStringLiteral("l")).toString();
            if (!detected.isEmpty())
            {
                result.sourceLanguage = detected;
            }
            snapCoveFinish(state, !result.translatedText.isEmpty(), result,
                           result.translatedText.isEmpty() ? QStringLiteral("有道翻译未返回译文")
                                                           : QString());
            return;
        }

        const QJsonArray regions = root.value(QStringLiteral("resRegions")).toArray();
        QStringList sourceParts;
        QStringList targetParts;
        for (const QJsonValue& value : regions)
        {
            if (!value.isObject())
            {
                continue;
            }
            const QJsonObject object = value.toObject();
            const SnapCoveTranslatedBlock regionBlock = snapCoveBlockFromObject(object);
            const QJsonArray lines = object.value(QStringLiteral("lines")).toArray();
            if (!regionBlock.sourceText.isEmpty())
            {
                sourceParts.append(regionBlock.sourceText);
            }
            else
            {
                for (const QJsonValue& lineValue : lines)
                {
                    if (!lineValue.isObject())
                    {
                        continue;
                    }
                    const SnapCoveTranslatedBlock lineBlock =
                        snapCoveBlockFromObject(lineValue.toObject(), regionBlock.box);
                    if (!lineBlock.sourceText.isEmpty())
                    {
                        sourceParts.append(lineBlock.sourceText);
                    }
                }
            }
            if (!regionBlock.translatedText.isEmpty())
            {
                targetParts.append(regionBlock.translatedText);
                result.blocks.append(regionBlock);
                continue;
            }
            for (const QJsonValue& lineValue : lines)
            {
                if (!lineValue.isObject())
                {
                    continue;
                }
                SnapCoveTranslatedBlock lineBlock =
                    snapCoveBlockFromObject(lineValue.toObject(), regionBlock.box);
                if (lineBlock.translatedText.isEmpty())
                {
                    continue;
                }
                if (lineBlock.sourceText.isEmpty())
                {
                    lineBlock.sourceText = regionBlock.sourceText;
                }
                targetParts.append(lineBlock.translatedText);
                result.blocks.append(lineBlock);
            }
        }
        result.sourceText = sourceParts.join(QLatin1Char('\n'));
        result.translatedText = targetParts.join(QLatin1Char('\n'));
        result.sourceLanguage =
            root.value(QStringLiteral("lanFrom")).toString(result.sourceLanguage);
        result.targetLanguage = root.value(QStringLiteral("lanTo")).toString(result.targetLanguage);
        const QJsonObject data = root.value(QStringLiteral("data")).toObject();
        const auto decodeRendered = [](const QJsonValue& value)
        {
            QString encoded = value.toString();
            if (encoded.startsWith(QStringLiteral("data:")))
            {
                encoded = encoded.mid(encoded.indexOf(QLatin1Char(',')) + 1);
            }
            return encoded.isEmpty() ? QImage{}
                                     : QImage::fromData(QByteArray::fromBase64(encoded.toLatin1()));
        };
        for (const QString& key : {QStringLiteral("renderImage"), QStringLiteral("translatedImage"),
                                   QStringLiteral("image"), QStringLiteral("resultImage")})
        {
            result.renderedImage = decodeRendered(root.value(key));
            if (!result.renderedImage.isNull())
            {
                break;
            }
        }
        if (result.renderedImage.isNull())
        {
            for (const QString& key : {QStringLiteral("renderImage"),
                                       QStringLiteral("translatedImage")})
            {
                result.renderedImage = decodeRendered(data.value(key));
                if (!result.renderedImage.isNull())
                {
                    break;
                }
            }
        }
        if (result.renderedImage.isNull() && !result.blocks.isEmpty())
        {
            result.renderedImage = snapCoveRenderTranslatedImage(state->image, result.blocks);
        }
        snapCoveFinish(state,
                       !result.translatedText.isEmpty() || !result.blocks.isEmpty() ||
                           !result.renderedImage.isNull(),
                       result,
                       result.translatedText.isEmpty() && result.blocks.isEmpty() &&
                               result.renderedImage.isNull()
                           ? QStringLiteral("有道图片翻译未识别到文字")
                           : QString());
        return;
    }

    if (state->provider == SnapCoveTranslateProvider::Baidu)
    {
        const QString errorCode = snapCoveJsonString(root.value(QStringLiteral("error_code")));
        if ((httpStatus >= 400) || (!errorCode.isEmpty() && errorCode != QStringLiteral("0")))
        {
            const QString code = errorCode.isEmpty() ? QString::number(httpStatus) : errorCode;
            QString message = root.value(QStringLiteral("error_msg")).toString();
            if (message.isEmpty())
            {
                const QString hint = snapCoveBaiduErrorHint(code);
                message = hint.isEmpty() ? QStringLiteral("百度错误码 %1").arg(code)
                                         : QStringLiteral("百度错误码 %1：%2").arg(code, hint);
            }
            snapCoveFinish(state, false, result, message);
            return;
        }
        if (state->kind == SnapCoveTranslateKind::Text)
        {
            const QJsonArray items = root.value(QStringLiteral("trans_result")).toArray();
            QStringList lines;
            for (const QJsonValue& value : items)
            {
                if (value.isObject())
                {
                    lines.append(value.toObject().value(QStringLiteral("dst")).toString());
                }
            }
            result.sourceText = state->text;
            result.translatedText = lines.join(QLatin1Char('\n'));
            result.sourceLanguage =
                root.value(QStringLiteral("from")).toString(result.sourceLanguage);
            result.targetLanguage =
                root.value(QStringLiteral("to")).toString(result.targetLanguage);
            snapCoveFinish(state, !result.translatedText.isEmpty(), result,
                           result.translatedText.isEmpty() ? QStringLiteral("百度翻译未返回译文")
                                                           : QString());
            return;
        }
        const QJsonObject data = root.value(QStringLiteral("data")).toObject();
        QJsonArray content = data.value(QStringLiteral("content")).toArray();
        if (content.isEmpty())
        {
            content = root.value(QStringLiteral("content")).toArray();
        }
        result.blocks = snapCoveBlocksFromJson(content);
        for (const SnapCoveTranslatedBlock& block : result.blocks)
        {
            if (!result.sourceText.isEmpty())
            {
                result.sourceText += QLatin1Char('\n');
            }
            if (!result.translatedText.isEmpty())
            {
                result.translatedText += QLatin1Char('\n');
            }
            result.sourceText += block.sourceText;
            result.translatedText += block.translatedText;
        }
        QString encoded = data.value(QStringLiteral("renderImage")).toString();
        if (encoded.isEmpty())
        {
            encoded = data.value(QStringLiteral("image")).toString();
        }
        if (encoded.isEmpty())
        {
            encoded = root.value(QStringLiteral("renderImage")).toString();
        }
        if (encoded.isEmpty())
        {
            encoded = root.value(QStringLiteral("image")).toString();
        }
        if (encoded.startsWith(QStringLiteral("data:")))
        {
            encoded = encoded.mid(encoded.indexOf(QLatin1Char(',')) + 1);
        }
        if (!encoded.isEmpty())
        {
            result.renderedImage = QImage::fromData(QByteArray::fromBase64(encoded.toLatin1()));
        }
        if (result.renderedImage.isNull() && !result.blocks.isEmpty())
        {
            result.renderedImage = snapCoveRenderTranslatedImage(state->image, result.blocks);
        }
        result.sourceLanguage = data.value(QStringLiteral("from")).toString(result.sourceLanguage);
        result.targetLanguage = data.value(QStringLiteral("to")).toString(result.targetLanguage);
        snapCoveFinish(state,
                       !result.translatedText.isEmpty() || !result.blocks.isEmpty() ||
                           !result.renderedImage.isNull(),
                       result,
                       result.translatedText.isEmpty() && result.blocks.isEmpty() &&
                               result.renderedImage.isNull()
                           ? QStringLiteral("百度图片翻译未识别到文字")
                           : QString());
        return;
    }

    const int code = root.contains(QStringLiteral("code"))
                         ? snapCoveJsonInt(root.value(QStringLiteral("code")), -1)
                         : 0;
    if (httpStatus >= 400 || code != 0)
    {
        snapCoveFinish(state, false, result,
                       snapCoveCloudErrorMessage(root, responseBody, httpStatus));
        return;
    }
    const QJsonObject data = snapCoveResponseData(root);
    result.sourceText = data.value(QStringLiteral("sourceText")).toString();
    result.translatedText = data.value(QStringLiteral("translatedText")).toString();
    result.sourceLanguage = data.value(QStringLiteral("srcLang")).toString(result.sourceLanguage);
    result.targetLanguage = data.value(QStringLiteral("dstLang")).toString(result.targetLanguage);
    if (state->kind == SnapCoveTranslateKind::Image)
    {
        result.blocks = snapCoveBlocksFromJson(data.value(QStringLiteral("translateTexts")).toArray());
    }
    if (result.sourceText.isEmpty())
    {
        result.sourceText = data.value(QStringLiteral("ocrText")).toString();
    }
    if (result.translatedText.isEmpty())
    {
        QStringList lines;
        for (const SnapCoveTranslatedBlock& block : result.blocks)
        {
            lines.append(block.translatedText);
        }
        result.translatedText = lines.join(QLatin1Char('\n'));
    }
    if (result.sourceText.isEmpty())
    {
        result.sourceText = state->text;
    }
    QString encoded = data.value(QStringLiteral("renderImage")).toString();
    if (encoded.startsWith(QStringLiteral("data:")))
    {
        encoded = encoded.mid(encoded.indexOf(QLatin1Char(',')) + 1);
    }
    if (!encoded.isEmpty())
    {
        result.renderedImage = QImage::fromData(QByteArray::fromBase64(encoded.toLatin1()));
    }
    if (result.renderedImage.isNull() && state->kind == SnapCoveTranslateKind::Image &&
        !result.blocks.isEmpty())
    {
        result.renderedImage = snapCoveRenderTranslatedImage(state->image, result.blocks);
    }
    snapCoveFinish(state, !result.translatedText.isEmpty() || !result.renderedImage.isNull(),
                   result,
                   result.translatedText.isEmpty() && result.renderedImage.isNull()
                       ? QStringLiteral("云端翻译未返回译文")
                       : QString());
}

} // namespace snapcove
