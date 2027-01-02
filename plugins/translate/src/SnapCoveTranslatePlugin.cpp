// @Author      ：幸运锦鲤
// @Time        : 2026-12-20
// @version     : C++
// @Update time : 2026-12-23
// @Description : 翻译插件入口与插件生命周期实现

#include <snapcove/SnapCoveTranslatePlugin.h>

#include <snapcove/SnapCoveActionRegistryInterface.h>
#include <snapcove/SnapCoveConfigServiceInterface.h>
#include <snapcove/SnapCoveConfigTypes.h>
#include <snapcove/SnapCoveEventBusInterface.h>
#if defined(Q_OS_LINUX)
#include <snapcove/SnapCoveLinuxSession.h>
#endif
#include <snapcove/SnapCoveLoggerInterface.h>
#include <snapcove/SnapCoveOcrService.h>
#include <snapcove/SnapCovePluginContext.h>
#include <snapcove/SnapCoveStaticPluginRegistry.h>
#include <snapcove/SnapCoveTranslateHost.h>
#include <snapcove/SnapCoveTranslateService.h>
#include <snapcove/SnapCoveTranslateWindow.h>
#include <snapcove/SnapCoveTranslateWindowPlacement.h>
#include <snapcove/SnapCoveTranslationInterface.h>

#include <QCursor>
#include <QGuiApplication>
#include <QScreen>
#include <QTimer>
#include <QUuid>
#include <QVariant>

