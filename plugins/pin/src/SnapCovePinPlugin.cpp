// @Author      ：幸运锦鲤
// @Time        : 2026-11-12
// @version     : C++
// @Update time : 2026-12-23
// @Description : 贴图插件入口与插件生命周期实现

#include <snapcove/SnapCovePinPlugin.h>
#include <snapcove/SnapCovePlatformFont.h>

#include <snapcove/SnapCoveActionRegistryInterface.h>
#include <snapcove/SnapCoveActionTypes.h>
#include <snapcove/SnapCoveApplicationMode.h>
#include <snapcove/SnapCoveCaptureServiceInterface.h>
#include <snapcove/SnapCoveCaptureTypes.h>
#include <snapcove/SnapCoveConfigServiceInterface.h>
#include <snapcove/SnapCoveCoordinateMapper.h>
#include <snapcove/SnapCoveEditorServiceInterface.h>
#include <snapcove/SnapCoveEventBusInterface.h>
#include <snapcove/SnapCoveLoggerInterface.h>
#include <snapcove/SnapCoveOcrEngine.h>
#include <snapcove/SnapCoveOcrService.h>
#include <snapcove/SnapCoveOutputServiceInterface.h>
#include <snapcove/SnapCoveOverlayServiceInterface.h>
#include <snapcove/SnapCovePinHost.h>
#include <snapcove/SnapCovePinWindow.h>
#include <snapcove/SnapCoveLinuxSession.h>
#include <snapcove/SnapCovePlatformServiceInterface.h>
#include <snapcove/SnapCovePluginContext.h>
#include <snapcove/SnapCovePluginInterface.h>
#include <snapcove/SnapCoveStaticPluginRegistry.h>
#include <snapcove/SnapCoveStorageServiceInterface.h>
#include <snapcove/SnapCoveTranslationInterface.h>

#include <QAction>
#include <QApplication>
#include <QClipboard>
#include <QWindow>
#include <QColor>
#include <QCoreApplication>
#include <QCursor>
#include <QDateTime>
#include <QDesktopServices>
#include <QDir>
#include <QEvent>
#include <QFile>
#include <QFileDialog>
#include <QFileIconProvider>
#include <QFileInfo>
#include <QFont>
#include <QFontMetrics>
#include <QFutureWatcher>
#include <QGuiApplication>
#include <QIcon>
#include <QImage>
#include <QImageReader>
#include <QInputDialog>
#include <QKeySequence>
#include <QLineEdit>
#include <QMenu>
#include <QMessageBox>
#include <QMimeData>
#include <QPageLayout>
#include <QPainter>
#include <QPainterPath>
#include <QPair>
#include <QPointer>
#include <QPrintDialog>
#include <QPrinter>
#include <QProxyStyle>
#include <QScreen>
#include <QSet>
#include <QStandardPaths>
#include <QStringList>
#include <QStyleOptionMenuItem>
#include <QTimer>
#include <QUrl>
#include <QtConcurrent/QtConcurrentRun>

#include <algorithm>
#include <chrono>
#include <memory>

#define SNAPCOVE_PIN_LOG(level, message)                                                           \
    do                                                                                             \
    {                                                                                              \
        if (snapCoveContext_ && snapCoveContext_->logger())                                        \
        {                                                                                          \
            snapCoveContext_->logger()->level(message);                                            \
        }                                                                                          \
    } while (0)
#define SNAPCOVE_LOG_INFO(message) SNAPCOVE_PIN_LOG(info, message)
#define SNAPCOVE_LOG_WARN(message) SNAPCOVE_PIN_LOG(warning, message)

namespace snapcove
{

namespace
{

constexpr int snapCovePinImageMaxWidth = 560;
constexpr int snapCovePinCardWidth = 260;

struct SnapCovePinDefaults
{
    static constexpr bool stayOnTop = true;
    static constexpr qreal opacity = 1.0;
    static constexpr bool restoreOnStartup = true;
    static constexpr bool hideOthersOnCreate = false;
    static constexpr bool hideOthersOnShake = true;
    static constexpr int historyLimit = 200;
    static constexpr bool autoShrink = true;
    static constexpr int fadeInMs = 0;
};

struct SnapCovePinImageWriteResult
{
    bool imagesSaved = false;
    bool animationCopied = false;
    bool animationRequested = false;
    QString error;
};

QString snapCoveFileDisplayName(const QString& path)
{
    const QFileInfo info(path);
    return info.fileName().isEmpty() ? path : info.fileName();
}

class SnapCoveMenuStyle : public QProxyStyle
{
  public:
    explicit SnapCoveMenuStyle(QStyle* base, const QColor& checkColor)
        : QProxyStyle(base), snapCoveCheckColor_(checkColor)
    {
    }

    void snapCoveSetCheckColor(const QColor& color)
    {
        snapCoveCheckColor_ = color;
    }

    void drawPrimitive(PrimitiveElement element, const QStyleOption* option, QPainter* painter,
                       const QWidget* widget = nullptr) const override
    {
        if (element == PE_IndicatorMenuCheckMark && option && painter)
        {
            snapCoveDrawMenuCheck(painter, option->rect);
            return;
        }
        QProxyStyle::drawPrimitive(element, option, painter, widget);
    }

  private:
    void snapCoveDrawMenuCheck(QPainter* painter, const QRect& rect) const
    {
        painter->save();
        painter->setRenderHint(QPainter::Antialiasing, true);

        const qreal side = qMin<qreal>(12.0, qMin(rect.width(), rect.height()));
        const QRectF box(rect.center().x() - side / 2.0, rect.center().y() - side / 2.0, side,
                         side);

        painter->setPen(Qt::NoPen);
        painter->setBrush(snapCoveCheckColor_);
        painter->drawRoundedRect(box, side * 0.28, side * 0.28);

        QPainterPath tick;
        tick.moveTo(box.left() + side * 0.27, box.top() + side * 0.52);
        tick.lineTo(box.left() + side * 0.44, box.top() + side * 0.70);
        tick.lineTo(box.left() + side * 0.75, box.top() + side * 0.33);
        QPen tickPen(Qt::white, qMax<qreal>(1.4, side * 0.14));
        tickPen.setCapStyle(Qt::RoundCap);
        tickPen.setJoinStyle(Qt::RoundJoin);
        painter->setPen(tickPen);
        painter->setBrush(Qt::NoBrush);
        painter->drawPath(tick);

        painter->restore();
    }

