// @Author      ：幸运锦鲤
// @Time        : 2026-11-12
// @version     : C++
// @Update time : 2026-12-23
// @Description : 设置对话框测试

#include <snapcove/SnapCoveClipboardService.h>
#include <snapcove/SnapCoveConfigService.h>
#include <snapcove/SnapCoveSettingsDialog.h>
#include <snapcove/SnapCoveTranslateTypes.h>

#include <QDir>
#include <QHostAddress>
#include <QImage>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPainter>
#include <QPushButton>
#include <QSlider>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTemporaryDir>
#include <QUrl>
#include <QtTest>

using namespace snapcove;

namespace
{

SnapCoveConfigItemSchema snapCoveTextItem(const QString& key, const QString& page,
                                          const QString& label, const QString& defaultValue)
{
    SnapCoveConfigItemSchema item;
    item.key = key;
    item.type = SnapCoveConfigType::String;
    item.defaultValue = defaultValue;
    item.page = page;
    item.labelKey = label;
    return item;
}

class SnapCoveStubHttpServer final : public QObject
{
  public:
    explicit SnapCoveStubHttpServer(QObject* parent = nullptr) : QObject(parent)
    {
        snapCoveServer_.listen(QHostAddress::LocalHost, 0);
        connect(&snapCoveServer_, &QTcpServer::newConnection, this,
                [this]
                {
                    while (QTcpSocket* socket = snapCoveServer_.nextPendingConnection())
                    {
                        auto* buffer = new QByteArray();
                        connect(socket, &QTcpSocket::readyRead, this,
                                [this, socket, buffer]
                                {
                                    buffer->append(socket->readAll());
                                    const int headerEnd = buffer->indexOf("\r\n\r\n");
                                    if (headerEnd < 0)
                                    {
                                        return;
                                    }
                                    int contentLength = 0;
                                    for (const QByteArray& line :
                                         buffer->left(headerEnd).split('\n'))
                                    {
                                        const QByteArray trimmed = line.trimmed();
                                        if (trimmed.toLower().startsWith("content-length:"))
                                        {
                                            contentLength =
                                                trimmed.mid(trimmed.indexOf(':') + 1).trimmed().toInt();
                                        }
                                    }
                                    if (buffer->size() < headerEnd + 4 + contentLength)
                                    {
                                        return;
                                    }
                                    ++snapCoveRequestCount_;
                                    QByteArray response = "HTTP/1.1 " +
                                                          QByteArray::number(snapCoveStatus_) +
                                                          " Response\r\n";
                                    response += "Content-Type: application/json\r\n";
                                    response +=
                                        "Content-Length: " +
                                        QByteArray::number(snapCoveBody_.size()) + "\r\n";
                                    response += "Connection: close\r\n\r\n";
                                    response += snapCoveBody_;
                                    socket->write(response);
                                    socket->disconnectFromHost();
                                });
                        connect(socket, &QTcpSocket::disconnected, socket,
                                &QTcpSocket::deleteLater);
                        connect(socket, &QTcpSocket::disconnected, this,
                                [buffer] { delete buffer; });
                    }
                });
    }

    QUrl url() const
    {
        return QUrl(QStringLiteral("http://127.0.0.1:%1").arg(snapCoveServer_.serverPort()));
    }

    void snapCoveSetResponse(const QByteArray& body, int status = 200)
    {
        snapCoveBody_ = body;
        snapCoveStatus_ = status;
    }

    int snapCoveRequestCount() const
    {
        return snapCoveRequestCount_;
    }

  private:
    QTcpServer snapCoveServer_;
    QByteArray snapCoveBody_ = QByteArrayLiteral("{}");
    int snapCoveStatus_ = 200;
    int snapCoveRequestCount_ = 0;
};

bool snapCoveAnyVisibleLabel(QWidget* root, const QString& text)
{
    for (QLabel* label : root->findChildren<QLabel*>())
    {
        if (label->text() == text && label->isVisibleTo(root))
        {
            return true;
        }
    }
    return false;
}

}

class TestSettingsDialog : public QObject
{
    Q_OBJECT

  private slots:
    void searchFiltersRowsAndPages();
    void aboutPageAlwaysAvailable();
    void clipboardPagesAreSeparatedFromScreenshotPages();
    void clipboardStatsPageShowsData();
    void sliderThumbKeepsEdgePadding();
    void settingRowsDoNotShowHoverTooltips();
    void translationGroupsOfferTestButton();
    void translationTestButtonReportsFailure();
};

