// @Author      ：幸运锦鲤
// @Time        : 2026-11-12
// @version     : C++
// @Update time : 2026-12-23
// @Description : 覆盖层窗口管理实现

#include <snapcove/SnapCoveOverlayManager.h>

#include <snapcove/SnapCoveCaptureServiceInterface.h>
#include <snapcove/SnapCoveCoordinateMapper.h>
#include <snapcove/SnapCoveCrashHandler.h>
#include <snapcove/SnapCoveHistoryServiceInterface.h>
#include <snapcove/SnapCoveLog.h>
#include <snapcove/SnapCoveOverlayWindow.h>
#include <snapcove/SnapCovePlatformServiceInterface.h>
#include <snapcove/SnapCovePopupLayer.h>
#include <snapcove/SnapCoveShotHistoryKeys.h>
#include <snapcove/SnapCoveTranslationInterface.h>
#if defined(Q_OS_MACOS)
#include <snapcove/SnapCoveMacSupport.h>
#endif

#include <QApplication>
#include <QClipboard>
#include <QCursor>
#include <QDateTime>
#include <QDialog>
#include <QGuiApplication>
#include <QKeyEvent>
#include <QKeySequence>
#include <QMenu>
#include <QPointer>
#include <QWidget>

#include <QtConcurrent/QtConcurrentRun>

#if defined(Q_OS_LINUX)
#include <snapcove/SnapCoveLinuxSession.h>
#include <snapcove/SnapCoveX11Support.h>
#elif defined(Q_OS_WIN)
#include <windows.h>
#endif

#include <algorithm>
#include <limits>
#include <utility>

