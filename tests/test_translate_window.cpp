// @Author      ：幸运锦鲤
// @Time        : 2026-12-20
// @version     : C++
// @Update time : 2026-12-23
// @Description : 翻译窗口测试

#include <snapcove/SnapCoveConfigService.h>
#include <snapcove/SnapCoveLog.h>
#include <snapcove/SnapCoveSettingsDialog.h>
#include <snapcove/SnapCoveTranslateService.h>
#include <snapcove/SnapCoveTranslateTypes.h>
#include <snapcove/SnapCoveTranslateWindow.h>

#include <QApplication>
#include <QClipboard>
#include <QComboBox>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QFrame>
#include <QHash>
#include <QHostAddress>
#include <QImage>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QList>
#include <QPainter>
#include <QPair>
#include <QPlainTextEdit>
#include <QPointer>
#include <QPushButton>
#include <QProgressBar>
#include <QSet>
#include <QSignalSpy>
#include <QSplitter>
#include <QTemporaryDir>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTimer>
#include <QUrl>
#include <QtTest>

#include <algorithm>
#include <functional>
#include <utility>

using namespace snapcove;

namespace
{

SnapCoveConfigItemSchema snapCoveTranslateTestItem(const QString& key, SnapCoveConfigType type,
                                                   const QVariant& defaultValue,
                                                   const QString& page)
{
    SnapCoveConfigItemSchema item;
    item.key = key;
    item.type = type;
    item.defaultValue = defaultValue;
    item.page = page;
    item.labelKey = key;
    return item;
}

SnapCoveConfigItemSchema snapCoveTranslateTestSecret(const QString& key, const QString& page,
                                                     bool useSecretConstraint,
                                                     bool usePasswordWidget)
{
    SnapCoveConfigItemSchema item = snapCoveTranslateTestItem(key, SnapCoveConfigType::String,
                                                              QStringLiteral("fake-default"), page);
    if (useSecretConstraint)
    {
        item.constraints.insert(QStringLiteral("secret"), true);
    }
    if (usePasswordWidget)
    {
        item.widget = QStringLiteral("password");
    }
    return item;
}

bool snapCoveInitializeConfig(SnapCoveConfigService* config, const QTemporaryDir& directory,
                              QString* error)
{
    return config->initialize(QDir(directory.path()).filePath(QStringLiteral("config.json")),
                              QDir(directory.path()).filePath(QStringLiteral("config.backup.json")),
                              error);
}

QVector<SnapCoveConfigItemSchema> snapCoveTranslateWindowSchema()
{
    return {
        snapCoveTranslateTestItem(QString::fromLatin1(translateconfig::Provider),
                                  SnapCoveConfigType::String, QStringLiteral("youdao"),
                                  QStringLiteral("translate")),
        snapCoveTranslateTestItem(QString::fromLatin1(translateconfig::SourceLanguage),
                                  SnapCoveConfigType::String, QStringLiteral("en"),
                                  QStringLiteral("translate")),
        snapCoveTranslateTestItem(QString::fromLatin1(translateconfig::TargetLanguage),
                                  SnapCoveConfigType::String, QStringLiteral("ja"),
                                  QStringLiteral("translate")),
        snapCoveTranslateTestItem(QString::fromLatin1(translateconfig::Scene),
                                  SnapCoveConfigType::String, QStringLiteral("general"),
                                  QStringLiteral("translate")),
        snapCoveTranslateTestItem(QString::fromLatin1(translateconfig::AutoTranslate),
                                  SnapCoveConfigType::Bool, false, QStringLiteral("translate")),
        snapCoveTranslateTestItem(QString::fromLatin1(translateconfig::ScreenshotMode),
                                  SnapCoveConfigType::String, QStringLiteral("layout"),
                                  QStringLiteral("translate")),
        snapCoveTranslateTestItem(QString::fromLatin1(translateconfig::TimeoutSeconds),
                                  SnapCoveConfigType::Int, 60, QStringLiteral("translate")),
        snapCoveTranslateTestItem(QString::fromLatin1(translateconfig::YoudaoBaseUrl),
                                  SnapCoveConfigType::String,
                                  QStringLiteral("https://openapi.youdao.com"),
                                  QStringLiteral("translate")),
        snapCoveTranslateTestItem(QString::fromLatin1(translateconfig::YoudaoAppKey),
                                  SnapCoveConfigType::String, QString(), QStringLiteral("translate")),
        snapCoveTranslateTestItem(QString::fromLatin1(translateconfig::YoudaoAppSecret),
                                  SnapCoveConfigType::String, QString(), QStringLiteral("translate")),
        snapCoveTranslateTestItem(QString::fromLatin1(translateconfig::CloudBaseUrl),
                                  SnapCoveConfigType::String, QString(),
                                  QStringLiteral("translate")),
        snapCoveTranslateTestItem(QString::fromLatin1(translateconfig::CloudProvider),
                                  SnapCoveConfigType::String, QStringLiteral("default"),
                                  QStringLiteral("translate")),
        snapCoveTranslateTestItem(QString::fromLatin1(translateconfig::CloudAccessToken),
                                  SnapCoveConfigType::String, QString(),
                                  QStringLiteral("translate")),
    };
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

QImage snapCoveTestBackground(int width, int height)
{
    QImage image(width, height, QImage::Format_RGB32);
    image.fill(QColor(236, 240, 246));
    QPainter painter(&image);
    painter.fillRect(QRect(18, 22, 120, 42), QColor(205, 221, 238));
    painter.fillRect(QRect(160, 90, 116, 64), QColor(230, 211, 184));
    painter.end();
    return image;
}

class SnapCoveWindowHttpServer final : public QObject
{
  public:
    using Responder = std::function<QByteArray(const QString& path)>;

    SnapCoveWindowHttpServer()
    {
        connect(&server_, &QTcpServer::newConnection, this,
                [this]
                {
                    while (server_.hasPendingConnections())
                    {
                        QTcpSocket* socket = server_.nextPendingConnection();
                        snapCoveSockets_.insert(socket);
                        snapCoveBuffers_.insert(socket, {});
                        connect(socket, &QTcpSocket::readyRead, this,
                                [this, socket] { snapCoveRead(socket); });
                        connect(socket, &QTcpSocket::disconnected, this,
                                [this, socket]
                                {
                                    snapCoveBuffers_.remove(socket);
                                    snapCoveHandled_.remove(socket);
                                    snapCoveSockets_.remove(socket);
                                    socket->deleteLater();
                                });
                    }
                });
        snapCoveListening_ = server_.listen(QHostAddress::LocalHost, 0);
    }

    ~SnapCoveWindowHttpServer() override
    {
        const QSet<QTcpSocket*> sockets = snapCoveSockets_;
        for (QTcpSocket* socket : sockets)
        {
            socket->disconnect(this);
            socket->abort();
        }
        server_.close();
    }

    bool isListening() const
    {
        return snapCoveListening_;
    }

    QUrl url() const
    {
        return QUrl(QStringLiteral("http://127.0.0.1:%1").arg(server_.serverPort()));
    }

    void setResponder(Responder responder)
    {
        snapCoveResponder_ = std::move(responder);
    }

    void setResponseDelayMs(int delayMs)
    {
        snapCoveResponseDelayMs_ = delayMs;
    }

    int requestCount() const
    {
        return snapCoveRequestCount_;
    }

    QByteArray lastBody() const
    {
        return snapCoveLastBody_;
    }

  private:
    void snapCoveRead(QTcpSocket* socket)
    {
        if (!snapCoveBuffers_.contains(socket) || snapCoveHandled_.contains(socket))
        {
            return;
        }
        QByteArray& buffer = snapCoveBuffers_[socket];
        buffer.append(socket->readAll());
        const qsizetype headerEnd = buffer.indexOf("\r\n\r\n");
        if (headerEnd < 0)
        {
            return;
        }
        QList<QByteArray> lines = buffer.left(headerEnd).split('\n');
        if (lines.isEmpty())
        {
            return;
        }
        const QList<QByteArray> requestLine = lines.constFirst().trimmed().split(' ');
        if (requestLine.size() < 2)
        {
            return;
        }
        qsizetype contentLength = 0;
        for (const QByteArray& rawLine : lines)
        {
            const QByteArray line = rawLine.trimmed();
            if (line.toLower().startsWith("content-length:"))
            {
                contentLength = line.mid(line.indexOf(':') + 1).trimmed().toLongLong();
                break;
            }
        }
        if (buffer.size() < headerEnd + 4 + contentLength)
        {
            return;
        }
        const QString path = QUrl(QString::fromLatin1(requestLine.at(1))).path();
        snapCoveLastBody_ = buffer.mid(headerEnd + 4, contentLength);
        QByteArray body;
        if (snapCoveResponder_)
        {
            body = snapCoveResponder_(path);
        }
        else
        {
            body = QByteArrayLiteral("{}");
        }
        snapCoveHandled_.insert(socket);
        ++snapCoveRequestCount_;
        const QByteArray response =
            QByteArrayLiteral("HTTP/1.1 200 OK\r\nContent-Type: application/json\r\n"
                              "Content-Length: ") +
            QByteArray::number(body.size()) +
            QByteArrayLiteral("\r\nConnection: close\r\n\r\n") + body;
        const QPointer<QTcpSocket> guardedSocket(socket);
        const auto send = [guardedSocket, response]()
        {
            if (!guardedSocket)
            {
                return;
            }
            guardedSocket->write(response);
            guardedSocket->flush();
            guardedSocket->disconnectFromHost();
        };
        if (snapCoveResponseDelayMs_ > 0)
        {
            const QPointer<SnapCoveWindowHttpServer> guardedServer(this);
            QTimer::singleShot(snapCoveResponseDelayMs_, this,
                               [guardedServer, send]
                               {
                                   if (guardedServer)
                                   {
                                       send();
                                   }
                               });
        }
        else
        {
            send();
        }
    }

    QTcpServer server_;
    bool snapCoveListening_ = false;
    Responder snapCoveResponder_;
    int snapCoveResponseDelayMs_ = 0;
    int snapCoveRequestCount_ = 0;
    QByteArray snapCoveLastBody_;
    QHash<QTcpSocket*, QByteArray> snapCoveBuffers_;
    QSet<QTcpSocket*> snapCoveSockets_;
    QSet<QTcpSocket*> snapCoveHandled_;
};

} // namespace

class TestTranslateWindow : public QObject
{
    Q_OBJECT