void TestSettingsDialog::searchFiltersRowsAndPages()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());

    SnapCoveConfigService config;
    QString error;
    QVERIFY2(config.initialize(
                 QDir(directory.path()).filePath(QStringLiteral("config.json")),
                 QDir(directory.path()).filePath(QStringLiteral("config.backup.json")), &error),
             qPrintable(error));

    QVector<SnapCoveConfigItemSchema> schema{
        snapCoveTextItem(QStringLiteral("snapcove.test.alpha"), QStringLiteral("general"),
                         QStringLiteral("Alpha label"), QStringLiteral("a")),
        snapCoveTextItem(QStringLiteral("snapcove.test.beta"), QStringLiteral("screenshot"),
                         QStringLiteral("Beta label"), QStringLiteral("b")),
    };
    SnapCoveConfigItemSchema hidden =
        snapCoveTextItem(QStringLiteral("snapcove.test.hidden"), QStringLiteral("general"),
                         QStringLiteral("Hidden label"), QStringLiteral("h"));
    hidden.widget = QStringLiteral("hidden");
    schema.append(hidden);
    QVERIFY2(config.registerSchema(schema, &error), qPrintable(error));

    SnapCoveSettingsDialog dialog(&config, nullptr, nullptr);
    dialog.show();
    QTest::qWait(50);
    QVERIFY(dialog.isVisible());

    auto* search = dialog.findChild<QLineEdit*>(QStringLiteral("settingsSearch"));
    auto* pages = dialog.findChild<QListWidget*>(QStringLiteral("settingsPages"));
    QVERIFY(search);
    QVERIFY(pages);
    QCOMPARE(pages->count(), 3);
    QCOMPARE(pages->item(0)->text(), QStringLiteral("general"));
    QCOMPARE(pages->item(1)->text(), QStringLiteral("screenshot"));
    QCOMPARE(pages->item(2)->text(), QStringLiteral("关于"));
    QVERIFY(!snapCoveAnyVisibleLabel(&dialog, QStringLiteral("Hidden label")));

    search->setText(QStringLiteral("Beta"));
    QCoreApplication::processEvents();
    QVERIFY(pages->item(0)->isHidden());
    QVERIFY(!pages->item(1)->isHidden());
    QCOMPARE(pages->currentRow(), 1);
    QVERIFY(snapCoveAnyVisibleLabel(&dialog, QStringLiteral("Beta label")));
    QVERIFY(!snapCoveAnyVisibleLabel(&dialog, QStringLiteral("Alpha label")));

    search->setText(QStringLiteral("Alpha"));
    QCoreApplication::processEvents();
    QVERIFY(!pages->item(0)->isHidden());
    QVERIFY(pages->item(1)->isHidden());
    QCOMPARE(pages->currentRow(), 0);
    QVERIFY(snapCoveAnyVisibleLabel(&dialog, QStringLiteral("Alpha label")));

    search->setText(QStringLiteral("no-such-setting"));
    QCoreApplication::processEvents();
    QVERIFY(pages->item(0)->isHidden());
    QVERIFY(pages->item(1)->isHidden());

    search->clear();
    QCoreApplication::processEvents();
    QVERIFY(!pages->item(0)->isHidden());
    QVERIFY(!pages->item(1)->isHidden());
}

void TestSettingsDialog::aboutPageAlwaysAvailable()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());

    SnapCoveConfigService config;
    QString error;
    QVERIFY2(config.initialize(
                 QDir(directory.path()).filePath(QStringLiteral("config.json")),
                 QDir(directory.path()).filePath(QStringLiteral("config.backup.json")), &error),
             qPrintable(error));

    SnapCoveSettingsDialog dialog(&config, nullptr, nullptr);
    dialog.show();
    QTest::qWait(50);
    QVERIFY(dialog.isVisible());

    auto* search = dialog.findChild<QLineEdit*>(QStringLiteral("settingsSearch"));
    auto* pages = dialog.findChild<QListWidget*>(QStringLiteral("settingsPages"));
    QVERIFY(search);
    QVERIFY(pages);

    search->setText(QStringLiteral("关于"));
    QCoreApplication::processEvents();
    const int aboutRow = pages->count() - 1;
    QCOMPARE(pages->currentRow(), aboutRow);
    QVERIFY(!pages->item(aboutRow)->isHidden());
}

