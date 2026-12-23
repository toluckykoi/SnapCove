// @Author      ：幸运锦鲤
// @Time        : 2026-11-12
// @version     : C++
// @Update time : 2026-12-23
// @Description : 截图插件入口与插件生命周期实现

#include <snapcove/SnapCoveScreenshotPlugin.h>

#include <snapcove/SnapCoveLongShotFileWriter.h>

#include <snapcove/SnapCoveActionRegistryInterface.h>
#include <snapcove/SnapCoveCaptureServiceInterface.h>
#include <snapcove/SnapCoveConfigServiceInterface.h>
#include <snapcove/SnapCoveEditorServiceInterface.h>
#include <snapcove/SnapCoveEventBusInterface.h>
#include <snapcove/SnapCoveHistoryServiceInterface.h>
#include <snapcove/SnapCoveLoggerInterface.h>
#include <snapcove/SnapCoveLongShotServiceInterface.h>
#include <snapcove/SnapCoveOutputServiceInterface.h>
#include <snapcove/SnapCoveOutputSettings.h>
#include <snapcove/SnapCoveOverlayServiceInterface.h>
#include <snapcove/SnapCovePlatformServiceInterface.h>
#include <snapcove/SnapCovePluginContext.h>
#include <snapcove/SnapCoveStaticPluginRegistry.h>
#include <snapcove/SnapCoveTranslationInterface.h>

#include <QCoreApplication>
#include <QDateTime>
#include <QDesktopServices>
#include <QDir>
#include <QElapsedTimer>
#include <QFileDialog>
#include <QFileInfo>
#include <QFutureWatcher>
#include <QGuiApplication>
#include <QImage>
#include <QImageWriter>
#include <QKeySequence>
#include <QPainter>
#include <QRect>
#include <QStringList>
#include <QThreadPool>
#include <QTimer>
#include <QtConcurrent/QtConcurrentRun>

#include <QUrl>
#include <memory>

#include <algorithm>
#include <exception>
#include <functional>