  private slots:
    void textWindowPanesSwapLanguagesAndEmptyInputPrompt();
    void sceneSelectionPersistsAndIsSent();
    void autoDetectedLanguageSwapsToOppositeDirection();
    void setTextResetsStaleResult();
    void textWindowShowsUnconfiguredEngineError();
    void textWindowUsesSharedTranslateProviderSetting();
    void selfHostedProviderUsedByTextAndImageWindows();
    void settingsDialogMasksSecretFieldsAndTogglesVisibility();
    void configExportExcludesSecretsAndReimportPreservesExistingValues();
    void configExportExcludesUnregisteredLegacySecrets();
    void configLoggingRedactsSecrets();
    void configFilesUseOwnerOnlyPermissionsOnPosix();
    void clearWhileBusyRestoresInteractiveState();
    void editingSourceCancelsStaleResult();
    void layoutImageFailureFallsBackToText();
    void imageWindowIsCaptureChromeAndRetakeHidesFirst();
};

void TestTranslateWindow::textWindowPanesSwapLanguagesAndEmptyInputPrompt()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());

    SnapCoveConfigService config;
    QString error;
    QVERIFY2(snapCoveInitializeConfig(&config, directory, &error), qPrintable(error));
    QVERIFY2(config.registerSchema(snapCoveTranslateWindowSchema(), &error), qPrintable(error));

    SnapCoveTranslateService service(&config);
    SnapCoveTranslateWindow window(&service, nullptr, &config, nullptr,
                                   SnapCoveTranslateWindow::Mode::Text);
    window.show();
    QTest::qWait(50);
    QVERIFY(window.isVisible());
    QVERIFY(!window.windowFlags().testFlag(Qt::WindowStaysOnTopHint));
    QVERIFY(window.windowFlags().testFlag(Qt::FramelessWindowHint));
    QVERIFY(window.width() < 900 && window.height() < 600);

    auto* splitter = window.findChild<QSplitter*>(QStringLiteral("translateSplitter"));
    auto* sourceEdit = window.findChild<QPlainTextEdit*>(QStringLiteral("translateSourceEdit"));
    auto* resultEdit = window.findChild<QPlainTextEdit*>(QStringLiteral("translateResultEdit"));
    auto* sourceCombo = window.findChild<QComboBox*>(QStringLiteral("translateSourceLanguage"));
    auto* targetCombo = window.findChild<QComboBox*>(QStringLiteral("translateTargetLanguage"));
    auto* swapButton = window.findChild<QPushButton*>(QStringLiteral("translateSwapButton"));
    auto* retryButton = window.findChild<QPushButton*>(QStringLiteral("translateRetryButton"));
    auto* statusLabel = window.findChild<QLabel*>(QStringLiteral("translateStatus"));
    auto* imageCard = window.findChild<QFrame*>(QStringLiteral("translateImageCard"));
    QVERIFY(splitter);
    QVERIFY(sourceEdit);
    QVERIFY(resultEdit);
    QVERIFY(sourceCombo);
    QVERIFY(targetCombo);
    QVERIFY(swapButton);
    QVERIFY(retryButton);
    QVERIFY(statusLabel);
    QVERIFY(imageCard);

    QCOMPARE(splitter->orientation(), Qt::Horizontal);
    QCOMPARE(splitter->count(), 2);
    QVERIFY(splitter->widget(0)->isAncestorOf(sourceEdit));
    QVERIFY(splitter->widget(1)->isAncestorOf(resultEdit));
    QVERIFY(sourceEdit->isVisible());
    QVERIFY(resultEdit->isVisible());
    QVERIFY(!sourceEdit->isReadOnly());
    QVERIFY(resultEdit->isReadOnly());
    QVERIFY(sourceEdit->mapTo(&window, QPoint(0, 0)).x() <
            resultEdit->mapTo(&window, QPoint(0, 0)).x());
    QVERIFY(!imageCard->isVisible());

    QCOMPARE(sourceCombo->currentData().toString(), QStringLiteral("en"));
    QCOMPARE(targetCombo->currentData().toString(), QStringLiteral("ja"));
    swapButton->click();
    QCoreApplication::processEvents();
    QCOMPARE(sourceCombo->currentData().toString(), QStringLiteral("ja"));
    QCOMPARE(targetCombo->currentData().toString(), QStringLiteral("en"));
    QCOMPARE(config.value(QString::fromLatin1(translateconfig::SourceLanguage)).toString(),
             QStringLiteral("ja"));
    QCOMPARE(config.value(QString::fromLatin1(translateconfig::TargetLanguage)).toString(),
             QStringLiteral("en"));

    sourceEdit->clear();
    retryButton->click();
    QCOMPARE(window.snapCoveStatusText(), QStringLiteral("请输入需要翻译的文本"));
    QCOMPARE(statusLabel->objectName(), QStringLiteral("translateStatusError"));
    QCOMPARE(window.snapCoveTranslatedText(), QString());
    QVERIFY(!window.snapCoveBusy());
}

