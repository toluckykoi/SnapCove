// @Author      ：幸运锦鲤
// @Time        : 2026-11-12
// @version     : C++
// @Update time : 2026-12-23
// @Description : 截图覆盖层窗口实现

#include <snapcove/SnapCoveOverlayWindow.h>
#include <snapcove/SnapCovePlatformFont.h>

#include <snapcove/SnapCoveAnnotationToolBar.h>
#include <snapcove/SnapCoveLog.h>
#include <snapcove/SnapCoveOverlayManager.h>
#include <snapcove/SnapCoveSafeForeground.h>
#include <snapcove/SnapCoveShotHistoryKeys.h>

#include <QApplication>
#include <QEvent>
#include <QFont>
#include <QFontMetricsF>
#include <QImage>
#include <QGuiApplication>
#include <QKeyEvent>
#include <QKeySequence>
#include <QMouseEvent>
#include <QPaintEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPen>
#include <QPolygonF>
#include <QShowEvent>
#include <QStringList>
#include <QWindow>

#include <algorithm>
#include <cmath>
#include <utility>

#if defined(Q_OS_WIN)
#include <windows.h>
#elif defined(Q_OS_MACOS)
#include <snapcove/SnapCoveMacSupport.h>
#endif

namespace snapcove
{

namespace
{

const QColor snapCoveAccent(59, 130, 246);
const QColor snapCoveHandleFill(255, 255, 255);
const QColor snapCoveInfoBackground(18, 18, 20, 220);
const QColor snapCoveHintBackground(18, 18, 20, 190);
const QColor snapCoveShortcutPanelBackground(18, 18, 20, 214);
const QColor snapCoveShortcutPanelBorder(255, 255, 255, 30);
const QColor snapCoveShortcutKeyBackground(255, 255, 255, 236);
const QColor snapCoveShortcutKeyText(24, 24, 27);
const QColor snapCoveShortcutDescriptionText(210, 214, 222);
constexpr qreal snapCoveHandleRadiusDip = 10.0;

struct SnapCoveShortcutHintRow
{
    QString keyText;
    QString description;
};

SnapCoveAnnotationToolBar* snapCoveStylePopupToolBar(bool dragging)
{
    for (QWidget* widget : QApplication::topLevelWidgets())
    {
        auto* toolbar = qobject_cast<SnapCoveAnnotationToolBar*>(widget);
        if (!toolbar)
        {
            continue;
        }
        if (dragging ? toolbar->isStylePopupDragging() : toolbar->isStylePanelVisible())
        {
            return toolbar;
        }
    }
    return nullptr;
}

void snapCoveDrawPill(QPainter& painter, const QRectF& rect, const QColor& background,
                      const QString& text)
{
    painter.setPen(Qt::NoPen);
    painter.setBrush(background);
    painter.drawRoundedRect(rect, 5.0, 5.0);
    painter.setPen(QColor(245, 245, 245));
    painter.drawText(rect, Qt::AlignCenter, text);
}

}

SnapCoveOverlayWindow::SnapCoveOverlayWindow(SnapCoveOverlayManager* manager, int screenIndex,
                                             SnapCoveCaptureFrame frame, QWidget* parent)
    : QWidget(parent), snapCoveManager_(manager), snapCoveScreenIndex_(screenIndex),
      snapCoveFrame_(std::move(frame))
{
    if (!snapCoveFrame_.image.isNull())
    {
        const qreal dpr = snapCoveSafeDpr(snapCoveFrame_.screen.dpr);

        snapCoveFramePixmap_ = QPixmap::fromImage(snapCoveFrame_.image);
        snapCoveFramePixmap_.setDevicePixelRatio(dpr);
    }
    setWindowFlags(Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint | Qt::Tool);
    setAttribute(Qt::WA_DeleteOnClose, false);
    setAttribute(Qt::WA_OpaquePaintEvent, true);
    setAttribute(Qt::WA_NoSystemBackground, true);
    setMouseTracking(true);
    setFocusPolicy(Qt::StrongFocus);
    setCursor(Qt::CrossCursor);
    snapCoveAppliedCursorShape_ = Qt::CrossCursor;
    setObjectName(QStringLiteral("snapCoveOverlayWindow"));
    setWindowTitle(QStringLiteral("SnapCove Overlay"));
}

void SnapCoveOverlayWindow::snapCovePrepareFirstFrame()
{
    ensurePolished();
    snapCoveEnsureTextCache();
}

QImage SnapCoveOverlayWindow::snapCoveRenderMaskedFirstFrame() const
{
    if (width() <= 0 || height() <= 0)
    {
        return QImage();
    }
    QImage image(size() * devicePixelRatioF(), QImage::Format_ARGB32_Premultiplied);
    if (image.isNull())
    {
        return QImage();
    }
    image.setDevicePixelRatio(devicePixelRatioF());
    image.fill(Qt::black);
    QPainter painter(&image);
    const_cast<SnapCoveOverlayWindow*>(this)->render(&painter, QPoint(), QRegion(),
                                                     QWidget::DrawChildren);
    painter.end();
    return image;
}

SnapCoveOverlayWindow::~SnapCoveOverlayWindow() = default;

void SnapCoveOverlayWindow::snapCoveEnsureTextCache() const
{
    if (!snapCoveTextCacheDirty_)
    {
        return;
    }
    snapCoveTextFont_ = QFont(snapCoveUiFontFamily(), 10);
    snapCoveTextFont_.setBold(true);
    snapCoveTextMetrics_.emplace(snapCoveTextFont_);

    snapCoveCopyColorText_ =
        snapCoveManager_ ? snapCoveManager_->text(QStringLiteral("overlay.magnifier.copyColor"),
                                                  QStringLiteral("C: 复制颜色值"))
                         : QStringLiteral("C: 复制颜色值");
    snapCoveSwitchFormatText_ =
        snapCoveManager_ ? snapCoveManager_->text(QStringLiteral("overlay.magnifier.switchFormat"),
                                                  QStringLiteral("Shift: 切换颜色格式"))
                         : QStringLiteral("Shift: 切换颜色格式");
    snapCoveTextCacheDirty_ = false;
}

void SnapCoveOverlayWindow::snapCoveSetHistoryFrame(const QImage& part,
                                                    const QRect& coveredPhysical)
{
    if (part.isNull() || coveredPhysical.isEmpty())
    {
        snapCoveClearHistoryFrame();
        return;
    }
    snapCoveHistoryPixmap_ = QPixmap::fromImage(part);
    snapCoveHistoryImage_ = part;
    snapCoveHistoryCoveredPhysical_ = coveredPhysical;
    update();
}

void SnapCoveOverlayWindow::snapCoveClearHistoryFrame()
{
    if (snapCoveHistoryPixmap_.isNull() && snapCoveHistoryCoveredPhysical_.isEmpty() &&
        snapCoveHistoryImage_.isNull())
    {
        return;
    }
    snapCoveHistoryPixmap_ = QPixmap();
    snapCoveHistoryImage_ = QImage();
    snapCoveHistoryCoveredPhysical_ = QRect();
    update();
}

bool SnapCoveOverlayWindow::snapCoveHasHistoryFrame() const
{
    return !snapCoveHistoryPixmap_.isNull();
}

const QImage& SnapCoveOverlayWindow::snapCoveVisibleImage() const
{
    if (snapCoveHasHistoryFrame() && !snapCoveHistoryImage_.isNull())
    {
        return snapCoveHistoryImage_;
    }
    return snapCoveFrame_.image;
}

QRect SnapCoveOverlayWindow::snapCoveVisibleImagePhysical() const
{
    if (snapCoveHasHistoryFrame() && !snapCoveHistoryImage_.isNull() &&
        !snapCoveHistoryCoveredPhysical_.isEmpty())
    {
        return snapCoveHistoryCoveredPhysical_;
    }
    return snapCoveFrame_.screen.geometryPx;
}

void SnapCoveOverlayWindow::snapCoveInvalidateTextCache()
{
    snapCoveTextCacheDirty_ = true;
}

int SnapCoveOverlayWindow::screenIndex() const
{
    return snapCoveScreenIndex_;
}

void SnapCoveOverlayWindow::forceForeground()
{
    QString detail;
    if (!snapCoveBringToForeground(this, &detail))
    {
        SNAPCOVE_LOG_WARN(logcategory::Overlay, QStringLiteral("遮罩抢前台失败: %1").arg(detail));
    }
}

void SnapCoveOverlayWindow::setKeptVisible(bool kept)
{
#if defined(Q_OS_WIN)
    const HWND hwnd = reinterpret_cast<HWND>(winId());
    if (!hwnd)
    {
        return;
    }
    LONG_PTR exStyle = GetWindowLongPtr(hwnd, GWL_EXSTYLE);
    if (kept)
    {
        exStyle |= WS_EX_NOACTIVATE;
    }
    else
    {
        exStyle &= ~LONG_PTR(WS_EX_NOACTIVATE);
    }
    SetWindowLongPtr(hwnd, GWL_EXSTYLE, exStyle);
    SetWindowPos(hwnd, nullptr, 0, 0, 0, 0,
                 SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE | SWP_FRAMECHANGED);
#elif defined(Q_OS_MACOS)

    if (testAttribute(Qt::WA_ShowWithoutActivating) == kept)
    {
        return;
    }
    setAttribute(Qt::WA_ShowWithoutActivating, kept);
    if (kept && isVisible())
    {
        const quintptr windowNumber = mac::windowNumberForNativeView(quintptr(winId()));
        if (windowNumber != 0)
        {
            mac::setWindowMapped(windowNumber, true);
        }
    }
#else
    Q_UNUSED(kept)
#endif
}

void SnapCoveOverlayWindow::setSuspended(bool suspended)
{
    snapCoveSuspended_ = suspended;
    snapCoveCancelOnRelease_ = false;
    snapCoveCancelKeptOnRelease_ = false;
}

bool SnapCoveOverlayWindow::event(QEvent* event)
{
    if (event->type() == QEvent::WindowBlocked || event->type() == QEvent::WindowUnblocked)
    {
        snapCoveAdoptModalTransientParent();
    }
    return QWidget::event(event);
}

void SnapCoveOverlayWindow::snapCoveAdoptModalTransientParent()
{
    if (snapCoveSuspended_)
    {
        return;
    }
    QWindow* self = windowHandle();
    if (!self)
    {
        return;
    }
    QWindow* modal = QGuiApplication::modalWindow();
    if (modal == self)
    {
        return;
    }
    if (snapCoveManager_ && snapCoveManager_->isKeptVisible())
    {
        if (self->transientParent())
        {
            self->setTransientParent(nullptr);
        }
        return;
    }
    if (self->transientParent() == modal)
    {
        return;
    }
    self->setTransientParent(modal);
    SNAPCOVE_LOG_INFO(logcategory::Overlay,
                      modal ? QStringLiteral("遮罩已挂接模态窗口作为 transient 父窗口，恢复输入")
                            : QStringLiteral("模态窗口已关闭，遮罩解除 transient 父窗口"));
}

void SnapCoveOverlayWindow::paintEvent(QPaintEvent* event)
{
    Q_UNUSED(event)

    snapCoveChromeBounds_ = QRect();

    QPainter painter(this);
    painter.setCompositionMode(QPainter::CompositionMode_Source);

    const bool hasHistory = snapCoveHasHistoryFrame();
    const QImage& visibleImage = snapCoveVisibleImage();
    const QRect visiblePhysical = snapCoveVisibleImagePhysical();

    painter.setRenderHint(QPainter::SmoothPixmapTransform, false);
    if (hasHistory)
    {
        painter.fillRect(rect(), Qt::black);
        const QRectF target = snapCoveLocalDipRect(snapCoveHistoryCoveredPhysical_);
        if (!target.isEmpty())
        {
            painter.drawPixmap(target, snapCoveHistoryPixmap_,
                               QRectF(snapCoveHistoryPixmap_.rect()));
        }
        painter.setCompositionMode(QPainter::CompositionMode_SourceOver);
        painter.fillRect(rect(), QColor(0, 0, 0, 120));
    }
    else
    {
        const QPixmap& base = snapCoveFramePixmap_;
        const bool scaled = base.deviceIndependentSize().toSize() != size();
        if (!base.isNull())
        {
            if (scaled)
            {
                painter.drawPixmap(rect(), base);
            }
            else
            {
                painter.drawPixmap(0, 0, base);
            }

            painter.setCompositionMode(QPainter::CompositionMode_SourceOver);
            painter.fillRect(rect(), QColor(0, 0, 0, 120));
        }
        else
        {
            painter.fillRect(rect(), Qt::black);
            if (!snapCoveFrame_.image.isNull())
            {
                painter.drawImage(rect(), snapCoveFrame_.image);
            }
        }
        painter.setCompositionMode(QPainter::CompositionMode_SourceOver);
    }

    QRect clearPhysical;
    if (snapCoveManager_)
    {
        if (snapCoveManager_->controller().hasSelection())
        {
            clearPhysical = snapCoveManager_->controller().selection();
        }
        else if (snapCoveManager_->hasHoverWindow())
        {
            clearPhysical = snapCoveManager_->hoverWindow().framePhysical;
        }
    }
    if (!clearPhysical.isEmpty() && !visibleImage.isNull() && !visiblePhysical.isEmpty())
    {
        const QRect visible = clearPhysical.intersected(visiblePhysical);
        if (!visible.isEmpty())
        {
            const QRectF destination = snapCoveLocalDipRect(visible);
            const QSize imageSize = visibleImage.size();
            const QSize sourceSize = visiblePhysical.size();
            const QPointF localTopLeft = QPointF(visible.topLeft() - visiblePhysical.topLeft());
            const qreal scaleX =
                sourceSize.width() > 0 ? qreal(imageSize.width()) / qreal(sourceSize.width()) : 1.0;
            const qreal scaleY =
                sourceSize.height() > 0 ? qreal(imageSize.height()) / qreal(sourceSize.height()) : 1.0;
            const QRectF source(localTopLeft.x() * scaleX, localTopLeft.y() * scaleY,
                                qreal(visible.width()) * scaleX, qreal(visible.height()) * scaleY);
            painter.drawImage(destination, visibleImage, source);
        }
    }

    const bool kept = snapCoveManager_ && snapCoveManager_->isKeptVisible();
    snapCoveDrawSelection(painter);
    if (!kept)
    {
        snapCoveDrawWindowHighlight(painter);
    }

    const QPoint cursor = snapCoveManager_ ? snapCoveManager_->lastCursorPhysical()
                                           : snapCoveFrame_.screen.geometryPx.center();
    snapCoveCursorPhysical_ = cursor;
    snapCoveCursorInside_ = visiblePhysical.contains(cursor);

    if (snapCoveCustomCrosshairActive_ != snapCoveUsesCustomCrosshair())
    {
        snapCoveSyncCursor();
    }

    if (!kept && snapCoveManager_ && snapCoveManager_->activeIndex() == snapCoveScreenIndex_)
    {
        const bool hoveringWindow = snapCoveManager_->hasHoverWindow();
        if (snapCoveManager_->options().showMagnifier && snapCoveCursorInside_ &&
            !snapCoveCursorOnSelection())
        {
            snapCoveDrawMagnifier(painter, cursor);
        }
        if (snapCoveUsesCustomCrosshair())
        {
            snapCoveDrawCrosshair(painter);
        }
        if (!hoveringWindow)
        {
            snapCoveDrawInfoBar(painter, cursor);
        }
    }

    if (!kept)
    {
        snapCoveDrawShortcutHint(painter);
        snapCoveDrawHint(painter);
    }
    snapCoveChromeBounds_ = snapCoveChromeBounds_.intersected(rect());
    snapCovePaintedHasSelection_ =
        snapCoveManager_ && !snapCoveManager_->controller().selection().isEmpty();
}

void SnapCoveOverlayWindow::mousePressEvent(QMouseEvent* event)
{
    if (snapCoveSuspended_)
    {
        event->accept();
        return;
    }
    if (snapCoveManager_ && snapCoveManager_->isKeptVisible())
    {
        if (event->button() == Qt::RightButton)
        {
            event->accept();
            snapCoveCancelOnRelease_ = true;
            snapCoveCancelKeptOnRelease_ = true;
            return;
        }
        if (event->button() == Qt::LeftButton)
        {
            if (snapCoveForwardPressToStylePopup(event))
            {
                return;
            }
            if (snapCoveManager_->isPointOverCaptureChrome(event->globalPosition().toPoint()))
            {
                event->accept();
                return;
            }
            event->accept();
            snapCoveManager_->beginReselection(snapCoveScreenIndex_);
            return;
        }
        event->ignore();
        return;
    }
    if (event->button() != Qt::LeftButton)
    {
        if (event->button() == Qt::RightButton && snapCoveManager_)
        {
            event->accept();
            snapCoveCancelOnRelease_ = true;
            return;
        }
        QWidget::mousePressEvent(event);
        return;
    }

    if (snapCoveForwardPressToStylePopup(event))
    {
        return;
    }

    setFocus(Qt::MouseFocusReason);
    if (snapCoveManager_)
    {
        snapCoveManager_->handlePress(snapCoveScreenIndex_);
    }
    event->accept();
}

bool SnapCoveOverlayWindow::snapCoveForwardPressToStylePopup(QMouseEvent* event)
{
    const QPoint global = event->globalPosition().toPoint();
    SnapCoveAnnotationToolBar* toolbar = snapCoveStylePopupToolBar(false);
    if (!toolbar || !toolbar->stylePanelGlobalRect().contains(global))
    {
        return false;
    }
    SNAPCOVE_LOG_INFO(logcategory::Overlay,
                      QStringLiteral("遮罩收到样式弹窗范围内的左键，转发弹窗拖动"));
    toolbar->beginStylePopupDrag(global);
    event->accept();
    return true;
}

bool SnapCoveOverlayWindow::snapCoveUsesCustomCrosshair() const
{
    if (!snapCoveManager_ || snapCoveManager_->isKeptVisible())
    {
        return false;
    }
    if (snapCoveManager_->activeIndex() != snapCoveScreenIndex_)
    {
        return false;
    }
    if (!snapCoveManager_->options().showCrosshair)
    {
        return false;
    }
    if (!snapCoveVisibleImagePhysical().contains(snapCoveCursorPhysical_))
    {
        return false;
    }
    if (snapCoveManager_->controller().interaction() !=
        SnapCoveSelectionController::Interaction::None)
    {
        return false;
    }
    if (snapCoveCursorOnSelection())
    {
        return false;
    }
    return true;
}

bool SnapCoveOverlayWindow::snapCoveCursorOnSelection() const
{
    if (!snapCoveManager_ ||
        (snapCoveHasHistoryFrame() && snapCoveManager_->isShowingShotHistory()))
    {
        return false;
    }
    const QRect selection = snapCoveManager_->controller().selection();
    if (selection.isEmpty())
    {
        return false;
    }
    const qreal dpr = snapCoveSafeDpr(snapCoveFrame_.screen.dpr);
    const auto handle = SnapCoveSelectionController::hitTest(
        selection, snapCoveCursorPhysical_, std::max(1, qRound(snapCoveHandleRadiusDip * dpr)));
    return handle != SnapCoveSelectionController::Handle::None;
}

void SnapCoveOverlayWindow::snapCoveSyncCursor()
{
    if (!snapCoveManager_)
    {
        return;
    }

    const auto applyCursor = [this](Qt::CursorShape shape)
    {
        if (snapCoveAppliedCursorShape_ == shape)
        {
            return;
        }
        snapCoveAppliedCursorShape_ = shape;
        setCursor(shape);
    };
    const bool customCrosshair = snapCoveUsesCustomCrosshair();
    snapCoveCustomCrosshairActive_ = customCrosshair;
    if (customCrosshair)
    {
        applyCursor(Qt::BlankCursor);
        return;
    }

    const QRect selection = snapCoveManager_->controller().selection();
    const qreal dpr = snapCoveSafeDpr(snapCoveFrame_.screen.dpr);
    const bool lockedHistory =
        snapCoveHasHistoryFrame() && snapCoveManager_->isShowingShotHistory();
    const auto handle = lockedHistory
                            ? SnapCoveSelectionController::Handle::None
                            : SnapCoveSelectionController::hitTest(
                                  selection, snapCoveCursorPhysical_,
                                  std::max(1, qRound(snapCoveHandleRadiusDip * dpr)));
    switch (handle)
    {
    case SnapCoveSelectionController::Handle::TopLeft:
    case SnapCoveSelectionController::Handle::BottomRight:
        applyCursor(Qt::SizeFDiagCursor);
        break;
    case SnapCoveSelectionController::Handle::TopRight:
    case SnapCoveSelectionController::Handle::BottomLeft:
        applyCursor(Qt::SizeBDiagCursor);
        break;
    case SnapCoveSelectionController::Handle::Top:
    case SnapCoveSelectionController::Handle::Bottom:
        applyCursor(Qt::SizeVerCursor);
        break;
    case SnapCoveSelectionController::Handle::Left:
    case SnapCoveSelectionController::Handle::Right:
        applyCursor(Qt::SizeHorCursor);
        break;
    case SnapCoveSelectionController::Handle::Body:
        applyCursor(Qt::SizeAllCursor);
        break;
    case SnapCoveSelectionController::Handle::None:
        applyCursor(snapCoveManager_->hasHoverWindow() ? Qt::PointingHandCursor : Qt::CrossCursor);
        break;
    }
}

void SnapCoveOverlayWindow::mouseMoveEvent(QMouseEvent* event)
{
    if (snapCoveSuspended_)
    {
        event->accept();
        return;
    }
    if (SnapCoveAnnotationToolBar* toolbar = snapCoveStylePopupToolBar(true))
    {
        if (event->buttons() & Qt::LeftButton)
        {
            toolbar->moveStylePopupDragTo(event->globalPosition().toPoint());
        }
        event->accept();
        return;
    }
    if (snapCoveManager_ && snapCoveManager_->isKeptVisible() &&
        snapCoveManager_->isPointOverCaptureChrome(event->globalPosition().toPoint()))
    {
        snapCoveManager_->ensureCaptureChromeOnTop();
        event->accept();
        return;
    }
    if (snapCoveManager_)
    {
        snapCoveManager_->handleMove(snapCoveScreenIndex_);

        snapCoveCursorPhysical_ = snapCoveManager_->lastCursorPhysical();
        snapCoveSyncCursor();
    }
    event->accept();
}

void SnapCoveOverlayWindow::mouseReleaseEvent(QMouseEvent* event)
{
    if (snapCoveSuspended_)
    {
        event->accept();
        return;
    }
    if (event->button() == Qt::LeftButton)
    {
        if (SnapCoveAnnotationToolBar* toolbar = snapCoveStylePopupToolBar(true))
        {
            toolbar->endStylePopupDrag();
            event->accept();
            return;
        }
        if (snapCoveManager_)
        {
            snapCoveManager_->handleRelease(snapCoveScreenIndex_);
            event->accept();
            return;
        }
    }
    if (event->button() == Qt::RightButton && snapCoveCancelOnRelease_)
    {
        const bool cancelKept = snapCoveCancelKeptOnRelease_;
        snapCoveCancelOnRelease_ = false;
        snapCoveCancelKeptOnRelease_ = false;
        event->accept();
        if (cancelKept)
        {
            snapCoveManager_->dismissKeptOverlay();
        }
        else
        {
            snapCoveManager_->cancel();
        }
        return;
    }
    if (event->button() == Qt::RightButton)
    {
        event->accept();
        return;
    }
    QWidget::mouseReleaseEvent(event);
}

void SnapCoveOverlayWindow::mouseDoubleClickEvent(QMouseEvent* event)
{
    if (snapCoveSuspended_)
    {
        event->accept();
        return;
    }
    if (event->button() == Qt::LeftButton && snapCoveManager_)
    {
        if (snapCoveManager_->isKeptVisible() &&
            snapCoveManager_->isPointOverCaptureChrome(event->globalPosition().toPoint()))
        {
            event->accept();
            return;
        }
        snapCoveManager_->handleDoubleClick(snapCoveScreenIndex_);
        event->accept();
        return;
    }
    QWidget::mouseDoubleClickEvent(event);
}

void SnapCoveOverlayWindow::keyPressEvent(QKeyEvent* event)
{
    if (snapCoveSuspended_)
    {
        event->accept();
        return;
    }
    if (snapCoveManager_)
    {
        snapCoveManager_->handleKeyPress(snapCoveScreenIndex_, event);
        if (event->isAccepted())
        {
            return;
        }
    }
    QWidget::keyPressEvent(event);
}

QPointF SnapCoveOverlayWindow::snapCoveLocalDip(const QPoint& physical) const
{
    const qreal dpr = snapCoveSafeDpr(snapCoveFrame_.screen.dpr);
    return QPointF((physical.x() - snapCoveFrame_.screen.geometryPx.left()) / dpr,
                   (physical.y() - snapCoveFrame_.screen.geometryPx.top()) / dpr);
}

QRectF SnapCoveOverlayWindow::snapCoveLocalDipRect(const QRect& physical) const
{
    if (physical.isEmpty())
    {
        return {};
    }
    const QPointF topLeft = snapCoveLocalDip(physical.topLeft());
    const qreal dpr = snapCoveSafeDpr(snapCoveFrame_.screen.dpr);
    return QRectF(topLeft, QSizeF(physical.width() / dpr, physical.height() / dpr));
}

void SnapCoveOverlayWindow::snapCoveDrawSelection(QPainter& painter)
{
    if (!snapCoveManager_ || !snapCoveManager_->controller().hasSelection())
    {
        return;
    }
    const QRect selection = snapCoveManager_->controller().selection();
    const QRect screenPx = snapCoveFrame_.screen.geometryPx;
    const QRect visible = selection.intersected(screenPx);
    if (visible.isEmpty())
    {
        return;
    }

    const QRectF selectionDip = snapCoveLocalDipRect(visible);

    const QRect selectionBounds = selectionDip.toAlignedRect();

    constexpr int edge = 12;
    snapCoveChromeBounds_ =
        snapCoveChromeBounds_
            .united(QRect(selectionBounds.left() - edge, selectionBounds.top() - edge,
                          selectionBounds.width() + edge * 2, edge * 2))
            .united(QRect(selectionBounds.left() - edge, selectionBounds.bottom() - edge,
                          selectionBounds.width() + edge * 2, edge * 2))
            .united(QRect(selectionBounds.left() - edge, selectionBounds.top() - edge, edge * 2,
                          selectionBounds.height() + edge * 2))
            .united(QRect(selectionBounds.right() - edge, selectionBounds.top() - edge, edge * 2,
                          selectionBounds.height() + edge * 2));
    painter.setRenderHint(QPainter::Antialiasing, false);
    painter.setBrush(Qt::NoBrush);

    const auto drawEdges = [&painter, &visible, &selection](const QRectF& rect, const QPen& pen)
    {
        painter.setPen(pen);
        if (visible.top() == selection.top())
        {
            painter.drawLine(rect.topLeft(), rect.topRight());
        }
        if (visible.bottom() == selection.bottom())
        {
            painter.drawLine(rect.bottomLeft(), rect.bottomRight());
        }
        if (visible.left() == selection.left())
        {
            painter.drawLine(rect.topLeft(), rect.bottomLeft());
        }
        if (visible.right() == selection.right())
        {
            painter.drawLine(rect.topRight(), rect.bottomRight());
        }
    };

    drawEdges(selectionDip.adjusted(1.5, 1.5, -1.5, -1.5), QPen(snapCoveAccent, 3.0));

    if (snapCoveHasHistoryFrame() && snapCoveManager_ &&
        snapCoveManager_->isShowingShotHistory() && !snapCoveManager_->isKeptVisible())
    {
        return;
    }

    const qreal handleSize = 10.0;
    const QPoint center = selection.center();
    const QPoint points[] = {selection.topLeft(),     QPoint(center.x(), selection.top()),
                             selection.topRight(),    QPoint(selection.right(), center.y()),
                             selection.bottomRight(), QPoint(center.x(), selection.bottom()),
                             selection.bottomLeft(),  QPoint(selection.left(), center.y())};

    painter.setRenderHint(QPainter::Antialiasing, true);
    for (const QPoint& point : points)
    {
        if (!screenPx.contains(point))
        {
            continue;
        }
        const QPointF local = snapCoveLocalDip(point);
        const QRectF handle(local.x() - handleSize / 2.0, local.y() - handleSize / 2.0, handleSize,
                            handleSize);
        painter.setPen(Qt::NoPen);
        painter.setBrush(snapCoveAccent);
        painter.drawEllipse(handle);
    }
}

void SnapCoveOverlayWindow::snapCoveDrawWindowHighlight(QPainter& painter)
{
    if (!snapCoveManager_ || snapCoveManager_->controller().hasSelection())
    {
        return;
    }
    const SnapCoveWindowInfo& window = snapCoveManager_->hoverWindow();
    if (!window.valid)
    {
        return;
    }
    const QRect visible = window.framePhysical.intersected(snapCoveFrame_.screen.geometryPx);
    if (visible.isEmpty())
    {
        return;
    }
    const QRectF frame = snapCoveLocalDipRect(visible).adjusted(0.5, 0.5, -0.5, -0.5);
    snapCoveChromeBounds_ =
        snapCoveChromeBounds_.united(frame.toAlignedRect().adjusted(-6, -6, 6, 6));

    painter.save();
    painter.setRenderHint(QPainter::Antialiasing, false);
    painter.setBrush(Qt::NoBrush);
    painter.setPen(QPen(snapCoveAccent, 2.0));
    painter.drawRect(frame);

    const qreal corner = 16.0;
    painter.setPen(QPen(QColor(255, 255, 255, 230), 3.0));
    painter.drawLine(frame.topLeft(), frame.topLeft() + QPointF(corner, 0));
    painter.drawLine(frame.topLeft(), frame.topLeft() + QPointF(0, corner));
    painter.drawLine(frame.topRight(), frame.topRight() + QPointF(-corner, 0));
    painter.drawLine(frame.topRight(), frame.topRight() + QPointF(0, corner));
    painter.drawLine(frame.bottomLeft(), frame.bottomLeft() + QPointF(corner, 0));
    painter.drawLine(frame.bottomLeft(), frame.bottomLeft() + QPointF(0, -corner));
    painter.drawLine(frame.bottomRight(), frame.bottomRight() + QPointF(-corner, 0));
    painter.drawLine(frame.bottomRight(), frame.bottomRight() + QPointF(0, -corner));
    painter.restore();

    if (snapCoveManager_->activeIndex() != snapCoveScreenIndex_)
    {
        return;
    }

    QString title = window.uiElementName.trimmed();
    if (title.isEmpty())
    {
        title = window.title.trimmed();
    }
    if (title.isEmpty())
    {
        title = window.className;
    }
    if (title.isEmpty())
    {
        title = window.processName;
    }
    if (title.size() > 48)
    {
        title = title.left(47) + QChar(0x2026);
    }
    const QString text = QStringLiteral("%1  %2 × %3")
                             .arg(title)
                             .arg(window.framePhysical.width())
                             .arg(window.framePhysical.height());

    painter.setFont(QFont(snapCoveUiFontFamily(), 9));
    const QFontMetricsF metrics(painter.font());
    const qreal paddingX = 9.0;
    const qreal paddingY = 5.0;
    const qreal labelWidth = metrics.horizontalAdvance(text) + paddingX * 2.0;
    const qreal labelHeight = metrics.height() + paddingY * 2.0;
    qreal x = frame.left();
    qreal y = frame.top() - labelHeight - 7.0;
    if (y < 6.0)
    {
        y = frame.top() + 7.0;
    }
    x = std::clamp(x, 6.0, std::max(6.0, width() - labelWidth - 6.0));
    y = std::clamp(y, 6.0, std::max(6.0, height() - labelHeight - 6.0));

    const QRectF label(x, y, labelWidth, labelHeight);
    snapCoveChromeBounds_ =
        snapCoveChromeBounds_.united(label.toAlignedRect().adjusted(-2, -2, 2, 2));
    painter.setPen(QPen(snapCoveAccent, 1.0));
    painter.setBrush(snapCoveInfoBackground);
    painter.drawRoundedRect(label, 5.0, 5.0);
    painter.setPen(QColor(245, 245, 245));
    painter.drawText(label, Qt::AlignCenter, text);
}

void SnapCoveOverlayWindow::snapCoveDrawCrosshair(QPainter& painter)
{
    if (!snapCoveCursorInside_)
    {
        return;
    }
    const QPointF cursor = snapCoveLocalDip(snapCoveCursorPhysical_);
    snapCoveChromeBounds_ = snapCoveChromeBounds_.united(
        QRectF(cursor.x() - 14.0, cursor.y() - 14.0, 28.0, 28.0).toAlignedRect());
    painter.save();
    painter.setRenderHint(QPainter::Antialiasing, false);
    const qreal halfThickness = 1.5;
    const qreal halfLength = 11.0;
    const qreal x = cursor.x();
    const qreal y = cursor.y();
    QPolygonF plus;
    plus << QPointF(x - halfThickness, y - halfLength) << QPointF(x + halfThickness, y - halfLength)
         << QPointF(x + halfThickness, y - halfThickness)
         << QPointF(x + halfLength, y - halfThickness) << QPointF(x + halfLength, y + halfThickness)
         << QPointF(x + halfThickness, y + halfThickness)
         << QPointF(x + halfThickness, y + halfLength) << QPointF(x - halfThickness, y + halfLength)
         << QPointF(x - halfThickness, y + halfThickness)
         << QPointF(x - halfLength, y + halfThickness) << QPointF(x - halfLength, y - halfThickness)
         << QPointF(x - halfThickness, y - halfThickness);
    painter.setPen(QPen(QColor(0, 0, 0, 120), 1.0));
    painter.setBrush(QColor(255, 255, 255, 250));
    painter.drawPolygon(plus);
    painter.restore();
}

QRect SnapCoveOverlayWindow::snapCoveChromeBounds() const
{
    return snapCoveChromeBounds_;
}

QRect SnapCoveOverlayWindow::snapCovePredictChrome(const QPoint& cursorPhysical,
                                                   const QRect& hoverPhysical) const
{
    QRect bounds;
    if (!snapCoveManager_ || snapCoveManager_->isKeptVisible())
    {
        return bounds;
    }
    const QRect screenPx = snapCoveFrame_.screen.geometryPx;
    if (screenPx.isEmpty())
    {
        return bounds;
    }

    const QRect selection = snapCoveManager_->controller().selection();
    const bool hasSelection = !selection.isEmpty();
    if (hasSelection)
    {

        const QRect visible = selection.intersected(screenPx);
        if (!visible.isEmpty())
        {
            const QPoint anchor = snapCoveLocalDipRect(visible).topLeft().toPoint();
            bounds = bounds.united(QRect(anchor.x() - 4, anchor.y() - 80, 260, 100));
        }
    }

    if (!hasSelection && !hoverPhysical.isEmpty())
    {
        const QRect visible = hoverPhysical.intersected(screenPx);
        if (!visible.isEmpty())
        {
            const QRect frame = snapCoveLocalDipRect(visible).toAlignedRect();
            bounds = frame.adjusted(-8, -8, 8, 8);

            const QRect labelBand(
                0, std::max(0, frame.top() >= 60 ? frame.top() - 46 : frame.top()), width(), 46);
            bounds = bounds.united(labelBand.intersected(rect()));
        }
    }

    if (snapCoveManager_->activeIndex() != snapCoveScreenIndex_ ||
        !screenPx.contains(cursorPhysical))
    {
        return bounds.intersected(rect());
    }

    const QPointF cursor = snapCoveLocalDip(cursorPhysical);
    if (snapCoveManager_->options().showCrosshair)
    {
        bounds =
            bounds.united(QRectF(cursor.x() - 16.0, cursor.y() - 16.0, 32.0, 32.0).toAlignedRect());
    }
    if (snapCoveManager_->options().showMagnifier)
    {
        if (const auto geometry = snapCoveMagnifierGeometry(cursorPhysical))
        {
            bounds = bounds.united(geometry->box.toAlignedRect()
                                       .united(geometry->panel.toAlignedRect())
                                       .adjusted(-4, -4, 4, 4));
        }
    }
    if (snapCoveManager_->options().showSizeInfo && !snapCoveManager_->options().showMagnifier)
    {

        bounds = bounds.united(
            QRectF(cursor.x() - 16.0, cursor.y() - 60.0, 360.0, 130.0).toAlignedRect());
    }
    if (snapCoveFrame_.screen.isPrimary && hasSelection != snapCovePaintedHasSelection_)
    {

        bounds = bounds.united(QRect(0, std::max(0, height() - 84), width(), 84));
    }
    return bounds.intersected(rect());
}

std::optional<SnapCoveOverlayWindow::SnapCoveMagnifierGeometry>
SnapCoveOverlayWindow::snapCoveMagnifierGeometry(const QPoint& cursorPhysical) const
{
    if (!snapCoveManager_ || snapCoveVisibleImage().isNull())
    {
        return std::nullopt;
    }
    if (!snapCoveVisibleImagePhysical().contains(cursorPhysical))
    {
        return std::nullopt;
    }
    const int zoom = std::clamp(snapCoveManager_->options().magnifierZoom, 2, 32);
    const qreal targetCell = std::clamp(qreal(zoom) * 1.2, 6.0, 30.0);
    const auto snapCoveOdd = [](int value) { return value % 2 == 0 ? value + 1 : value; };
    constexpr qreal baseWidth = 172.0;
    constexpr qreal baseHeight = 98.0;

    SnapCoveMagnifierGeometry geometry;
    geometry.columns = snapCoveOdd(std::max(3, qRound(baseWidth / targetCell)));
    geometry.rows = snapCoveOdd(std::max(3, qRound(baseHeight / targetCell)));
    geometry.cellDip = baseWidth / qreal(geometry.columns);
    const QSizeF boxSize(qreal(geometry.columns) * geometry.cellDip,
                         qreal(geometry.rows) * geometry.cellDip);

    const QColor color = snapCovePixelColor(cursorPhysical);
    const SnapCoveColorFormat format = snapCoveManager_->colorFormat();

    snapCoveEnsureTextCache();
    const QFontMetricsF& metrics = *snapCoveTextMetrics_;
    const qreal lineHeight = std::max(metrics.height(), 16.0);
    const qreal paddingX = 14.0;
    const qreal paddingY = 9.0;
    const qreal swatchDip = 14.0;
    const qreal swatchGap = 9.0;

    const QString coordinateText =
        QStringLiteral("(%1, %2)").arg(cursorPhysical.x()).arg(cursorPhysical.y());
    const QString colorText = snapCoveColorLabel(color, format);
    const qreal colorLineWidth = swatchDip + swatchGap + metrics.horizontalAdvance(colorText);
    const qreal contentWidth =
        std::max(std::max(metrics.horizontalAdvance(coordinateText),
                          metrics.horizontalAdvance(snapCoveCopyColorText_)),
                 std::max(metrics.horizontalAdvance(snapCoveSwitchFormatText_), colorLineWidth));
    const qreal panelWidth = std::max(boxSize.width(), contentWidth + paddingX * 2.0);
    const qreal panelHeight = lineHeight * 4.0 + paddingY * 2.0;
    const qreal blockHeight = boxSize.height() + panelHeight;

    const qreal offset = 18.0;
    const QPointF cursorDip = snapCoveLocalDip(cursorPhysical);
    qreal blockX = cursorDip.x() + offset;
    qreal blockY = cursorDip.y() + offset;
    if (blockX + panelWidth > width() - 8.0)
    {
        blockX = cursorDip.x() - panelWidth - offset;
    }
    if (blockY + blockHeight > height() - 28.0)
    {
        blockY = cursorDip.y() - blockHeight - offset;
    }
    blockX = std::clamp(blockX, 8.0, std::max(8.0, width() - panelWidth - 8.0));
    blockY = std::clamp(blockY, 8.0, std::max(8.0, height() - blockHeight - 28.0));

    geometry.box = QRectF(blockX + (panelWidth - boxSize.width()) / 2.0, blockY, boxSize.width(),
                          boxSize.height());
    geometry.panel = QRectF(blockX, geometry.box.bottom(), panelWidth, panelHeight);
    return geometry;
}

void SnapCoveOverlayWindow::snapCoveDrawMagnifier(QPainter& painter, const QPoint& cursorPhysical)
{
    const QImage& image = snapCoveVisibleImage();
    if (!snapCoveManager_ || image.isNull())
    {
        return;
    }
    const auto geometry = snapCoveMagnifierGeometry(cursorPhysical);
    if (!geometry)
    {
        return;
    }
    const QRectF box = geometry->box;
    const QRectF panel = geometry->panel;
    const int columns = geometry->columns;
    const int rows = geometry->rows;
    const int centerColumn = columns / 2;
    const int centerRow = rows / 2;
    const qreal cellDip = geometry->cellDip;

    snapCoveChromeBounds_ = snapCoveChromeBounds_.united(
        box.toAlignedRect().united(panel.toAlignedRect()).adjusted(-4, -4, 4, 4));

    const QColor color = snapCovePixelColor(cursorPhysical);

    snapCoveEnsureTextCache();
    painter.setFont(snapCoveTextFont_);

    const QRect imagePhysical = snapCoveVisibleImagePhysical();
    if (imagePhysical.isEmpty() || imagePhysical.width() <= 0 || imagePhysical.height() <= 0)
    {
        return;
    }
    const QPoint localPhysical = cursorPhysical - imagePhysical.topLeft();
    const qreal scaleX = qreal(image.width()) / qreal(imagePhysical.width());
    const qreal scaleY = qreal(image.height()) / qreal(imagePhysical.height());
    const qreal pixelX = std::floor(localPhysical.x() * scaleX);
    const qreal pixelY = std::floor(localPhysical.y() * scaleY);
    const QRectF sourceArea((pixelX - centerColumn) * scaleX, (pixelY - centerRow) * scaleY,
                            qreal(columns) * scaleX, qreal(rows) * scaleY);
    const QRectF sourceVisible = sourceArea.intersected(QRectF(image.rect()));

    painter.save();
    painter.setRenderHint(QPainter::SmoothPixmapTransform, false);
    painter.setRenderHint(QPainter::Antialiasing, false);
    painter.fillRect(box, QColor(0, 0, 0, 235));
    if (!sourceVisible.isEmpty() && sourceArea.width() > 0.0 && sourceArea.height() > 0.0)
    {
        const QRectF target(box.left() + (sourceVisible.left() - sourceArea.left()) /
                                             sourceArea.width() * box.width(),
                            box.top() + (sourceVisible.top() - sourceArea.top()) /
                                            sourceArea.height() * box.height(),
                            sourceVisible.width() / sourceArea.width() * box.width(),
                            sourceVisible.height() / sourceArea.height() * box.height());
        painter.drawImage(target, image, sourceVisible);
    }

    const QRectF centerCell(box.left() + qreal(centerColumn) * cellDip,
                            box.top() + qreal(centerRow) * cellDip, cellDip, cellDip);
    const QColor bandColor(41, 171, 226, 170);
    painter.fillRect(QRectF(box.left(), centerCell.top(), centerCell.left() - box.left(), cellDip),
                     bandColor);
    painter.fillRect(
        QRectF(centerCell.right(), centerCell.top(), box.right() - centerCell.right(), cellDip),
        bandColor);
    painter.fillRect(QRectF(centerCell.left(), box.top(), cellDip, centerCell.top() - box.top()),
                     bandColor);
    painter.fillRect(
        QRectF(centerCell.left(), centerCell.bottom(), cellDip, box.bottom() - centerCell.bottom()),
        bandColor);

    if (snapCoveManager_->options().showMagnifierGrid)
    {
        painter.setPen(QPen(QColor(190, 190, 190, 90), 1.0));
        for (int column = 1; column < columns; ++column)
        {
            const qreal x = std::round(box.left() + qreal(column) * cellDip) + 0.5;
            painter.drawLine(QPointF(x, box.top()), QPointF(x, box.bottom()));
        }
        for (int row = 1; row < rows; ++row)
        {
            const qreal y = std::round(box.top() + qreal(row) * cellDip) + 0.5;
            painter.drawLine(QPointF(box.left(), y), QPointF(box.right(), y));
        }
    }

    painter.setBrush(Qt::NoBrush);
    painter.setPen(QPen(QColor(255, 255, 255, 235), 1.5));
    painter.drawRect(centerCell.adjusted(0.75, 0.75, -0.75, -0.75));
    painter.setPen(QPen(Qt::white, 2.0));
    painter.drawRect(box.adjusted(1.0, 1.0, -1.0, -1.0));
    painter.restore();

    snapCoveDrawMagnifierPanel(painter, panel, cursorPhysical, color);
}

void SnapCoveOverlayWindow::snapCoveDrawMagnifierPanel(QPainter& painter, const QRectF& panel,
                                                       const QPoint& cursorPhysical,
                                                       const QColor& color)
{
    if (!snapCoveManager_)
    {
        return;
    }
    snapCoveChromeBounds_ = snapCoveChromeBounds_.united(panel.toAlignedRect());
    const SnapCoveColorFormat format = snapCoveManager_->colorFormat();

    snapCoveEnsureTextCache();
    painter.save();
    painter.setFont(snapCoveTextFont_);
    const QFontMetricsF& metrics = *snapCoveTextMetrics_;
    const qreal lineHeight = std::max(metrics.height(), 16.0);
    const qreal paddingY = 9.0;
    const qreal swatchDip = 14.0;
    const qreal swatchGap = 9.0;

    painter.setPen(Qt::NoPen);
    painter.setBrush(QColor(0, 0, 0, 240));
    painter.drawRect(panel);

    const QString coordinateText =
        QStringLiteral("(%1, %2)").arg(cursorPhysical.x()).arg(cursorPhysical.y());
    const QString colorText = snapCoveColorLabel(color, format);
    const QString& copyText = snapCoveCopyColorText_;
    const QString& formatText = snapCoveSwitchFormatText_;

    const qreal firstLineCenter = panel.top() + paddingY + lineHeight / 2.0;
    const qreal lineStep = lineHeight;

    painter.setPen(QColor(245, 245, 245));
    painter.drawText(
        QRectF(panel.left(), firstLineCenter - lineHeight / 2.0, panel.width(), lineHeight),
        Qt::AlignCenter, coordinateText);

    const qreal colorLineTop = firstLineCenter + lineStep - lineHeight / 2.0;
    const qreal colorLineWidth = swatchDip + swatchGap + metrics.horizontalAdvance(colorText);
    const qreal colorLineLeft = panel.center().x() - colorLineWidth / 2.0;
    const QRectF swatch(colorLineLeft, colorLineTop + (lineHeight - swatchDip) / 2.0, swatchDip,
                        swatchDip);
    painter.setPen(Qt::NoPen);
    painter.setBrush(color);
    painter.drawRect(swatch);
    painter.setBrush(Qt::NoBrush);
    painter.setPen(QPen(QColor(235, 235, 235), 1.0));
    painter.drawRect(swatch);
    painter.setPen(QColor(245, 245, 245));
    painter.drawText(QRectF(colorLineLeft + swatchDip + swatchGap, colorLineTop,
                            metrics.horizontalAdvance(colorText) + 2.0, lineHeight),
                     Qt::AlignLeft | Qt::AlignVCenter, colorText);

    painter.drawText(QRectF(panel.left(), colorLineTop + lineStep, panel.width(), lineHeight),
                     Qt::AlignCenter, copyText);
    painter.drawText(QRectF(panel.left(), colorLineTop + lineStep * 2.0, panel.width(), lineHeight),
                     Qt::AlignCenter, formatText);
    painter.restore();
}

void SnapCoveOverlayWindow::snapCoveDrawInfoBar(QPainter& painter, const QPoint& cursorPhysical)
{
    if (!snapCoveManager_ || !snapCoveManager_->options().showSizeInfo)
    {
        return;
    }

    const QRect selection = snapCoveManager_->controller().selection();
    QString text;
    QPointF anchor;
    bool hasAnchor = false;

    if (!selection.isEmpty())
    {
        text = QStringLiteral("%1 × %2 px").arg(selection.width()).arg(selection.height());
        const QRect visible = selection.intersected(snapCoveFrame_.screen.geometryPx);
        if (!visible.isEmpty())
        {
            anchor = snapCoveLocalDipRect(visible).topLeft();
            hasAnchor = true;
        }
    }
    else if (snapCoveCursorInside_)
    {
        if (snapCoveManager_->options().showMagnifier)
        {
            return;
        }
        const QColor color = snapCovePixelColor(cursorPhysical);
        text = QStringLiteral("%1, %2   %3")
                   .arg(cursorPhysical.x())
                   .arg(cursorPhysical.y())
                   .arg(snapCoveColorLabel(color, snapCoveManager_->colorFormat()));
        anchor = snapCoveLocalDip(cursorPhysical) + QPointF(18.0, 18.0);
        hasAnchor = true;
    }

    if (!hasAnchor || text.isEmpty())
    {
        return;
    }

    painter.setFont(QFont(snapCoveUiFontFamily(), 9));
    const QFontMetricsF metrics(painter.font());
    const qreal paddingX = 8.0;
    const qreal paddingY = 4.0;
    const qreal textWidth = metrics.horizontalAdvance(text);
    const qreal barWidth = textWidth + paddingX * 2.0;
    const qreal barHeight = metrics.height() + paddingY * 2.0;

    qreal x = anchor.x();
    qreal y = anchor.y() - barHeight - 8.0;
    if (y < 6.0)
    {
        y = anchor.y() + 10.0;
    }
    x = std::clamp(x, 6.0, std::max(6.0, width() - barWidth - 6.0));
    y = std::clamp(y, 6.0, std::max(6.0, height() - barHeight - 6.0));

    const QRectF pill(x, y, barWidth, barHeight);
    snapCoveChromeBounds_ = snapCoveChromeBounds_.united(pill.toAlignedRect());
    snapCoveDrawPill(painter, pill, snapCoveInfoBackground, text);
}

void SnapCoveOverlayWindow::snapCoveDrawHint(QPainter& painter)
{
    if (!snapCoveManager_)
    {
        return;
    }

    bool hintHost = snapCoveFrame_.screen.isPrimary;
    if (snapCoveManager_->isShowingShotHistory())
    {
        const QRect historySelection = snapCoveManager_->controller().selection();
        hintHost = !historySelection.isEmpty() &&
                   snapCoveFrame_.screen.geometryPx.contains(historySelection.center());
    }
    if (!hintHost)
    {
        return;
    }

    const bool hasSelection = snapCoveManager_->controller().hasSelection();
    const bool saveOnConfirm = snapCoveManager_->options().saveOnConfirm;
    const bool editOnConfirm = snapCoveManager_->options().editOnConfirm;
    const bool browsingShotHistory = snapCoveManager_->isShowingShotHistory();
    QString text;
    if (browsingShotHistory)
    {
        text = snapCoveManager_->text(
            QStringLiteral("overlay.hint.historyShot"),
            QStringLiteral("历史截图 · %1 翻页 · Enter 确认 · 右键退出"));
        const QString keys = snapCoveShotHistoryKeyHint(
            snapCoveManager_->options().shotHistoryPrevKey,
            snapCoveManager_->options().shotHistoryNextKey);
        if (!keys.isEmpty())
        {
            if (text.contains(QStringLiteral("%1")))
            {
                text = text.arg(keys);
            }
            else
            {
                text.replace(QStringLiteral("[ / ]"), keys);
            }
        }
        else if (text.contains(QStringLiteral("%1")))
        {
            text = text.arg(QStringLiteral("[ / ]"));
        }
    }
    else if (hasSelection)
    {
        if (editOnConfirm)
        {
            text = snapCoveManager_->text(
                QStringLiteral("overlay.hint.adjustEdit"),
                QStringLiteral("拖动/八向缩放 · Enter 标注 · Ctrl+S 保存 · 右键取消"));
        }
        else if (saveOnConfirm)
        {
            text = snapCoveManager_->text(
                QStringLiteral("overlay.hint.adjustSave"),
                QStringLiteral("拖动/八向缩放 · Enter 保存 · Ctrl+S 保存 · 右键取消"));
        }
        else
        {
            text = snapCoveManager_->text(
                QStringLiteral("overlay.hint.adjust"),
                QStringLiteral("拖动/八向缩放 · Enter 复制 · Ctrl+S 保存 · 右键取消"));
        }
    }
    else if (editOnConfirm)
    {
        if (snapCoveManager_->options().smartWindowSelection())
        {
            text = snapCoveManager_->text(
                QStringLiteral("overlay.hint.smartSelectEdit"),
                QStringLiteral("拖拽框选 · 单击截取窗口 · 松开即进入标注 · 右键取消"));
        }
        else
        {
            text = snapCoveManager_->text(QStringLiteral("overlay.hint.selectEdit"),
                                          QStringLiteral("拖拽框选 · 松开即进入标注 · 右键取消"));
        }
    }
    else if (saveOnConfirm)
    {
        text = snapCoveManager_->text(QStringLiteral("overlay.hint.selectSave"),
                                      QStringLiteral("拖拽选择区域 · 双击保存 · 右键取消"));
    }
    else
    {
        text = snapCoveManager_->text(QStringLiteral("overlay.hint.select"),
                                      QStringLiteral("拖拽选择区域 · 双击复制 · 右键取消"));
    }

    snapCoveEnsureTextCache();
    painter.setFont(snapCoveTextFont_);
    const QFontMetricsF& metrics = *snapCoveTextMetrics_;
    const qreal paddingX = 14.0;
    const qreal barWidth = metrics.horizontalAdvance(text) + paddingX * 2.0;
    const qreal barHeight = metrics.height() + 12.0;
    const qreal margin = 18.0;
    qreal x = margin;
    qreal y = height() - barHeight - margin;
    if (snapCoveShortcutPanelRect_.isValid())
    {
        const qreal aboveTop = snapCoveShortcutPanelRect_.top() - barHeight - 10.0;
        if (aboveTop >= margin)
        {
            y = aboveTop;
        }
        else
        {
            x = std::min(std::max(margin, snapCoveShortcutPanelRect_.right() + 12.0),
                         std::max(margin, width() - barWidth - margin));
        }
    }
    x = std::clamp(x, margin, std::max(margin, width() - barWidth - margin));
    y = std::clamp(y, margin, std::max(margin, height() - barHeight - margin));
    const QRectF pill(x, y, barWidth, barHeight);
    snapCoveDrawPill(painter, pill, snapCoveHintBackground, text);
}

void SnapCoveOverlayWindow::snapCoveDrawShortcutHint(QPainter& painter)
{
    if (!snapCoveManager_ || !snapCoveCursorInside_)
    {
        snapCoveShortcutPanelRect_ = QRectF();
        return;
    }
    const QRectF previousPanel = snapCoveShortcutPanelRect_.adjusted(4, 4, -4, -4);
    snapCoveShortcutPanelRect_ = QRectF();

    const SnapCoveOverlayOptions& options = snapCoveManager_->options();
    const bool hasSelection = snapCoveManager_->controller().hasSelection();
    const auto text = [this](const char* key, const char* fallback)
    {
        return snapCoveManager_->text(QString::fromUtf8(key), QString::fromUtf8(fallback));
    };
    const auto keyText = [](const QKeySequence& sequence)
    {
        return sequence.toString(QKeySequence::NativeText);
    };

    QVector<QKeySequence> shotKeys;
    if (snapCoveManager_->canBrowseShotHistory())
    {
        if (!options.shotHistoryPrevKey.isEmpty())
        {
            shotKeys.append(options.shotHistoryPrevKey);
        }
        if (!options.shotHistoryNextKey.isEmpty())
        {
            shotKeys.append(options.shotHistoryNextKey);
        }
    }
    QVector<QKeySequence> historyKeys;
    if (snapCoveManager_->canBrowseSelectionHistory())
    {
        const QKeySequence candidates[] = {options.historyPrevKey, options.historyNextKey};
        for (const QKeySequence& candidate : candidates)
        {
            if (!candidate.isEmpty() && !shotKeys.contains(candidate))
            {
                historyKeys.append(candidate);
            }
        }
    }
    const auto isTaken = [&](const QKeySequence& sequence)
    {
        return shotKeys.contains(sequence) || historyKeys.contains(sequence);
    };
    const auto joinKeys = [&](const QVector<QKeySequence>& keys)
    {
        QStringList parts;
        for (const QKeySequence& key : keys)
        {
            parts.append(keyText(key));
        }
        return parts.join(QStringLiteral(" / "));
    };

    QVector<SnapCoveShortcutHintRow> rows;
    const auto addRow = [&](const QString& key, const char* descriptionKey,
                            const char* descriptionFallback)
    {
        rows.append({key, text(descriptionKey, descriptionFallback)});
    };

    if (snapCoveManager_->canToggleHoverScope() && !isTaken(QKeySequence(Qt::Key_Tab)))
    {
        addRow(text("overlay.shortcuts.key.detectTarget", "Tab"), "overlay.shortcuts.detectTarget",
               "切换检测窗口或元素");
    }
    if (!historyKeys.isEmpty())
    {
        addRow(joinKeys(historyKeys), "overlay.shortcuts.history", "切换历史截图区域");
    }
    if (!shotKeys.isEmpty())
    {
        addRow(joinKeys(shotKeys), "overlay.shortcuts.shotHistory", "查看截图历史记录");
    }
    if (hasSelection)
    {
        const QKeySequence nudgeKeys[] = {QKeySequence(Qt::Key_Left), QKeySequence(Qt::Key_Right),
                                          QKeySequence(Qt::Key_Up), QKeySequence(Qt::Key_Down)};
        bool nudgeAvailable = true;
        for (const QKeySequence& key : nudgeKeys)
        {
            if (isTaken(key))
            {
                nudgeAvailable = false;
                break;
            }
        }
        if (nudgeAvailable)
        {
            addRow(text("overlay.shortcuts.key.nudge", "方向键"), "overlay.shortcuts.nudge",
                   "微调选区");
        }
    }
    if (!isTaken(QKeySequence(Qt::Key_Shift)))
    {
        addRow(text("overlay.shortcuts.key.colorFormat", "Shift"),
               "overlay.shortcuts.colorFormat", "切换颜色格式");
    }
    if (!isTaken(QKeySequence(Qt::Key_C)))
    {
        addRow(text("overlay.shortcuts.key.copyColor", "C"), "overlay.shortcuts.copyColor",
               "复制颜色值");
    }
    if (hasSelection && !isTaken(QKeySequence(Qt::Key_Return)) &&
        !isTaken(QKeySequence(Qt::Key_Enter)))
    {
        addRow(text("overlay.shortcuts.key.confirm", "Enter"), "overlay.shortcuts.confirm",
               "确认截图");
    }
    if (hasSelection && !isTaken(QKeySequence(Qt::CTRL | Qt::Key_C)))
    {
        addRow(text("overlay.shortcuts.key.copy", "Ctrl + C"), "overlay.shortcuts.copy",
               "复制截图");
    }
    if (hasSelection && !isTaken(QKeySequence(Qt::CTRL | Qt::Key_S)))
    {
        addRow(text("overlay.shortcuts.key.save", "Ctrl + S"), "overlay.shortcuts.save",
               "保存截图");
    }
    if (!isTaken(QKeySequence(Qt::Key_Escape)))
    {
        addRow(text("overlay.shortcuts.key.cancel", "Esc / 右键"), "overlay.shortcuts.cancel",
               "取消截图");
    }

    if (rows.isEmpty())
    {
        return;
    }

    QFont keyFont(snapCoveUiFontFamily(), 8);
    keyFont.setBold(true);
    QFont descriptionFont(snapCoveUiFontFamily(), 9);
    const QFontMetricsF keyMetrics(keyFont);
    const QFontMetricsF descriptionMetrics(descriptionFont);

    const qreal panelPaddingX = 14.0;
    const qreal panelPaddingY = 12.0;
    const qreal keyPaddingX = 9.0;
    const qreal keyPaddingY = 4.0;
    const qreal columnGap = 12.0;
    const qreal rowGap = 6.0;
    const qreal rowHeight =
        std::max(keyMetrics.height() + keyPaddingY * 2.0, descriptionMetrics.height() + 4.0);

    qreal keyColumnWidth = 0.0;
    qreal descriptionColumnWidth = 0.0;
    for (const SnapCoveShortcutHintRow& row : rows)
    {
        keyColumnWidth =
            std::max(keyColumnWidth, keyMetrics.horizontalAdvance(row.keyText) + keyPaddingX * 2.0);
        descriptionColumnWidth = std::max(
            descriptionColumnWidth, descriptionMetrics.horizontalAdvance(row.description));
    }

    const int rowCount = int(rows.size());
    const qreal panelWidth =
        panelPaddingX * 2.0 + keyColumnWidth + columnGap + descriptionColumnWidth;
    const qreal panelHeight = panelPaddingY * 2.0 + rowHeight * rowCount + rowGap * (rowCount - 1);
    const qreal margin = 18.0;
    const qreal leftX = margin;
    const qreal rightX = std::max(margin, width() - panelWidth - margin);
    const qreal topY = margin;
    const qreal bottomY = std::max(margin, height() - panelHeight - margin);
    const QRect selectionPhysical = snapCoveManager_->controller().selection();
    const QRectF selectionDip =
        selectionPhysical.isEmpty() ? QRectF() : snapCoveLocalDipRect(selectionPhysical);
    const bool interacting =
        snapCoveManager_->controller().interaction() !=
        SnapCoveSelectionController::Interaction::None;
    QRectF panel;
    const QRectF defaultPanel(leftX, bottomY, panelWidth, panelHeight);
    if (interacting && previousPanel.isValid())
    {
        panel = QRectF(previousPanel.left(), previousPanel.bottom() - panelHeight, panelWidth,
                       panelHeight);
        if (panel.right() > width() - margin)
        {
            panel.moveLeft(rightX);
        }
        if (panel.top() < margin)
        {
            panel.moveTop(topY);
        }
        if (panel.left() < margin)
        {
            panel.moveLeft(margin);
        }
        if (panel.bottom() > height() - margin)
        {
            panel.moveTop(bottomY);
        }
    }
    else
    {
        panel = defaultPanel;
        if (panel.right() > width() - margin)
        {
            panel.moveLeft(rightX);
        }
        if (panel.top() < margin)
        {
            panel.moveTop(topY);
        }
        const QPointF cursorDip = snapCoveLocalDip(snapCoveCursorPhysical_);
        const QRectF cursorZone(cursorDip.x() - 26.0, cursorDip.y() - 26.0, 52.0, 52.0);
        const auto overlapArea = [](const QRectF& a, const QRectF& b)
        {
            const QRectF overlap = a.intersected(b);
            return overlap.isEmpty() ? 0.0 : overlap.width() * overlap.height();
        };
        const auto score = [&](const QRectF& candidate)
        {
            return overlapArea(candidate, selectionDip) +
                   overlapArea(candidate, cursorZone) * 4.0;
        };
        qreal bestScore = score(panel);
        if (bestScore > 0.0)
        {
            const QRectF candidates[] = {
                QRectF(leftX, bottomY, panelWidth, panelHeight),
                QRectF(rightX, bottomY, panelWidth, panelHeight),
                QRectF(leftX, topY, panelWidth, panelHeight),
                QRectF(rightX, topY, panelWidth, panelHeight),
            };
            QRectF best = panel;
            for (const QRectF& candidate : candidates)
            {
                if (candidate.left() < margin || candidate.top() < margin ||
                    candidate.right() > width() - margin ||
                    candidate.bottom() > height() - margin)
                {
                    continue;
                }
                const qreal candidateScore = score(candidate);
                if (candidateScore < bestScore)
                {
                    bestScore = candidateScore;
                    best = candidate;
                }
            }
            panel = best;
        }
    }

    painter.save();
    painter.setRenderHint(QPainter::Antialiasing, true);
    painter.setPen(QPen(snapCoveShortcutPanelBorder, 1.0));
    painter.setBrush(snapCoveShortcutPanelBackground);
    painter.drawRoundedRect(panel.adjusted(0.5, 0.5, -0.5, -0.5), 10.0, 10.0);

    qreal rowTop = panel.top() + panelPaddingY;
    for (const SnapCoveShortcutHintRow& row : rows)
    {
        const qreal keyHeight = keyMetrics.height() + keyPaddingY * 2.0;
        const QRectF keyRect(panel.left() + panelPaddingX, rowTop + (rowHeight - keyHeight) / 2.0,
                             keyColumnWidth, keyHeight);
        painter.setPen(Qt::NoPen);
        painter.setBrush(snapCoveShortcutKeyBackground);
        painter.drawRoundedRect(keyRect, 5.0, 5.0);

        painter.setFont(keyFont);
        painter.setPen(snapCoveShortcutKeyText);
        painter.drawText(keyRect, Qt::AlignCenter, row.keyText);

        painter.setFont(descriptionFont);
        painter.setPen(snapCoveShortcutDescriptionText);
        const QRectF descriptionRect(panel.left() + panelPaddingX + keyColumnWidth + columnGap,
                                     rowTop,
                                     panel.right() - panelPaddingX - keyColumnWidth - columnGap -
                                         panelPaddingX,
                                     rowHeight);
        painter.drawText(descriptionRect, Qt::AlignVCenter | Qt::AlignLeft, row.description);

        rowTop += rowHeight + rowGap;
    }
    painter.restore();

    snapCoveShortcutPanelRect_ = panel.adjusted(-4, -4, 4, 4);
}

QColor SnapCoveOverlayWindow::snapCovePixelColor(const QPoint& physical) const
{
    const QImage& image = snapCoveVisibleImage();
    const QRect imagePhysical = snapCoveVisibleImagePhysical();
    if (image.isNull() || imagePhysical.isEmpty() || !imagePhysical.contains(physical))
    {
        return QColor(0, 0, 0);
    }
    const QPoint local = physical - imagePhysical.topLeft();
    const int x = std::clamp(int(qreal(local.x()) * image.width() / imagePhysical.width()), 0,
                             image.width() - 1);
    const int y = std::clamp(int(qreal(local.y()) * image.height() / imagePhysical.height()), 0,
                             image.height() - 1);
    return image.pixelColor(x, y);
}

}
