// @Author      ：幸运锦鲤
// @Time        : 2026-12-20
// @version     : C++
// @Update time : 2026-12-23
// @Description : 翻译插件测试

#include <snapcove/SnapCoveActionRegistry.h>
#include <snapcove/SnapCoveConfigService.h>
#include <snapcove/SnapCoveEventBus.h>
#include <snapcove/SnapCovePluginContextImpl.h>
#include <snapcove/SnapCoveTranslatePlugin.h>
#include <snapcove/SnapCoveTranslateTypes.h>
#include <snapcove/SnapCoveTranslateWindow.h>
#include <snapcove/SnapCoveTranslateWindowPlacement.h>
#include <snapcove/SnapCoveTranslationInterface.h>

#include <QApplication>
#include <QColor>
#include <QDir>
#include <QImage>
#include <QPointer>
#include <QTemporaryDir>
#include <QtTest>

using namespace snapcove;

namespace
{

class SnapCoveFakeTranslation final : public SnapCoveTranslationInterface
{
  public:
    QString text(const QString& key) const override
    {
        return key;
    }

    QString language() const override
    {
        return QStringLiteral("zh_CN");
    }

    bool setLanguage(const QString&) override
    {
        return true;
    }

    QStringList availableLanguages() const override
    {
        return {QStringLiteral("zh_CN")};
    }
};

SnapCoveTranslateWindow* snapCoveFindTranslateWindow()
{
    for (QWidget* widget : QApplication::topLevelWidgets())
    {
        if (auto* window = qobject_cast<SnapCoveTranslateWindow*>(widget))
        {
            return window;
        }
    }
    return nullptr;
}

} // namespace

class TestTranslatePlugin : public QObject
{
    Q_OBJECT

  private slots:
    void initializeRegistersConfigActionAndTextEvent();
    void inlineRequestFailurePublishesResultWithoutWindow();
    void centeredWindowPositionOnSingleScreen();
    void centeredWindowPositionOnDualScreenLeftMonitor();
    void centeredWindowPositionOnDualScreenRightMonitor();
    void centeredWindowPositionFallsBackToPrimaryScreen();
    void centeredWindowPositionClampsToAvailableArea();
    void centeredWindowPositionUsesScreenGeometryForTaskbarAndGap();
    void centeredWindowPositionWithoutScreensUsesCursor();
};

void TestTranslatePlugin::initializeRegistersConfigActionAndTextEvent()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    SnapCoveConfigService config;
    bool configOk = config.initialize(
        QDir(directory.path()).filePath(QStringLiteral("config.json")),
        QDir(directory.path()).filePath(QStringLiteral("config.backup.json")), nullptr);
    QVERIFY(configOk);
    SnapCoveActionRegistry actions;
    SnapCoveEventBus events;
    SnapCoveFakeTranslation translation;

    SnapCovePluginContextServices services;
    services.config = &config;
    services.actions = &actions;
    services.events = &events;
    services.translation = &translation;
    SnapCovePluginContextImpl context(
        QStringLiteral("com.snapcove.translate"), services, QStringLiteral("1.0.0"));

    SnapCoveTranslatePlugin plugin;
    QString error;
    QVERIFY2(plugin.initialize(&context, &error), qPrintable(error));
    QVERIFY(!config.schemas().isEmpty());
    QHash<QString, SnapCoveConfigItemSchema> schemas;
    for (const SnapCoveConfigItemSchema& schema : config.schemas())
    {
        schemas.insert(schema.key, schema);
    }
    const auto key = [](const char* name) { return QString::fromLatin1(name); };
    QVERIFY(schemas.contains(key(translateconfig::Provider)));
    QCOMPARE(schemas.value(key(translateconfig::Provider)).defaultValue.toString(),
             QStringLiteral("youdao"));
    // 文本翻译已统一使用 translateconfig::Provider，旧的独立配置键不应再注册。
    QVERIFY(!schemas.contains(QStringLiteral("snapcove.translate.textProvider")));
    QCOMPARE(schemas.value(key(translateconfig::ScreenshotMode)).defaultValue.toString(),
             QStringLiteral("text"));
    QCOMPARE(schemas.value(key(translateconfig::SourceLanguage)).defaultValue.toString(),
             QStringLiteral("auto"));
    QCOMPARE(schemas.value(key(translateconfig::TargetLanguage)).defaultValue.toString(),
             QStringLiteral("auto"));
    QVERIFY(schemas.value(key(translateconfig::TargetLanguage))
                .constraints.value(QStringLiteral("options"))
                .toStringList()
                .contains(QStringLiteral("auto")));
    QVERIFY(schemas.contains(key(translateconfig::Scene)));
    QCOMPARE(schemas.value(key(translateconfig::Scene)).defaultValue.toString(),
             QStringLiteral("general"));
    QCOMPARE(schemas.value(key(translateconfig::Scene))
                 .constraints.value(QStringLiteral("options"))
                 .toStringList(),
             QStringList({QStringLiteral("general"), QStringLiteral("web"),
                          QStringLiteral("document"), QStringLiteral("code"),
                          QStringLiteral("medical")}));
    QCOMPARE(schemas.value(key(translateconfig::YoudaoBaseUrl)).widget,
             QStringLiteral("hidden"));
    QCOMPARE(schemas.value(key(translateconfig::BaiduBaseUrl)).widget,
             QStringLiteral("hidden"));
    QVERIFY(schemas.value(key(translateconfig::YoudaoAppKey)).defaultValue.toString().isEmpty());
    QVERIFY(schemas.value(key(translateconfig::YoudaoAppSecret)).defaultValue.toString().isEmpty());
    QCOMPARE(schemas.value(key(translateconfig::CloudProvider)).defaultValue.toString(),
             QStringLiteral("default"));
    QVERIFY(actions.hasAction(QStringLiteral("snapcove.translate.text")));
    QVERIFY2(plugin.start(&error), qPrintable(error));

    QVariantMap payload;
    payload.insert(QStringLiteral("text"), QStringLiteral("插件事件原文"));
    payload.insert(QStringLiteral("focus"), false);
    events.publish(QStringLiteral("snapcove.translate.text.requested"), payload);
    QPointer<SnapCoveTranslateWindow> window = snapCoveFindTranslateWindow();
    QVERIFY(window);
    QVERIFY(window->isVisible());
    QCOMPARE(window->snapCoveSourceText(), QStringLiteral("插件事件原文"));

    QVERIFY(actions.trigger(QStringLiteral("snapcove.translate.text")));
    QCoreApplication::processEvents();
    QCOMPARE(snapCoveFindTranslateWindow(), window.data());

    payload.insert(QStringLiteral("source"), QStringLiteral("pin"));
    events.publish(QStringLiteral("snapcove.translate.text.requested"), payload);
    QVERIFY(window->windowFlags().testFlag(Qt::WindowStaysOnTopHint));

    QVERIFY2(plugin.stop(&error), qPrintable(error));
    plugin.shutdown();
    QCoreApplication::processEvents();
    QVERIFY(!window);
    QVERIFY(!snapCoveFindTranslateWindow());
}