void TestTranslateWindow::autoDetectedLanguageSwapsToOppositeDirection()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());

    SnapCoveConfigService config;
    QString error;
    QVERIFY2(snapCoveInitializeConfig(&config, directory, &error), qPrintable(error));
    const QVector<SnapCoveConfigItemSchema> schema{
        snapCoveTranslateTestItem(QString::fromLatin1(translateconfig::Provider),
                                  SnapCoveConfigType::String, QStringLiteral("youdao"),
                                  QStringLiteral("translate")),
        snapCoveTranslateTestItem(QString::fromLatin1(translateconfig::SourceLanguage),
                                  SnapCoveConfigType::String, QStringLiteral("auto"),
                                  QStringLiteral("translate")),
        snapCoveTranslateTestItem(QString::fromLatin1(translateconfig::TargetLanguage),
                                  SnapCoveConfigType::String, QStringLiteral("zh-CN"),
                                  QStringLiteral("translate")),
        snapCoveTranslateTestItem(QString::fromLatin1(translateconfig::AutoTranslate),
                                  SnapCoveConfigType::Bool, false, QStringLiteral("translate")),
    };
    QVERIFY2(config.registerSchema(schema, &error), qPrintable(error));

    SnapCoveTranslateService service(&config);
    SnapCoveTranslateWindow window(&service, nullptr, &config, nullptr,
                                   SnapCoveTranslateWindow::Mode::Text);
    window.show();
    QTest::qWait(50);

    auto* sourceCombo = window.findChild<QComboBox*>(QStringLiteral("translateSourceLanguage"));
    auto* targetCombo = window.findChild<QComboBox*>(QStringLiteral("translateTargetLanguage"));
    auto* swapButton = window.findChild<QPushButton*>(QStringLiteral("translateSwapButton"));
    QVERIFY(sourceCombo);
    QVERIFY(targetCombo);
    QVERIFY(swapButton);
    QCOMPARE(sourceCombo->currentData().toString(), QStringLiteral("auto"));
    QCOMPARE(targetCombo->currentData().toString(), QStringLiteral("zh-CN"));

    swapButton->click();
    QCoreApplication::processEvents();
    QCOMPARE(sourceCombo->currentData().toString(), QStringLiteral("zh-CN"));
    QCOMPARE(targetCombo->currentData().toString(), QStringLiteral("en"));
    QVERIFY(sourceCombo->currentData() != targetCombo->currentData());
}

void TestTranslateWindow::setTextResetsStaleResult()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());

    SnapCoveConfigService config;
    QString error;
    QVERIFY2(snapCoveInitializeConfig(&config, directory, &error), qPrintable(error));
    QVERIFY2(config.registerSchema(snapCoveTranslateWindowSchema(), &error), qPrintable(error));

    SnapCoveTranslateService service(&config);
    SnapCoveTranslateWindow window(&service, nullptr, &config, nullptr,
                                   SnapCoveTranslateWindow::Mode::Text);
    window.show();
    QTest::qWait(50);

    auto* sourceEdit = window.findChild<QPlainTextEdit*>(QStringLiteral("translateSourceEdit"));
    auto* resultEdit = window.findChild<QPlainTextEdit*>(QStringLiteral("translateResultEdit"));
    auto* copyButton = window.findChild<QPushButton*>(QStringLiteral("translatePrimaryButton"));
    QVERIFY(sourceEdit);
    QVERIFY(resultEdit);
    QVERIFY(copyButton);

    sourceEdit->setPlainText(QStringLiteral("old source"));
    resultEdit->setPlainText(QStringLiteral("old translation"));
    copyButton->setEnabled(true);

    window.snapCoveSetText(QStringLiteral("new source"), false);
    QCOMPARE(window.snapCoveSourceText(), QStringLiteral("new source"));
    QCOMPARE(window.snapCoveTranslatedText(), QString());
    QVERIFY(!copyButton->isEnabled());
    QVERIFY(!window.snapCoveBusy());
}

void TestTranslateWindow::textWindowShowsUnconfiguredEngineError()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());

    SnapCoveConfigService config;
    QString error;
    QVERIFY2(snapCoveInitializeConfig(&config, directory, &error), qPrintable(error));
    QVERIFY2(config.registerSchema(snapCoveTranslateWindowSchema(), &error), qPrintable(error));

    QVERIFY2(config.setValue(QString::fromLatin1(translateconfig::Provider),
                            QStringLiteral("selfHosted"), &error),
             qPrintable(error));
    SnapCoveTranslateService service(&config);
    SnapCoveTranslateWindow window(&service, nullptr, &config, nullptr,
                                   SnapCoveTranslateWindow::Mode::Text);
    QSignalSpy finishedSpy(&service, &SnapCoveTranslateService::snapCoveFinished);
    window.show();
    QTest::qWait(50);

    auto* sourceEdit = window.findChild<QPlainTextEdit*>(QStringLiteral("translateSourceEdit"));
    auto* resultEdit = window.findChild<QPlainTextEdit*>(QStringLiteral("translateResultEdit"));
    auto* retryButton = window.findChild<QPushButton*>(QStringLiteral("translateRetryButton"));
    auto* providerHint = window.findChild<QLabel*>(QStringLiteral("translateProviderHint"));
    QVERIFY(sourceEdit);
    QVERIFY(resultEdit);
    QVERIFY(retryButton);
    QVERIFY(providerHint);
    QVERIFY(providerHint->isVisible());
    QCOMPARE(providerHint->text(), QStringLiteral("当前翻译引擎尚未配置"));

    sourceEdit->setPlainText(QStringLiteral("temporary source text"));
    retryButton->click();
    QTRY_COMPARE_WITH_TIMEOUT(finishedSpy.size(), 1, 2000);

    const SnapCoveTranslateResult result =
        finishedSpy.constFirst().at(0).value<SnapCoveTranslateResult>();
    QVERIFY(!result.ok);
    QCOMPARE(result.kind, SnapCoveTranslateKind::Text);
    QCOMPARE(result.error, QStringLiteral("自建云端翻译未配置访问令牌或账号密码"));
    QCOMPARE(window.snapCoveStatusText(), result.error);
    QVERIFY(!window.snapCoveBusy());
    QCOMPARE(window.snapCoveTranslatedText(), QString());

    auto* statusLabel = window.findChild<QLabel*>(QStringLiteral("translateStatusError"));
    QVERIFY(statusLabel);
    QCOMPARE(statusLabel->text(), result.error);
}

