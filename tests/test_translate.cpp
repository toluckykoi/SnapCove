// @Author      ：幸运锦鲤
// @Time        : 2026-12-20
// @version     : C++
// @Update time : 2026-12-23
// @Description : 翻译服务测试（本地 HTTP 服务模拟）

#include <snapcove/SnapCoveConfigServiceInterface.h>
#include <snapcove/SnapCoveTranslateService.h>
#include <snapcove/SnapCoveTranslateTypes.h>

#include <QBuffer>
#include <QCryptographicHash>
#include <QDateTime>
#include <QElapsedTimer>
#include <QHostAddress>
#include <QHash>
#include <QImage>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonParseError>
#include <QMap>
#include <QNetworkProxy>
#include <QPainter>
#include <QPointer>
#include <QRegularExpression>
#include <QSet>
#include <QStringList>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTest>
#include <QUrl>
#include <QUrlQuery>

#include <algorithm>
#include <functional>
#include <optional>
#include <utility>

using namespace snapcove;

namespace
{

struct SnapCoveHttpRequest
{
    QString method;
    QString path;
    QMap<QByteArray, QByteArray> headers;
    QByteArray body;
};

struct SnapCoveHttpResponse
{
    int status = 200;
    QByteArray contentType = QByteArrayLiteral("application/json");
    QByteArray body;
    QMap<QByteArray, QByteArray> headers;
};

QByteArray snapCoveStatusText(int status)
{
    switch (status)
    {
    case 200:
        return QByteArrayLiteral("OK");
    case 400:
        return QByteArrayLiteral("Bad Request");
    case 401:
        return QByteArrayLiteral("Unauthorized");
    case 403:
        return QByteArrayLiteral("Forbidden");
    case 404:
        return QByteArrayLiteral("Not Found");
    case 429:
        return QByteArrayLiteral("Too Many Requests");
    case 500:
        return QByteArrayLiteral("Internal Server Error");
    default:
        return QByteArrayLiteral("Response");
    }
}

SnapCoveHttpResponse snapCoveJsonResponse(const QJsonObject& object, int status = 200)
{
    return SnapCoveHttpResponse{status,
                                QByteArrayLiteral("application/json"),
                                QJsonDocument(object).toJson(QJsonDocument::Compact),
                                {}};
}

QJsonObject snapCoveObject(std::initializer_list<QPair<QString, QJsonValue>> values)
{
    QJsonObject object;
    for (const auto& entry : values)
    {
        object.insert(entry.first, entry.second);
    }
    return object;
}

class SnapCoveLocalHttpServer final : public QObject
{
  public:
    using Handler = std::function<std::optional<SnapCoveHttpResponse>(const SnapCoveHttpRequest&)>;
    using DeferredResponder = std::function<void(SnapCoveHttpResponse)>;
    using DeferredHandler = std::function<void(const SnapCoveHttpRequest&, DeferredResponder)>;

    explicit SnapCoveLocalHttpServer(QObject* parent = nullptr) : QObject(parent)
    {
        connect(&server_, &QTcpServer::newConnection, this,
                [this] { snapCoveAcceptConnections(); });
        listening_ = server_.listen(QHostAddress::LocalHost, 0);
    }

    ~SnapCoveLocalHttpServer() override
    {
        const QSet<QTcpSocket*> sockets = sockets_;
        for (QTcpSocket* socket : sockets)
        {
            socket->disconnect(this);
            socket->abort();
        }
        server_.close();
    }

    bool isListening() const
    {
        return listening_;
    }

    QUrl url() const
    {
        return QUrl(QStringLiteral("http://127.0.0.1:%1").arg(server_.serverPort()));
    }

    void on(const QString& method, const QString& path, Handler handler)
    {
        handlers_.insert(method.trimmed().toUpper() + QLatin1Char(' ') + path, std::move(handler));
    }

    void onDeferred(const QString& method, const QString& path, DeferredHandler handler)
    {
        deferredHandlers_.insert(method.trimmed().toUpper() + QLatin1Char(' ') + path,
                                 std::move(handler));
    }

    QVector<SnapCoveHttpRequest> requests() const
    {
        return requests_;
    }

    int requestCount() const
    {
        return requests_.size();
    }

  private:
    void snapCoveAcceptConnections()
    {
        while (server_.hasPendingConnections())
        {
            QTcpSocket* socket = server_.nextPendingConnection();
            sockets_.insert(socket);
            buffers_.insert(socket, {});
            connect(socket, &QTcpSocket::readyRead, this,
                    [this, socket] { snapCoveReadSocket(socket); });
            connect(socket, &QTcpSocket::disconnected, this,
                    [this, socket]
                    {
                        buffers_.remove(socket);
                        handled_.remove(socket);
                        sockets_.remove(socket);
                        socket->deleteLater();
                    });
        }
    }

    void snapCoveReadSocket(QTcpSocket* socket)
    {
        if (!buffers_.contains(socket) || handled_.contains(socket))
        {
            return;
        }
        QByteArray& buffer = buffers_[socket];
        buffer.append(socket->readAll());

        const qsizetype headerEnd = buffer.indexOf("\r\n\r\n");
        if (headerEnd < 0)
        {
            return;
        }

        QList<QByteArray> lines = buffer.left(headerEnd).split('\n');
        for (QByteArray& line : lines)
        {
            if (line.endsWith('\r'))
            {
                line.chop(1);
            }
        }
        if (lines.isEmpty())
        {
            snapCoveSendResponse(socket, snapCoveJsonResponse({}, 400));
            return;
        }
        const QList<QByteArray> requestParts = lines.takeFirst().split(' ');
        if (requestParts.size() < 2)
        {
            snapCoveSendResponse(socket, snapCoveJsonResponse({}, 400));
            return;
        }

        SnapCoveHttpRequest request;
        request.method = QString::fromLatin1(requestParts.at(0)).toUpper();
        const QUrl targetUrl(QString::fromLatin1(requestParts.at(1)));
        request.path = targetUrl.path();
        for (const QByteArray& line : lines)
        {
            const qsizetype separator = line.indexOf(':');
            if (separator <= 0)
            {
                continue;
            }
            request.headers.insert(line.left(separator).trimmed().toLower(),
                                   line.mid(separator + 1).trimmed());
        }

        bool contentLengthOk = true;
        const qsizetype contentLength =
            request.headers.value(QByteArrayLiteral("content-length")).toLongLong(&contentLengthOk);
        if (!contentLengthOk || contentLength < 0 || buffer.size() < headerEnd + 4 + contentLength)
        {
            return;
        }

        request.body = buffer.mid(headerEnd + 4, contentLength);
        handled_.insert(socket);
        requests_.append(request);

        const QString key = request.method + QLatin1Char(' ') + request.path;
        std::optional<SnapCoveHttpResponse> response;
        const auto handler = handlers_.constFind(key);
        if (handler != handlers_.constEnd())
        {
            response = handler.value()(request);
        }
        else if (const auto deferred = deferredHandlers_.constFind(key);
                 deferred != deferredHandlers_.constEnd())
        {
            const QPointer<SnapCoveLocalHttpServer> guardedServer(this);
            const QPointer<QTcpSocket> guardedSocket(socket);
            deferred.value()(request,
                             [guardedServer, guardedSocket](SnapCoveHttpResponse deferredResponse)
                             {
                                 if (guardedServer && guardedSocket)
                                 {
                                     guardedServer->snapCoveSendResponse(guardedSocket.data(),
                                                                         deferredResponse);
                                 }
                             });
            return;
        }
        else
        {
            response = snapCoveJsonResponse(
                snapCoveObject({{QStringLiteral("message"), QStringLiteral("not found")}}), 404);
        }
        if (response)
        {
            snapCoveSendResponse(socket, *response);
        }
    }

    void snapCoveSendResponse(QTcpSocket* socket, const SnapCoveHttpResponse& response)
    {
        QByteArray payload = QByteArrayLiteral("HTTP/1.1 ") + QByteArray::number(response.status) +
                             ' ' + snapCoveStatusText(response.status) + QByteArrayLiteral("\r\n");
        payload +=
            QByteArrayLiteral("Content-Type: ") + response.contentType + QByteArrayLiteral("\r\n");
        payload += QByteArrayLiteral("Content-Length: ") +
                   QByteArray::number(static_cast<qint64>(response.body.size())) +
                   QByteArrayLiteral("\r\n");
        for (auto header = response.headers.cbegin(); header != response.headers.cend(); ++header)
        {
            payload +=
                header.key() + QByteArrayLiteral(": ") + header.value() + QByteArrayLiteral("\r\n");
        }
        payload += QByteArrayLiteral("Connection: close\r\n\r\n");
        payload += response.body;
        handled_.insert(socket);
        socket->write(payload);
        socket->flush();
        socket->disconnectFromHost();
    }

    QTcpServer server_;
    bool listening_ = false;
    QHash<QString, Handler> handlers_;
    QHash<QString, DeferredHandler> deferredHandlers_;
    QHash<QTcpSocket*, QByteArray> buffers_;
    QSet<QTcpSocket*> sockets_;
    QSet<QTcpSocket*> handled_;
    QVector<SnapCoveHttpRequest> requests_;
};

class SnapCoveTestConfig final : public SnapCoveConfigServiceInterface
{
  public:
    void set(const char* key, const QVariant& value)
    {
        set(QString::fromLatin1(key), value);
    }

    void set(const QString& key, const QVariant& value)
    {
        snapCoveValues_.insert(key, value);
        const auto observers = snapCoveObservers_;
        for (const auto& observer : observers)
        {
            if (observer)
            {
                observer(key, value);
            }
        }
    }

    bool registerSchema(const QVector<SnapCoveConfigItemSchema>& items, QString* error) override
    {
        snapCoveSchemas_ = items;
        if (error)
        {
            error->clear();
        }
        return true;
    }

    QVariant value(const QString& key) const override
    {
        return snapCoveValues_.value(key);
    }

    bool setValue(const QString& key, const QVariant& value, QString* error) override
    {
        set(key, value);
        if (error)
        {
            error->clear();
        }
        return true;
    }

    bool reset(const QString& key, QString* error) override
    {
        snapCoveValues_.remove(key);
        if (error)
        {
            error->clear();
        }
        return true;
    }

    bool resetPage(const QString&, QString* error) override
    {
        if (error)
        {
            error->clear();
        }
        return true;
    }

    bool resetAll(QString* error) override
    {
        snapCoveValues_.clear();
        if (error)
        {
            error->clear();
        }
        return true;
    }

    bool exportTo(const QString&, QString* error) override
    {
        if (error)
        {
            *error = QStringLiteral("not supported");
        }
        return false;
    }

    bool importFrom(const QString&, QString* error) override
    {
        if (error)
        {
            *error = QStringLiteral("not supported");
        }
        return false;
    }

    int addObserver(std::function<void(const QString&, const QVariant&)> observer) override
    {
        const int token = snapCoveNextObserverToken_++;
        snapCoveObservers_.insert(token, std::move(observer));
        return token;
    }

    void removeObserver(int token) override
    {
        snapCoveObservers_.remove(token);
    }

    QVector<SnapCoveConfigItemSchema> schemas() const override
    {
        return snapCoveSchemas_;
    }