void TestTranslatePlugin::inlineRequestFailurePublishesResultWithoutWindow()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    SnapCoveConfigService config;
    bool configOk = config.initialize(
        QDir(directory.path()).filePath(QStringLiteral("config.json")),
        QDir(directory.path()).filePath(QStringLiteral("config.backup.json")), nullptr);
    QVERIFY(configOk);
    SnapCoveActionRegistry actions;
    SnapCoveEventBus events;
    SnapCoveFakeTranslation translation;

    SnapCovePluginContextServices services;
    services.config = &config;
    services.actions = &actions;
    services.events = &events;
    services.translation = &translation;
    SnapCovePluginContextImpl context(
        QStringLiteral("com.snapcove.translate"), services, QStringLiteral("1.0.0"));

    SnapCoveTranslatePlugin plugin;
    QString error;
    QVERIFY2(plugin.initialize(&context, &error), qPrintable(error));
    // 使用未配置密钥的引擎，验证失败结果会同步发布且不弹出窗口。
    QVERIFY2(config.setValue(QString::fromLatin1(translateconfig::Provider),
                            QStringLiteral("youdao"), &error),
             qPrintable(error));
    QVERIFY2(plugin.start(&error), qPrintable(error));

    QString resultTopic;
    QVariantMap resultPayload;
    int resultCount = 0;
    const int subscription =
        events.subscribe(snapCoveTranslateImageResultTopic(),
                         [&](const SnapCoveEvent& event)
                         {
                             resultTopic = event.topic;
                             resultPayload = event.payload;
                             ++resultCount;
                         });
    QImage image(80, 40, QImage::Format_ARGB32_Premultiplied);
    image.fill(QColor(200, 100, 50));
    QVariantMap payload;
    payload.insert(QStringLiteral("image"), QVariant::fromValue(image));
    payload.insert(QStringLiteral("source"), QStringLiteral("editor"));
    payload.insert(QStringLiteral("inline"), true);
    payload.insert(QStringLiteral("requestId"), QStringLiteral("inline-test-request"));
    events.publish(QStringLiteral("snapcove.translate.image.requested"), payload);

    QCOMPARE(resultCount, 1);
    QCOMPARE(resultTopic, snapCoveTranslateImageResultTopic());
    QCOMPARE(resultPayload.value(QStringLiteral("requestId")).toString(),
             QStringLiteral("inline-test-request"));
    QCOMPARE(resultPayload.value(QStringLiteral("source")).toString(),
             QStringLiteral("editor"));
    QCOMPARE(resultPayload.value(QStringLiteral("ok")).toBool(), false);
    QVERIFY(!resultPayload.value(QStringLiteral("error")).toString().trimmed().isEmpty());
    QVERIFY(resultPayload.value(QStringLiteral("image")).value<QImage>().isNull());
    QVERIFY(!snapCoveFindTranslateWindow());

    events.unsubscribe(subscription);
    QVERIFY2(plugin.stop(&error), qPrintable(error));
    plugin.shutdown();
    QCoreApplication::processEvents();
    QVERIFY(!snapCoveFindTranslateWindow());
}