void TestTranslateWindow::textWindowUsesSharedTranslateProviderSetting()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const QString configPath =
        QDir(directory.path()).filePath(QStringLiteral("config.json"));
    // 模拟升级前的旧配置：旧 textProvider 为 selfHosted，共享 Provider 为 youdao。
    QJsonObject values;
    values.insert(QStringLiteral("snapcove.translate.provider"), QStringLiteral("youdao"));
    values.insert(QStringLiteral("snapcove.translate.textProvider"),
                  QStringLiteral("selfHosted"));
    QJsonObject root;
    root.insert(QStringLiteral("version"), 1);
    root.insert(QStringLiteral("values"), values);
    QFile file(configPath);
    QVERIFY(file.open(QIODevice::WriteOnly));
    file.write(QJsonDocument(root).toJson(QJsonDocument::Compact));
    file.close();

    SnapCoveConfigService config;
    QString error;
    QVERIFY2(config.initialize(
                 configPath, QDir(directory.path()).filePath(QStringLiteral("config.backup.json")),
                 &error),
             qPrintable(error));
    QVERIFY2(config.registerSchema(snapCoveTranslateWindowSchema(), &error), qPrintable(error));

    SnapCoveTranslateService service(&config);
    SnapCoveTranslateWindow textWindow(&service, nullptr, &config, nullptr,
                                       SnapCoveTranslateWindow::Mode::Text);
    auto* textProviderCombo =
        textWindow.findChild<QComboBox*>(QStringLiteral("translateProviderCombo"));
    QVERIFY(textProviderCombo);
    // 忽略旧 textProvider，读取共享的 Provider。
    QCOMPARE(textProviderCombo->currentData().toString(), QStringLiteral("youdao"));
    QVERIFY(textProviderCombo->findData(QStringLiteral("selfHosted")) >= 0);

    textProviderCombo->setCurrentIndex(textProviderCombo->findData(QStringLiteral("baidu")));
    QCoreApplication::processEvents();
    QCOMPARE(config.value(QString::fromLatin1(translateconfig::Provider)).toString(),
             QStringLiteral("baidu"));
    // 旧键只保留原值，不再被文本翻译窗口写入或读取。
    QCOMPARE(config.value(QStringLiteral("snapcove.translate.textProvider")).toString(),
             QStringLiteral("selfHosted"));

    SnapCoveTranslateWindow imageWindow(&service, nullptr, &config, nullptr,
                                        SnapCoveTranslateWindow::Mode::Image);
    auto* imageProviderCombo =
        imageWindow.findChild<QComboBox*>(QStringLiteral("translateProviderCombo"));
    QVERIFY(imageProviderCombo);
    QCOMPARE(imageProviderCombo->currentData().toString(), QStringLiteral("baidu"));
}

void TestTranslateWindow::selfHostedProviderUsedByTextAndImageWindows()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    SnapCoveConfigService config;
    QString error;
    QVERIFY2(snapCoveInitializeConfig(&config, directory, &error), qPrintable(error));
    QVERIFY2(config.registerSchema(snapCoveTranslateWindowSchema(), &error), qPrintable(error));

    SnapCoveWindowHttpServer server;
    QVERIFY(server.isListening());
    server.setResponder(
        [](const QString& path)
        {
            if (path.endsWith(QStringLiteral("/image")))
            {
                return QJsonDocument(
                           snapCoveObject(
                               {{QStringLiteral("code"), 0},
                                {QStringLiteral("data"),
                                 snapCoveObject(
                                     {{QStringLiteral("translatedText"), QStringLiteral("图片译文")},
                                      {QStringLiteral("translateTexts"),
                                       QJsonArray{snapCoveObject(
                                           {{QStringLiteral("sourceText"), QStringLiteral("Hello")},
                                            {QStringLiteral("translatedText"),
                                             QStringLiteral("图片译文")},
                                            {QStringLiteral("pos"),
                                             snapCoveObject({{QStringLiteral("x"), 10},
                                                             {QStringLiteral("y"), 10},
                                                             {QStringLiteral("w"), 80},
                                                             {QStringLiteral("h"), 24}})}})}}})}}))
                    .toJson(QJsonDocument::Compact);
            }
            return QJsonDocument(
                       snapCoveObject(
                           {{QStringLiteral("code"), 0},
                            {QStringLiteral("data"),
                             snapCoveObject({{QStringLiteral("sourceText"),
                                              QStringLiteral("Hello")},
                                             {QStringLiteral("translatedText"),
                                              QStringLiteral("云端译文")},
                                             {QStringLiteral("srcLang"), QStringLiteral("en")},
                                             {QStringLiteral("dstLang"),
                                              QStringLiteral("zh-CN")}})}}))
                .toJson(QJsonDocument::Compact);
        });
    QVERIFY2(config.setValue(QString::fromLatin1(translateconfig::CloudBaseUrl),
                             server.url().toString(), &error),
             qPrintable(error));
    QVERIFY2(config.setValue(QString::fromLatin1(translateconfig::CloudAccessToken),
                             QStringLiteral("fake-cloud-token"), &error),
             qPrintable(error));
    QVERIFY2(config.setValue(QString::fromLatin1(translateconfig::Provider),
                             QStringLiteral("selfHosted"), &error),
             qPrintable(error));
    QVERIFY2(config.setValue(QString::fromLatin1(translateconfig::SourceLanguage),
                             QStringLiteral("en"), &error),
             qPrintable(error));
    QVERIFY2(config.setValue(QString::fromLatin1(translateconfig::TargetLanguage),
                             QStringLiteral("zh-CN"), &error),
             qPrintable(error));

    SnapCoveTranslateService service(&config);
    SnapCoveTranslateWindow textWindow(&service, nullptr, &config, nullptr,
                                       SnapCoveTranslateWindow::Mode::Text);
    auto* textProviderCombo =
        textWindow.findChild<QComboBox*>(QStringLiteral("translateProviderCombo"));
    QVERIFY(textProviderCombo);
    QCOMPARE(textProviderCombo->currentData().toString(), QStringLiteral("selfHosted"));
    textWindow.snapCoveSetText(QStringLiteral("Hello"), false);
    textWindow.snapCoveStartTextTranslation();
    QTRY_COMPARE_WITH_TIMEOUT(textWindow.snapCoveTranslatedText(), QStringLiteral("云端译文"), 3000);
    QVERIFY(!service.snapCoveProviderName().isEmpty());
    QCOMPARE(server.requestCount(), 1);

    SnapCoveTranslateWindow imageWindow(&service, nullptr, &config, nullptr,
                                        SnapCoveTranslateWindow::Mode::Image);
    auto* imageProviderCombo =
        imageWindow.findChild<QComboBox*>(QStringLiteral("translateProviderCombo"));
    QVERIFY(imageProviderCombo);
    QCOMPARE(imageProviderCombo->currentData().toString(), QStringLiteral("selfHosted"));
    imageWindow.snapCoveSetImage(snapCoveTestBackground(320, 200), QStringLiteral("Hello"));
    imageWindow.snapCoveStartImageTranslation();
    QTRY_COMPARE_WITH_TIMEOUT(imageWindow.snapCoveTranslatedText(), QStringLiteral("图片译文"),
                              3000);
    QVERIFY(imageWindow.snapCoveStatusText().contains(QStringLiteral("翻译完成")));
    QCOMPARE(server.requestCount(), 2);
}