  private:
    QHash<QString, QVariant> snapCoveValues_;
    QVector<SnapCoveConfigItemSchema> snapCoveSchemas_;
    QMap<int, std::function<void(const QString&, const QVariant&)>> snapCoveObservers_;
    int snapCoveNextObserverToken_ = 1;
};

QByteArray snapCoveHeader(const SnapCoveHttpRequest& request, const char* name)
{
    return request.headers.value(QByteArray(name).toLower());
}

QString snapCoveDecodeFormComponent(const QByteArray& value)
{
    return QUrl::fromPercentEncoding(value);
}

QMap<QString, QString> snapCoveParseForm(const QByteArray& body)
{
    QMap<QString, QString> fields;
    for (const QByteArray& part : body.split('&'))
    {
        if (part.isEmpty())
        {
            continue;
        }
        const qsizetype separator = part.indexOf('=');
        const QByteArray rawKey = separator < 0 ? part : part.left(separator);
        const QByteArray rawValue = separator < 0 ? QByteArray{} : part.mid(separator + 1);
        fields.insert(snapCoveDecodeFormComponent(rawKey), snapCoveDecodeFormComponent(rawValue));
    }
    return fields;
}

QJsonObject snapCoveParseJson(const QByteArray& body, bool* ok = nullptr)
{
    QJsonParseError parseError{};
    const QJsonDocument document = QJsonDocument::fromJson(body, &parseError);
    const bool valid = parseError.error == QJsonParseError::NoError && document.isObject();
    if (ok)
    {
        *ok = valid;
    }
    return valid ? document.object() : QJsonObject{};
}

struct SnapCoveMultipartForm
{
    bool valid = false;
    QMap<QString, QString> fields;
    QString fileName;
    QByteArray fileContentType;
    QByteArray fileData;
};

SnapCoveMultipartForm snapCoveParseMultipart(const SnapCoveHttpRequest& request)
{
    SnapCoveMultipartForm result;
    const QString contentType = QString::fromLatin1(snapCoveHeader(request, "content-type"));
    const QRegularExpression boundaryPattern(QStringLiteral("boundary=(?:\"([^\"]+)\"|([^;\\s]+))"),
                                             QRegularExpression::CaseInsensitiveOption);
    const QRegularExpressionMatch boundaryMatch = boundaryPattern.match(contentType);
    const QString boundary =
        boundaryMatch.captured(1).isEmpty() ? boundaryMatch.captured(2) : boundaryMatch.captured(1);
    if (boundary.isEmpty())
    {
        return result;
    }

    const QByteArray delimiter = QByteArrayLiteral("--") + boundary.toLatin1();
    const QRegularExpression namePattern(QStringLiteral("(?:^|;\\s*)name=\"([^\"]+)\""));
    const QRegularExpression fileNamePattern(QStringLiteral("(?:^|;\\s*)filename=\"([^\"]*)\""));
    qsizetype position = 0;
    while (true)
    {
        const qsizetype start = request.body.indexOf(delimiter, position);
        if (start < 0)
        {
            break;
        }
        qsizetype partStart = start + delimiter.size();
        if (request.body.mid(partStart, 2) == QByteArrayLiteral("--"))
        {
            result.valid = true;
            break;
        }
        if (request.body.mid(partStart, 2) == QByteArrayLiteral("\r\n"))
        {
            partStart += 2;
        }
        const qsizetype headerEnd = request.body.indexOf("\r\n\r\n", partStart);
        if (headerEnd < 0)
        {
            break;
        }
        const qsizetype next = request.body.indexOf(delimiter, headerEnd + 4);
        if (next < 0)
        {
            break;
        }

        const QByteArray partHeaders = request.body.mid(partStart, headerEnd - partStart);
        QByteArray payload = request.body.mid(headerEnd + 4, next - (headerEnd + 4));
        if (payload.endsWith(QByteArrayLiteral("\r\n")))
        {
            payload.chop(2);
        }
        result.valid = true;

        QByteArray disposition;
        QByteArray partContentType;
        for (const QByteArray& line : partHeaders.split('\n'))
        {
            const QByteArray trimmed = line.trimmed();
            const qsizetype separator = trimmed.indexOf(':');
            if (separator <= 0)
            {
                continue;
            }
            const QByteArray name = trimmed.left(separator).trimmed().toLower();
            const QByteArray value = trimmed.mid(separator + 1).trimmed();
            if (name == QByteArrayLiteral("content-disposition"))
            {
                disposition = value;
            }
            else if (name == QByteArrayLiteral("content-type"))
            {
                partContentType = value;
            }
        }
        const QString dispositionText = QString::fromLatin1(disposition);
        const QString fieldName = namePattern.match(dispositionText).captured(1);
        const QString fileName = fileNamePattern.match(dispositionText).captured(1);
        if (!fileName.isEmpty())
        {
            result.fileName = fileName;
            result.fileContentType = partContentType;
            result.fileData = payload;
        }
        else if (!fieldName.isEmpty())
        {
            result.fields.insert(fieldName, QString::fromUtf8(payload));
        }
        position = next;
    }
    return result;
}

QVector<SnapCoveHttpRequest> snapCoveRequestsForPath(const SnapCoveLocalHttpServer& server,
                                                     const QString& path)
{
    QVector<SnapCoveHttpRequest> result;
    for (const SnapCoveHttpRequest& request : server.requests())
    {
        if (request.path == path)
        {
            result.append(request);
        }
    }
    return result;
}

bool snapCoveRequestContainsText(const SnapCoveHttpRequest& request, const QString& text)
{
    const QByteArray encoded = text.toUtf8();
    if (request.body.contains(encoded))
    {
        return true;
    }
    for (const QByteArray& headerValue : std::as_const(request.headers))
    {
        if (headerValue.contains(encoded))
        {
            return true;
        }
    }
    return false;
}

SnapCoveHttpResponse snapCoveCloudAuthResponse(const QString& accessToken,
                                               const QString& refreshToken)
{
    return snapCoveJsonResponse(
        snapCoveObject({{QStringLiteral("code"), 0},
                        {QStringLiteral("message"), QStringLiteral("ok")},
                        {QStringLiteral("data"),
                         snapCoveObject({{QStringLiteral("accessToken"), accessToken},
                                         {QStringLiteral("refreshToken"), refreshToken},
                                         {QStringLiteral("tokenType"), QStringLiteral("Bearer")},
                                         {QStringLiteral("expiresIn"), 900}})}}));
}

SnapCoveHttpResponse snapCoveCloudTextResponse(const QString& translatedText)
{
    return snapCoveJsonResponse(snapCoveObject(
        {{QStringLiteral("code"), 0},
         {QStringLiteral("message"), QStringLiteral("ok")},
         {QStringLiteral("data"),
          snapCoveObject(
              {{QStringLiteral("translatedText"), translatedText},
               {QStringLiteral("sourceText"), QStringLiteral("Hello")},
               {QStringLiteral("srcLang"), QStringLiteral("en")},
               {QStringLiteral("dstLang"), QStringLiteral("zh-CN")},
               {QStringLiteral("translateTexts"),
                QJsonArray{snapCoveObject(
                    {{QStringLiteral("pos"), snapCoveObject({{QStringLiteral("x"), 0},
                                                             {QStringLiteral("y"), 0},
                                                             {QStringLiteral("w"), 100},
                                                             {QStringLiteral("h"), 24}})},
                     {QStringLiteral("source"), QStringLiteral("Hello")},
                     {QStringLiteral("target"), translatedText}})}}})}}));
}

SnapCoveHttpResponse snapCoveCloudUnauthorizedResponse()
{
    return snapCoveJsonResponse(
        snapCoveObject({{QStringLiteral("code"), QStringLiteral("AUTH_TOKEN_INVALID")},
                        {QStringLiteral("message"), QStringLiteral("token expired")}}),
        401);
}

QString snapCoveSha256(const QString& value)
{
    return QString::fromLatin1(
        QCryptographicHash::hash(value.toUtf8(), QCryptographicHash::Sha256).toHex());
}

QString snapCoveMd5(const QByteArray& value)
{
    return QString::fromLatin1(QCryptographicHash::hash(value, QCryptographicHash::Md5).toHex());
}

QString snapCoveYoudaoTruncate(const QString& value)
{
    const QVector<uint> codePoints = value.toUcs4();
    if (codePoints.size() <= 20)
    {
        return value;
    }
    const auto* characters = reinterpret_cast<const char32_t*>(codePoints.constData());
    return QString::fromUcs4(characters, 10) + QString::number(codePoints.size()) +
           QString::fromUcs4(characters + codePoints.size() - 10, 10);
}

QImage snapCoveTestImage()
{
    QImage image(160, 80, QImage::Format_RGB32);
    image.fill(QColor(238, 242, 247));
    QPainter painter(&image);
    painter.fillRect(QRect(0, 0, 48, 80), QColor(177, 194, 214));
    painter.fillRect(QRect(72, 8, 76, 48), QColor(206, 218, 231));
    painter.fillRect(QRect(18, 22, 104, 34), QColor(228, 211, 184));
    painter.end();
    return image;
}

QByteArray snapCoveImageBytes(const QImage& image)
{
    QByteArray bytes;
    QBuffer buffer(&bytes);
    buffer.open(QIODevice::WriteOnly);
    image.save(&buffer, "PNG");
    return bytes;
}

QString snapCoveImageBase64(const QImage& image)
{
    return QString::fromLatin1(snapCoveImageBytes(image).toBase64());
}

QColor snapCoveRenderedTestColor()
{
    return QColor(28, 111, 205);
}

QImage snapCoveRenderedTestImage()
{
    QImage image(48, 24, QImage::Format_RGB32);
    image.fill(snapCoveRenderedTestColor());
    return image;
}

bool snapCoveWaitForResults(const QVector<SnapCoveTranslateResult>& results, int expectedCount,
                            int timeoutMs = 8000)
{
    QElapsedTimer timer;
    timer.start();
    while (results.size() < expectedCount && timer.elapsed() < timeoutMs)
    {
        QTest::qWait(10);
    }
    return results.size() >= expectedCount;
}

bool snapCoveImagesDifferInside(const QImage& first, const QImage& second, const QRect& area)
{
    if (first.size() != second.size())
    {
        return true;
    }
    const QRect bounded = area.intersected(first.rect());
    for (int yPosition = bounded.top(); yPosition <= bounded.bottom(); ++yPosition)
    {
        for (int xPosition = bounded.left(); xPosition <= bounded.right(); ++xPosition)
        {
            if (first.pixelColor(xPosition, yPosition) != second.pixelColor(xPosition, yPosition))
            {
                return true;
            }
        }
    }
    return false;
}

bool snapCoveResultContainsAny(const SnapCoveTranslateResult& result, const QStringList& secrets)
{
    QStringList visibleValues{result.error,          result.requestId,      result.sourceText,
                              result.translatedText, result.sourceLanguage, result.targetLanguage};
    for (const SnapCoveTranslatedBlock& block : result.blocks)
    {
        visibleValues.append(block.sourceText);
        visibleValues.append(block.translatedText);
    }
    for (const QString& secret : secrets)
    {
        if (secret.isEmpty())
        {
            continue;
        }
        for (const QString& value : visibleValues)
        {
            if (value.contains(secret))
            {
                return true;
            }
        }
    }
    return false;
}

QByteArray snapCoveDetectImageContentType(const QByteArray& bytes)
{
    if (bytes.startsWith("\x89PNG\r\n\x1a\n"))
    {
        return QByteArrayLiteral("image/png");
    }
    if (bytes.startsWith("\xff\xd8"))
    {
        return QByteArrayLiteral("image/jpeg");
    }
    if (bytes.startsWith("GIF8"))
    {
        return QByteArrayLiteral("image/gif");
    }
    if (bytes.size() >= 12 && bytes.mid(8, 4) == QByteArrayLiteral("WEBP"))
    {
        return QByteArrayLiteral("image/webp");
    }
    return {};
}

void snapCoveConfigureYoudao(SnapCoveTestConfig& config, const QUrl& baseUrl,
                             const QString& appKey = QStringLiteral("fake-youdao-app-key"),
                             const QString& appSecret = QStringLiteral("fake-youdao-secret"))
{
    config.set(translateconfig::Provider, QStringLiteral("youdao"));
    config.set(translateconfig::YoudaoBaseUrl, baseUrl.toString());
    config.set(translateconfig::YoudaoAppKey, appKey);
    config.set(translateconfig::YoudaoAppSecret, appSecret);
}

void snapCoveConfigureBaidu(SnapCoveTestConfig& config, const QUrl& baseUrl,
                            const QString& appId = QStringLiteral("fake-baidu-app-id"),
                            const QString& appSecret = QStringLiteral("fake-baidu-secret"))
{
    config.set(translateconfig::Provider, QStringLiteral("baidu"));
    config.set(translateconfig::BaiduBaseUrl, baseUrl.toString());
    config.set(translateconfig::BaiduAppId, appId);
    config.set(translateconfig::BaiduAppSecret, appSecret);
}

} // namespace

class TestTranslate : public QObject
{
    Q_OBJECT

  private slots:
    void initTestCase();
    void providerHelpers();
    void languageNormalization_data();
    void languageNormalization();
    void canonicalLanguageReverseMapping_data();
    void canonicalLanguageReverseMapping();
    void youdaoTextV3RequestAndResponse();
    void youdaoImageV2RequestResponseAndRenderedFallback();
    void youdaoImageNestedLinesAndRenderedOnlyResponse();
    void baiduTextRequestAndResponse();
    void baiduImageMultipartRequestAndResponse();
    void baiduImageMultipartHeaderMatchesPayload();
    void baiduImageHttpErrorDoesNotDecodeSuccess();
    void cloudLoginRefreshesTokenAndTranslatesTextAndImage();
    void sceneIsSentAndNormalized();
    void cloudAuthScopeChangeInvalidatesCachedTokens();
    void cloudScopeChangeCancelsInFlightRequest();
    void concurrentUnauthorizedRequestsRefreshOnlyOnce();
    void cloudAuthTimeoutHonorsRequestDeadline();
    void providerBusinessErrorsAreReported();
    void providerErrorCodesHaveActionableHints();
    void httpErrorsExposeStatusCode();
    void invalidBaseUrlReportsSpecificError();
    void baiduImageDimensionsAreValidated();
    void cancellationCompletesWithCanceledResult();
    void duplicateRequestIdIsRejectedWithoutCancelingOriginal();
    void officialProvidersRequireLoopbackForHttp();
    void renderTranslatedImageOverlaysBlocks();
    void configuredSecretsAreRedactedFromProviderErrors();
    void rejectsMissingConfiguration();
    void emptyCloudBaseUrlReportsMissingConfiguration();
};

void TestTranslate::initTestCase()
{
    QNetworkProxy::setApplicationProxy(QNetworkProxy::NoProxy);
}

void TestTranslate::providerHelpers()
{
    QCOMPARE(snapCoveTranslateProviderKey(SnapCoveTranslateProvider::Youdao),
             QStringLiteral("youdao"));
    QCOMPARE(snapCoveTranslateProviderKey(SnapCoveTranslateProvider::Baidu),
             QStringLiteral("baidu"));
    QCOMPARE(snapCoveTranslateProviderKey(SnapCoveTranslateProvider::SelfHosted),
             QStringLiteral("selfHosted"));
    QCOMPARE(static_cast<int>(snapCoveTranslateProviderFromKey(QStringLiteral("BAIDU"))),
             static_cast<int>(SnapCoveTranslateProvider::Baidu));
    QCOMPARE(static_cast<int>(snapCoveTranslateProviderFromKey(QStringLiteral("cloud"))),
             static_cast<int>(SnapCoveTranslateProvider::SelfHosted));
    QCOMPARE(static_cast<int>(snapCoveTranslateProviderFromKey(QStringLiteral("self-hosted"))),
             static_cast<int>(SnapCoveTranslateProvider::SelfHosted));
    QCOMPARE(static_cast<int>(snapCoveTranslateProviderFromKey(QStringLiteral("unknown"))),
             static_cast<int>(SnapCoveTranslateProvider::Youdao));
    QCOMPARE(snapCoveTranslateProviderLabelKey(SnapCoveTranslateProvider::SelfHosted),
             QStringLiteral("translate.provider.cloud"));

    const QVector<SnapCoveTranslateLanguage> withAuto = snapCoveTranslateLanguages(true);
    QVERIFY(!withAuto.isEmpty());
    QCOMPARE(withAuto.first().code, QStringLiteral("auto"));
    const QVector<SnapCoveTranslateLanguage> withoutAuto = snapCoveTranslateLanguages(false);
    QVERIFY(std::none_of(withoutAuto.cbegin(), withoutAuto.cend(),
                         [](const SnapCoveTranslateLanguage& language)
                         { return language.code == QStringLiteral("auto"); }));
    QCOMPARE(withoutAuto.first().code, QStringLiteral("zh-CN"));
}

void TestTranslate::languageNormalization_data()
{
    QTest::addColumn<QString>("input");
    QTest::addColumn<bool>("targetLanguage");
    QTest::addColumn<QString>("youdao");
    QTest::addColumn<QString>("baidu");
    QTest::addColumn<QString>("cloud");

    QTest::newRow("auto-source") << QStringLiteral("auto") << false << QStringLiteral("auto")
                                 << QStringLiteral("auto") << QStringLiteral("auto");
    QTest::newRow("auto-target") << QStringLiteral("auto") << true << QStringLiteral("en")
                                 << QStringLiteral("en") << QStringLiteral("en");
    QTest::newRow("zh-cn-canonical") << QStringLiteral("zh-CN") << false << QStringLiteral("zh-CHS")
                                     << QStringLiteral("zh") << QStringLiteral("zh-CN");
    QTest::newRow("zh-tw-canonical") << QStringLiteral("zh-TW") << false << QStringLiteral("zh-CHT")
                                     << QStringLiteral("cht") << QStringLiteral("zh-TW");
    QTest::newRow("zh-hans-cn") << QStringLiteral("zh-Hans-CN") << false << QStringLiteral("zh-CHS")
                                << QStringLiteral("zh") << QStringLiteral("zh-CN");
    QTest::newRow("zh-hant-tw") << QStringLiteral("zh-Hant-TW") << false << QStringLiteral("zh-CHT")
                                << QStringLiteral("cht") << QStringLiteral("zh-TW");
    QTest::newRow("en-us") << QStringLiteral("en_US") << false << QStringLiteral("en")
                           << QStringLiteral("en") << QStringLiteral("en");
    QTest::newRow("ja-jp") << QStringLiteral("ja_JP") << false << QStringLiteral("ja")
                           << QStringLiteral("jp") << QStringLiteral("ja");
    QTest::newRow("ko-kr") << QStringLiteral("ko_KR") << true << QStringLiteral("ko")
                           << QStringLiteral("kor") << QStringLiteral("ko");
    QTest::newRow("fr-ca") << QStringLiteral("fr_CA") << false << QStringLiteral("fr")
                           << QStringLiteral("fra") << QStringLiteral("fr");
    QTest::newRow("de-de") << QStringLiteral("de_DE") << false << QStringLiteral("de")
                           << QStringLiteral("de") << QStringLiteral("de");
    QTest::newRow("es-mx") << QStringLiteral("es_MX") << false << QStringLiteral("es")
                           << QStringLiteral("spa") << QStringLiteral("es");
    QTest::newRow("ru-ru") << QStringLiteral("ru_RU") << false << QStringLiteral("ru")
                           << QStringLiteral("ru") << QStringLiteral("ru");
    QTest::newRow("pt-br") << QStringLiteral("pt_BR") << false << QStringLiteral("pt")
                           << QStringLiteral("pt") << QStringLiteral("pt");
    QTest::newRow("it-it") << QStringLiteral("it_IT") << false << QStringLiteral("it")
                           << QStringLiteral("it") << QStringLiteral("it");
}