namespace snapcove
{

namespace
{

QImage snapCoveComposeDesktop(const QVector<SnapCoveCaptureFrame>& frames, QRect* desktop)
{
    QRect bounds;
    for (const SnapCoveCaptureFrame& frame : frames)
    {
        bounds = bounds.isNull() ? frame.screen.geometryPx : bounds.united(frame.screen.geometryPx);
    }
    if (bounds.isEmpty())
    {
        return {};
    }
    if (desktop)
    {
        *desktop = bounds;
    }

    QImage image(bounds.size(), QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::transparent);
    QPainter painter(&image);
    for (const SnapCoveCaptureFrame& frame : frames)
    {
        if (frame.image.isNull())
        {
            continue;
        }
        const QRect target = frame.screen.geometryPx.translated(-bounds.topLeft());
        painter.drawImage(target, frame.image);
    }
    painter.end();
    return image;
}

}

SnapCoveScreenshotPlugin::SnapCoveScreenshotPlugin() = default;

SnapCoveScreenshotPlugin::~SnapCoveScreenshotPlugin()
{
    snapCoveTranslateSelection_.cancel();
    snapCoveCancelCapture();
    if (snapCoveHistoryPool_)
    {
        snapCoveHistoryPool_->waitForDone(10000);
        delete snapCoveHistoryPool_;
        snapCoveHistoryPool_ = nullptr;
    }
    if (snapCoveDelayTimer_)
    {
        snapCoveDelayTimer_->stop();
        delete snapCoveDelayTimer_;
        snapCoveDelayTimer_ = nullptr;
    }
}

SnapCovePluginManifest SnapCoveScreenshotPlugin::staticManifest()
{
    SnapCovePluginManifest manifest;
    manifest.id = QStringLiteral("com.snapcove.screenshot");
    manifest.name = QStringLiteral("SnapCove Screenshot");
    manifest.version = QStringLiteral("1.0.0");
    manifest.apiVersion = SNAPCOVE_PLUGIN_API_VERSION;
    manifest.minAppVersion = QStringLiteral("0.1.0");
    manifest.capabilities = {QStringLiteral("capture"), QStringLiteral("overlay"),
                             QStringLiteral("output")};
    return manifest;
}

bool SnapCoveScreenshotPlugin::initialize(SnapCovePluginContext* context, QString* error)
{
    if (!context)
    {
        if (error)
        {
            *error = QStringLiteral("插件上下文为空");
        }
        return false;
    }

    snapCoveContext_ = context;
    snapCoveLogger_ = context->logger();
    snapCoveConfig_ = context->config();
    snapCoveActions_ = context->actions();
    snapCoveCapture_ = context->capture();
    snapCoveOverlay_ = context->overlay();
    if (snapCoveOverlay_)
    {
        snapCoveOverlay_->setReselectionCallback(
            [this]()
            {
                if (snapCoveEditor_)
                {
                    snapCoveEditor_->closeForSource(QStringLiteral("region"));
                }
            });
    }
    snapCoveOutput_ = context->output();
    snapCoveEditor_ = context->editor();
    snapCoveHistory_ = context->history();
    snapCovePlatform_ = context->platform();
    snapCoveTranslation_ = context->translation();
    snapCoveLongShot_ = context->longShot();
    snapCoveRecord_ = context->record();
    snapCoveEvents_ = context->events();

    if (!snapCoveLogger_ || !snapCoveConfig_ || !snapCoveActions_ || !snapCoveCapture_ ||
        !snapCoveOverlay_ || !snapCoveOutput_ || !snapCovePlatform_)
    {
        if (error)
        {
            *error = QStringLiteral("截图插件缺少必需服务");
        }
        return false;
    }

    if (snapCoveEvents_)
    {
        snapCoveLongShotSubscription_ = snapCoveEvents_->subscribe(
            QStringLiteral("snapcove.longshot.request"),
            [this](const SnapCoveEvent& event)
            {
                if (!snapCoveStarted_)
                {
                    return;
                }
                const QRect selectionPhysical =
                    event.payload.value(QStringLiteral("selectionPhysical")).toRect();
                const QRect selectionDip =
                    event.payload.value(QStringLiteral("selectionDip")).toRect();
                const qreal dpr = event.payload.value(QStringLiteral("screenDpr")).toDouble();
                snapCoveBeginLongShot(selectionPhysical, selectionDip, dpr);
            });
    }

    if (snapCoveEvents_)
    {
        snapCoveRecordSubscription_ = snapCoveEvents_->subscribe(
            QStringLiteral("snapcove.record.request"),
            [this](const SnapCoveEvent& event)
            {
                if (!snapCoveStarted_)
                {
                    return;
                }
                const QRect selectionPhysical =
                    event.payload.value(QStringLiteral("selectionPhysical")).toRect();
                const QRect selectionDip =
                    event.payload.value(QStringLiteral("selectionDip")).toRect();
                const qreal dpr = event.payload.value(QStringLiteral("screenDpr")).toDouble();
                snapCoveBeginRecord(selectionPhysical, selectionDip, dpr);
            });
    }

    if (snapCoveEvents_)
    {
        snapCoveTranslateRetakeSubscription_ = snapCoveEvents_->subscribe(
            QStringLiteral("snapcove.capture.translate.retake.requested"),
            [this](const SnapCoveEvent& event)
            { snapCoveHandleTranslateRetakeRequested(event.payload); });
    }

    QString registrationError;
    if (!snapCoveRegisterConfig(&registrationError) || !snapCoveRegisterActions(&registrationError))
    {
        if (error)
        {
            *error = registrationError;
        }
        return false;
    }

    snapCoveLogger_->info(QStringLiteral("截图插件初始化完成"));
    return true;
}

bool SnapCoveScreenshotPlugin::start(QString* error)
{
    Q_UNUSED(error)
    snapCoveStarted_ = true;
    return true;
}

bool SnapCoveScreenshotPlugin::stop(QString* error)
{
    Q_UNUSED(error)
    snapCoveStarted_ = false;
    snapCoveTranslateSelection_.cancel();
    snapCoveCancelCapture();
    snapCoveCancelDelayedCapture();
    if (snapCoveLongShot_ && snapCoveLongShot_->isActive())
    {
        snapCoveLongShot_->cancelActive();
    }
    if (snapCoveOverlay_ && snapCoveOverlay_->isActive())
    {
        snapCoveOverlay_->cancelActive();
    }
    if (snapCoveHistoryPool_)
    {
        snapCoveHistoryPool_->waitForDone(10000);
    }
    return true;
}

void SnapCoveScreenshotPlugin::shutdown() noexcept
{
    try
    {
        snapCoveStarted_ = false;
        snapCoveTranslateSelection_.cancel();
        snapCoveCancelCapture();
        snapCoveCancelDelayedCapture();
        if (snapCoveLongShot_ && snapCoveLongShot_->isActive())
        {
            snapCoveLongShot_->cancelActive();
        }
        if (snapCoveEvents_ && snapCoveLongShotSubscription_ >= 0)
        {
            snapCoveEvents_->unsubscribe(snapCoveLongShotSubscription_);
            snapCoveLongShotSubscription_ = -1;
        }
        if (snapCoveEvents_ && snapCoveRecordSubscription_ >= 0)
        {
            snapCoveEvents_->unsubscribe(snapCoveRecordSubscription_);
            snapCoveRecordSubscription_ = -1;
        }
        if (snapCoveEvents_ && snapCoveTranslateRetakeSubscription_ >= 0)
        {
            snapCoveEvents_->unsubscribe(snapCoveTranslateRetakeSubscription_);
            snapCoveTranslateRetakeSubscription_ = -1;
        }
        if (snapCoveHistoryPool_)
        {
            snapCoveHistoryPool_->waitForDone(10000);
            delete snapCoveHistoryPool_;
            snapCoveHistoryPool_ = nullptr;
        }
        snapCoveEvents_ = nullptr;
        snapCoveLongShot_ = nullptr;
        snapCoveContext_ = nullptr;
        snapCoveLogger_ = nullptr;
        snapCoveConfig_ = nullptr;
        snapCoveActions_ = nullptr;
        snapCoveCapture_ = nullptr;
        snapCoveOverlay_ = nullptr;
        snapCoveOutput_ = nullptr;
        snapCoveEditor_ = nullptr;
        snapCoveHistory_ = nullptr;
        snapCovePlatform_ = nullptr;
        snapCoveTranslation_ = nullptr;
    }
    catch (...)
    {
    }
}

bool SnapCoveScreenshotPlugin::snapCoveRegisterConfig(QString* error)
{
    if (!snapCoveConfig_ || !snapCoveContext_)
    {
        if (error)
        {
            *error = QStringLiteral("配置服务不可用");
        }
        return false;
    }

    const QString uiDetectKey = snapCoveContext_->configKey(QStringLiteral("uiDetectMode"));
    const QString legacySmartWindowKey =
        snapCoveContext_->configKey(QStringLiteral("smartWindowSelection"));
    const QVariant storedUiDetect = snapCoveConfig_->value(uiDetectKey);
    const QVariant storedLegacySmartWindow = snapCoveConfig_->value(legacySmartWindowKey);
    const QString historyPrevKeyConfigKey =
        snapCoveContext_->configKey(QStringLiteral("historyPrevKey"));
    const QString historyNextKeyConfigKey =
        snapCoveContext_->configKey(QStringLiteral("historyNextKey"));
    const QString historyShotPrevKeyConfigKey =
        snapCoveContext_->configKey(QStringLiteral("historyShotPrevKey"));
    const QString historyShotNextKeyConfigKey =
        snapCoveContext_->configKey(QStringLiteral("historyShotNextKey"));
    const QVariant storedHistoryPrev = snapCoveConfig_->value(historyPrevKeyConfigKey);
    const QVariant storedHistoryNext = snapCoveConfig_->value(historyNextKeyConfigKey);
    const QVariant storedHistoryShotPrev = snapCoveConfig_->value(historyShotPrevKeyConfigKey);
    const QVariant storedHistoryShotNext = snapCoveConfig_->value(historyShotNextKeyConfigKey);

    QVector<SnapCoveConfigItemSchema> items;
    const auto shortcutItem = [this](const QString& key, const QString& group,
                                     const QString& labelKey, const QString& defaultValue,
                                     const QString& shortcutScope)
    {
        SnapCoveConfigItemSchema item =
            snapCoveConfigItem(snapCoveContext_->configKey(key), SnapCoveConfigType::KeySequence,
                               QStringLiteral("screenshot"), group, labelKey, defaultValue);
        item.shortcutScope = shortcutScope;
        return item;
    };
    items.append(snapCoveConfigEnumItem(
        snapCoveContext_->configKey(QStringLiteral("afterCapture")), QStringLiteral("screenshot"),
        QStringLiteral("capture"), QStringLiteral("screenshot.config.afterCapture"),
        {QStringLiteral("edit"), QStringLiteral("copy"), QStringLiteral("save")},
        QStringLiteral("edit")));
    items.append(snapCoveConfigItem(snapCoveContext_->configKey(QStringLiteral("includeCursor")),
                                    SnapCoveConfigType::Bool, QStringLiteral("screenshot"),
                                    QStringLiteral("capture"),
                                    QStringLiteral("screenshot.config.includeCursor"), false));
    items.append(snapCoveConfigItem(snapCoveContext_->configKey(QStringLiteral("showMagnifier")),
                                    SnapCoveConfigType::Bool, QStringLiteral("screenshot"),
                                    QStringLiteral("overlay"),
                                    QStringLiteral("screenshot.config.showMagnifier"), true));
    items.append(snapCoveConfigItem(snapCoveContext_->configKey(QStringLiteral("showCrosshair")),
                                    SnapCoveConfigType::Bool, QStringLiteral("screenshot"),
                                    QStringLiteral("overlay"),
                                    QStringLiteral("screenshot.config.showCrosshair"), true));
    items.append(snapCoveConfigItem(
        snapCoveContext_->configKey(QStringLiteral("showMagnifierGrid")), SnapCoveConfigType::Bool,
        QStringLiteral("screenshot"), QStringLiteral("overlay"),
        QStringLiteral("screenshot.config.showMagnifierGrid"), true));
    items.append(snapCoveConfigItem(snapCoveContext_->configKey(QStringLiteral("showSizeInfo")),
                                    SnapCoveConfigType::Bool, QStringLiteral("screenshot"),
                                    QStringLiteral("overlay"),
                                    QStringLiteral("screenshot.config.showSizeInfo"), true));
    items.append(snapCoveConfigEnumItem(
        snapCoveContext_->configKey(QStringLiteral("uiDetectMode")), QStringLiteral("screenshot"),
        QStringLiteral("overlay"), QStringLiteral("screenshot.config.uiDetectMode"),
        {QStringLiteral("none"), QStringLiteral("window"), QStringLiteral("element")},
        QStringLiteral("element")));
    items.append(snapCoveConfigItem(
        snapCoveContext_->configKey(QStringLiteral("uiAutomationEnabled")),
        SnapCoveConfigType::Bool, QStringLiteral("screenshot"), QStringLiteral("overlay"),
        QStringLiteral("screenshot.config.uiAutomationEnabled"), true));
    items.append(snapCoveConfigIntItem(
        snapCoveContext_->configKey(QStringLiteral("elementDetectionPadding")),
        QStringLiteral("screenshot"), QStringLiteral("overlay"),
        QStringLiteral("screenshot.config.elementDetectionPadding"), 0, 0, 24));
    items.append(snapCoveConfigIntItem(
        snapCoveContext_->configKey(QStringLiteral("magnifierZoom")), QStringLiteral("screenshot"),
        QStringLiteral("overlay"), QStringLiteral("screenshot.config.magnifierZoom"), 10, 2, 32));
    items.append(snapCoveConfigEnumItem(
        snapCoveContext_->configKey(QStringLiteral("colorFormat")), QStringLiteral("screenshot"),
        QStringLiteral("overlay"), QStringLiteral("screenshot.config.colorFormat"),
        {QStringLiteral("hex"), QStringLiteral("rgb")}, QStringLiteral("rgb")));
    items.append(
        snapCoveConfigIntItem(snapCoveContext_->configKey(QStringLiteral("captureDelaySeconds")),
                              QStringLiteral("screenshot"), QStringLiteral("capture"),
                              QStringLiteral("screenshot.config.captureDelaySeconds"), 0, 0, 10));

    items.append(snapCoveConfigItem(
        snapCoveContext_->configKey(QStringLiteral("allowSelectionHistoryBrowse")),
        SnapCoveConfigType::Bool, QStringLiteral("screenshot"), QStringLiteral("overlay"),
        QStringLiteral("screenshot.config.allowSelectionHistoryBrowse"), true));
    items.append(
        snapCoveConfigIntItem(snapCoveContext_->configKey(QStringLiteral("historyAreasCount")),
                              QStringLiteral("screenshot"), QStringLiteral("overlay"),
                              QStringLiteral("screenshot.config.historyAreasCount"), 100, 0, 200));
    items.append(shortcutItem(QStringLiteral("historyPrevKey"), QStringLiteral("overlay"),
                              QStringLiteral("screenshot.config.historyPrevKey"),
                              QStringLiteral(","), QStringLiteral("overlay")));
    items.append(shortcutItem(QStringLiteral("historyNextKey"), QStringLiteral("overlay"),
                              QStringLiteral("screenshot.config.historyNextKey"),
                              QStringLiteral("."), QStringLiteral("overlay")));

    items.append(snapCoveConfigItem(
        snapCoveContext_->configKey(QStringLiteral("allowShotHistoryBrowse")),
        SnapCoveConfigType::Bool, QStringLiteral("screenshot"), QStringLiteral("history"),
        QStringLiteral("screenshot.config.allowShotHistoryBrowse"), true));
    items.append(
        snapCoveConfigIntItem(snapCoveContext_->configKey(QStringLiteral("historyShotsCount")),
                              QStringLiteral("screenshot"), QStringLiteral("history"),
                              QStringLiteral("screenshot.config.historyShotsCount"), 100, 0, 1000));
    items.append(shortcutItem(QStringLiteral("historyShotPrevKey"), QStringLiteral("history"),
                              QStringLiteral("screenshot.config.historyShotPrevKey"),
                              QStringLiteral("["), QStringLiteral("editor")));
    items.append(shortcutItem(QStringLiteral("historyShotNextKey"), QStringLiteral("history"),
                              QStringLiteral("screenshot.config.historyShotNextKey"),
                              QStringLiteral("]"), QStringLiteral("editor")));

    items.append(snapCoveConfigItem(
        snapCoveContext_->configKey(QStringLiteral("longShotAutoScroll")), SnapCoveConfigType::Bool,
        QStringLiteral("screenshot"), QStringLiteral("longshot"),
        QStringLiteral("screenshot.config.longShotAutoScroll"), false));
    items.append(snapCoveConfigIntItem(
        snapCoveContext_->configKey(QStringLiteral("longShotScrollStep")),
        QStringLiteral("screenshot"), QStringLiteral("longshot"),
        QStringLiteral("screenshot.config.longShotScrollStep"), 120, 20, 600));
    items.append(snapCoveConfigIntItem(
        snapCoveContext_->configKey(QStringLiteral("longShotMaxHeight")),
        QStringLiteral("screenshot"), QStringLiteral("longshot"),
        QStringLiteral("screenshot.config.longShotMaxHeight"), 20000, 2000, 30000));
    items.append(snapCoveConfigItem(
        snapCoveContext_->configKey(QStringLiteral("longShotHorizontal")), SnapCoveConfigType::Bool,
        QStringLiteral("screenshot"), QStringLiteral("longshot"),
        QStringLiteral("screenshot.config.longShotHorizontal"), false));
    items.append(snapCoveConfigItem(snapCoveContext_->configKey(QStringLiteral("longShotAutoCrop")),
                                    SnapCoveConfigType::Bool, QStringLiteral("screenshot"),
                                    QStringLiteral("longshot"),
                                    QStringLiteral("screenshot.config.longShotAutoCrop"), false));
    items.append(snapCoveConfigItem(
        snapCoveContext_->configKey(QStringLiteral("longShotExcludeRects")),
        SnapCoveConfigType::StringList, QStringLiteral("screenshot"), QStringLiteral("longshot"),
        QStringLiteral("screenshot.config.longShotExcludeRects"), QStringList()));

    QString registerError;
    if (!snapCoveConfig_->registerSchema(items, &registerError))
    {
        if (error)
        {
            *error = QStringLiteral("截图插件配置 Schema 注册失败: %1").arg(registerError);
        }
        return false;
    }

    if (!storedUiDetect.isValid() && storedLegacySmartWindow.isValid())
    {
        const bool legacyEnabled = storedLegacySmartWindow.toBool();
        QString migrateError;
        if (!snapCoveConfig_->setValue(uiDetectKey,
                                       snapCoveUiDetectModeKey(legacyEnabled
                                                                   ? SnapCoveUiDetectMode::Element
                                                                   : SnapCoveUiDetectMode::None),
                                       &migrateError))
        {
            if (snapCoveLogger_)
            {
                snapCoveLogger_->warning(
                    QStringLiteral("迁移旧版智能窗口选区配置失败: %1").arg(migrateError));
            }
        }
    }
    if (storedHistoryPrev.toString() == QStringLiteral("PgUp") &&
        storedHistoryNext.toString() == QStringLiteral("PgDown"))
    {
        QString prevError;
        QString nextError;
        const bool prevOk =
            snapCoveConfig_->setValue(historyPrevKeyConfigKey, QStringLiteral(","), &prevError);
        const bool nextOk =
            snapCoveConfig_->setValue(historyNextKeyConfigKey, QStringLiteral("."), &nextError);
        if ((!prevOk || !nextOk) && snapCoveLogger_)
        {
            snapCoveLogger_->warning(
                QStringLiteral("迁移旧版选区翻找快捷键失败: %1 %2").arg(prevError, nextError));
        }
    }
    if (storedHistoryShotPrev.toString() == QStringLiteral(",") &&
        storedHistoryShotNext.toString() == QStringLiteral("."))
    {
        QString prevError;
        QString nextError;
        const bool prevOk =
            snapCoveConfig_->setValue(historyShotPrevKeyConfigKey, QStringLiteral("["), &prevError);
        const bool nextOk =
            snapCoveConfig_->setValue(historyShotNextKeyConfigKey, QStringLiteral("]"), &nextError);
        if ((!prevOk || !nextOk) && snapCoveLogger_)
        {
            snapCoveLogger_->warning(
                QStringLiteral("迁移旧版截图记录翻找快捷键失败: %1 %2").arg(prevError, nextError));
        }
    }
    return true;
}

bool SnapCoveScreenshotPlugin::snapCoveRegisterActions(QString* error)
{
    if (!snapCoveActions_ || !snapCoveContext_)
    {
        if (error)
        {
            *error = QStringLiteral("动作注册表不可用");
        }
        return false;
    }

    auto registerAction = [this, error](const QString& id, const QString& titleKey,
                                        const QList<QKeySequence>& shortcuts, int order,
                                        std::function<void(const SnapCoveActionContext&)> handler,
                                        SnapCoveActionScope scope = SnapCoveActionScope::Global)
    {
        SnapCoveActionDescriptor descriptor;
        descriptor.id = id;
        descriptor.titleKey = titleKey;
        descriptor.categoryKey = QStringLiteral("screenshot.category");
        descriptor.defaultShortcuts = shortcuts;
        descriptor.scope = scope;
        descriptor.order = order;
        descriptor.handler = std::move(handler);

        QString actionError;
        if (!snapCoveActions_->registerAction(descriptor, &actionError))
        {
            if (error)
            {
                *error = QStringLiteral("注册截图动作 %1 失败: %2").arg(id, actionError);
            }
            return false;
        }
        return true;
    };

    return registerAction(QStringLiteral("snapcove.capture.region"),
                          QStringLiteral("screenshot.action.region"),
                          {QKeySequence(QStringLiteral("Ctrl+Alt+W"))}, 10,
                          [this](const SnapCoveActionContext&)
                          { snapCoveScheduleCapture([this] { snapCoveCaptureRegion(); }); }) &&
           registerAction(QStringLiteral("snapcove.capture.fullscreen"),
                          QStringLiteral("screenshot.action.fullscreen"),
                          {QKeySequence(QStringLiteral("Ctrl+Alt+F"))}, 20,
                          [this](const SnapCoveActionContext&)
                          { snapCoveScheduleCapture([this] { snapCoveCaptureFullDesktop(); }); }) &&
           registerAction(
               QStringLiteral("snapcove.capture.currentScreen"),
               QStringLiteral("screenshot.action.currentScreen"),
               {QKeySequence(QStringLiteral("Ctrl+Alt+D"))}, 30,
               [this](const SnapCoveActionContext&)
               { snapCoveScheduleCapture([this] { snapCoveCaptureCurrentScreen(); }); }) &&
           registerAction(QStringLiteral("snapcove.capture.translate"),
                          QStringLiteral("screenshot.action.translate"),
                          {QKeySequence(QStringLiteral("Ctrl+Alt+Y"))}, 32,
                          [this](const SnapCoveActionContext&)
                          { snapCoveScheduleCapture([this] { snapCoveCaptureTranslate(); }); }) &&
           registerAction(QStringLiteral("snapcove.capture.longShot"),
                          QStringLiteral("screenshot.action.longShot"),
                          {QKeySequence(QStringLiteral("Ctrl+Alt+L"))}, 35,
                          [this](const SnapCoveActionContext&)
                          { snapCoveScheduleCapture([this] { snapCoveCaptureLongShot(); }); }) &&
           registerAction(
               QStringLiteral("snapcove.history.prevShot"),
               QStringLiteral("screenshot.action.historyPrevShot"),
               {QKeySequence(QStringLiteral("["))}, 40,
               [this](const SnapCoveActionContext&)
               {
                   if (snapCoveEditor_)
                   {
                       QString error;
                       if (!snapCoveEditor_->navigateShotHistory(-1, &error) && !error.isEmpty() &&
                           snapCoveLogger_)
                       {
                           snapCoveLogger_->warning(error);
                       }
                   }
               },
               SnapCoveActionScope::Editor) &&
           registerAction(
               QStringLiteral("snapcove.history.nextShot"),
               QStringLiteral("screenshot.action.historyNextShot"),
               {QKeySequence(QStringLiteral("]"))}, 41,
               [this](const SnapCoveActionContext&)
               {
                   if (snapCoveEditor_)
                   {
                       QString error;
                       if (!snapCoveEditor_->navigateShotHistory(1, &error) && !error.isEmpty() &&
                           snapCoveLogger_)
                       {
                           snapCoveLogger_->warning(error);
                       }
                   }
               },
               SnapCoveActionScope::Editor) &&
           registerAction(
               QStringLiteral("snapcove.history.prevArea"),
               QStringLiteral("screenshot.action.historyPrevArea"),
               {QKeySequence(QStringLiteral(","))}, 42,
               [this](const SnapCoveActionContext&)
               {
                   if (snapCoveOverlay_)
                   {
                       snapCoveOverlay_->navigateSelectionHistory(-1);
                   }
               },
               SnapCoveActionScope::CaptureOverlay) &&
           registerAction(
               QStringLiteral("snapcove.history.nextArea"),
               QStringLiteral("screenshot.action.historyNextArea"),
               {QKeySequence(QStringLiteral("."))}, 43,
               [this](const SnapCoveActionContext&)
               {
                   if (snapCoveOverlay_)
                   {
                       snapCoveOverlay_->navigateSelectionHistory(1);
                   }
               },
               SnapCoveActionScope::CaptureOverlay);
}

void SnapCoveScreenshotPlugin::snapCoveScheduleCapture(const std::function<void()>& action)
{
    const int delaySeconds = snapCoveConfigValue(QStringLiteral("captureDelaySeconds"), 0).toInt();
    if (delaySeconds <= 0)
    {
        action();
        return;
    }
    if (snapCoveDelayTimer_ && snapCoveDelayTimer_->isActive())
    {
        if (snapCoveOutput_)
        {
            snapCoveOutput_->showToast(snapCoveText(QStringLiteral("screenshot.toast.delayBusy"),
                                                    QStringLiteral("已有延迟截图进行中")),
                                       1200);
        }
        return;
    }

    snapCoveDelayAction_ = action;
    snapCoveDelayRemaining_ = delaySeconds;
    if (!snapCoveDelayTimer_)
    {
        snapCoveDelayTimer_ = new QTimer();
        snapCoveDelayTimer_->setSingleShot(false);
        snapCoveDelayTimer_->setInterval(1000);
        QObject::connect(snapCoveDelayTimer_, &QTimer::timeout, snapCoveDelayTimer_,
                         [this] { snapCoveOnDelayTimeout(); });
    }
    if (snapCoveOutput_)
    {
        snapCoveOutput_->showToast(
            QStringLiteral("%1 %2 s")
                .arg(snapCoveText(QStringLiteral("screenshot.toast.delayStart"),
                                  QStringLiteral("延迟截图")))
                .arg(delaySeconds),
            1200);
    }
    snapCoveDelayTimer_->start();
}

void SnapCoveScreenshotPlugin::snapCoveOnDelayTimeout()
{
    if (!snapCoveStarted_ || !snapCoveDelayTimer_)
    {
        snapCoveCancelDelayedCapture();
        return;
    }
    --snapCoveDelayRemaining_;
    if (snapCoveDelayRemaining_ <= 0)
    {
        auto action = snapCoveDelayAction_;
        snapCoveCancelDelayedCapture();
        if (action)
        {
            action();
        }
        return;
    }
    if (snapCoveOutput_)
    {
        snapCoveOutput_->showToast(
            QStringLiteral("%1 %2 s")
                .arg(snapCoveText(QStringLiteral("screenshot.toast.delayCountdown"),
                                  QStringLiteral("截图倒计时")))
                .arg(snapCoveDelayRemaining_),
            900);
    }
}

bool SnapCoveScreenshotPlugin::snapCoveSwitchShotHistoryToOverlay(qint64 recordId)
{
    if (recordId < 0 || !snapCoveOverlay_ || !snapCoveCapture_ || !snapCoveStarted_)
    {
        return false;
    }
    if (snapCoveLogger_)
    {
        snapCoveLogger_->info(QStringLiteral("翻历史切回全屏遮罩: 记录 #%1").arg(recordId));
    }
    QTimer::singleShot(0, qApp,
                       [this, recordId]
                       {
                           if (!snapCoveStarted_ || !snapCoveOverlay_ || !snapCoveCapture_)
                           {
                               return;
                           }
                           snapCoveKeepOverlayOnEditorClose_ = true;
                           if (snapCoveEditor_)
                           {
                               snapCoveEditor_->closeForSource(QStringLiteral("region"));
                               snapCoveEditor_->closeForSource(QStringLiteral("history"));
                           }
                           snapCoveKeepOverlayOnEditorClose_ = false;
                           snapCoveOverlay_->setOverlaysSuspended(false);
                           QString keepError;
                           if (snapCoveOverlay_->showShotHistoryFromKept(recordId, &keepError))
                           {
                               snapCoveRegionEditFlow_ = true;
                               return;
                           }
                           if (!keepError.isEmpty() && snapCoveLogger_)
                           {
                               snapCoveLogger_->info(
                                   QStringLiteral("保留遮罩直接翻历史不可用，回退重新进入选区: %1")
                                       .arg(keepError));
                           }
                           if (snapCoveOverlay_->isActive())
                           {
                               snapCoveOverlay_->dismissKeptOverlay();
                           }
                           if (snapCoveOverlay_->isActive())
                           {
                               return;
                           }
                           QTimer::singleShot(150, qApp,
                                              [this, recordId]
                                              {
                                                  if (!snapCoveStarted_ || !snapCoveCapture_)
                                                  {
                                                      return;
                                                  }
                                                  snapCovePendingShotRecordId_ = recordId;
                                                  snapCoveCaptureRegion();
                                                  if (snapCoveCapturePurpose_ !=
                                                      SnapCoveCapturePurpose::Region)
                                                  {
                                                      snapCovePendingShotRecordId_ = 0;
                                                  }
                                              });
                       });
    return true;
}

void SnapCoveScreenshotPlugin::snapCoveCancelDelayedCapture()
{
    if (snapCoveDelayTimer_)
    {
        snapCoveDelayTimer_->stop();
        snapCoveDelayTimer_->deleteLater();
        snapCoveDelayTimer_ = nullptr;
    }
    snapCoveDelayRemaining_ = 0;
    snapCoveDelayAction_ = nullptr;
}

void SnapCoveScreenshotPlugin::snapCoveStartCapture(SnapCoveCapturePurpose purpose,
                                                    const SnapCoveCaptureOptions& options)
{
    if (!snapCoveCapture_ || purpose == SnapCoveCapturePurpose::None ||
        snapCoveCapturePurpose_ != SnapCoveCapturePurpose::None)
    {
        return;
    }

    snapCoveCapturePurpose_ = purpose;
    if (snapCoveEvents_)
    {
        snapCoveEvents_->publish(QStringLiteral("snapcove.capture.session.started"));
    }
    const bool waitCursor = purpose == SnapCoveCapturePurpose::FullDesktop ||
                            purpose == SnapCoveCapturePurpose::CurrentScreen;
    QGuiApplication::setOverrideCursor(waitCursor ? Qt::WaitCursor : Qt::CrossCursor);
    snapCoveCaptureCursorSet_ = true;

    auto* watcher = new QFutureWatcher<SnapCoveCaptureTaskResult>();
    snapCoveCaptureWatcher_ = watcher;
    QObject::connect(watcher, &QFutureWatcherBase::finished, watcher,
                     [this, watcher]
                     {
                         const SnapCoveCaptureTaskResult result = watcher->result();
                         if (snapCoveCaptureWatcher_ == watcher)
                         {
                             snapCoveCaptureWatcher_ = nullptr;
                         }
                         watcher->deleteLater();
                         const SnapCoveCapturePurpose purpose = snapCoveCapturePurpose_;
                         snapCoveCapturePurpose_ = SnapCoveCapturePurpose::None;
                         if (snapCoveCaptureCursorSet_)
                         {
                             QGuiApplication::restoreOverrideCursor();
                             snapCoveCaptureCursorSet_ = false;
                         }
                         if (!snapCoveStarted_)
                         {
                             return;
                         }
                         snapCoveFinishCapture(purpose, result);
                     });

    auto* capture = snapCoveCapture_;
    watcher->setFuture(QtConcurrent::run(
        [capture, options]
        {
            SnapCoveCaptureTaskResult result;
            QElapsedTimer timer;
            timer.start();
            result.frames = capture->captureAll(options, &result.error);
            result.elapsedMs = timer.elapsed();
            return result;
        }));
}

void SnapCoveScreenshotPlugin::snapCoveCancelCapture()
{
    if (snapCoveCaptureWatcher_)
    {
        snapCoveCaptureWatcher_->disconnect();
        snapCoveCaptureWatcher_->waitForFinished();
        delete snapCoveCaptureWatcher_;
        snapCoveCaptureWatcher_ = nullptr;
    }
    snapCoveCapturePurpose_ = SnapCoveCapturePurpose::None;
    if (snapCoveCaptureCursorSet_)
    {
        QGuiApplication::restoreOverrideCursor();
        snapCoveCaptureCursorSet_ = false;
    }
}

void SnapCoveScreenshotPlugin::snapCoveFinishCapture(SnapCoveCapturePurpose purpose,
                                                     const SnapCoveCaptureTaskResult& result)
{
    const QVector<SnapCoveCaptureFrame>& frames = result.frames;
    const qint64 pendingShotRecordId = snapCovePendingShotRecordId_;
    snapCovePendingShotRecordId_ = 0;
    if (frames.isEmpty())
    {
        snapCoveOutput_->showError(
            snapCoveText(QStringLiteral("screenshot.error.title"), QStringLiteral("截图失败")),
            result.error);
        return;
    }

    if (purpose == SnapCoveCapturePurpose::Region)
    {
        if (!result.error.isEmpty())
        {
            snapCoveOutput_->showToast(
                snapCoveText(QStringLiteral("screenshot.toast.partialCapture"),
                             QStringLiteral("部分屏幕采集失败，结果可能不完整：%1"))
                    .arg(result.error),
                4000);
        }

        SnapCoveOverlayOptions overlayOptions = snapCoveBuildOverlayOptions();
        overlayOptions.includeCursor =
            snapCoveConfigValue(QStringLiteral("includeCursor")).toBool();
        overlayOptions.saveOnConfirm = false;
        overlayOptions.editOnConfirm = true;
        overlayOptions.confirmOnSelectionRelease = true;
        overlayOptions.keepSelectionVisible = true;
        snapCoveRegionEditFlow_ = true;
        overlayOptions.initialShotHistoryRecordId = pendingShotRecordId;
        overlayOptions.editOnInitialShotHistory = pendingShotRecordId > 0;

        QString overlayError;
        const bool started = snapCoveOverlay_->beginSelection(
            frames, overlayOptions, [this](const SnapCoveOverlayResult& overlayResult)
            { snapCoveHandleOverlayResult(overlayResult); }, &overlayError);
        if (!started)
        {
            snapCoveRegionEditFlow_ = false;
            snapCoveOutput_->showError(
                snapCoveText(QStringLiteral("screenshot.error.title"), QStringLiteral("截图失败")),
                overlayError);
            return;
        }

        snapCoveLogger_->info(QStringLiteral("区域截图已进入选区: 采集 %1ms, 屏幕 %2")
                                  .arg(result.elapsedMs)
                                  .arg(frames.size()));
        return;
    }

    if (!result.error.isEmpty())
    {
        snapCoveOutput_->showToast(
            snapCoveText(QStringLiteral("screenshot.toast.partialCapture"),
                         QStringLiteral("部分屏幕采集失败，结果可能不完整：%1"))
                .arg(result.error),
            4000);
    }

    if (purpose == SnapCoveCapturePurpose::FullDesktop)
    {
        QRect desktop;
        const QImage image = snapCoveComposeDesktop(frames, &desktop);
        if (image.isNull())
        {
            snapCoveOutput_->showError(
                snapCoveText(QStringLiteral("screenshot.error.title"), QStringLiteral("截图失败")),
                snapCoveText(QStringLiteral("screenshot.error.composeFailed"),
                             QStringLiteral("无法合成全屏图像")));
            return;
        }
        snapCovePendingSnapshot_.desktopImage = image;
        snapCovePendingSnapshot_.desktopOrigin = desktop.topLeft();
        snapCovePendingSnapshot_.selectionRect = QRect(QPoint(0, 0), image.size());
        snapCoveDeliverImage(image, QStringLiteral("fullscreen"));
        return;
    }

    if (purpose == SnapCoveCapturePurpose::CurrentScreen)
    {
        const QPoint cursor = snapCovePlatform_->cursorPositionPhysical();
        SnapCoveScreenInfo screen;
        if (!snapCovePlatform_->screenAtPhysical(cursor, &screen))
        {
            snapCoveOutput_->showError(
                snapCoveText(QStringLiteral("screenshot.error.title"), QStringLiteral("截图失败")),
                snapCoveText(QStringLiteral("screenshot.error.cursorScreenUnknown"),
                             QStringLiteral("无法确定光标所在屏幕")));
            return;
        }

        for (const SnapCoveCaptureFrame& frame : frames)
        {
            if (frame.screen.geometryPx == screen.geometryPx || frame.screen.name == screen.name)
            {
                snapCovePendingSnapshot_.desktopImage = frame.image;
                snapCovePendingSnapshot_.desktopOrigin = frame.screen.geometryPx.topLeft();
                snapCovePendingSnapshot_.selectionRect = QRect(QPoint(0, 0), frame.image.size());
                snapCoveDeliverImage(frame.image, QStringLiteral("current-screen"));
                return;
            }
        }

        snapCoveOutput_->showError(
            snapCoveText(QStringLiteral("screenshot.error.title"), QStringLiteral("截图失败")),
            snapCoveText(QStringLiteral("screenshot.error.currentScreenMissing"),
                         QStringLiteral("当前屏幕没有采集结果")));
        return;
    }

    if (purpose == SnapCoveCapturePurpose::Translate)
    {
        if (!result.error.isEmpty())
        {
            snapCoveOutput_->showToast(
                snapCoveText(QStringLiteral("screenshot.toast.partialCapture"),
                             QStringLiteral("部分屏幕采集失败，结果可能不完整：%1"))
                    .arg(result.error),
                4000);
        }

        const quint64 generation = snapCoveTranslateSelection_.begin();
        if (generation == 0)
        {
            if (snapCoveLogger_)
            {
                snapCoveLogger_->info(QStringLiteral("快捷截图翻译仍在等待选区，忽略重复启动"));
            }
            return;
        }

        const SnapCoveOverlayOptions overlayOptions =
            snapCoveScreenshotTranslateOverlayOptions(snapCoveBuildOverlayOptions());
        QString overlayError;
        const bool started = snapCoveOverlay_->beginSelection(
            frames, overlayOptions, [this, generation](const SnapCoveOverlayResult& overlayResult)
            { snapCoveHandleTranslateOverlayResult(generation, overlayResult); }, &overlayError);
        if (!started)
        {
            snapCoveTranslateSelection_.finish(generation);
            if (snapCoveLogger_)
            {
                snapCoveLogger_->warning(
                    QStringLiteral("快捷截图翻译无法打开遮罩: %1").arg(overlayError));
            }
            snapCoveOutput_->showError(
                snapCoveText(QStringLiteral("screenshot.error.title"), QStringLiteral("截图失败")),
                overlayError);
            return;
        }

        if (snapCoveLogger_)
        {
            snapCoveLogger_->info(QStringLiteral("快捷截图翻译已进入选区: 采集 %1ms, 屏幕 %2")
                                      .arg(result.elapsedMs)
                                      .arg(frames.size()));
        }
        return;
    }

    SnapCoveOverlayOptions overlayOptions = snapCoveBuildOverlayOptions();
    overlayOptions.includeCursor = false;
    overlayOptions.saveOnConfirm = false;
    overlayOptions.editOnConfirm = false;
    overlayOptions.confirmOnSelectionRelease = true;
    overlayOptions.keepSelectionVisible = false;
    overlayOptions.captureHistorySnapshot = false;
    snapCoveRegionEditFlow_ = false;
    snapCoveLongShotSelecting_ = true;

    QString overlayError;
    const bool started = snapCoveOverlay_->beginSelection(
        frames, overlayOptions,
        [this](const SnapCoveOverlayResult& overlayResult)
        {
            const bool forLongShot = snapCoveLongShotSelecting_;
            snapCoveLongShotSelecting_ = false;
            if (!forLongShot)
            {
                snapCoveHandleOverlayResult(overlayResult);
                return;
            }
            if (overlayResult.outcome == SnapCoveOverlayOutcome::Cancelled)
            {
                return;
            }
            if (overlayResult.selectionPhysical.width() < 8 ||
                overlayResult.selectionPhysical.height() < 8)
            {
                snapCoveOutput_->showToast(
                    snapCoveText(QStringLiteral("longshot.toast.tooSmall"),
                                 QStringLiteral("长截图选区太小，请重新框选")));
                return;
            }
            snapCoveBeginLongShot(overlayResult.selectionPhysical, overlayResult.selectionDip,
                                  overlayResult.screenDpr);
        },
        &overlayError);
    if (!started)
    {
        snapCoveLongShotSelecting_ = false;
        snapCoveOutput_->showError(
            snapCoveText(QStringLiteral("screenshot.error.title"), QStringLiteral("截图失败")),
            overlayError);
    }
}

void SnapCoveScreenshotPlugin::snapCoveCaptureRegion()
{
    if (!snapCoveStarted_ || !snapCoveCapture_ || !snapCoveOverlay_)
    {
        return;
    }
    if (snapCoveEditor_)
    {
        snapCoveEditor_->closeForSource(QStringLiteral("region"));
    }
    if (snapCoveOverlay_->isActive())
    {
        snapCoveOverlay_->dismissKeptOverlay();
    }
    if (snapCoveOverlay_->isActive())
    {
        return;
    }

    SnapCoveCaptureOptions options;
    options.includeCursor = snapCoveConfigValue(QStringLiteral("includeCursor")).toBool();
    snapCoveStartCapture(SnapCoveCapturePurpose::Region, options);
}

void SnapCoveScreenshotPlugin::snapCoveCaptureFullDesktop()
{
    if (!snapCoveStarted_ || !snapCoveCapture_ || !snapCoveOutput_)
    {
        return;
    }
    if (snapCoveOverlay_ && snapCoveOverlay_->isActive())
    {
        return;
    }

    SnapCoveCaptureOptions options;
    options.includeCursor = snapCoveConfigValue(QStringLiteral("includeCursor")).toBool();
    snapCoveStartCapture(SnapCoveCapturePurpose::FullDesktop, options);
}

void SnapCoveScreenshotPlugin::snapCoveCaptureCurrentScreen()
{
    if (!snapCoveStarted_ || !snapCoveCapture_ || !snapCoveOutput_ || !snapCovePlatform_)
    {
        return;
    }
    if (snapCoveOverlay_ && snapCoveOverlay_->isActive())
    {
        return;
    }

    SnapCoveCaptureOptions options;
    options.includeCursor = snapCoveConfigValue(QStringLiteral("includeCursor")).toBool();
    snapCoveStartCapture(SnapCoveCapturePurpose::CurrentScreen, options);
}

void SnapCoveScreenshotPlugin::snapCoveCaptureLongShot()
{
    if (!snapCoveStarted_ || !snapCoveCapture_ || !snapCoveOverlay_ || !snapCoveLongShot_)
    {
        return;
    }
    if (snapCoveLongShot_->isActive() || snapCoveOverlay_->isActive())
    {
        return;
    }

    SnapCoveCaptureOptions options;
    options.includeCursor = false;
    snapCoveStartCapture(SnapCoveCapturePurpose::LongShot, options);
}

void SnapCoveScreenshotPlugin::snapCoveCaptureTranslate()
{
    if (!snapCoveStarted_ || !snapCoveCapture_ || !snapCoveOverlay_)
    {
        return;
    }
    if (!snapCoveEvents_)
    {
        snapCoveOutput_->showError(
            snapCoveText(QStringLiteral("screenshot.error.title"), QStringLiteral("截图失败")),
            snapCoveText(QStringLiteral("translate.error.captureUnavailable"),
                         QStringLiteral("翻译事件服务不可用")));
        return;
    }
    if (!snapCoveCanStartTranslateCapture(true))
    {
        return;
    }

    SnapCoveCaptureOptions options;
    options.includeCursor = false;
    snapCoveStartCapture(SnapCoveCapturePurpose::Translate, options);
}

bool SnapCoveScreenshotPlugin::snapCoveCanStartTranslateCapture(bool clearStale)
{
    if (!snapCoveStarted_ || !snapCoveCapture_ || !snapCoveOverlay_ || !snapCoveEvents_)
    {
        return false;
    }
    if (snapCoveTranslateSelection_.active() && !snapCoveOverlay_->isActive())
    {
        if (!clearStale)
        {
            return false;
        }
        if (snapCoveLogger_)
        {
            snapCoveLogger_->warning(
                QStringLiteral("检测到失效的快捷截图翻译状态，已清理后重新准备"));
        }
        snapCoveTranslateSelection_.cancel();
    }
    if (snapCoveTranslateSelection_.active() || snapCoveLongShotSelecting_ ||
        snapCoveRegionEditFlow_ || snapCoveCapturePurpose_ != SnapCoveCapturePurpose::None ||
        snapCoveOverlay_->isActive() || (snapCoveLongShot_ && snapCoveLongShot_->isActive()) ||
        (snapCoveRecord_ && snapCoveRecord_->isActive()) ||
        (snapCoveDelayTimer_ && snapCoveDelayTimer_->isActive()))
    {
        if (snapCoveLogger_)
        {
            snapCoveLogger_->info(
                QStringLiteral("已有截图、翻译或录制任务进行中，忽略快捷截图翻译"));
        }
        return false;
    }
    return true;
}

void SnapCoveScreenshotPlugin::snapCoveHandleTranslateRetakeRequested(
    const QVariantMap& payload)
{
    const QString token = payload.value(QStringLiteral("token")).toString();
    const bool accepted = snapCoveCanStartTranslateCapture(true);
    if (accepted)
    {
        snapCoveCapturePurpose_ = SnapCoveCapturePurpose::Translate;
        QTimer::singleShot(
            0, qApp,
            [this]
            {
                if (!snapCoveStarted_ ||
                    snapCoveCapturePurpose_ != SnapCoveCapturePurpose::Translate)
                {
                    snapCoveCapturePurpose_ = SnapCoveCapturePurpose::None;
                    return;
                }
                snapCoveCapturePurpose_ = SnapCoveCapturePurpose::None;
                SnapCoveCaptureOptions options;
                options.includeCursor = false;
                snapCoveScheduleCapture([this] { snapCoveCaptureTranslate(); });
            });
    }
    if (snapCoveEvents_)
    {
        QVariantMap result;
        result.insert(QStringLiteral("token"), token);
        result.insert(QStringLiteral("accepted"), accepted);
        snapCoveEvents_->publish(QStringLiteral("snapcove.capture.translate.retake.result"),
                                 result);
    }
}

void SnapCoveScreenshotPlugin::snapCoveBeginRecord(const QRect& selectionPhysical,
                                                   const QRect& selectionDip, qreal dpr)
{
    if (!snapCoveRecord_)
    {
        return;
    }
    if (snapCoveRecord_->isActive())
    {
        return;
    }
    if (snapCoveOverlay_)
    {
        snapCoveOverlay_->dismissKeptOverlay();
        if (snapCoveOverlay_->isActive())
        {
            return;
        }
    }
    QString error;
    if (!snapCoveRecord_->begin(selectionPhysical, selectionDip, dpr, &error))
    {
        snapCoveOutput_->showError(
            snapCoveText(QStringLiteral("screenshot.error.title"), QStringLiteral("截图失败")),
            error);
        return;
    }
    if (snapCoveLogger_)
    {
        snapCoveLogger_->info(QStringLiteral("录屏已进入准备: 选区 %1x%2")
                                  .arg(selectionPhysical.width())
                                  .arg(selectionPhysical.height()));
    }
}

void SnapCoveScreenshotPlugin::snapCoveBeginLongShot(const QRect& selectionPhysical,
                                                     const QRect& selectionDip, qreal screenDpr)
{
    if (!snapCoveLongShot_ || !snapCoveOutput_)
    {
        return;
    }
    if (snapCoveLongShot_->isActive())
    {
        return;
    }
    if (snapCoveOverlay_)
    {
        snapCoveOverlay_->dismissKeptOverlay();
    }

    SnapCoveLongShotRequest request;
    request.selectionPhysical = selectionPhysical;
    request.selectionDip = selectionDip;
    request.screenDpr = screenDpr > 0.0 ? screenDpr : 1.0;
    request.autoScroll = snapCoveConfigValue(QStringLiteral("longShotAutoScroll"), false).toBool();
    request.scrollStepDip =
        std::clamp(snapCoveConfigValue(QStringLiteral("longShotScrollStep"), 120).toInt(), 20, 600);
    request.maxHeight = std::clamp(
        snapCoveConfigValue(QStringLiteral("longShotMaxHeight"), 20000).toInt(), 2000, 30000);
    request.horizontal = snapCoveConfigValue(QStringLiteral("longShotHorizontal"), false).toBool();
    request.autoCrop = snapCoveConfigValue(QStringLiteral("longShotAutoCrop"), false).toBool();
    const QStringList exclusionSpecs =
        snapCoveConfigValue(QStringLiteral("longShotExcludeRects"), QStringList()).toStringList();
    for (const QString& spec : exclusionSpecs)
    {
        const QStringList parts = spec.split(QLatin1Char(','));
        if (parts.size() != 4)
        {
            continue;
        }
        bool okX = false, okY = false, okW = false, okH = false;
        const int x = parts.at(0).trimmed().toInt(&okX);
        const int y = parts.at(1).trimmed().toInt(&okY);
        const int w = parts.at(2).trimmed().toInt(&okW);
        const int h = parts.at(3).trimmed().toInt(&okH);
        if (okX && okY && okW && okH && w > 0 && h > 0)
        {
            request.exclusionRects.append(QRect(x, y, w, h));
        }
    }

    QString longShotError;
    const bool started = snapCoveLongShot_->begin(
        request, [this](const SnapCoveLongShotResult& result)
        { snapCoveHandleLongShotResult(result); }, &longShotError);
    if (!started)
    {
        snapCoveOutput_->showError(
            snapCoveText(QStringLiteral("longshot.error.title"), QStringLiteral("长截图失败")),
            longShotError);
        return;
    }
    if (snapCoveLogger_)
    {
        snapCoveLogger_->info(
            QStringLiteral("长截图已启动: 选区 %1x%2 自动滚动=%3 方向=%4 自动裁剪=%5")
                .arg(selectionPhysical.width())
                .arg(selectionPhysical.height())
                .arg(request.autoScroll)
                .arg(request.horizontal ? QStringLiteral("横向") : QStringLiteral("纵向"))
                .arg(request.autoCrop));
    }
}

QString SnapCoveScreenshotPlugin::snapCoveLongShotQuickPath(const SnapCoveLongShotResult& result,
                                                            const QString& format) const
{
    if (!snapCoveConfig_)
    {
        return QString();
    }
    const auto value = [this](const char* key) { return snapCoveRawConfigValue(key); };

    QString directory = value(outputconfig::Directory).toString().trimmed();
    if (directory.isEmpty())
    {
        directory = snapCoveDefaultOutputDirectory();
    }
    const QString templateText = value(outputconfig::FilenameTemplate).toString();
    const QString conflictPolicy = value(outputconfig::ConflictPolicy).toString();

    SnapCoveFileNameContext context;
    context.timestamp = QDateTime::currentDateTime();
    context.sourceId = QStringLiteral("long-shot");
    context.width = result.pixelSize.width();
    context.height = result.pixelSize.height();

    QString pathError;
    const QString path = snapCoveResolveOutputPath(directory, templateText, format, conflictPolicy,
                                                   context, &pathError);
    if (path.isEmpty() && !pathError.isEmpty() && snapCoveOutput_)
    {
        snapCoveOutput_->showError(
            snapCoveText(QStringLiteral("screenshot.error.saveTitle"), QStringLiteral("保存失败")),
            pathError);
    }
    return path;
}

void SnapCoveScreenshotPlugin::snapCoveSaveLongShotFile(const SnapCoveLongShotResult& result)
{
    if (!snapCoveOutput_)
    {
        return;
    }
    const auto fail = [this](const QString& message)
    {
        snapCoveOutput_->showError(
            snapCoveText(QStringLiteral("screenshot.error.saveTitle"), QStringLiteral("保存失败")),
            message);
    };

    QString format = snapCoveRawConfigValue(outputconfig::Format).toString().trimmed().toLower();
    if (format.isEmpty())
    {
        format = QStringLiteral("png");
    }
    if (format == QStringLiteral("jpeg"))
    {
        format = QStringLiteral("jpg");
    }
    if (result.superLong && format == QStringLiteral("webp"))
    {
        format = QStringLiteral("png");
    }
    const int quality = snapCoveRawConfigValue(outputconfig::Quality, 90).toInt();

    QString path;
    if (snapCoveConfigBool(outputconfig::QuickSave))
    {
        path = snapCoveLongShotQuickPath(result, format);
        if (path.isEmpty())
        {
            fail(QStringLiteral("无法生成保存路径"));
            return;
        }
    }
    else
    {
        QString directory = snapCoveRawConfigValue(outputconfig::Directory).toString().trimmed();
        if (directory.isEmpty())
        {
            directory = snapCoveDefaultOutputDirectory();
        }
        QDir().mkpath(directory);
        const QString timestamp =
            QDateTime::currentDateTime().toString(QStringLiteral("yyyyMMdd_HHmmss"));
        QString initialPath =
            QDir(directory).filePath(QStringLiteral("SnapCove_%1.%2").arg(timestamp, format));

        const QString filter = snapCoveSaveImageFilter(snapCoveTranslation_);
        QString selectedFilter;
        path = QFileDialog::getSaveFileName(
            snapCoveContext_ ? snapCoveContext_->dialogParent() : nullptr,
            snapCoveText(QStringLiteral("output.save.title"), QStringLiteral("保存截图")),
            initialPath, filter, &selectedFilter);
        if (path.isEmpty())
        {
            return;
        }
        if (QFileInfo(path).suffix().isEmpty())
        {
            path += snapCoveSaveFilterSuffix(selectedFilter);
            format = QFileInfo(path).suffix().toLower();
        }
        else
        {
            const QString suffix = QFileInfo(path).suffix().toLower();
            if (suffix == QStringLiteral("png"))
            {
                format = QStringLiteral("png");
            }
            else if (suffix == QStringLiteral("jpg") || suffix == QStringLiteral("jpeg"))
            {
                format = QStringLiteral("jpg");
            }
            else if (suffix == QStringLiteral("webp"))
            {
                format = QStringLiteral("webp");
            }
        }
    }

    if (!snapCoveLongShotWriter_)
    {
        snapCoveLongShotWriter_ = std::make_unique<SnapCoveLongShotFileWriter>();
    }
    if (snapCoveLongShotWriter_->snapCoveIsBusy())
    {
        fail(QStringLiteral("上一张长图还在保存，请稍候"));
        return;
    }

    const SnapCoveLongShotResult snapshot = result;
    const bool canStream = static_cast<bool>(snapshot.exportToFile);
    if (!canStream && snapshot.image.isNull())
    {
        fail(QStringLiteral("长截图结果为空"));
        return;
    }

    const SnapCoveLongShotFileWriter::ExportFn exportFn =
        [snapshot, format, quality](const QString& target, QString* exportError)
    {
        if (snapshot.exportToFile)
        {
            return snapshot.exportToFile(target, exportError);
        }
        QImageWriter writer(target, format.toLatin1());
        writer.setQuality(qBound(1, quality, 100));
        if (!writer.write(snapshot.image))
        {
            if (exportError)
            {
                *exportError = writer.errorString();
            }
            return false;
        }
        return true;
    };

    snapCoveOutput_->showToast(
        snapCoveText(QStringLiteral("longshot.toast.saving"), QStringLiteral("正在保存长图…")),
        1200);

    const bool started = snapCoveLongShotWriter_->snapCoveStart(
        exportFn, path,
        [this, snapshot, format](bool ok, const QString& writtenPath, const QString& error)
        { snapCoveOnLongShotFileWritten(snapshot, format, ok, writtenPath, error); });
    if (!started)
    {
        fail(QStringLiteral("无法启动保存任务"));
    }
}

void SnapCoveScreenshotPlugin::snapCoveOnLongShotFileWritten(const SnapCoveLongShotResult& result,
                                                             const QString& format, bool ok,
                                                             const QString& writtenPath,
                                                             const QString& error)
{
    if (!snapCoveOutput_)
    {
        return;
    }
    QString path = writtenPath;
    QString saveError = error;

    if (!ok && format != QStringLiteral("png") && !path.isEmpty())
    {
        const QString pngPath = QFileInfo(path).absolutePath() + QLatin1Char('/') +
                                QFileInfo(path).completeBaseName() + QStringLiteral(".png");
        const SnapCoveLongShotResult snapshot = result;
        const SnapCoveLongShotFileWriter::ExportFn exportFn =
            [snapshot](const QString& target, QString* exportError)
        {
            if (!snapshot.exportToFile)
            {
                if (exportError)
                {
                    *exportError = QStringLiteral("长截图结果为空");
                }
                return false;
            }
            return snapshot.exportToFile(target, exportError);
        };
        if (snapCoveLongShotWriter_ &&
            snapCoveLongShotWriter_->snapCoveStart(
                exportFn, pngPath,
                [this, snapshot, pngPath](bool retried, const QString&, const QString& retryError)
                {
                    if (retried)
                    {
                        if (snapCoveLogger_)
                        {
                            snapCoveLogger_->info(
                                QStringLiteral("长截图按 PNG 重新保存: %1").arg(pngPath));
                        }
                        snapCoveOnLongShotFileWritten(snapshot, QStringLiteral("png"), true,
                                                      pngPath, QString());
                        return;
                    }
                    snapCoveOnLongShotFileWritten(snapshot, QStringLiteral("png"), false, pngPath,
                                                  retryError);
                }))
        {
            return;
        }
    }

    if (!ok)
    {
        snapCoveOutput_->showError(
            snapCoveText(QStringLiteral("screenshot.error.saveTitle"), QStringLiteral("保存失败")),
            saveError.isEmpty() ? QStringLiteral("保存长截图失败") : saveError);
        return;
    }

    if (!result.image.isNull())
    {
        snapCoveRecordHistory(result.image, QStringLiteral("long-shot"));
        if (snapCoveConfigBool(outputconfig::CopyAfterSave))
        {
            snapCoveCopyImage(result.image, QStringLiteral("long-shot"),
                              QStringLiteral("保存后复制(long-shot): %1").arg(path), false);
        }
    }
    if (snapCoveConfigBool(outputconfig::OpenFolderAfterSave))
    {
        QDesktopServices::openUrl(QUrl::fromLocalFile(QFileInfo(path).absolutePath()));
    }
    snapCoveOutput_->showToast(QStringLiteral("%1: %2").arg(
        snapCoveText(QStringLiteral("screenshot.toast.saved"), QStringLiteral("已保存")), path));
    if (snapCoveLogger_)
    {
        snapCoveLogger_->info(QStringLiteral("长截图完成(保存): %1 %2x%3 超长=%4")
                                  .arg(path)
                                  .arg(result.pixelSize.width())
                                  .arg(result.pixelSize.height())
                                  .arg(result.superLong));
    }
}

void SnapCoveScreenshotPlugin::snapCoveHandleLongShotResult(const SnapCoveLongShotResult& result)
{
    if (result.action == SnapCoveLongShotAction::Cancel)
    {
        if (!result.error.isEmpty() && snapCoveOutput_)
        {
            snapCoveOutput_->showError(
                snapCoveText(QStringLiteral("longshot.error.title"), QStringLiteral("长截图失败")),
                result.error);
        }
        return;
    }
    if (!snapCoveOutput_)
    {
        return;
    }

    const QString logSuffix = QStringLiteral("%1x%2 帧=%3")
                                  .arg(result.pixelSize.width())
                                  .arg(result.pixelSize.height())
                                  .arg(result.frameCount);

    const bool imageReady = !result.image.isNull();

    switch (result.action)
    {
    case SnapCoveLongShotAction::Copy:
        if (imageReady)
        {
            snapCoveCopyImage(result.image, QStringLiteral("long-shot"),
                              QStringLiteral("长截图完成(复制): ") + logSuffix);
            return;
        }
        snapCoveOutput_->showToast(
            snapCoveText(QStringLiteral("longshot.error.superLong"),
                         QStringLiteral("长图超过 29000 像素，只能保存为文件")));
        snapCoveSaveLongShotFile(result);
        return;
    case SnapCoveLongShotAction::Save:
        snapCoveSaveLongShotFile(result);
        return;
    case SnapCoveLongShotAction::Edit:
        if (imageReady && snapCoveOpenEditor(result.image, QStringLiteral("long-shot")))
        {
            if (snapCoveLogger_)
            {
                snapCoveLogger_->info(QStringLiteral("长截图完成(标注): ") + logSuffix);
            }
            return;
        }
        if (!imageReady)
        {
            snapCoveOutput_->showToast(
                snapCoveText(QStringLiteral("longshot.error.superLong"),
                             QStringLiteral("长图超过 29000 像素，只能保存为文件")));
            snapCoveSaveLongShotFile(result);
            return;
        }
        snapCoveCopyImage(result.image, QStringLiteral("long-shot"),
                          QStringLiteral("长截图完成(复制回退): ") + logSuffix);
        return;
    case SnapCoveLongShotAction::Cancel:
        break;
    }
}

void SnapCoveScreenshotPlugin::snapCoveHandleOverlayResult(const SnapCoveOverlayResult& result)
{
    const bool regionEdit = snapCoveRegionEditFlow_;
    snapCovePendingSnapshot_ = SnapCoveHistorySnapshot();

    if (result.outcome == SnapCoveOverlayOutcome::Cancelled)
    {
        snapCoveRegionEditFlow_ = false;
        if (!result.error.isEmpty() && snapCoveOutput_)
        {
            snapCoveOutput_->showError(
                snapCoveText(QStringLiteral("screenshot.error.title"), QStringLiteral("截图失败")),
                result.error);
        }
        return;
    }

    if (result.image.isNull())
    {
        if (snapCoveOutput_)
        {
            snapCoveOutput_->showError(
                snapCoveText(QStringLiteral("screenshot.error.title"), QStringLiteral("截图失败")),
                result.error);
        }
        return;
    }

    const QString logSuffix = QStringLiteral("%1x%2 后端=%3 总耗时=%4ms")
                                  .arg(result.image.width())
                                  .arg(result.image.height())
                                  .arg(result.backends.join(QLatin1Char(',')))
                                  .arg(result.elapsedMs);

    if (result.historyRecordId <= 0 && !result.desktopImage.isNull() &&
        !result.desktopGeometryPhysical.isEmpty() && !result.selectionPhysical.isEmpty())
    {
        snapCovePendingSnapshot_.desktopImage = result.desktopImage;
        snapCovePendingSnapshot_.desktopOrigin = result.desktopGeometryPhysical.topLeft();
        snapCovePendingSnapshot_.selectionRect =
            result.selectionPhysical.translated(-result.desktopGeometryPhysical.topLeft())
                .normalized()
                .intersected(QRect(QPoint(0, 0), result.desktopImage.size()));
    }

    if (result.outcome == SnapCoveOverlayOutcome::SaveRequested)
    {
        snapCoveRegionEditFlow_ = false;
        if (snapCoveOverlay_)
        {
            snapCoveOverlay_->dismissKeptOverlay();
        }
        snapCoveSaveImageWithDialog(result.image, QStringLiteral("region"));
        if (snapCoveLogger_)
        {
            snapCoveLogger_->info(QStringLiteral("区域截图完成(保存): ") + logSuffix);
        }
        return;
    }

    const QString mode = snapCoveAfterCaptureMode();
    if (!regionEdit && mode == QStringLiteral("save"))
    {
        snapCoveSaveImageWithDialog(result.image, QStringLiteral("region"));
        if (snapCoveLogger_)
        {
            snapCoveLogger_->info(QStringLiteral("区域截图完成(保存): ") + logSuffix);
        }
        return;
    }
    if (regionEdit || mode == QStringLiteral("edit"))
    {
        if (snapCoveOpenInlineEditor(result, QStringLiteral("region")))
        {
            snapCovePendingSnapshot_ = SnapCoveHistorySnapshot();
            snapCoveRegionEditFlow_ = false;
            if (snapCoveLogger_)
            {
                snapCoveLogger_->info(QStringLiteral("区域截图完成(内联标注): ") + logSuffix);
            }
            return;
        }
        snapCoveRegionEditFlow_ = false;
        if (result.selectionDip.isEmpty() &&
            snapCoveOpenEditor(result.image, QStringLiteral("region")))
        {
            if (snapCoveLogger_)
            {
                snapCoveLogger_->info(QStringLiteral("区域截图完成(标注): ") + logSuffix);
            }
            return;
        }
    }

    if (snapCoveOverlay_)
    {
        snapCoveOverlay_->dismissKeptOverlay();
    }
    snapCoveCopyImage(result.image, QStringLiteral("region"),
                      QStringLiteral("区域截图完成: ") + logSuffix, result.historyRecordId <= 0);
}

void SnapCoveScreenshotPlugin::snapCoveHandleTranslateOverlayResult(
    quint64 generation, const SnapCoveOverlayResult& result)
{
    if (!snapCoveTranslateSelection_.finish(generation))
    {
        if (snapCoveLogger_)
        {
            snapCoveLogger_->info(QStringLiteral("忽略已失效的快捷截图翻译选区回调"));
        }
        return;
    }
    if (snapCoveOverlay_ && snapCoveOverlay_->isActive())
    {
        snapCoveOverlay_->dismissKeptOverlay();
    }

    if (result.outcome == SnapCoveOverlayOutcome::Cancelled)
    {
        if (!result.error.isEmpty() && snapCoveOutput_)
        {
            snapCoveOutput_->showError(
                snapCoveText(QStringLiteral("screenshot.error.title"), QStringLiteral("截图失败")),
                result.error);
        }
        return;
    }
    if (result.image.isNull())
    {
        snapCoveOutput_->showError(
            snapCoveText(QStringLiteral("screenshot.error.title"), QStringLiteral("截图失败")),
            result.error.isEmpty()
                ? snapCoveText(QStringLiteral("translate.error.captureEmpty"),
                               QStringLiteral("快捷截图翻译未取得图像"))
                : result.error);
        return;
    }
    if (!snapCoveEvents_)
    {
        snapCoveOutput_->showError(
            snapCoveText(QStringLiteral("screenshot.error.title"), QStringLiteral("截图失败")),
            snapCoveText(QStringLiteral("translate.error.captureUnavailable"),
                         QStringLiteral("翻译事件服务不可用")));
        return;
    }

    const QVariantMap payload = snapCoveScreenshotTranslateImagePayload(result.image);
    snapCoveEvents_->publish(snapCoveTranslateImageRequestTopic(), payload);
    if (snapCoveLogger_)
    {
        snapCoveLogger_->info(QStringLiteral("快捷截图翻译已发布图像请求: %1x%2 后端=%3 耗时=%4ms")
                                  .arg(result.image.width())
                                  .arg(result.image.height())
                                  .arg(result.backends.join(QLatin1Char(',')))
                                  .arg(result.elapsedMs));
    }
}

bool SnapCoveScreenshotPlugin::snapCoveOpenInlineEditor(const SnapCoveOverlayResult& result,
                                                        const QString& source)
{
    if (!snapCoveEditor_ || result.image.isNull() || result.selectionDip.isEmpty())
    {
        if (snapCoveLogger_)
        {
            snapCoveLogger_->warning(
                QStringLiteral("内联标注不可用(%1): 编辑器=%2 图像=%3x%4 选区=%5")
                    .arg(source)
                    .arg(snapCoveEditor_ ? QStringLiteral("就绪") : QStringLiteral("缺失"))
                    .arg(result.image.width())
                    .arg(result.image.height())
                    .arg(result.selectionDip.isEmpty() ? QStringLiteral("空")
                                                       : QStringLiteral("有效")));
        }
        return false;
    }

    SnapCoveEditorRequest request;
    request.image = result.image;
    request.sourceId = source;
    request.inlineMode = true;
    request.inlineGeometryDip = result.selectionDip;
    request.screenDpr = result.screenDpr;
    snapCoveApplyShotHistoryOptions(request);
    request.shotHistorySwitchToOverlay = [this](qint64 recordId)
    { return snapCoveSwitchShotHistoryToOverlay(recordId); };

    SnapCoveOverlayServiceInterface* overlay = snapCoveOverlay_;
    snapCoveApplyLiveSelection(request, result, overlay);
    if (!request.liveSelection && !result.desktopImage.isNull() &&
        !result.desktopGeometryPhysical.isEmpty() && !result.selectionPhysical.isEmpty())
    {
        request.desktopImage = result.desktopImage;
        request.desktopGeometryPhysical = result.desktopGeometryPhysical;
        request.selectionPhysical = result.selectionPhysical;
        request.historySnapshot.desktopImage = result.desktopImage;
        request.historySnapshot.desktopOrigin = result.desktopGeometryPhysical.topLeft();
        request.historySnapshot.selectionRect =
            result.selectionPhysical.translated(-result.desktopGeometryPhysical.topLeft())
                .normalized()
                .intersected(QRect(QPoint(0, 0), result.desktopImage.size()));
    }
    if (result.historyRecordId > 0)
    {
        request.historyRecordId = result.historyRecordId;
        if (!result.historyAnnotationJson.isEmpty())
        {
            request.annotationJson = result.historyAnnotationJson;
        }
    }
    request.onClosed = [this, overlay]
    {
        if (snapCoveKeepOverlayOnEditorClose_)
        {
            return;
        }
        if (overlay)
        {
            overlay->dismissKeptOverlay();
        }
    };
    request.suspendInteractiveOverlays = [overlay]
    {
        if (overlay)
        {
            overlay->setOverlaysSuspended(true);
        }
    };
    request.resumeInteractiveOverlays = [overlay]
    {
        if (overlay)
        {
            overlay->setOverlaysSuspended(false);
        }
    };

    QString editorError;
    if (!snapCoveEditor_->openEditor(request, &editorError))
    {
        if (snapCoveLogger_)
        {
            snapCoveLogger_->warning(
                QStringLiteral("打开内联标注失败(%1): %2").arg(source, editorError));
        }
        if (overlay)
        {
            overlay->dismissKeptOverlay();
        }
        return false;
    }
    return true;
}

bool SnapCoveScreenshotPlugin::snapCoveOpenEditor(const QImage& image, const QString& source)
{
    if (!snapCoveEditor_ || image.isNull())
    {
        return false;
    }

    SnapCoveEditorRequest request;
    request.image = image;
    request.sourceId = source;
    request.historySnapshot = snapCovePendingSnapshot_;
    snapCoveApplyShotHistoryOptions(request);
    request.shotHistorySwitchToOverlay = [this](qint64 recordId)
    { return snapCoveSwitchShotHistoryToOverlay(recordId); };

    if (snapCoveOverlay_)
    {
        snapCoveOverlay_->dismissKeptOverlay();
    }

    QString editorError;
    if (!snapCoveEditor_->openEditor(request, &editorError))
    {
        if (snapCoveLogger_)
        {
            snapCoveLogger_->warning(
                QStringLiteral("打开标注编辑器失败(%1): %2").arg(source, editorError));
        }
        return false;
    }
    snapCovePendingSnapshot_ = SnapCoveHistorySnapshot();
    return true;
}

void SnapCoveScreenshotPlugin::snapCoveCopyImage(const QImage& image, const QString& source,
                                                 const QString& logContext, bool recordHistory)
{
    if (!snapCoveOutput_ || image.isNull())
    {
        return;
    }

    QString copyError;
    if (!snapCoveOutput_->copyImage(image, &copyError))
    {
        snapCovePendingSnapshot_ = SnapCoveHistorySnapshot();
        snapCoveOutput_->showError(
            snapCoveText(QStringLiteral("screenshot.error.copyTitle"), QStringLiteral("复制失败")),
            copyError);
        return;
    }
    if (recordHistory)
    {
        snapCoveRecordHistory(image, source);
    }
    snapCoveOutput_->showToast(QStringLiteral("%1 · %2 × %3")
                                   .arg(snapCoveText(QStringLiteral("screenshot.toast.copied"),
                                                     QStringLiteral("已复制到剪贴板")))
                                   .arg(image.width())
                                   .arg(image.height()));
    if (snapCoveLogger_)
    {
        snapCoveLogger_->info(logContext);
    }
}

void SnapCoveScreenshotPlugin::snapCoveDeliverImage(const QImage& image, const QString& source)
{
    if (image.isNull() || !snapCoveOutput_)
    {
        return;
    }

    const QString mode = snapCoveAfterCaptureMode();
    if (mode == QStringLiteral("save"))
    {
        snapCoveSaveImageWithDialog(image, source);
        return;
    }
    if (mode == QStringLiteral("edit") && snapCoveOpenEditor(image, source))
    {
        if (snapCoveLogger_)
        {
            snapCoveLogger_->info(QStringLiteral("截图完成(%1,标注): %2x%3")
                                      .arg(source)
                                      .arg(image.width())
                                      .arg(image.height()));
        }
        return;
    }

    snapCoveCopyImage(
        image, source,
        QStringLiteral("截图完成(%1): %2x%3").arg(source).arg(image.width()).arg(image.height()));

    if (snapCoveConfigBool(outputconfig::AutoSave))
    {
        QString savedPath;
        QString quickError;
        if (snapCoveQuickSaveImage(image, source, &savedPath, &quickError))
        {
            if (snapCoveOutput_)
            {
                snapCoveOutput_->showToast(
                    QStringLiteral("%1: %2").arg(
                        snapCoveText(QStringLiteral("screenshot.toast.autoSaved"),
                                     QStringLiteral("已自动保存")),
                        savedPath),
                    3500);
            }
        }
        else if (snapCoveLogger_)
        {
            snapCoveLogger_->warning(
                QStringLiteral("自动保存失败(%1): %2").arg(source, quickError));
        }
    }
}

QString SnapCoveScreenshotPlugin::snapCoveAfterCaptureMode() const
{
    if (!snapCoveConfig_ || !snapCoveContext_)
    {
        return QStringLiteral("copy");
    }
    return snapCoveConfigValue(QStringLiteral("afterCapture")).toString();
}

bool SnapCoveScreenshotPlugin::snapCoveSaveImageWithDialog(const QImage& image,
                                                           const QString& source)
{
    if (!snapCoveOutput_)
    {
        snapCovePendingSnapshot_ = SnapCoveHistorySnapshot();
        return false;
    }

    if (snapCoveConfigBool(outputconfig::QuickSave))
    {
        QString savedPath;
        QString quickError;
        if (!snapCoveQuickSaveImage(image, source, &savedPath, &quickError))
        {
            snapCovePendingSnapshot_ = SnapCoveHistorySnapshot();
            snapCoveOutput_->showError(snapCoveText(QStringLiteral("screenshot.error.saveTitle"),
                                                    QStringLiteral("保存失败")),
                                       quickError);
            return false;
        }
        snapCoveRecordHistory(image, source);
        snapCoveOutput_->showToast(QStringLiteral("%1: %2").arg(
            snapCoveText(QStringLiteral("screenshot.toast.saved"), QStringLiteral("已保存")),
            savedPath));
        return true;
    }

    QString savedPath;
    QString saveError;
    if (!snapCoveOutput_->saveImageWithDialog(
            image, snapCoveContext_ ? snapCoveContext_->dialogParent() : nullptr, QString(),
            &savedPath, &saveError))
    {
        snapCovePendingSnapshot_ = SnapCoveHistorySnapshot();
        snapCoveOutput_->showError(
            snapCoveText(QStringLiteral("screenshot.error.saveTitle"), QStringLiteral("保存失败")),
            saveError);
        return false;
    }
    if (!savedPath.isEmpty())
    {
        snapCoveRecordHistory(image, source);
        if (snapCoveConfigBool(outputconfig::CopyAfterSave))
        {
            snapCoveCopyImage(image, source,
                              QStringLiteral("保存后复制(%1): %2x%3")
                                  .arg(source)
                                  .arg(image.width())
                                  .arg(image.height()),
                              false);
        }
        snapCoveOutput_->showToast(QStringLiteral("%1: %2").arg(
            snapCoveText(QStringLiteral("screenshot.toast.saved"), QStringLiteral("已保存")),
            savedPath));
    }
    else
    {
        snapCovePendingSnapshot_ = SnapCoveHistorySnapshot();
    }
    return true;
}

bool SnapCoveScreenshotPlugin::snapCoveQuickSaveImage(const QImage& image, const QString& source,
                                                      QString* savedPath, QString* error)
{
    if (!snapCoveOutput_ || !snapCoveConfig_)
    {
        if (error)
        {
            *error = QStringLiteral("输出或配置服务不可用");
        }
        return false;
    }
    return ::snapcove::snapCoveQuickSaveImage(snapCoveOutput_, snapCoveConfig_, image, source,
                                              savedPath, error);
}

void SnapCoveScreenshotPlugin::snapCoveRecordHistory(const QImage& image, const QString& source)
{
    const SnapCoveHistorySnapshot snapshot =
        (source == QStringLiteral("region") || source == QStringLiteral("fullscreen") ||
         source == QStringLiteral("current-screen"))
            ? snapCovePendingSnapshot_
            : SnapCoveHistorySnapshot();
    snapCovePendingSnapshot_ = SnapCoveHistorySnapshot();
    if (!snapCoveHistory_ || image.isNull() || !snapCoveHistory_->isEnabled())
    {
        return;
    }
    if (!snapCoveRawConfigValue(outputconfig::AddToHistory, true).toBool())
    {
        return;
    }
    if (!snapCoveHistoryPool_)
    {
        snapCoveHistoryPool_ = new QThreadPool();
        snapCoveHistoryPool_->setMaxThreadCount(1);
    }
    SnapCoveHistoryServiceInterface* history = snapCoveHistory_;
    const QString historySource = source;
    (void)QtConcurrent::run(snapCoveHistoryPool_,
                            [history, image, historySource, snapshot]
                            {
                                if (!history || !history->isEnabled())
                                {
                                    return;
                                }
                                QString error;
                                const qint64 id = history->addRecord(image, historySource,
                                                                     QString(), snapshot, &error);
                                if (id == 0 && !error.isEmpty())
                                {
                                    qWarning() << "写入历史失败:" << historySource << error;
                                }
                            });
}

QVariant SnapCoveScreenshotPlugin::snapCoveConfigValue(const QString& key,
                                                       const QVariant& fallback) const
{
    if (!snapCoveConfig_ || !snapCoveContext_ || key.isEmpty())
    {
        return fallback;
    }
    return snapCoveConfig_->value(snapCoveContext_->configKey(key));
}

QVariant SnapCoveScreenshotPlugin::snapCoveRawConfigValue(const char* key,
                                                          const QVariant& fallback) const
{
    if (!snapCoveConfig_ || !key)
    {
        return fallback;
    }
    return snapCoveConfig_->value(QString::fromLatin1(key));
}

bool SnapCoveScreenshotPlugin::snapCoveConfigBool(const char* key) const
{
    return snapCoveRawConfigValue(key).toBool();
}

SnapCoveOverlayOptions SnapCoveScreenshotPlugin::snapCoveBuildOverlayOptions() const
{
    SnapCoveOverlayOptions options;
    options.showMagnifier = snapCoveConfigValue(QStringLiteral("showMagnifier")).toBool();
    options.showCrosshair = snapCoveConfigValue(QStringLiteral("showCrosshair")).toBool();
    options.showSizeInfo = snapCoveConfigValue(QStringLiteral("showSizeInfo")).toBool();
    options.magnifierZoom =
        std::clamp(snapCoveConfigValue(QStringLiteral("magnifierZoom")).toInt(), 2, 32);
    options.showMagnifierGrid = snapCoveConfigValue(QStringLiteral("showMagnifierGrid")).toBool();
    options.colorFormat =
        snapCoveColorFormatFromKey(snapCoveConfigValue(QStringLiteral("colorFormat")).toString());
    options.uiDetectMode =
        snapCoveUiDetectModeFromKey(snapCoveConfigValue(QStringLiteral("uiDetectMode")).toString());
    options.uiAutomationEnabled =
        snapCoveConfigValue(QStringLiteral("uiAutomationEnabled")).toBool();
    options.elementDetectionPadding =
        std::clamp(snapCoveConfigValue(QStringLiteral("elementDetectionPadding")).toInt(), 0, 24);
    options.allowSelectionHistoryBrowse =
        snapCoveConfigValue(QStringLiteral("allowSelectionHistoryBrowse"), true).toBool();
    options.historyAreasCount =
        std::clamp(snapCoveConfigValue(QStringLiteral("historyAreasCount"), 100).toInt(), 0, 200);
    if (snapCoveContext_ && snapCoveContext_->storage())
    {
        options.historyStorePath = QDir(snapCoveContext_->storage()->appDataDir())
                                       .filePath(QStringLiteral("selection-history.json"));
    }
    const QKeySequence prevKey = QKeySequence::fromString(
        snapCoveConfigValue(QStringLiteral("historyPrevKey"), QStringLiteral(",")).toString(),
        QKeySequence::PortableText);
    if (!prevKey.isEmpty())
    {
        options.historyPrevKey = prevKey;
    }
    const QKeySequence nextKey = QKeySequence::fromString(
        snapCoveConfigValue(QStringLiteral("historyNextKey"), QStringLiteral(".")).toString(),
        QKeySequence::PortableText);
    if (!nextKey.isEmpty())
    {
        options.historyNextKey = nextKey;
    }

    const int shotCount =
        std::clamp(snapCoveConfigValue(QStringLiteral("historyShotsCount"), 100).toInt(), 0, 1000);
    options.allowShotHistoryBrowse =
        shotCount > 0 && snapCoveHistory_ && snapCoveHistory_->isEnabled() &&
        snapCoveConfigValue(QStringLiteral("allowShotHistoryBrowse"), true).toBool();
    options.historyService = snapCoveHistory_;
    options.shotHistoryCount = shotCount > 0 ? shotCount : 100;
    options.captureHistorySnapshot =
        snapCoveHistory_ && snapCoveHistory_->isEnabled() &&
        snapCoveRawConfigValue(outputconfig::AddToHistory, true).toBool();
    const QKeySequence shotPrevKey = QKeySequence::fromString(
        snapCoveConfigValue(QStringLiteral("historyShotPrevKey"), QStringLiteral("[")).toString(),
        QKeySequence::PortableText);
    if (!shotPrevKey.isEmpty())
    {
        options.shotHistoryPrevKey = shotPrevKey;
    }
    const QKeySequence shotNextKey = QKeySequence::fromString(
        snapCoveConfigValue(QStringLiteral("historyShotNextKey"), QStringLiteral("]")).toString(),
        QKeySequence::PortableText);
    if (!shotNextKey.isEmpty())
    {
        options.shotHistoryNextKey = shotNextKey;
    }
    return options;
}

void SnapCoveScreenshotPlugin::snapCoveApplyShotHistoryOptions(SnapCoveEditorRequest& request) const
{
    request.allowShotHistoryBrowse =
        snapCoveHistory_ && snapCoveHistory_->isEnabled() &&
        snapCoveConfigValue(QStringLiteral("allowShotHistoryBrowse"), true).toBool();
    request.shotHistoryCount =
        std::clamp(snapCoveConfigValue(QStringLiteral("historyShotsCount"), 100).toInt(), 0, 1000);
    const QKeySequence prevKey = QKeySequence::fromString(
        snapCoveConfigValue(QStringLiteral("historyShotPrevKey"), QStringLiteral("[")).toString(),
        QKeySequence::PortableText);
    if (!prevKey.isEmpty())
    {
        request.shotHistoryPrevKey = prevKey;
    }
    const QKeySequence nextKey = QKeySequence::fromString(
        snapCoveConfigValue(QStringLiteral("historyShotNextKey"), QStringLiteral("]")).toString(),
        QKeySequence::PortableText);
    if (!nextKey.isEmpty())
    {
        request.shotHistoryNextKey = nextKey;
    }
}

QString SnapCoveScreenshotPlugin::snapCoveText(const QString& key, const QString& fallback) const
{
    return snapCoveTranslate(snapCoveTranslation_, key, fallback);
}

}

SNAPCOVE_REGISTER_STATIC_PLUGIN(SnapCoveScreenshotPlugin, snapcove::SnapCoveScreenshotPlugin)