void TestSettingsDialog::clipboardPagesAreSeparatedFromScreenshotPages()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());

    SnapCoveConfigService config;
    QString error;
    QVERIFY2(config.initialize(
                 QDir(directory.path()).filePath(QStringLiteral("config.json")),
                 QDir(directory.path()).filePath(QStringLiteral("config.backup.json")), &error),
             qPrintable(error));

    QVector<SnapCoveConfigItemSchema> schema{
        snapCoveTextItem(QStringLiteral("snapcove.test.general"), QStringLiteral("general"),
                         QStringLiteral("General"), QStringLiteral("g")),
        snapCoveTextItem(QStringLiteral("snapcove.test.screenshot"), QStringLiteral("screenshot"),
                         QStringLiteral("Screenshot"), QStringLiteral("s")),
        snapCoveTextItem(QStringLiteral("snapcove.test.clipboard"), QStringLiteral("clipboard"),
                         QStringLiteral("Clipboard"), QStringLiteral("c")),
        snapCoveTextItem(QStringLiteral("snapcove.test.clipboardTypes"),
                         QStringLiteral("clipboardTypes"), QStringLiteral("Clipboard types"),
                         QStringLiteral("t")),
    };
    QVERIFY2(config.registerSchema(schema, &error), qPrintable(error));

    SnapCoveSettingsDialog dialog(&config, nullptr, nullptr);
    dialog.show();
    QTest::qWait(50);
    auto* pages = dialog.findChild<QListWidget*>(QStringLiteral("settingsPages"));
    QVERIFY(pages);

    int separatorRow = -1;
    int clipboardRow = -1;
    for (int row = 0; row < pages->count(); ++row)
    {
        QListWidgetItem* item = pages->item(row);
        QVERIFY(item);
        if (item->data(Qt::UserRole).toInt() < 0)
        {
            separatorRow = row;
        }
        if (item->text() == QStringLiteral("clipboard"))
        {
            clipboardRow = row;
        }
    }
    QVERIFY(separatorRow >= 0);
    QVERIFY(clipboardRow > separatorRow);
    QCOMPARE(separatorRow, 2);
    QCOMPARE(clipboardRow, 3);
}

void TestSettingsDialog::clipboardStatsPageShowsData()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());

    SnapCoveConfigService config;
    QString error;
    QVERIFY2(config.initialize(
                 QDir(directory.path()).filePath(QStringLiteral("config.json")),
                 QDir(directory.path()).filePath(QStringLiteral("config.backup.json")), &error),
             qPrintable(error));

    SnapCoveClipboardService clipboard(nullptr, nullptr);
    QVERIFY2(clipboard.initialize(directory.path(), &error), qPrintable(error));
    clipboard.setMonitoringPaused(true);
    QVERIFY(clipboard.createTextClip(QStringLiteral("stats clip"), QString(), &error) > 0);

    SnapCoveSettingsDialog dialog(&config, nullptr, nullptr, &clipboard);
    dialog.show();
    QTest::qWait(50);

    auto* page = dialog.findChild<QWidget*>(QStringLiteral("clipboardStatsPage"));
    auto* overallCopies = dialog.findChild<QLabel*>(QStringLiteral("clipboardStatsOverallCopies"));
    auto* sessionCopies = dialog.findChild<QLabel*>(QStringLiteral("clipboardStatsSessionCopies"));
    auto* savedItems = dialog.findChild<QLabel*>(QStringLiteral("clipboardStatsSavedItems"));
    auto* lastLaunch = dialog.findChild<QLabel*>(QStringLiteral("clipboardStatsLastLaunch"));
    QVERIFY(page);
    QVERIFY(overallCopies);
    QVERIFY(sessionCopies);
    QVERIFY(savedItems);
    QVERIFY(lastLaunch);
    QCOMPARE(overallCopies->text().toLongLong(), 1);
    QCOMPARE(sessionCopies->text().toLongLong(), 1);
    QCOMPARE(savedItems->text().toLongLong(), 1);
    QVERIFY(!lastLaunch->text().isEmpty());
    QVERIFY(lastLaunch->text() != QStringLiteral("—"));

    clipboard.shutdown();
}