    QColor snapCoveCheckColor_;
};

SnapCoveMenuStyle* snapCoveSharedMenuStyle(const QColor& checkColor)
{
    static SnapCoveMenuStyle* shared = nullptr;
    if (!shared)
    {
        QStyle* baseStyle = QApplication::style();
        shared = new SnapCoveMenuStyle(baseStyle, checkColor);
        if (baseStyle)
        {
            baseStyle->setParent(nullptr);
        }
        if (auto* app = QCoreApplication::instance())
        {
            shared->setParent(app);
        }
    }
    shared->snapCoveSetCheckColor(checkColor);
    return shared;
}

void snapCoveApplyMenuStyle(QMenu* menu);

namespace
{

void snapCoveApplyMenuStyleRecursive(QMenu* current, QSet<QMenu*>& visited)
{
    if (!current || visited.contains(current))
    {
        return;
    }
    visited.insert(current);
    constexpr qreal menuFontSize = 12.0;
    QFont menuFont = QApplication::font();
    menuFont.setPointSizeF(menuFontSize);
    menuFont.setFamily(snapCoveUiFontFamily());
    current->setAttribute(Qt::WA_TranslucentBackground);
    if (!current->isVisible())
    {
        const Qt::WindowFlags flags = current->windowFlags();
        if (!(flags & Qt::FramelessWindowHint) || !(flags & Qt::NoDropShadowWindowHint))
        {
            current->setWindowFlags(flags | Qt::FramelessWindowHint |
                                    Qt::NoDropShadowWindowHint);
        }
    }
    current->setFont(menuFont);

    const bool dark = current->palette().color(QPalette::Window).lightness() < 128;
    const QString background = dark ? QStringLiteral("#1e2127") : QStringLiteral("#ffffff");
    const QString border = dark ? QStringLiteral("#2f333b") : QStringLiteral("#e5e8ee");
    const QString text = dark ? QStringLiteral("#e8eaef") : QStringLiteral("#171d28");
    const QString accent = QStringLiteral("#3b82f6");

    current->setStyle(snapCoveSharedMenuStyle(QColor(accent)));
    const QString qss =
        QStringLiteral("QMenu { background-color: %1; border: 1px solid %2;"
                       " border-radius: 8px; padding: 4px; }"
                       "QMenu::item { background: transparent; color: %3;"
                       " padding: 6px 22px 6px 12px; border-radius: 5px; }"
                       "QMenu::item:selected { background-color: %4; color: #ffffff; }"
                       "QMenu::item:disabled { color: #8b93a1; }"
                       "QMenu::separator { height: 1px; background: %2;"
                       " margin: 4px 8px; }")
            .arg(background, border, text, accent);
    if (current->styleSheet() != qss)
    {
        current->setStyleSheet(qss);
    }
    if (!current->property("snapCoveRoundedMenuHooked").toBool())
    {
        current->setProperty("snapCoveRoundedMenuHooked", true);
        QObject::connect(current, &QMenu::aboutToShow, current,
                         [current]() { snapCoveApplyMenuStyle(current); });
    }
    for (QAction* action : current->actions())
    {
        if (QMenu* submenu = action ? action->menu() : nullptr)
        {
            snapCoveApplyMenuStyleRecursive(submenu, visited);
        }
    }
}

}

void snapCoveApplyMenuStyle(QMenu* menu)
{
    if (!menu)
    {
        return;
    }
    QSet<QMenu*> visited;
    snapCoveApplyMenuStyleRecursive(menu, visited);
}

bool snapCoveLooksLikeColor(const QString& text)
{
    const QString trimmed = text.trimmed();
    if (trimmed.isEmpty() || trimmed.size() > 64 || trimmed.contains(QLatin1Char('\n')))
    {
        return false;
    }
    const QColor color(trimmed);
    return color.isValid();
}

QString snapCoveAnimationSuffix(const QString& path)
{
    return QFileInfo(path).suffix().toLower();
}

bool snapCoveIsAnimatedFile(const QString& path)
{
    const QString suffix = snapCoveAnimationSuffix(path);
    if (suffix != QStringLiteral("gif") && suffix != QStringLiteral("webp") &&
        suffix != QStringLiteral("apng") && suffix != QStringLiteral("mng"))
    {
        return false;
    }
    QImageReader reader(path);
    return reader.canRead() && reader.supportsAnimation() && reader.imageCount() > 1;
}

QString snapCoveResolveAnimationPath(const SnapCovePinStore* store, const QString& path)
{
    if (path.isEmpty())
    {
        return {};
    }
    return QFileInfo(path).isAbsolute() || !store ? path : store->absoluteImagePath(path);
}

QString snapCoveOwnedAnimationPath(const SnapCovePinStore* store, const QString& path)
{
    if (path.isEmpty() || QFileInfo(path).isAbsolute() || !store)
    {
        return {};
    }
    return store->absoluteImagePath(path);
}

void snapCoveRemoveOwnedAnimation(const SnapCovePinStore* store, const SnapCovePinRecord& record)
{
    const QString path = snapCoveOwnedAnimationPath(store, record.animationPath);
    if (!path.isEmpty())
    {
        QFile::remove(path);
    }
}

}

SnapCovePluginManifest SnapCovePinPlugin::staticManifest()
{
    SnapCovePluginManifest manifest;
    manifest.id = QStringLiteral("com.snapcove.pin");
    manifest.name = QStringLiteral("SnapCove Pin");
    manifest.version = QStringLiteral("1.0.0");
    manifest.apiVersion = SNAPCOVE_PLUGIN_API_VERSION;
    manifest.minAppVersion = QStringLiteral("1.0.0");
    manifest.capabilities = {QStringLiteral("pin")};
    manifest.platforms = {QStringLiteral("windows"), QStringLiteral("macos"),
                          QStringLiteral("linux")};
    return manifest;
}

SnapCovePinPlugin::~SnapCovePinPlugin()
{
    snapCoveCancelCaptureTask();
    snapCovePendingRestore_.clear();
    snapCoveDeleteAllWindows();
    qDeleteAll(snapCovePinHosts_);
    snapCovePinHosts_.clear();
    delete snapCoveOcrService_;
    snapCoveOcrService_ = nullptr;
    delete snapCoveSaveTimer_;
    snapCoveSaveTimer_ = nullptr;
    delete snapCoveTaskContext_;
    snapCoveTaskContext_ = nullptr;
    delete snapCoveStore_;
    snapCoveStore_ = nullptr;
}

bool SnapCovePinPlugin::initialize(SnapCovePluginContext* context, QString* error)
{
    snapCoveContext_ = context;
    if (!context)
    {
        if (error)
        {
            *error = QStringLiteral("插件上下文为空");
        }
        return false;
    }
    if (!context->logger() || !context->actions() || !context->events() || !context->storage() ||
        !context->capture() || !context->overlay() || !context->output() || !context->editor() ||
        !context->platform() || !context->translation())
    {
        if (error)
        {
            *error = QStringLiteral("贴图插件缺少必需服务");
        }
        return false;
    }

    SnapCovePinWindow::snapCoveSetCompositingAvailable(
        context->platform()->windowCompositingAvailable());

    const QString dataDir = context->storage()->pluginDataDir(context->pluginId());
    snapCoveStore_ = new SnapCovePinStore(dataDir);
    if (!QDir().mkpath(snapCoveStore_->imagesDir()))
    {
        if (error)
        {
            *error = QStringLiteral("无法创建贴图图片目录: %1").arg(snapCoveStore_->imagesDir());
        }
        return false;
    }

    if (!snapCoveRegisterConfig(error))
    {
        return false;
    }

    snapCoveOcrService_ = new SnapCoveOcrService();
    SnapCoveOcrEngineSettings ocrSettings;
    ocrSettings.modelDirectory = snapCoveOcrDefaultModelDirectory();
    ocrSettings.detLimitSideLen = snapCoveConfigInt(QStringLiteral("ocrDetLimit"), 2000);
    ocrSettings.minConfidence = float(snapCoveConfigDouble(QStringLiteral("ocrConfidence"), 0.5));
    ocrSettings.invertDarkImages = snapCoveConfigBool(QStringLiteral("ocrInvertDark"), true);
    snapCoveOcrService_->snapCoveSetSettings(ocrSettings);
    QObject::connect(snapCoveOcrService_, &SnapCoveOcrService::snapCoveReady,
                     [this](bool ready, const QString& message)
                     { snapCoveOcrReady(ready, message); });
    QObject::connect(snapCoveOcrService_, &SnapCoveOcrService::snapCoveFinished,
                     [this](const QString& id, quint64 generation, const SnapCoveOcrResult& result)
                     {
                         auto generationIt = snapCoveOcrGenerations_.constFind(id);
                         if (generationIt == snapCoveOcrGenerations_.constEnd() ||
                             generationIt.value() != generation)
                         {
                             return;
                         }
                         snapCoveApplyOcrResult(id, result);
                     });
    QObject::connect(snapCoveOcrService_, &SnapCoveOcrService::snapCoveFailed,
                     [this](const QString& id, quint64 generation, const QString& message)
                     {
                         auto generationIt = snapCoveOcrGenerations_.constFind(id);
                         if (generationIt == snapCoveOcrGenerations_.constEnd() ||
                             generationIt.value() != generation)
                         {
                             return;
                         }
                         const bool requested = snapCoveOcrUserRequested_.remove(id);
                         snapCoveOcrFailed(id, message, requested);
                     });
    QObject::connect(snapCoveOcrService_, &SnapCoveOcrService::snapCoveCanceled,
                     [this](const QString& id, quint64 generation)
                     {
                         auto generationIt = snapCoveOcrGenerations_.constFind(id);
                         if (generationIt == snapCoveOcrGenerations_.constEnd() ||
                             generationIt.value() != generation)
                         {
                             return;
                         }
                         snapCoveOcrGenerations_[id] = 0;
                         if (SnapCovePinWindow* window = snapCoveWindows_.value(id))
                         {
                             window->snapCoveSetOcrBusy(false);
                         }
                         snapCoveFinishOcr(id);
                     });
    if (snapcove::isInteractiveApplication() &&
        snapCoveConfigBool(QStringLiteral("ocrWarmupOnStartup"), false))
    {
        QTimer::singleShot(700, snapCoveOcrService_,
                           [service = snapCoveOcrService_] { service->snapCoveWarmup(); });
    }

    snapCoveSaveTimer_ = new QTimer();
    snapCoveSaveTimer_->setSingleShot(true);
    snapCoveSaveTimer_->setInterval(400);
    QObject::connect(snapCoveSaveTimer_, &QTimer::timeout, [this] { snapCoveSaveNow(); });
    snapCoveTaskContext_ = new QObject();

    snapCoveEventSubscription_ = context->events()->subscribe(
        QStringLiteral("snapcove.pin.request"),
        [this](const SnapCoveEvent& event)
        {
            if (!snapCoveStarted_)
            {
                return;
            }
            const QImage image = event.payload.value(QStringLiteral("image")).value<QImage>();
            if (image.isNull())
            {
                return;
            }
            QPoint position;
            if (event.payload.contains(QStringLiteral("positionDip")))
            {
                position = event.payload.value(QStringLiteral("positionDip")).toPoint();
            }
            const int cascade = snapCoveCreatedCount_++;
            const QRect geometry = snapCoveGeometryForImage(
                image, position, !event.payload.contains(QStringLiteral("positionDip")), cascade);
            SnapCovePinCreateSpec spec;
            spec.baseImage = image;
            spec.displayImage = image;
            spec.geometryDip = geometry;
            spec.kind = QStringLiteral("image");
            snapCoveCreatePin(spec);
        });

    auto* actions = context->actions();
    const QString category = QStringLiteral("pin.category");
    const auto registerAction =
        [this, actions, error, &category](const QString& id, const QString& titleKey,
                                          const QList<QKeySequence>& shortcuts, int order,
                                          std::function<void(const SnapCoveActionContext&)> handler)
    {
        SnapCoveActionDescriptor descriptor;
        descriptor.id = id;
        descriptor.titleKey = titleKey;
        descriptor.categoryKey = category;
        descriptor.defaultShortcuts = shortcuts;
        descriptor.scope = SnapCoveActionScope::Global;
        descriptor.order = order;
        descriptor.handler = std::move(handler);
        QString actionError;
        if (!actions->registerAction(descriptor, &actionError))
        {
            if (error)
            {
                *error = QStringLiteral("注册贴图动作 %1 失败: %2").arg(id, actionError);
            }
            return false;
        }
        return true;
    };

    if (!registerAction(QStringLiteral("snapcove.pin.capture"),
                        QStringLiteral("pin.action.capture"),
                        {QKeySequence(QStringLiteral("Ctrl+Alt+P"))}, 40,
                        [this](const SnapCoveActionContext&) { snapCovePinRegion(); }) ||
        !registerAction(QStringLiteral("snapcove.pin.clipboard"),
                        QStringLiteral("pin.action.clipboard"),
                        {QKeySequence(QStringLiteral("Ctrl+Alt+X"))}, 50,
                        [this](const SnapCoveActionContext&) { snapCovePinClipboard(); }) ||
        !registerAction(QStringLiteral("snapcove.pin.file"), QStringLiteral("pin.action.file"),
                        {QKeySequence(QStringLiteral("Ctrl+Alt+I"))}, 60,
                        [this](const SnapCoveActionContext&) { snapCovePinFiles(); }) ||
        !registerAction(QStringLiteral("snapcove.pin.toggleAll"),
                        QStringLiteral("pin.action.toggleAll"),
                        {QKeySequence(QStringLiteral("Ctrl+Alt+H"))}, 70,
                        [this](const SnapCoveActionContext&) { snapCoveToggleAll(); }) ||
        !registerAction(QStringLiteral("snapcove.pin.restoreLast"),
                        QStringLiteral("pin.action.restoreLast"),
                        {QKeySequence(QStringLiteral("Ctrl+Alt+Shift+P"))}, 80,
                        [this](const SnapCoveActionContext&) { snapCoveRestoreLastClosed(); }) ||
        !registerAction(QStringLiteral("snapcove.pin.group"), QStringLiteral("pin.action.group"),
                        {}, 90,
                        [this](const SnapCoveActionContext&) { snapCoveShowGroupMenu(); }) ||
        !registerAction(QStringLiteral("snapcove.pin.closeAll"),
                        QStringLiteral("pin.action.closeAll"), {}, 95,
                        [this](const SnapCoveActionContext&) { snapCoveCloseAll(); }) ||
        !registerAction(QStringLiteral("snapcove.pin.disableMouseThrough"),
                        QStringLiteral("pin.action.disableMouseThrough"),
                        {QKeySequence(QStringLiteral("Ctrl+Alt+Shift+T"))}, 96,
                        [this](const SnapCoveActionContext&) { snapCoveDisableMouseThroughAll(); }))
    {
        return false;
    }

    SNAPCOVE_LOG_INFO(QStringLiteral("贴图插件初始化完成: %1").arg(dataDir));
    return true;
}

bool SnapCovePinPlugin::start(QString* error)
{
    Q_UNUSED(error);
    if (snapCoveStarted_)
    {
        return true;
    }
    snapCoveDeleteAllWindows();
    snapCoveClosed_.clear();
    snapCovePendingRestore_.clear();
    snapCoveRestoreIndex_ = 0;
    snapCoveRestoredCount_ = 0;
    snapCoveActiveGroupId_.clear();
    if (!snapcove::isInteractiveApplication())
    {
        snapCoveStarted_ = true;
        SNAPCOVE_LOG_INFO(QStringLiteral("命令行模式跳过贴图恢复"));
        return true;
    }
    if (!snapCoveLoadDocument())
    {
        SNAPCOVE_LOG_WARN(QStringLiteral("贴图状态加载失败，使用空状态启动"));
    }
    snapCoveStarted_ = true;
    snapCoveScheduleRestore();
    return true;
}

bool SnapCovePinPlugin::stop(QString*)
{
    if (!snapCoveStarted_)
    {
        return true;
    }
    snapCoveCancelCaptureTask();
    snapCoveFlushImageWrites();
    snapCoveStarted_ = false;
    if (snapCoveSaveTimer_)
    {
        snapCoveSaveTimer_->stop();
    }
    snapCoveSaveNow();
    snapCovePendingRestore_.clear();
    snapCoveRestoreIndex_ = 0;
    if (snapCoveContext_ && snapCoveContext_->events() && snapCoveEventSubscription_ >= 0)
    {
        snapCoveContext_->events()->unsubscribe(snapCoveEventSubscription_);
        snapCoveEventSubscription_ = -1;
    }
    snapCoveDeleteAllWindows();
    return true;
}

void SnapCovePinPlugin::shutdown() noexcept
{
    snapCoveCancelCaptureTask();
    if (snapCoveSaveTimer_)
    {
        snapCoveSaveTimer_->stop();
    }
    snapCoveFlushImageWrites();
    for (QFutureWatcherBase* watcher : snapCovePinImageWrites_)
    {
        if (watcher)
        {
            watcher->waitForFinished();
            delete watcher;
        }
    }
    snapCovePinImageWrites_.clear();
    if (!snapCoveWindows_.isEmpty() || snapCoveRestoreIndex_ < snapCovePendingRestore_.size())
    {
        snapCoveSaveNow();
    }
    snapCovePendingRestore_.clear();
    snapCoveRestoreIndex_ = 0;
    snapCoveDeleteAllWindows();
    qDeleteAll(snapCovePinHosts_);
    snapCovePinHosts_.clear();
    delete snapCoveOcrService_;
    snapCoveOcrService_ = nullptr;
    delete snapCoveSaveTimer_;
    snapCoveSaveTimer_ = nullptr;
    delete snapCoveTaskContext_;
    snapCoveTaskContext_ = nullptr;
    delete snapCoveStore_;
    snapCoveStore_ = nullptr;
    snapCoveContext_ = nullptr;
}

void SnapCovePinPlugin::snapCovePinRegion()
{
    auto* capture = snapCoveContext_ ? snapCoveContext_->capture() : nullptr;
    auto* overlay = snapCoveContext_ ? snapCoveContext_->overlay() : nullptr;
    if (!snapCoveStarted_ || !capture || !overlay || snapCoveCaptureWatcher_)
    {
        return;
    }
    if (overlay->isActive())
    {
        return;
    }

    SnapCoveCaptureOptions captureOptions;
    QGuiApplication::setOverrideCursor(Qt::CrossCursor);
    snapCoveCaptureCursorSet_ = true;

    auto* watcher = new QFutureWatcher<SnapCovePinCaptureTaskResult>();
    snapCoveCaptureWatcher_ = watcher;
    QObject::connect(watcher, &QFutureWatcherBase::finished, watcher,
                     [this, watcher]
                     {
                         const SnapCovePinCaptureTaskResult result = watcher->result();
                         if (snapCoveCaptureWatcher_ == watcher)
                         {
                             snapCoveCaptureWatcher_ = nullptr;
                         }
                         watcher->deleteLater();
                         if (snapCoveCaptureCursorSet_)
                         {
                             QGuiApplication::restoreOverrideCursor();
                             snapCoveCaptureCursorSet_ = false;
                         }
                         if (!snapCoveStarted_)
                         {
                             return;
                         }
                         if (result.frames.isEmpty())
                         {
                             SNAPCOVE_LOG_WARN(
                                 QStringLiteral("贴图区域采集失败: %1").arg(result.error));
                             snapCoveToast(QStringLiteral("pin.toast.captureFailed"),
                                           QStringLiteral("无法采集屏幕"));
                             return;
                         }
                         snapCoveStartPinRegionOverlay(result.frames, result.elapsedMs);
                     });

    watcher->setFuture(QtConcurrent::run(
        [capture, captureOptions]
        {
            SnapCovePinCaptureTaskResult result;
            QElapsedTimer timer;
            timer.start();
            result.frames = capture->captureAll(captureOptions, &result.error);
            result.elapsedMs = timer.elapsed();
            return result;
        }));
}

void SnapCovePinPlugin::snapCoveCancelCaptureTask()
{
    if (snapCoveCaptureWatcher_)
    {
        snapCoveCaptureWatcher_->disconnect();
        snapCoveCaptureWatcher_->waitForFinished();
        delete snapCoveCaptureWatcher_;
        snapCoveCaptureWatcher_ = nullptr;
    }
    if (snapCoveRecaptureWatcher_)
    {
        snapCoveRecaptureWatcher_->disconnect();
        snapCoveRecaptureWatcher_->waitForFinished();
        delete snapCoveRecaptureWatcher_;
        snapCoveRecaptureWatcher_ = nullptr;
    }
    if (snapCoveCaptureCursorSet_)
    {
        QGuiApplication::restoreOverrideCursor();
        snapCoveCaptureCursorSet_ = false;
    }
}

void SnapCovePinPlugin::snapCoveCreatePinFromFreshCapture(const QImage& fallback,
                                                           const QRect& selectionPhysical,
                                                           const QRect& geometryDip)
{
    auto createPin = [this, geometryDip](const QImage& image)
    {
        if (!snapCoveStarted_ || image.isNull())
        {
            return;
        }
        SnapCovePinCreateSpec spec;
        spec.baseImage = image;
        spec.displayImage = image;
        spec.geometryDip = geometryDip;
        spec.kind = QStringLiteral("image");
        snapCoveCreatePin(spec);
    };
    auto* capture = snapCoveContext_ ? snapCoveContext_->capture() : nullptr;
    if (!capture || selectionPhysical.isEmpty() || snapCoveRecaptureWatcher_)
    {
        createPin(fallback);
        return;
    }

    auto* watcher = new QFutureWatcher<SnapCovePinCaptureTaskResult>();
    snapCoveRecaptureWatcher_ = watcher;
    QObject::connect(watcher, &QFutureWatcherBase::finished, watcher,
                     [this, watcher, selectionPhysical, fallback, createPin]
                     {
                         const SnapCovePinCaptureTaskResult task = watcher->result();
                         if (snapCoveRecaptureWatcher_ == watcher)
                         {
                             snapCoveRecaptureWatcher_ = nullptr;
                         }
                         watcher->deleteLater();
                         QImage image;
                         if (!task.frames.isEmpty())
                         {
                             QStringList backends;
                             QString composeError;
                             image = SnapCoveCoordinateMapper::composeSelection(
                                 task.frames, selectionPhysical, &backends, &composeError);
                             if (image.isNull())
                             {
                                 SNAPCOVE_LOG_WARN(
                                     QStringLiteral("贴图即时重采裁剪失败，回退冻结帧: %1")
                                         .arg(composeError));
                             }
                         }
                         else
                         {
                             SNAPCOVE_LOG_WARN(
                                 QStringLiteral("贴图即时重采失败，回退冻结帧: %1").arg(task.error));
                         }
                         createPin(image.isNull() ? fallback : image);
                     });

    SnapCoveCaptureOptions captureOptions;
    QTimer::singleShot(
        150, watcher,
        [this, watcher, capture, captureOptions]
        {
            if (snapCoveRecaptureWatcher_ != watcher || !snapCoveStarted_)
            {
                return;
            }
            watcher->setFuture(QtConcurrent::run(
                [capture, captureOptions]
                {
                    SnapCovePinCaptureTaskResult task;
                    QElapsedTimer timer;
                    timer.start();
                    task.frames = capture->captureAll(captureOptions, &task.error);
                    task.elapsedMs = timer.elapsed();
                    return task;
                }));
        });
}

void SnapCovePinPlugin::snapCoveStartPinRegionOverlay(const QVector<SnapCoveCaptureFrame>& frames,
                                                      qint64 captureElapsedMs)
{
    auto* overlay = snapCoveContext_ ? snapCoveContext_->overlay() : nullptr;
    if (!snapCoveStarted_ || !overlay || frames.isEmpty())
    {
        return;
    }
    if (overlay->isActive())
    {
        return;
    }

    SnapCoveOverlayOptions options;
    options.showMagnifier = true;
    options.showCrosshair = true;
    options.showSizeInfo = true;
    options.magnifierZoom = 10;
    options.saveOnConfirm = false;
    options.editOnConfirm = false;
    options.confirmOnSelectionRelease = true;
    options.keepSelectionVisible = false;
    options.allowSelectionHistoryBrowse =
        snapCoveConfigBool(QStringLiteral("allowSelectionHistoryBrowse"), true);
    options.historyAreasCount =
        std::clamp(snapCoveConfigInt(QStringLiteral("historyAreasCount"), 100), 0, 200);
    if (snapCoveContext_ && snapCoveContext_->storage())
    {
        options.historyStorePath = QDir(snapCoveContext_->storage()->appDataDir())
                                       .filePath(QStringLiteral("selection-history.json"));
    }
    const QString historyConfigPrefix = QStringLiteral("snapcove.plugins.com.snapcove.screenshot.");
    const auto sharedHistoryKey =
        [this, &historyConfigPrefix](const QString& key, const QString& fallback)
    {
        if (!snapCoveContext_ || !snapCoveContext_->config())
        {
            return fallback;
        }
        QVariant value = snapCoveContext_->config()->value(historyConfigPrefix + key);
        if (!value.isValid())
        {
            value = snapCoveContext_->config()->value(snapCoveContext_->configKey(key));
        }
        return value.isValid() ? value.toString() : fallback;
    };
    const QKeySequence prevKey = QKeySequence::fromString(
        sharedHistoryKey(QStringLiteral("historyPrevKey"), QStringLiteral(",")),
        QKeySequence::PortableText);
    if (!prevKey.isEmpty())
    {
        options.historyPrevKey = prevKey;
    }
    const QKeySequence nextKey = QKeySequence::fromString(
        sharedHistoryKey(QStringLiteral("historyNextKey"), QStringLiteral(".")),
        QKeySequence::PortableText);
    if (!nextKey.isEmpty())
    {
        options.historyNextKey = nextKey;
    }

    QString overlayError;
    const bool started = overlay->beginSelection(
        frames, options,
        [this](const SnapCoveOverlayResult& result)
        {
            if (!snapCoveStarted_ || result.outcome != SnapCoveOverlayOutcome::CopyRequested ||
                result.image.isNull() || !result.selectionDip.isValid())
            {
                return;
            }
            const int margin = SnapCovePinWindow::snapCoveFrameMargin();
            const QRect geometry = result.selectionDip.adjusted(-margin, -margin, margin, margin);
            snapCoveCreatePinFromFreshCapture(result.image, result.selectionPhysical, geometry);
        },
        &overlayError);
    if (!started)
    {
        SNAPCOVE_LOG_WARN(QStringLiteral("启动贴图选区失败: %1").arg(overlayError));
        snapCoveToast(QStringLiteral("pin.toast.overlayFailed"),
                      QStringLiteral("无法开始区域选择"));
        return;
    }
    SNAPCOVE_LOG_INFO(QStringLiteral("贴图选区已进入: 采集 %1ms, 屏幕 %2")
                          .arg(captureElapsedMs)
                          .arg(frames.size()));
}

void SnapCovePinPlugin::snapCovePinClipboard()
{
    QClipboard* clipboard = QGuiApplication::clipboard();
    if (!clipboard)
    {
        return;
    }

    const QMimeData* mime = clipboard->mimeData();
    if (mime && mime->hasUrls())
    {
        QStringList files;
        for (const QUrl& url : mime->urls())
        {
            if (url.isLocalFile())
            {
                files.append(url.toLocalFile());
            }
        }
        if (!files.isEmpty())
        {
            snapCoveAddPinsFromMime(QImage(), files, QString(), QCursor::pos(), false);
            return;
        }
    }

    const QImage image = clipboard->image();
    if (!image.isNull())
    {
        const QRect geometry =
            snapCoveGeometryForImage(image, QPoint(), true, snapCoveCreatedCount_++);
        SnapCovePinCreateSpec spec;
        spec.baseImage = image;
        spec.displayImage = image;
        spec.geometryDip = geometry;
        spec.kind = QStringLiteral("image");
        snapCoveCreatePin(spec);
        return;
    }

    const QString text = clipboard->text();
    if (text.trimmed().isEmpty())
    {
        snapCoveToast(QStringLiteral("pin.toast.noImage"),
                      QStringLiteral("剪贴板中没有可贴图的图片或文本"));
        return;
    }
    snapCoveAddPinsFromMime(QImage(), QStringList(), text, QCursor::pos(), false);
}

void SnapCovePinPlugin::snapCovePinFiles()
{
    QWidget* parent = snapCoveContext_ ? snapCoveContext_->dialogParent() : nullptr;
    const QString directory = QStandardPaths::writableLocation(QStandardPaths::PicturesLocation);
    const QString filter =
        snapCoveText(QStringLiteral("pin.dialog.fileFilter"),
                     QStringLiteral("图片与文件 (*.png *.jpg *.jpeg *.bmp *.webp *.gif "
                                    "*.tif *.tiff *.svg *.pdf);;所有文件 (*)"));
    const QStringList files = QFileDialog::getOpenFileNames(
        parent,
        snapCoveText(QStringLiteral("pin.dialog.openFile"), QStringLiteral("选择要贴图的文件")),
        directory, filter);
    if (files.isEmpty())
    {
        return;
    }
    snapCoveAddPinsFromMime(QImage(), files, QString(), QCursor::pos(), false);
}

void SnapCovePinPlugin::snapCoveAddPinsFromMime(const QImage& image, const QStringList& files,
                                                const QString& text, const QPoint& dropGlobalPos,
                                                bool hasImage)
{
    bool created = false;

    if (hasImage && !image.isNull())
    {
        const QRect geometry =
            snapCoveGeometryForImage(image, dropGlobalPos, false, snapCoveCreatedCount_++);
        SnapCovePinCreateSpec spec;
        spec.baseImage = image;
        spec.displayImage = image;
        spec.geometryDip = geometry;
        spec.kind = QStringLiteral("image");
        snapCoveCreatePin(spec);
        created = true;
    }

    for (const QString& file : files)
    {
        if (!QFileInfo::exists(file))
        {
            continue;
        }
        if (snapCoveIsAnimatedFile(file))
        {
            QImageReader reader(file);
            const QImage firstFrame = reader.read();
            QImage display = firstFrame;
            if (display.isNull())
            {
                display = snapCoveRenderFilePin(file);
            }
            const QRect geometry =
                snapCoveGeometryForImage(display, dropGlobalPos, false, snapCoveCreatedCount_++);
            SnapCovePinCreateSpec spec;
            spec.baseImage = firstFrame.isNull() ? display : firstFrame;
            spec.displayImage = display;
            spec.geometryDip = geometry;
            spec.kind = QStringLiteral("animation");
            spec.filePath = file;
            spec.animationPath = file;
            spec.title = snapCoveFileDisplayName(file);
            snapCoveCreatePin(spec);
            created = true;
            continue;
        }

        QImageReader reader(file);
        reader.setAutoTransform(true);
        const QImage loaded = reader.read();
        if (!loaded.isNull())
        {
            const QRect geometry =
                snapCoveGeometryForImage(loaded, dropGlobalPos, false, snapCoveCreatedCount_++);
            SnapCovePinCreateSpec spec;
            spec.baseImage = loaded;
            spec.displayImage = loaded;
            spec.geometryDip = geometry;
            spec.kind = QStringLiteral("image");
            spec.filePath = file;
            spec.title = snapCoveFileDisplayName(file);
            snapCoveCreatePin(spec);
            created = true;
            continue;
        }

        const QImage card = snapCoveRenderFilePin(file);
        if (card.isNull())
        {
            continue;
        }
        const QRect geometry =
            snapCoveGeometryForImage(card, dropGlobalPos, false, snapCoveCreatedCount_++);
        SnapCovePinCreateSpec spec;
        spec.baseImage = card;
        spec.displayImage = card;
        spec.geometryDip = geometry;
        spec.kind = QStringLiteral("file");
        spec.filePath = file;
        spec.title = snapCoveFileDisplayName(file);
        snapCoveCreatePin(spec);
        created = true;
    }

    if (!hasImage && files.isEmpty() && !text.trimmed().isEmpty())
    {
        if (snapCoveLooksLikeColor(text))
        {
            const QColor color(text.trimmed());
            const QImage card = snapCoveRenderColorPin(color);
            const QRect geometry =
                snapCoveGeometryForImage(card, dropGlobalPos, false, snapCoveCreatedCount_++);
            SnapCovePinCreateSpec spec;
            spec.baseImage = card;
            spec.displayImage = card;
            spec.geometryDip = geometry;
            spec.kind = QStringLiteral("color");
            spec.sourceText = text.trimmed();
            spec.title = color.name(QColor::HexRgb);
            snapCoveCreatePin(spec);
        }
        else
        {
            const QImage card = snapCoveRenderTextPin(text);
            const QRect geometry =
                snapCoveGeometryForImage(card, dropGlobalPos, false, snapCoveCreatedCount_++);
            SnapCovePinCreateSpec spec;
            spec.baseImage = card;
            spec.displayImage = card;
            spec.geometryDip = geometry;
            spec.kind = QStringLiteral("text");
            spec.sourceText = text;
            const QString firstLine = text.trimmed().section(QLatin1Char('\n'), 0, 0);
            spec.title = firstLine.left(60);
            snapCoveCreatePin(spec);
        }
        created = true;
    }

    if (!created)
    {
        snapCoveToast(QStringLiteral("pin.toast.loadFailed"),
                      QStringLiteral("所选文件不是有效图片"));
    }
}

QImage SnapCovePinPlugin::snapCoveRenderTextPin(const QString& text) const
{
    QFont font(QStringLiteral("Microsoft YaHei"));
    font.setPointSize(11);
    const QFontMetrics metrics(font);
    const QRect bounds =
        metrics.boundingRect(QRect(0, 0, snapCovePinImageMaxWidth, 10000), Qt::TextWordWrap, text);
    const int width = qMin(snapCovePinImageMaxWidth, bounds.width()) + 32;
    const int height = bounds.height() + 28;
    QImage image(qMax(96, width), qMax(48, height), QImage::Format_ARGB32_Premultiplied);
    image.fill(QColor(32, 32, 36, 236));
    {
        QPainter painter(&image);
        painter.setRenderHint(QPainter::TextAntialiasing, true);
        painter.setFont(font);
        painter.setPen(QColor(236, 236, 241));
        painter.drawText(image.rect().adjusted(16, 14, -16, -14), Qt::TextWordWrap, text);
    }
    return image;
}

QImage SnapCovePinPlugin::snapCoveRenderColorPin(const QColor& color) const
{
    const int width = 240;
    const int height = 140;
    QImage image(width, height, QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::transparent);
    QPainter painter(&image);
    painter.setRenderHint(QPainter::Antialiasing, true);
    const QRectF card(0.5, 0.5, width - 1.0, height - 1.0);
    painter.setPen(QPen(QColor(255, 255, 255, 40), 1.0));
    painter.setBrush(color);
    painter.drawRoundedRect(card, 8.0, 8.0);

    const QColor textColor = color.lightness() > 140 ? QColor(24, 24, 28) : QColor(240, 240, 245);
    QFont font(QStringLiteral("Consolas"));
    font.setPointSize(12);
    font.setBold(true);
    painter.setFont(font);
    painter.setPen(textColor);
    painter.drawText(QRect(0, 0, width, height / 2), Qt::AlignCenter, color.name(QColor::HexRgb));
    QFont small(QStringLiteral("Consolas"));
    small.setPointSize(10);
    painter.setFont(small);
    painter.drawText(
        QRect(0, height / 2, width, height / 2), Qt::AlignCenter,
        QStringLiteral("rgb(%1, %2, %3)").arg(color.red()).arg(color.green()).arg(color.blue()));
    return image;
}

QImage SnapCovePinPlugin::snapCoveRenderFilePin(const QString& path) const
{
    const QFileInfo info(path);
    const int width = snapCovePinCardWidth;
    const int height = 112;
    QImage image(width, height, QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::transparent);
    QPainter painter(&image);
    painter.setRenderHint(QPainter::Antialiasing, true);
    painter.setRenderHint(QPainter::TextAntialiasing, true);
    painter.setPen(QPen(QColor(255, 255, 255, 34), 1.0));
    painter.setBrush(QColor(38, 38, 44, 236));
    painter.drawRoundedRect(QRectF(0.5, 0.5, width - 1.0, height - 1.0), 8.0, 8.0);

    QFileIconProvider provider;
    const QIcon icon = provider.icon(info);
    const QPixmap iconPixmap = icon.pixmap(48, 48);
    const QPoint iconPos(16, (height - iconPixmap.height()) / 2);
    if (!iconPixmap.isNull())
    {
        painter.drawPixmap(iconPos, iconPixmap);
    }

    const int textLeft = iconPixmap.isNull() ? 16 : 16 + 48 + 14;
    const QRect nameRect(textLeft, 20, width - textLeft - 16, 40);
    QFont nameFont(QStringLiteral("Microsoft YaHei"));
    nameFont.setPointSize(10);
    nameFont.setBold(true);
    painter.setFont(nameFont);
    painter.setPen(QColor(236, 236, 241));
    const QString name = snapCoveFileDisplayName(path);
    painter.drawText(nameRect, Qt::AlignLeft | Qt::AlignVCenter | Qt::TextWordWrap, name);

    QFont pathFont(QStringLiteral("Microsoft YaHei"));
    pathFont.setPointSize(8);
    painter.setFont(pathFont);
    painter.setPen(QColor(160, 160, 170));
    painter.drawText(QRect(textLeft, 62, width - textLeft - 16, 34),
                     Qt::AlignLeft | Qt::AlignTop | Qt::TextWordWrap, info.absolutePath());
    return image;
}

void SnapCovePinPlugin::snapCoveToggleAll()
{
    bool anyVisible = false;
    for (auto it = snapCoveRecords_.cbegin(); it != snapCoveRecords_.cend(); ++it)
    {
        if (it->visible)
        {
            anyVisible = true;
            break;
        }
    }
    const bool targetVisible = !anyVisible;
    for (auto it = snapCoveRecords_.begin(); it != snapCoveRecords_.end(); ++it)
    {
        if (auto* window = snapCoveWindows_.value(it.key()))
        {
            window->snapCoveSetUserVisible(targetVisible);
        }
    }
    snapCoveSaveNow();
}

void SnapCovePinPlugin::snapCoveRestoreLastClosed()
{
    while (!snapCoveClosed_.isEmpty())
    {
        SnapCovePinRecord record = snapCoveClosed_.takeLast();
        if (record.id.isEmpty() || snapCoveRecords_.contains(record.id))
        {
            continue;
        }
        const QString basePath = snapCoveStore_->absoluteImagePath(record.imageFile);
        const QString displayPath = snapCoveStore_->absoluteImagePath(
            record.displayFile.isEmpty() ? record.imageFile : record.displayFile);
        QImage baseImage(basePath);
        QImage displayImage(displayPath);
        if (baseImage.isNull() && displayImage.isNull())
        {
            SNAPCOVE_LOG_WARN(QStringLiteral("贴图图片已丢失，跳过: %1").arg(record.id));
            continue;
        }
        if (baseImage.isNull())
        {
            baseImage = displayImage;
        }
        if (displayImage.isNull())
        {
            displayImage = baseImage;
        }
        record.visible = true;
        record.createdAtMs =
            record.createdAtMs > 0 ? record.createdAtMs : QDateTime::currentMSecsSinceEpoch();
        if (!snapCoveActiveGroupId_.isEmpty() && snapCoveActiveGroupId_ != record.groupId)
        {
            snapCoveActiveGroupId_.clear();
        }
        if (snapCoveAddWindow(record, baseImage, displayImage))
        {
            snapCoveApplyGroupFilter();
            snapCoveSaveNow();
            snapCoveToast(QStringLiteral("pin.toast.restored"),
                          QStringLiteral("已恢复最近关闭的贴图"));
            return;
        }
    }
    snapCoveToast(QStringLiteral("pin.toast.noClosed"), QStringLiteral("没有可恢复的贴图"));
}

void SnapCovePinPlugin::snapCoveShowGroupMenu()
{
    QMenu menu;
    snapCoveApplyMenuStyle(&menu);
    QAction* allAction =
        menu.addAction(snapCoveText(QStringLiteral("pin.group.all"), QStringLiteral("全部分组")));
    allAction->setCheckable(true);
    allAction->setChecked(snapCoveActiveGroupId_.isEmpty());

    QVector<QAction*> groupActions;
    for (const QString& groupId : snapCoveGroupIds())
    {
        QAction* action = menu.addAction(snapCoveGroupName(groupId));
        action->setCheckable(true);
        action->setChecked(snapCoveActiveGroupId_ == groupId);
        action->setData(groupId);
        groupActions.append(action);
    }
    menu.addSeparator();
    QAction* newGroup =
        menu.addAction(snapCoveText(QStringLiteral("pin.group.new"), QStringLiteral("新建分组…")));

    QAction* chosen = menu.exec(QCursor::pos());
    if (!chosen)
    {
        return;
    }
    if (chosen == allAction)
    {
        snapCoveSetActiveGroup(QString());
        return;
    }
    if (chosen == newGroup)
    {
        bool ok = false;
        const QString name =
            QInputDialog::getText(
                snapCoveContext_->dialogParent(),
                snapCoveText(QStringLiteral("pin.group.newTitle"), QStringLiteral("新建贴图分组")),
                snapCoveText(QStringLiteral("pin.group.nameLabel"), QStringLiteral("分组名称")),
                QLineEdit::Normal, QString(), &ok)
                .trimmed();
        if (ok && !name.isEmpty())
        {
            snapCoveSetActiveGroup(name);
        }
        return;
    }
    if (groupActions.contains(chosen))
    {
        snapCoveSetActiveGroup(chosen->data().toString());
    }
}

SnapCovePinHost* SnapCovePinPlugin::snapCovePinHostForGeometry(const QRect& geometryDip)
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
    if (SnapCovePinHost* existing = snapCovePinHosts_.value(target))
    {
        if (existing->isVisible())
        {
            existing->raise();
        }
        return existing;
    }
    auto* host = new SnapCovePinHost(target);
    host->setGeometry(target->geometry());
    snapCovePinHosts_.insert(target, host);
    return host;
}