void TestTranslateWindow::settingsDialogMasksSecretFieldsAndTogglesVisibility()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());

    SnapCoveConfigService config;
    QString error;
    QVERIFY2(snapCoveInitializeConfig(&config, directory, &error), qPrintable(error));

    QVector<SnapCoveConfigItemSchema> schema{
        snapCoveTranslateTestSecret(QStringLiteral("snapcove.test.secretConstraint"),
                                    QStringLiteral("translate"), true, false),
        snapCoveTranslateTestSecret(QStringLiteral("snapcove.test.secretWidget"),
                                    QStringLiteral("translate"), false, true),
        snapCoveTranslateTestItem(QStringLiteral("snapcove.test.plain"), SnapCoveConfigType::String,
                                  QStringLiteral("plain-value"), QStringLiteral("translate")),
    };
    QVERIFY2(config.registerSchema(schema, &error), qPrintable(error));
    QVERIFY2(config.setValue(QStringLiteral("snapcove.test.secretConstraint"),
                             QStringLiteral("fake-secret-value"), &error),
             qPrintable(error));
    QVERIFY2(config.setValue(QStringLiteral("snapcove.test.secretWidget"),
                             QStringLiteral("fake-widget-secret-value"), &error),
             qPrintable(error));

    SnapCoveSettingsDialog dialog(&config, nullptr, nullptr);
    dialog.show();
    QTest::qWait(50);
    QVERIFY(dialog.isVisible());

    const QList<QLineEdit*> secretEdits =
        dialog.findChildren<QLineEdit*>(QStringLiteral("snapCoveSecretEdit"));
    QCOMPARE(secretEdits.size(), 2);

    QStringList secretValues;
    for (QLineEdit* edit : secretEdits)
    {
        QVERIFY(edit);
        QCOMPARE(edit->echoMode(), QLineEdit::Password);
        QVERIFY(!edit->text().isEmpty());
        secretValues.append(edit->text());

        QWidget* container = edit->parentWidget();
        QVERIFY(container);
        auto* reveal = container->findChild<QPushButton*>();
        QVERIFY(reveal);
        QCOMPARE(reveal->text(), QStringLiteral("显示"));

        reveal->click();
        QCOMPARE(edit->echoMode(), QLineEdit::Normal);
        QCOMPARE(reveal->text(), QStringLiteral("隐藏"));

        reveal->click();
        QCOMPARE(edit->echoMode(), QLineEdit::Password);
        QCOMPARE(reveal->text(), QStringLiteral("显示"));
    }
    std::sort(secretValues.begin(), secretValues.end());
    QCOMPARE(secretValues, (QStringList{QStringLiteral("fake-secret-value"),
                                        QStringLiteral("fake-widget-secret-value")}));
}

void TestTranslateWindow::configExportExcludesSecretsAndReimportPreservesExistingValues()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());

    SnapCoveConfigService config;
    QString error;
    QVERIFY2(snapCoveInitializeConfig(&config, directory, &error), qPrintable(error));
    const QVector<SnapCoveConfigItemSchema> schema{
        snapCoveTranslateTestSecret(QStringLiteral("snapcove.test.secretConstraint"),
                                    QStringLiteral("translate"), true, false),
        snapCoveTranslateTestSecret(QStringLiteral("snapcove.test.secretWidget"),
                                    QStringLiteral("translate"), false, true),
        snapCoveTranslateTestItem(QStringLiteral("snapcove.test.normal"),
                                  SnapCoveConfigType::String, QStringLiteral("default-normal"),
                                  QStringLiteral("translate")),
    };
    QVERIFY2(config.registerSchema(schema, &error), qPrintable(error));

    const QString constraintSecret = QStringLiteral("fake-exported-constraint-secret");
    const QString widgetSecret = QStringLiteral("fake-exported-widget-secret");
    QVERIFY2(
        config.setValue(QStringLiteral("snapcove.test.secretConstraint"), constraintSecret, &error),
        qPrintable(error));
    QVERIFY2(config.setValue(QStringLiteral("snapcove.test.secretWidget"), widgetSecret, &error),
             qPrintable(error));
    QVERIFY2(config.setValue(QStringLiteral("snapcove.test.normal"),
                             QStringLiteral("exported-normal"), &error),
             qPrintable(error));

    const QString exported =
        QDir(directory.path()).filePath(QStringLiteral("translate-config-export.json"));
    QVERIFY2(config.exportTo(exported, &error), qPrintable(error));

    QFile exportedFile(exported);
    QVERIFY(exportedFile.open(QIODevice::ReadOnly));
    const QByteArray exportedBytes = exportedFile.readAll();
    exportedFile.close();
    const QJsonDocument exportedDocument = QJsonDocument::fromJson(exportedBytes);
    QVERIFY(exportedDocument.isObject());
    const QJsonObject exportedValues =
        exportedDocument.object().value(QStringLiteral("values")).toObject();
    QVERIFY(!exportedValues.contains(QStringLiteral("snapcove.test.secretConstraint")));
    QVERIFY(!exportedValues.contains(QStringLiteral("snapcove.test.secretWidget")));
    QCOMPARE(exportedValues.value(QStringLiteral("snapcove.test.normal")).toString(),
             QStringLiteral("exported-normal"));
    QVERIFY(!exportedBytes.contains(constraintSecret.toUtf8()));
    QVERIFY(!exportedBytes.contains(widgetSecret.toUtf8()));

    const QString keptConstraintSecret = QStringLiteral("fake-local-constraint-secret");
    const QString keptWidgetSecret = QStringLiteral("fake-local-widget-secret");
    QVERIFY2(config.setValue(QStringLiteral("snapcove.test.secretConstraint"), keptConstraintSecret,
                             &error),
             qPrintable(error));
    QVERIFY2(
        config.setValue(QStringLiteral("snapcove.test.secretWidget"), keptWidgetSecret, &error),
        qPrintable(error));
    QVERIFY2(config.setValue(QStringLiteral("snapcove.test.normal"), QStringLiteral("local-normal"),
                             &error),
             qPrintable(error));

    QVERIFY2(config.importFrom(exported, &error), qPrintable(error));
    QCOMPARE(config.value(QStringLiteral("snapcove.test.normal")).toString(),
             QStringLiteral("exported-normal"));
    QCOMPARE(config.value(QStringLiteral("snapcove.test.secretConstraint")).toString(),
             keptConstraintSecret);
    QCOMPARE(config.value(QStringLiteral("snapcove.test.secretWidget")).toString(),
             keptWidgetSecret);
}