void TestTranslate::languageNormalization()
{
    QFETCH(QString, input);
    QFETCH(bool, targetLanguage);
    QFETCH(QString, youdao);
    QFETCH(QString, baidu);
    QFETCH(QString, cloud);

    const QString youdaoActual = snapCoveNormalizeTranslateLanguage(
        input, SnapCoveTranslateProvider::Youdao, targetLanguage);
    const QString baiduActual =
        snapCoveNormalizeTranslateLanguage(input, SnapCoveTranslateProvider::Baidu, targetLanguage);
    const QString cloudActual = snapCoveNormalizeTranslateLanguage(
        input, SnapCoveTranslateProvider::SelfHosted, targetLanguage);
    QStringList failures;
    if (youdaoActual != youdao)
    {
        failures.append(QStringLiteral("youdao: got %1, want %2").arg(youdaoActual, youdao));
    }
    if (baiduActual != baidu)
    {
        failures.append(QStringLiteral("baidu: got %1, want %2").arg(baiduActual, baidu));
    }
    if (cloudActual != cloud)
    {
        failures.append(QStringLiteral("cloud: got %1, want %2").arg(cloudActual, cloud));
    }
    QVERIFY2(failures.isEmpty(), qPrintable(failures.join(QStringLiteral("; "))));
}

void TestTranslate::canonicalLanguageReverseMapping_data()
{
    QTest::addColumn<QString>("input");
    QTest::addColumn<QString>("expected");

    QTest::newRow("auto") << QStringLiteral("auto") << QStringLiteral("auto");
    QTest::newRow("canonical-zh-cn") << QStringLiteral("zh-CN") << QStringLiteral("zh-CN");
    QTest::newRow("youdao-zh-chs") << QStringLiteral("zh-CHS") << QStringLiteral("zh-CN");
    QTest::newRow("underscore-zh-cn") << QStringLiteral("zh_CN") << QStringLiteral("zh-CN");
    QTest::newRow("script-zh-hans-cn") << QStringLiteral("zh-Hans-CN") << QStringLiteral("zh-CN");
    QTest::newRow("canonical-zh-tw") << QStringLiteral("zh-TW") << QStringLiteral("zh-TW");
    QTest::newRow("youdao-zh-cht") << QStringLiteral("zh-CHT") << QStringLiteral("zh-TW");
    QTest::newRow("script-zh-hant-hk") << QStringLiteral("zh-Hant-HK") << QStringLiteral("zh-TW");
    QTest::newRow("region-en-us") << QStringLiteral("en-US") << QStringLiteral("en");
    QTest::newRow("canonical-ja") << QStringLiteral("ja") << QStringLiteral("ja");
    QTest::newRow("baidu-jp") << QStringLiteral("jp") << QStringLiteral("ja");
    QTest::newRow("region-ja-jp") << QStringLiteral("ja-JP") << QStringLiteral("ja");
    QTest::newRow("baidu-kor") << QStringLiteral("kor") << QStringLiteral("ko");
    QTest::newRow("region-fr-fr") << QStringLiteral("fr-FR") << QStringLiteral("fr");
    QTest::newRow("baidu-fra") << QStringLiteral("fra") << QStringLiteral("fr");
    QTest::newRow("baidu-spa") << QStringLiteral("spa") << QStringLiteral("es");
    QTest::newRow("baidu-ara") << QStringLiteral("ara") << QStringLiteral("ar");
    QTest::newRow("baidu-vie") << QStringLiteral("vie") << QStringLiteral("vi");
    QTest::newRow("region-pt-br") << QStringLiteral("pt_BR") << QStringLiteral("pt");
}

void TestTranslate::canonicalLanguageReverseMapping()
{
    QFETCH(QString, input);
    QFETCH(QString, expected);

    QCOMPARE(snapCoveCanonicalTranslateLanguage(input), expected);
}

void TestTranslate::youdaoTextV3RequestAndResponse()
{
    SnapCoveLocalHttpServer server;
    QVERIFY(server.isListening());
    server.on(
        QStringLiteral("POST"), QStringLiteral("/api"),
        [](const SnapCoveHttpRequest&)
        {
            return snapCoveJsonResponse(snapCoveObject(
                {{QStringLiteral("errorCode"), QStringLiteral("0")},
                 {QStringLiteral("query"),
                  QStringLiteral("A translation request that is longer than twenty characters")},
                 {QStringLiteral("l"), QStringLiteral("en")},
                 {QStringLiteral("translation"),
                  QJsonArray{QStringLiteral("一个超过二十个字符的翻译请求")}}}));
        });

    const QString appKey = QStringLiteral("fake-youdao-app-key");
    const QString appSecret = QStringLiteral("fake-youdao-secret-value");
    SnapCoveTestConfig config;
    snapCoveConfigureYoudao(config, server.url(), appKey, appSecret);

    QVector<SnapCoveTranslateResult> results;
    SnapCoveTranslateService service(&config);
    connect(&service, &SnapCoveTranslateService::snapCoveFinished, &service,
            [&results](const SnapCoveTranslateResult& result) { results.append(result); });

    SnapCoveTranslateRequest request;
    request.requestId = QStringLiteral("youdao-text-1");
    request.text = QStringLiteral("A translation request that is longer than twenty characters");
    request.sourceLanguage = QStringLiteral("auto");
    request.targetLanguage = QStringLiteral("zh-CN");
    const QString requestId = service.snapCoveRequestText(request);
    QCOMPARE(requestId, request.requestId);
    QVERIFY2(snapCoveWaitForResults(results, 1), "Youdao text request timed out");

    const SnapCoveTranslateResult result = results.constFirst();
    QVERIFY2(result.ok, qPrintable(result.error));
    QCOMPARE(result.requestId, QStringLiteral("youdao-text-1"));
    QCOMPARE(static_cast<int>(result.kind), static_cast<int>(SnapCoveTranslateKind::Text));
    QCOMPARE(static_cast<int>(result.provider),
             static_cast<int>(SnapCoveTranslateProvider::Youdao));
    QCOMPARE(result.sourceText, request.text);
    QCOMPARE(result.translatedText, QStringLiteral("一个超过二十个字符的翻译请求"));
    QCOMPARE(result.sourceLanguage, QStringLiteral("en"));
    QCOMPARE(result.targetLanguage, QStringLiteral("zh-CHS"));
    QVERIFY(!snapCoveResultContainsAny(result, {appKey, appSecret}));

    const QVector<SnapCoveHttpRequest> requests =
        snapCoveRequestsForPath(server, QStringLiteral("/api"));
    QCOMPARE(requests.size(), 1);
    const SnapCoveHttpRequest& httpRequest = requests.constFirst();
    QVERIFY(httpRequest.headers.value(QByteArrayLiteral("content-type"))
                .contains("application/x-www-form-urlencoded"));
    QVERIFY(!httpRequest.body.contains(appSecret.toUtf8()));

    const QMap<QString, QString> form = snapCoveParseForm(httpRequest.body);
    QCOMPARE(form.value(QStringLiteral("q")), request.text);
    QCOMPARE(form.value(QStringLiteral("from")), QStringLiteral("auto"));
    QCOMPARE(form.value(QStringLiteral("to")), QStringLiteral("zh-CHS"));
    QCOMPARE(form.value(QStringLiteral("appKey")), appKey);
    QCOMPARE(form.value(QStringLiteral("signType")), QStringLiteral("v3"));
    QCOMPARE(form.value(QStringLiteral("scene")), QStringLiteral("general"));
    QVERIFY(!form.value(QStringLiteral("salt")).isEmpty());
    const qint64 curtime = form.value(QStringLiteral("curtime")).toLongLong();
    QVERIFY(qAbs(curtime - QDateTime::currentSecsSinceEpoch()) <= 60);
    QCOMPARE(form.value(QStringLiteral("sign")),
             snapCoveSha256(appKey + snapCoveYoudaoTruncate(request.text) +
                            form.value(QStringLiteral("salt")) +
                            form.value(QStringLiteral("curtime")) + appSecret));
}

void TestTranslate::youdaoImageV2RequestResponseAndRenderedFallback()
{
    SnapCoveLocalHttpServer server;
    QVERIFY(server.isListening());
    server.on(QStringLiteral("POST"), QStringLiteral("/ocrtransapi/v2"),
              [](const SnapCoveHttpRequest&)
              {
                  return snapCoveJsonResponse(snapCoveObject(
                      {{QStringLiteral("errorCode"), QStringLiteral("0")},
                       {QStringLiteral("lanFrom"), QStringLiteral("ja")},
                       {QStringLiteral("lanTo"), QStringLiteral("zh-CHT")},
                       {QStringLiteral("resRegions"),
                        QJsonArray{snapCoveObject(
                            {{QStringLiteral("boundingBox"), QStringLiteral("18,22,104,34")},
                             {QStringLiteral("context"), QStringLiteral("こんにちは")},
                             {QStringLiteral("tranContent"), QStringLiteral("你好")}})}}}));
              });

    const QString appKey = QStringLiteral("fake-youdao-app-key");
    const QString appSecret = QStringLiteral("fake-youdao-secret-value");
    SnapCoveTestConfig config;
    snapCoveConfigureYoudao(config, server.url(), appKey, appSecret);

    QVector<SnapCoveTranslateResult> results;
    SnapCoveTranslateService service(&config);
    connect(&service, &SnapCoveTranslateService::snapCoveFinished, &service,
            [&results](const SnapCoveTranslateResult& result) { results.append(result); });

    const QImage sourceImage = snapCoveTestImage();
    SnapCoveTranslateRequest request;
    request.requestId = QStringLiteral("youdao-image-1");
    request.image = sourceImage;
    request.sourceLanguage = QStringLiteral("ja");
    request.targetLanguage = QStringLiteral("zh-TW");
    service.snapCoveRequestImage(request);
    QVERIFY2(snapCoveWaitForResults(results, 1), "Youdao image request timed out");

    const SnapCoveTranslateResult result = results.constFirst();
    QVERIFY2(result.ok, qPrintable(result.error));
    QCOMPARE(static_cast<int>(result.kind), static_cast<int>(SnapCoveTranslateKind::Image));
    QCOMPARE(result.sourceText, QStringLiteral("こんにちは"));
    QCOMPARE(result.translatedText, QStringLiteral("你好"));
    QCOMPARE(result.sourceLanguage, QStringLiteral("ja"));
    QCOMPARE(result.targetLanguage, QStringLiteral("zh-CHT"));
    QCOMPARE(result.blocks.size(), 1);
    QCOMPARE(result.blocks.constFirst().box, QRectF(18, 22, 104, 34));
    QCOMPARE(result.blocks.constFirst().sourceText, QStringLiteral("こんにちは"));
    QCOMPARE(result.blocks.constFirst().translatedText, QStringLiteral("你好"));
    QVERIFY(!result.renderedImage.isNull());
    QCOMPARE(result.renderedImage.size(), sourceImage.size());
    QVERIFY2(snapCoveImagesDifferInside(result.renderedImage, sourceImage, QRect(10, 15, 120, 50)),
             "rendered image was not updated with translated text");
    QVERIFY(!snapCoveResultContainsAny(result, {appKey, appSecret}));

    const QVector<SnapCoveHttpRequest> requests =
        snapCoveRequestsForPath(server, QStringLiteral("/ocrtransapi/v2"));
    QCOMPARE(requests.size(), 1);
    const SnapCoveHttpRequest& httpRequest = requests.constFirst();
    QVERIFY(!httpRequest.body.contains(appSecret.toUtf8()));
    const QMap<QString, QString> form = snapCoveParseForm(httpRequest.body);
    QCOMPARE(form.value(QStringLiteral("type")), QStringLiteral("1"));
    QCOMPARE(form.value(QStringLiteral("from")), QStringLiteral("ja"));
    QCOMPARE(form.value(QStringLiteral("to")), QStringLiteral("zh-CHT"));
    QCOMPARE(form.value(QStringLiteral("appKey")), appKey);
    QCOMPARE(form.value(QStringLiteral("signType")), QStringLiteral("v3"));
    QCOMPARE(form.value(QStringLiteral("render")), QStringLiteral("1"));
    QCOMPARE(form.value(QStringLiteral("docType")), QStringLiteral("json"));
    const QString encodedImage = form.value(QStringLiteral("q"));
    QVERIFY(!encodedImage.isEmpty());
    QVERIFY(!QImage::fromData(QByteArray::fromBase64(encodedImage.toLatin1())).isNull());
    const qint64 curtime = form.value(QStringLiteral("curtime")).toLongLong();
    QVERIFY(qAbs(curtime - QDateTime::currentSecsSinceEpoch()) <= 60);
    QCOMPARE(form.value(QStringLiteral("sign")),
             snapCoveSha256(appKey + snapCoveYoudaoTruncate(encodedImage) +
                            form.value(QStringLiteral("salt")) +
                            form.value(QStringLiteral("curtime")) + appSecret));
}

void TestTranslate::youdaoImageNestedLinesAndRenderedOnlyResponse()
{
    SnapCoveLocalHttpServer server;
    QVERIFY(server.isListening());
    const QImage renderedImage = snapCoveRenderedTestImage();
    int requestCount = 0;
    server.on(
        QStringLiteral("POST"), QStringLiteral("/ocrtransapi/v2"),
        [&requestCount, renderedImage](const SnapCoveHttpRequest&)
        {
            ++requestCount;
            QJsonArray regions;
            if (requestCount == 1)
            {
                regions = QJsonArray{
                    snapCoveObject({{QStringLiteral("boundingBox"),
                                     QStringLiteral("1,2,30,40")},
                                    {QStringLiteral("context"), QStringLiteral("Hello")},
                                    {QStringLiteral("tranContent"), QStringLiteral("你好")}}),
                    snapCoveObject(
                        {{QStringLiteral("boundingBox"), QStringLiteral("5,50,35,45")},
                         {QStringLiteral("lines"),
                          QJsonArray{snapCoveObject(
                              {{QStringLiteral("boundingBox"), QStringLiteral("6,52,20,18")},
                               {QStringLiteral("context"), QStringLiteral("World")},
                               {QStringLiteral("tranContent"), QStringLiteral("世界")}})}}})};
            }
            return snapCoveJsonResponse(snapCoveObject(
                {{QStringLiteral("errorCode"), QStringLiteral("0")},
                 {QStringLiteral("lanFrom"), QStringLiteral("en")},
                 {QStringLiteral("lanTo"), QStringLiteral("zh-CHS")},
                 {QStringLiteral("renderImage"), snapCoveImageBase64(renderedImage)},
                 {QStringLiteral("resRegions"), regions}}));
        });

    SnapCoveTestConfig config;
    snapCoveConfigureYoudao(config, server.url());
    QVector<SnapCoveTranslateResult> results;
    SnapCoveTranslateService service(&config);
    connect(&service, &SnapCoveTranslateService::snapCoveFinished, &service,
            [&results](const SnapCoveTranslateResult& result) { results.append(result); });

    SnapCoveTranslateRequest request;
    request.requestId = QStringLiteral("youdao-nested-lines");
    request.image = snapCoveTestImage();
    request.sourceLanguage = QStringLiteral("en");
    request.targetLanguage = QStringLiteral("zh-CN");
    service.snapCoveRequestImage(request);
    QVERIFY2(snapCoveWaitForResults(results, 1), "nested Youdao image request timed out");
    QVERIFY2(results.at(0).ok, qPrintable(results.at(0).error));
    QCOMPARE(results.at(0).sourceText, QStringLiteral("Hello\nWorld"));
    QCOMPARE(results.at(0).translatedText, QStringLiteral("你好\n世界"));
    QCOMPARE(results.at(0).blocks.size(), 2);
    QCOMPARE(results.at(0).blocks.at(0).box, QRectF(1, 2, 30, 40));
    QCOMPARE(results.at(0).blocks.at(1).box, QRectF(6, 52, 20, 18));
    QCOMPARE(results.at(0).renderedImage.size(), renderedImage.size());
    QCOMPARE(results.at(0).renderedImage.pixelColor(0, 0), snapCoveRenderedTestColor());

    request.requestId = QStringLiteral("youdao-render-only");
    service.snapCoveRequestImage(request);
    QVERIFY2(snapCoveWaitForResults(results, 2), "render-only Youdao image request timed out");
    QVERIFY2(results.at(1).ok, qPrintable(results.at(1).error));
    QVERIFY(results.at(1).blocks.isEmpty());
    QCOMPARE(results.at(1).renderedImage.size(), renderedImage.size());
}