void TestTranslatePlugin::centeredWindowPositionOnSingleScreen()
{
    const QList<QRect> screens = {QRect(0, 0, 1920, 1080)};
    const QPoint position = snapCoveCenteredWindowPosition(QSize(760, 480), QPoint(100, 100),
                                                          screens, screens, 0);
    QCOMPARE(position, QPoint(580, 300));
}

void TestTranslatePlugin::centeredWindowPositionOnDualScreenLeftMonitor()
{
    const QList<QRect> screens = {QRect(0, 0, 1920, 1080), QRect(1920, 0, 2560, 1440)};
    const QPoint position = snapCoveCenteredWindowPosition(QSize(760, 480), QPoint(300, 200),
                                                          screens, screens, 0);
    QCOMPARE(position, QPoint(580, 300));
}

void TestTranslatePlugin::centeredWindowPositionOnDualScreenRightMonitor()
{
    const QList<QRect> screens = {QRect(0, 0, 1920, 1080), QRect(1920, 0, 2560, 1440)};
    const QPoint position = snapCoveCenteredWindowPosition(QSize(760, 480), QPoint(2100, 200),
                                                          screens, screens, 0);
    QCOMPARE(position, QPoint(2820, 480));
}

void TestTranslatePlugin::centeredWindowPositionFallsBackToPrimaryScreen()
{
    const QList<QRect> screens = {QRect(0, 0, 1920, 1080), QRect(1920, 0, 2560, 1440)};
    QCOMPARE(snapCoveCenteredWindowPosition(QSize(760, 480), QPoint(-50, -50), screens, screens, 1),
             QPoint(2820, 480));
    QCOMPARE(snapCoveCenteredWindowPosition(QSize(760, 480), QPoint(5000, 5000), screens, screens, 1),
             QPoint(2820, 480));
    QCOMPARE(snapCoveCenteredWindowPosition(QSize(760, 480), QPoint(-50, -50), screens, screens, 9),
             QPoint(580, 300));
}

void TestTranslatePlugin::centeredWindowPositionClampsToAvailableArea()
{
    const QList<QRect> small = {QRect(0, 0, 800, 500)};
    QCOMPARE(snapCoveCenteredWindowPosition(QSize(1000, 700), QPoint(100, 100), small, small, 0),
             QPoint(0, 0));
    const QList<QRect> tall = {QRect(100, 50, 900, 400)};
    QCOMPARE(snapCoveCenteredWindowPosition(QSize(760, 480), QPoint(200, 200), tall, tall, 0),
             QPoint(170, 50));
}

void TestTranslatePlugin::centeredWindowPositionUsesScreenGeometryForTaskbarAndGap()
{
    const QList<QRect> screenGeometries = {QRect(0, 0, 1920, 1080),
                                           QRect(1920, 0, 2560, 1440)};
    const QList<QRect> availableGeometries = {QRect(0, 0, 1920, 1040),
                                              QRect(1920, 0, 2560, 1400)};
    QCOMPARE(snapCoveCenteredWindowPosition(QSize(760, 480), QPoint(2500, 1420),
                                            screenGeometries, availableGeometries, 0),
             QPoint(2820, 460));
    QCOMPARE(snapCoveCenteredWindowPosition(QSize(760, 480), QPoint(1920, 1430),
                                            screenGeometries, availableGeometries, 0),
             QPoint(2820, 460));

    const QList<QRect> gappedScreens = {QRect(0, 0, 1920, 1080),
                                        QRect(2000, 0, 1920, 1080)};
    QCOMPARE(snapCoveCenteredWindowPosition(QSize(760, 480), QPoint(1960, 500), gappedScreens,
                                            gappedScreens, 0),
             QPoint(580, 300));
}

void TestTranslatePlugin::centeredWindowPositionWithoutScreensUsesCursor()
{
    QCOMPARE(snapCoveCenteredWindowPosition(QSize(760, 480), QPoint(500, 400), {}, {}, 0),
             QPoint(120, 160));
}

QTEST_MAIN(TestTranslatePlugin)

#include "test_translate_plugin.moc"