void TestSettingsDialog::sliderThumbKeepsEdgePadding()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());

    SnapCoveConfigService config;
    QString error;
    QVERIFY2(config.initialize(
                 QDir(directory.path()).filePath(QStringLiteral("config.json")),
                 QDir(directory.path()).filePath(QStringLiteral("config.backup.json")), &error),
             qPrintable(error));

    QVector<SnapCoveConfigItemSchema> schema{
        snapCoveConfigIntItem(QStringLiteral("snapcove.test.slider"), QStringLiteral("general"),
                              QString(), QStringLiteral("Slider"), 0, 0, 100)};
    QVERIFY2(config.registerSchema(schema, &error), qPrintable(error));

    SnapCoveSettingsDialog dialog(&config, nullptr, nullptr);
    dialog.show();
    QTest::qWait(50);

    auto* slider = dialog.findChild<QSlider*>();
    QVERIFY(slider);
    QVERIFY(slider->width() > 32);
    QVERIFY(slider->height() > 0);

    const auto edgesAreClear = [slider](int value)
    {
        slider->setValue(value);
        QImage image(slider->size(), QImage::Format_ARGB32_Premultiplied);
        image.fill(Qt::transparent);
        QPainter painter(&image);
        slider->render(&painter);
        painter.end();

        QVERIFY(image.pixelColor(image.width() / 2, image.height() / 2).alpha() > 0);
        for (int y = 0; y < image.height(); ++y)
        {
            QVERIFY2(image.pixelColor(0, y).alpha() == 0,
                     qPrintable(QStringLiteral("left edge painted at row %1").arg(y)));
            QVERIFY2(image.pixelColor(image.width() - 1, y).alpha() == 0,
                     qPrintable(QStringLiteral("right edge painted at row %1").arg(y)));
        }
    };

    edgesAreClear(slider->minimum());
    edgesAreClear(slider->maximum());
}

void TestSettingsDialog::settingRowsDoNotShowHoverTooltips()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());

    SnapCoveConfigService config;
    QString error;
    QVERIFY2(config.initialize(
                 QDir(directory.path()).filePath(QStringLiteral("config.json")),
                 QDir(directory.path()).filePath(QStringLiteral("config.backup.json")), &error),
             qPrintable(error));

    SnapCoveConfigItemSchema described =
        snapCoveTextItem(QStringLiteral("snapcove.test.described"), QStringLiteral("general"),
                         QStringLiteral("Described label"), QStringLiteral("v"));
    described.descriptionKey = QStringLiteral("translate.config.secret.description");
    QVERIFY2(config.registerSchema({described}, &error), qPrintable(error));

    SnapCoveSettingsDialog dialog(&config, nullptr, nullptr);
    dialog.show();
    QTest::qWait(50);
    QVERIFY(snapCoveAnyVisibleLabel(&dialog, QStringLiteral("Described label")));

    QList<QWidget*> widgets = dialog.findChildren<QWidget*>();
    widgets.append(&dialog);
    for (QWidget* widget : widgets)
    {
        QVERIFY2(widget->toolTip().isEmpty(),
                 qPrintable(QStringLiteral("%1 (%2) still has tooltip: %3")
                                .arg(widget->metaObject()->className(),
                                     widget->objectName(), widget->toolTip())));
    }
}

void TestSettingsDialog::translationGroupsOfferTestButton()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());

    SnapCoveConfigService config;
    QString error;
    QVERIFY2(config.initialize(
                 QDir(directory.path()).filePath(QStringLiteral("config.json")),
                 QDir(directory.path()).filePath(QStringLiteral("config.backup.json")), &error),
             qPrintable(error));

    QVector<SnapCoveConfigItemSchema> schema;
    SnapCoveConfigItemSchema youdao =
        snapCoveTextItem(QString::fromLatin1(translateconfig::YoudaoAppKey),
                         QStringLiteral("translation"), QStringLiteral("Youdao app key"),
                         QString());
    youdao.group = QStringLiteral("translateBYoudao");
    SnapCoveConfigItemSchema baidu =
        snapCoveTextItem(QString::fromLatin1(translateconfig::BaiduAppId),
                         QStringLiteral("translation"), QStringLiteral("Baidu app id"),
                         QString());
    baidu.group = QStringLiteral("translateCBaidu");
    SnapCoveConfigItemSchema cloud =
        snapCoveTextItem(QString::fromLatin1(translateconfig::CloudEmail),
                         QStringLiteral("translation"), QStringLiteral("Cloud email"),
                         QString());
    cloud.group = QStringLiteral("translateDCloud");
    SnapCoveConfigItemSchema general =
        snapCoveTextItem(QString::fromLatin1(translateconfig::TargetLanguage),
                         QStringLiteral("translation"), QStringLiteral("Target language"),
                         QStringLiteral("zh-CN"));
    general.group = QStringLiteral("translateAConnection");
    schema << general << youdao << baidu << cloud;
    QVERIFY2(config.registerSchema(schema, &error), qPrintable(error));

    SnapCoveSettingsDialog dialog(&config, nullptr, nullptr);
    dialog.show();
    QTest::qWait(50);

    QStringList groups;
    for (QPushButton* button : dialog.findChildren<QPushButton*>())
    {
        const QString group = button->property("snapCoveTestGroup").toString();
        if (!group.isEmpty())
        {
            groups.append(group);
            QVERIFY(button->text().contains(QStringLiteral("测试")) ||
                    button->text().contains(QStringLiteral("Test")));
        }
    }
    groups.sort();
    QCOMPARE(groups, QStringList({QStringLiteral("translateBYoudao"),
                                  QStringLiteral("translateCBaidu"),
                                  QStringLiteral("translateDCloud")}));
}