void TestTranslateWindow::configExportExcludesUnregisteredLegacySecrets()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const QString configPath = QDir(directory.path()).filePath(QStringLiteral("config.json"));
    QFile initialFile(configPath);
    QVERIFY(initialFile.open(QIODevice::WriteOnly));
    initialFile.write(QJsonDocument(snapCoveObject(
                                       {{QStringLiteral("version"), 1},
                                        {QStringLiteral("values"),
                                         snapCoveObject(
                                             {{QStringLiteral("snapcove.legacy.secret"),
                                               QStringLiteral("legacy-secret-value")},
                                              {QStringLiteral("snapcove.test.normal"),
                                               QStringLiteral("loaded-normal")}})}}))
                          .toJson(QJsonDocument::Compact));
    initialFile.close();

    SnapCoveConfigService config;
    QString error;
    QVERIFY2(snapCoveInitializeConfig(&config, directory, &error), qPrintable(error));
    QVERIFY2(config.registerSchema(
                 {snapCoveTranslateTestItem(QStringLiteral("snapcove.test.normal"),
                                            SnapCoveConfigType::String,
                                            QStringLiteral("default-normal"),
                                            QStringLiteral("translate"))},
                 &error),
             qPrintable(error));
    const QString exported =
        QDir(directory.path()).filePath(QStringLiteral("legacy-export.json"));
    QVERIFY2(config.exportTo(exported, &error), qPrintable(error));
    QFile exportedFile(exported);
    QVERIFY(exportedFile.open(QIODevice::ReadOnly));
    const QByteArray exportedBytes = exportedFile.readAll();
    QVERIFY(!exportedBytes.contains("legacy-secret-value"));
    const QJsonObject values =
        QJsonDocument::fromJson(exportedBytes).object().value(QStringLiteral("values")).toObject();
    QVERIFY(!values.contains(QStringLiteral("snapcove.legacy.secret")));
    QCOMPARE(values.value(QStringLiteral("snapcove.test.normal")).toString(),
             QStringLiteral("loaded-normal"));
}

void TestTranslateWindow::configLoggingRedactsSecrets()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    SnapCoveConfigService config;
    QString error;
    QVERIFY2(snapCoveInitializeConfig(&config, directory, &error), qPrintable(error));
    QVERIFY2(config.registerSchema(
                 {snapCoveTranslateTestSecret(QStringLiteral("snapcove.test.logSecret"),
                                              QStringLiteral("translate"), true, false)},
                 &error),
             qPrintable(error));
    QString logError;
    QVERIFY2(SnapCoveLog::initialize(directory.filePath(QStringLiteral("logs")),
                                     SnapCoveLogLevel::Debug, &logError),
             qPrintable(logError));
    const QString secret = QStringLiteral("fake-log-secret-value");
    const bool setOk =
        config.setValue(QStringLiteral("snapcove.test.logSecret"), secret, &error);
    const QString logPath = SnapCoveLog::logFilePath();
    SnapCoveLog::shutdown();
    QVERIFY2(setOk, qPrintable(error));

    QFile logFile(logPath);
    QVERIFY(logFile.open(QIODevice::ReadOnly));
    const QString logText = QString::fromUtf8(logFile.readAll());
    QVERIFY(!logText.contains(secret));
    QVERIFY(logText.contains(QStringLiteral("<redacted>")));
}

void TestTranslateWindow::configFilesUseOwnerOnlyPermissionsOnPosix()
{
#if defined(Q_OS_WIN)
    QSKIP("Windows uses ACLs rather than POSIX mode bits");
#else
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    SnapCoveConfigService config;
    QString error;
    QVERIFY2(snapCoveInitializeConfig(&config, directory, &error), qPrintable(error));
    QVERIFY2(config.registerSchema(
                 {snapCoveTranslateTestSecret(QStringLiteral("snapcove.test.fileSecret"),
                                              QStringLiteral("translate"), true, false)},
                 &error),
             qPrintable(error));
    QVERIFY2(config.setValue(QStringLiteral("snapcove.test.fileSecret"),
                             QStringLiteral("fake-file-secret"), &error),
             qPrintable(error));
    QVERIFY2(config.flush(&error), qPrintable(error));

    const QFileDevice::Permissions ownerOnly =
        QFileDevice::ReadOwner | QFileDevice::WriteOwner;
    const QFileInfo configInfo(
        QDir(directory.path()).filePath(QStringLiteral("config.json")));
    const QFileInfo backupInfo(
        QDir(directory.path()).filePath(QStringLiteral("config.backup.json")));
    QVERIFY(configInfo.exists());
    QVERIFY(backupInfo.exists());
    QCOMPARE(configInfo.permissions() & ownerOnly, ownerOnly);
    QCOMPARE(backupInfo.permissions() & ownerOnly, ownerOnly);
    QCOMPARE(configInfo.permissions() &
                 (QFileDevice::ReadGroup | QFileDevice::WriteGroup |
                  QFileDevice::ReadOther | QFileDevice::WriteOther),
             QFileDevice::Permissions());
    QCOMPARE(backupInfo.permissions() &
                 (QFileDevice::ReadGroup | QFileDevice::WriteGroup |
                  QFileDevice::ReadOther | QFileDevice::WriteOther),
             QFileDevice::Permissions());
#endif
}