void TestTranslate::baiduTextRequestAndResponse()
{
    SnapCoveLocalHttpServer server;
    QVERIFY(server.isListening());
    server.on(
        QStringLiteral("POST"), QStringLiteral("/api/trans/vip/translate"),
        [](const SnapCoveHttpRequest&)
        {
            return snapCoveJsonResponse(snapCoveObject(
                {{QStringLiteral("from"), QStringLiteral("en")},
                 {QStringLiteral("to"), QStringLiteral("zh")},
                 {QStringLiteral("trans_result"),
                  QJsonArray{snapCoveObject({{QStringLiteral("src"), QStringLiteral("Hello")},
                                             {QStringLiteral("dst"), QStringLiteral("你好")}})}}}));
        });

    const QString appId = QStringLiteral("fake-baidu-app-id");
    const QString appSecret = QStringLiteral("fake-baidu-secret-value");
    SnapCoveTestConfig config;
    snapCoveConfigureBaidu(config, server.url(), appId, appSecret);

    QVector<SnapCoveTranslateResult> results;
    SnapCoveTranslateService service(&config);
    connect(&service, &SnapCoveTranslateService::snapCoveFinished, &service,
            [&results](const SnapCoveTranslateResult& result) { results.append(result); });

    SnapCoveTranslateRequest request;
    request.requestId = QStringLiteral("baidu-text-1");
    request.text = QStringLiteral("Hello");
    request.sourceLanguage = QStringLiteral("en");
    request.targetLanguage = QStringLiteral("zh-CN");
    service.snapCoveRequestText(request);
    QVERIFY2(snapCoveWaitForResults(results, 1), "Baidu text request timed out");

    const SnapCoveTranslateResult result = results.constFirst();
    QVERIFY2(result.ok, qPrintable(result.error));
    QCOMPARE(static_cast<int>(result.provider), static_cast<int>(SnapCoveTranslateProvider::Baidu));
    QCOMPARE(result.sourceText, QStringLiteral("Hello"));
    QCOMPARE(result.translatedText, QStringLiteral("你好"));
    QCOMPARE(result.sourceLanguage, QStringLiteral("en"));
    QCOMPARE(result.targetLanguage, QStringLiteral("zh"));
    QVERIFY(!snapCoveResultContainsAny(result, {appId, appSecret}));

    const QVector<SnapCoveHttpRequest> requests =
        snapCoveRequestsForPath(server, QStringLiteral("/api/trans/vip/translate"));
    QCOMPARE(requests.size(), 1);
    const SnapCoveHttpRequest& httpRequest = requests.constFirst();
    QVERIFY(!httpRequest.body.contains(appSecret.toUtf8()));
    const QMap<QString, QString> form = snapCoveParseForm(httpRequest.body);
    QCOMPARE(form.value(QStringLiteral("q")), QStringLiteral("Hello"));
    QCOMPARE(form.value(QStringLiteral("from")), QStringLiteral("en"));
    QCOMPARE(form.value(QStringLiteral("to")), QStringLiteral("zh"));
    QCOMPARE(form.value(QStringLiteral("scene")), QStringLiteral("general"));
    QCOMPARE(form.value(QStringLiteral("appid")), appId);
    QCOMPARE(form.value(QStringLiteral("sign")),
             snapCoveMd5(
                 (appId + QStringLiteral("Hello") + form.value(QStringLiteral("salt")) + appSecret)
                     .toUtf8()));
}

void TestTranslate::baiduImageMultipartRequestAndResponse()
{
    SnapCoveLocalHttpServer server;
    QVERIFY(server.isListening());
    const QImage renderedImage = snapCoveRenderedTestImage();
    server.on(
        QStringLiteral("POST"), QStringLiteral("/api/trans/sdk/picture"),
        [renderedImage](const SnapCoveHttpRequest&)
        {
            return snapCoveJsonResponse(snapCoveObject(
                {{QStringLiteral("error_code"), QStringLiteral("0")},
                 {QStringLiteral("data"),
                  snapCoveObject(
                      {{QStringLiteral("from"), QStringLiteral("jp")},
                       {QStringLiteral("to"), QStringLiteral("zh")},
                       {QStringLiteral("content"),
                        QJsonArray{snapCoveObject(
                            {{QStringLiteral("src"), QStringLiteral("こんにちは")},
                             {QStringLiteral("dst"), QStringLiteral("你好")},
                             {QStringLiteral("rect"), QStringLiteral("10,20,80,30")}})}},
                       {QStringLiteral("renderImage"), snapCoveImageBase64(renderedImage)}})}}));
        });

    const QString appId = QStringLiteral("fake-baidu-app-id");
    const QString appSecret = QStringLiteral("fake-baidu-secret-value");
    SnapCoveTestConfig config;
    snapCoveConfigureBaidu(config, server.url(), appId, appSecret);

    QVector<SnapCoveTranslateResult> results;
    SnapCoveTranslateService service(&config);
    connect(&service, &SnapCoveTranslateService::snapCoveFinished, &service,
            [&results](const SnapCoveTranslateResult& result) { results.append(result); });

    const QImage sourceImage = snapCoveTestImage();
    SnapCoveTranslateRequest request;
    request.requestId = QStringLiteral("baidu-image-1");
    request.image = sourceImage;
    request.sourceLanguage = QStringLiteral("ja");
    request.targetLanguage = QStringLiteral("zh-CN");
    service.snapCoveRequestImage(request);
    QVERIFY2(snapCoveWaitForResults(results, 1), "Baidu image request timed out");

    const SnapCoveTranslateResult result = results.constFirst();
    QVERIFY2(result.ok, qPrintable(result.error));
    QCOMPARE(static_cast<int>(result.kind), static_cast<int>(SnapCoveTranslateKind::Image));
    QCOMPARE(result.sourceText, QStringLiteral("こんにちは"));
    QCOMPARE(result.translatedText, QStringLiteral("你好"));
    QCOMPARE(result.blocks.size(), 1);
    QCOMPARE(result.blocks.constFirst().box, QRectF(10, 20, 80, 30));
    QVERIFY(!result.renderedImage.isNull());
    QCOMPARE(result.renderedImage.size(), renderedImage.size());
    QCOMPARE(result.renderedImage.pixelColor(0, 0), snapCoveRenderedTestColor());
    QVERIFY(!snapCoveResultContainsAny(result, {appId, appSecret}));

    const QVector<SnapCoveHttpRequest> requests =
        snapCoveRequestsForPath(server, QStringLiteral("/api/trans/sdk/picture"));
    QCOMPARE(requests.size(), 1);
    const SnapCoveHttpRequest& httpRequest = requests.constFirst();
    QVERIFY(!httpRequest.body.contains(appSecret.toUtf8()));
    const SnapCoveMultipartForm multipart = snapCoveParseMultipart(httpRequest);
    QVERIFY(multipart.valid);
    QCOMPARE(multipart.fields.value(QStringLiteral("from")), QStringLiteral("jp"));
    QCOMPARE(multipart.fields.value(QStringLiteral("to")), QStringLiteral("zh"));
    QCOMPARE(multipart.fields.value(QStringLiteral("appid")), appId);
    QCOMPARE(multipart.fields.value(QStringLiteral("cuid")), QStringLiteral("APICUID"));
    QCOMPARE(multipart.fields.value(QStringLiteral("mac")), QStringLiteral("mac"));
    QCOMPARE(multipart.fields.value(QStringLiteral("version")), QStringLiteral("3"));
    QCOMPARE(multipart.fields.value(QStringLiteral("paste")), QStringLiteral("1"));
    QVERIFY(!multipart.fileData.isEmpty());
    QVERIFY(!QImage::fromData(multipart.fileData).isNull());
    const QString imageMd5 = snapCoveMd5(multipart.fileData);
    QCOMPARE(multipart.fields.value(QStringLiteral("sign")),
             snapCoveMd5((appId + imageMd5 + multipart.fields.value(QStringLiteral("salt")) +
                          QStringLiteral("APICUIDmac") + appSecret)
                             .toUtf8()));
}

void TestTranslate::baiduImageMultipartHeaderMatchesPayload()
{
    SnapCoveLocalHttpServer server;
    QVERIFY(server.isListening());
    const QImage renderedImage = snapCoveRenderedTestImage();
    server.on(
        QStringLiteral("POST"), QStringLiteral("/api/trans/sdk/picture"),
        [renderedImage](const SnapCoveHttpRequest&)
        {
            return snapCoveJsonResponse(snapCoveObject(
                {{QStringLiteral("error_code"), QStringLiteral("0")},
                 {QStringLiteral("data"),
                  snapCoveObject(
                      {{QStringLiteral("content"),
                        QJsonArray{snapCoveObject(
                            {{QStringLiteral("src"), QStringLiteral("Text")},
                             {QStringLiteral("dst"), QStringLiteral("文本")},
                             {QStringLiteral("rect"), QStringLiteral("1,1,20,10")}})}},
                       {QStringLiteral("renderImage"), snapCoveImageBase64(renderedImage)}})}}));
        });

    SnapCoveTestConfig config;
    snapCoveConfigureBaidu(config, server.url());
    QVector<SnapCoveTranslateResult> results;
    SnapCoveTranslateService service(&config);
    connect(&service, &SnapCoveTranslateService::snapCoveFinished, &service,
            [&results](const SnapCoveTranslateResult& result) { results.append(result); });

    SnapCoveTranslateRequest request;
    request.requestId = QStringLiteral("baidu-image-content-type");
    request.image = snapCoveTestImage();
    request.sourceLanguage = QStringLiteral("en");
    request.targetLanguage = QStringLiteral("zh-CN");
    service.snapCoveRequestImage(request);
    QVERIFY2(snapCoveWaitForResults(results, 1), "Baidu image request timed out");

    const QVector<SnapCoveHttpRequest> requests =
        snapCoveRequestsForPath(server, QStringLiteral("/api/trans/sdk/picture"));
    QCOMPARE(requests.size(), 1);
    const SnapCoveMultipartForm multipart = snapCoveParseMultipart(requests.constFirst());
    QVERIFY(multipart.valid);
    const QByteArray expectedContentType = snapCoveDetectImageContentType(multipart.fileData);
    QVERIFY2(!expectedContentType.isEmpty(),
             qPrintable(QStringLiteral("unknown multipart image payload, size=%1")
                            .arg(multipart.fileData.size())));
    QCOMPARE(multipart.fileContentType, expectedContentType);
}

void TestTranslate::baiduImageHttpErrorDoesNotDecodeSuccess()
{
    SnapCoveLocalHttpServer server;
    QVERIFY(server.isListening());
    server.on(QStringLiteral("POST"), QStringLiteral("/api/trans/sdk/picture"),
              [](const SnapCoveHttpRequest&)
              {
                  return SnapCoveHttpResponse{500, QByteArrayLiteral("image/png"),
                                              snapCoveImageBytes(snapCoveRenderedTestImage()),
                                              {}};
              });

    SnapCoveTestConfig config;
    snapCoveConfigureBaidu(config, server.url());
    QVector<SnapCoveTranslateResult> results;
    SnapCoveTranslateService service(&config);
    connect(&service, &SnapCoveTranslateService::snapCoveFinished, &service,
            [&results](const SnapCoveTranslateResult& result) { results.append(result); });

    SnapCoveTranslateRequest request;
    request.requestId = QStringLiteral("baidu-http-error-image");
    request.image = snapCoveTestImage();
    request.sourceLanguage = QStringLiteral("en");
    request.targetLanguage = QStringLiteral("zh-CN");
    service.snapCoveRequestImage(request);
    QVERIFY2(snapCoveWaitForResults(results, 1), "Baidu image error request timed out");
    QVERIFY(!results.at(0).ok);
    QVERIFY2(results.at(0).error.contains(QStringLiteral("500")),
             qPrintable(results.at(0).error));
    QVERIFY(results.at(0).renderedImage.isNull());
}