namespace snapcove
{

namespace
{

SnapCoveConfigItemSchema snapCoveTranslateConfig(const QString& key, SnapCoveConfigType type,
                                                 const QString& group, const QString& labelKey,
                                                 const QVariant& defaultValue,
                                                 const QString& descriptionKey = {})
{
    SnapCoveConfigItemSchema item =
        snapCoveConfigItem(key, type, QStringLiteral("translation"), group, labelKey, defaultValue);
    item.descriptionKey = descriptionKey;
    return item;
}

SnapCoveConfigItemSchema snapCoveTranslateEnum(const QString& key, const QString& group,
                                               const QString& labelKey, const QStringList& options,
                                               const QString& defaultValue,
                                               const QString& descriptionKey = {})
{
    SnapCoveConfigItemSchema item = snapCoveTranslateConfig(key, SnapCoveConfigType::Enum, group,
                                                            labelKey, defaultValue, descriptionKey);
    item.constraints.insert(QStringLiteral("options"), options);
    return item;
}

SnapCoveConfigItemSchema snapCoveTranslateSecret(const QString& key, const QString& group,
                                                 const QString& labelKey,
                                                 const QString& descriptionKey = {})
{
    SnapCoveConfigItemSchema item = snapCoveTranslateConfig(key, SnapCoveConfigType::String, group,
                                                            labelKey, QString(), descriptionKey);
    item.widget = QStringLiteral("password");
    item.constraints.insert(QStringLiteral("secret"), true);
    return item;
}

void snapCovePlaceWindowOnCursorScreen(SnapCoveTranslateWindow* window)
{
    if (!window)
    {
        return;
    }
    const QList<QScreen*> screens = QGuiApplication::screens();
    QList<QRect> screenGeometries;
    QList<QRect> availableGeometries;
    screenGeometries.reserve(screens.size());
    availableGeometries.reserve(screens.size());
    int primaryIndex = 0;
    const QScreen* primary = QGuiApplication::primaryScreen();
    for (int index = 0; index < screens.size(); ++index)
    {
        screenGeometries.append(screens.at(index)->geometry());
        availableGeometries.append(screens.at(index)->availableGeometry());
        if (screens.at(index) == primary)
        {
            primaryIndex = index;
        }
    }
    const QPoint target = snapCoveCenteredWindowPosition(
        window->size(), QCursor::pos(), screenGeometries, availableGeometries, primaryIndex);
    if (window->snapCoveIsHosted())
    {
        window->snapCoveSetGlobalGeometry(QRect(target, window->size()));
    }
    else
    {
        window->move(target);
    }
}

} // namespace

SnapCoveTranslatePlugin::~SnapCoveTranslatePlugin()
{
    shutdown();
}

SnapCovePluginManifest SnapCoveTranslatePlugin::staticManifest()
{
    SnapCovePluginManifest manifest;
    manifest.id = QStringLiteral("com.snapcove.translate");
    manifest.name = QStringLiteral("SnapCove Translate");
    manifest.version = QStringLiteral("1.0.0");
    manifest.apiVersion = SNAPCOVE_PLUGIN_API_VERSION;
    manifest.minAppVersion = QStringLiteral("0.1.0");
    manifest.capabilities = {QStringLiteral("translate"), QStringLiteral("ocr")};
    return manifest;
}

bool SnapCoveTranslatePlugin::initialize(SnapCovePluginContext* context, QString* error)
{
    if (!context || !context->config() || !context->actions() || !context->events() ||
        !context->translation())
    {
        if (error)
        {
            *error = QStringLiteral("翻译插件缺少必需服务");
        }
        return false;
    }
    snapCoveContext_ = context;
    snapCoveService_ = new SnapCoveTranslateService(context->config());
    QObject::connect(
        snapCoveService_, &SnapCoveTranslateService::snapCoveFinished, snapCoveService_,
        [this](const SnapCoveTranslateResult& result)
        { snapCoveHandleInlineServiceFinished(result); });

    if (!snapCoveRegisterConfig(error) || !snapCoveRegisterActions(error))
    {
        return false;
    }

    snapCoveImageSubscription_ = context->events()->subscribe(
        QStringLiteral("snapcove.translate.image.requested"),
        [this](const SnapCoveEvent& event) { snapCoveHandleImageRequested(event.payload); });
    snapCoveTextSubscription_ = context->events()->subscribe(
        QStringLiteral("snapcove.translate.text.requested"),
        [this](const SnapCoveEvent& event) { snapCoveHandleTextRequested(event.payload); });
    snapCoveRetakeResultSubscription_ = context->events()->subscribe(
        QStringLiteral("snapcove.capture.translate.retake.result"),
        [this](const SnapCoveEvent& event) { snapCoveHandleRetakeResult(event.payload); });
    snapCoveCaptureSessionSubscription_ = context->events()->subscribe(
        QStringLiteral("snapcove.capture.session.started"),
        [this](const SnapCoveEvent& event)
        { snapCoveHandleCaptureSessionStarted(event.payload); });
    snapCoveConfigObserver_ = context->config()->addObserver(
        [this](const QString& key, const QVariant&)
        {
            if (key.startsWith(QStringLiteral("snapcove.translate.")))
            {
                snapCoveReloadWindows();
            }
        });

    if (context->logger())
    {
        context->logger()->info(QStringLiteral("翻译插件初始化完成"));
    }
    return true;
}

bool SnapCoveTranslatePlugin::start(QString* error)
{
    Q_UNUSED(error)
    snapCoveStarted_ = true;
    return true;
}

bool SnapCoveTranslatePlugin::stop(QString* error)
{
    Q_UNUSED(error)
    snapCoveStarted_ = false;
    const QStringList pendingInline = snapCoveInlineRequests_.keys();
    for (const QString& requestId : pendingInline)
    {
        snapCoveFinishInlineTranslation(
            requestId, false, QImage(),
            snapCoveText(QStringLiteral("translate.error.serviceUnavailable"),
                         QStringLiteral("翻译服务不可用")));
    }
    if (snapCoveService_)
    {
        snapCoveService_->snapCoveCancelAll();
    }
    if (snapCoveOcrService_)
    {
        snapCoveOcrService_->snapCoveCancelAll();
    }
    return true;
}

void SnapCoveTranslatePlugin::shutdown() noexcept
{
    try
    {
        snapCoveStarted_ = false;
        if (snapCoveContext_)
        {
            if (snapCoveImageSubscription_ >= 0 && snapCoveContext_->events())
            {
                snapCoveContext_->events()->unsubscribe(snapCoveImageSubscription_);
            }
            if (snapCoveTextSubscription_ >= 0 && snapCoveContext_->events())
            {
                snapCoveContext_->events()->unsubscribe(snapCoveTextSubscription_);
            }
            if (snapCoveRetakeResultSubscription_ >= 0 && snapCoveContext_->events())
            {
                snapCoveContext_->events()->unsubscribe(snapCoveRetakeResultSubscription_);
            }
            if (snapCoveCaptureSessionSubscription_ >= 0 && snapCoveContext_->events())
            {
                snapCoveContext_->events()->unsubscribe(snapCoveCaptureSessionSubscription_);
            }
            if (snapCoveConfigObserver_ >= 0 && snapCoveContext_->config())
            {
                snapCoveContext_->config()->removeObserver(snapCoveConfigObserver_);
            }
        }
        snapCoveImageSubscription_ = -1;
        snapCoveTextSubscription_ = -1;
        snapCoveRetakeResultSubscription_ = -1;
        snapCoveCaptureSessionSubscription_ = -1;
        snapCoveConfigObserver_ = -1;
        if (snapCoveTextWindow_)
        {
            auto* window = snapCoveTextWindow_.data();
            snapCoveTextWindow_.clear();
            window->close();
            delete window;
        }
        const QHash<QString, QPointer<SnapCoveTranslateWindow>> windows = snapCoveImageWindows_;
        for (const QPointer<SnapCoveTranslateWindow>& window : windows)
        {
            if (window)
            {
                window->close();
                delete window.data();
            }
        }
        snapCoveImageWindows_.clear();
        snapCoveImageWindowOrder_.clear();
        qDeleteAll(snapCoveTranslateHosts_);
        snapCoveTranslateHosts_.clear();
        snapCoveInlineRequests_.clear();
        snapCoveInlineServiceRequests_.clear();
        snapCoveInlineOcrJobs_.clear();
        delete snapCoveService_;
        snapCoveService_ = nullptr;
        delete snapCoveOcrService_;
        snapCoveOcrService_ = nullptr;
        snapCoveContext_ = nullptr;
    }
    catch (...)
    {
    }
}

bool SnapCoveTranslatePlugin::snapCoveRegisterConfig(QString* error)
{
    QVector<SnapCoveConfigItemSchema> items;
    const QString generalGroup = QStringLiteral("translateAConnection");
    const QString youdaoGroup = QStringLiteral("translateBYoudao");
    const QString baiduGroup = QStringLiteral("translateCBaidu");
    const QString cloudGroup = QStringLiteral("translateDCloud");
    const QStringList providers = {QStringLiteral("youdao"), QStringLiteral("baidu"),
                                   QStringLiteral("selfHosted")};
    const QStringList languageCodes = {
        QStringLiteral("auto"), QStringLiteral("zh-CN"), QStringLiteral("zh-TW"),
        QStringLiteral("en"),   QStringLiteral("ja"),    QStringLiteral("ko"),
        QStringLiteral("fr"),   QStringLiteral("de"),    QStringLiteral("es"),
        QStringLiteral("ru"),   QStringLiteral("pt"),    QStringLiteral("it"),
        QStringLiteral("ar"),   QStringLiteral("th"),    QStringLiteral("vi")};
    items.append(snapCoveTranslateEnum(QString::fromLatin1(translateconfig::Provider), generalGroup,
                                       QStringLiteral("translate.config.provider"), providers,
                                       QStringLiteral("youdao"),
                                       QStringLiteral("translate.config.provider.description")));
    items.append(snapCoveTranslateEnum(
        QString::fromLatin1(translateconfig::ScreenshotMode), generalGroup,
        QStringLiteral("translate.config.screenshotMode"),
        {QStringLiteral("layout"), QStringLiteral("text")}, QStringLiteral("text"),
        QStringLiteral("translate.config.screenshotMode.description")));
    items.append(snapCoveTranslateEnum(
        QString::fromLatin1(translateconfig::SourceLanguage), generalGroup,
        QStringLiteral("translate.config.sourceLanguage"), languageCodes, QStringLiteral("auto")));
    items.append(snapCoveTranslateEnum(QString::fromLatin1(translateconfig::TargetLanguage),
                                       generalGroup,
                                       QStringLiteral("translate.config.targetLanguage"),
                                       languageCodes, QStringLiteral("auto")));
    items.append(snapCoveTranslateEnum(
        QString::fromLatin1(translateconfig::Scene), generalGroup,
        QStringLiteral("translate.config.scene"),
        {QStringLiteral("general"), QStringLiteral("web"), QStringLiteral("document"),
         QStringLiteral("code"), QStringLiteral("medical")},
        QStringLiteral("general"), QStringLiteral("translate.config.scene.description")));
    items.append(snapCoveTranslateConfig(
        QString::fromLatin1(translateconfig::AutoTranslate), SnapCoveConfigType::Bool, generalGroup,
        QStringLiteral("translate.config.autoTranslate"), true,
        QStringLiteral("translate.config.autoTranslate.description")));
    SnapCoveConfigItemSchema timeout = snapCoveTranslateConfig(
        QString::fromLatin1(translateconfig::TimeoutSeconds), SnapCoveConfigType::Int, generalGroup,
        QStringLiteral("translate.config.timeout"), 60,
        QStringLiteral("translate.config.timeout.description"));
    timeout.constraints.insert(QStringLiteral("min"), 5);
    timeout.constraints.insert(QStringLiteral("max"), 180);
    items.append(timeout);

    SnapCoveConfigItemSchema youdaoBaseUrl =
        snapCoveTranslateConfig(QString::fromLatin1(translateconfig::YoudaoBaseUrl),
                                SnapCoveConfigType::String, youdaoGroup,
                                QStringLiteral("translate.config.baseUrl"),
                                QStringLiteral("https://openapi.youdao.com"));
    youdaoBaseUrl.widget = QStringLiteral("hidden");
    items.append(youdaoBaseUrl);
    items.append(snapCoveTranslateConfig(
        QString::fromLatin1(translateconfig::YoudaoAppKey), SnapCoveConfigType::String, youdaoGroup,
        QStringLiteral("translate.config.youdaoAppKey"), QString()));
    items.append(snapCoveTranslateSecret(QString::fromLatin1(translateconfig::YoudaoAppSecret),
                                         youdaoGroup,
                                         QStringLiteral("translate.config.youdaoAppSecret"),
                                         QStringLiteral("translate.config.secret.description")));

    SnapCoveConfigItemSchema baiduBaseUrl =
        snapCoveTranslateConfig(QString::fromLatin1(translateconfig::BaiduBaseUrl),
                                SnapCoveConfigType::String, baiduGroup,
                                QStringLiteral("translate.config.baseUrl"),
                                QStringLiteral("https://fanyi-api.baidu.com"));
    baiduBaseUrl.widget = QStringLiteral("hidden");
    items.append(baiduBaseUrl);
    items.append(snapCoveTranslateConfig(QString::fromLatin1(translateconfig::BaiduAppId),
                                         SnapCoveConfigType::String, baiduGroup,
                                         QStringLiteral("translate.config.baiduAppId"), QString()));
    items.append(snapCoveTranslateSecret(QString::fromLatin1(translateconfig::BaiduAppSecret),
                                         baiduGroup,
                                         QStringLiteral("translate.config.baiduAppSecret"),
                                         QStringLiteral("translate.config.secret.description")));

    items.append(snapCoveTranslateConfig(
        QString::fromLatin1(translateconfig::CloudBaseUrl), SnapCoveConfigType::String, cloudGroup,
        QStringLiteral("translate.config.baseUrl"), QString(),
        QStringLiteral("translate.config.cloudBaseUrl.description")));
    items.append(snapCoveTranslateEnum(
        QString::fromLatin1(translateconfig::CloudProvider), cloudGroup,
        QStringLiteral("translate.config.cloudProvider"),
        {QStringLiteral("default"), QStringLiteral("youdao"), QStringLiteral("baidu"),
         QStringLiteral("ai")},
        QStringLiteral("default"), QStringLiteral("translate.config.cloudProvider.description")));
    items.append(snapCoveTranslateConfig(QString::fromLatin1(translateconfig::CloudEmail),
                                         SnapCoveConfigType::String, cloudGroup,
                                         QStringLiteral("translate.config.cloudEmail"), QString()));
    items.append(
        snapCoveTranslateSecret(QString::fromLatin1(translateconfig::CloudPassword), cloudGroup,
                                QStringLiteral("translate.config.cloudPassword"),
                                QStringLiteral("translate.config.cloudCredential.description")));
    items.append(
        snapCoveTranslateSecret(QString::fromLatin1(translateconfig::CloudAccessToken), cloudGroup,
                                QStringLiteral("translate.config.cloudAccessToken"),
                                QStringLiteral("translate.config.cloudCredential.description")));

    return snapCoveContext_->config()->registerSchema(items, error);
}

bool SnapCoveTranslatePlugin::snapCoveRegisterActions(QString* error)
{
    SnapCoveActionDescriptor textAction;
    textAction.id = QStringLiteral("snapcove.translate.text");
    textAction.titleKey = QStringLiteral("translate.action.text");
    textAction.categoryKey = QStringLiteral("translate.category");
    textAction.defaultShortcuts = {QKeySequence(QStringLiteral("Ctrl+Alt+Q"))};
    textAction.scope = SnapCoveActionScope::Global;
    textAction.order = 37;
    textAction.handler = [this](const SnapCoveActionContext&) { snapCoveOpenTextWindow(); };
    return snapCoveContext_->actions()->registerAction(textAction, error);
}

void SnapCoveTranslatePlugin::snapCoveOpenTextWindow(const QString& initialText, bool focus,
                                                     bool stayOnTop)
{
    if (!snapCoveService_)
    {
        return;
    }
    if (!snapCoveTextWindow_)
    {
        QWidget* hostWidget = nullptr;
#if defined(Q_OS_LINUX)
        if (snapCoveIsWaylandSession())
        {
            QScreen* screen = QGuiApplication::screenAt(QCursor::pos());
            if (!screen)
            {
                screen = QGuiApplication::primaryScreen();
            }
            if (screen)
            {
                hostWidget = snapCoveTranslateHostForGeometry(screen->geometry());
            }
        }
#endif
        snapCoveTextWindow_ = new SnapCoveTranslateWindow(
            snapCoveService_, snapCoveOcrService_, snapCoveContext_->config(),
            snapCoveContext_->translation(), SnapCoveTranslateWindow::Mode::Text, hostWidget);
        snapCoveTextWindow_->snapCoveSetOpenSettingsCallback([this] { snapCoveTriggerSettings(); });
        QObject::connect(snapCoveTextWindow_, &QObject::destroyed, snapCoveTextWindow_,
                         [this] { snapCoveTextWindow_.clear(); });
    }
    if (!initialText.isEmpty())
    {
        snapCoveTextWindow_->snapCoveSetText(initialText, focus);
    }
    snapCoveTextWindow_->snapCoveSetStayOnTop(stayOnTop);
    snapCovePlaceWindowOnCursorScreen(snapCoveTextWindow_);
    snapCoveTextWindow_->show();
    if (auto* host = qobject_cast<SnapCoveTranslateHost*>(snapCoveTextWindow_->parentWidget()))
    {
        host->snapCoveRefreshMask();
    }
    snapCoveTextWindow_->raise();
    snapCoveTextWindow_->activateWindow();
    if (focus)
    {
        snapCoveTextWindow_->snapCoveActivateSource();
    }
}

void SnapCoveTranslatePlugin::snapCoveOpenImageWindow(const QImage& image, const QString& source)
{
    if (!snapCoveService_ || image.isNull())
    {
        return;
    }
    snapCoveEnsureOcrService();
    QWidget* hostWidget = nullptr;
#if defined(Q_OS_LINUX)
    if (snapCoveIsWaylandSession())
    {
        QScreen* screen = QGuiApplication::screenAt(QCursor::pos());
        if (!screen)
        {
            screen = QGuiApplication::primaryScreen();
        }
        if (screen)
        {
            hostWidget = snapCoveTranslateHostForGeometry(screen->geometry());
        }
    }
#endif
    auto* window = new SnapCoveTranslateWindow(
        snapCoveService_, snapCoveOcrService_, snapCoveContext_->config(),
        snapCoveContext_->translation(), SnapCoveTranslateWindow::Mode::Image, hostWidget);
    window->setProperty("snapCoveCaptureChrome",
                        snapCoveContext_->overlay() && snapCoveContext_->overlay()->isActive());
    const QString id = QUuid::createUuid().toString(QUuid::WithoutBraces);
    window->setProperty("snapCoveTranslationSource", source);
    window->snapCoveSetOpenSettingsCallback([this] { snapCoveTriggerSettings(); });
    window->snapCoveSetRetakeCallback([this] { return snapCoveTriggerCapture(); });
    window->snapCoveSetImage(image);
    snapCoveImageWindows_.insert(id, window);
    snapCoveImageWindowOrder_.append(id);
    QObject::connect(window, &QObject::destroyed, window,
                     [this, id]
                     {
                         snapCoveImageWindows_.remove(id);
                         snapCoveImageWindowOrder_.removeAll(id);
                     });
    snapCovePlaceWindowOnCursorScreen(window);
    window->show();
    if (auto* host = qobject_cast<SnapCoveTranslateHost*>(window->parentWidget()))
    {
        host->snapCoveRefreshMask();
    }
    window->raise();
    window->activateWindow();
    window->snapCoveStartImageTranslation();
}

void SnapCoveTranslatePlugin::snapCoveEnsureOcrService()
{
    if (snapCoveOcrService_ || !snapCoveContext_ || !snapCoveContext_->config())
    {
        return;
    }
    snapCoveOcrService_ = new SnapCoveOcrService();
    SnapCoveOcrEngineSettings ocrSettings;
    ocrSettings.modelDirectory = snapCoveOcrDefaultModelDirectory();
    const QString pinPrefix = QStringLiteral("snapcove.plugins.com.snapcove.pin.");
    ocrSettings.detLimitSideLen =
        snapCoveConfigValue(snapCoveContext_->config(),
                            pinPrefix + QStringLiteral("ocrDetLimit"), 2000)
            .toInt();
    ocrSettings.minConfidence = static_cast<float>(
        snapCoveConfigValue(snapCoveContext_->config(),
                            pinPrefix + QStringLiteral("ocrConfidence"), 0.5)
            .toDouble());
    ocrSettings.invertDarkImages =
        snapCoveConfigValue(snapCoveContext_->config(),
                            pinPrefix + QStringLiteral("ocrInvertDark"), true)
            .toBool();
    snapCoveOcrService_->snapCoveSetSettings(ocrSettings);
    QObject::connect(
        snapCoveOcrService_, &SnapCoveOcrService::snapCoveFinished, snapCoveOcrService_,
        [this](const QString& jobId, quint64 generation, const SnapCoveOcrResult& result)
        { snapCoveHandleInlineOcrFinished(jobId, generation, result); });
    QObject::connect(
        snapCoveOcrService_, &SnapCoveOcrService::snapCoveFailed, snapCoveOcrService_,
        [this](const QString& jobId, quint64 generation, const QString& error)
        { snapCoveHandleInlineOcrFailed(jobId, generation, error); });
    QObject::connect(
        snapCoveOcrService_, &SnapCoveOcrService::snapCoveCanceled, snapCoveOcrService_,
        [this](const QString& jobId, quint64 generation)
        {
            snapCoveHandleInlineOcrFailed(
                jobId, generation,
                snapCoveText(QStringLiteral("translate.error.ocrCanceled"),
                             QStringLiteral("文字识别已取消")));
        });
}

void SnapCoveTranslatePlugin::snapCoveHandleImageRequested(const QVariantMap& payload)
{
    if (!snapCoveStarted_)
    {
        return;
    }
    QImage image = payload.value(QStringLiteral("image")).value<QImage>();
    if (image.isNull())
    {
        image = payload.value(QStringLiteral("sourceImage")).value<QImage>();
    }
    const QString source = payload.value(QStringLiteral("source")).toString();
    if (payload.value(QStringLiteral("inline")).toBool())
    {
        const QString requestId = payload.value(QStringLiteral("requestId")).toString().trimmed();
        if (requestId.isEmpty())
        {
            if (snapCoveContext_ && snapCoveContext_->logger())
            {
                snapCoveContext_->logger()->warning(
                    QStringLiteral("内联翻译请求缺少 requestId"));
            }
            return;
        }
        snapCoveStartInlineTranslation(requestId, image, source, payload);
        return;
    }
    snapCoveOpenImageWindow(image, source);
}

void SnapCoveTranslatePlugin::snapCovePublishInlineResult(const QString& requestId,
                                                          const QString& source, bool ok,
                                                          const QImage& image, const QString& error)
{
    if (requestId.isEmpty() || !snapCoveContext_ || !snapCoveContext_->events())
    {
        return;
    }
    const bool success = ok && !image.isNull();
    QVariantMap payload;
    payload.insert(QStringLiteral("requestId"), requestId);
    payload.insert(QStringLiteral("ok"), success);
    payload.insert(QStringLiteral("source"), source);
    if (success)
    {
        payload.insert(QStringLiteral("image"), QVariant::fromValue(image));
    }
    const QString message = error.trimmed();
    if (!message.isEmpty())
    {
        payload.insert(QStringLiteral("error"), message);
    }
    if (snapCoveContext_->logger())
    {
        if (success)
        {
            snapCoveContext_->logger()->info(
                QStringLiteral("内联翻译完成: %1x%2").arg(image.width()).arg(image.height()));
        }
        else
        {
            snapCoveContext_->logger()->warning(
                QStringLiteral("内联翻译失败: %1").arg(message));
        }
    }
    snapCoveContext_->events()->publish(snapCoveTranslateImageResultTopic(), payload);
}

void SnapCoveTranslatePlugin::snapCoveCancelInlineRequest(const QString& requestId)
{
    auto it = snapCoveInlineRequests_.find(requestId);
    if (it == snapCoveInlineRequests_.end())
    {
        return;
    }
    const SnapCoveInlineTranslation state = it.value();
    snapCoveInlineRequests_.erase(it);
    if (!state.ocrJobId.isEmpty())
    {
        snapCoveInlineOcrJobs_.remove(state.ocrJobId);
    }
    if (!state.imageServiceRequestId.isEmpty())
    {
        snapCoveInlineServiceRequests_.remove(state.imageServiceRequestId);
    }
    if (!state.textServiceRequestId.isEmpty())
    {
        snapCoveInlineServiceRequests_.remove(state.textServiceRequestId);
    }
    if (!state.ocrFinished && !state.ocrJobId.isEmpty() && snapCoveOcrService_)
    {
        snapCoveOcrService_->snapCoveCancel(state.ocrJobId);
    }
    if (snapCoveService_)
    {
        if (!state.imageServiceRequestId.isEmpty())
        {
            snapCoveService_->snapCoveCancel(state.imageServiceRequestId);
        }
        if (!state.textServiceRequestId.isEmpty())
        {
            snapCoveService_->snapCoveCancel(state.textServiceRequestId);
        }
    }
}

void SnapCoveTranslatePlugin::snapCoveFinishInlineTranslation(const QString& requestId, bool ok,
                                                              const QImage& image,
                                                              const QString& error)
{
    auto it = snapCoveInlineRequests_.find(requestId);
    if (it == snapCoveInlineRequests_.end())
    {
        return;
    }
    const SnapCoveInlineTranslation state = it.value();
    snapCoveInlineRequests_.erase(it);
    if (!state.ocrJobId.isEmpty())
    {
        snapCoveInlineOcrJobs_.remove(state.ocrJobId);
    }
    if (!state.imageServiceRequestId.isEmpty())
    {
        snapCoveInlineServiceRequests_.remove(state.imageServiceRequestId);
    }
    if (!state.textServiceRequestId.isEmpty())
    {
        snapCoveInlineServiceRequests_.remove(state.textServiceRequestId);
    }
    if (!state.ocrFinished && !state.ocrJobId.isEmpty() && snapCoveOcrService_)
    {
        snapCoveOcrService_->snapCoveCancel(state.ocrJobId);
    }
    const QString message =
        (ok && image.isNull() && error.trimmed().isEmpty())
            ? snapCoveText(QStringLiteral("editor.error.translateFailed"), QStringLiteral("翻译失败"))
            : error;
    snapCovePublishInlineResult(requestId, state.source, ok, image, message);
}

void SnapCoveTranslatePlugin::snapCoveStartInlineTranslation(const QString& requestId,
                                                             const QImage& image,
                                                             const QString& source,
                                                             const QVariantMap& payload)
{
    if (requestId.isEmpty() || !snapCoveContext_)
    {
        return;
    }
    if (snapCoveInlineRequests_.contains(requestId))
    {
        snapCoveCancelInlineRequest(requestId);
    }
    if (image.isNull())
    {
        snapCovePublishInlineResult(requestId, source, false, QImage(),
                                    snapCoveText(QStringLiteral("translate.error.emptyImage"),
                                                 QStringLiteral("图片为空")));
        return;
    }
    if (!snapCoveService_)
    {
        snapCovePublishInlineResult(
            requestId, source, false, QImage(),
            snapCoveText(QStringLiteral("translate.error.serviceUnavailable"),
                         QStringLiteral("翻译服务不可用")));
        return;
    }
    QString reason;
    if (!snapCoveService_->snapCoveProviderConfigured(&reason))
    {
        snapCovePublishInlineResult(
            requestId, source, false, QImage(),
            reason.isEmpty()
                ? snapCoveText(QStringLiteral("translate.error.serviceUnavailable"),
                               QStringLiteral("翻译服务不可用"))
                : reason);
        return;
    }
    snapCoveEnsureOcrService();
    QString sourceLanguage = payload.value(QStringLiteral("sourceLanguage")).toString().trimmed();
    if (sourceLanguage.isEmpty())
    {
        sourceLanguage =
            snapCoveConfigValue(snapCoveContext_->config(),
                                QString::fromLatin1(translateconfig::SourceLanguage),
                                QStringLiteral("auto"))
                .toString()
                .trimmed();
    }
    if (sourceLanguage.isEmpty())
    {
        sourceLanguage = QStringLiteral("auto");
    }
    QString targetLanguage = payload.value(QStringLiteral("targetLanguage")).toString().trimmed();
    if (targetLanguage.isEmpty())
    {
        targetLanguage =
            snapCoveConfigValue(snapCoveContext_->config(),
                                QString::fromLatin1(translateconfig::TargetLanguage),
                                QStringLiteral("auto"))
                .toString()
                .trimmed();
    }
    if (targetLanguage.isEmpty())
    {
        targetLanguage = QStringLiteral("auto");
    }
    const QString mode =
        snapCoveConfigValue(snapCoveContext_->config(),
                            QString::fromLatin1(translateconfig::ScreenshotMode),
                            QStringLiteral("text"))
            .toString()
            .trimmed()
            .toLower();
    const bool layoutMode = mode != QStringLiteral("text");

    SnapCoveInlineTranslation state;
    state.requestId = requestId;
    state.source = source;
    state.image = image;
    state.sourceLanguage = sourceLanguage;
    state.targetLanguage = targetLanguage;
    state.imageAttempted = layoutMode;
    const bool ocrAvailable = snapCoveOcrService_ != nullptr;
    if (ocrAvailable)
    {
        state.ocrJobId = QStringLiteral("translate-inline-ocr-%1")
                             .arg(QUuid::createUuid().toString(QUuid::WithoutBraces));
        state.ocrGeneration = ++snapCoveInlineOcrGeneration_;
        snapCoveInlineOcrJobs_.insert(state.ocrJobId, requestId);
    }
    else
    {
        state.ocrFinished = true;
    }
    QString imageRequestId;
    if (layoutMode)
    {
        imageRequestId = QStringLiteral("translate-inline-image-%1")
                             .arg(QUuid::createUuid().toString(QUuid::WithoutBraces));
        state.imageServiceRequestId = imageRequestId;
        snapCoveInlineServiceRequests_.insert(imageRequestId, requestId);
    }
    const QString ocrJobId = state.ocrJobId;
    const quint64 ocrGeneration = state.ocrGeneration;
    snapCoveInlineRequests_.insert(requestId, state);

    if (ocrAvailable)
    {
        snapCoveOcrService_->snapCoveRequest(ocrJobId, ocrGeneration, image);
    }
    if (layoutMode)
    {
        SnapCoveTranslateRequest request;
        request.requestId = imageRequestId;
        request.image = image;
        request.sourceLanguage = sourceLanguage;
        request.targetLanguage = targetLanguage;
        snapCoveService_->snapCoveRequestImage(request);
        return;
    }
    if (!ocrAvailable)
    {
        snapCoveFinishInlineTranslation(
            requestId, false, QImage(),
            snapCoveText(QStringLiteral("translate.error.noRecognizedText"),
                         QStringLiteral("未识别到可翻译的文字")));
    }
}

void SnapCoveTranslatePlugin::snapCoveStartInlineTextRequest(const QString& requestId)
{
    auto it = snapCoveInlineRequests_.find(requestId);
    if (it == snapCoveInlineRequests_.end())
    {
        return;
    }
    if (!it->ocrFinished || it->textAttempted || it->fallbackAttempted ||
        !it->textServiceRequestId.isEmpty())
    {
        return;
    }
    const QString sourceText = it->sourceText.trimmed();
    if (sourceText.isEmpty())
    {
        QString message = it->error.trimmed();
        if (message.isEmpty())
        {
            message = it->ocrError.trimmed();
        }
        if (message.isEmpty())
        {
            message = snapCoveText(QStringLiteral("translate.error.noRecognizedText"),
                                   QStringLiteral("未识别到可翻译的文字"));
        }
        snapCoveFinishInlineTranslation(requestId, false, QImage(), message);
        return;
    }
    if (!snapCoveService_)
    {
        snapCoveFinishInlineTranslation(
            requestId, false, QImage(),
            snapCoveText(QStringLiteral("translate.error.serviceUnavailable"),
                         QStringLiteral("翻译服务不可用")));
        return;
    }
    const QString internalId = QStringLiteral("translate-inline-text-%1")
                                   .arg(QUuid::createUuid().toString(QUuid::WithoutBraces));
    const QString sourceLanguage = it->sourceLanguage;
    const QString targetLanguage = it->targetLanguage;
    it->textAttempted = true;
    it->fallbackAttempted = true;
    it->textServiceRequestId = internalId;
    snapCoveInlineServiceRequests_.insert(internalId, requestId);
    SnapCoveTranslateRequest request;
    request.requestId = internalId;
    request.text = sourceText;
    request.sourceLanguage = sourceLanguage;
    request.targetLanguage = targetLanguage;
    snapCoveService_->snapCoveRequestText(request);
}

void SnapCoveTranslatePlugin::snapCoveTryInlineFallback(const QString& requestId)
{
    auto it = snapCoveInlineRequests_.find(requestId);
    if (it == snapCoveInlineRequests_.end())
    {
        return;
    }
    if (!it->imageAttempted || !it->ocrFinished || !it->imageFinished ||
        it->fallbackAttempted || it->textAttempted)
    {
        return;
    }
    if (!it->sourceText.trimmed().isEmpty())
    {
        snapCoveStartInlineTextRequest(requestId);
        return;
    }
    QString message = it->error.trimmed();
    if (message.isEmpty())
    {
        message = it->ocrError.trimmed();
    }
    if (message.isEmpty())
    {
        message = snapCoveText(QStringLiteral("translate.error.noRecognizedText"),
                               QStringLiteral("未识别到可翻译的文字"));
    }
    snapCoveFinishInlineTranslation(requestId, false, QImage(), message);
}

void SnapCoveTranslatePlugin::snapCoveHandleInlineOcrFinished(const QString& jobId,
                                                             quint64 generation,
                                                             const SnapCoveOcrResult& result)
{
    if (jobId.isEmpty() || !snapCoveInlineOcrJobs_.contains(jobId))
    {
        return;
    }
    const QString requestId = snapCoveInlineOcrJobs_.take(jobId);
    auto it = snapCoveInlineRequests_.find(requestId);
    if (it == snapCoveInlineRequests_.end() || it->ocrJobId != jobId ||
        it->ocrGeneration != generation)
    {
        return;
    }
    it->ocrFinished = true;
    it->ocrResult = result;
    it->sourceText = result.fullText().trimmed();
    const bool imageAttempted = it->imageAttempted;
    const bool imageFinished = it->imageFinished;
    if (!imageAttempted)
    {
        snapCoveStartInlineTextRequest(requestId);
        return;
    }
    if (imageFinished)
    {
        snapCoveTryInlineFallback(requestId);
    }
}

void SnapCoveTranslatePlugin::snapCoveHandleInlineOcrFailed(const QString& jobId,
                                                            quint64 generation,
                                                            const QString& error)
{
    if (jobId.isEmpty() || !snapCoveInlineOcrJobs_.contains(jobId))
    {
        return;
    }
    const QString requestId = snapCoveInlineOcrJobs_.take(jobId);
    auto it = snapCoveInlineRequests_.find(requestId);
    if (it == snapCoveInlineRequests_.end() || it->ocrJobId != jobId ||
        it->ocrGeneration != generation)
    {
        return;
    }
    it->ocrFinished = true;
    it->ocrError = error.trimmed();
    if (it->ocrError.isEmpty())
    {
        it->ocrError = snapCoveText(QStringLiteral("translate.error.ocrCanceled"),
                                    QStringLiteral("文字识别已取消"));
    }
    if (!it->imageAttempted)
    {
        const QString message = it->ocrError;
        snapCoveFinishInlineTranslation(requestId, false, QImage(), message);
        return;
    }
    if (it->imageFinished)
    {
        snapCoveTryInlineFallback(requestId);
    }
}

void SnapCoveTranslatePlugin::snapCoveHandleInlineServiceFinished(
    const SnapCoveTranslateResult& result)
{
    if (result.requestId.isEmpty() || !snapCoveInlineServiceRequests_.contains(result.requestId))
    {
        return;
    }
    const QString requestId = snapCoveInlineServiceRequests_.take(result.requestId);
    auto it = snapCoveInlineRequests_.find(requestId);
    if (it == snapCoveInlineRequests_.end())
    {
        return;
    }
    const bool imageRequest = !it->imageServiceRequestId.isEmpty() &&
                              it->imageServiceRequestId == result.requestId;
    const bool textRequest = !it->textServiceRequestId.isEmpty() &&
                             it->textServiceRequestId == result.requestId;
    if (!imageRequest && !textRequest)
    {
        return;
    }
    if (imageRequest)
    {
        it->imageFinished = true;
        it->imageServiceRequestId.clear();
        QImage rendered = result.renderedImage;
        if (result.ok)
        {
            if (rendered.isNull() && !result.blocks.isEmpty())
            {
                rendered = snapCoveRenderTranslatedImage(it->image, result.blocks);
            }
            if (!rendered.isNull())
            {
                snapCoveFinishInlineTranslation(requestId, true, rendered, QString());
                return;
            }
        }
        QString message = result.error.trimmed();
        if (message.isEmpty())
        {
            message = snapCoveText(QStringLiteral("editor.error.translateFailed"),
                                   QStringLiteral("翻译失败"));
        }
        it->error = message;
        if (it->ocrFinished)
        {
            snapCoveTryInlineFallback(requestId);
        }
        return;
    }
    it->textServiceRequestId.clear();
    if (result.ok)
    {
        QImage rendered = result.renderedImage;
        if (rendered.isNull() && !result.blocks.isEmpty())
        {
            rendered = snapCoveRenderTranslatedImage(it->image, result.blocks);
        }
        if (rendered.isNull() && !it->image.isNull() && !it->ocrResult.lines.isEmpty())
        {
            const QStringList translatedLines =
                result.translatedText.split(QLatin1Char('\n'), Qt::KeepEmptyParts);
            const QVector<SnapCoveOcrLine>& lines = it->ocrResult.lines;
            if (translatedLines.size() == lines.size())
            {
                QVector<SnapCoveTranslatedBlock> blocks;
                blocks.reserve(lines.size());
                for (int index = 0; index < lines.size(); ++index)
                {
                    SnapCoveTranslatedBlock block;
                    block.box = lines.at(index).box;
                    block.sourceText = lines.at(index).text;
                    block.translatedText = translatedLines.at(index);
                    blocks.append(block);
                }
                rendered = snapCoveRenderTranslatedImage(it->image, blocks);
            }
        }
        if (!rendered.isNull())
        {
            snapCoveFinishInlineTranslation(requestId, true, rendered, QString());
            return;
        }
    }
    QString message = result.error.trimmed();
    if (message.isEmpty())
    {
        message = snapCoveText(QStringLiteral("editor.error.translateFailed"),
                               QStringLiteral("翻译失败"));
    }
    snapCoveFinishInlineTranslation(requestId, false, QImage(), message);
}

void SnapCoveTranslatePlugin::snapCoveHandleTextRequested(const QVariantMap& payload)
{
    if (!snapCoveStarted_)
    {
        return;
    }
    snapCoveOpenTextWindow(payload.value(QStringLiteral("text")).toString(),
                           payload.value(QStringLiteral("focus"), true).toBool(),
                           payload.value(QStringLiteral("source")).toString() ==
                               QStringLiteral("pin"));
}

void SnapCoveTranslatePlugin::snapCoveHandleRetakeResult(const QVariantMap& payload)
{
    const QString token = payload.value(QStringLiteral("token")).toString();
    if (token.isEmpty() || token != snapCovePendingRetakeToken_)
    {
        return;
    }
    snapCoveRetakeAccepted_ = payload.value(QStringLiteral("accepted")).toBool();
}

void SnapCoveTranslatePlugin::snapCoveHandleCaptureSessionStarted(const QVariantMap& payload)
{
    Q_UNUSED(payload)
    for (const QPointer<SnapCoveTranslateWindow>& window : snapCoveImageWindows_)
    {
        if (window)
        {
            window->setProperty("snapCoveCaptureChrome", false);
        }
    }
}

void SnapCoveTranslatePlugin::snapCoveTriggerSettings()
{
    if (snapCoveContext_ && snapCoveContext_->actions())
    {
        snapCoveContext_->actions()->trigger(QStringLiteral("snapcove.app.settings"));
    }
}

bool SnapCoveTranslatePlugin::snapCoveTriggerCapture()
{
    if (!snapCoveContext_ || !snapCoveContext_->events())
    {
        return false;
    }
    const QString token = QUuid::createUuid().toString(QUuid::WithoutBraces);
    snapCovePendingRetakeToken_ = token;
    snapCoveRetakeAccepted_ = false;
    QVariantMap payload;
    payload.insert(QStringLiteral("token"), token);
    snapCoveContext_->events()->publish(
        QStringLiteral("snapcove.capture.translate.retake.requested"), payload);
    snapCovePendingRetakeToken_.clear();
    return snapCoveRetakeAccepted_;
}

void SnapCoveTranslatePlugin::snapCoveReloadWindows()
{
    if (snapCoveTextWindow_)
    {
        snapCoveTextWindow_->snapCoveRefreshSettings();
    }
    for (const QPointer<SnapCoveTranslateWindow>& window : snapCoveImageWindows_)
    {
        if (window)
        {
            window->snapCoveRefreshSettings();
        }
    }
}

SnapCoveTranslateHost* SnapCoveTranslatePlugin::snapCoveTranslateHostForGeometry(const QRect& geometryDip)
{
    QScreen* target = QGuiApplication::screenAt(geometryDip.center());
    if (!target)
    {
        target = QGuiApplication::primaryScreen();
    }
    if (!target)
    {
        return nullptr;
    }
    if (SnapCoveTranslateHost* existing = snapCoveTranslateHosts_.value(target))
    {
        return existing;
    }
    auto* host = new SnapCoveTranslateHost(target);
    host->setGeometry(target->geometry());
    snapCoveTranslateHosts_.insert(target, host);
    return host;
}

QString SnapCoveTranslatePlugin::snapCoveText(const QString& key, const QString& fallback) const
{
    return snapCoveTranslate(snapCoveContext_ ? snapCoveContext_->translation() : nullptr, key,
                             fallback);
}

} // namespace snapcove

SNAPCOVE_REGISTER_STATIC_PLUGIN(SnapCoveTranslatePlugin, snapcove::SnapCoveTranslatePlugin)