bool SnapCovePinPlugin::snapCoveAddWindow(const SnapCovePinRecord& record, const QImage& baseImage,
                                          const QImage& displayImage, bool animateFade)
{
    if (!snapCoveContext_ || !snapCoveContext_->translation() || record.id.isEmpty() ||
        displayImage.isNull())
    {
        return false;
    }
    SnapCovePinHost* host = nullptr;
#if defined(Q_OS_LINUX) || defined(Q_OS_FREEBSD)
    if (snapCoveIsWaylandSession())
    {
        host = snapCovePinHostForGeometry(record.geometryDip);
    }
#endif
    auto* window = new SnapCovePinWindow(host);
    SnapCovePinRecord stored = record;
    window->snapCoveSetKind(stored.kind);
    window->snapCoveSetTitle(record.title);
    window->snapCoveSetSourceText(record.sourceText);
    window->snapCoveSetFilePath(record.filePath);
    window->snapCoveSetGrayscale(record.grayscale);
    window->snapCoveSetInvert(record.invert);
    window->snapCoveSetBrightness(record.brightness);
    window->snapCoveSetRotation(record.rotation);
    window->snapCoveSetFlipHorizontal(record.flipHorizontal);
    window->snapCoveSetFlipVertical(record.flipVertical);
    window->snapCoveSetOpacityValue(record.opacity);
    window->snapCoveSetLocked(record.locked);
    window->snapCoveSetAlwaysOnTop(record.alwaysOnTop);
    window->snapCoveSetKeepRatio(record.keepRatio);
    window->snapCoveSetGlobalGeometry(record.geometryDip);
    const bool ocrBoxesVisible = snapCoveConfigBool(QStringLiteral("ocrShowBoxes"), false);
    window->snapCoveSetContent(displayImage, baseImage, record.annotationJson);
    window->snapCoveSetOcrBoxesVisible(ocrBoxesVisible);
    if (!record.ocrJson.trimmed().isEmpty())
    {
        window->snapCoveSetOcrResultJson(record.ocrJson);
    }
    window->snapCoveSetMouseThrough(record.mouseThrough);
    window->snapCoveSetUserVisible(record.visible);
    if (stored.kind == QStringLiteral("animation"))
    {
        QString animationError;
        const QString animationPath =
            snapCoveResolveAnimationPath(snapCoveStore_, stored.animationPath);
        if (animationPath.isEmpty() ||
            !window->snapCovePlayAnimation(animationPath, &animationError))
        {
            SNAPCOVE_LOG_WARN(QStringLiteral("动图贴图恢复失败: %1 (%2)")
                                  .arg(stored.animationPath, animationError));
            stored.kind = QStringLiteral("image");
            window->snapCoveSetKind(stored.kind);
        }
    }

    const QString id = record.id;
    snapCoveOcrGenerations_.insert(id, 0);
    snapCoveRecords_.insert(id, stored);
    snapCoveWindows_.insert(id, window);

    QObject::connect(window, &SnapCovePinWindow::snapCoveCloseRequested,
                     [this, id] { snapCoveRemovePin(id, true); });
    QObject::connect(window, &SnapCovePinWindow::snapCoveDestroyRequested,
                     [this, id] { snapCoveDestroyPin(id); });
    QObject::connect(window, &SnapCovePinWindow::snapCoveCopyRequested,
                     [this, id] { snapCoveCopyPin(id); });
    QObject::connect(window, &SnapCovePinWindow::snapCoveCopyTextRequested,
                     [this, id] { snapCoveCopyPinText(id); });
    QObject::connect(window, &SnapCovePinWindow::snapCoveSaveRequested,
                     [this, id] { snapCoveSavePin(id); });
    QObject::connect(window, &SnapCovePinWindow::snapCoveSaveAsRequested,
                     [this, id] { snapCoveSavePin(id); });
    QObject::connect(window, &SnapCovePinWindow::snapCoveQuickSaveRequested,
                     [this, id] { snapCoveQuickSavePin(id); });
    QObject::connect(window, &SnapCovePinWindow::snapCovePrintRequested,
                     [this, id] { snapCovePrintPin(id); });
    QObject::connect(window, &SnapCovePinWindow::snapCoveOpenFileRequested,
                     [this, id] { snapCoveOpenPinFile(id); });
    QObject::connect(window, &SnapCovePinWindow::snapCoveAnnotateRequested,
                     [this, id] { snapCoveAnnotatePin(id); });
    QObject::connect(window, &SnapCovePinWindow::snapCoveHideOthersRequested,
                     [this, id]
                     {
                         if (snapCoveConfigBool(QStringLiteral("hideOthersOnShake"),
                                                SnapCovePinDefaults::hideOthersOnShake))
                         {
                             snapCoveHideOtherPins(id);
                         }
                     });
    QObject::connect(window, &SnapCovePinWindow::snapCoveNextPinRequested,
                     [this, id] { snapCoveSwitchToNextPin(id); });
    QObject::connect(window, &SnapCovePinWindow::snapCoveMenuRequested,
                     [this, id](const QPoint& globalPos)
                     { snapCoveShowContextMenu(id, globalPos); });
    QObject::connect(window, &SnapCovePinWindow::snapCoveDropRequested,
                     [this](const QImage& droppedImage, const QStringList& files,
                            const QString& text, const QPoint& globalPos, bool hasImage)
                     { snapCoveAddPinsFromMime(droppedImage, files, text, globalPos, hasImage); });
    QObject::connect(window, &SnapCovePinWindow::snapCoveStateChanged,
                     [this, id]
                     {
                         snapCoveSyncRecord(id);
                         snapCoveScheduleSave();
                     });
    QObject::connect(window, &QObject::destroyed, [this, id] { snapCoveWindows_.remove(id); });

    if (record.visible)
    {
#ifdef Q_OS_LINUX
        if (host)
        {
            SNAPCOVE_LOG_INFO(QStringLiteral("贴图挂载到承载宿主: %1")
                                  .arg(host->snapCoveTargetScreen()
                                           ? host->snapCoveTargetScreen()->name()
                                           : QStringLiteral("(未知)")));
        }
#endif
        window->show();
        window->snapCoveEnsureOnScreen();
#ifdef Q_OS_LINUX
        if (host)
        {
            host->snapCoveRefreshMask();
        }
#endif
        if (animateFade)
        {
            const int fadeInMs =
                snapCoveConfigInt(QStringLiteral("fadeInMs"), SnapCovePinDefaults::fadeInMs);
            if (fadeInMs > 0)
            {
                window->snapCoveStartFadeIn(fadeInMs);
            }
        }
    }
    else
    {
        window->hide();
    }
    window->raise();
    if (record.visible && window->snapCoveKind() == QStringLiteral("image") &&
        window->snapCoveOcrFullText().isEmpty() &&
        snapCoveConfigBool(QStringLiteral("ocrAutoDetect"), true))
    {
        snapCoveScheduleAutoOcr(id);
    }
    return true;
}