void TestTranslateWindow::clearWhileBusyRestoresInteractiveState()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    SnapCoveConfigService config;
    QString error;
    QVERIFY2(snapCoveInitializeConfig(&config, directory, &error), qPrintable(error));
    QVERIFY2(config.registerSchema(snapCoveTranslateWindowSchema(), &error), qPrintable(error));
    QVERIFY2(config.setValue(QString::fromLatin1(translateconfig::Provider),
                            QStringLiteral("youdao"), &error),
             qPrintable(error));

    QTcpServer server;
    QVERIFY(server.listen(QHostAddress::LocalHost, 0));
    QVERIFY2(config.setValue(
                 QString::fromLatin1(translateconfig::YoudaoBaseUrl),
                 QStringLiteral("http://127.0.0.1:%1").arg(server.serverPort()), &error),
             qPrintable(error));
    QVERIFY2(config.setValue(QString::fromLatin1(translateconfig::YoudaoAppKey),
                             QStringLiteral("fake-app-key"), &error),
             qPrintable(error));
    QVERIFY2(config.setValue(QString::fromLatin1(translateconfig::YoudaoAppSecret),
                             QStringLiteral("fake-app-secret"), &error),
             qPrintable(error));

    SnapCoveTranslateService service(&config);
    SnapCoveTranslateWindow window(&service, nullptr, &config, nullptr,
                                   SnapCoveTranslateWindow::Mode::Text);
    window.show();
    QTest::qWait(30);
    auto* sourceEdit = window.findChild<QPlainTextEdit*>(QStringLiteral("translateSourceEdit"));
    auto* resultEdit = window.findChild<QPlainTextEdit*>(QStringLiteral("translateResultEdit"));
    auto* retryButton = window.findChild<QPushButton*>(QStringLiteral("translateRetryButton"));
    auto* clearButton = window.findChild<QPushButton*>(QStringLiteral("translateClearButton"));
    auto* copyButton = window.findChild<QPushButton*>(QStringLiteral("translatePrimaryButton"));
    auto* providerCombo =
        window.findChild<QComboBox*>(QStringLiteral("translateProviderCombo"));
    auto* sourceCombo =
        window.findChild<QComboBox*>(QStringLiteral("translateSourceLanguage"));
    auto* targetCombo =
        window.findChild<QComboBox*>(QStringLiteral("translateTargetLanguage"));
    auto* swapButton = window.findChild<QPushButton*>(QStringLiteral("translateSwapButton"));
    auto* progress = window.findChild<QProgressBar*>(QStringLiteral("translateProgress"));
    QVERIFY(sourceEdit);
    QVERIFY(resultEdit);
    QVERIFY(retryButton);
    QVERIFY(clearButton);
    QVERIFY(copyButton);
    QVERIFY(providerCombo);
    QVERIFY(sourceCombo);
    QVERIFY(targetCombo);
    QVERIFY(swapButton);
    QVERIFY(progress);

    window.snapCoveSetText(QStringLiteral("Hello"), false);
    retryButton->click();
    QVERIFY(window.snapCoveBusy());
    QVERIFY(progress->isVisible());
    QVERIFY(!providerCombo->isEnabled());

    clearButton->click();
    QCoreApplication::processEvents();
    QVERIFY(!window.snapCoveBusy());
    QVERIFY(!progress->isVisible());
    QVERIFY(providerCombo->isEnabled());
    QVERIFY(sourceCombo->isEnabled());
    QVERIFY(targetCombo->isEnabled());
    QVERIFY(swapButton->isEnabled());
    QVERIFY(retryButton->isEnabled());
    QVERIFY(window.snapCoveSourceText().isEmpty());
    QVERIFY(window.snapCoveTranslatedText().isEmpty());
    QVERIFY(!copyButton->isEnabled());
}

void TestTranslateWindow::editingSourceCancelsStaleResult()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    SnapCoveConfigService config;
    QString error;
    QVERIFY2(snapCoveInitializeConfig(&config, directory, &error), qPrintable(error));
    QVERIFY2(config.registerSchema(snapCoveTranslateWindowSchema(), &error), qPrintable(error));
    QVERIFY2(config.setValue(QString::fromLatin1(translateconfig::Provider),
                            QStringLiteral("youdao"), &error),
             qPrintable(error));

    SnapCoveWindowHttpServer server;
    QVERIFY(server.isListening());
    server.setResponseDelayMs(350);
    server.setResponder(
        [](const QString&)
        {
            return QJsonDocument(
                       snapCoveObject({{QStringLiteral("errorCode"), QStringLiteral("0")},
                                       {QStringLiteral("query"), QStringLiteral("old source")},
                                       {QStringLiteral("l"), QStringLiteral("en")},
                                       {QStringLiteral("translation"),
                                        QJsonArray{QStringLiteral("旧译文")}}}))
                .toJson(QJsonDocument::Compact);
        });
    QVERIFY2(config.setValue(QString::fromLatin1(translateconfig::YoudaoBaseUrl),
                             server.url().toString(), &error),
             qPrintable(error));
    QVERIFY2(config.setValue(QString::fromLatin1(translateconfig::YoudaoAppKey),
                             QStringLiteral("fake-app-key"), &error),
             qPrintable(error));
    QVERIFY2(config.setValue(QString::fromLatin1(translateconfig::YoudaoAppSecret),
                             QStringLiteral("fake-app-secret"), &error),
             qPrintable(error));

    SnapCoveTranslateService service(&config);
    SnapCoveTranslateWindow window(&service, nullptr, &config, nullptr,
                                   SnapCoveTranslateWindow::Mode::Text);
    window.show();
    QTest::qWait(30);
    auto* sourceEdit = window.findChild<QPlainTextEdit*>(QStringLiteral("translateSourceEdit"));
    auto* retryButton = window.findChild<QPushButton*>(QStringLiteral("translateRetryButton"));
    QVERIFY(sourceEdit);
    QVERIFY(retryButton);

    window.snapCoveSetText(QStringLiteral("old source"), false);
    retryButton->click();
    QTRY_COMPARE_WITH_TIMEOUT(server.requestCount(), 1, 2000);
    QVERIFY(window.snapCoveBusy());

    sourceEdit->setPlainText(QStringLiteral("new source"));
    QVERIFY(!window.snapCoveBusy());
    QVERIFY(window.snapCoveTranslatedText().isEmpty());
    QTest::qWait(500);
    QCOMPARE(window.snapCoveSourceText(), QStringLiteral("new source"));
    QVERIFY(window.snapCoveTranslatedText().isEmpty());
    QVERIFY(window.snapCoveStatusText().isEmpty());
}

void TestTranslateWindow::layoutImageFailureFallsBackToText()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    SnapCoveConfigService config;
    QString error;
    QVERIFY2(snapCoveInitializeConfig(&config, directory, &error), qPrintable(error));
    QVERIFY2(config.registerSchema(snapCoveTranslateWindowSchema(), &error), qPrintable(error));

    SnapCoveWindowHttpServer server;
    QVERIFY(server.isListening());
    server.setResponder(
        [](const QString& path)
        {
            if (path == QStringLiteral("/ocrtransapi/v2"))
            {
                return QJsonDocument(
                           snapCoveObject({{QStringLiteral("errorCode"), QStringLiteral("303")},
                                           {QStringLiteral("errorMsg"),
                                            QStringLiteral("image failed")}}))
                    .toJson(QJsonDocument::Compact);
            }
            return QJsonDocument(
                       snapCoveObject({{QStringLiteral("errorCode"), QStringLiteral("0")},
                                       {QStringLiteral("query"), QStringLiteral("Hello")},
                                       {QStringLiteral("l"), QStringLiteral("en")},
                                       {QStringLiteral("translation"),
                                        QJsonArray{QStringLiteral("你好")}}}))
                .toJson(QJsonDocument::Compact);
        });
    QVERIFY2(config.setValue(QString::fromLatin1(translateconfig::YoudaoBaseUrl),
                             server.url().toString(), &error),
             qPrintable(error));
    QVERIFY2(config.setValue(QString::fromLatin1(translateconfig::YoudaoAppKey),
                             QStringLiteral("fake-app-key"), &error),
             qPrintable(error));
    QVERIFY2(config.setValue(QString::fromLatin1(translateconfig::YoudaoAppSecret),
                             QStringLiteral("fake-app-secret"), &error),
             qPrintable(error));
    QVERIFY2(config.setValue(QString::fromLatin1(translateconfig::SourceLanguage),
                             QStringLiteral("en"), &error),
             qPrintable(error));
    QVERIFY2(config.setValue(QString::fromLatin1(translateconfig::TargetLanguage),
                             QStringLiteral("zh-CN"), &error),
             qPrintable(error));

    SnapCoveTranslateService service(&config);
    SnapCoveTranslateWindow window(&service, nullptr, &config, nullptr,
                                   SnapCoveTranslateWindow::Mode::Image);
    window.show();
    window.snapCoveSetImage(snapCoveTestBackground(320, 200), QStringLiteral("Hello"));
    window.snapCoveStartImageTranslation();
    QTRY_COMPARE_WITH_TIMEOUT(window.snapCoveTranslatedText(), QStringLiteral("你好"), 3000);
    QCOMPARE(server.requestCount(), 2);
    QVERIFY(window.snapCoveStatusText().contains(QStringLiteral("翻译完成")));
    auto* copyButton = window.findChild<QPushButton*>(QStringLiteral("translatePrimaryButton"));
    QVERIFY(copyButton);
    QVERIFY(copyButton->isEnabled());
    copyButton->click();
    QCOMPARE(QApplication::clipboard()->text(), QStringLiteral("你好"));
}