void TestSettingsDialog::translationTestButtonReportsFailure()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());

    SnapCoveStubHttpServer server;
    QVERIFY(server.url().isValid());

    SnapCoveConfigService config;
    QString error;
    QVERIFY2(config.initialize(
                 QDir(directory.path()).filePath(QStringLiteral("config.json")),
                 QDir(directory.path()).filePath(QStringLiteral("config.backup.json")), &error),
             qPrintable(error));

    QVector<SnapCoveConfigItemSchema> schema;
    SnapCoveConfigItemSchema target =
        snapCoveTextItem(QString::fromLatin1(translateconfig::TargetLanguage),
                         QStringLiteral("translation"), QStringLiteral("Target language"),
                         QStringLiteral("zh-CN"));
    target.group = QStringLiteral("translateAConnection");
    SnapCoveConfigItemSchema baseUrl =
        snapCoveTextItem(QString::fromLatin1(translateconfig::YoudaoBaseUrl),
                         QStringLiteral("translation"), QStringLiteral("Youdao base url"),
                         server.url().toString());
    baseUrl.group = QStringLiteral("translateBYoudao");
    SnapCoveConfigItemSchema appKey =
        snapCoveTextItem(QString::fromLatin1(translateconfig::YoudaoAppKey),
                         QStringLiteral("translation"), QStringLiteral("Youdao app key"),
                         QStringLiteral("fake-app-key"));
    appKey.group = QStringLiteral("translateBYoudao");
    SnapCoveConfigItemSchema appSecret =
        snapCoveTextItem(QString::fromLatin1(translateconfig::YoudaoAppSecret),
                         QStringLiteral("translation"), QStringLiteral("Youdao app secret"),
                         QStringLiteral("fake-app-secret"));
    appSecret.group = QStringLiteral("translateBYoudao");
    schema << target << baseUrl << appKey << appSecret;
    QVERIFY2(config.registerSchema(schema, &error), qPrintable(error));

    SnapCoveSettingsDialog dialog(&config, nullptr, nullptr);
    dialog.show();
    QTest::qWait(50);

    QPushButton* testButton = nullptr;
    for (QPushButton* button : dialog.findChildren<QPushButton*>())
    {
        if (button->property("snapCoveTestGroup").toString() ==
            QStringLiteral("translateBYoudao"))
        {
            testButton = button;
            break;
        }
    }
    QVERIFY(testButton);

    server.snapCoveSetResponse(QByteArrayLiteral("{\"errorCode\":\"108\"}"));
    testButton->click();
    QTRY_VERIFY_WITH_TIMEOUT(server.snapCoveRequestCount() > 0, 5000);

    QLabel* result = nullptr;
    QTRY_VERIFY_WITH_TIMEOUT(
        ([&]
         {
             for (QLabel* label : dialog.findChildren<QLabel*>(
                      QStringLiteral("snapCoveTestResult")))
             {
                 if (label->property("snapCoveTestGroup").toString() ==
                         QStringLiteral("translateBYoudao") &&
                     label->isVisible() &&
                     label->property("snapCoveTestState").toString() ==
                         QStringLiteral("fail"))
                 {
                     result = label;
                     return true;
                 }
             }
             return false;
         })(),
        5000);
    QVERIFY(result);
    QVERIFY(result->text().contains(QStringLiteral("108")));
    QVERIFY(result->text().contains(QStringLiteral("应用 ID")));
}

QTEST_MAIN(TestSettingsDialog)
#include "test_settings_dialog.moc"