void SnapCovePinPlugin::snapCoveCreatePin(const SnapCovePinCreateSpec& spec)
{
    if (spec.baseImage.isNull() || spec.displayImage.isNull() || !snapCoveStore_)
    {
        return;
    }
    SnapCovePinRecord record;
    record.id = SnapCovePinStore::newId();
    record.groupId = spec.groupId.isEmpty()
                         ? (snapCoveActiveGroupId_.isEmpty() ? SnapCovePinStore::defaultGroupId()
                                                             : snapCoveActiveGroupId_)
                         : spec.groupId;
    record.geometryDip = spec.geometryDip;
    record.annotationJson = spec.annotationJson;
    record.createdAtMs = QDateTime::currentMSecsSinceEpoch();
    record.kind = spec.kind.isEmpty() ? QStringLiteral("image") : spec.kind;
    record.title = spec.title;
    record.sourceText = spec.sourceText;
    record.filePath = spec.filePath;
    record.animationPath = spec.animationPath;
    record.alwaysOnTop =
        snapCoveConfigBool(QStringLiteral("stayOnTop"), SnapCovePinDefaults::stayOnTop);
    record.opacity = std::clamp(
        snapCoveConfigDouble(QStringLiteral("defaultOpacity"), SnapCovePinDefaults::opacity), 0.1,
        1.0);

    const QString id = record.id;
    record.imageFile = QStringLiteral("%1-base.png").arg(id);
    record.displayFile = QStringLiteral("%1.png").arg(id);
    if (!snapCoveAddWindow(record, spec.baseImage, spec.displayImage))
    {
        return;
    }
    SnapCovePinWindow* window = snapCoveWindows_.value(id);
    if (!window)
    {
        return;
    }
    const QImage baseImage = spec.baseImage;
    const QImage displayImage = spec.displayImage;
    QTimer::singleShot(
        0, window,
        [this, id, window, baseImage, displayImage]
        {
            if (!snapCoveWindows_.contains(id))
            {
                return;
            }
            window->raise();
            window->activateWindow();
            window->setFocus(Qt::OtherFocusReason);
            if (snapCoveConfigBool(QStringLiteral("hideOthersOnCreate"),
                                   SnapCovePinDefaults::hideOthersOnCreate))
            {
                snapCoveHideOtherPins(id);
            }
            snapCoveApplyGroupFilter();
            snapCoveScheduleSave();
            QString animationSource;
            QString animationName;
            const auto recordIt = snapCoveRecords_.constFind(id);
            if (recordIt != snapCoveRecords_.cend() &&
                recordIt->kind == QStringLiteral("animation") && !recordIt->animationPath.isEmpty())
            {
                const QString resolved =
                    snapCoveResolveAnimationPath(snapCoveStore_, recordIt->animationPath);
                const QFileInfo source(resolved);
                if (source.isFile())
                {
                    animationSource = source.absoluteFilePath();
                    QString suffix = source.suffix().toLower();
                    if (suffix.isEmpty())
                    {
                        suffix = QStringLiteral("anim");
                    }
                    animationName = QStringLiteral("%1-anim.%2").arg(id, suffix);
                }
            }
            snapCovePersistNewPinImages(id, baseImage, displayImage, animationSource,
                                        animationName);
        });
}

void SnapCovePinPlugin::snapCoveRemovePin(const QString& id, bool rememberClosed)
{
    if (snapCoveContext_ && snapCoveContext_->editor())
    {
        snapCoveContext_->editor()->closeForSource(QStringLiteral("pin:%1").arg(id));
    }
    snapCoveCancelOcr(id);
    SnapCovePinWindow* window = snapCoveWindows_.take(id);
    if (!window)
    {
        return;
    }
    SnapCovePinRecord record = snapCoveRecords_.take(id);
    snapCoveOcrGenerations_.remove(id);
    snapCoveOcrUserRequested_.remove(id);
    snapCoveOcrCopyWhenDone_.remove(id);
    if (rememberClosed)
    {
        record.visible = window->snapCoveUserVisible();
        record.closedAtMs = QDateTime::currentMSecsSinceEpoch();
        snapCoveClosed_.append(record);
        const int limit = std::max(1, snapCoveConfigInt(QStringLiteral("historyLimit"),
                                                        SnapCovePinDefaults::historyLimit));
        while (snapCoveClosed_.size() > limit)
        {
            const SnapCovePinRecord dropped = snapCoveClosed_.takeFirst();
            const QString basePath =
                snapCoveStore_ ? snapCoveStore_->absoluteImagePath(dropped.imageFile) : QString();
            const QString displayPath =
                snapCoveStore_ ? snapCoveStore_->absoluteImagePath(dropped.displayFile) : QString();
            if (!basePath.isEmpty())
            {
                QFile::remove(basePath);
            }
            if (!displayPath.isEmpty() && displayPath != basePath)
            {
                QFile::remove(displayPath);
            }
            snapCoveRemoveOwnedAnimation(snapCoveStore_, dropped);
        }
    }
    window->hide();
    window->deleteLater();
    snapCoveScheduleSave();
}

void SnapCovePinPlugin::snapCoveDestroyPin(const QString& id)
{
    if (snapCoveContext_ && snapCoveContext_->editor())
    {
        snapCoveContext_->editor()->closeForSource(QStringLiteral("pin:%1").arg(id));
    }
    snapCoveCancelOcr(id);
    SnapCovePinWindow* window = snapCoveWindows_.take(id);
    if (!window)
    {
        return;
    }
    const SnapCovePinRecord record = snapCoveRecords_.take(id);
    snapCoveOcrGenerations_.remove(id);
    snapCoveOcrUserRequested_.remove(id);
    snapCoveOcrCopyWhenDone_.remove(id);
    if (snapCoveStore_)
    {
        const QString basePath = snapCoveStore_->absoluteImagePath(record.imageFile);
        const QString displayPath = snapCoveStore_->absoluteImagePath(record.displayFile);
        if (!basePath.isEmpty())
        {
            QFile::remove(basePath);
        }
        if (!displayPath.isEmpty() && displayPath != basePath)
        {
            QFile::remove(displayPath);
        }
        snapCoveRemoveOwnedAnimation(snapCoveStore_, record);
    }
    for (int i = snapCoveClosed_.size() - 1; i >= 0; --i)
    {
        if (snapCoveClosed_.at(i).id == id)
        {
            snapCoveClosed_.removeAt(i);
        }
    }
    window->hide();
    window->deleteLater();
    snapCoveSaveNow();
    if (snapCoveWindows_.isEmpty() && snapCoveOcrService_)
    {

        snapCoveOcrService_->snapCoveUnloadIfIdle();
    }
}