void TestTranslate::cloudLoginRefreshesTokenAndTranslatesTextAndImage()
{
    SnapCoveLocalHttpServer server;
    QVERIFY(server.isListening());
    const QString email = QStringLiteral("fake-user@example.com");
    const QString password = QStringLiteral("fake-cloud-password-value");
    const QString accessTokenOne = QStringLiteral("fake-access-token-one");
    const QString refreshTokenOne = QStringLiteral("fake-refresh-token-one");
    const QString accessTokenTwo = QStringLiteral("fake-access-token-two");
    const QString refreshTokenTwo = QStringLiteral("fake-refresh-token-two");
    int textAttempts = 0;

    server.on(QStringLiteral("POST"), QStringLiteral("/auth3/login/password"),
              [accessTokenOne, refreshTokenOne](const SnapCoveHttpRequest&)
              {
                  return snapCoveJsonResponse(snapCoveObject(
                      {{QStringLiteral("code"), 0},
                       {QStringLiteral("message"), QStringLiteral("ok")},
                       {QStringLiteral("data"),
                        snapCoveObject({{QStringLiteral("accessToken"), accessTokenOne},
                                        {QStringLiteral("refreshToken"), refreshTokenOne},
                                        {QStringLiteral("tokenType"), QStringLiteral("Bearer")},
                                        {QStringLiteral("expiresIn"), 900}})}}));
              });
    server.on(QStringLiteral("POST"), QStringLiteral("/auth3/token/new_access_token"),
              [accessTokenTwo, refreshTokenTwo](const SnapCoveHttpRequest&)
              {
                  return snapCoveJsonResponse(snapCoveObject(
                      {{QStringLiteral("code"), 0},
                       {QStringLiteral("message"), QStringLiteral("ok")},
                       {QStringLiteral("data"),
                        snapCoveObject({{QStringLiteral("accessToken"), accessTokenTwo},
                                        {QStringLiteral("refreshToken"), refreshTokenTwo},
                                        {QStringLiteral("tokenType"), QStringLiteral("Bearer")},
                                        {QStringLiteral("expiresIn"), 900}})}}));
              });
    server.on(
        QStringLiteral("POST"), QStringLiteral("/api2/tr/ai/translate/text"),
        [&textAttempts](const SnapCoveHttpRequest&)
        {
            ++textAttempts;
            if (textAttempts == 1)
            {
                return snapCoveJsonResponse(
                    snapCoveObject({{QStringLiteral("code"), QStringLiteral("AUTH_TOKEN_INVALID")},
                                    {QStringLiteral("message"), QStringLiteral("token expired")}}),
                    401);
            }
            return snapCoveJsonResponse(snapCoveObject(
                {{QStringLiteral("code"), 0},
                 {QStringLiteral("message"), QStringLiteral("ok")},
                 {QStringLiteral("data"),
                  snapCoveObject(
                      {{QStringLiteral("translatedText"), QStringLiteral("你好，世界")},
                       {QStringLiteral("sourceText"), QStringLiteral("Hello world")},
                       {QStringLiteral("srcLang"), QStringLiteral("en")},
                       {QStringLiteral("dstLang"), QStringLiteral("zh-CN")},
                       {QStringLiteral("translateTexts"),
                        QJsonArray{snapCoveObject(
                            {{QStringLiteral("pos"), snapCoveObject({{QStringLiteral("x"), 0},
                                                                     {QStringLiteral("y"), 0},
                                                                     {QStringLiteral("w"), 100},
                                                                     {QStringLiteral("h"), 24}})},
                             {QStringLiteral("source"), QStringLiteral("Hello world")},
                             {QStringLiteral("target"), QStringLiteral("你好，世界")}})}}})}}));
        });
    const QImage renderedImage = snapCoveRenderedTestImage();
    server.on(
        QStringLiteral("POST"), QStringLiteral("/api2/tr/ai/translate/image"),
        [renderedImage](const SnapCoveHttpRequest&)
        {
            return snapCoveJsonResponse(snapCoveObject(
                {{QStringLiteral("code"), 0},
                 {QStringLiteral("message"), QStringLiteral("ok")},
                 {QStringLiteral("data"),
                  snapCoveObject(
                      {{QStringLiteral("renderImage"), snapCoveImageBase64(renderedImage)},
                       {QStringLiteral("ocrText"), QStringLiteral("Screen text")},
                       {QStringLiteral("srcLang"), QStringLiteral("en")},
                       {QStringLiteral("dstLang"), QStringLiteral("zh-CN")},
                       {QStringLiteral("translateTexts"),
                        QJsonArray{snapCoveObject(
                            {{QStringLiteral("pos"), snapCoveObject({{QStringLiteral("x"), 4},
                                                                     {QStringLiteral("y"), 5},
                                                                     {QStringLiteral("w"), 60},
                                                                     {QStringLiteral("h"), 20}})},
                             {QStringLiteral("source"), QStringLiteral("Screen text")},
                             {QStringLiteral("target"), QStringLiteral("屏幕文字")}})}}})}}));
        });

    SnapCoveTestConfig config;
    config.set(translateconfig::Provider, QStringLiteral("selfHosted"));
    config.set(translateconfig::CloudBaseUrl, server.url().toString());
    config.set(translateconfig::CloudProvider, QStringLiteral("ai"));
    config.set(translateconfig::CloudEmail, email);
    config.set(translateconfig::CloudPassword, password);

    QVector<SnapCoveTranslateResult> results;
    SnapCoveTranslateService service(&config);
    connect(&service, &SnapCoveTranslateService::snapCoveFinished, &service,
            [&results](const SnapCoveTranslateResult& result) { results.append(result); });

    SnapCoveTranslateRequest textRequest;
    textRequest.requestId = QStringLiteral("cloud-text-1");
    textRequest.text = QStringLiteral("Hello world");
    textRequest.sourceLanguage = QStringLiteral("en");
    textRequest.targetLanguage = QStringLiteral("zh-CN");
    service.snapCoveRequestText(textRequest);
    QVERIFY2(snapCoveWaitForResults(results, 1), "cloud text request timed out");

    SnapCoveTranslateRequest imageRequest;
    imageRequest.requestId = QStringLiteral("cloud-image-1");
    imageRequest.image = snapCoveTestImage();
    imageRequest.sourceLanguage = QStringLiteral("en");
    imageRequest.targetLanguage = QStringLiteral("zh-CN");
    service.snapCoveRequestImage(imageRequest);
    QVERIFY2(snapCoveWaitForResults(results, 2), "cloud image request timed out");

    const SnapCoveTranslateResult textResult = results.at(0);
    QVERIFY2(textResult.ok, qPrintable(textResult.error));
    QCOMPARE(static_cast<int>(textResult.provider),
             static_cast<int>(SnapCoveTranslateProvider::SelfHosted));
    QCOMPARE(textResult.translatedText, QStringLiteral("你好，世界"));
    QCOMPARE(textResult.sourceText, QStringLiteral("Hello world"));
    QVERIFY(textResult.blocks.isEmpty());
    QVERIFY(textResult.renderedImage.isNull());
    QVERIFY(!snapCoveResultContainsAny(
        textResult, {password, accessTokenOne, accessTokenTwo, refreshTokenOne, refreshTokenTwo}));

    const SnapCoveTranslateResult imageResult = results.at(1);
    QVERIFY2(imageResult.ok, qPrintable(imageResult.error));
    QCOMPARE(imageResult.sourceText, QStringLiteral("Screen text"));
    QCOMPARE(imageResult.translatedText, QStringLiteral("屏幕文字"));
    QCOMPARE(imageResult.blocks.size(), 1);
    QVERIFY(!imageResult.renderedImage.isNull());
    QCOMPARE(imageResult.renderedImage.pixelColor(0, 0), snapCoveRenderedTestColor());
    QVERIFY(!snapCoveResultContainsAny(
        imageResult, {password, accessTokenOne, accessTokenTwo, refreshTokenOne, refreshTokenTwo}));

    const QVector<SnapCoveHttpRequest> loginRequests =
        snapCoveRequestsForPath(server, QStringLiteral("/auth3/login/password"));
    QCOMPARE(loginRequests.size(), 1);
    bool loginJsonOk = false;
    const QJsonObject loginBody = snapCoveParseJson(loginRequests.constFirst().body, &loginJsonOk);
    QVERIFY(loginJsonOk);
    QCOMPARE(loginBody.value(QStringLiteral("channel")).toString(), QStringLiteral("email"));
    QCOMPARE(loginBody.value(QStringLiteral("identifier")).toString(), email);
    QCOMPARE(loginBody.value(QStringLiteral("password")).toString(), password);

    const QVector<SnapCoveHttpRequest> refreshRequests =
        snapCoveRequestsForPath(server, QStringLiteral("/auth3/token/new_access_token"));
    QCOMPARE(refreshRequests.size(), 1);
    bool refreshJsonOk = false;
    const QJsonObject refreshBody =
        snapCoveParseJson(refreshRequests.constFirst().body, &refreshJsonOk);
    QVERIFY(refreshJsonOk);
    QCOMPARE(refreshBody.value(QStringLiteral("refreshToken")).toString(), refreshTokenOne);

    const QVector<SnapCoveHttpRequest> textRequests =
        snapCoveRequestsForPath(server, QStringLiteral("/api2/tr/ai/translate/text"));
    QCOMPARE(textRequests.size(), 2);
    QCOMPARE(snapCoveHeader(textRequests.at(0), "authorization"),
             QByteArrayLiteral("Bearer ") + accessTokenOne.toUtf8());
    QCOMPARE(snapCoveHeader(textRequests.at(1), "authorization"),
             QByteArrayLiteral("Bearer ") + accessTokenTwo.toUtf8());
    bool textJsonOk = false;
    const QJsonObject textBody = snapCoveParseJson(textRequests.at(1).body, &textJsonOk);
    QVERIFY(textJsonOk);
    QCOMPARE(textBody.value(QStringLiteral("sourceLang")).toString(), QStringLiteral("en"));
    QCOMPARE(textBody.value(QStringLiteral("targetLang")).toString(), QStringLiteral("zh-CN"));
    const QJsonArray blocks = textBody.value(QStringLiteral("translateTexts")).toArray();
    QCOMPARE(blocks.size(), 1);
    QCOMPARE(blocks.at(0).toObject().value(QStringLiteral("sourceText")).toString(),
             QStringLiteral("Hello world"));

    const QVector<SnapCoveHttpRequest> imageRequests =
        snapCoveRequestsForPath(server, QStringLiteral("/api2/tr/ai/translate/image"));
    QCOMPARE(imageRequests.size(), 1);
    QCOMPARE(snapCoveHeader(imageRequests.constFirst(), "authorization"),
             QByteArrayLiteral("Bearer ") + accessTokenTwo.toUtf8());
    bool imageJsonOk = false;
    const QJsonObject imageBody = snapCoveParseJson(imageRequests.constFirst().body, &imageJsonOk);
    QVERIFY(imageJsonOk);
    const QImage uploadedImage = QImage::fromData(
        QByteArray::fromBase64(imageBody.value(QStringLiteral("content")).toString().toLatin1()));
    QVERIFY(!uploadedImage.isNull());
    QCOMPARE(uploadedImage.size(), snapCoveTestImage().size());
}

void TestTranslate::sceneIsSentAndNormalized()
{
    QCOMPARE(snapCoveNormalizeTranslateScene(QString()), QStringLiteral("general"));
    QCOMPARE(snapCoveNormalizeTranslateScene(QStringLiteral(" Medical ")),
             QStringLiteral("medical"));
    QCOMPARE(snapCoveNormalizeTranslateScene(QStringLiteral("unknown")),
             QStringLiteral("general"));
    QVERIFY(snapCoveTranslateSceneKeys().contains(QStringLiteral("code")));

    SnapCoveLocalHttpServer server;
    QVERIFY(server.isListening());
    server.on(QStringLiteral("POST"), QStringLiteral("/api2/tr/ai/translate/text"),
              [](const SnapCoveHttpRequest&)
              {
                  return snapCoveJsonResponse(snapCoveObject(
                      {{QStringLiteral("code"), 0},
                       {QStringLiteral("message"), QStringLiteral("ok")},
                       {QStringLiteral("data"),
                        snapCoveObject({{QStringLiteral("translatedText"),
                                         QStringLiteral("你好")},
                                        {QStringLiteral("sourceText"),
                                         QStringLiteral("Hello")},
                                        {QStringLiteral("srcLang"), QStringLiteral("en")},
                                        {QStringLiteral("dstLang"),
                                         QStringLiteral("zh-CN")}})}}));
              });
    const QImage renderedImage = snapCoveRenderedTestImage();
    server.on(QStringLiteral("POST"), QStringLiteral("/api2/tr/ai/translate/image"),
              [renderedImage](const SnapCoveHttpRequest&)
              {
                  return snapCoveJsonResponse(snapCoveObject(
                      {{QStringLiteral("code"), 0},
                       {QStringLiteral("message"), QStringLiteral("ok")},
                       {QStringLiteral("data"),
                        snapCoveObject({{QStringLiteral("renderImage"),
                                         snapCoveImageBase64(renderedImage)},
                                        {QStringLiteral("ocrText"),
                                         QStringLiteral("Screen text")},
                                        {QStringLiteral("srcLang"), QStringLiteral("en")},
                                        {QStringLiteral("dstLang"),
                                         QStringLiteral("zh-CN")},
                                        {QStringLiteral("translateTexts"),
                                         QJsonArray{snapCoveObject(
                                             {{QStringLiteral("pos"),
                                               snapCoveObject({{QStringLiteral("x"), 4},
                                                               {QStringLiteral("y"), 5},
                                                               {QStringLiteral("w"), 60},
                                                               {QStringLiteral("h"), 20}})},
                                              {QStringLiteral("source"),
                                               QStringLiteral("Screen text")},
                                              {QStringLiteral("target"),
                                               QStringLiteral("屏幕文字")}})}}})}}));
              });

    SnapCoveTestConfig config;
    config.set(translateconfig::Provider, QStringLiteral("selfHosted"));
    config.set(translateconfig::CloudBaseUrl, server.url().toString());
    config.set(translateconfig::CloudProvider, QStringLiteral("ai"));
    config.set(translateconfig::CloudAccessToken, QStringLiteral("fake-static-token"));

    QVector<SnapCoveTranslateResult> results;
    SnapCoveTranslateService service(&config);
    connect(&service, &SnapCoveTranslateService::snapCoveFinished, &service,
            [&results](const SnapCoveTranslateResult& result) { results.append(result); });

    SnapCoveTranslateRequest medicalRequest;
    medicalRequest.requestId = QStringLiteral("scene-medical");
    medicalRequest.text = QStringLiteral("Hello");
    medicalRequest.sourceLanguage = QStringLiteral("en");
    medicalRequest.targetLanguage = QStringLiteral("zh-CN");
    medicalRequest.scene = QStringLiteral("medical");
    service.snapCoveRequestText(medicalRequest);
    QVERIFY2(snapCoveWaitForResults(results, 1), "scene medical request timed out");

    SnapCoveTranslateRequest fallbackRequest;
    fallbackRequest.requestId = QStringLiteral("scene-fallback");
    fallbackRequest.text = QStringLiteral("Hello");
    fallbackRequest.sourceLanguage = QStringLiteral("en");
    fallbackRequest.targetLanguage = QStringLiteral("zh-CN");
    fallbackRequest.scene = QStringLiteral("unknown-scene");
    service.snapCoveRequestText(fallbackRequest);
    QVERIFY2(snapCoveWaitForResults(results, 2), "scene fallback request timed out");

    SnapCoveTranslateRequest imageRequest;
    imageRequest.requestId = QStringLiteral("scene-image");
    imageRequest.image = snapCoveTestImage();
    imageRequest.sourceLanguage = QStringLiteral("en");
    imageRequest.targetLanguage = QStringLiteral("zh-CN");
    imageRequest.scene = QStringLiteral("code");
    service.snapCoveRequestImage(imageRequest);
    QVERIFY2(snapCoveWaitForResults(results, 3), "scene image request timed out");
    QVERIFY2(results.at(0).ok, qPrintable(results.at(0).error));
    QVERIFY2(results.at(1).ok, qPrintable(results.at(1).error));
    QVERIFY2(results.at(2).ok, qPrintable(results.at(2).error));

    const QVector<SnapCoveHttpRequest> textRequests =
        snapCoveRequestsForPath(server, QStringLiteral("/api2/tr/ai/translate/text"));
    QCOMPARE(textRequests.size(), 2);
    bool firstOk = false;
    const QJsonObject firstBody = snapCoveParseJson(textRequests.at(0).body, &firstOk);
    QVERIFY(firstOk);
    QCOMPARE(firstBody.value(QStringLiteral("scene")).toString(), QStringLiteral("medical"));
    bool secondOk = false;
    const QJsonObject secondBody = snapCoveParseJson(textRequests.at(1).body, &secondOk);
    QVERIFY(secondOk);
    QCOMPARE(secondBody.value(QStringLiteral("scene")).toString(),
             QStringLiteral("general"));

    const QVector<SnapCoveHttpRequest> imageRequests =
        snapCoveRequestsForPath(server, QStringLiteral("/api2/tr/ai/translate/image"));
    QCOMPARE(imageRequests.size(), 1);
    bool imageOk = false;
    const QJsonObject imageBody = snapCoveParseJson(imageRequests.constFirst().body, &imageOk);
    QVERIFY(imageOk);
    QCOMPARE(imageBody.value(QStringLiteral("scene")).toString(), QStringLiteral("code"));
}