void TestTranslateWindow::imageWindowIsCaptureChromeAndRetakeHidesFirst()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    SnapCoveConfigService config;
    QString error;
    QVERIFY2(snapCoveInitializeConfig(&config, directory, &error), qPrintable(error));
    QVERIFY2(config.registerSchema(snapCoveTranslateWindowSchema(), &error), qPrintable(error));

    SnapCoveTranslateService service(&config);
    QPointer<SnapCoveTranslateWindow> window =
        new SnapCoveTranslateWindow(&service, nullptr, &config, nullptr,
                                    SnapCoveTranslateWindow::Mode::Image);
    window->snapCoveSetImage(snapCoveTestBackground(160, 80), QStringLiteral("Hello"));
    window->show();
    QTest::qWait(20);
    QVERIFY(window->property("snapCoveCaptureChrome").toBool());
    QVERIFY(window->windowFlags().testFlag(Qt::WindowStaysOnTopHint));
    auto* retakeButton = window->findChild<QPushButton*>(QStringLiteral("translateRetakeButton"));
    QVERIFY(retakeButton);

    bool visibleDuringCallback = true;
    bool callbackCalled = false;
    window->snapCoveSetRetakeCallback(
        [&]()
        {
            callbackCalled = true;
            visibleDuringCallback = window && window->isVisible();
            return false;
        });
    retakeButton->click();
    QCoreApplication::processEvents();
    QVERIFY(callbackCalled);
    QVERIFY(!visibleDuringCallback);
    QVERIFY(window && window->isVisible());

    bool callbackVisible = true;
    window->snapCoveSetRetakeCallback(
        [&]()
        {
            callbackVisible = window && window->isVisible();
            return true;
        });
    retakeButton->click();
    QCoreApplication::processEvents();
    QVERIFY(!callbackVisible);
    QVERIFY(!window);
}

void TestTranslateWindow::sceneSelectionPersistsAndIsSent()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    SnapCoveConfigService config;
    QString error;
    QVERIFY2(snapCoveInitializeConfig(&config, directory, &error), qPrintable(error));
    QVERIFY2(config.registerSchema(snapCoveTranslateWindowSchema(), &error), qPrintable(error));

    SnapCoveWindowHttpServer server;
    QVERIFY(server.isListening());
    server.setResponder(
        [](const QString&)
        {
            return QJsonDocument(
                       snapCoveObject({{QStringLiteral("errorCode"), QStringLiteral("0")},
                                       {QStringLiteral("query"), QStringLiteral("Hello")},
                                       {QStringLiteral("l"), QStringLiteral("en")},
                                       {QStringLiteral("translation"),
                                        QJsonArray{QStringLiteral("你好")}}}))
                .toJson(QJsonDocument::Compact);
        });
    QVERIFY2(config.setValue(QString::fromLatin1(translateconfig::YoudaoBaseUrl),
                             server.url().toString(), &error),
             qPrintable(error));
    QVERIFY2(config.setValue(QString::fromLatin1(translateconfig::YoudaoAppKey),
                             QStringLiteral("fake-app-key"), &error),
             qPrintable(error));
    QVERIFY2(config.setValue(QString::fromLatin1(translateconfig::YoudaoAppSecret),
                             QStringLiteral("fake-app-secret"), &error),
             qPrintable(error));
    QVERIFY2(config.setValue(QString::fromLatin1(translateconfig::Provider),
                             QStringLiteral("youdao"), &error),
             qPrintable(error));
    QVERIFY2(config.setValue(QString::fromLatin1(translateconfig::SourceLanguage),
                             QStringLiteral("en"), &error),
             qPrintable(error));
    QVERIFY2(config.setValue(QString::fromLatin1(translateconfig::TargetLanguage),
                             QStringLiteral("zh-CN"), &error),
             qPrintable(error));

    SnapCoveTranslateService service(&config);
    {
        SnapCoveTranslateWindow window(&service, nullptr, &config, nullptr,
                                       SnapCoveTranslateWindow::Mode::Text);
        auto* sceneCombo =
            window.findChild<QComboBox*>(QStringLiteral("translateSceneCombo"));
        QVERIFY(sceneCombo);
        QCOMPARE(sceneCombo->count(), 5);
        QCOMPARE(sceneCombo->currentData().toString(), QStringLiteral("general"));
        QCOMPARE(sceneCombo->findData(QStringLiteral("web")) >= 0, true);
        QCOMPARE(sceneCombo->findData(QStringLiteral("document")) >= 0, true);
        QCOMPARE(sceneCombo->findData(QStringLiteral("code")) >= 0, true);
        QCOMPARE(sceneCombo->findData(QStringLiteral("medical")) >= 0, true);

        sceneCombo->setCurrentIndex(sceneCombo->findData(QStringLiteral("medical")));
        QCoreApplication::processEvents();
        QCOMPARE(config.value(QString::fromLatin1(translateconfig::Scene)).toString(),
                 QStringLiteral("medical"));

        window.snapCoveSetText(QStringLiteral("Hello"), false);
        window.snapCoveStartTextTranslation();
        QTRY_COMPARE_WITH_TIMEOUT(window.snapCoveTranslatedText(), QStringLiteral("你好"), 3000);
        QVERIFY(server.lastBody().contains("scene=medical"));
    }

    SnapCoveTranslateWindow reopened(&service, nullptr, &config, nullptr,
                                     SnapCoveTranslateWindow::Mode::Text);
    auto* reopenedCombo =
        reopened.findChild<QComboBox*>(QStringLiteral("translateSceneCombo"));
    QVERIFY(reopenedCombo);
    QCOMPARE(reopenedCombo->currentData().toString(), QStringLiteral("medical"));
}

QTEST_MAIN(TestTranslateWindow)

#include "test_translate_window.moc"