namespace snapcove
{

namespace
{

constexpr int snapCoveOverlayHandleRadius = 10;

#if defined(Q_OS_LINUX)
bool snapCoveUseX11InputPassthrough()
{
    return !snapcove::snapCoveIsWaylandSession();
}
#endif

bool snapCoveResolveHistoryDesktopOrigin(const QRect& selectionRect, const QPoint& recordedOrigin,
                                         const QRect& target, const QSize& desktopSize,
                                         QPoint* origin)
{
    if (selectionRect.isEmpty() || !desktopSize.isValid())
    {
        return false;
    }
    QPoint resolved = recordedOrigin;
    if (selectionRect.translated(resolved) != target)
    {
        resolved = selectionRect == target ? QPoint() : target.topLeft() - selectionRect.topLeft();
    }
    QRect desktopRect(resolved, desktopSize);
    if (!desktopRect.contains(target))
    {
        resolved = target.topLeft() - selectionRect.topLeft();
        desktopRect = QRect(resolved, desktopSize);
    }
    if (!desktopRect.intersects(target))
    {
        return false;
    }
    if (origin)
    {
        *origin = resolved;
    }
    return true;
}

const SnapCoveCaptureFrame* snapCoveFrameAtDipPoint(const QVector<SnapCoveCaptureFrame>& frames,
                                                    const QPoint& dip)
{
    const SnapCoveCaptureFrame* nearest = nullptr;
    qint64 nearestDistance = std::numeric_limits<qint64>::max();
    for (const SnapCoveCaptureFrame& frame : frames)
    {
        if (frame.screen.geometryDip.contains(dip))
        {
            return &frame;
        }
        const QPoint center = frame.screen.geometryDip.center();
        const qint64 dx = qint64(dip.x()) - center.x();
        const qint64 dy = qint64(dip.y()) - center.y();
        const qint64 distance = dx * dx + dy * dy;
        if (distance < nearestDistance)
        {
            nearestDistance = distance;
            nearest = &frame;
        }
    }
    return nearest;
}

const SnapCoveCaptureFrame*
snapCoveFrameAtPhysicalPoint(const QVector<SnapCoveCaptureFrame>& frames, const QPoint& physical)
{
    const SnapCoveCaptureFrame* nearest = nullptr;
    qint64 nearestDistance = std::numeric_limits<qint64>::max();
    for (const SnapCoveCaptureFrame& frame : frames)
    {
        if (frame.screen.geometryPx.contains(physical))
        {
            return &frame;
        }
        const QPoint center = frame.screen.geometryPx.center();
        const qint64 dx = qint64(physical.x()) - center.x();
        const qint64 dy = qint64(physical.y()) - center.y();
        const qint64 distance = dx * dx + dy * dy;
        if (distance < nearestDistance)
        {
            nearestDistance = distance;
            nearest = &frame;
        }
    }
    return nearest;
}

QPoint snapCoveFallbackCursorPhysical(const QVector<SnapCoveCaptureFrame>& frames)
{
    const QPoint dip = QCursor::pos();
    for (const SnapCoveCaptureFrame& frame : frames)
    {
        if (!QRectF(frame.screen.geometryDip).contains(QPointF(dip)))
        {
            continue;
        }
        const qreal dpr = snapCoveSafeDpr(frame.screen.dpr);
        const QPointF local = QPointF(dip) - QPointF(frame.screen.geometryDip.topLeft());
        return QPoint(frame.screen.geometryPx.left() + qRound(local.x() * dpr),
                      frame.screen.geometryPx.top() + qRound(local.y() * dpr));
    }
    return dip;
}

QRect snapCoveFramesBoundsPhysical(const QVector<SnapCoveCaptureFrame>& frames)
{
    QRect bounds;
    for (const SnapCoveCaptureFrame& frame : frames)
    {
        if (frame.screen.geometryPx.isEmpty())
        {
            continue;
        }
        bounds = bounds.isNull() ? frame.screen.geometryPx : bounds.united(frame.screen.geometryPx);
    }
    return bounds;
}

void snapCoveCloseCaptureBlockingPopups()
{
    const QWidgetList topLevels = QApplication::topLevelWidgets();
    for (QWidget* widget : topLevels)
    {
        if (!widget || !widget->isVisible())
        {
            continue;
        }
        const Qt::WindowType windowType = widget->windowType();
        if (windowType == Qt::Popup || windowType == Qt::ToolTip)
        {
            widget->close();
            continue;
        }
        if (widget->property("snapCoveTransientPopup").toBool())
        {
            widget->hide();
        }
    }
}

bool snapCoveIsMaskWindow(QWidget* widget)
{
    return widget && widget->objectName() == QStringLiteral("snapCoveOverlayWindow");
}

bool snapCoveIsCaptureChrome(QWidget* widget)
{
    if (!widget)
    {
        return false;
    }
    if (widget->property("snapCoveCaptureChrome").toBool())
    {
        return true;
    }
    if (qobject_cast<QMenu*>(widget))
    {
        return true;
    }
    const QString name = widget->objectName();
    if (name.startsWith(QLatin1String("snapCoveInline")))
    {
        return true;
    }
    const Qt::WindowType windowType = widget->windowType();
    if (windowType == Qt::ToolTip || windowType == Qt::Popup)
    {
        return true;
    }
    return false;
}

#if !defined(Q_OS_LINUX)
void snapCoveRaiseOwnOverlayWindows()
{
    for (QWidget* widget : QApplication::topLevelWidgets())
    {
        if (!widget || !widget->isVisible() || !snapCoveIsMaskWindow(widget))
        {
            continue;
        }
        widget->raise();
    }
}
#endif

}

QString snapCoveOverlayCancelActionId()
{
    return QStringLiteral("snapcove.overlay.cancel");
}

bool snapCoveChromeLayerFor(QWidget* widget, SnapCoveChromeLayer* layer)
{
    if (!widget || !layer)
    {
        return false;
    }
    if (snapCoveIsMaskWindow(widget))
    {
        *layer = SnapCoveChromeLayer::Mask;
        return true;
    }
    if (!snapCoveIsCaptureChrome(widget))
    {
        return false;
    }
    const Qt::WindowType windowType = widget->windowType();
    if (windowType == Qt::ToolTip || windowType == Qt::Popup)
    {
        *layer = SnapCoveChromeLayer::Popup;
        return true;
    }
    const QString name = widget->objectName();
    if (name == QStringLiteral("snapCoveInlineToolBar"))
    {
        *layer = SnapCoveChromeLayer::Toolbar;
    }
    else if (name == QStringLiteral("snapCoveInlineStylePopup"))
    {
        *layer = SnapCoveChromeLayer::StylePopup;
    }
    else
    {
        *layer = SnapCoveChromeLayer::Content;
    }
    return true;
}

SnapCoveOverlayManager::SnapCoveOverlayManager(SnapCovePlatformServiceInterface* platform,
                                               SnapCoveTranslationInterface* translation,
                                               QObject* parent)
    : QObject(parent), snapCovePlatform_(platform), snapCoveTranslation_(translation),
      snapCoveController_(2, snapCoveOverlayHandleRadius)
{
    snapCoveAutoConfirmTimer_.setSingleShot(true);
    connect(&snapCoveAutoConfirmTimer_, &QTimer::timeout, this,
            [this]
            {
                if (snapCoveActive_)
                {
                    finishCopy();
                }
            });

    snapCoveHoverRefreshTimer_.setInterval(60);
    connect(&snapCoveHoverRefreshTimer_, &QTimer::timeout, this,
            [this]
            {
                if (!snapCoveActive_ || snapCoveFinishing_ || !snapCovePlatform_ ||
                    !snapCoveOptions_.smartWindowSelection())
                {
                    return;
                }

                if (snapCoveOptions_.uiElementDetection() && snapCoveOptions_.uiAutomationEnabled)
                {
                    snapCoveHoverUiaChecked_ = false;
                }
                snapCoveUpdateHoverWindow();
            });

    snapCoveHoverDeferTimer_.setSingleShot(true);
    snapCoveHoverDeferTimer_.setInterval(35);
    connect(&snapCoveHoverDeferTimer_, &QTimer::timeout, this,
            [this] { snapCoveUpdateHoverWindow(); });

    snapCovePrepareWindowTimer_.setSingleShot(true);
    snapCovePrepareWindowTimer_.setInterval(140);
    connect(&snapCovePrepareWindowTimer_, &QTimer::timeout, this,
            [this] { snapCoveFlushPreparedWindow(); });

    if (qApp)
    {
        qApp->installEventFilter(this);
    }
}

SnapCoveOverlayManager::~SnapCoveOverlayManager()
{
    if (qApp)
    {
        qApp->removeEventFilter(this);
    }
    closeWindows();
}

bool SnapCoveOverlayManager::eventFilter(QObject* watched, QEvent* event)
{
    if (event && event->type() == QEvent::KeyPress &&
        snapCoveHandleHistoryKey(static_cast<QKeyEvent*>(event)))
    {
        return true;
    }
    if (!snapCoveMaskLayerVisible())
    {
        return QObject::eventFilter(watched, event);
    }
    const QEvent::Type type = event->type();
    if (snapCoveKeptVisible_ && (type == QEvent::MouseMove || type == QEvent::Enter) &&
        snapCoveCursorOverCaptureChrome())
    {
        ensureCaptureChromeOnTop();
    }
    if (type == QEvent::MouseMove)
    {

        snapCoveEnsurePointerGrab();
        return QObject::eventFilter(watched, event);
    }
    if (type == QEvent::MouseButtonRelease)
    {

        snapCoveEnsurePointerGrab();
        return QObject::eventFilter(watched, event);
    }
    if (type == QEvent::Enter)
    {
        snapCoveEnsurePointerGrab();
        return QObject::eventFilter(watched, event);
    }
    if (type != QEvent::WindowActivate && type != QEvent::Show)
    {
        return QObject::eventFilter(watched, event);
    }
    auto* widget = qobject_cast<QWidget*>(watched);
    if (!widget || !widget->isWindow())
    {
        return QObject::eventFilter(watched, event);
    }

    if (snapCoveIsCaptureChrome(widget))
    {
        snapCoveRestackMaskWindows();
        return QObject::eventFilter(watched, event);
    }
    snapCoveApplyMaskLayer();
#if defined(Q_OS_MACOS)
    if (qobject_cast<QDialog*>(widget))
    {
        const quintptr windowNumber =
            snapcove::mac::windowNumberForNativeView(quintptr(widget->winId()));
        if (windowNumber != 0)
        {
            snapcove::mac::promoteOverlayWindow(windowNumber);
        }
        const QPointer<QWidget> guarded(widget);
        QTimer::singleShot(0, this,
                           [guarded]()
                           {
                               if (!guarded)
                               {
                                   return;
                               }
                               const quintptr delayed =
                                   snapcove::mac::windowNumberForNativeView(
                                       quintptr(guarded->winId()));
                               if (delayed != 0)
                               {
                                   snapcove::mac::promoteOverlayWindow(delayed);
                               }
                           });
    }
#endif
    requestRepaint();
    return QObject::eventFilter(watched, event);
}

bool SnapCoveOverlayManager::isActive() const
{
    return snapCoveActive_ || snapCoveKeptVisible_;
}

bool SnapCoveOverlayManager::snapCoveMaskLayerVisible() const
{
    return (snapCoveActive_ || snapCoveKeptVisible_) && !snapCoveFinishing_ &&
           !snapCoveOverlaysSuspended_;
}

void SnapCoveOverlayManager::snapCoveRestackMaskWindows()
{
    if (!snapCoveMaskLayerVisible())
    {
        return;
    }
    QVector<QWidget*> masks;
    QVector<QWidget*> content;
    QVector<QWidget*> toolbar;
    QVector<QWidget*> stylePopup;
    QVector<QWidget*> popups;
    for (QWidget* widget : QApplication::topLevelWidgets())
    {
        if (!widget || !widget->isVisible())
        {
            continue;
        }
        SnapCoveChromeLayer layer = SnapCoveChromeLayer::Content;
        if (!snapCoveChromeLayerFor(widget, &layer))
        {
            continue;
        }
        switch (layer)
        {
        case SnapCoveChromeLayer::Mask:
            masks.append(widget);
            break;
        case SnapCoveChromeLayer::Content:
            content.append(widget);
            break;
        case SnapCoveChromeLayer::Toolbar:
            toolbar.append(widget);
            break;
        case SnapCoveChromeLayer::StylePopup:
            stylePopup.append(widget);
            break;
        case SnapCoveChromeLayer::Popup:
            popups.append(widget);
            break;
        }
    }
    const auto orderedChrome = [&content, &toolbar, &stylePopup, &popups]
    {
        QVector<QWidget*> chrome;
        chrome.reserve(content.size() + toolbar.size() + stylePopup.size() + popups.size());
        chrome += content;
        chrome += toolbar;
        chrome += stylePopup;
        chrome += popups;
        return chrome;
    }();
#if defined(Q_OS_LINUX)
    if (snapcove::snapCoveIsWaylandSession())
    {
        for (QWidget* widget : masks)
        {
            if (widget)
            {
                widget->raise();
            }
        }
        for (QWidget* widget : orderedChrome)
        {
            if (widget)
            {
                widget->raise();
            }
        }
    }
    else
    {
        for (QWidget* widget : masks)
        {
            const quintptr handle = quintptr(widget->winId());
            if (handle != 0)
            {
                snapcove::x11::raiseWindow(handle);
            }
        }
        for (QWidget* widget : orderedChrome)
        {
            const quintptr handle = quintptr(widget->winId());
            if (handle != 0)
            {
                snapcove::x11::raiseWindow(handle);
            }
        }
    }
#elif defined(Q_OS_WIN)
    QVector<HWND> maskHandles;
    for (QWidget* widget : masks)
    {
        const HWND handle = reinterpret_cast<HWND>(widget->winId());
        if (handle)
        {
            maskHandles.append(handle);
        }
    }
    QVector<HWND> chromeHandles;
    for (QWidget* widget : orderedChrome)
    {
        const HWND handle = reinterpret_cast<HWND>(widget->winId());
        if (handle)
        {
            chromeHandles.append(handle);
        }
    }
    if (!maskHandles.isEmpty() && !chromeHandles.isEmpty())
    {
        const HWND anchor = chromeHandles.first();
        for (const HWND mask : maskHandles)
        {
            SetWindowPos(mask, anchor, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
        }
        for (const HWND handle : chromeHandles)
        {
            SetWindowPos(handle, HWND_TOP, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
        }
    }
#else
    for (QWidget* widget : masks)
    {
#if defined(Q_OS_MACOS)
        const quintptr windowNumber =
            snapcove::mac::windowNumberForNativeView(quintptr(widget->winId()));
        if (windowNumber != 0)
        {
            snapcove::mac::setWindowLevel(windowNumber, snapcove::mac::statusWindowLevel);
        }
#endif
        widget->raise();
    }
    for (QWidget* widget : orderedChrome)
    {
#if defined(Q_OS_MACOS)
        const quintptr windowNumber =
            snapcove::mac::windowNumberForNativeView(quintptr(widget->winId()));
        if (windowNumber != 0)
        {
            snapcove::mac::promoteOverlayWindow(windowNumber);
        }
#endif
        widget->raise();
    }
#endif
    snapcove::SnapCovePopupLayer::promoteVisiblePopups();
}

void SnapCoveOverlayManager::snapCoveEnsurePointerGrab()
{
    if (!(snapCoveActive_ || snapCoveKeptVisible_) || snapCoveFinishing_ ||
        snapCoveOverlaysSuspended_)
    {
        return;
    }

    if (snapCoveKeptVisible_)
    {
        snapCoveReleasePointerGrab();
        return;
    }
    SnapCoveOverlayWindow* window = snapCoveWindows_.value(snapCoveActiveIndex_);
    if (!window)
    {
        window = snapCoveWindows_.value(0);
    }
    if (!window || !window->isVisible())
    {
        return;
    }
    if (snapCoveMouseGrabWindow_.data() == window)
    {
        return;
    }
    if (snapCoveMouseGrabWindow_)
    {
        snapCoveMouseGrabWindow_->releaseMouse();
    }

    window->grabMouse();
    if (QWidget::mouseGrabber() != window)
    {

        return;
    }
    snapCoveMouseGrabWindow_ = window;
}

void SnapCoveOverlayManager::snapCoveReleasePointerGrab()
{
    if (!snapCoveMouseGrabWindow_)
    {
        return;
    }
    if (QWidget::mouseGrabber() == snapCoveMouseGrabWindow_.data())
    {
        snapCoveMouseGrabWindow_->releaseMouse();
    }
    snapCoveMouseGrabWindow_.clear();
}

bool SnapCoveOverlayManager::snapCoveCursorOverCaptureChrome() const
{
    return isPointOverCaptureChrome(QCursor::pos());
}

bool SnapCoveOverlayManager::isPointOverCaptureChrome(const QPoint& global) const
{
    for (QWidget* widget : QApplication::topLevelWidgets())
    {
        if (!widget || !widget->isVisible() || snapCoveIsMaskWindow(widget) ||
            !snapCoveIsCaptureChrome(widget))
        {
            continue;
        }
        if (widget->windowType() == Qt::ToolTip)
        {
            continue;
        }
        if (widget->frameGeometry().contains(global))
        {
            return true;
        }
    }
    return false;
}

void SnapCoveOverlayManager::ensureCaptureChromeOnTop()
{
    if (!snapCoveMaskLayerVisible() || !snapCoveKeptVisible_)
    {
        return;
    }
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    if (now - snapCoveLastChromeRestackMs_ < 120)
    {
        return;
    }
    snapCoveLastChromeRestackMs_ = now;
    snapCoveRestackMaskWindows();
}

void SnapCoveOverlayManager::snapCoveApplyMaskLayer()
{
    if (!snapCoveMaskLayerVisible())
    {
        return;
    }
    int blocked = 0;
    for (QWidget* widget : QApplication::topLevelWidgets())
    {
        if (!widget || !widget->isVisible() || snapCoveIsMaskWindow(widget) ||
            snapCoveIsCaptureChrome(widget))
        {
            continue;
        }
        if (qobject_cast<QDialog*>(widget))
        {
            continue;
        }
        const quintptr handle = quintptr(widget->winId());
        if (handle == 0)
        {
            continue;
        }
        int existing = -1;
        for (int index = 0; index < snapCoveInputBlockedWindows_.size(); ++index)
        {
            if (snapCoveInputBlockedWindows_[index].widget.data() == widget)
            {
                existing = index;
                break;
            }
        }
#if defined(Q_OS_LINUX)
        if (snapCoveUseX11InputPassthrough())
        {
            if (existing >= 0)
            {
                if (!snapcove::x11::windowInputPassthrough(handle))
                {
                    snapcove::x11::setWindowInputPassthrough(handle, true);
                }
                MaskBlockedWindow& entry = snapCoveInputBlockedWindows_[existing];
                if (entry.frameHandle == 0)
                {
                    const quintptr frame = snapcove::x11::parentWindow(handle);
                    if (frame != 0 && !snapcove::x11::windowInputPassthrough(frame) &&
                        snapcove::x11::setWindowInputPassthrough(frame, true))
                    {
                        entry.frameHandle = frame;
                    }
                }
                continue;
            }

            if (snapcove::x11::windowInputPassthrough(handle))
            {
                continue;
            }
            if (!snapcove::x11::setWindowInputPassthrough(handle, true))
            {
                continue;
            }
            MaskBlockedWindow entry;
            entry.widget = QPointer<QWidget>(widget);

            const quintptr frame = snapcove::x11::parentWindow(handle);
            if (frame != 0 && !snapcove::x11::windowInputPassthrough(frame) &&
                snapcove::x11::setWindowInputPassthrough(frame, true))
            {
                entry.frameHandle = frame;
            }
            snapCoveInputBlockedWindows_.append(entry);
        }
        else
#endif
        {
            if (existing >= 0)
            {
                continue;
            }
            if (widget->testAttribute(Qt::WA_TransparentForMouseEvents))
            {
                continue;
            }
            widget->setAttribute(Qt::WA_TransparentForMouseEvents, true);
            MaskBlockedWindow entry;
            entry.widget = QPointer<QWidget>(widget);
            snapCoveInputBlockedWindows_.append(entry);
        }
        ++blocked;
    }
    snapCoveRestackMaskWindows();
    snapCoveEnsurePointerGrab();
    if (blocked > 0)
    {
        SNAPCOVE_LOG_INFO(
            logcategory::Overlay,
            QStringLiteral("遮罩层级：%1 个本进程普通窗口已设为输入穿透并置于遮罩之下")
                .arg(snapCoveInputBlockedWindows_.size()));
    }
}

void SnapCoveOverlayManager::snapCoveRestoreMaskLayer()
{
    if (snapCoveInputBlockedWindows_.isEmpty())
    {
        return;
    }
    const int count = snapCoveInputBlockedWindows_.size();
#if defined(Q_OS_LINUX)
    const bool useX11Passthrough = snapCoveUseX11InputPassthrough();
#endif
    for (const MaskBlockedWindow& entry : snapCoveInputBlockedWindows_)
    {
#if defined(Q_OS_LINUX)
        if (useX11Passthrough && entry.frameHandle != 0)
        {
            snapcove::x11::setWindowInputPassthrough(entry.frameHandle, false);
        }
#endif
        QWidget* widget = entry.widget.data();
        if (!widget)
        {
            continue;
        }
#if defined(Q_OS_LINUX)
        if (useX11Passthrough)
        {
            snapcove::x11::setWindowInputPassthrough(quintptr(widget->winId()), false);
        }
        else
#endif
        {
            widget->setAttribute(Qt::WA_TransparentForMouseEvents, false);
        }
    }
    snapCoveInputBlockedWindows_.clear();
    SNAPCOVE_LOG_INFO(logcategory::Overlay,
                      QStringLiteral("遮罩层级：已恢复 %1 个本进程窗口的输入属性").arg(count));
}

bool SnapCoveOverlayManager::isKeptVisible() const
{
    return snapCoveKeptVisible_;
}

void SnapCoveOverlayManager::setCaptureService(SnapCoveCaptureServiceInterface* capture)
{
    snapCoveCapture_ = capture;
}

bool SnapCoveOverlayManager::begin(const QVector<SnapCoveCaptureFrame>& frames,
                                   const SnapCoveOverlayOptions& options, Callback onFinished,
                                   QString* error)
{
    QImage preloadedDesktop;
    QString preloadedAnnotationJson;
    qint64 preloadedRecordId = 0;
    if (!snapCoveActive_ && options.initialShotHistoryRecordId > 0 &&
        options.editOnInitialShotHistory && options.allowShotHistoryBrowse &&
        options.historyService && options.shotHistoryCount > 0)
    {
        const int wanted = std::clamp(options.shotHistoryCount, 0, 1000);
        const QVector<SnapCoveHistoryRecord> all =
            options.historyService->records(QString(), 1001, 0, nullptr);
        int seen = 0;
        for (const SnapCoveHistoryRecord& record : all)
        {
            if (record.desktopPath.isEmpty() || record.selectionRect.isEmpty())
            {
                continue;
            }
            if (++seen > wanted)
            {
                break;
            }
            if (record.id == options.initialShotHistoryRecordId)
            {
                preloadedDesktop = QImage(record.desktopPath);
                if (!preloadedDesktop.isNull())
                {
                    preloadedAnnotationJson =
                        options.historyService->annotationJson(record.id);
                    preloadedRecordId = record.id;
                }
                break;
            }
        }
    }
    if (snapCoveKeptVisible_)
    {
        SNAPCOVE_LOG_INFO(logcategory::Overlay,
                          QStringLiteral("上一次内联遮罩仍保留，先清理再开始新选区"));
        dismissKeptOverlay();
    }
    if (snapCoveActive_)
    {
        if (error)
        {
            *error = QStringLiteral("遮罩已经处于活动状态");
        }
        return false;
    }

    snapCoveCloseCaptureBlockingPopups();
    if (frames.isEmpty())
    {
        if (error)
        {
            *error = QStringLiteral("没有可显示的冻结帧");
        }
        return false;
    }
    for (const SnapCoveCaptureFrame& frame : frames)
    {
        if (frame.image.isNull() || frame.screen.geometryPx.isEmpty() ||
            frame.screen.geometryDip.isEmpty())
        {
            if (error)
            {
                *error = QStringLiteral("冻结帧或屏幕信息无效: %1").arg(frame.screen.name);
            }
            return false;
        }
    }
    if (!onFinished)
    {
        if (error)
        {
            *error = QStringLiteral("缺少选区完成回调");
        }
        return false;
    }

    snapCoveFrames_ = frames;
    snapCoveScreens_.clear();
    snapCoveScreens_.reserve(frames.size());
    for (const SnapCoveCaptureFrame& frame : frames)
    {
        snapCoveScreens_.append(frame.screen);
    }
    snapCoveOptions_ = options;
    snapCoveSelectionHistory_.setStorePath(options.historyStorePath);
    if (!options.historyStorePath.trimmed().isEmpty())
    {
        QString historyError;
        if (!snapCoveSelectionHistory_.load(&historyError) && !historyError.isEmpty())
        {
            SNAPCOVE_LOG_WARN(logcategory::Overlay, historyError);
        }
    }
    snapCoveSelectionHistory_.setCapacity(options.historyAreasCount);
    snapCoveSelectionHistory_.reset();
    snapCoveCancelShotLoad();
    snapCoveRegionRecords_.clear();
    snapCoveRegionRecordsLoaded_ = false;
    snapCoveClearRegionHistoryFrame();
    snapCoveShotRecords_.clear();
    snapCoveShotDesktop_ = QImage();
    snapCoveShotDesktopPath_.clear();
    snapCoveShotDesktopRecordId_ = 0;
    snapCoveHistoryDesktopCache_.clear();
    snapCoveHistoryDesktopCacheOrder_.clear();
    snapCoveShotDesktopOrigin_ = QPoint();
    snapCoveShotSelection_ = QRect();
    snapCoveShotSavedSelection_ = QRect();
    snapCoveShotAnnotationJson_.clear();
    snapCoveShotRecordId_ = 0;
    snapCoveShotIndex_ = 0;
    snapCoveShotLoaded_ = false;
    snapCoveAutoEditShotRecordId_ =
        (options.editOnInitialShotHistory && options.initialShotHistoryRecordId > 0)
            ? options.initialShotHistoryRecordId
            : 0;
    if (options.allowShotHistoryBrowse && options.historyService)
    {
        snapCoveLoadShotRecords();
    }
    if (preloadedRecordId > 0 && !preloadedDesktop.isNull())
    {
        snapCoveCacheHistoryDesktop(preloadedRecordId, preloadedDesktop, preloadedAnnotationJson);
    }
    snapCoveColorFormat_ = options.colorFormat;
    snapCoveCallback_ = std::move(onFinished);
    snapCoveStartedMs_ = QDateTime::currentMSecsSinceEpoch();
    snapCoveFinishing_ = false;
    snapCoveHoverWindow_ = SnapCoveWindowInfo{};
    snapCoveHoverElementInfo_ = SnapCoveWindowInfo{};
    snapCoveSelectedWindow_ = SnapCoveWindowInfo{};
    snapCoveHoverPoint_ = QPoint();
    snapCoveHoverScopePoint_ = QPoint();
    snapCoveHoverScopeCollapsed_ = false;
    snapCoveHoverUiaChecked_ = false;
    snapCoveHoverCheckedMs_ = 0;
    snapCoveLastElementProbeMs_ = 0;
    snapCovePressPoint_ = QPoint();
    snapCovePressPending_ = false;
    snapCovePressActive_ = false;
    snapCovePressHadSelection_ = false;

    QRect bounds;
    for (const SnapCoveCaptureFrame& frame : frames)
    {
        bounds = bounds.isNull() ? frame.screen.geometryPx : bounds.united(frame.screen.geometryPx);
    }
    snapCoveController_.clear();
    snapCoveController_.setBounds(bounds);
    snapCoveController_.setSelection(options.hasInitialSelection ? options.initialSelectionPhysical
                                                                 : QRect());
    snapCoveHistoryCurrentSelection_ = snapCoveController_.selection();

    for (int index = 0; index < snapCoveFrames_.size(); ++index)
    {
        auto* window = new SnapCoveOverlayWindow(this, index, snapCoveFrames_[index]);
        window->setGeometry(snapCoveFrames_[index].screen.geometryDip);
        window->snapCovePrepareFirstFrame();
#if defined(Q_OS_LINUX)
        if (snapcove::snapCoveIsWaylandSession())
        {
            if (QScreen* targetScreen =
                    QGuiApplication::screenAt(snapCoveFrames_[index].screen.geometryDip.center()))
            {
                window->setScreen(targetScreen);
            }
            window->showFullScreen();
        }
        else
        {
            snapcove::x11::setWindowBackgroundImage(
                quintptr(window->winId()), window->snapCoveRenderMaskedFirstFrame());
            window->showFullScreen();
        }
#else
        window->show();
#endif
        window->raise();
        snapCoveWindows_.append(window);
    }

    snapCoveActive_ = true;
    snapCoveActiveIndex_ = indexAtPhysical(cursorPhysical());
    if (snapCoveActiveIndex_ < 0)
    {
        snapCoveActiveIndex_ = 0;
    }
    focusWindow(snapCoveActiveIndex_);
    focusWindow(snapCoveActiveIndex_);
    requestRepaint();
    snapCoveBindCancelShortcut();
    QTimer::singleShot(80, this,
                       [this]
                       {
                           if (snapCoveActive_ && !snapCoveFinishing_)
                           {
                               focusWindow(snapCoveActiveIndex_);
                           }
                       });

    SNAPCOVE_LOG_INFO(logcategory::Overlay,
                      QStringLiteral("遮罩已显示: %1 个屏幕，初始选区=%2")
                          .arg(snapCoveWindows_.size())
                          .arg(snapCoveController_.selection().isNull()
                                   ? QStringLiteral("无")
                                   : QStringLiteral("%1,%2 %3x%4")
                                         .arg(snapCoveController_.selection().x())
                                         .arg(snapCoveController_.selection().y())
                                         .arg(snapCoveController_.selection().width())
                                         .arg(snapCoveController_.selection().height())));

    snapCoveUpdateHoverWindow();
    requestRepaint();

#if defined(Q_OS_MACOS)
    snapcove::mac::setOverlayChromeGuard(true);
#endif
    snapCoveApplyMaskLayer();

    if (snapCoveOptions_.autoConfirmCopyAfterMs > 0)
    {
        snapCoveAutoConfirmTimer_.start(snapCoveOptions_.autoConfirmCopyAfterMs);
    }
    if (snapCoveOptions_.smartWindowSelection())
    {
        snapCoveHoverRefreshTimer_.start();
    }
    if (snapCoveOptions_.initialShotHistoryRecordId > 0 && snapCoveOptions_.allowShotHistoryBrowse
        && snapCoveOptions_.historyService && !snapCoveShotRecords_.isEmpty())
    {
        for (int i = 0; i < snapCoveShotRecords_.size(); ++i)
        {
            if (snapCoveShotRecords_.at(i).id == snapCoveOptions_.initialShotHistoryRecordId)
            {
                snapCoveRequestShotRecord(-i - 1);
                break;
            }
        }
    }
    return true;
}

void SnapCoveOverlayManager::cancel()
{
    if (!snapCoveActive_ && snapCoveKeptVisible_)
    {
        dismissKeptOverlay();
        return;
    }
    finish(SnapCoveOverlayOutcome::Cancelled);
}

void SnapCoveOverlayManager::dismissKeptOverlay()
{
    if (!snapCoveKeptVisible_)
    {
        return;
    }
    SnapCoveCrashHandler::recordTrace("app: dismissKeptOverlay begin");
    closeWindows();
    snapCoveFrames_.clear();
    snapCoveController_.clear();
    snapCoveShotRecords_.clear();
    snapCoveShotDesktop_ = QImage();
    snapCoveShotDesktopOrigin_ = QPoint();
    snapCoveShotSelection_ = QRect();
    snapCoveShotSavedSelection_ = QRect();
    snapCoveShotAnnotationJson_.clear();
    snapCoveShotRecordId_ = 0;
    snapCoveShotIndex_ = 0;
    snapCoveShotLoaded_ = false;
    snapCoveActive_ = false;
    snapCoveFinishing_ = false;
    SNAPCOVE_LOG_INFO(logcategory::Overlay, QStringLiteral("内联标注结束，关闭保留的遮罩"));
    if (snapCoveReselectionCallback_)
    {
        snapCoveReselectionCallback_();
    }
}

bool SnapCoveOverlayManager::showShotHistoryFromKept(qint64 recordId, QString* error)
{
    if (!snapCoveKeptVisible_ || snapCoveActive_ || snapCoveFinishing_)
    {
        if (error)
        {
            *error = QStringLiteral("保留遮罩未处于可切换历史截图状态");
        }
        return false;
    }
    if (recordId == 0)
    {
        snapCoveCancelShotLoad();
        snapCoveKeptVisible_ = false;
        snapCoveActive_ = true;
        snapCoveFinishing_ = false;
        snapCoveSelectedWindow_ = SnapCoveWindowInfo{};
        snapCoveHoverWindow_ = SnapCoveWindowInfo{};
        snapCoveHoverElementInfo_ = SnapCoveWindowInfo{};
        snapCoveHoverScopeCollapsed_ = false;
        snapCoveHoverUiaChecked_ = false;
        snapCoveLastElementProbeMs_ = 0;
        snapCovePressPending_ = false;
        snapCovePressActive_ = false;
        snapCovePressHadSelection_ = false;
        snapCoveAutoEditShotRecordId_ = 0;
        for (SnapCoveOverlayWindow* window : snapCoveWindows_)
        {
            if (window)
            {
                window->setKeptVisible(false);
            }
        }
        snapCoveBindCancelShortcut();
        snapCoveApplyMaskLayer();
        // 保留遮罩在 Windows/macOS 上带 NOACTIVATE/WA_ShowWithoutActivating，
        // 从内联编辑器切回后必须显式恢复焦点，保证三端键盘操作一致。
        focusWindow(snapCoveActiveIndex_);
        snapCoveRestoreLiveShot();
        snapCoveUpdateHoverWindow();
        requestRepaint();
        SNAPCOVE_LOG_INFO(logcategory::Overlay,
                          QStringLiteral("保留遮罩返回实时画面"));
        return true;
    }
    if (recordId < 0 || !snapCoveOptions_.historyService ||
        !snapCoveOptions_.allowShotHistoryBrowse)
    {
        if (error)
        {
            *error = QStringLiteral("历史截图翻页未启用");
        }
        return false;
    }
    if (!snapCoveShotLoaded_)
    {
        snapCoveLoadShotRecords();
    }
    int index = -1;
    for (int i = 0; i < snapCoveShotRecords_.size(); ++i)
    {
        if (snapCoveShotRecords_.at(i).id == recordId)
        {
            index = i;
            break;
        }
    }
    if (index < 0)
    {
        if (error)
        {
            *error = QStringLiteral("未找到历史截图记录: #%1").arg(recordId);
        }
        return false;
    }

    snapCoveCancelShotLoad();
    snapCoveKeptVisible_ = false;
    snapCoveActive_ = true;
    snapCoveFinishing_ = false;
    snapCoveSelectedWindow_ = SnapCoveWindowInfo{};
    snapCoveHoverWindow_ = SnapCoveWindowInfo{};
    snapCoveHoverElementInfo_ = SnapCoveWindowInfo{};
    snapCoveHoverScopeCollapsed_ = false;
    snapCoveHoverUiaChecked_ = false;
    snapCoveLastElementProbeMs_ = 0;
    snapCovePressPending_ = false;
    snapCovePressActive_ = false;
    snapCovePressHadSelection_ = false;
    snapCoveAutoEditShotRecordId_ = recordId;
    for (SnapCoveOverlayWindow* window : snapCoveWindows_)
    {
        if (window)
        {
            window->setKeptVisible(false);
        }
    }
    snapCoveBindCancelShortcut();
    snapCoveApplyMaskLayer();
    focusWindow(snapCoveActiveIndex_);
    SNAPCOVE_LOG_INFO(logcategory::Overlay,
                      QStringLiteral("保留遮罩直接翻到历史截图: 记录 #%1 index=%2")
                          .arg(recordId)
                          .arg(-index - 1));
    snapCoveRequestShotRecord(-index - 1);
    return true;
}

void SnapCoveOverlayManager::beginReselection(int index)
{
    if (!snapCoveKeptVisible_ || snapCoveActive_ || snapCoveFinishing_)
    {
        return;
    }
    snapCoveKeptVisible_ = false;
    snapCoveActive_ = true;
    snapCoveFinishing_ = false;
    snapCoveActiveIndex_ = index >= 0 ? index : 0;
    snapCoveSelectedWindow_ = SnapCoveWindowInfo{};
    snapCoveHoverWindow_ = SnapCoveWindowInfo{};
    snapCoveHoverElementInfo_ = SnapCoveWindowInfo{};
    snapCoveHoverScopeCollapsed_ = false;
    snapCoveHoverUiaChecked_ = false;
    snapCoveLastElementProbeMs_ = 0;
    snapCovePressPending_ = false;
    snapCovePressActive_ = false;
    snapCovePressHadSelection_ = false;
    snapCoveClearRegionHistoryFrame();
    if (snapCoveShotIndex_ != 0)
    {
        snapCoveRestoreLiveShot();
        snapCoveController_.clear();
        snapCoveShotSavedSelection_ = QRect();
    }
    for (SnapCoveOverlayWindow* window : snapCoveWindows_)
    {
        if (window)
        {
            window->setKeptVisible(false);
        }
    }
    snapCoveBindCancelShortcut();
    if (snapCoveOptions_.smartWindowSelection())
    {
        snapCoveHoverRefreshTimer_.start();
    }
    focusWindow(snapCoveActiveIndex_);
    snapCoveUpdateHoverWindow();
    snapCoveApplyMaskLayer();
    SNAPCOVE_LOG_INFO(logcategory::Overlay, QStringLiteral("保留遮罩上重新开始框选"));
    emit reselectionStarted();
    if (snapCoveReselectionCallback_)
    {
        snapCoveReselectionCallback_();
    }
    handlePress(snapCoveActiveIndex_);
}

void SnapCoveOverlayManager::setReselectionCallback(std::function<void()> callback)
{
    snapCoveReselectionCallback_ = std::move(callback);
}

void SnapCoveOverlayManager::setOverlaysSuspended(bool suspended)
{
    if (snapCoveOverlaysSuspended_ == suspended)
    {
        return;
    }
    snapCoveOverlaysSuspended_ = suspended;
    for (SnapCoveOverlayWindow* window : snapCoveWindows_)
    {
        if (window)
        {
            window->setSuspended(suspended);
        }
    }
    if (suspended)
    {
        snapCoveHoverRefreshTimer_.stop();
        snapCoveReleasePointerGrab();

        snapCoveRestoreMaskLayer();
        SNAPCOVE_LOG_INFO(logcategory::Overlay, QStringLiteral("遮罩交互已挂起（确认弹窗）"));
    }
    else
    {
        snapCoveApplyMaskLayer();
        if (snapCoveOptions_.smartWindowSelection() && (snapCoveActive_ || snapCoveKeptVisible_))
        {
            snapCoveHoverRefreshTimer_.start();
        }
        SNAPCOVE_LOG_INFO(logcategory::Overlay, QStringLiteral("遮罩交互已恢复（确认弹窗结束）"));
    }
}

void SnapCoveOverlayManager::finishCopy()
{
    finish(SnapCoveOverlayOutcome::CopyRequested);
}

void SnapCoveOverlayManager::finishSave()
{
    finish(SnapCoveOverlayOutcome::SaveRequested);
}

SnapCoveSelectionController& SnapCoveOverlayManager::controller()
{
    return snapCoveController_;
}

const SnapCoveSelectionController& SnapCoveOverlayManager::controller() const
{
    return snapCoveController_;
}

const QVector<SnapCoveCaptureFrame>& SnapCoveOverlayManager::frames() const
{
    return snapCoveFrames_;
}

const SnapCoveOverlayOptions& SnapCoveOverlayManager::options() const
{
    return snapCoveOptions_;
}

int SnapCoveOverlayManager::activeIndex() const
{
    return snapCoveActiveIndex_;
}

QPoint SnapCoveOverlayManager::cursorPhysical() const
{
    if (snapCovePlatform_)
    {
        snapCoveLastCursorPhysical_ = snapCovePlatform_->cursorPositionPhysical();
        return snapCoveLastCursorPhysical_;
    }
    snapCoveLastCursorPhysical_ = snapCoveFallbackCursorPhysical(snapCoveFrames_);
    return snapCoveLastCursorPhysical_;
}

QPoint SnapCoveOverlayManager::lastCursorPhysical() const
{
    return snapCoveLastCursorPhysical_;
}

QString SnapCoveOverlayManager::text(const QString& key, const QString& fallback) const
{
    if (!snapCoveTranslation_)
    {
        return fallback;
    }
    const QString translated = snapCoveTranslation_->text(key);
    return translated == key ? fallback : translated;
}

const SnapCoveWindowInfo& SnapCoveOverlayManager::hoverWindow() const
{
    return snapCoveHoverWindow_;
}

bool SnapCoveOverlayManager::hasHoverWindow() const
{
    return snapCoveHoverWindow_.valid && !snapCoveController_.hasSelection();
}

bool SnapCoveOverlayManager::canToggleHoverScope() const
{
    if (!snapCoveActive_ || snapCoveFinishing_ || snapCoveController_.hasSelection())
    {
        return false;
    }
    if (!snapCoveOptions_.uiElementDetection() || !snapCoveHoverWindow_.valid)
    {
        return false;
    }
    if (snapCoveHoverScopeCollapsed_)
    {
        return snapCoveHoverElementInfo_.valid;
    }
    return snapCoveHoverWindow_.topLevelHandle != 0 &&
           snapCoveHoverWindow_.nativeHandle != snapCoveHoverWindow_.topLevelHandle &&
           !snapCoveHoverWindow_.topLevelFramePhysical.isEmpty();
}

bool SnapCoveOverlayManager::canBrowseSelectionHistory() const
{
    if (!snapCoveActive_ || snapCoveFinishing_ || !snapCoveOptions_.allowSelectionHistoryBrowse ||
        snapCoveSelectionHistory_.isEmpty())
    {
        return false;
    }
    return !snapCoveOptions_.historyPrevKey.isEmpty() ||
           !snapCoveOptions_.historyNextKey.isEmpty();
}

bool SnapCoveOverlayManager::canBrowseShotHistory() const
{
    if (!snapCoveActive_ || snapCoveFinishing_ || !snapCoveOptions_.allowShotHistoryBrowse ||
        !snapCoveOptions_.historyService)
    {
        return false;
    }
    if (snapCoveOptions_.shotHistoryPrevKey.isEmpty() &&
        snapCoveOptions_.shotHistoryNextKey.isEmpty())
    {
        return false;
    }
    return snapCoveShotLoaded_ && !snapCoveShotRecords_.isEmpty();
}

SnapCoveColorFormat SnapCoveOverlayManager::colorFormat() const
{
    return snapCoveColorFormat_;
}

void SnapCoveOverlayManager::setColorFormat(SnapCoveColorFormat format)
{
    if (snapCoveColorFormat_ == format)
    {
        return;
    }
    snapCoveColorFormat_ = format;
    SNAPCOVE_LOG_INFO(
        logcategory::Overlay,
        QStringLiteral("取色器颜色格式切换为 %1").arg(snapCoveColorFormatKey(format)));
    for (SnapCoveOverlayWindow* window : snapCoveWindows_)
    {
        if (window)
        {
            window->snapCoveInvalidateTextCache();
        }
    }
    requestRepaint();
}

QColor SnapCoveOverlayManager::colorAt(const QPoint& physical) const
{
    for (const SnapCoveCaptureFrame& frame : snapCoveFrames_)
    {
        const QRect screenPx = frame.screen.geometryPx;
        if (frame.image.isNull() || screenPx.isEmpty() || !screenPx.contains(physical))
        {
            continue;
        }
        const QPoint local = physical - screenPx.topLeft();
        const int x = std::clamp(int(qreal(local.x()) * frame.image.width() / screenPx.width()), 0,
                                 frame.image.width() - 1);
        const int y = std::clamp(int(qreal(local.y()) * frame.image.height() / screenPx.height()),
                                 0, frame.image.height() - 1);
        return frame.image.pixelColor(x, y);
    }
    return QColor(0, 0, 0);
}

QString SnapCoveOverlayManager::copyColorAtCursor()
{
    const QPoint cursor = cursorPhysical();
    const QColor color = colorAt(cursor);
    const QString value = snapCoveColorValue(color, snapCoveColorFormat_);
    if (QClipboard* clipboard = QGuiApplication::clipboard())
    {
        clipboard->setText(value);
    }
    SNAPCOVE_LOG_INFO(logcategory::Overlay, QStringLiteral("取色器复制颜色值: %1").arg(value));
    return value;
}

void SnapCoveOverlayManager::handlePress(int index)
{
    if (!snapCoveActive_ || snapCoveFinishing_)
    {
        return;
    }
    if (snapCoveRegionHistoryFrameActive_)
    {
        const SnapCoveSelectionController::Handle hit = SnapCoveSelectionController::hitTest(
            snapCoveController_.selection(), cursorPhysical(), snapCoveController_.handleRadius());
        if (hit == SnapCoveSelectionController::Handle::None)
        {
            snapCoveClearRegionHistoryFrame();
        }
    }
    snapCoveSelectionHistory_.reset();
    if (snapCoveShotIndex_ != 0)
    {
        snapCoveRestoreLiveShot();
        snapCoveController_.clear();
        snapCoveShotSavedSelection_ = QRect();
        requestRepaint();
    }
    snapCoveActiveIndex_ = index;
    if (index >= 0 && index < snapCoveFrames_.size())
    {
        const qreal dpr =
            snapCoveFrames_[index].screen.dpr > 0.0 ? snapCoveFrames_[index].screen.dpr : 1.0;
        snapCoveController_.setHandleRadius(std::max(1, qRound(snapCoveOverlayHandleRadius * dpr)));
    }
    const QPoint cursor = cursorPhysical();
    snapCovePressPoint_ = cursor;
    snapCovePressActive_ = true;
    snapCovePressHadSelection_ = snapCoveController_.hasSelection();
    snapCovePressPending_ = false;

    if (snapCovePressHadSelection_)
    {
        snapCoveController_.press(cursor);
    }
    else if (snapCoveOptions_.smartWindowSelection())
    {
        snapCovePressPending_ = true;
    }
    else
    {
        snapCoveController_.press(cursor);
    }
    requestRepaint();
}

void SnapCoveOverlayManager::handleMove(int index)
{
    if (!snapCoveActive_ || snapCoveFinishing_)
    {
        return;
    }

    const QPoint cursor = cursorPhysical();
    const int cursorIndex = indexAtPhysical(cursor);
    const int targetIndex = cursorIndex >= 0 ? cursorIndex : index;
    if (targetIndex >= 0 && targetIndex != snapCoveActiveIndex_)
    {
        const int previous = snapCoveActiveIndex_;
        snapCoveActiveIndex_ = targetIndex;
        for (int candidate : {previous, targetIndex})
        {
            SnapCoveOverlayWindow* window = snapCoveWindows_.value(candidate);
            if (window)
            {
                window->update();
            }
        }
        snapCoveLastActiveIndex_ = targetIndex;
    }
    if (snapCovePressPending_)
    {
        if ((cursor - snapCovePressPoint_).manhattanLength() >= snapCoveDragThreshold(index))
        {
            snapCovePressPending_ = false;
            snapCoveHoverWindow_ = SnapCoveWindowInfo{};
            snapCoveController_.press(snapCovePressPoint_);
            snapCoveController_.move(cursor);
        }
    }
    else if (snapCoveController_.interaction() != SnapCoveSelectionController::Interaction::None)
    {
        const bool holdSelectedWindow =
            snapCoveSelectedWindow_.valid &&
            snapCoveController_.interaction() == SnapCoveSelectionController::Interaction::Moving &&
            (cursor - snapCovePressPoint_).manhattanLength() < snapCoveDragThreshold(index);
        if (!holdSelectedWindow)
        {
            snapCoveController_.move(cursor);
            if (snapCoveSelectedWindow_.valid &&
                snapCoveController_.selection() != snapCoveSelectedWindow_.framePhysical)
            {
                snapCoveSelectedWindow_ = SnapCoveWindowInfo{};
            }
        }
    }

    const bool hoverInteractive =
        snapCoveOptions_.smartWindowSelection() && snapCovePlatform_ &&
        !snapCoveController_.hasSelection() &&
        snapCoveController_.interaction() == SnapCoveSelectionController::Interaction::None;
    if (hoverInteractive)
    {

        if (snapCoveHoverWindow_.valid && !snapCoveHoverWindow_.framePhysical.contains(cursor))
        {
            snapCoveHoverWindow_ = SnapCoveWindowInfo{};
            snapCoveHoverElementInfo_ = SnapCoveWindowInfo{};
            if (snapCovePreparedWindowHandle_ != 0)
            {
                if (snapCoveCapture_)
                {
                    snapCoveCapture_->prepareWindowCapture(0, false);
                }
                snapCovePreparedWindowHandle_ = 0;
            }
        }

        snapCoveHoverDeferTimer_.start();
    }
    else
    {
        snapCoveUpdateHoverWindow();
    }
    snapCoveInvalidateInteractive(snapCoveLastInteractiveSelection_,
                                  snapCoveController_.selection(), snapCoveLastInteractiveCursor_,
                                  cursor, snapCoveLastInteractiveHover_,
                                  snapCoveHoverWindow_.framePhysical);
}

void SnapCoveOverlayManager::handleRelease(int index)
{
    Q_UNUSED(index)
    if (!snapCoveActive_ || snapCoveFinishing_)
    {
        return;
    }
    if (!snapCovePressActive_)
    {
        return;
    }
    snapCovePressActive_ = false;

    const QPoint cursor = cursorPhysical();
    const bool regionHistoryBrowse = snapCoveRegionHistoryFrameActive_ ||
                                     snapCoveRegionLoadInFlight_ ||
                                     !snapCoveRegionLoadTarget_.isNull();
    const bool browseMode =
        (snapCoveOptions_.allowSelectionHistoryBrowse && snapCoveOptions_.hasInitialSelection) ||
        regionHistoryBrowse;

    if (snapCovePressPending_)
    {
        snapCovePressPending_ = false;
        if (snapCoveSelectWindowAt(cursor))
        {
            if (snapCoveOptions_.confirmOnSelectionRelease && !browseMode)
            {
                SNAPCOVE_LOG_INFO(logcategory::Overlay,
                                  QStringLiteral("窗口已选中，直接采集并进入标注流程"));
                finishCopy();
            }
            return;
        }
        cancel();
        return;
    }

    const SnapCoveSelectionController::Interaction interaction = snapCoveController_.interaction();
    const bool clickWithoutDrag =
        snapCovePressHadSelection_ &&
        interaction == SnapCoveSelectionController::Interaction::Moving &&
        (cursor - snapCovePressPoint_).manhattanLength() < snapCoveDragThreshold(index);
    snapCovePressHadSelection_ = false;
    snapCoveController_.release(cursor);
    if (snapCoveRegionHistoryFrameActive_ &&
        snapCoveController_.selection() != snapCoveRegionHistorySelection_)
    {
        snapCoveRegionHistorySelection_ = snapCoveController_.selection();
        snapCoveRegionHistoryRecordId_ = 0;
        snapCoveRegionHistoryAnnotationJson_.clear();
    }
    else if (!snapCoveRegionHistoryFrameActive_ && !snapCoveRegionLoadTarget_.isNull() &&
             snapCoveController_.selection() != snapCoveRegionLoadTarget_)
    {
        snapCoveClearRegionHistoryFrame();
    }
    snapCoveSelectionHistory_.reset();
    snapCoveHistoryCurrentSelection_ = snapCoveController_.selection();
    if (!snapCoveController_.hasSelection())
    {
        if (snapCoveSelectWindowAt(cursor))
        {
            if (snapCoveOptions_.confirmOnSelectionRelease && !browseMode)
            {
                SNAPCOVE_LOG_INFO(logcategory::Overlay,
                                  QStringLiteral("改选窗口，直接采集并进入标注流程"));
                finishCopy();
            }
            return;
        }
        cancel();
        return;
    }
    if (snapCoveOptions_.confirmOnSelectionRelease && !browseMode &&
        (interaction == SnapCoveSelectionController::Interaction::Creating ||
         interaction == SnapCoveSelectionController::Interaction::Moving ||
         interaction == SnapCoveSelectionController::Interaction::Resizing || clickWithoutDrag))
    {
        SNAPCOVE_LOG_INFO(logcategory::Overlay, QStringLiteral("选区确认，自动进入标注流程"));
        finishCopy();
        return;
    }
    updateActiveWindowForCursor();
    requestRepaint();
}

void SnapCoveOverlayManager::handleDoubleClick(int index)
{
    Q_UNUSED(index)
    if (!snapCoveActive_ || snapCoveFinishing_)
    {
        return;
    }
    if (snapCoveController_.hasSelection() &&
        snapCoveController_.selection().contains(cursorPhysical()))
    {
        finishCopy();
    }
}

void SnapCoveOverlayManager::handleKeyPress(int index, QKeyEvent* event)
{
    Q_UNUSED(index)
    if (!snapCoveActive_ || snapCoveFinishing_ || !event)
    {
        if (snapCoveKeptVisible_ && event && event->key() == Qt::Key_Escape)
        {
            event->accept();
            dismissKeptOverlay();
        }
        return;
    }

    if (snapCoveHandleHistoryKey(event))
    {
        return;
    }

    const bool control = event->modifiers().testFlag(Qt::ControlModifier);
    const bool shift = event->modifiers().testFlag(Qt::ShiftModifier);

    switch (event->key())
    {
    case Qt::Key_Escape:
        cancel();
        event->accept();
        return;
    case Qt::Key_Return:
    case Qt::Key_Enter:
        finishCopy();
        event->accept();
        return;
    case Qt::Key_C:
        if (control)
        {
            finishCopy();
            event->accept();
            return;
        }
        copyColorAtCursor();
        event->accept();
        return;
    case Qt::Key_S:
        if (control)
        {
            finishSave();
            event->accept();
            return;
        }
        break;
    case Qt::Key_Shift:
        if (!event->isAutoRepeat())
        {
            setColorFormat(snapCoveColorFormat_ == SnapCoveColorFormat::Hex
                               ? SnapCoveColorFormat::Rgb
                               : SnapCoveColorFormat::Hex);
        }
        event->accept();
        return;
    case Qt::Key_Tab:
    case Qt::Key_Backtab:
        snapCoveToggleHoverScope();
        event->accept();
        return;
    case Qt::Key_Left:
    case Qt::Key_Right:
    case Qt::Key_Up:
    case Qt::Key_Down:
    {
        snapCoveSelectedWindow_ = SnapCoveWindowInfo{};
        const int dx = event->key() == Qt::Key_Left ? -1 : event->key() == Qt::Key_Right ? 1 : 0;
        const int dy = event->key() == Qt::Key_Up ? -1 : event->key() == Qt::Key_Down ? 1 : 0;
        snapCoveController_.nudge(dx, dy, shift, control);
        requestRepaint();
        event->accept();
        return;
    }
    default:
        break;
    }

    event->ignore();
}

bool SnapCoveOverlayManager::snapCoveHandleHistoryKey(QKeyEvent* event)
{
    if (!snapCoveActive_ || snapCoveFinishing_ || !event || event->isAutoRepeat())
    {
        return false;
    }
    const QKeySequence pressed(event->keyCombination());
    if (snapCoveOptions_.allowShotHistoryBrowse && snapCoveOptions_.historyService)
    {
        if (!snapCoveOptions_.shotHistoryPrevKey.isEmpty() &&
            pressed == snapCoveOptions_.shotHistoryPrevKey)
        {
            navigateShotHistory(-1);
            event->accept();
            return true;
        }
        if (!snapCoveOptions_.shotHistoryNextKey.isEmpty() &&
            pressed == snapCoveOptions_.shotHistoryNextKey)
        {
            navigateShotHistory(1);
            event->accept();
            return true;
        }
    }
    if (snapCoveOptions_.allowSelectionHistoryBrowse && !snapCoveSelectionHistory_.isEmpty())
    {
        if (!snapCoveOptions_.historyPrevKey.isEmpty() &&
            pressed == snapCoveOptions_.historyPrevKey)
        {
            bool applied = false;
            navigateSelectionHistory(-1, &applied);
            event->accept();
            return true;
        }
        if (!snapCoveOptions_.historyNextKey.isEmpty() &&
            pressed == snapCoveOptions_.historyNextKey)
        {
            bool applied = false;
            navigateSelectionHistory(1, &applied);
            event->accept();
            return true;
        }
    }
    return false;
}

bool SnapCoveOverlayManager::snapCoveApplyHistorySelection(const QRect& physical)
{
    if (!snapCoveActive_ || snapCoveFinishing_ || physical.isEmpty())
    {
        return false;
    }
    const QRect bounds = snapCoveController_.bounds();
    if (!bounds.isEmpty() && !bounds.contains(physical))
    {
        return false;
    }
    snapCoveSelectedWindow_ = SnapCoveWindowInfo{};
    snapCoveController_.setSelection(physical);
    if (!snapCoveController_.hasSelection())
    {
        return false;
    }
    const QRect applied = snapCoveController_.selection();
    const int index = indexAtPhysical(applied.center());
    if (index >= 0 && index != snapCoveActiveIndex_)
    {
        snapCoveActiveIndex_ = index;
        focusWindow(index);
    }
    if (!snapCoveApplyRegionHistoryRecord(applied))
    {
        snapCoveClearRegionHistoryFrame();
    }
    snapCoveUpdateHoverWindow();
    requestRepaint();
    return true;
}

void SnapCoveOverlayManager::snapCoveLoadRegionRecords()
{
    snapCoveRegionRecordsLoaded_ = true;
    snapCoveRegionRecords_.clear();
    SnapCoveHistoryServiceInterface* history = snapCoveOptions_.historyService;
    if (!history || !history->isEnabled())
    {
        return;
    }
    const int wanted = std::clamp(snapCoveOptions_.historyAreasCount, 0, 200);
    if (wanted <= 0)
    {
        return;
    }
    QString loadError;
    const QVector<SnapCoveHistoryRecord> all = history->records(QString(), 1001, 0, &loadError);
    if (!loadError.isEmpty())
    {
        SNAPCOVE_LOG_WARN(logcategory::Overlay,
                          QStringLiteral("读取区域历史底图失败: %1").arg(loadError));
    }
    snapCoveRegionRecords_.reserve(all.size());
    for (const SnapCoveHistoryRecord& record : all)
    {
        if (record.desktopPath.isEmpty() || record.selectionRect.isEmpty())
        {
            continue;
        }
        snapCoveRegionRecords_.append(record);
        if (snapCoveRegionRecords_.size() >= wanted)
        {
            break;
        }
    }
}

bool SnapCoveOverlayManager::snapCoveApplyRegionHistoryRecord(const QRect& physical)
{
    if (!snapCoveOptions_.historyService || physical.isEmpty())
    {
        return false;
    }
    if (!snapCoveRegionRecordsLoaded_)
    {
        snapCoveLoadRegionRecords();
    }
    const QRect target = physical.normalized();
    if (snapCoveRegionHistoryFrameActive_ && snapCoveRegionHistorySelection_ == target)
    {
        return true;
    }

    QVector<int> candidates;
    const auto addCandidate = [&candidates](int index)
    {
        if (!candidates.contains(index))
        {
            candidates.append(index);
        }
    };
    for (int index = 0; index < snapCoveRegionRecords_.size(); ++index)
    {
        const SnapCoveHistoryRecord& record = snapCoveRegionRecords_.at(index);
        const QRect local = record.selectionRect.normalized();
        if (!local.isEmpty() && local.translated(record.desktopOrigin) == target)
        {
            addCandidate(index);
        }
    }
    for (int index = 0; index < snapCoveRegionRecords_.size(); ++index)
    {
        const SnapCoveHistoryRecord& record = snapCoveRegionRecords_.at(index);
        const QRect local = record.selectionRect.normalized();
        if (!local.isEmpty() && local == target)
        {
            addCandidate(index);
        }
    }
    for (int index = 0; index < snapCoveRegionRecords_.size(); ++index)
    {
        const SnapCoveHistoryRecord& record = snapCoveRegionRecords_.at(index);
        const QRect local = record.selectionRect.normalized();
        if (!local.isEmpty() && local.size() == target.size())
        {
            addCandidate(index);
        }
    }
    constexpr int snapCoveRegionHistoryCandidateLimit = 24;
    while (candidates.size() > snapCoveRegionHistoryCandidateLimit)
    {
        candidates.removeLast();
    }
    if (candidates.isEmpty())
    {
        return false;
    }

    snapCoveClearRegionHistoryFrame();
    snapCoveRegionLoadTarget_ = target;
    snapCoveStartRegionHistoryLoad(target, candidates, 0);
    return true;
}

void SnapCoveOverlayManager::snapCoveStartRegionHistoryLoad(const QRect& target,
                                                            const QVector<int>& candidates,
                                                            int position)
{
    if (position < 0 || position >= candidates.size())
    {
        snapCoveRegionLoadInFlight_ = false;
        snapCoveRegionLoadTarget_ = QRect();
        return;
    }
    const int recordIndex = candidates.at(position);
    if (recordIndex < 0 || recordIndex >= snapCoveRegionRecords_.size())
    {
        snapCoveStartRegionHistoryLoad(target, candidates, position + 1);
        return;
    }
    const SnapCoveHistoryRecord& record = snapCoveRegionRecords_.at(recordIndex);
    if (record.desktopPath.trimmed().isEmpty())
    {
        snapCoveStartRegionHistoryLoad(target, candidates, position + 1);
        return;
    }

    const auto cached = snapCoveHistoryDesktopCache_.constFind(record.id);
    if (cached != snapCoveHistoryDesktopCache_.constEnd() && !cached->desktop.isNull())
    {
        QPoint origin;
        if (snapCoveResolveHistoryDesktopOrigin(record.selectionRect.normalized(),
                                                record.desktopOrigin, target,
                                                cached->desktop.size(), &origin))
        {
            snapCoveRegionHistoryDesktop_ = cached->desktop;
            snapCoveRegionHistoryOrigin_ = origin;
            snapCoveRegionHistorySelection_ = target;
            snapCoveRegionHistoryRecordId_ = record.id;
            snapCoveRegionHistoryAnnotationJson_ = cached->annotationJson;
            snapCoveRegionHistoryFrameActive_ = true;
            snapCoveRegionLoadTarget_ = QRect();
            snapCovePaintHistoryDesktop(snapCoveRegionHistoryDesktop_,
                                        snapCoveRegionHistoryOrigin_);
            SNAPCOVE_LOG_INFO(logcategory::Overlay,
                              QStringLiteral("区域历史底图命中缓存: #%1 选区=%2x%3 底图=%4x%5")
                                  .arg(record.id)
                                  .arg(target.width())
                                  .arg(target.height())
                                  .arg(cached->desktop.width())
                                  .arg(cached->desktop.height()));
            return;
        }
        snapCoveStartRegionHistoryLoad(target, candidates, position + 1);
        return;
    }

    snapCoveRegionLoadInFlight_ = true;
    const quint64 token = ++snapCoveRegionLoadToken_;
    const qint64 recordId = record.id;
    const QString desktopPath = record.desktopPath;
    const QRect selectionRect = record.selectionRect.normalized();
    const QPoint desktopOrigin = record.desktopOrigin;
    SnapCoveHistoryServiceInterface* history = snapCoveOptions_.historyService;
    QPointer<SnapCoveOverlayManager> receiver(this);
    SNAPCOVE_LOG_INFO(logcategory::Overlay,
                      QStringLiteral("开始异步加载区域历史底图: #%1 选区=%2x%3")
                          .arg(recordId)
                          .arg(target.width())
                          .arg(target.height()));

    (void)QtConcurrent::run(
        [receiver, token, recordId, desktopPath, selectionRect, desktopOrigin, history, target,
         candidates, position]()
        {
            const QImage desktop(desktopPath);
            const QString annotationJson = history ? history->annotationJson(recordId) : QString();
            if (!receiver)
            {
                return;
            }
            QMetaObject::invokeMethod(
                receiver,
                [receiver, token, recordId, desktopPath, desktop, annotationJson, selectionRect,
                 desktopOrigin, target, candidates, position]()
                {
                    SnapCoveOverlayManager* self = receiver.data();
                    if (!self || token != self->snapCoveRegionLoadToken_)
                    {
                        return;
                    }
                    self->snapCoveRegionLoadInFlight_ = false;
                    if (!self->snapCoveActive_ || self->snapCoveFinishing_ ||
                        self->snapCoveRegionLoadTarget_ != target ||
                        self->snapCoveController_.selection() != target)
                    {
                        return;
                    }
                    if (desktop.isNull())
                    {
                        SNAPCOVE_LOG_WARN(logcategory::Overlay,
                                          QStringLiteral("区域历史底图加载失败: #%1 path=%2")
                                              .arg(recordId)
                                              .arg(desktopPath));
                        self->snapCoveStartRegionHistoryLoad(target, candidates, position + 1);
                        return;
                    }

                    QPoint origin;
                    if (!snapCoveResolveHistoryDesktopOrigin(selectionRect, desktopOrigin, target,
                                                             desktop.size(), &origin))
                    {
                        self->snapCoveStartRegionHistoryLoad(target, candidates, position + 1);
                        return;
                    }

                    self->snapCoveCacheHistoryDesktop(recordId, desktop, annotationJson);
                    self->snapCoveRegionHistoryDesktop_ = desktop;
                    self->snapCoveRegionHistoryOrigin_ = origin;
                    self->snapCoveRegionHistorySelection_ = target;
                    self->snapCoveRegionHistoryRecordId_ = recordId;
                    self->snapCoveRegionHistoryAnnotationJson_ = annotationJson;
                    self->snapCoveRegionHistoryFrameActive_ = true;
                    self->snapCoveRegionLoadTarget_ = QRect();
                    self->snapCovePaintHistoryDesktop(self->snapCoveRegionHistoryDesktop_,
                                                      self->snapCoveRegionHistoryOrigin_);
                    self->snapCoveUpdateHoverWindow();
                    self->requestRepaint();
                    SNAPCOVE_LOG_INFO(
                        logcategory::Overlay,
                        QStringLiteral("区域历史恢复底图: #%1 选区=%2x%3 底图=%4x%5 @%6,%7")
                            .arg(recordId)
                            .arg(target.width())
                            .arg(target.height())
                            .arg(desktop.width())
                            .arg(desktop.height())
                            .arg(origin.x())
                            .arg(origin.y()));
                },
                Qt::QueuedConnection);
        });
}

void SnapCoveOverlayManager::snapCoveCancelRegionHistoryLoad()
{
    ++snapCoveRegionLoadToken_;
    snapCoveRegionLoadInFlight_ = false;
    snapCoveRegionLoadTarget_ = QRect();
}

void SnapCoveOverlayManager::snapCoveClearRegionHistoryFrame()
{
    snapCoveCancelRegionHistoryLoad();
    if (!snapCoveRegionHistoryFrameActive_ && snapCoveRegionHistoryDesktop_.isNull())
    {
        return;
    }
    snapCoveRegionHistoryFrameActive_ = false;
    snapCoveRegionHistoryDesktop_ = QImage();
    snapCoveRegionHistoryOrigin_ = QPoint();
    snapCoveRegionHistorySelection_ = QRect();
    snapCoveRegionHistoryAnnotationJson_.clear();
    snapCoveRegionHistoryRecordId_ = 0;
    for (SnapCoveOverlayWindow* window : snapCoveWindows_)
    {
        if (window)
        {
            window->snapCoveClearHistoryFrame();
        }
    }
}

void SnapCoveOverlayManager::requestRepaint()
{
    const bool broad =
        snapCoveKeptVisible_ || snapCoveController_.hasSelection() ||
        snapCoveController_.interaction() != SnapCoveSelectionController::Interaction::None;
    for (int index = 0; index < snapCoveWindows_.size(); ++index)
    {
        SnapCoveOverlayWindow* window = snapCoveWindows_.at(index);
        if (!window)
        {
            continue;
        }
        if (broad || index == snapCoveActiveIndex_ || index == snapCoveLastActiveIndex_)
        {
            window->update();
        }
    }
    snapCoveLastActiveIndex_ = snapCoveActiveIndex_;
    updateActiveWindowForCursor();
    snapCoveLastInteractiveSelection_ = snapCoveController_.selection();
    snapCoveLastInteractiveCursor_ = cursorPhysical();
    snapCoveLastInteractiveHover_ = snapCoveHoverWindow_.framePhysical;
}

void SnapCoveOverlayManager::snapCoveInvalidateInteractive(
    const QRect& oldSelection, const QRect& newSelection, const QPoint& oldCursor,
    const QPoint& newCursor, const QRect& oldHover, const QRect& newHover)
{
    QRegion dirty;
    if (oldSelection != newSelection)
    {
        dirty += QRegion(oldSelection) ^ QRegion(newSelection);
    }
    if (oldHover != newHover)
    {
        dirty += QRegion(oldHover) ^ QRegion(newHover);
    }
    Q_UNUSED(oldCursor)

    for (int index = 0; index < snapCoveWindows_.size(); ++index)
    {
        SnapCoveOverlayWindow* window = snapCoveWindows_.at(index);
        if (!window || index < 0 || index >= snapCoveFrames_.size())
        {
            continue;
        }
        const SnapCoveCaptureFrame& frame = snapCoveFrames_.at(index);
        const QRect screenPx = frame.screen.geometryPx;
        const QRect screenDip = frame.screen.geometryDip;
        const qreal dpr = snapCoveSafeDpr(frame.screen.dpr);

        QRect globalDip;
        QRect chromeLocal;
        const auto addPhysical = [&](const QRect& physical)
        {
            const QRect visible = physical.intersected(screenPx);
            if (visible.isEmpty())
            {
                return;
            }
            const QPoint topLeft = visible.topLeft() - screenPx.topLeft();
            const QRect rect(
                screenDip.topLeft() + QPoint(qRound(topLeft.x() / dpr), qRound(topLeft.y() / dpr)),
                QSize(qCeil(visible.width() / dpr) + 2, qCeil(visible.height() / dpr) + 2));
            globalDip = globalDip.isNull() ? rect : globalDip.united(rect);
        };
        const auto addChrome = [&](const QRect& rect)
        {
            if (rect.isEmpty())
            {
                return;
            }
            chromeLocal = chromeLocal.isNull() ? rect : chromeLocal.united(rect);
        };
        for (const QRect& rect : dirty)
        {
            addPhysical(rect);
        }

        if (oldSelection.isEmpty() != newSelection.isEmpty())
        {
            window->update();
            continue;
        }

        addChrome(window->snapCoveChromeBounds());
        addChrome(window->snapCovePredictChrome(newCursor, newHover));

        QRect updateRect = globalDip.translated(-screenDip.topLeft());
        if (!chromeLocal.isEmpty())
        {
            updateRect = updateRect.isNull() ? chromeLocal : updateRect.united(chromeLocal);
        }
        if (!updateRect.isEmpty())
        {
            window->update(updateRect.adjusted(-2, -2, 2, 2));
        }
    }
    snapCoveLastInteractiveSelection_ = newSelection;
    snapCoveLastInteractiveCursor_ = newCursor;
    snapCoveLastInteractiveHover_ = newHover;
}

void SnapCoveOverlayManager::snapCoveRepaintOverlaysNow()
{
    for (SnapCoveOverlayWindow* window : snapCoveWindows_)
    {
        if (window)
        {
            window->update();
        }
    }
    updateActiveWindowForCursor();
}

void SnapCoveOverlayManager::finish(SnapCoveOverlayOutcome outcome)
{
    if (!snapCoveActive_ || snapCoveFinishing_)
    {
        return;
    }
    snapCoveFinishing_ = true;
    snapCoveCancelShotLoad();

    snapCoveReleasePointerGrab();
    snapCoveAutoConfirmTimer_.stop();
    snapCoveHoverRefreshTimer_.stop();
    snapCoveHoverDeferTimer_.stop();
    snapCovePrepareWindowTimer_.stop();
    snapCoveReleaseCancelShortcut();

    SnapCoveOverlayResult result;
    result.outcome = outcome;
    result.selectionPhysical = snapCoveController_.selection();
    result.selectionBoundsPhysical = snapCoveController_.bounds().isEmpty()
                                         ? snapCoveFramesBoundsPhysical(snapCoveFrames_)
                                         : snapCoveController_.bounds();
    result.screens = snapCoveScreens_;

    if (!result.selectionPhysical.isEmpty())
    {
        const QRect selection = result.selectionPhysical.normalized();
        bool mapped = false;
        for (const SnapCoveCaptureFrame& frame : snapCoveFrames_)
        {
            const QRect visible = frame.screen.geometryPx.intersected(selection);
            if (visible.isEmpty())
            {
                continue;
            }
            const qreal dpr = snapCoveSafeDpr(frame.screen.dpr);
            const QPointF offset = QPointF(frame.screen.geometryDip.topLeft()) -
                                   QPointF(frame.screen.geometryPx.topLeft()) / dpr;
            const QRectF dipRect(QPointF(visible.topLeft()) / dpr + offset,
                                 QSizeF(visible.width() / dpr, visible.height() / dpr));
            const QRect aligned = dipRect.toAlignedRect();
            result.selectionDip = mapped ? result.selectionDip.united(aligned) : aligned;
            if (!mapped)
            {
                result.screenDpr = dpr;
            }
            mapped = true;
        }
        if (!mapped)
        {
            SNAPCOVE_LOG_WARN(logcategory::Overlay,
                              QStringLiteral("选区不落在任何屏幕内: %1,%2 %3x%4")
                                  .arg(selection.x())
                                  .arg(selection.y())
                                  .arg(selection.width())
                                  .arg(selection.height()));
        }
    }

    const bool fromRegionHistory =
        outcome != SnapCoveOverlayOutcome::Cancelled && snapCoveRegionHistoryFrameActive_ &&
        !snapCoveRegionHistoryDesktop_.isNull() && !result.selectionPhysical.isEmpty() &&
        snapCoveRegionHistorySelection_ == result.selectionPhysical.normalized();
    const bool fromShotHistory = outcome != SnapCoveOverlayOutcome::Cancelled &&
                                 isShowingShotHistory() && !result.selectionPhysical.isEmpty();
    const bool fromHistory = fromRegionHistory || fromShotHistory;

    if (!fromHistory && outcome != SnapCoveOverlayOutcome::Cancelled &&
        snapCoveOptions_.captureHistorySnapshot && result.desktopImage.isNull() &&
        !snapCoveFrames_.isEmpty())
    {
        QRect desktopBounds;
        QString composeError;
        QImage desktop = SnapCoveCoordinateMapper::composeDesktop(snapCoveFrames_, &desktopBounds,
                                                                  &composeError);
        if (!desktop.isNull())
        {
            result.desktopImage = std::move(desktop);
            result.desktopGeometryPhysical = desktopBounds;
        }
        else
        {
            SNAPCOVE_LOG_WARN(logcategory::Overlay,
                              QStringLiteral("历史底图预合成失败: %1").arg(composeError));
        }
    }

    if (fromHistory)
    {
        const QImage& desktop =
            fromShotHistory ? snapCoveShotDesktop_ : snapCoveRegionHistoryDesktop_;
        const QPoint origin =
            fromShotHistory ? snapCoveShotDesktopOrigin_ : snapCoveRegionHistoryOrigin_;
        const QRect cropRect = result.selectionPhysical.translated(-origin).intersected(
            QRect(QPoint(0, 0), desktop.size()));
        if (!cropRect.isEmpty())
        {
            result.image = desktop.copy(cropRect);
            result.desktopImage = desktop;
            result.desktopGeometryPhysical = QRect(origin, desktop.size());
            result.historyRecordId =
                fromShotHistory ? snapCoveShotRecordId_ : snapCoveRegionHistoryRecordId_;
            result.historyAnnotationJson = fromShotHistory ? snapCoveShotAnnotationJson_
                                                           : snapCoveRegionHistoryAnnotationJson_;
            result.backends = QStringList{QStringLiteral("history")};
        }
        else
        {
            SNAPCOVE_LOG_WARN(logcategory::Overlay,
                              QStringLiteral("历史截图画布裁剪为空，已取消本次确认"));
            result.error = QStringLiteral("历史截图选区不在记录底图范围内");
            result.outcome = SnapCoveOverlayOutcome::Cancelled;
            outcome = SnapCoveOverlayOutcome::Cancelled;
        }
    }

    bool capturedFromHistory = fromHistory && !result.image.isNull();
    if (!capturedFromHistory && outcome != SnapCoveOverlayOutcome::Cancelled)
    {
        if (result.selectionPhysical.isEmpty())
        {
            result.outcome = SnapCoveOverlayOutcome::Cancelled;
        }
        else
        {
            if (snapCoveCapture_ && snapCoveSelectedWindow_.valid &&
                !snapCoveSelectedWindow_.shellHost &&
                snapCoveSelectedWindow_.framePhysical == result.selectionPhysical)
            {
                SnapCoveCaptureOptions captureOptions;
                captureOptions.includeCursor = snapCoveOptions_.includeCursor;
                const quintptr captureHandle = snapCoveSelectedWindow_.topLevelHandle != 0
                                                   ? snapCoveSelectedWindow_.topLevelHandle
                                                   : snapCoveSelectedWindow_.nativeHandle;
                SnapCoveWindowCaptureResult windowCapture =
                    snapCoveCapture_->captureWindow(captureHandle, captureOptions);
                if (windowCapture.isOk())
                {
                    QString cropError;
                    QImage cropped = SnapCoveCoordinateMapper::cropWindowCapture(
                        windowCapture, result.selectionPhysical, &cropError);
                    if (!cropped.isNull())
                    {
                        result.image = std::move(cropped);
                        result.backends = QStringList{windowCapture.backendId};
                        capturedFromHistory = true;
                        SNAPCOVE_LOG_INFO(logcategory::Overlay,
                                          QStringLiteral("窗口直采成功: %1 %2x%3 %4ms")
                                              .arg(windowCapture.backendId)
                                              .arg(result.image.width())
                                              .arg(result.image.height())
                                              .arg(windowCapture.elapsedMs));
                    }
                    else
                    {
                        SNAPCOVE_LOG_WARN(
                            logcategory::Overlay,
                            QStringLiteral("窗口直采裁剪失败，回退冻结帧: %1").arg(cropError));
                    }
                }
                else
                {
                    SNAPCOVE_LOG_WARN(
                        logcategory::Overlay,
                        QStringLiteral("窗口直采失败，回退冻结帧: %1").arg(windowCapture.error));
                }
            }

            if (!capturedFromHistory)
            {
                QString composeError;
                result.image = SnapCoveCoordinateMapper::composeSelection(
                    snapCoveFrames_, result.selectionPhysical, &result.backends, &composeError);
                if (result.image.isNull())
                {
                    result.outcome = SnapCoveOverlayOutcome::Cancelled;
                    result.error = composeError;
                }
            }
        }
    }

    if (result.outcome != SnapCoveOverlayOutcome::Cancelled)
    {
        snapCoveSelectionHistory_.push(result.selectionPhysical);
        snapCoveSelectionHistory_.reset();
        snapCoveHistoryCurrentSelection_ = result.selectionPhysical;
    }

    result.elapsedMs = QDateTime::currentMSecsSinceEpoch() - snapCoveStartedMs_;
    snapCovePressPending_ = false;
    snapCovePressActive_ = false;
    snapCovePressHadSelection_ = false;
    snapCoveHoverWindow_ = SnapCoveWindowInfo{};
    snapCoveSelectedWindow_ = SnapCoveWindowInfo{};

    Callback callback = snapCoveCallback_;

    const bool keepVisible = snapCoveOptions_.keepSelectionVisible &&
                             result.outcome == SnapCoveOverlayOutcome::CopyRequested &&
                             !result.image.isNull();
    if (keepVisible)
    {
        if (!snapCoveFrames_.isEmpty())
        {
            qreal uniformDpr = 0.0;
            bool uniform = true;
            QRect dipBounds;
            for (const SnapCoveCaptureFrame& frame : snapCoveFrames_)
            {
                const qreal dpr = snapCoveSafeDpr(frame.screen.dpr);
                if (uniformDpr <= 0.0)
                {
                    uniformDpr = dpr;
                }
                else if (std::abs(dpr - uniformDpr) > 0.01)
                {
                    uniform = false;
                }
                dipBounds = dipBounds.isNull() ? frame.screen.geometryDip
                                               : dipBounds.united(frame.screen.geometryDip);
            }
            result.selectionBoundsDip = dipBounds;

            const QVector<SnapCoveCaptureFrame> liveFrames = snapCoveFrames_;

            if (!result.desktopImage.isNull() && !result.desktopGeometryPhysical.isEmpty())
            {
                result.liveSelectionSupported = true;
            }
            else if (liveFrames.isEmpty())
            {
                SNAPCOVE_LOG_WARN(logcategory::Overlay,
                                  QStringLiteral("内联实时选区不可用: 没有可用的屏幕帧"));
            }
            else
            {
                QRect desktopBounds;
                QString composeError;
                QImage desktop = SnapCoveCoordinateMapper::composeDesktop(
                    liveFrames, &desktopBounds, &composeError);
                if (!desktop.isNull())
                {
                    result.desktopImage = std::move(desktop);
                    result.desktopGeometryPhysical = desktopBounds;
                    result.liveSelectionSupported = true;
                    SNAPCOVE_LOG_INFO(
                        logcategory::Overlay,
                        QStringLiteral("内联实时选区已启用: 桌面 %1x%2 @%3,%4 混合缩放=%5")
                            .arg(desktopBounds.width())
                            .arg(desktopBounds.height())
                            .arg(desktopBounds.x())
                            .arg(desktopBounds.y())
                            .arg(!uniform));
                }
                else
                {
                    SNAPCOVE_LOG_WARN(
                        logcategory::Overlay,
                        QStringLiteral("桌面底图合成失败，内联选区不可移动: %1").arg(composeError));
                }
            }
        }
        for (SnapCoveOverlayWindow* window : snapCoveWindows_)
        {
            if (window)
            {
                window->setKeptVisible(true);
            }
        }
        snapCoveActive_ = false;
        snapCoveKeptVisible_ = true;
        snapCoveFinishing_ = false;

        snapCoveApplyMaskLayer();
    }
    else
    {
        closeWindows();
        snapCoveActive_ = false;
        snapCoveFinishing_ = false;
        snapCoveFrames_.clear();
        snapCoveController_.clear();
    }
    if (!keepVisible && snapCovePreparedWindowHandle_ != 0)
    {
        if (snapCoveCapture_)
        {
            snapCoveCapture_->prepareWindowCapture(0, false);
        }
        snapCovePreparedWindowHandle_ = 0;
    }

    SNAPCOVE_LOG_INFO(
        logcategory::Overlay,
        QStringLiteral("遮罩结束: outcome=%1 selection=%2x%3 kept=%4 elapsed=%5ms error=%6")
            .arg(int(result.outcome))
            .arg(result.selectionPhysical.width())
            .arg(result.selectionPhysical.height())
            .arg(keepVisible)
            .arg(result.elapsedMs)
            .arg(result.error));

    if (callback)
    {
        callback(result);
    }
    if (keepVisible)
    {

        snapCoveApplyMaskLayer();
    }
    if (!keepVisible || !fromShotHistory)
    {
        snapCoveShotRecords_.clear();
        snapCoveShotDesktop_ = QImage();
        snapCoveShotDesktopOrigin_ = QPoint();
        snapCoveShotSelection_ = QRect();
        snapCoveShotSavedSelection_ = QRect();
        snapCoveShotAnnotationJson_.clear();
        snapCoveShotRecordId_ = 0;
        snapCoveShotIndex_ = 0;
        snapCoveShotLoaded_ = false;
    }
    if (!keepVisible || !fromRegionHistory)
    {
        snapCoveClearRegionHistoryFrame();
        snapCoveRegionRecords_.clear();
        snapCoveRegionRecordsLoaded_ = false;
    }
}

void SnapCoveOverlayManager::closeWindows()
{
    snapCoveReleasePointerGrab();
    snapCoveRestoreMaskLayer();
    snapCoveHoverRefreshTimer_.stop();
    snapCoveHoverDeferTimer_.stop();
    snapCovePrepareWindowTimer_.stop();
    snapCovePendingPrepareHandle_ = 0;
    if (snapCovePreparedWindowHandle_ != 0 && snapCoveCapture_)
    {
        snapCoveCapture_->prepareWindowCapture(0, false);
    }
    snapCovePreparedWindowHandle_ = 0;
    snapCoveReleaseCancelShortcut();
    for (SnapCoveOverlayWindow* window : snapCoveWindows_)
    {
        if (!window)
        {
            continue;
        }
        window->hide();
        window->deleteLater();
    }
    snapCoveWindows_.clear();
#if defined(Q_OS_MACOS)
    snapcove::mac::setOverlayChromeGuard(false);
#endif
    snapCoveActiveIndex_ = -1;
    snapCoveLastActiveIndex_ = -1;
    snapCoveKeptVisible_ = false;
    snapCoveHoverWindow_ = SnapCoveWindowInfo{};
    snapCoveHoverElementInfo_ = SnapCoveWindowInfo{};
    snapCoveSelectedWindow_ = SnapCoveWindowInfo{};
    snapCoveHoverScopeCollapsed_ = false;
    snapCoveHoverUiaChecked_ = false;
    snapCoveLastElementProbeMs_ = 0;
    snapCovePressPending_ = false;
    snapCovePressActive_ = false;
    snapCovePressHadSelection_ = false;
    snapCoveAutoEditShotRecordId_ = 0;
    snapCoveRegionRecords_.clear();
    snapCoveRegionRecordsLoaded_ = false;
    snapCoveRegionHistoryFrameActive_ = false;
    snapCoveRegionHistoryDesktop_ = QImage();
    snapCoveRegionHistoryOrigin_ = QPoint();
    snapCoveRegionHistorySelection_ = QRect();
    snapCoveRegionHistoryAnnotationJson_.clear();
    snapCoveRegionHistoryRecordId_ = 0;
}

void SnapCoveOverlayManager::snapCoveBindCancelShortcut()
{
    if (snapCoveCancelShortcutBound_ || !snapCovePlatform_)
    {
        return;
    }
    QString error;
    if (snapCovePlatform_->registerGlobalShortcut(snapCoveOverlayCancelActionId(),
                                                  QKeySequence(Qt::Key_Escape), &error))
    {
        snapCoveCancelShortcutBound_ = true;
        return;
    }
    SNAPCOVE_LOG_WARN(logcategory::Overlay,
                      QStringLiteral("选区阶段注册全局 Esc 失败: %1").arg(error));
}

void SnapCoveOverlayManager::snapCoveReleaseCancelShortcut()
{
    if (!snapCoveCancelShortcutBound_)
    {
        return;
    }
    snapCoveCancelShortcutBound_ = false;
    if (!snapCovePlatform_)
    {
        return;
    }
    snapCovePlatform_->unregisterGlobalShortcut(snapCoveOverlayCancelActionId());
}

void SnapCoveOverlayManager::focusWindow(int index)
{
    SnapCoveOverlayWindow* window = snapCoveWindows_.value(index);
    if (!window)
    {
        return;
    }
    window->raise();
    window->activateWindow();
    window->setFocus(Qt::OtherFocusReason);
    window->forceForeground();
}

void SnapCoveOverlayManager::updateActiveWindowForCursor()
{
    const int index = indexAtPhysical(cursorPhysical());
    if (index >= 0 && index != snapCoveActiveIndex_)
    {
        const int previous = snapCoveActiveIndex_;
        snapCoveActiveIndex_ = index;
        for (int candidate : {previous, index})
        {
            SnapCoveOverlayWindow* window = snapCoveWindows_.value(candidate);
            if (window)
            {
                window->update();
            }
        }
        snapCoveLastActiveIndex_ = index;
    }
}

bool SnapCoveOverlayManager::snapCoveSelectWindowAt(const QPoint& cursorPhysicalPoint)
{
    if (!snapCoveOptions_.smartWindowSelection() || !snapCovePlatform_)
    {
        return false;
    }
    SnapCoveWindowInfo info;
    const bool reuseHover = snapCoveHoverScopeCollapsed_ && snapCoveHoverWindow_.valid &&
                            cursorPhysicalPoint == snapCoveHoverScopePoint_;
    if (reuseHover)
    {
        info = snapCoveHoverWindow_;
    }
    else if (!snapCovePlatform_->windowAtPhysical(cursorPhysicalPoint, &info,
                                                  snapCoveOptions_.uiElementDetection(),
                                                  snapCoveOptions_.uiAutomationEnabled))
    {
        return false;
    }
    QRect frame = (reuseHover ? info.framePhysical : snapCovePadWindowFrame(info.framePhysical))
                      .intersected(snapCoveController_.bounds());
    if (info.shellHost)
    {
        frame = snapCoveClipToCursorScreen(frame, cursorPhysicalPoint);
    }
    if (frame.isEmpty() || frame.width() < 2 || frame.height() < 2)
    {
        return false;
    }
    snapCoveController_.setSelection(frame);
    if (!snapCoveController_.hasSelection())
    {
        return false;
    }
    SnapCoveWindowInfo selected = info;
    selected.framePhysical = frame;
    snapCoveSelectedWindow_ = selected;
    snapCoveHoverWindow_ = info;
    snapCoveHoverWindow_.framePhysical = frame;
    snapCoveHoverScopeCollapsed_ = false;
    snapCoveHoverPoint_ = cursorPhysicalPoint;
    SNAPCOVE_LOG_INFO(logcategory::Overlay,
                      QStringLiteral("单击选中窗口: %1 (%2) %3x%4")
                          .arg(info.title.isEmpty() ? info.className : info.title)
                          .arg(info.processName)
                          .arg(frame.width())
                          .arg(frame.height()));
    updateActiveWindowForCursor();
    requestRepaint();
    return true;
}

bool SnapCoveOverlayManager::snapCoveApplyHistoryCurrent()
{
    if (!snapCoveActive_ || snapCoveFinishing_)
    {
        return false;
    }
    snapCoveClearRegionHistoryFrame();
    snapCoveSelectedWindow_ = SnapCoveWindowInfo{};
    snapCoveController_.setSelection(snapCoveHistoryCurrentSelection_);
    const QRect applied = snapCoveController_.selection();
    if (!applied.isEmpty())
    {
        const int index = indexAtPhysical(applied.center());
        if (index >= 0 && index != snapCoveActiveIndex_)
        {
            snapCoveActiveIndex_ = index;
            focusWindow(index);
        }
    }
    snapCoveUpdateHoverWindow();
    requestRepaint();
    return true;
}

bool SnapCoveOverlayManager::navigateSelectionHistory(int delta, bool* applied)
{
    if (applied)
    {
        *applied = false;
    }
    if (!snapCoveActive_ || snapCoveFinishing_ || delta == 0 || snapCoveSelectionHistory_.isEmpty())
    {
        return false;
    }
    if (snapCoveShotIndex_ != 0)
    {
        snapCoveRestoreLiveShot();
    }
    const int previousIndex = snapCoveSelectionHistory_.index();
    int historyIndex = previousIndex;
    bool stepped = false;
    const int attempts = snapCoveSelectionHistory_.size();
    for (int attempt = 0; attempt < attempts; ++attempt)
    {
        if (!snapCoveSelectionHistory_.step(delta, &historyIndex))
        {
            break;
        }
        stepped = true;
        const bool ok =
            historyIndex == 0
                ? snapCoveApplyHistoryCurrent()
                : snapCoveApplyHistorySelection(snapCoveSelectionHistory_.at(historyIndex));
        if (ok)
        {
            if (applied)
            {
                *applied = true;
            }
            return true;
        }
    }
    snapCoveSelectionHistory_.setIndex(previousIndex);
    SNAPCOVE_LOG_WARN(logcategory::Overlay,
                      QStringLiteral("历史选区导航全部失败，已回滚 delta=%1 index=%2")
                          .arg(delta)
                          .arg(previousIndex));
    return stepped;
}

void SnapCoveOverlayManager::snapCoveLoadShotRecords()
{
    snapCoveShotLoaded_ = true;
    snapCoveShotRecords_.clear();
    SnapCoveHistoryServiceInterface* history = snapCoveOptions_.historyService;
    if (!history)
    {
        return;
    }
    QString loadError;
    const int wanted = std::clamp(snapCoveOptions_.shotHistoryCount, 0, 1000);
    if (wanted <= 0)
    {
        return;
    }
    const int limit = 1001;
    const QVector<SnapCoveHistoryRecord> all = history->records(QString(), limit, 0, &loadError);
    if (!loadError.isEmpty())
    {
        SNAPCOVE_LOG_WARN(logcategory::Overlay,
                          QStringLiteral("读取历史截图记录失败: %1").arg(loadError));
    }
    snapCoveShotRecords_ = snapCoveShotHistoryBrowseRecords(all, wanted);
}

void SnapCoveOverlayManager::snapCovePaintHistoryDesktop(const QImage& desktop,
                                                         const QPoint& origin)
{
    if (desktop.isNull())
    {
        return;
    }
    const QRect imageRect(QPoint(0, 0), desktop.size());
    const int count = std::min(snapCoveWindows_.size(), snapCoveFrames_.size());
    for (int index = 0; index < count; ++index)
    {
        SnapCoveOverlayWindow* window = snapCoveWindows_.at(index);
        if (!window)
        {
            continue;
        }
        const QRect screenPx = snapCoveFrames_.at(index).screen.geometryPx;
        const QRect source = screenPx.translated(-origin).intersected(imageRect);
        if (source.isEmpty())
        {
            window->snapCoveClearHistoryFrame();
            continue;
        }
        const QImage part = source == imageRect ? desktop : desktop.copy(source);
        window->snapCoveSetHistoryFrame(part, source.translated(origin));
    }
}

bool SnapCoveOverlayManager::snapCoveApplyShotRecord(int index, const QImage& desktop,
                                                     const QString& annotationJson, QString* error)
{
    const int count = int(snapCoveShotRecords_.size());
    if (index >= 0 || -index > count)
    {
        return false;
    }
    if (desktop.isNull())
    {
        if (error)
        {
            *error = QStringLiteral("历史底图为空");
        }
        return false;
    }
    const SnapCoveHistoryRecord& record = snapCoveShotRecords_.at(-index - 1);
    const QRect currentDesktop = snapCoveController_.bounds();
    QPoint desktopOrigin = record.desktopOrigin;
    QRect selection = record.selectionRect.normalized().translated(desktopOrigin);
    if ((desktopOrigin.isNull() && !currentDesktop.topLeft().isNull()) ||
        !selection.intersects(currentDesktop))
    {
        desktopOrigin = currentDesktop.topLeft();
        selection = record.selectionRect.normalized().translated(desktopOrigin);
    }
    selection =
        selection.intersected(QRect(QPoint(0, 0), desktop.size()).translated(desktopOrigin));
    if (selection.isEmpty())
    {
        if (error)
        {
            *error = QStringLiteral("历史选区不在当前桌面范围内: #%1").arg(record.id);
        }
        return false;
    }

    if (snapCoveShotIndex_ == 0)
    {
        snapCoveShotSavedSelection_ = snapCoveController_.selection();
    }
    snapCoveShotDesktop_ = desktop;
    snapCoveShotDesktopPath_ = record.desktopPath;
    snapCoveShotDesktopRecordId_ = record.id;
    snapCoveShotDesktopOrigin_ = desktopOrigin;
    snapCoveShotSelection_ = selection;
    snapCoveShotRecordId_ = record.id;
    snapCoveShotAnnotationJson_ = annotationJson;
    snapCoveShotIndex_ = index;

    snapCovePaintHistoryDesktop(snapCoveShotDesktop_, snapCoveShotDesktopOrigin_);
    snapCoveSelectedWindow_ = SnapCoveWindowInfo{};
    snapCoveController_.setSelection(selection);
    const QRect applied = snapCoveController_.selection();
    if (!applied.isEmpty())
    {
        const int screenIndex = indexAtPhysical(applied.center());
        if (screenIndex >= 0 && screenIndex != snapCoveActiveIndex_)
        {
            snapCoveActiveIndex_ = screenIndex;
            focusWindow(screenIndex);
        }
    }
    SNAPCOVE_LOG_INFO(logcategory::Overlay,
                      QStringLiteral("翻到历史截图记录 #%1 index=%2 底图=%3x%4 选区=%5x%6")
                          .arg(record.id)
                          .arg(index)
                          .arg(desktop.width())
                          .arg(desktop.height())
                          .arg(applied.width())
                          .arg(applied.height()));
    if (snapCoveAutoEditShotRecordId_ == record.id && !applied.isEmpty())
    {
        const qint64 targetId = record.id;
        snapCoveAutoEditShotRecordId_ = 0;
        QTimer::singleShot(0, this,
                           [this, targetId]
                           {
                               if (snapCoveActive_ && !snapCoveFinishing_ &&
                                   snapCoveShotRecordId_ == targetId &&
                                   !snapCoveController_.selection().isEmpty())
                               {
                                   finishCopy();
                               }
                           });
    }
    return true;
}

void SnapCoveOverlayManager::snapCoveRequestShotRecord(int index)
{
    const int count = int(snapCoveShotRecords_.size());
    if (index > 0 || -index > count)
    {
        return;
    }
    const SnapCoveHistoryRecord& record = snapCoveShotRecords_.at(-index - 1);
    const auto cached = snapCoveHistoryDesktopCache_.constFind(record.id);
    if (cached != snapCoveHistoryDesktopCache_.constEnd() && !cached->desktop.isNull())
    {
        if (snapCoveShotLoadInFlight_ && snapCoveShotLoadingIndex_ != index)
        {
            snapCoveCancelShotLoad();
        }
        QString error;
        if (snapCoveApplyShotRecord(index, cached->desktop, cached->annotationJson, &error))
        {
            snapCoveUpdateHoverWindow();
            requestRepaint();
            return;
        }
        SNAPCOVE_LOG_WARN(logcategory::Overlay,
                          QStringLiteral("历史截图缓存恢复失败: %1").arg(error));
    }
    if (!snapCoveShotDesktop_.isNull() && snapCoveShotDesktopRecordId_ == record.id &&
        snapCoveShotDesktopPath_ == record.desktopPath)
    {
        if (snapCoveShotLoadInFlight_ && snapCoveShotLoadingIndex_ != index)
        {
            snapCoveCancelShotLoad();
        }
        QString error;
        if (snapCoveApplyShotRecord(index, snapCoveShotDesktop_, snapCoveShotAnnotationJson_,
                                    &error))
        {
            snapCoveUpdateHoverWindow();
            requestRepaint();
            return;
        }
        SNAPCOVE_LOG_WARN(logcategory::Overlay,
                          QStringLiteral("历史截图缓存恢复失败: %1").arg(error));
    }

    snapCoveShotPendingIndex_ = index;
    if (!snapCoveShotLoadInFlight_)
    {
        snapCoveStartShotRecordLoad(index);
    }
}

void SnapCoveOverlayManager::snapCoveStartShotRecordLoad(int index)
{
    const int count = int(snapCoveShotRecords_.size());
    if (index > 0 || -index > count)
    {
        return;
    }
    snapCoveShotPendingIndex_ = 0;

    const SnapCoveHistoryRecord& record = snapCoveShotRecords_.at(-index - 1);
    if (record.desktopPath.trimmed().isEmpty())
    {
        SNAPCOVE_LOG_WARN(logcategory::Overlay,
                          QStringLiteral("历史截图记录缺少整屏底图: #%1").arg(record.id));
        return;
    }

    snapCoveShotLoadInFlight_ = true;
    snapCoveShotLoadingIndex_ = index;
    const quint64 token = ++snapCoveShotLoadToken_;
    const qint64 recordId = record.id;
    const QString desktopPath = record.desktopPath;
    SnapCoveHistoryServiceInterface* history = snapCoveOptions_.historyService;
    QPointer<SnapCoveOverlayManager> receiver(this);
    SNAPCOVE_LOG_INFO(logcategory::Overlay,
                      QStringLiteral("开始异步加载历史截图底图: #%1 index=%2 path=%3")
                          .arg(recordId)
                          .arg(index)
                          .arg(desktopPath));

    (void)QtConcurrent::run(
        [receiver, token, recordId, desktopPath, history, index]()
        {
            const QImage desktop(desktopPath);
            const QString annotationJson = history ? history->annotationJson(recordId) : QString();
            if (!receiver)
            {
                return;
            }
            QMetaObject::invokeMethod(
                receiver,
                [receiver, token, recordId, desktopPath, desktop, annotationJson, index]()
                {
                    SnapCoveOverlayManager* self = receiver.data();
                    if (!self || token != self->snapCoveShotLoadToken_)
                    {
                        return;
                    }
                    self->snapCoveShotLoadInFlight_ = false;
                    self->snapCoveShotLoadingIndex_ = 0;
                    if (!self->snapCoveActive_ || self->snapCoveFinishing_)
                    {
                        return;
                    }
                    if (self->snapCoveShotPendingIndex_ != 0)
                    {
                        const int pendingIndex = self->snapCoveShotPendingIndex_;
                        self->snapCoveStartShotRecordLoad(pendingIndex);
                        return;
                    }
                    if (desktop.isNull())
                    {
                        SNAPCOVE_LOG_WARN(logcategory::Overlay,
                                          QStringLiteral("历史截图底图加载失败: #%1 path=%2")
                                              .arg(recordId)
                                              .arg(desktopPath));
                        if (self->snapCoveAutoEditShotRecordId_ != 0)
                        {
                            self->snapCoveAutoEditShotRecordId_ = 0;
                            self->finish(SnapCoveOverlayOutcome::Cancelled);
                        }
                        return;
                    }
                    self->snapCoveCacheHistoryDesktop(recordId, desktop, annotationJson);
                    QString error;
                    if (!self->snapCoveApplyShotRecord(index, desktop, annotationJson, &error))
                    {
                        SNAPCOVE_LOG_WARN(logcategory::Overlay,
                                          QStringLiteral("历史截图记录恢复失败: %1").arg(error));
                        if (self->snapCoveAutoEditShotRecordId_ != 0)
                        {
                            self->snapCoveAutoEditShotRecordId_ = 0;
                            self->finish(SnapCoveOverlayOutcome::Cancelled);
                        }
                        return;
                    }
                    self->snapCoveUpdateHoverWindow();
                    self->requestRepaint();
                },
                Qt::QueuedConnection);
        });
}

void SnapCoveOverlayManager::snapCoveCacheHistoryDesktop(qint64 recordId, const QImage& desktop,
                                                         const QString& annotationJson)
{
    if (recordId <= 0 || desktop.isNull())
    {
        return;
    }
    constexpr int snapCoveHistoryDesktopCacheLimit = 2;
    snapCoveHistoryDesktopCache_.insert(recordId,
                                        SnapCoveHistoryDesktopCacheEntry{desktop, annotationJson});
    snapCoveHistoryDesktopCacheOrder_.removeAll(recordId);
    snapCoveHistoryDesktopCacheOrder_.append(recordId);
    while (snapCoveHistoryDesktopCacheOrder_.size() > snapCoveHistoryDesktopCacheLimit)
    {
        snapCoveHistoryDesktopCache_.remove(snapCoveHistoryDesktopCacheOrder_.takeFirst());
    }
}

void SnapCoveOverlayManager::snapCoveCancelShotLoad()
{
    ++snapCoveShotLoadToken_;
    snapCoveShotLoadInFlight_ = false;
    snapCoveShotLoadingIndex_ = 0;
    snapCoveShotPendingIndex_ = 0;
}

void SnapCoveOverlayManager::snapCoveRestoreLiveShot()
{
    snapCoveCancelShotLoad();
    snapCoveClearRegionHistoryFrame();
    for (SnapCoveOverlayWindow* window : snapCoveWindows_)
    {
        if (window)
        {
            window->snapCoveClearHistoryFrame();
        }
    }
    snapCoveShotIndex_ = 0;
    snapCoveShotDesktop_ = QImage();
    snapCoveShotDesktopPath_.clear();
    snapCoveShotDesktopRecordId_ = 0;
    snapCoveShotDesktopOrigin_ = QPoint();
    snapCoveShotSelection_ = QRect();
    snapCoveShotAnnotationJson_.clear();
    snapCoveShotRecordId_ = 0;
    snapCoveSelectedWindow_ = SnapCoveWindowInfo{};
    snapCoveController_.setSelection(snapCoveShotSavedSelection_);
    snapCoveShotSavedSelection_ = QRect();
    requestRepaint();
}

bool SnapCoveOverlayManager::navigateShotHistory(int delta)
{
    if (!snapCoveActive_ || snapCoveFinishing_ || delta == 0 || !snapCoveOptions_.historyService)
    {
        return false;
    }
    if (snapCoveRegionHistoryFrameActive_)
    {
        snapCoveClearRegionHistoryFrame();
        snapCoveSelectionHistory_.reset();
        snapCoveController_.setSelection(snapCoveHistoryCurrentSelection_);
    }
    if (!snapCoveShotLoaded_)
    {
        snapCoveLoadShotRecords();
    }
    const int count = int(snapCoveShotRecords_.size());
    if (count <= 0)
    {
        return false;
    }

    int baseIndex = snapCoveShotIndex_;
    if (snapCoveShotPendingIndex_ != 0)
    {
        baseIndex = snapCoveShotPendingIndex_;
    }
    else if (snapCoveShotLoadInFlight_)
    {
        baseIndex = snapCoveShotLoadingIndex_;
    }
    const int target = baseIndex + delta;
    if (target > 0 || target < -count)
    {
        return false;
    }
    if (target == 0)
    {
        snapCoveRestoreLiveShot();
        snapCoveUpdateHoverWindow();
        requestRepaint();
        return true;
    }
    snapCoveRequestShotRecord(target);
    return true;
}

bool SnapCoveOverlayManager::isShowingShotHistory() const
{
    return snapCoveShotIndex_ != 0 && !snapCoveShotDesktop_.isNull();
}

void SnapCoveOverlayManager::snapCoveUpdateHoverWindow()
{
    const bool enabled =
        snapCoveActive_ && !snapCoveFinishing_ && snapCoveOptions_.smartWindowSelection() &&
        snapCovePlatform_ && !snapCoveController_.hasSelection() &&
        snapCoveController_.interaction() == SnapCoveSelectionController::Interaction::None;
    if (!enabled)
    {
        if (snapCovePreparedWindowHandle_ != 0)
        {
            if (snapCoveCapture_)
            {
                snapCoveCapture_->prepareWindowCapture(0, false);
            }
            snapCovePreparedWindowHandle_ = 0;
        }
        snapCoveHoverWindow_ = SnapCoveWindowInfo{};
        snapCoveHoverElementInfo_ = SnapCoveWindowInfo{};
        snapCoveHoverScopeCollapsed_ = false;
        return;
    }

    const QPoint cursor = cursorPhysical();
    if (snapCoveHoverScopeCollapsed_ && cursor == snapCoveHoverScopePoint_)
    {
        return;
    }
    if (cursor != snapCoveHoverScopePoint_)
    {
        snapCoveHoverScopeCollapsed_ = false;
    }
    if (cursor != snapCoveHoverPoint_)
    {
        snapCoveHoverUiaChecked_ = false;
    }

    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    if (cursor == snapCoveHoverPoint_ && now - snapCoveHoverCheckedMs_ < 50)
    {
        return;
    }

    const bool cursorMoved = cursor != snapCoveHoverPoint_;
    const bool elementDue = cursorMoved || snapCoveLastElementProbeMs_ == 0 ||
                            now - snapCoveLastElementProbeMs_ >= 1000;
    const bool detectElements = snapCoveOptions_.uiElementDetection() && elementDue;
    if (detectElements)
    {
        snapCoveLastElementProbeMs_ = now;
    }
    snapCoveHoverPoint_ = cursor;
    snapCoveHoverCheckedMs_ = now;

    SnapCoveWindowInfo info;
    if (!snapCovePlatform_->windowAtPhysical(cursor, &info, detectElements,
                                             snapCoveOptions_.uiAutomationEnabled) ||
        info.framePhysical.isEmpty())
    {
        info = SnapCoveWindowInfo{};
    }
    else
    {
        info.framePhysical = snapCovePadWindowFrame(info.framePhysical);
        if (info.framePhysical.width() < 2 || info.framePhysical.height() < 2)
        {
            info = SnapCoveWindowInfo{};
        }
        else if (info.shellHost)
        {
            info.framePhysical = snapCoveClipToCursorScreen(info.framePhysical, cursor);
        }
        else if (!detectElements && snapCoveHoverElementInfo_.valid &&
                 snapCoveHoverElementInfo_.framePhysical.contains(cursor) &&
                 snapCoveHoverElementInfo_.topLevelHandle == info.topLevelHandle)
        {

            info = snapCoveHoverElementInfo_;
        }
    }

    SnapCoveWindowInfo merged = info;
    const bool pending = snapCovePlatform_ && snapCovePlatform_->uiAutomationPending();
    if (!merged.valid && pending && snapCoveHoverWindow_.valid)
    {
        merged = snapCoveHoverWindow_;
    }

    const QRect previousHover = snapCoveHoverWindow_.framePhysical;
    const bool changed = merged.valid != snapCoveHoverWindow_.valid ||
                         merged.nativeHandle != snapCoveHoverWindow_.nativeHandle ||
                         merged.framePhysical != snapCoveHoverWindow_.framePhysical ||
                         merged.title != snapCoveHoverWindow_.title;

    snapCoveHoverElementInfo_ = merged;
    snapCoveHoverWindow_ = merged;
    snapCoveSyncPreparedWindow();

    if (changed)
    {
        SNAPCOVE_LOG_INFO(logcategory::Overlay,
                          QStringLiteral("悬停选中变化: valid=%1 title=%2 frame=%3,%4 %5x%6")
                              .arg(merged.valid)
                              .arg(merged.title)
                              .arg(merged.framePhysical.x())
                              .arg(merged.framePhysical.y())
                              .arg(merged.framePhysical.width())
                              .arg(merged.framePhysical.height()));
        snapCoveInvalidateInteractive(snapCoveController_.selection(),
                                      snapCoveController_.selection(), cursor, cursor,
                                      previousHover, merged.framePhysical);
    }
}

void SnapCoveOverlayManager::snapCoveSyncPreparedWindow()
{
    if (!snapCoveCapture_)
    {
        return;
    }
    const quintptr handle = snapCoveHoverWindow_.valid ? (snapCoveHoverWindow_.topLevelHandle != 0
                                                              ? snapCoveHoverWindow_.topLevelHandle
                                                              : snapCoveHoverWindow_.nativeHandle)
                                                       : 0;
    if (handle == snapCovePreparedWindowHandle_ && handle == snapCovePendingPrepareHandle_)
    {
        return;
    }
    if (handle == 0)
    {
        snapCovePrepareWindowTimer_.stop();
        snapCovePendingPrepareHandle_ = 0;
        if (snapCovePreparedWindowHandle_ != 0)
        {
            snapCoveCapture_->prepareWindowCapture(0, snapCoveOptions_.includeCursor);
            snapCovePreparedWindowHandle_ = 0;
        }
        return;
    }
    if (snapCovePreparedWindowHandle_ == 0 && snapCovePendingPrepareHandle_ == 0)
    {
        snapCoveCapture_->prepareWindowCapture(handle, snapCoveOptions_.includeCursor);
        snapCovePreparedWindowHandle_ = handle;
        return;
    }
    snapCovePendingPrepareHandle_ = handle;
    snapCovePendingPrepareCursor_ = snapCoveOptions_.includeCursor;
    snapCovePrepareWindowTimer_.start();
}

void SnapCoveOverlayManager::snapCoveFlushPreparedWindow()
{
    if (!snapCoveCapture_ || !snapCoveActive_ || snapCoveFinishing_)
    {
        return;
    }
    const quintptr handle = snapCovePendingPrepareHandle_;
    if (handle == 0 || handle == snapCovePreparedWindowHandle_)
    {
        return;
    }
    snapCoveCapture_->prepareWindowCapture(handle, snapCovePendingPrepareCursor_);
    snapCovePreparedWindowHandle_ = handle;
}

QRect SnapCoveOverlayManager::snapCovePadWindowFrame(const QRect& frame) const
{
    if (frame.isEmpty())
    {
        return frame;
    }
    const int padding = std::clamp(snapCoveOptions_.elementDetectionPadding, 0, 24);
    if (padding <= 0)
    {
        return frame.intersected(snapCoveController_.bounds());
    }
    return frame.adjusted(-padding, -padding, padding, padding)
        .intersected(snapCoveController_.bounds());
}

QRect SnapCoveOverlayManager::snapCoveClipToCursorScreen(const QRect& frame,
                                                         const QPoint& physical) const
{
    if (frame.isEmpty())
    {
        return frame;
    }
    const SnapCoveCaptureFrame* cursorFrame =
        snapCoveFrameAtPhysicalPoint(snapCoveFrames_, physical);
    if (!cursorFrame)
    {
        return frame;
    }
    const QRect clipped = frame.intersected(cursorFrame->screen.geometryPx);
    return clipped.isEmpty() ? frame : clipped;
}

void SnapCoveOverlayManager::snapCoveToggleHoverScope()
{
    if (!snapCoveOptions_.uiElementDetection() || !snapCoveHoverWindow_.valid)
    {
        return;
    }
    if (!snapCoveHoverScopeCollapsed_)
    {
        if (snapCoveHoverWindow_.topLevelHandle == 0 ||
            snapCoveHoverWindow_.nativeHandle == snapCoveHoverWindow_.topLevelHandle ||
            snapCoveHoverWindow_.topLevelFramePhysical.isEmpty())
        {
            return;
        }
        snapCoveHoverElementInfo_ = snapCoveHoverWindow_;
        SnapCoveWindowInfo collapsed = snapCoveHoverWindow_;
        collapsed.nativeHandle = collapsed.topLevelHandle;
        collapsed.framePhysical = snapCovePadWindowFrame(collapsed.topLevelFramePhysical);
        if (!collapsed.topLevelTitle.isEmpty())
        {
            collapsed.title = collapsed.topLevelTitle;
        }
        if (!collapsed.topLevelClassName.isEmpty())
        {
            collapsed.className = collapsed.topLevelClassName;
        }
        collapsed.uiAutomationHit = false;
        collapsed.uiControlType = 0;
        snapCoveHoverWindow_ = collapsed;
        snapCoveHoverScopeCollapsed_ = true;
        snapCoveHoverScopePoint_ = cursorPhysical();
        SNAPCOVE_LOG_INFO(logcategory::Overlay, QStringLiteral("元素检测回退到父窗口: %1x%2")
                                                    .arg(collapsed.framePhysical.width())
                                                    .arg(collapsed.framePhysical.height()));
    }
    else if (snapCoveHoverElementInfo_.valid)
    {
        snapCoveHoverWindow_ = snapCoveHoverElementInfo_;
        snapCoveHoverScopeCollapsed_ = false;
        SNAPCOVE_LOG_INFO(logcategory::Overlay,
                          QStringLiteral("元素检测切回子元素: %1x%2")
                              .arg(snapCoveHoverWindow_.framePhysical.width())
                              .arg(snapCoveHoverWindow_.framePhysical.height()));
    }
    else
    {
        return;
    }
    snapCoveSyncPreparedWindow();
    requestRepaint();
}

int SnapCoveOverlayManager::snapCoveDragThreshold(int index) const
{
    qreal dpr = 1.0;
    if (index >= 0 && index < snapCoveFrames_.size() && snapCoveFrames_[index].screen.dpr > 0.0)
    {
        dpr = snapCoveFrames_[index].screen.dpr;
    }
    return std::max(3, qRound(4.0 * dpr));
}

int SnapCoveOverlayManager::indexAtPhysical(const QPoint& physical) const
{
    for (int index = 0; index < snapCoveFrames_.size(); ++index)
    {
        if (snapCoveFrames_[index].screen.geometryPx.contains(physical))
        {
            return index;
        }
    }
    return -1;
}

QPoint SnapCoveOverlayManager::snapCoveDipToPhysical(const QPoint& dip) const
{
    const SnapCoveCaptureFrame* frame = snapCoveFrameAtDipPoint(snapCoveFrames_, dip);
    if (!frame)
    {
        return dip;
    }
    const qreal dpr = snapCoveSafeDpr(frame->screen.dpr);
    const QPointF local = QPointF(dip) - QPointF(frame->screen.geometryDip.topLeft());
    return frame->screen.geometryPx.topLeft() +
           QPoint(qRound(local.x() * dpr), qRound(local.y() * dpr));
}

QPoint SnapCoveOverlayManager::snapCovePhysicalToDip(const QPoint& physical) const
{
    const SnapCoveCaptureFrame* frame = snapCoveFrameAtPhysicalPoint(snapCoveFrames_, physical);
    if (!frame)
    {
        return physical;
    }
    const qreal dpr = snapCoveSafeDpr(frame->screen.dpr);
    const QPointF local = QPointF(physical) - QPointF(frame->screen.geometryPx.topLeft());
    return frame->screen.geometryDip.topLeft() +
           QPoint(qRound(local.x() / dpr), qRound(local.y() / dpr));
}

QRect SnapCoveOverlayManager::snapCoveDipRectToPhysical(const QRect& dip) const
{
    if (dip.isEmpty())
    {
        return {};
    }
    const SnapCoveCaptureFrame* frame = snapCoveFrameAtDipPoint(snapCoveFrames_, dip.topLeft());
    if (!frame)
    {
        return dip;
    }
    const qreal dpr = snapCoveSafeDpr(frame->screen.dpr);
    const QPointF topLeft =
        QPointF(frame->screen.geometryPx.topLeft()) +
        (QPointF(dip.topLeft()) - QPointF(frame->screen.geometryDip.topLeft())) * dpr;
    return QRect(QPoint(qRound(topLeft.x()), qRound(topLeft.y())),
                 QSize(qRound(dip.width() * dpr), qRound(dip.height() * dpr)));
}

QRect SnapCoveOverlayManager::snapCovePhysicalRectToDip(const QRect& physical) const
{
    if (physical.isEmpty())
    {
        return {};
    }
    const SnapCoveCaptureFrame* frame =
        snapCoveFrameAtPhysicalPoint(snapCoveFrames_, physical.topLeft());
    if (!frame)
    {
        return physical;
    }
    const qreal dpr = snapCoveSafeDpr(frame->screen.dpr);
    const QPointF topLeft =
        QPointF(frame->screen.geometryDip.topLeft()) +
        (QPointF(physical.topLeft()) - QPointF(frame->screen.geometryPx.topLeft())) / dpr;
    return QRect(QPoint(qRound(topLeft.x()), qRound(topLeft.y())),
                 QSize(qRound(physical.width() / dpr), qRound(physical.height() / dpr)));
}

bool SnapCoveOverlayManager::updateKeptSelectionDip(const QRect& selectionDip, QRect* appliedDip,
                                                    QRect* appliedPhysical, QString* error)
{
    if (!snapCoveKeptVisible_ && !snapCoveActive_)
    {
        if (error)
        {
            *error = QStringLiteral("遮罩未处于内联标注保留状态");
        }
        return false;
    }
    const QRect desired = selectionDip.normalized();
    if (desired.width() < 2 || desired.height() < 2)
    {
        if (error)
        {
            *error = QStringLiteral("选区太小");
        }
        return false;
    }

    const QRect physical =
        snapCoveDipRectToPhysical(desired).intersected(snapCoveController_.bounds());
    QRect actualPhysical;
    QRect actualDip;
    if (!updateKeptSelectionPhysical(physical, &actualPhysical, &actualDip, error))
    {
        return false;
    }
    if (appliedDip)
    {
        *appliedDip = actualDip;
    }
    if (appliedPhysical)
    {
        *appliedPhysical = actualPhysical;
    }
    return true;
}

bool SnapCoveOverlayManager::updateKeptSelectionPhysical(const QRect& selectionPhysical,
                                                         QRect* appliedPhysical, QRect* appliedDip,
                                                         QString* error)
{
    if (!snapCoveKeptVisible_ && !snapCoveActive_)
    {
        if (error)
        {
            *error = QStringLiteral("遮罩未处于内联标注保留状态");
        }
        return false;
    }
    const QRect desired = selectionPhysical.normalized();
    if (desired.width() < 2 || desired.height() < 2)
    {
        if (error)
        {
            *error = QStringLiteral("选区太小");
        }
        return false;
    }

    snapCoveController_.setSelection(desired);
    if (!snapCoveController_.hasSelection())
    {
        if (error)
        {
            *error = QStringLiteral("选区超出桌面范围");
        }
        return false;
    }

    const QRect actualPhysical = snapCoveController_.selection();
    if (appliedPhysical)
    {
        *appliedPhysical = actualPhysical;
    }
    if (appliedDip)
    {
        *appliedDip = snapCovePhysicalRectToDip(actualPhysical);
    }
    snapCoveRepaintOverlaysNow();
    return true;
}

}