void TestTranslate::cloudAuthScopeChangeInvalidatesCachedTokens()
{
    SnapCoveLocalHttpServer serverOne;
    SnapCoveLocalHttpServer serverTwo;
    QVERIFY(serverOne.isListening());
    QVERIFY(serverTwo.isListening());

    const QString firstEmail = QStringLiteral("account-one@example.com");
    const QString firstPassword = QStringLiteral("fake-account-one-password");
    const QString secondEmail = QStringLiteral("account-two@example.com");
    const QString secondPassword = QStringLiteral("fake-account-two-password");
    const QString oldAccessToken = QStringLiteral("fake-old-access-token");
    const QString oldRefreshToken = QStringLiteral("fake-old-refresh-token");
    const QString firstNewAccessToken = QStringLiteral("fake-account-one-access-token");
    const QString firstNewRefreshToken = QStringLiteral("fake-account-one-refresh-token");
    const QString secondNewAccessToken = QStringLiteral("fake-account-two-access-token");
    const QString secondNewRefreshToken = QStringLiteral("fake-account-two-refresh-token");
    int serverTwoLoginCount = 0;

    serverOne.on(QStringLiteral("POST"), QStringLiteral("/auth3/login/password"),
                 [oldAccessToken, oldRefreshToken](const SnapCoveHttpRequest&)
                 { return snapCoveCloudAuthResponse(oldAccessToken, oldRefreshToken); });
    serverOne.on(QStringLiteral("POST"), QStringLiteral("/api2/tr/ai/translate/text"),
                 [](const SnapCoveHttpRequest&)
                 { return snapCoveCloudTextResponse(QStringLiteral("服务器一结果")); });
    serverTwo.on(
        QStringLiteral("POST"), QStringLiteral("/auth3/login/password"),
        [&serverTwoLoginCount, firstNewAccessToken, firstNewRefreshToken, secondNewAccessToken,
         secondNewRefreshToken](const SnapCoveHttpRequest&)
        {
            ++serverTwoLoginCount;
            return serverTwoLoginCount == 1
                       ? snapCoveCloudAuthResponse(firstNewAccessToken, firstNewRefreshToken)
                       : snapCoveCloudAuthResponse(secondNewAccessToken, secondNewRefreshToken);
        });
    serverTwo.on(QStringLiteral("POST"), QStringLiteral("/api2/tr/ai/translate/text"),
                 [](const SnapCoveHttpRequest&)
                 { return snapCoveCloudTextResponse(QStringLiteral("服务器二结果")); });

    SnapCoveTestConfig config;
    config.set(translateconfig::Provider, QStringLiteral("selfHosted"));
    config.set(translateconfig::CloudProvider, QStringLiteral("ai"));
    config.set(translateconfig::CloudBaseUrl, serverOne.url().toString());
    config.set(translateconfig::CloudEmail, firstEmail);
    config.set(translateconfig::CloudPassword, firstPassword);

    QVector<SnapCoveTranslateResult> results;
    SnapCoveTranslateService service(&config);
    connect(&service, &SnapCoveTranslateService::snapCoveFinished, &service,
            [&results](const SnapCoveTranslateResult& result) { results.append(result); });

    SnapCoveTranslateRequest request;
    request.text = QStringLiteral("Hello");
    request.sourceLanguage = QStringLiteral("en");
    request.targetLanguage = QStringLiteral("zh-CN");

    request.requestId = QStringLiteral("scope-server-one");
    service.snapCoveRequestText(request);
    QVERIFY2(snapCoveWaitForResults(results, 1), "first cloud request timed out");
    QVERIFY2(results.at(0).ok, qPrintable(results.at(0).error));

    config.set(translateconfig::CloudBaseUrl, serverTwo.url().toString());
    request.requestId = QStringLiteral("scope-server-two");
    service.snapCoveRequestText(request);
    QVERIFY2(snapCoveWaitForResults(results, 2), "base URL change request timed out");
    QVERIFY2(results.at(1).ok, qPrintable(results.at(1).error));
    QCOMPARE(results.at(1).translatedText, QStringLiteral("服务器二结果"));

    config.set(translateconfig::CloudEmail, secondEmail);
    config.set(translateconfig::CloudPassword, secondPassword);
    request.requestId = QStringLiteral("scope-account-two");
    service.snapCoveRequestText(request);
    QVERIFY2(snapCoveWaitForResults(results, 3), "account change request timed out");
    QVERIFY2(results.at(2).ok, qPrintable(results.at(2).error));
    QCOMPARE(results.at(2).translatedText, QStringLiteral("服务器二结果"));

    const QVector<SnapCoveHttpRequest> serverOneLogins =
        snapCoveRequestsForPath(serverOne, QStringLiteral("/auth3/login/password"));
    const QVector<SnapCoveHttpRequest> serverOneTranslations =
        snapCoveRequestsForPath(serverOne, QStringLiteral("/api2/tr/ai/translate/text"));
    QCOMPARE(serverOneLogins.size(), 1);
    QCOMPARE(serverOneTranslations.size(), 1);
    QCOMPARE(snapCoveHeader(serverOneTranslations.constFirst(), "authorization"),
             QByteArrayLiteral("Bearer ") + oldAccessToken.toUtf8());

    const QVector<SnapCoveHttpRequest> serverTwoLogins =
        snapCoveRequestsForPath(serverTwo, QStringLiteral("/auth3/login/password"));
    const QVector<SnapCoveHttpRequest> serverTwoTranslations =
        snapCoveRequestsForPath(serverTwo, QStringLiteral("/api2/tr/ai/translate/text"));
    QCOMPARE(serverTwoLogins.size(), 2);
    QCOMPARE(serverTwoTranslations.size(), 2);

    bool firstLoginJsonOk = false;
    const QJsonObject firstLogin = snapCoveParseJson(serverTwoLogins.at(0).body, &firstLoginJsonOk);
    QVERIFY(firstLoginJsonOk);
    QCOMPARE(firstLogin.value(QStringLiteral("identifier")).toString(), firstEmail);
    QCOMPARE(firstLogin.value(QStringLiteral("password")).toString(), firstPassword);
    bool secondLoginJsonOk = false;
    const QJsonObject secondLogin =
        snapCoveParseJson(serverTwoLogins.at(1).body, &secondLoginJsonOk);
    QVERIFY(secondLoginJsonOk);
    QCOMPARE(secondLogin.value(QStringLiteral("identifier")).toString(), secondEmail);
    QCOMPARE(secondLogin.value(QStringLiteral("password")).toString(), secondPassword);

    QCOMPARE(snapCoveHeader(serverTwoTranslations.at(0), "authorization"),
             QByteArrayLiteral("Bearer ") + firstNewAccessToken.toUtf8());
    QCOMPARE(snapCoveHeader(serverTwoTranslations.at(1), "authorization"),
             QByteArrayLiteral("Bearer ") + secondNewAccessToken.toUtf8());
    for (const SnapCoveHttpRequest& serverTwoRequest : serverTwo.requests())
    {
        QVERIFY(!snapCoveRequestContainsText(serverTwoRequest, oldAccessToken));
        QVERIFY(!snapCoveRequestContainsText(serverTwoRequest, oldRefreshToken));
    }
    QVERIFY(!snapCoveRequestContainsText(serverTwoLogins.at(1), firstNewAccessToken));
    QVERIFY(!snapCoveRequestContainsText(serverTwoLogins.at(1), firstNewRefreshToken));
    QVERIFY(!snapCoveRequestContainsText(serverTwoTranslations.at(1), firstNewAccessToken));
    QVERIFY(!snapCoveRequestContainsText(serverTwoTranslations.at(1), firstNewRefreshToken));
    QVERIFY(snapCoveRequestsForPath(serverOne, QStringLiteral("/auth3/token/new_access_token"))
                .isEmpty());
    QVERIFY(snapCoveRequestsForPath(serverTwo, QStringLiteral("/auth3/token/new_access_token"))
                .isEmpty());
}

void TestTranslate::cloudScopeChangeCancelsInFlightRequest()
{
    SnapCoveLocalHttpServer serverOne;
    SnapCoveLocalHttpServer serverTwo;
    QVERIFY(serverOne.isListening());
    QVERIFY(serverTwo.isListening());

    const QString firstAccessToken = QStringLiteral("scope-inflight-old-token");
    const QString secondAccessToken = QStringLiteral("scope-inflight-new-token");
    std::optional<SnapCoveLocalHttpServer::DeferredResponder> pendingTranslation;
    serverOne.on(QStringLiteral("POST"), QStringLiteral("/auth3/login/password"),
                 [firstAccessToken](const SnapCoveHttpRequest&)
                 {
                     return snapCoveCloudAuthResponse(firstAccessToken,
                                                      QStringLiteral("old-refresh"));
                 });
    serverOne.onDeferred(
        QStringLiteral("POST"), QStringLiteral("/api2/tr/ai/translate/text"),
        [&pendingTranslation](const SnapCoveHttpRequest&,
                              SnapCoveLocalHttpServer::DeferredResponder responder)
        { pendingTranslation = std::move(responder); });
    serverTwo.on(QStringLiteral("POST"), QStringLiteral("/auth3/login/password"),
                 [secondAccessToken](const SnapCoveHttpRequest&)
                 {
                     return snapCoveCloudAuthResponse(secondAccessToken,
                                                      QStringLiteral("new-refresh"));
                 });
    serverTwo.on(QStringLiteral("POST"), QStringLiteral("/api2/tr/ai/translate/text"),
                 [](const SnapCoveHttpRequest&)
                 { return snapCoveCloudTextResponse(QStringLiteral("新服务器译文")); });

    SnapCoveTestConfig config;
    config.set(translateconfig::Provider, QStringLiteral("selfHosted"));
    config.set(translateconfig::CloudProvider, QStringLiteral("ai"));
    config.set(translateconfig::CloudBaseUrl, serverOne.url().toString());
    config.set(translateconfig::CloudEmail, QStringLiteral("scope@example.com"));
    config.set(translateconfig::CloudPassword, QStringLiteral("scope-password"));

    QVector<SnapCoveTranslateResult> results;
    SnapCoveTranslateService service(&config);
    connect(&service, &SnapCoveTranslateService::snapCoveFinished, &service,
            [&results](const SnapCoveTranslateResult& result) { results.append(result); });

    SnapCoveTranslateRequest request;
    request.requestId = QStringLiteral("scope-inflight");
    request.text = QStringLiteral("Hello");
    request.sourceLanguage = QStringLiteral("en");
    request.targetLanguage = QStringLiteral("zh-CN");
    service.snapCoveRequestText(request);
    QTRY_VERIFY_WITH_TIMEOUT(pendingTranslation.has_value(), 4000);

    config.set(translateconfig::CloudBaseUrl, serverTwo.url().toString());
    QVERIFY2(snapCoveWaitForResults(results, 1), "scope change did not finish request immediately");
    QVERIFY(!results.at(0).ok);
    QVERIFY2(results.at(0).error.contains(QStringLiteral("配置已变更")),
             qPrintable(results.at(0).error));
    QCOMPARE(serverTwo.requestCount(), 0);

    request.requestId = QStringLiteral("scope-after-change");
    service.snapCoveRequestText(request);
    QVERIFY2(snapCoveWaitForResults(results, 2), "request on new scope timed out");
    QVERIFY2(results.at(1).ok, qPrintable(results.at(1).error));
    QCOMPARE(results.at(1).translatedText, QStringLiteral("新服务器译文"));
    QCOMPARE(serverTwo.requestCount(), 2);
    for (const SnapCoveHttpRequest& httpRequest : serverTwo.requests())
    {
        QVERIFY(!snapCoveRequestContainsText(httpRequest, firstAccessToken));
    }

    if (pendingTranslation)
    {
        SnapCoveLocalHttpServer::DeferredResponder responder = std::move(*pendingTranslation);
        responder(snapCoveCloudTextResponse(QStringLiteral("旧服务器迟到结果")));
    }
    QTest::qWait(50);
    QCOMPARE(results.size(), 2);
    QCOMPARE(results.at(1).translatedText, QStringLiteral("新服务器译文"));
}

void TestTranslate::concurrentUnauthorizedRequestsRefreshOnlyOnce()
{
    SnapCoveLocalHttpServer server;
    QVERIFY(server.isListening());
    const QString oldAccessToken = QStringLiteral("fake-concurrent-old-access");
    const QString oldRefreshToken = QStringLiteral("fake-concurrent-old-refresh");
    const QString newAccessToken = QStringLiteral("fake-concurrent-new-access");
    const QString newRefreshToken = QStringLiteral("fake-concurrent-new-refresh");
    const SnapCoveHttpResponse unauthorized = snapCoveCloudUnauthorizedResponse();
    int loginCount = 0;
    int refreshCount = 0;
    int oldTokenAttempts = 0;
    int newTokenAttempts = 0;
    bool newTokenObserved = false;
    bool unexpectedAuthorization = false;
    std::optional<SnapCoveLocalHttpServer::DeferredResponder> pendingStaleUnauthorized;

    const auto releaseStaleUnauthorized = [&]()
    {
        if (!pendingStaleUnauthorized)
        {
            return;
        }
        SnapCoveLocalHttpServer::DeferredResponder responder = std::move(*pendingStaleUnauthorized);
        pendingStaleUnauthorized.reset();
        responder(unauthorized);
    };

    server.on(QStringLiteral("POST"), QStringLiteral("/auth3/login/password"),
              [&loginCount, oldAccessToken, oldRefreshToken](const SnapCoveHttpRequest&)
              {
                  ++loginCount;
                  return snapCoveCloudAuthResponse(oldAccessToken, oldRefreshToken);
              });
    server.on(QStringLiteral("POST"), QStringLiteral("/auth3/token/new_access_token"),
              [&refreshCount, newAccessToken, newRefreshToken](const SnapCoveHttpRequest&)
              {
                  ++refreshCount;
                  return snapCoveCloudAuthResponse(newAccessToken, newRefreshToken);
              });
    server.onDeferred(
        QStringLiteral("POST"), QStringLiteral("/api2/tr/ai/translate/text"),
        [&](const SnapCoveHttpRequest& request,
            SnapCoveLocalHttpServer::DeferredResponder responder)
        {
            const QByteArray authorization = snapCoveHeader(request, "authorization");
            if (authorization == QByteArrayLiteral("Bearer ") + oldAccessToken.toUtf8())
            {
                ++oldTokenAttempts;
                if (oldTokenAttempts == 1)
                {
                    responder(unauthorized);
                    return;
                }
                pendingStaleUnauthorized = std::move(responder);
                if (newTokenObserved)
                {
                    releaseStaleUnauthorized();
                }
                return;
            }
            if (authorization == QByteArrayLiteral("Bearer ") + newAccessToken.toUtf8())
            {
                ++newTokenAttempts;
                newTokenObserved = true;
                releaseStaleUnauthorized();
                responder(snapCoveCloudTextResponse(QStringLiteral("并发刷新结果")));
                return;
            }
            unexpectedAuthorization = true;
            responder(unauthorized);
        });

    SnapCoveTestConfig config;
    config.set(translateconfig::Provider, QStringLiteral("selfHosted"));
    config.set(translateconfig::CloudProvider, QStringLiteral("ai"));
    config.set(translateconfig::CloudBaseUrl, server.url().toString());
    config.set(translateconfig::CloudEmail, QStringLiteral("concurrent@example.com"));
    config.set(translateconfig::CloudPassword, QStringLiteral("fake-concurrent-password"));

    QVector<SnapCoveTranslateResult> results;
    SnapCoveTranslateService service(&config);
    connect(&service, &SnapCoveTranslateService::snapCoveFinished, &service,
            [&results](const SnapCoveTranslateResult& result) { results.append(result); });

    SnapCoveTranslateRequest firstRequest;
    firstRequest.requestId = QStringLiteral("concurrent-a");
    firstRequest.text = QStringLiteral("First");
    firstRequest.sourceLanguage = QStringLiteral("en");
    firstRequest.targetLanguage = QStringLiteral("zh-CN");
    SnapCoveTranslateRequest secondRequest = firstRequest;
    secondRequest.requestId = QStringLiteral("concurrent-b");
    secondRequest.text = QStringLiteral("Second");
    service.snapCoveRequestText(firstRequest);
    service.snapCoveRequestText(secondRequest);

    QVERIFY2(snapCoveWaitForResults(results, 2, 12000),
             "concurrent unauthorized requests timed out");
    QVERIFY(!unexpectedAuthorization);
    QVERIFY2(results.at(0).ok, qPrintable(results.at(0).error));
    QVERIFY2(results.at(1).ok, qPrintable(results.at(1).error));
    QStringList resultIds{results.at(0).requestId, results.at(1).requestId};
    resultIds.sort();
    QCOMPARE(resultIds,
             QStringList({QStringLiteral("concurrent-a"), QStringLiteral("concurrent-b")}));
    QCOMPARE(results.at(0).translatedText, QStringLiteral("并发刷新结果"));
    QCOMPARE(results.at(1).translatedText, QStringLiteral("并发刷新结果"));
    QCOMPARE(loginCount, 1);
    QCOMPARE(refreshCount, 1);
    QCOMPARE(oldTokenAttempts, 2);
    QCOMPARE(newTokenAttempts, 2);

    const QVector<SnapCoveHttpRequest> refreshRequests =
        snapCoveRequestsForPath(server, QStringLiteral("/auth3/token/new_access_token"));
    QCOMPARE(refreshRequests.size(), 1);
    bool refreshJsonOk = false;
    const QJsonObject refreshBody =
        snapCoveParseJson(refreshRequests.constFirst().body, &refreshJsonOk);
    QVERIFY(refreshJsonOk);
    QCOMPARE(refreshBody.value(QStringLiteral("refreshToken")).toString(), oldRefreshToken);
    QVERIFY(!snapCoveRequestContainsText(refreshRequests.constFirst(), newRefreshToken));

    const QVector<SnapCoveHttpRequest> translationRequests =
        snapCoveRequestsForPath(server, QStringLiteral("/api2/tr/ai/translate/text"));
    QCOMPARE(translationRequests.size(), 4);
    int observedOldBearer = 0;
    int observedNewBearer = 0;
    for (const SnapCoveHttpRequest& translationRequest : translationRequests)
    {
        const QByteArray authorization = snapCoveHeader(translationRequest, "authorization");
        if (authorization == QByteArrayLiteral("Bearer ") + oldAccessToken.toUtf8())
        {
            ++observedOldBearer;
        }
        else if (authorization == QByteArrayLiteral("Bearer ") + newAccessToken.toUtf8())
        {
            ++observedNewBearer;
        }
    }
    QCOMPARE(observedOldBearer, 2);
    QCOMPARE(observedNewBearer, 2);
}