void SnapCovePinPlugin::snapCoveCloseAll()
{
    const QStringList ids = snapCoveWindows_.keys();
    for (const QString& id : ids)
    {
        snapCoveRemovePin(id, true);
    }
    snapCoveSaveNow();
    if (snapCoveWindows_.isEmpty() && snapCoveOcrService_)
    {
        snapCoveOcrService_->snapCoveUnloadIfIdle();
    }
    snapCoveToast(QStringLiteral("pin.toast.closedAll"), QStringLiteral("已关闭全部贴图"));
}

void SnapCovePinPlugin::snapCoveDisableMouseThroughAll()
{
    bool changed = false;
    for (auto it = snapCoveWindows_.cbegin(); it != snapCoveWindows_.cend(); ++it)
    {
        SnapCovePinWindow* window = it.value();
        if (window && window->snapCoveMouseThrough())
        {
            window->snapCoveSetMouseThrough(false);
            changed = true;
        }
    }
    if (changed)
    {
        snapCoveSaveNow();
        snapCoveToast(QStringLiteral("pin.toast.mouseThroughCleared"),
                      QStringLiteral("已取消全部贴图的鼠标穿透"));
    }
}

void SnapCovePinPlugin::snapCoveDeleteAllWindows()
{
    snapCoveOcrAutoQueue_.clear();
    snapCoveOcrInFlight_.clear();
    if (snapCoveOcrService_)
    {
        snapCoveOcrService_->snapCoveCancelAll();
    }
    const auto windows = snapCoveWindows_;
    snapCoveWindows_.clear();
    snapCoveOcrGenerations_.clear();
    snapCoveOcrUserRequested_.clear();
    snapCoveOcrCopyWhenDone_.clear();
    for (SnapCovePinWindow* window : windows)
    {
        if (!window)
        {
            continue;
        }
        window->hide();
        delete window;
    }
}

void SnapCovePinPlugin::snapCoveApplyGroupFilter()
{
    for (auto it = snapCoveRecords_.cbegin(); it != snapCoveRecords_.cend(); ++it)
    {
        SnapCovePinWindow* window = snapCoveWindows_.value(it.key());
        if (!window)
        {
            continue;
        }
        const bool visible =
            snapCoveActiveGroupId_.isEmpty() || it->groupId == snapCoveActiveGroupId_;
        window->snapCoveSetGroupFilterVisible(visible);
    }
}

void SnapCovePinPlugin::snapCoveCopyPin(const QString& id)
{
    SnapCovePinWindow* window = snapCoveWindows_.value(id);
    if (!window || !snapCoveContext_ || !snapCoveContext_->output())
    {
        return;
    }
    QString error;
    if (!snapCoveContext_->output()->copyImage(window->snapCoveExportImage(), &error))
    {
        snapCoveContext_->output()->showError(
            snapCoveText(QStringLiteral("pin.error.copyTitle"), QStringLiteral("复制贴图失败")),
            error);
        return;
    }
    snapCoveToast(QStringLiteral("pin.toast.copied"), QStringLiteral("贴图已复制到剪贴板"));
}

void SnapCovePinPlugin::snapCoveCopyPinText(const QString& id)
{
    SnapCovePinWindow* window = snapCoveWindows_.value(id);
    if (!window)
    {
        return;
    }
    QString text;
    const QString kind = window->snapCoveKind();
    if (kind == QStringLiteral("image"))
    {
        text = window->snapCoveOcrSelectedText();
        if (text.isEmpty())
        {
            text = window->snapCoveOcrFullText();
        }
        if (text.isEmpty())
        {
            if (window->snapCoveOcrBusy())
            {
                snapCoveOcrCopyWhenDone_.insert(id);
                return;
            }
            if (snapCoveOcrGenerations_.value(id) == 0)
            {
                snapCoveOcrUserRequested_.insert(id);
                snapCoveOcrCopyWhenDone_.insert(id);
                snapCoveRequestOcr(id, true);
                return;
            }
        }
    }
    else
    {
        text = window->snapCoveSourceText();
        if (text.isEmpty() && !window->snapCoveFilePath().isEmpty())
        {
            text = window->snapCoveFilePath();
        }
    }
    if (text.isEmpty())
    {
        snapCoveToast(QStringLiteral("pin.toast.noText"), QStringLiteral("贴图没有可复制的文本"));
        return;
    }
    if (QClipboard* clipboard = QGuiApplication::clipboard())
    {
        clipboard->setText(text);
    }
    snapCoveToast(QStringLiteral("pin.toast.textCopied"), QStringLiteral("文本已复制"));
}

void SnapCovePinPlugin::snapCoveSavePin(const QString& id)
{
    SnapCovePinWindow* window = snapCoveWindows_.value(id);
    if (!window || !snapCoveContext_ || !snapCoveContext_->output() || !snapCoveStore_)
    {
        return;
    }
    const QString suggested =
        QDir(snapCoveStore_->imagesDir())
            .filePath(
                QStringLiteral("pin-%1.png")
                    .arg(QDateTime::currentDateTime().toString(QStringLiteral("yyyyMMdd-HHmmss"))));
    QString savedPath;
    QString error;
    if (!snapCoveContext_->output()->saveImageWithDialog(window->snapCoveExportImage(),
                                                         snapCoveContext_->dialogParent(),
                                                         suggested, &savedPath, &error))
    {
        snapCoveContext_->output()->showError(
            snapCoveText(QStringLiteral("pin.error.saveTitle"), QStringLiteral("保存贴图失败")),
            error);
        return;
    }
    if (savedPath.isEmpty())
    {
        return;
    }
    snapCoveToast(QStringLiteral("pin.toast.saved"), QStringLiteral("贴图已保存"));
}

void SnapCovePinPlugin::snapCoveQuickSavePin(const QString& id)
{
    SnapCovePinWindow* window = snapCoveWindows_.value(id);
    if (!window || !snapCoveContext_ || !snapCoveContext_->output())
    {
        return;
    }
    QString directory = QStandardPaths::writableLocation(QStandardPaths::PicturesLocation);
    if (directory.isEmpty())
    {
        directory = QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation);
    }
    if (directory.isEmpty() && snapCoveStore_)
    {
        directory = snapCoveStore_->dataDir();
    }
    QDir().mkpath(directory);
    const QString path = QDir(directory).filePath(
        QStringLiteral("SnapCove-%1.png")
            .arg(QDateTime::currentDateTime().toString(QStringLiteral("yyyyMMdd-HHmmss-zzz"))));
    QString error;
    const bool saved = snapCoveContext_->output()->saveImage(window->snapCoveExportImage(), path,
                                                             QStringLiteral("PNG"), 100, &error);
    if (!saved)
    {
        snapCoveContext_->output()->showError(
            snapCoveText(QStringLiteral("pin.error.saveTitle"), QStringLiteral("保存贴图失败")),
            error);
        return;
    }
    if (snapCoveContext_->output())
    {
        snapCoveContext_->output()->showToast(snapCoveText(QStringLiteral("pin.toast.quickSaved"),
                                                           QStringLiteral("贴图已快速保存到 %1"))
                                                  .arg(path));
    }
}

void SnapCovePinPlugin::snapCovePrintPin(const QString& id)
{
    SnapCovePinWindow* window = snapCoveWindows_.value(id);
    if (!window)
    {
        return;
    }
    const QImage image = window->snapCoveExportImage();
    if (image.isNull())
    {
        return;
    }
    QPrinter printer(QPrinter::HighResolution);
    printer.setDocName(window->snapCoveTitle().isEmpty() ? QStringLiteral("SnapCove Pin")
                                                         : window->snapCoveTitle());
    QPrintDialog dialog(&printer, snapCoveContext_ ? snapCoveContext_->dialogParent() : nullptr);
    if (dialog.exec() != QDialog::Accepted)
    {
        return;
    }
    QPainter painter;
    if (!painter.begin(&printer))
    {
        if (snapCoveContext_ && snapCoveContext_->output())
        {
            snapCoveContext_->output()->showError(
                snapCoveText(QStringLiteral("pin.error.printTitle"),
                             QStringLiteral("打印贴图失败")),
                snapCoveText(QStringLiteral("pin.error.printBegin"),
                             QStringLiteral("无法初始化打印设备")));
        }
        return;
    }
    const QRect page = printer.pageLayout().paintRectPixels(printer.resolution());
    QSize target = image.size().scaled(page.size(), Qt::KeepAspectRatio);
    const QImage scaled = image.scaled(target, Qt::KeepAspectRatio, Qt::SmoothTransformation);
    const QPoint topLeft(page.x() + (page.width() - scaled.width()) / 2,
                         page.y() + (page.height() - scaled.height()) / 2);
    painter.drawImage(topLeft, scaled);
    painter.end();
}

void SnapCovePinPlugin::snapCoveOpenPinFile(const QString& id)
{
    SnapCovePinWindow* window = snapCoveWindows_.value(id);
    if (!window || window->snapCoveFilePath().isEmpty())
    {
        return;
    }
    QDesktopServices::openUrl(QUrl::fromLocalFile(window->snapCoveFilePath()));
}

void SnapCovePinPlugin::snapCoveAnnotatePin(const QString& id)
{
    SnapCovePinWindow* window = snapCoveWindows_.value(id);
    if (!window || !snapCoveContext_ || !snapCoveContext_->editor() || !snapCoveStore_)
    {
        return;
    }

    const QString kind = window->snapCoveKind();
    if (kind == QStringLiteral("file"))
    {
        snapCoveOpenPinFile(id);
        return;
    }
    if (kind == QStringLiteral("text") || kind == QStringLiteral("color"))
    {
        snapCoveCopyPinText(id);
        return;
    }
    if (kind == QStringLiteral("animation"))
    {
        snapCoveToast(QStringLiteral("pin.toast.animateNoAnnotate"),
                      QStringLiteral("动图贴图暂不支持标注"));
        return;
    }

    if (window->snapCoveRotation() != 0 || window->snapCoveFlipHorizontal() ||
        window->snapCoveFlipVertical())
    {
        snapCoveToast(QStringLiteral("pin.toast.unrotateFirst"),
                      QStringLiteral("请先恢复贴图原始方向再标注"));
        return;
    }

    const int margin = SnapCovePinWindow::snapCoveFrameMargin();
    const QRect outer = window->snapCoveGlobalGeometry();
    const QRect content = outer.adjusted(margin, margin, -margin, -margin);
    if (content.width() < 2 || content.height() < 2)
    {
        return;
    }

    const QImage baseImage = window->snapCoveBaseImage();
    const QImage previousDisplay = window->snapCoveDisplayImage();
    const QString previousJson = window->snapCoveAnnotationJson();
    const QPointer<SnapCovePinWindow> guardedWindow(window);
    auto committed = std::make_shared<bool>(false);

    SnapCoveEditorRequest request;
    request.image = baseImage;
    request.sourceId = QStringLiteral("pin:%1").arg(id);
    request.annotationJson = previousJson;
    request.inlineMode = true;
    request.inlineGeometryDip = outer;
    request.pinEditMode = true;
    request.allowShotHistoryBrowse = false;
    request.pinEditMargin = margin;
    request.pinMoveBy = [guardedWindow](const QPoint& deltaDip)
    {
        if (guardedWindow)
        {
            guardedWindow->snapCoveMoveGlobal(guardedWindow->snapCoveGlobalGeometry().topLeft() +
                                              deltaDip);
        }
    };
    request.liveSelection = false;
    request.allowedTools = {};

    request.onFinished = [this, id, baseImage, committed](const SnapCoveEditorResult& result)
    {
        *committed = true;
        SnapCovePinWindow* target = snapCoveWindows_.value(id);
        if (!target || result.image.isNull())
        {
            return;
        }
        target->snapCoveSetContent(result.image, baseImage, result.annotationJson);
        auto recordIt = snapCoveRecords_.find(id);
        if (recordIt != snapCoveRecords_.end())
        {
            recordIt->annotationJson = result.annotationJson;
            if (!recordIt->displayFile.isEmpty() && snapCoveStore_)
            {
                const QString displayPath =
                    snapCoveStore_->absoluteImagePath(recordIt->displayFile);
                if (!result.image.save(displayPath, "PNG"))
                {
                    SNAPCOVE_LOG_WARN(QStringLiteral("贴图标注结果写入失败: %1").arg(displayPath));
                }
            }
            snapCoveSyncRecord(id);
        }
        snapCoveScheduleSave();
    };

    request.onClosed = [guardedWindow, previousDisplay, previousJson, committed]
    {
        if (!guardedWindow)
        {
            return;
        }
        guardedWindow->snapCoveSetEditing(false);
        if (!*committed)
        {
            guardedWindow->snapCoveSetContent(previousDisplay, guardedWindow->snapCoveBaseImage(),
                                              previousJson);
        }
        if (guardedWindow->snapCoveUserVisible() && guardedWindow->snapCoveGroupFilterVisible())
        {
            guardedWindow->show();
            guardedWindow->raise();
        }
    };

    window->snapCoveSetEditing(true);
    window->snapCoveSetContent(baseImage, baseImage, previousJson);

    QString error;
    if (!snapCoveContext_->editor()->openEditor(request, &error))
    {
        window->snapCoveSetEditing(false);
        window->snapCoveSetContent(previousDisplay, baseImage, previousJson);
        if (guardedWindow && guardedWindow->snapCoveUserVisible() &&
            guardedWindow->snapCoveGroupFilterVisible())
        {
            guardedWindow->show();
        }
        snapCoveContext_->output()->showError(
            snapCoveText(QStringLiteral("pin.error.annotateTitle"),
                         QStringLiteral("打开贴图标注失败")),
            error);
    }
}

void SnapCovePinPlugin::snapCoveEditTitle(const QString& id)
{
    SnapCovePinWindow* window = snapCoveWindows_.value(id);
    if (!window || !snapCoveRecords_.contains(id))
    {
        return;
    }
    const QPointer<SnapCovePinWindow> guardedWindow(window);
    bool ok = false;
    const QString title = QInputDialog::getText(
        snapCoveContext_ ? snapCoveContext_->dialogParent() : nullptr,
        snapCoveText(QStringLiteral("pin.menu.titleTitle"), QStringLiteral("贴图标题")),
        snapCoveText(QStringLiteral("pin.menu.titleLabel"), QStringLiteral("标题")),
        QLineEdit::Normal, window->snapCoveTitle(), &ok);
    if (!ok || !guardedWindow)
    {
        return;
    }
    guardedWindow->snapCoveSetTitle(title);
    auto it = snapCoveRecords_.find(id);
    if (it != snapCoveRecords_.end())
    {
        it->title = title;
    }
    snapCoveSaveNow();
}

void SnapCovePinPlugin::snapCoveHideOtherPins(const QString& id)
{
    bool changed = false;
    for (auto it = snapCoveRecords_.begin(); it != snapCoveRecords_.end(); ++it)
    {
        if (it.key() == id || !it->visible)
        {
            continue;
        }
        if (auto* window = snapCoveWindows_.value(it.key()))
        {
            window->snapCoveSetUserVisible(false);
            changed = true;
        }
    }
    if (changed)
    {
        snapCoveSaveNow();
        snapCoveToast(QStringLiteral("pin.toast.otherHidden"), QStringLiteral("已隐藏其他贴图"));
    }
}

void SnapCovePinPlugin::snapCoveSwitchToNextPin(const QString& id)
{
    QVector<QString> ids;
    ids.reserve(snapCoveRecords_.size());
    for (auto it = snapCoveRecords_.cbegin(); it != snapCoveRecords_.cend(); ++it)
    {
        ids.append(it.key());
    }
    if (ids.size() <= 1)
    {
        return;
    }
    std::sort(ids.begin(), ids.end(),
              [this](const QString& left, const QString& right)
              {
                  return snapCoveRecords_.value(left).createdAtMs <
                         snapCoveRecords_.value(right).createdAtMs;
              });
    int index = ids.indexOf(id);
    if (index < 0)
    {
        index = 0;
    }
    for (int step = 1; step <= ids.size(); ++step)
    {
        const QString nextId = ids.at((index + step) % ids.size());
        SnapCovePinWindow* window = snapCoveWindows_.value(nextId);
        if (!window || !window->snapCoveUserVisible() || !window->snapCoveGroupFilterVisible())
        {
            continue;
        }
        window->show();
        window->raise();
        window->activateWindow();
        return;
    }
}

void SnapCovePinPlugin::snapCoveShowContextMenu(const QString& id, const QPoint& globalPos)
{
    SnapCovePinWindow* window = snapCoveWindows_.value(id);
    auto recordIt = snapCoveRecords_.find(id);
    if (!window || recordIt == snapCoveRecords_.end())
    {
        return;
    }

    QMenu menu(window);
    snapCoveApplyMenuStyle(&menu);
    if (!window->snapCoveTitle().isEmpty())
    {
        menu.addAction(window->snapCoveTitle())->setEnabled(false);
        menu.addSeparator();
    }

    const auto addActionEx = [this, &menu](const QString& key, const QString& fallback,
                                           std::function<void()> handler, bool checkable = false,
                                           bool checked = false, bool enabled = true,
                                           const QKeySequence& shortcut = {})
    {
        QAction* action = menu.addAction(snapCoveText(key, fallback));
        action->setCheckable(checkable);
        action->setChecked(checked);
        action->setEnabled(enabled);
        if (!shortcut.isEmpty())
        {
            action->setShortcut(shortcut);
        }
        QObject::connect(action, &QAction::triggered, [handler](bool) { handler(); });
        return action;
    };

    const QString kind = window->snapCoveKind();
    const bool isImage = kind == QStringLiteral("image");
    const bool hasText = kind == QStringLiteral("text") || kind == QStringLiteral("color") ||
                         kind == QStringLiteral("file") ||
                         !window->snapCoveSourceText().isEmpty() || isImage;
    const bool hasFile = !window->snapCoveFilePath().isEmpty();
    const bool hasTranslateSource =
        isImage || kind == QStringLiteral("text") ||
        !window->snapCoveOcrSelectedText().trimmed().isEmpty() ||
        !window->snapCoveOcrFullText().trimmed().isEmpty();

    addActionEx(
        QStringLiteral("pin.menu.copy"), QStringLiteral("复制"),
        [this, id] { snapCoveCopyPin(id); }, false, false, true, QKeySequence::Copy);
    addActionEx(
        QStringLiteral("pin.menu.copyText"), QStringLiteral("复制文本"),
        [this, id] { snapCoveCopyPinText(id); }, false, false, hasText,
        QKeySequence(QStringLiteral("Shift+C")));
    if (isImage)
    {
        addActionEx(QStringLiteral("pin.menu.ocr"), QStringLiteral("识别文字"),
                    [this, id]
                    {
                        snapCoveOcrUserRequested_.insert(id);
                        snapCoveRequestOcr(id, true);
                    });
        addActionEx(
            QStringLiteral("pin.menu.ocrBoxes"), QStringLiteral("显示文字框"),
            [this, id]
            {
                if (SnapCovePinWindow* w = snapCoveWindows_.value(id))
                {
                    w->snapCoveSetOcrBoxesVisible(!w->snapCoveOcrBoxesVisible());
                }
            },
            true, window->snapCoveOcrBoxesVisible());
    }
    addActionEx(QStringLiteral("pin.menu.translate"), QStringLiteral("翻译"),
                [this, id] { snapCoveTranslatePin(id); }, false, false, hasTranslateSource);
    addActionEx(
        QStringLiteral("pin.menu.openFile"), QStringLiteral("打开文件"),
        [this, id] { snapCoveOpenPinFile(id); }, false, false, hasFile);
    menu.addSeparator();
    addActionEx(
        QStringLiteral("pin.menu.annotate"), QStringLiteral("标注…"),
        [this, id] { snapCoveAnnotatePin(id); }, false, false, isImage);
    addActionEx(
        QStringLiteral("pin.menu.saveAs"), QStringLiteral("另存为…"), [this, id]
        { snapCoveSavePin(id); }, false, false, true, QKeySequence(QStringLiteral("Ctrl+Shift+S")));
    addActionEx(
        QStringLiteral("pin.menu.quickSave"), QStringLiteral("快速保存"),
        [this, id] { snapCoveQuickSavePin(id); }, false, false, true, QKeySequence::Save);
    addActionEx(
        QStringLiteral("pin.menu.print"), QStringLiteral("打印…"),
        [this, id] { snapCovePrintPin(id); }, false, false, true, QKeySequence::Print);

    menu.addSeparator();
    QMenu* imageMenu = menu.addMenu(
        snapCoveText(QStringLiteral("pin.menu.imageProcess"), QStringLiteral("图像处理")));
    const auto addImageAction = [this, imageMenu](const QString& key, const QString& fallback,
                                                  std::function<void()> handler, bool checkable,
                                                  bool checked)
    {
        QAction* action = imageMenu->addAction(snapCoveText(key, fallback));
        action->setCheckable(checkable);
        action->setChecked(checked);
        QObject::connect(action, &QAction::triggered, [handler](bool) { handler(); });
        return action;
    };
    addImageAction(
        QStringLiteral("pin.menu.grayscale"), QStringLiteral("灰度"),
        [this, id]
        {
            if (SnapCovePinWindow* w = snapCoveWindows_.value(id))
            {
                w->snapCoveSetGrayscale(!w->snapCoveGrayscale());
            }
        },
        true, window->snapCoveGrayscale());
    addImageAction(
        QStringLiteral("pin.menu.invert"), QStringLiteral("反色"),
        [this, id]
        {
            if (SnapCovePinWindow* w = snapCoveWindows_.value(id))
            {
                w->snapCoveSetInvert(!w->snapCoveInvert());
            }
        },
        true, window->snapCoveInvert());
    addImageAction(
        QStringLiteral("pin.menu.brightnessUp"), QStringLiteral("提高亮度"),
        [this, id]
        {
            if (SnapCovePinWindow* w = snapCoveWindows_.value(id))
            {
                w->snapCoveSetBrightness(w->snapCoveBrightness() + 10);
            }
        },
        false, false);
    addImageAction(
        QStringLiteral("pin.menu.brightnessDown"), QStringLiteral("降低亮度"),
        [this, id]
        {
            if (SnapCovePinWindow* w = snapCoveWindows_.value(id))
            {
                w->snapCoveSetBrightness(w->snapCoveBrightness() - 10);
            }
        },
        false, false);
    addImageAction(
        QStringLiteral("pin.menu.rotate"), QStringLiteral("旋转 90°"),
        [this, id]
        {
            if (SnapCovePinWindow* w = snapCoveWindows_.value(id))
            {
                w->snapCoveRotateBy90();
            }
        },
        false, false);
    addImageAction(
        QStringLiteral("pin.menu.flipH"), QStringLiteral("水平翻转"),
        [this, id]
        {
            if (SnapCovePinWindow* w = snapCoveWindows_.value(id))
            {
                w->snapCoveToggleFlipHorizontal();
            }
        },
        false, false);
    addImageAction(
        QStringLiteral("pin.menu.flipV"), QStringLiteral("垂直翻转"),
        [this, id]
        {
            if (SnapCovePinWindow* w = snapCoveWindows_.value(id))
            {
                w->snapCoveToggleFlipVertical();
            }
        },
        false, false);

    QMenu* opacityMenu =
        menu.addMenu(snapCoveText(QStringLiteral("pin.menu.opacity"), QStringLiteral("不透明度")));
    for (const int percent : {100, 75, 50, 25})
    {
        QAction* action = opacityMenu->addAction(QStringLiteral("%1%").arg(percent));
        action->setCheckable(true);
        action->setChecked(qRound(window->snapCoveOpacity() * 100.0) == percent);
        QObject::connect(action, &QAction::triggered,
                         [this, id, percent]
                         {
                             if (SnapCovePinWindow* w = snapCoveWindows_.value(id))
                             {
                                 w->snapCoveSetOpacityValue(percent / 100.0);
                                 w->snapCoveNotifyStateChanged();
                             }
                         });
    }

    menu.addSeparator();
    addActionEx(
        QStringLiteral("pin.menu.onTop"), QStringLiteral("窗口置顶"),
        [this, id]
        {
            if (SnapCovePinWindow* w = snapCoveWindows_.value(id))
            {
                w->snapCoveSetAlwaysOnTop(!w->snapCoveAlwaysOnTop());
            }
        },
        true, window->snapCoveAlwaysOnTop());
    addActionEx(
        QStringLiteral("pin.menu.lock"), QStringLiteral("锁定位置与大小"),
        [this, id]
        {
            if (SnapCovePinWindow* w = snapCoveWindows_.value(id))
            {
                w->snapCoveSetLocked(!w->snapCoveLocked());
            }
        },
        true, window->snapCoveLocked());
    addActionEx(
        QStringLiteral("pin.menu.through"), QStringLiteral("鼠标穿透"),
        [this, id]
        {
            if (SnapCovePinWindow* w = snapCoveWindows_.value(id))
            {
                w->snapCoveSetMouseThrough(!w->snapCoveMouseThrough());
            }
        },
        true, window->snapCoveMouseThrough());
    addActionEx(
        QStringLiteral("pin.menu.keepRatio"), QStringLiteral("保持宽高比"),
        [this, id]
        {
            if (SnapCovePinWindow* w = snapCoveWindows_.value(id))
            {
                w->snapCoveSetKeepRatio(!w->snapCoveKeepRatio());
            }
        },
        true, window->snapCoveKeepRatio());

    QMenu* groupMenu =
        menu.addMenu(snapCoveText(QStringLiteral("pin.menu.group"), QStringLiteral("分组")));
    QMenu* moveMenu = groupMenu->addMenu(
        snapCoveText(QStringLiteral("pin.menu.moveToGroup"), QStringLiteral("移动到分组")));
    for (const QString& groupId : snapCoveGroupIds())
    {
        QAction* action = moveMenu->addAction(snapCoveGroupName(groupId));
        action->setCheckable(true);
        action->setChecked(recordIt->groupId == groupId);
        QObject::connect(action, &QAction::triggered,
                         [this, id, groupId] { snapCoveMoveToGroup(id, groupId); });
    }
    QAction* newGroup = groupMenu->addAction(
        snapCoveText(QStringLiteral("pin.group.new"), QStringLiteral("新建分组…")));
    QObject::connect(
        newGroup, &QAction::triggered,
        [this, id]
        {
            bool ok = false;
            const QString name =
                QInputDialog::getText(
                    snapCoveContext_->dialogParent(),
                    snapCoveText(QStringLiteral("pin.group.newTitle"),
                                 QStringLiteral("新建贴图分组")),
                    snapCoveText(QStringLiteral("pin.group.nameLabel"), QStringLiteral("分组名称")),
                    QLineEdit::Normal, QString(), &ok)
                    .trimmed();
            if (ok && !name.isEmpty())
            {
                snapCoveMoveToGroup(id, name);
            }
        });
    groupMenu->addSeparator();
    QAction* allGroups = groupMenu->addAction(
        snapCoveText(QStringLiteral("pin.group.showAll"), QStringLiteral("显示全部分组")));
    QObject::connect(allGroups, &QAction::triggered, [this] { snapCoveSetActiveGroup(QString()); });
    for (const QString& groupId : snapCoveGroupIds())
    {
        QAction* action = groupMenu->addAction(QStringLiteral("%1: %2").arg(
            snapCoveText(QStringLiteral("pin.group.showOnly"), QStringLiteral("仅显示")),
            snapCoveGroupName(groupId)));
        action->setCheckable(true);
        action->setChecked(snapCoveActiveGroupId_ == groupId);
        QObject::connect(action, &QAction::triggered,
                         [this, groupId] { snapCoveSetActiveGroup(groupId); });
    }

    menu.addSeparator();
    addActionEx(QStringLiteral("pin.menu.editTitle"), QStringLiteral("编辑标题…"),
                [this, id] { snapCoveEditTitle(id); });
    addActionEx(QStringLiteral("pin.menu.hideOthers"), QStringLiteral("隐藏其他贴图"),
                [this, id] { snapCoveHideOtherPins(id); });
    addActionEx(QStringLiteral("pin.menu.next"), QStringLiteral("切换到下一张贴图"),
                [this, id] { snapCoveSwitchToNextPin(id); });
    menu.addSeparator();
    addActionEx(QStringLiteral("pin.menu.hide"), QStringLiteral("隐藏贴图"),
                [this, id]
                {
                    if (SnapCovePinWindow* w = snapCoveWindows_.value(id))
                    {
                        w->snapCoveSetUserVisible(false);
                    }
                });
    addActionEx(
        QStringLiteral("pin.menu.close"), QStringLiteral("关闭贴图"),
        [this, id] { snapCoveRemovePin(id, true); }, false, false, true,
        QKeySequence(QStringLiteral("Ctrl+W")));
    addActionEx(
        QStringLiteral("pin.menu.destroy"), QStringLiteral("销毁贴图"),
        [this, id] { snapCoveDestroyPin(id); }, false, false, true, QKeySequence::Delete);

    menu.exec(globalPos);
}

void SnapCovePinPlugin::snapCoveTranslatePin(const QString& id)
{
    if (!snapCoveContext_ || !snapCoveContext_->events())
    {
        return;
    }
    SnapCovePinWindow* window = snapCoveWindows_.value(id);
    if (!window)
    {
        return;
    }
    const QString selected = window->snapCoveOcrSelectedText().trimmed();
    auto publishText = [this](const QString& text)
    {
        QVariantMap payload;
        payload.insert(QStringLiteral("text"), text);
        payload.insert(QStringLiteral("source"), QStringLiteral("pin"));
        payload.insert(QStringLiteral("focus"), true);
        snapCoveContext_->events()->publish(
            QStringLiteral("snapcove.translate.text.requested"), payload);
    };
    if (!selected.isEmpty())
    {
        publishText(selected);
        return;
    }
    if (window->snapCoveKind() == QStringLiteral("image"))
    {
        const QImage image = window->snapCoveExportImage();
        if (image.isNull())
        {
            snapCoveToast(QStringLiteral("pin.toast.translateEmpty"),
                          QStringLiteral("没有可翻译的内容"));
            return;
        }
        QVariantMap payload;
        payload.insert(QStringLiteral("image"), image);
        payload.insert(QStringLiteral("source"), QStringLiteral("pin"));
        snapCoveContext_->events()->publish(
            QStringLiteral("snapcove.translate.image.requested"), payload);
        return;
    }
    QString text = window->snapCoveSourceText();
    if (text.trimmed().isEmpty())
    {
        text = window->snapCoveOcrFullText();
    }
    if (!text.trimmed().isEmpty())
    {
        publishText(text);
    }
}