void TestTranslate::cloudAuthTimeoutHonorsRequestDeadline()
{
    SnapCoveLocalHttpServer server;
    QVERIFY(server.isListening());
    std::optional<SnapCoveLocalHttpServer::DeferredResponder> pendingRefresh;
    int refreshCount = 0;
    server.on(QStringLiteral("POST"), QStringLiteral("/auth3/login/password"),
              [](const SnapCoveHttpRequest&)
              {
                  return snapCoveCloudAuthResponse(QStringLiteral("timeout-old-token"),
                                                   QStringLiteral("timeout-refresh-token"));
              });
    server.on(QStringLiteral("POST"), QStringLiteral("/api2/tr/ai/translate/text"),
              [](const SnapCoveHttpRequest&) { return snapCoveCloudUnauthorizedResponse(); });
    server.onDeferred(
        QStringLiteral("POST"), QStringLiteral("/auth3/token/new_access_token"),
        [&refreshCount, &pendingRefresh](const SnapCoveHttpRequest&,
                                         SnapCoveLocalHttpServer::DeferredResponder responder)
        {
            ++refreshCount;
            pendingRefresh = std::move(responder);
        });

    SnapCoveTestConfig config;
    config.set(translateconfig::Provider, QStringLiteral("selfHosted"));
    config.set(translateconfig::CloudProvider, QStringLiteral("ai"));
    config.set(translateconfig::CloudBaseUrl, server.url().toString());
    config.set(translateconfig::CloudEmail, QStringLiteral("timeout@example.com"));
    config.set(translateconfig::CloudPassword, QStringLiteral("timeout-password"));
    config.set(translateconfig::TimeoutSeconds, 5);

    QVector<SnapCoveTranslateResult> results;
    SnapCoveTranslateService service(&config);
    connect(&service, &SnapCoveTranslateService::snapCoveFinished, &service,
            [&results](const SnapCoveTranslateResult& result) { results.append(result); });

    SnapCoveTranslateRequest request;
    request.requestId = QStringLiteral("timeout-after-refresh");
    request.text = QStringLiteral("Hello");
    request.sourceLanguage = QStringLiteral("en");
    request.targetLanguage = QStringLiteral("zh-CN");
    QElapsedTimer elapsed;
    elapsed.start();
    service.snapCoveRequestText(request);
    QVERIFY2(snapCoveWaitForResults(results, 1, 9000), "cloud auth timeout did not fire");
    const qint64 elapsedMs = elapsed.elapsed();
    QVERIFY(!results.at(0).ok);
    QVERIFY2(results.at(0).error.contains(QStringLiteral("超时")),
             qPrintable(results.at(0).error));
    QVERIFY2(elapsedMs >= 4500 && elapsedMs < 8500,
             qPrintable(QStringLiteral("unexpected timeout elapsed=%1ms").arg(elapsedMs)));
    QCOMPARE(refreshCount, 1);
    QVERIFY(pendingRefresh.has_value());
}

void TestTranslate::providerBusinessErrorsAreReported()
{
    SnapCoveLocalHttpServer server;
    QVERIFY(server.isListening());
    server.on(QStringLiteral("POST"), QStringLiteral("/api"),
              [](const SnapCoveHttpRequest&)
              {
                  return snapCoveJsonResponse(snapCoveObject(
                      {{QStringLiteral("errorCode"), QStringLiteral("202")},
                       {QStringLiteral("errorMsg"), QStringLiteral("youdao invalid signature")}}));
              });
    server.on(QStringLiteral("POST"), QStringLiteral("/api/trans/vip/translate"),
              [](const SnapCoveHttpRequest&)
              {
                  return snapCoveJsonResponse(snapCoveObject(
                      {{QStringLiteral("error_code"), QStringLiteral("54001")},
                       {QStringLiteral("error_msg"), QStringLiteral("baidu invalid signature")}}));
              });
    server.on(QStringLiteral("POST"), QStringLiteral("/api2/tr/translate/text"),
              [](const SnapCoveHttpRequest&)
              {
                  return snapCoveJsonResponse(snapCoveObject(
                      {{QStringLiteral("code"), 1901},
                       {QStringLiteral("message"), QStringLiteral("cloud quota exceeded")}}));
              });

    SnapCoveTestConfig config;
    snapCoveConfigureYoudao(config, server.url());
    snapCoveConfigureBaidu(config, server.url());
    config.set(translateconfig::CloudBaseUrl, server.url().toString());
    config.set(translateconfig::CloudAccessToken, QStringLiteral("fake-static-token"));

    QVector<SnapCoveTranslateResult> results;
    SnapCoveTranslateService service(&config);
    connect(&service, &SnapCoveTranslateService::snapCoveFinished, &service,
            [&results](const SnapCoveTranslateResult& result) { results.append(result); });

    SnapCoveTranslateRequest request;
    request.text = QStringLiteral("Hello");
    request.sourceLanguage = QStringLiteral("auto");
    request.targetLanguage = QStringLiteral("zh-CN");

    config.set(translateconfig::Provider, QStringLiteral("youdao"));
    request.requestId = QStringLiteral("error-youdao");
    service.snapCoveRequestText(request);
    QVERIFY2(snapCoveWaitForResults(results, 1), "Youdao business error request timed out");
    QVERIFY(!results.at(0).ok);
    QVERIFY2(results.at(0).error.contains(QStringLiteral("youdao invalid signature")),
             qPrintable(results.at(0).error));

    config.set(translateconfig::Provider, QStringLiteral("baidu"));
    request.requestId = QStringLiteral("error-baidu");
    service.snapCoveRequestText(request);
    QVERIFY2(snapCoveWaitForResults(results, 2), "Baidu business error request timed out");
    QVERIFY(!results.at(1).ok);
    QVERIFY2(results.at(1).error.contains(QStringLiteral("baidu invalid signature")),
             qPrintable(results.at(1).error));

    config.set(translateconfig::Provider, QStringLiteral("selfHosted"));
    request.requestId = QStringLiteral("error-cloud");
    service.snapCoveRequestText(request);
    QVERIFY2(snapCoveWaitForResults(results, 3), "cloud business error request timed out");
    QVERIFY(!results.at(2).ok);
    QVERIFY2(results.at(2).error.contains(QStringLiteral("cloud quota exceeded")),
             qPrintable(results.at(2).error));
}

void TestTranslate::providerErrorCodesHaveActionableHints()
{
    SnapCoveLocalHttpServer server;
    QVERIFY(server.isListening());
    server.on(QStringLiteral("POST"), QStringLiteral("/api"),
              [](const SnapCoveHttpRequest&)
              {
                  return snapCoveJsonResponse(snapCoveObject(
                      {{QStringLiteral("errorCode"), QStringLiteral("108")}}));
              });
    server.on(QStringLiteral("POST"), QStringLiteral("/api/trans/vip/translate"),
              [](const SnapCoveHttpRequest&)
              {
                  return snapCoveJsonResponse(snapCoveObject(
                      {{QStringLiteral("error_code"), QStringLiteral("54001")}}));
              });
    server.on(QStringLiteral("POST"), QStringLiteral("/api2/tr/translate/text"),
              [](const SnapCoveHttpRequest&)
              {
                  return snapCoveJsonResponse(
                      snapCoveObject(
                          {{QStringLiteral("code"), QStringLiteral("TRANSLATION_PROVIDER_ERROR")},
                           {QStringLiteral("message"), QStringLiteral("Translation provider failed")},
                           {QStringLiteral("details"),
                            snapCoveObject({{QStringLiteral("provider"), QStringLiteral("youdao")},
                                            {QStringLiteral("kind"), QStringLiteral("text")},
                                            {QStringLiteral("providerCode"),
                                             QStringLiteral("108")}})}}),
                      502);
              });

    SnapCoveTestConfig config;
    snapCoveConfigureYoudao(config, server.url());
    snapCoveConfigureBaidu(config, server.url());
    config.set(translateconfig::CloudBaseUrl, server.url().toString());
    config.set(translateconfig::CloudAccessToken, QStringLiteral("fake-static-token"));

    QVector<SnapCoveTranslateResult> results;
    SnapCoveTranslateService service(&config);
    connect(&service, &SnapCoveTranslateService::snapCoveFinished, &service,
            [&results](const SnapCoveTranslateResult& result) { results.append(result); });

    SnapCoveTranslateRequest request;
    request.text = QStringLiteral("Hello");
    request.sourceLanguage = QStringLiteral("auto");
    request.targetLanguage = QStringLiteral("zh-CN");

    config.set(translateconfig::Provider, QStringLiteral("youdao"));
    request.requestId = QStringLiteral("hint-youdao-108");
    service.snapCoveRequestText(request);
    QVERIFY2(snapCoveWaitForResults(results, 1), "Youdao 108 request timed out");
    QVERIFY(!results.at(0).ok);
    QVERIFY2(results.at(0).error.contains(QStringLiteral("108"))
                 && results.at(0).error.contains(QStringLiteral("应用 ID")),
             qPrintable(results.at(0).error));

    config.set(translateconfig::Provider, QStringLiteral("baidu"));
    request.requestId = QStringLiteral("hint-baidu-54001");
    service.snapCoveRequestText(request);
    QVERIFY2(snapCoveWaitForResults(results, 2), "Baidu 54001 request timed out");
    QVERIFY(!results.at(1).ok);
    QVERIFY2(results.at(1).error.contains(QStringLiteral("54001"))
                 && results.at(1).error.contains(QStringLiteral("签名校验失败")),
             qPrintable(results.at(1).error));

    config.set(translateconfig::Provider, QStringLiteral("selfHosted"));
    request.requestId = QStringLiteral("hint-cloud-108");
    service.snapCoveRequestText(request);
    QVERIFY2(snapCoveWaitForResults(results, 3), "cloud provider error request timed out");
    QVERIFY(!results.at(2).ok);
    QVERIFY2(results.at(2).error.contains(QStringLiteral("有道翻译"))
                 && results.at(2).error.contains(QStringLiteral("108"))
                 && results.at(2).error.contains(QStringLiteral("应用 ID")),
             qPrintable(results.at(2).error));
}

void TestTranslate::httpErrorsExposeStatusCode()
{
    SnapCoveLocalHttpServer server;
    QVERIFY(server.isListening());
    server.on(
        QStringLiteral("POST"), QStringLiteral("/api"),
        [](const SnapCoveHttpRequest&)
        {
            return snapCoveJsonResponse(
                snapCoveObject({{QStringLiteral("message"), QStringLiteral("upstream failure")}}),
                500);
        });

    SnapCoveTestConfig config;
    snapCoveConfigureYoudao(config, server.url());
    QVector<SnapCoveTranslateResult> results;
    SnapCoveTranslateService service(&config);
    connect(&service, &SnapCoveTranslateService::snapCoveFinished, &service,
            [&results](const SnapCoveTranslateResult& result) { results.append(result); });

    SnapCoveTranslateRequest request;
    request.requestId = QStringLiteral("http-500");
    request.text = QStringLiteral("Hello");
    request.sourceLanguage = QStringLiteral("en");
    request.targetLanguage = QStringLiteral("zh-CN");
    service.snapCoveRequestText(request);
    QVERIFY2(snapCoveWaitForResults(results, 1), "HTTP error request timed out");
    QVERIFY(!results.constFirst().ok);
    QVERIFY2(
        results.constFirst().error.contains(QStringLiteral("500")),
        qPrintable(
            QStringLiteral("HTTP status missing from error: %1").arg(results.constFirst().error)));
}

void TestTranslate::invalidBaseUrlReportsSpecificError()
{
    SnapCoveTestConfig config;
    config.set(translateconfig::Provider, QStringLiteral("youdao"));
    config.set(translateconfig::YoudaoBaseUrl, QStringLiteral("ftp://example.com"));
    config.set(translateconfig::YoudaoAppKey, QStringLiteral("fake-key"));
    config.set(translateconfig::YoudaoAppSecret, QStringLiteral("fake-secret"));

    QVector<SnapCoveTranslateResult> results;
    SnapCoveTranslateService service(&config);
    connect(&service, &SnapCoveTranslateService::snapCoveFinished, &service,
            [&results](const SnapCoveTranslateResult& result) { results.append(result); });
    SnapCoveTranslateRequest request;
    request.requestId = QStringLiteral("invalid-base-url");
    request.text = QStringLiteral("Hello");
    service.snapCoveRequestText(request);
    QCOMPARE(results.size(), 1);
    QVERIFY(!results.at(0).ok);
    QVERIFY2(results.at(0).error.contains(QStringLiteral("翻译服务地址无效")),
             qPrintable(results.at(0).error));
}

void TestTranslate::baiduImageDimensionsAreValidated()
{
    SnapCoveTestConfig config;
    config.set(translateconfig::Provider, QStringLiteral("baidu"));
    config.set(translateconfig::BaiduBaseUrl, QStringLiteral("https://fanyi-api.baidu.com"));
    config.set(translateconfig::BaiduAppId, QStringLiteral("fake-app-id"));
    config.set(translateconfig::BaiduAppSecret, QStringLiteral("fake-secret"));

    QVector<SnapCoveTranslateResult> results;
    SnapCoveTranslateService service(&config);
    connect(&service, &SnapCoveTranslateService::snapCoveFinished, &service,
            [&results](const SnapCoveTranslateResult& result) { results.append(result); });
    SnapCoveTranslateRequest request;
    request.requestId = QStringLiteral("baidu-bad-dimensions");
    request.image = QImage(100, 20, QImage::Format_RGB32);
    request.image.fill(Qt::white);
    service.snapCoveRequestImage(request);
    QCOMPARE(results.size(), 1);
    QVERIFY(!results.at(0).ok);
    QVERIFY2(results.at(0).error.contains(QStringLiteral("百度图片翻译要求")),
             qPrintable(results.at(0).error));
}