void SnapCovePinPlugin::snapCoveMoveToGroup(const QString& id, const QString& groupId)
{
    auto it = snapCoveRecords_.find(id);
    if (it == snapCoveRecords_.end() || groupId.isEmpty())
    {
        return;
    }
    it->groupId = groupId;
    snapCoveApplyGroupFilter();
    snapCoveSaveNow();
}

void SnapCovePinPlugin::snapCoveSetActiveGroup(const QString& groupId)
{
    snapCoveActiveGroupId_ = groupId;
    snapCoveApplyGroupFilter();
    snapCoveSaveNow();
}

void SnapCovePinPlugin::snapCoveScheduleAutoOcr(const QString& id, int delayMs)
{
    SnapCovePinWindow* window = snapCoveWindows_.value(id);
    if (!window)
    {
        return;
    }
    const int waitMs = std::clamp(delayMs, 0, 2000);
    QTimer::singleShot(waitMs, window,
                       [this, id]
                       {
                           SnapCovePinWindow* current = snapCoveWindows_.value(id);
                           if (!current || !current->isVisible())
                           {
                               return;
                           }
                           if (current->snapCoveInteracting() || !current->snapCoveIdleFor(700) ||
                               QGuiApplication::mouseButtons() != Qt::NoButton)
                           {
                               snapCoveScheduleAutoOcr(id, 250);
                               return;
                           }
                           snapCoveEnqueueAutoOcr(id);
                       });
}

void SnapCovePinPlugin::snapCoveEnqueueAutoOcr(const QString& id)
{
    if (id.isEmpty() || snapCoveOcrInFlight_ == id || snapCoveOcrAutoQueue_.contains(id))
    {
        return;
    }
    snapCoveOcrAutoQueue_.append(id);
    snapCoveProcessAutoOcrQueue();
}

void SnapCovePinPlugin::snapCoveProcessAutoOcrQueue()
{
    if (!snapCoveOcrInFlight_.isEmpty())
    {
        return;
    }
    while (!snapCoveOcrAutoQueue_.isEmpty())
    {
        const QString id = snapCoveOcrAutoQueue_.takeFirst();
        SnapCovePinWindow* window = snapCoveWindows_.value(id);
        if (!window || !window->isVisible() || window->snapCoveKind() != QStringLiteral("image") ||
            window->snapCoveHasAnimation() || !window->snapCoveOcrFullText().isEmpty())
        {
            continue;
        }
        if (snapCoveRequestOcr(id, false))
        {
            return;
        }
    }
}

void SnapCovePinPlugin::snapCoveFinishOcr(const QString& id)
{
    if (snapCoveOcrInFlight_ == id)
    {
        snapCoveOcrInFlight_.clear();
    }
    snapCoveProcessAutoOcrQueue();
}

void SnapCovePinPlugin::snapCoveCancelOcr(const QString& id)
{
    snapCoveOcrAutoQueue_.removeAll(id);
    if (snapCoveOcrInFlight_ == id)
    {
        snapCoveOcrInFlight_.clear();
    }
    if (snapCoveOcrService_)
    {
        snapCoveOcrService_->snapCoveCancel(id);
    }
    snapCoveProcessAutoOcrQueue();
}

bool SnapCovePinPlugin::snapCoveRequestOcr(const QString& id, bool force)
{
    SnapCovePinWindow* window = snapCoveWindows_.value(id);
    if (!window || !snapCoveOcrService_)
    {
        return false;
    }
    if (window->snapCoveKind() != QStringLiteral("image") || window->snapCoveHasAnimation())
    {
        return false;
    }
    const QImage image = window->snapCoveDisplayImage();
    if (image.isNull())
    {
        return false;
    }
    if (!force && !window->snapCoveOcrFullText().isEmpty())
    {
        return false;
    }
    if (force)
    {
        snapCoveOcrAutoQueue_.removeAll(id);
        if (!snapCoveOcrInFlight_.isEmpty() && snapCoveOcrInFlight_ != id)
        {
            const QString previous = snapCoveOcrInFlight_;
            snapCoveOcrInFlight_.clear();
            snapCoveOcrService_->snapCoveCancel(previous);
        }
    }
    const quint64 generation = ++snapCoveOcrGenerations_[id];
    snapCoveOcrInFlight_ = id;
    window->snapCoveSetOcrBusy(true);
    SNAPCOVE_LOG_INFO(QStringLiteral("贴图 OCR 请求: id=%1 gen=%2 尺寸=%3x%4")
                          .arg(id)
                          .arg(generation)
                          .arg(image.width())
                          .arg(image.height()));
    snapCoveOcrService_->snapCoveRequest(id, generation, image);
    return true;
}

void SnapCovePinPlugin::snapCoveApplyOcrResult(const QString& id, const SnapCoveOcrResult& result)
{
    SnapCovePinWindow* window = snapCoveWindows_.value(id);
    if (!window)
    {
        return;
    }
    window->snapCoveSetOcrBusy(false);
    window->snapCoveSetOcrResult(result);
    auto recordIt = snapCoveRecords_.find(id);
    if (recordIt != snapCoveRecords_.end())
    {
        recordIt->ocrJson = window->snapCoveOcrResultJson();
    }
    SNAPCOVE_LOG_INFO(QStringLiteral("贴图 OCR 完成: id=%1 行数=%2 文本长度=%3")
                          .arg(id)
                          .arg(result.lines.size())
                          .arg(result.fullText().size()));
    snapCoveOcrUserRequested_.remove(id);
    const bool copyWhenDone = snapCoveOcrCopyWhenDone_.remove(id);
    if (copyWhenDone)
    {
        const QString text = window->snapCoveOcrFullText();
        if (text.isEmpty())
        {
            snapCoveToast(QStringLiteral("pin.toast.noText"),
                          QStringLiteral("贴图没有可复制的文本"));
        }
        else
        {
            if (QClipboard* clipboard = QGuiApplication::clipboard())
            {
                clipboard->setText(text);
            }
            snapCoveToast(QStringLiteral("pin.toast.textCopied"), QStringLiteral("文本已复制"));
        }
    }
    snapCoveScheduleSave();
    snapCoveFinishOcr(id);
}

void SnapCovePinPlugin::snapCoveOcrReady(bool ready, const QString& message)
{
    if (ready)
    {
        SNAPCOVE_LOG_INFO(QStringLiteral("贴图 OCR 引擎已就绪: %1").arg(message));
    }
    else
    {
        SNAPCOVE_LOG_WARN(QStringLiteral("贴图 OCR 引擎不可用: %1").arg(message));
    }
}

void SnapCovePinPlugin::snapCoveOcrFailed(const QString& id, const QString& error,
                                          bool userRequested)
{
    snapCoveOcrCopyWhenDone_.remove(id);
    snapCoveOcrGenerations_[id] = 0;
    if (SnapCovePinWindow* window = snapCoveWindows_.value(id))
    {
        window->snapCoveSetOcrBusy(false);
    }
    SNAPCOVE_LOG_WARN(QStringLiteral("贴图 OCR 失败: %1").arg(error));
    if (userRequested && snapCoveContext_ && snapCoveContext_->output())
    {
        snapCoveContext_->output()->showToast(
            QStringLiteral("%1: %2").arg(
                snapCoveText(QStringLiteral("pin.toast.ocrFailed"), QStringLiteral("文字识别失败")),
                error),
            3500);
    }
    snapCoveFinishOcr(id);
}

bool SnapCovePinPlugin::snapCoveRegisterConfig(QString* error)
{
    if (!snapCoveContext_ || !snapCoveContext_->config())
    {
        return true;
    }
    auto* config = snapCoveContext_->config();
    const auto keyFor = [this](const char* name)
    { return snapCoveContext_->configKey(QString::fromLatin1(name)); };
    const auto makeItem = [&keyFor](const char* name, SnapCoveConfigType type,
                                    const QVariant& defaultValue, const char* labelKey,
                                    const QVariantMap& constraints = {})
    {
        SnapCoveConfigItemSchema item;
        item.key = keyFor(name);
        item.type = type;
        item.defaultValue = defaultValue;
        item.page = QStringLiteral("pin");
        item.group = QStringLiteral("pin");
        item.labelKey = QString::fromLatin1(labelKey);
        item.constraints = constraints;
        return item;
    };

    QVector<SnapCoveConfigItemSchema> items;
    items.append(makeItem("stayOnTop", SnapCoveConfigType::Bool, SnapCovePinDefaults::stayOnTop,
                          "pin.config.stayOnTop"));
    {
        QVariantMap constraints;
        constraints.insert(QStringLiteral("min"), 0.1);
        constraints.insert(QStringLiteral("max"), 1.0);
        constraints.insert(QStringLiteral("step"), 0.05);
        items.append(makeItem("defaultOpacity", SnapCoveConfigType::Double,
                              SnapCovePinDefaults::opacity, "pin.config.defaultOpacity",
                              constraints));
    }
    items.append(makeItem("restoreOnStartup", SnapCoveConfigType::Bool,
                          SnapCovePinDefaults::restoreOnStartup, "pin.config.restoreOnStartup"));
    items.append(makeItem("hideOthersOnCreate", SnapCoveConfigType::Bool,
                          SnapCovePinDefaults::hideOthersOnCreate,
                          "pin.config.hideOthersOnCreate"));
    items.append(makeItem("hideOthersOnShake", SnapCoveConfigType::Bool,
                          SnapCovePinDefaults::hideOthersOnShake, "pin.config.hideOthersOnShake"));
    items.append(makeItem("autoShrink", SnapCoveConfigType::Bool, SnapCovePinDefaults::autoShrink,
                          "pin.config.autoShrink"));
    {
        QVariantMap constraints;
        constraints.insert(QStringLiteral("min"), 1);
        constraints.insert(QStringLiteral("max"), 2000);
        items.append(makeItem("historyLimit", SnapCoveConfigType::Int,
                              SnapCovePinDefaults::historyLimit, "pin.config.historyLimit",
                              constraints));
    }
    {
        QVariantMap constraints;
        constraints.insert(QStringLiteral("min"), 0);
        constraints.insert(QStringLiteral("max"), 600);
        items.append(makeItem("fadeInMs", SnapCoveConfigType::Int, SnapCovePinDefaults::fadeInMs,
                              "pin.config.fadeInMs", constraints));
    }
    {
        QVariantMap constraints;
        constraints.insert(QStringLiteral("options"),
                           QStringList{QStringLiteral("cursor"), QStringLiteral("center")});
        items.append(makeItem("position", SnapCoveConfigType::Enum, QStringLiteral("cursor"),
                              "pin.config.position", constraints));
    }
    items.append(makeItem("allowSelectionHistoryBrowse", SnapCoveConfigType::Bool, true,
                          "pin.config.allowSelectionHistoryBrowse"));
    {
        QVariantMap constraints;
        constraints.insert(QStringLiteral("min"), 0);
        constraints.insert(QStringLiteral("max"), 200);
        items.append(makeItem("historyAreasCount", SnapCoveConfigType::Int, 100,
                              "pin.config.historyAreasCount", constraints));
    }
    items.append(makeItem("ocrAutoDetect", SnapCoveConfigType::Bool, true, "pin.config.autoOcr"));
    items.append(
        makeItem("ocrShowBoxes", SnapCoveConfigType::Bool, false, "pin.config.showOcrBoxes"));
    items.append(
        makeItem("ocrInvertDark", SnapCoveConfigType::Bool, true, "pin.config.ocrInvertDark"));
    {
        QVariantMap constraints;
        constraints.insert(QStringLiteral("min"), 0.3);
        constraints.insert(QStringLiteral("max"), 0.95);
        constraints.insert(QStringLiteral("step"), 0.05);
        items.append(makeItem("ocrConfidence", SnapCoveConfigType::Double, 0.5,
                              "pin.config.ocrConfidence", constraints));
    }
    {
        QVariantMap constraints;
        constraints.insert(QStringLiteral("min"), 960);
        constraints.insert(QStringLiteral("max"), 4096);
        constraints.insert(QStringLiteral("step"), 64);
        items.append(makeItem("ocrDetLimit", SnapCoveConfigType::Int, 2000,
                              "pin.config.ocrDetLimit", constraints));
    }

    QString registerError;
    if (!config->registerSchema(items, &registerError))
    {
        if (error)
        {
            *error = QStringLiteral("贴图插件配置 Schema 注册失败: %1").arg(registerError);
        }
        return false;
    }
    return true;
}

bool SnapCovePinPlugin::snapCoveConfigBool(const QString& key, bool fallback) const
{
    if (!snapCoveContext_ || !snapCoveContext_->config())
    {
        return fallback;
    }
    const QVariant value = snapCoveContext_->config()->value(snapCoveContext_->configKey(key));
    return value.isValid() ? value.toBool() : fallback;
}

int SnapCovePinPlugin::snapCoveConfigInt(const QString& key, int fallback) const
{
    if (!snapCoveContext_ || !snapCoveContext_->config())
    {
        return fallback;
    }
    const QVariant value = snapCoveContext_->config()->value(snapCoveContext_->configKey(key));
    return value.isValid() ? value.toInt() : fallback;
}

qreal SnapCovePinPlugin::snapCoveConfigDouble(const QString& key, qreal fallback) const
{
    if (!snapCoveContext_ || !snapCoveContext_->config())
    {
        return fallback;
    }
    const QVariant value = snapCoveContext_->config()->value(snapCoveContext_->configKey(key));
    return value.isValid() ? value.toDouble() : fallback;
}

QString SnapCovePinPlugin::snapCoveConfigString(const QString& key, const QString& fallback) const
{
    if (!snapCoveContext_ || !snapCoveContext_->config())
    {
        return fallback;
    }
    const QVariant value = snapCoveContext_->config()->value(snapCoveContext_->configKey(key));
    return value.isValid() ? value.toString() : fallback;
}

QStringList SnapCovePinPlugin::snapCoveGroupIds() const
{
    QStringList groups;
    for (auto it = snapCoveRecords_.cbegin(); it != snapCoveRecords_.cend(); ++it)
    {
        if (!groups.contains(it->groupId))
        {
            groups.append(it->groupId);
        }
    }
    if (groups.isEmpty())
    {
        groups.append(SnapCovePinStore::defaultGroupId());
    }
    groups.sort(Qt::CaseInsensitive);
    return groups;
}

bool SnapCovePinPlugin::snapCoveWritePinImages(SnapCovePinRecord* record, const QImage& baseImage,
                                               const QImage& displayImage)
{
    if (!record || !snapCoveStore_ || record->id.isEmpty())
    {
        return false;
    }
    if (!QDir().mkpath(snapCoveStore_->imagesDir()))
    {
        return false;
    }
    const QString baseName = QStringLiteral("%1-base.png").arg(record->id);
    const QString displayName = QStringLiteral("%1.png").arg(record->id);
    const QString basePath = snapCoveStore_->absoluteImagePath(baseName);
    const QString displayPath = snapCoveStore_->absoluteImagePath(displayName);
    const QImage base = baseImage.isNull() ? displayImage : baseImage;
    const QImage display = displayImage.isNull() ? baseImage : displayImage;
    if (!base.save(basePath, "PNG"))
    {
        SNAPCOVE_LOG_WARN(QStringLiteral("写入贴图底图失败: %1").arg(basePath));
        return false;
    }
    if (!display.save(displayPath, "PNG"))
    {
        SNAPCOVE_LOG_WARN(QStringLiteral("写入贴图展示图失败: %1").arg(displayPath));
        return false;
    }
    if (record->kind == QStringLiteral("animation") && !record->animationPath.isEmpty())
    {
        const QFileInfo source(record->animationPath);
        QString suffix = source.suffix().toLower();
        if (suffix.isEmpty())
        {
            suffix = QStringLiteral("anim");
        }
        const QString animationName = QStringLiteral("%1-anim.%2").arg(record->id, suffix);
        const QString animationPath = snapCoveStore_->absoluteImagePath(animationName);
        bool copied = true;
        if (source.absoluteFilePath() != QFileInfo(animationPath).absoluteFilePath())
        {
            if (QFile::exists(animationPath))
            {
                copied = QFile::remove(animationPath);
            }
            copied = copied && QFile::copy(source.absoluteFilePath(), animationPath);
        }
        if (copied)
        {
            record->animationPath = animationName;
        }
        else
        {
            SNAPCOVE_LOG_WARN(
                QStringLiteral("复制动图贴图源文件失败: %1").arg(source.absoluteFilePath()));
            record->kind = QStringLiteral("image");
            record->animationPath.clear();
        }
    }
    record->imageFile = baseName;
    record->displayFile = displayName;
    return true;
}

void SnapCovePinPlugin::snapCovePersistNewPinImages(const QString& id, const QImage& baseImage,
                                                    const QImage& displayImage,
                                                    const QString& animationSource,
                                                    const QString& animationName)
{
    if (!snapCoveStore_ || id.isEmpty() || displayImage.isNull())
    {
        return;
    }
    const QString baseName = QStringLiteral("%1-base.png").arg(id);
    const QString displayName = QStringLiteral("%1.png").arg(id);
    const QString imagesDir = snapCoveStore_->imagesDir();
    const QString basePath = snapCoveStore_->absoluteImagePath(baseName);
    const QString displayPath = snapCoveStore_->absoluteImagePath(displayName);
    const QString animationPath =
        animationName.isEmpty() ? QString() : snapCoveStore_->absoluteImagePath(animationName);
    const QImage base = baseImage.isNull() ? displayImage : baseImage;

    auto* watcher = new QFutureWatcher<SnapCovePinImageWriteResult>();
    snapCovePinImageWrites_.append(watcher);
    QObject::connect(
        watcher, &QFutureWatcherBase::finished, watcher,
        [this, watcher, id, baseName, displayName, animationName]
        {
            snapCovePinImageWrites_.removeAll(watcher);
            const SnapCovePinImageWriteResult outcome = watcher->result();
            watcher->deleteLater();
            if (!snapCoveWindows_.contains(id))
            {
                return;
            }
            auto it = snapCoveRecords_.find(id);
            if (it == snapCoveRecords_.end())
            {
                return;
            }
            if (!outcome.imagesSaved)
            {
                SNAPCOVE_LOG_WARN(outcome.error);
                snapCoveToast(QStringLiteral("pin.toast.saveFailed"),
                              QStringLiteral("无法保存贴图图片"));
                snapCoveRemovePin(id, false);
                return;
            }
            it->imageFile = baseName;
            it->displayFile = displayName;
            if (outcome.animationRequested)
            {
                SnapCovePinWindow* window = snapCoveWindows_.value(id);
                if (outcome.animationCopied && window)
                {
                    QString playbackError;
                    if (window->snapCovePlayAnimation(
                            snapCoveStore_->absoluteImagePath(animationName), &playbackError))
                    {
                        it->kind = QStringLiteral("animation");
                        it->animationPath = animationName;
                        window->snapCoveSetKind(it->kind);
                        snapCoveScheduleSave();
                        return;
                    }
                    SNAPCOVE_LOG_WARN(QStringLiteral("播放已保存的动图贴图失败: %1 (%2)")
                                          .arg(animationName, playbackError));
                }
                else if (!outcome.animationCopied)
                {
                    SNAPCOVE_LOG_WARN(outcome.error);
                }
                if (window)
                {
                    window->snapCoveStopAnimation();
                    window->snapCoveSetKind(QStringLiteral("image"));
                }
                it->kind = QStringLiteral("image");
                it->animationPath.clear();
            }
            snapCoveScheduleSave();
        });
    watcher->setFuture(QtConcurrent::run(
        [imagesDir, basePath, displayPath, animationSource, animationPath, base,
         displayImage]() -> SnapCovePinImageWriteResult
        {
            SnapCovePinImageWriteResult result;
            result.animationRequested = !animationSource.isEmpty() && !animationPath.isEmpty();
            if (!QDir().mkpath(imagesDir))
            {
                result.error = QStringLiteral("无法创建贴图图片目录: %1").arg(imagesDir);
                return result;
            }
            if (!base.save(basePath, "PNG"))
            {
                result.error = QStringLiteral("写入贴图底图失败: %1").arg(basePath);
                return result;
            }
            if (!displayImage.save(displayPath, "PNG"))
            {
                result.error = QStringLiteral("写入贴图展示图失败: %1").arg(displayPath);
                return result;
            }
            result.imagesSaved = true;
            if (!result.animationRequested)
            {
                return result;
            }
            if (QFileInfo(animationSource).absoluteFilePath() ==
                QFileInfo(animationPath).absoluteFilePath())
            {
                result.animationCopied = true;
                return result;
            }
            if (QFile::exists(animationPath) && !QFile::remove(animationPath))
            {
                result.error = QStringLiteral("无法替换动图贴图源文件: %1").arg(animationPath);
                return result;
            }
            if (!QFile::copy(animationSource, animationPath))
            {
                result.error = QStringLiteral("复制动图贴图源文件失败: %1").arg(animationSource);
                return result;
            }
            result.animationCopied = true;
            return result;
        }));
}

void SnapCovePinPlugin::snapCoveFlushImageWrites()
{
    const QVector<QFutureWatcherBase*> watchers = snapCovePinImageWrites_;
    for (QFutureWatcherBase* watcher : watchers)
    {
        if (!watcher)
        {
            continue;
        }
        watcher->waitForFinished();
        QCoreApplication::sendPostedEvents(watcher, QEvent::FutureCallOut);
    }
}

void SnapCovePinPlugin::snapCoveSyncRecord(const QString& id)
{
    SnapCovePinWindow* window = snapCoveWindows_.value(id);
    auto it = snapCoveRecords_.find(id);
    if (!window || it == snapCoveRecords_.end())
    {
        return;
    }
    it->geometryDip = window->snapCoveGlobalGeometry();
    it->opacity = window->snapCoveOpacity();
    it->rotation = window->snapCoveRotation();
    it->flipHorizontal = window->snapCoveFlipHorizontal();
    it->flipVertical = window->snapCoveFlipVertical();
    it->locked = window->snapCoveLocked();
    it->mouseThrough = window->snapCoveMouseThrough();
    it->alwaysOnTop = window->snapCoveAlwaysOnTop();
    it->keepRatio = window->snapCoveKeepRatio();
    it->visible = window->snapCoveUserVisible();
    it->annotationJson = window->snapCoveAnnotationJson();
    it->kind = window->snapCoveKind();
    it->title = window->snapCoveTitle();
    it->sourceText = window->snapCoveSourceText();
    it->filePath = window->snapCoveFilePath();
    it->grayscale = window->snapCoveGrayscale();
    it->invert = window->snapCoveInvert();
    it->brightness = window->snapCoveBrightness();
}

void SnapCovePinPlugin::snapCoveScheduleSave()
{
    if (snapCoveStarted_ && snapCoveSaveTimer_ && !snapCoveSaveTimer_->isActive())
    {
        snapCoveSaveTimer_->start();
    }
}

void SnapCovePinPlugin::snapCoveSaveNow()
{
    if (!snapCoveStore_)
    {
        return;
    }
    SnapCovePinDocument document;
    document.activeGroupId = snapCoveActiveGroupId_;
    for (auto it = snapCoveRecords_.begin(); it != snapCoveRecords_.end(); ++it)
    {
        if (snapCoveWindows_.contains(it.key()))
        {
            snapCoveSyncRecord(it.key());
            document.pins.append(*it);
        }
    }
    for (int index = snapCoveRestoreIndex_; index < snapCovePendingRestore_.size(); ++index)
    {
        document.pins.append(snapCovePendingRestore_.at(index));
    }
    document.closed = snapCoveClosed_;

    QString error;
    if (!snapCoveStore_->save(document, &error))
    {
        SNAPCOVE_LOG_WARN(error);
    }
}

bool SnapCovePinPlugin::snapCoveLoadDocument()
{
    if (!snapCoveStore_)
    {
        return false;
    }
    snapCovePendingRestore_.clear();
    snapCoveRestoreIndex_ = 0;
    snapCoveRestoredCount_ = 0;
    SnapCovePinDocument document;
    QString error;
    if (!snapCoveStore_->load(&document, &error))
    {
        SNAPCOVE_LOG_WARN(error);
        return false;
    }
    snapCoveActiveGroupId_ = document.activeGroupId;
    snapCoveClosed_ = document.closed;

    if (!snapCoveConfigBool(QStringLiteral("restoreOnStartup"),
                            SnapCovePinDefaults::restoreOnStartup))
    {
        const qint64 now = QDateTime::currentMSecsSinceEpoch();
        for (SnapCovePinRecord record : document.pins)
        {
            record.closedAtMs = now;
            record.visible = true;
            snapCoveClosed_.append(record);
        }
        return true;
    }

    snapCovePendingRestore_.reserve(document.pins.size());
    for (const SnapCovePinRecord& record : document.pins)
    {
        if (record.id.isEmpty())
        {
            continue;
        }
        snapCovePendingRestore_.append(record);
    }
    return true;
}

void SnapCovePinPlugin::snapCoveScheduleRestore()
{
    if (!snapCoveStarted_ || snapCoveTaskContext_ == nullptr ||
        snapCoveRestoreIndex_ >= snapCovePendingRestore_.size())
    {
        return;
    }
    QTimer::singleShot(8, snapCoveTaskContext_, [this] { snapCoveRestoreNextPin(); });
}

void SnapCovePinPlugin::snapCoveRestoreNextPin()
{
    if (!snapCoveStarted_ || !snapCoveStore_ ||
        snapCoveRestoreIndex_ >= snapCovePendingRestore_.size())
    {
        return;
    }

    const SnapCovePinRecord record = snapCovePendingRestore_.at(snapCoveRestoreIndex_++);
    if (!record.id.isEmpty())
    {
        const QString basePath = snapCoveStore_->absoluteImagePath(record.imageFile);
        const QString displayPath = snapCoveStore_->absoluteImagePath(
            record.displayFile.isEmpty() ? record.imageFile : record.displayFile);
        QImage baseImage(basePath);
        QImage displayImage(displayPath);
        if (baseImage.isNull() && displayImage.isNull())
        {
            SNAPCOVE_LOG_WARN(QStringLiteral("贴图图片缺失，跳过恢复: %1").arg(record.imageFile));
            snapCoveScheduleRestore();
            return;
        }
        if (baseImage.isNull())
        {
            baseImage = displayImage;
        }
        if (displayImage.isNull())
        {
            displayImage = baseImage;
        }
        SnapCovePinRecord restored = record;
        if (!restored.geometryDip.isValid() || restored.geometryDip.width() < 40 ||
            restored.geometryDip.height() < 40)
        {
            const QRect fallback =
                snapCoveGeometryForImage(displayImage, QPoint(), true, snapCoveRestoredCount_);
            restored.geometryDip = fallback;
            SNAPCOVE_LOG_WARN(QStringLiteral("贴图几何无效，已重置位置: %1").arg(record.id));
        }
        if (snapCoveAddWindow(restored, baseImage, displayImage, true))
        {
            ++snapCoveRestoredCount_;
        }
    }

    if (snapCoveRestoreIndex_ < snapCovePendingRestore_.size())
    {
        snapCoveScheduleRestore();
        return;
    }
    snapCoveApplyGroupFilter();
    SNAPCOVE_LOG_INFO(QStringLiteral("贴图恢复完成: %1 张").arg(snapCoveRestoredCount_));
}

QRect SnapCovePinPlugin::snapCoveGeometryForImage(const QImage& image, const QPoint& positionDip,
                                                  bool useCursor, int cascadeIndex) const
{
    const int margin = SnapCovePinWindow::snapCoveFrameMargin();
    QScreen* screen = QGuiApplication::screenAt(useCursor ? QCursor::pos() : positionDip);
    if (!screen)
    {
        screen = QGuiApplication::primaryScreen();
    }
    const qreal dpr = screen && screen->devicePixelRatio() > 0.0 ? screen->devicePixelRatio() : 1.0;
    QSize content(qRound(image.width() / dpr), qRound(image.height() / dpr));
    content = content.expandedTo(QSize(64, 48));

    const QRect available = screen ? screen->availableGeometry() : QRect(0, 0, 1920, 1080);
    const QSize maximum(qMax(64, int(available.width() * 0.8)),
                        qMax(48, int(available.height() * 0.8)));
    if (snapCoveConfigBool(QStringLiteral("autoShrink"), SnapCovePinDefaults::autoShrink) &&
        (content.width() > maximum.width() || content.height() > maximum.height()))
    {
        content.scale(maximum, Qt::KeepAspectRatio);
    }

    const QString positionMode =
        snapCoveConfigString(QStringLiteral("position"), QStringLiteral("cursor"));
    QPoint topLeft;
    if (positionMode == QStringLiteral("center"))
    {
        topLeft = available.center() -
                  QPoint(content.width() / 2 + margin, content.height() / 2 + margin);
    }
    else if (useCursor || positionDip.isNull())
    {
        topLeft = QCursor::pos() + QPoint(24 + 24 * cascadeIndex, 24 + 24 * cascadeIndex) -
                  QPoint(margin, margin);
    }
    else
    {
        topLeft = positionDip - QPoint(margin, margin);
    }
    QSize outer(content.width() + 2 * margin, content.height() + 2 * margin);
    topLeft.setX(std::clamp(topLeft.x(), available.left() + 4,
                            qMax(available.left() + 4, available.right() - outer.width() - 4)));
    topLeft.setY(std::clamp(topLeft.y(), available.top() + 4,
                            qMax(available.top() + 4, available.bottom() - outer.height() - 4)));
    return QRect(topLeft, outer);
}

QString SnapCovePinPlugin::snapCoveText(const QString& key, const QString& fallback) const
{
    return snapCoveTranslate(snapCoveContext_->translation(), key, fallback);
}

QString SnapCovePinPlugin::snapCoveGroupName(const QString& groupId) const
{
    if (groupId == SnapCovePinStore::defaultGroupId())
    {
        return snapCoveText(QStringLiteral("pin.group.default"), QStringLiteral("默认分组"));
    }
    return groupId;
}

void SnapCovePinPlugin::snapCoveToast(const QString& key, const QString& fallback) const
{
    if (snapCoveContext_ && snapCoveContext_->output())
    {
        snapCoveContext_->output()->showToast(snapCoveText(key, fallback));
    }
}

}

SNAPCOVE_REGISTER_STATIC_PLUGIN(SnapCovePinPlugin, snapcove::SnapCovePinPlugin)