void TestTranslate::cancellationCompletesWithCanceledResult()
{
    SnapCoveLocalHttpServer server;
    QVERIFY(server.isListening());
    server.on(QStringLiteral("POST"), QStringLiteral("/api"),
              [](const SnapCoveHttpRequest&) -> std::optional<SnapCoveHttpResponse>
              { return std::nullopt; });

    SnapCoveTestConfig config;
    snapCoveConfigureYoudao(config, server.url());
    QVector<SnapCoveTranslateResult> results;
    SnapCoveTranslateService service(&config);
    connect(&service, &SnapCoveTranslateService::snapCoveFinished, &service,
            [&results](const SnapCoveTranslateResult& result) { results.append(result); });

    SnapCoveTranslateRequest request;
    request.requestId = QStringLiteral("cancel-me");
    request.text = QStringLiteral("Slow request");
    request.sourceLanguage = QStringLiteral("en");
    request.targetLanguage = QStringLiteral("zh-CN");
    service.snapCoveRequestText(request);
    QTRY_COMPARE_WITH_TIMEOUT(server.requestCount(), 1, 3000);

    const qint64 beforeCancel = QDateTime::currentMSecsSinceEpoch();
    service.snapCoveCancel(QStringLiteral("cancel-me"));
    QVERIFY2(snapCoveWaitForResults(results, 1), "canceled request did not finish");
    const qint64 elapsedAfterCancel = QDateTime::currentMSecsSinceEpoch() - beforeCancel;
    QVERIFY(!results.constFirst().ok);
    QCOMPARE(results.constFirst().error, QStringLiteral("已取消"));
    QCOMPARE(results.constFirst().requestId, QStringLiteral("cancel-me"));
    QVERIFY(elapsedAfterCancel < 1000);
    QTest::qWait(50);
    QCOMPARE(results.size(), 1);
}

void TestTranslate::duplicateRequestIdIsRejectedWithoutCancelingOriginal()
{
    SnapCoveLocalHttpServer server;
    QVERIFY(server.isListening());
    std::optional<SnapCoveLocalHttpServer::DeferredResponder> pendingResponse;
    server.onDeferred(QStringLiteral("POST"), QStringLiteral("/api"),
                      [&pendingResponse](const SnapCoveHttpRequest&,
                                         SnapCoveLocalHttpServer::DeferredResponder responder)
                      { pendingResponse = std::move(responder); });

    SnapCoveTestConfig config;
    snapCoveConfigureYoudao(config, server.url());
    QVector<SnapCoveTranslateResult> results;
    SnapCoveTranslateService service(&config);
    connect(&service, &SnapCoveTranslateService::snapCoveFinished, &service,
            [&results](const SnapCoveTranslateResult& result) { results.append(result); });

    SnapCoveTranslateRequest originalRequest;
    originalRequest.requestId = QStringLiteral("duplicate-request-id");
    originalRequest.text = QStringLiteral("Original text");
    originalRequest.sourceLanguage = QStringLiteral("en");
    originalRequest.targetLanguage = QStringLiteral("zh-CN");
    service.snapCoveRequestText(originalRequest);
    QTRY_COMPARE_WITH_TIMEOUT(server.requestCount(), 1, 3000);
    QVERIFY(pendingResponse.has_value());

    SnapCoveTranslateRequest duplicateRequest = originalRequest;
    duplicateRequest.text = QStringLiteral("Duplicate text must not be sent");
    QCOMPARE(service.snapCoveRequestText(duplicateRequest), QStringLiteral("duplicate-request-id"));
    QVERIFY2(snapCoveWaitForResults(results, 1), "duplicate request rejection timed out");
    QVERIFY(!results.at(0).ok);
    QCOMPARE(results.at(0).requestId, QStringLiteral("duplicate-request-id"));
    QCOMPARE(results.at(0).error, QStringLiteral("请求 ID 已在使用"));

    SnapCoveLocalHttpServer::DeferredResponder responder = std::move(*pendingResponse);
    pendingResponse.reset();
    responder(snapCoveJsonResponse(
        snapCoveObject({{QStringLiteral("errorCode"), QStringLiteral("0")},
                        {QStringLiteral("query"), QStringLiteral("Original text")},
                        {QStringLiteral("l"), QStringLiteral("en")},
                        {QStringLiteral("translation"), QJsonArray{QStringLiteral("原始译文")}}})));
    QVERIFY2(snapCoveWaitForResults(results, 2), "original request was not completed");
    QVERIFY2(results.at(1).ok, qPrintable(results.at(1).error));
    QCOMPARE(results.at(1).requestId, QStringLiteral("duplicate-request-id"));
    QCOMPARE(results.at(1).sourceText, QStringLiteral("Original text"));
    QCOMPARE(results.at(1).translatedText, QStringLiteral("原始译文"));

    const QVector<SnapCoveHttpRequest> requests =
        snapCoveRequestsForPath(server, QStringLiteral("/api"));
    QCOMPARE(requests.size(), 1);
    const QMap<QString, QString> form = snapCoveParseForm(requests.constFirst().body);
    QCOMPARE(form.value(QStringLiteral("q")), QStringLiteral("Original text"));
}

void TestTranslate::officialProvidersRequireLoopbackForHttp()
{
    SnapCoveLocalHttpServer server;
    QVERIFY(server.isListening());
    server.on(QStringLiteral("POST"), QStringLiteral("/api"),
              [](const SnapCoveHttpRequest&)
              {
                  return snapCoveJsonResponse(snapCoveObject(
                      {{QStringLiteral("errorCode"), QStringLiteral("0")},
                       {QStringLiteral("query"), QStringLiteral("Hello")},
                       {QStringLiteral("l"), QStringLiteral("en")},
                       {QStringLiteral("translation"), QJsonArray{QStringLiteral("你好")}}}));
              });
    server.on(
        QStringLiteral("POST"), QStringLiteral("/api/trans/vip/translate"),
        [](const SnapCoveHttpRequest&)
        {
            return snapCoveJsonResponse(snapCoveObject(
                {{QStringLiteral("from"), QStringLiteral("en")},
                 {QStringLiteral("to"), QStringLiteral("zh")},
                 {QStringLiteral("trans_result"),
                  QJsonArray{snapCoveObject({{QStringLiteral("src"), QStringLiteral("Hello")},
                                             {QStringLiteral("dst"), QStringLiteral("你好")}})}}}));
        });

    const QVector<SnapCoveTranslateProvider> providers{SnapCoveTranslateProvider::Youdao,
                                                       SnapCoveTranslateProvider::Baidu};
    for (const SnapCoveTranslateProvider provider : providers)
    {
        SnapCoveTestConfig config;
        config.set(translateconfig::Provider, snapCoveTranslateProviderKey(provider));
        if (provider == SnapCoveTranslateProvider::Youdao)
        {
            config.set(translateconfig::YoudaoBaseUrl, QStringLiteral("http://0.0.0.0:9"));
            config.set(translateconfig::YoudaoAppKey, QStringLiteral("fake-app-key"));
            config.set(translateconfig::YoudaoAppSecret, QStringLiteral("fake-app-secret"));
        }
        else
        {
            config.set(translateconfig::BaiduBaseUrl, QStringLiteral("http://0.0.0.0:9"));
            config.set(translateconfig::BaiduAppId, QStringLiteral("fake-app-id"));
            config.set(translateconfig::BaiduAppSecret, QStringLiteral("fake-app-secret"));
        }

        QVector<SnapCoveTranslateResult> results;
        SnapCoveTranslateService service(&config);
        connect(&service, &SnapCoveTranslateService::snapCoveFinished, &service,
                [&results](const SnapCoveTranslateResult& result) { results.append(result); });

        SnapCoveTranslateRequest request;
        request.requestId = QStringLiteral("reject-non-loopback-http");
        request.text = QStringLiteral("Hello");
        request.sourceLanguage = QStringLiteral("en");
        request.targetLanguage = QStringLiteral("zh-CN");
        service.snapCoveRequestText(request);
        QVERIFY2(results.size() == 1, "non-loopback official HTTP was not rejected synchronously");
        QVERIFY(!results.constFirst().ok);
        QVERIFY(!results.constFirst().error.isEmpty());

        if (provider == SnapCoveTranslateProvider::Youdao)
        {
            config.set(translateconfig::YoudaoBaseUrl, server.url().toString());
        }
        else
        {
            config.set(translateconfig::BaiduBaseUrl, server.url().toString());
        }
        request.requestId = QStringLiteral("allow-loopback-http");
        service.snapCoveRequestText(request);
        QVERIFY2(snapCoveWaitForResults(results, 2), "loopback official HTTP request timed out");
        QVERIFY2(results.at(1).ok, qPrintable(results.at(1).error));
        QCOMPARE(results.at(1).translatedText, QStringLiteral("你好"));

        QUrl localhostUrl = server.url();
        localhostUrl.setHost(QStringLiteral("localhost"));
        if (provider == SnapCoveTranslateProvider::Youdao)
        {
            config.set(translateconfig::YoudaoBaseUrl, localhostUrl.toString());
        }
        else
        {
            config.set(translateconfig::BaiduBaseUrl, localhostUrl.toString());
        }
        request.requestId = QStringLiteral("allow-localhost-http");
        service.snapCoveRequestText(request);
        QVERIFY2(snapCoveWaitForResults(results, 3), "localhost official HTTP request timed out");
        QVERIFY2(results.at(2).ok, qPrintable(results.at(2).error));
        QCOMPARE(results.at(2).translatedText, QStringLiteral("你好"));
    }
    QCOMPARE(server.requestCount(), 4);
}

void TestTranslate::renderTranslatedImageOverlaysBlocks()
{
    const QImage source = snapCoveTestImage();
    const QColor originalPixel = source.pixelColor(0, 0);
    SnapCoveTranslatedBlock block;
    block.box = QRectF(18, 22, 104, 34);
    block.sourceText = QStringLiteral("Hello");
    block.translatedText = QStringLiteral("你好世界欢迎使用");

    const QImage rendered = snapCoveRenderTranslatedImage(source, {block});
    QVERIFY(!rendered.isNull());
    QCOMPARE(rendered.size(), source.size());
    QVERIFY2(snapCoveImagesDifferInside(rendered, source, QRect(14, 18, 112, 42)),
             "translated block did not modify the image");
    QRect textBounds;
    for (int yPosition = 0; yPosition < rendered.height(); ++yPosition)
    {
        for (int xPosition = 0; xPosition < rendered.width(); ++xPosition)
        {
            const QColor pixel = rendered.pixelColor(xPosition, yPosition);
            if (pixel.red() < 100 && pixel.green() < 100 && pixel.blue() < 100)
            {
                textBounds = textBounds.isNull()
                                 ? QRect(xPosition, yPosition, 1, 1)
                                 : textBounds.united(QRect(xPosition, yPosition, 1, 1));
            }
        }
    }
    QVERIFY2(textBounds.height() >= 40,
             qPrintable(QStringLiteral("translated text rendered too small: %1px")
                            .arg(textBounds.height())));
    QCOMPARE(source.pixelColor(0, 0), originalPixel);
    QVERIFY(snapCoveRenderTranslatedImage(QImage(), {block}).isNull());
}

void TestTranslate::configuredSecretsAreRedactedFromProviderErrors()
{
    SnapCoveLocalHttpServer server;
    QVERIFY(server.isListening());
    const QString appKey = QStringLiteral("fake-sensitive-app-key");
    const QString appSecret = QStringLiteral("fake-sensitive-app-secret");
    server.on(QStringLiteral("POST"), QStringLiteral("/api"),
              [appSecret](const SnapCoveHttpRequest&)
              {
                  return snapCoveJsonResponse(
                      snapCoveObject({{QStringLiteral("errorCode"), QStringLiteral("202")},
                                      {QStringLiteral("errorMsg"),
                                       QStringLiteral("provider rejected secret ") + appSecret}}));
              });

    SnapCoveTestConfig config;
    snapCoveConfigureYoudao(config, server.url(), appKey, appSecret);
    QVector<SnapCoveTranslateResult> results;
    SnapCoveTranslateService service(&config);
    connect(&service, &SnapCoveTranslateService::snapCoveFinished, &service,
            [&results](const SnapCoveTranslateResult& result) { results.append(result); });

    SnapCoveTranslateRequest request;
    request.requestId = QStringLiteral("secret-error");
    request.text = QStringLiteral("Hello");
    request.sourceLanguage = QStringLiteral("en");
    request.targetLanguage = QStringLiteral("zh-CN");
    service.snapCoveRequestText(request);
    QVERIFY2(snapCoveWaitForResults(results, 1), "secret error request timed out");
    QVERIFY(!results.constFirst().ok);
    QVERIFY2(
        !snapCoveResultContainsAny(results.constFirst(), {appKey, appSecret}),
        qPrintable(
            QStringLiteral("credential leaked into error: %1").arg(results.constFirst().error)));
}

void TestTranslate::rejectsMissingConfiguration()
{
    SnapCoveTestConfig config;
    config.set(translateconfig::Provider, QStringLiteral("youdao"));
    SnapCoveTranslateService service(&config);
    QString reason;
    QVERIFY(!service.snapCoveProviderConfigured(&reason));
    QVERIFY(!reason.isEmpty());

    QVector<SnapCoveTranslateResult> results;
    connect(&service, &SnapCoveTranslateService::snapCoveFinished, &service,
            [&results](const SnapCoveTranslateResult& result) { results.append(result); });

    SnapCoveTranslateRequest request;
    request.text = QStringLiteral("Hello");
    const QString requestId = service.snapCoveRequestText(request);
    QVERIFY(!requestId.isEmpty());
    QCOMPARE(results.size(), 1);
    QVERIFY(!results.constFirst().ok);
    QCOMPARE(results.constFirst().requestId, requestId);
    QVERIFY(results.constFirst().error.contains(QStringLiteral("未配置")));
}

void TestTranslate::emptyCloudBaseUrlReportsMissingConfiguration()
{
    SnapCoveTestConfig config;
    config.set(translateconfig::Provider, QStringLiteral("selfHosted"));
    config.set(translateconfig::CloudAccessToken, QStringLiteral("fake-access-token"));

    SnapCoveTranslateService service(&config);
    QString reason;
    QVERIFY(!service.snapCoveProviderConfigured(&reason));
    QCOMPARE(reason, QStringLiteral("翻译服务地址未配置"));

    QVector<SnapCoveTranslateResult> results;
    connect(&service, &SnapCoveTranslateService::snapCoveFinished, &service,
            [&results](const SnapCoveTranslateResult& result) { results.append(result); });
    SnapCoveTranslateRequest request;
    request.requestId = QStringLiteral("empty-cloud-base-url");
    request.text = QStringLiteral("Hello");
    request.sourceLanguage = QStringLiteral("en");
    request.targetLanguage = QStringLiteral("zh-CN");
    service.snapCoveRequestText(request);
    QCOMPARE(results.size(), 1);
    QVERIFY(!results.constFirst().ok);
    QCOMPARE(results.constFirst().error, QStringLiteral("翻译服务地址未配置"));
}

QTEST_MAIN(TestTranslate)

#include "test_translate.moc"
