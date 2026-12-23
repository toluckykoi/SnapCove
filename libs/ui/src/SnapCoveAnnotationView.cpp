// @Author      ：幸运锦鲤
// @Time        : 2026-11-12
// @version     : C++
// @Update time : 2026-12-23
// @Description : 标注视图实现，处理交互与绘制

#include <snapcove/SnapCoveAnnotationView.h>

#include <snapcove/SnapCoveAnnotationItem.h>
#include <snapcove/SnapCoveAnnotationRegistryInterface.h>
#include <snapcove/SnapCoveAnnotationScene.h>
#include <snapcove/SnapCoveAnnotationToolInterface.h>

#include <QGraphicsScene>
#include <QGraphicsTextItem>
#include <QGuiApplication>
#include <QInputMethod>
#include <QJsonArray>
#include <QJsonObject>
#include <QKeyEvent>
#include <QKeySequence>
#include <QLineF>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPixmap>
#include <QResizeEvent>
#include <QScrollBar>
#include <QTextCursor>
#include <QTextDocument>
#include <QUndoStack>
#include <QWheelEvent>

#include <algorithm>
#include <cmath>
#include <utility>

#if defined(Q_OS_WIN)
#include <windows.h>
#endif

namespace snapcove
{

namespace
{

const QColor snapCoveSelectionColor(59, 130, 246);
constexpr qreal snapCoveHandleSize = 8.0;
constexpr qreal snapCoveEraseRadius = 12.0;
constexpr qreal snapCoveHitTolerance = 3.0;
constexpr qreal snapCoveCursorDesignExtent = 30.0;
constexpr qreal snapCoveCursorBaseExtent = 22.0;
constexpr qreal snapCoveCursorSystemBase = 32.0;
constexpr qreal snapCovePenTipX = 7.0;
constexpr qreal snapCovePenTipY = 24.0;
constexpr qreal snapCoveMarkerTipX = 6.5;
constexpr qreal snapCoveMarkerTipY = 23.0;
constexpr qreal snapCoveAngularStep = 3.14159265358979323846 / 4.0;

QPointF snapCoveAngularPoint(const QPointF& start, const QPointF& current)
{
    const QPointF delta = current - start;
    const qreal length = std::hypot(delta.x(), delta.y());
    if (length <= 0.0001)
    {
        return current;
    }
    const qreal angle =
        std::round(std::atan2(delta.y(), delta.x()) / snapCoveAngularStep) * snapCoveAngularStep;
    return start + QPointF(std::cos(angle) * length, std::sin(angle) * length);
}

QPointF snapCoveSquarePoint(const QPointF& start, const QPointF& current)
{
    const QPointF delta = current - start;
    const qreal extent = std::max(std::abs(delta.x()), std::abs(delta.y()));
    return QPointF(start.x() + (delta.x() < 0.0 ? -extent : extent),
                   start.y() + (delta.y() < 0.0 ? -extent : extent));
}

qreal snapCoveSystemCursorScale()
{
#if defined(Q_OS_WIN)
    static const qreal scale = []
    {
        const int side = GetSystemMetrics(SM_CXCURSOR);
        return side > 0 ? std::clamp(side / snapCoveCursorSystemBase, 0.75, 2.0) : 1.0;
    }();
    return scale;
#else
    return 1.0;
#endif
}

qreal snapCoveCursorScale(qreal dpr)
{
    const qreal ratio = dpr > 0.0 ? dpr : 1.0;
    return snapCoveCursorBaseExtent * snapCoveSystemCursorScale() / snapCoveCursorDesignExtent *
           ratio;
}

int snapCoveCursorSide(qreal scale)
{
    return std::max(8, qRound(snapCoveCursorDesignExtent * scale));
}

QPen snapCoveCursorOutlinePen()
{
    QPen pen(QColor(26, 28, 32, 210), 1.5);
    pen.setJoinStyle(Qt::RoundJoin);
    pen.setCapStyle(Qt::RoundCap);
    return pen;
}

QPixmap snapCovePenCursorPixmap(qreal scale)
{
    QPixmap pixmap(snapCoveCursorSide(scale), snapCoveCursorSide(scale));
    pixmap.fill(Qt::transparent);

    QPainter painter(&pixmap);
    painter.setRenderHint(QPainter::Antialiasing, true);
    painter.scale(scale, scale);
    painter.translate(snapCovePenTipX, snapCovePenTipY);
    painter.rotate(-45.0);

    constexpr qreal half = 3.1;
    constexpr qreal coneEnd = 5.0;
    constexpr qreal bodyEnd = 18.6;
    constexpr qreal ferruleEnd = 21.0;
    constexpr qreal eraserEnd = 24.6;

    QPainterPath cone;
    cone.moveTo(0.0, 0.0);
    cone.lineTo(coneEnd, -half);
    cone.lineTo(coneEnd, half);
    cone.closeSubpath();

    QPainterPath lead;
    lead.moveTo(0.0, 0.0);
    lead.lineTo(1.6, -0.9);
    lead.lineTo(1.6, 0.9);
    lead.closeSubpath();

    const QRectF bodyRect(coneEnd, -half, bodyEnd - coneEnd, half * 2.0);
    const QRectF ferruleRect(bodyEnd, -half, ferruleEnd - bodyEnd, half * 2.0);
    const QRectF eraserRect(ferruleEnd, -half, eraserEnd - ferruleEnd, half * 2.0);

    painter.setPen(snapCoveCursorOutlinePen());
    painter.setBrush(QColor(233, 199, 152));
    painter.drawPath(cone);

    painter.setBrush(QColor(58, 60, 66));
    painter.drawPath(lead);

    painter.setBrush(QColor(255, 203, 77));
    painter.drawRect(bodyRect);
    painter.setPen(Qt::NoPen);
    painter.setBrush(QColor(226, 168, 40));
    painter.drawRect(QRectF(coneEnd, 0.9, bodyEnd - coneEnd, half - 0.9));

    painter.setPen(snapCoveCursorOutlinePen());
    painter.setBrush(QColor(202, 208, 220));
    painter.drawRect(ferruleRect);
    painter.setBrush(QColor(233, 137, 117));
    painter.drawRoundedRect(eraserRect, half * 0.8, half * 0.8);
    painter.end();
    return pixmap;
}

QPixmap snapCoveMarkerCursorPixmap(qreal scale)
{
    QPixmap pixmap(snapCoveCursorSide(scale), snapCoveCursorSide(scale));
    pixmap.fill(Qt::transparent);

    QPainter painter(&pixmap);
    painter.setRenderHint(QPainter::Antialiasing, true);
    painter.scale(scale, scale);
    painter.translate(snapCoveMarkerTipX, snapCoveMarkerTipY);
    painter.rotate(-45.0);

    constexpr qreal nibHalf = 3.4;
    constexpr qreal bodyHalf = 4.2;
    constexpr qreal nibEnd = 6.6;
    constexpr qreal bodyEnd = 22.5;
    painter.translate(0.0, -nibHalf);

    QPainterPath nib;
    nib.moveTo(0.0, nibHalf);
    nib.lineTo(3.2, -nibHalf);
    nib.lineTo(nibEnd, -bodyHalf);
    nib.lineTo(nibEnd, bodyHalf);
    nib.closeSubpath();

    const QRectF bodyRect(nibEnd, -bodyHalf, bodyEnd - nibEnd, bodyHalf * 2.0);

    painter.setPen(snapCoveCursorOutlinePen());
    painter.setBrush(QColor(255, 202, 61));
    painter.drawRoundedRect(bodyRect, 1.5, 1.5);

    painter.save();
    painter.setClipRect(bodyRect);
    painter.setPen(Qt::NoPen);
    painter.setBrush(QColor(240, 174, 30));
    painter.drawRect(QRectF(nibEnd, 1.4, bodyEnd - nibEnd, bodyHalf - 1.4));
    painter.setBrush(QColor(214, 140, 16));
    painter.drawRect(QRectF(nibEnd, -bodyHalf, 1.8, bodyHalf * 2.0));
    painter.restore();

    painter.setPen(snapCoveCursorOutlinePen());
    painter.setBrush(QColor(229, 160, 58));
    painter.drawPath(nib);

    QPen edge(QColor(122, 72, 10, 210), 1.4);
    edge.setCapStyle(Qt::RoundCap);
    painter.setPen(edge);
    painter.drawLine(QPointF(0.5, nibHalf - 0.5), QPointF(3.0, -nibHalf + 0.5));
    painter.end();
    return pixmap;
}

QCursor snapCoveCursorForTool(const QString& toolId, qreal dpr)
{
    if (toolId.isEmpty())
    {
        return QCursor(Qt::ArrowCursor);
    }
    if (toolId.endsWith(QStringLiteral("text")))
    {
        return QCursor(Qt::IBeamCursor);
    }
    const qreal scale = snapCoveCursorScale(dpr);
    if (toolId.endsWith(QStringLiteral("pen")))
    {
        return QCursor(snapCovePenCursorPixmap(scale), qRound(snapCovePenTipX * scale),
                       qRound(snapCovePenTipY * scale));
    }
    if (toolId.endsWith(QStringLiteral("highlight")) || toolId.endsWith(QStringLiteral("marker")))
    {
        return QCursor(snapCoveMarkerCursorPixmap(scale), qRound(snapCoveMarkerTipX * scale),
                       qRound(snapCoveMarkerTipY * scale));
    }
    return QCursor(Qt::CrossCursor);
}

class SnapCoveInlineTextEditor final : public QGraphicsTextItem
{
  public:
    using FinishHandler = std::function<void(bool)>;

    explicit SnapCoveInlineTextEditor(FinishHandler handler) : snapCoveHandler_(std::move(handler))
    {
    }

    void finishNow(bool commit)
    {
        if (snapCoveFinished_)
        {
            return;
        }
        snapCoveFinished_ = true;
        FinishHandler handler = std::move(snapCoveHandler_);
        snapCoveHandler_ = nullptr;
        if (handler)
        {
            handler(commit);
        }
    }

  protected:
    void keyPressEvent(QKeyEvent* event) override
    {
        if (event->key() == Qt::Key_Escape)
        {
            finishNow(false);
            event->accept();
            return;
        }
        if ((event->key() == Qt::Key_Return || event->key() == Qt::Key_Enter) &&
            !event->modifiers().testFlag(Qt::ShiftModifier))
        {
            if (!QGuiApplication::inputMethod()->isVisible())
            {
                finishNow(true);
                event->accept();
                return;
            }
        }
        QGraphicsTextItem::keyPressEvent(event);
    }

    void focusOutEvent(QFocusEvent* event) override
    {
        QGraphicsTextItem::focusOutEvent(event);
        finishNow(true);
    }

  private:
    FinishHandler snapCoveHandler_;
    bool snapCoveFinished_ = false;
};

}

SnapCoveAnnotationView::SnapCoveAnnotationView(SnapCoveAnnotationScene* scene,
                                               QUndoStack* undoStack, QWidget* parent)
    : QGraphicsView(scene, parent), snapCoveScene_(scene), snapCoveUndoStack_(undoStack)
{
    setRenderHint(QPainter::Antialiasing, true);
    setRenderHint(QPainter::TextAntialiasing, true);
    setRenderHint(QPainter::SmoothPixmapTransform, true);
    setDragMode(QGraphicsView::NoDrag);
    setTransformationAnchor(QGraphicsView::NoAnchor);
    setResizeAnchor(QGraphicsView::NoAnchor);
    setViewportUpdateMode(QGraphicsView::SmartViewportUpdate);
    setFocusPolicy(Qt::StrongFocus);
    setMouseTracking(true);
    setAttribute(Qt::WA_InputMethodEnabled, true);
    if (viewport())
    {
        viewport()->setAttribute(Qt::WA_InputMethodEnabled, true);
    }
    snapCoveApplyCursor(Qt::ArrowCursor);
    setAlignment(Qt::AlignCenter);
    setFrameShape(QFrame::NoFrame);

    if (snapCoveScene_)
    {
        connect(snapCoveScene_, &QGraphicsScene::selectionChanged, this,
                [this]
                {
                    snapCoveUpdateSelectionOverlay();
                    snapCoveEmitSelectionStyle();
                });
    }
    if (snapCoveUndoStack_)
    {
        snapCoveUndoStack_->setUndoLimit(200);
    }
}

SnapCoveAnnotationView::~SnapCoveAnnotationView()
{
    snapCoveFinishTextEditing(false);
}

void SnapCoveAnnotationView::setToolRegistry(SnapCoveAnnotationRegistryInterface* registry)
{
    snapCoveRegistry_ = registry;
}

bool SnapCoveAnnotationView::selectTool(const QString& toolId)
{
    snapCoveFinishTextEditing(true);
    if (toolId == snapCoveToolId_)
    {
        return true;
    }
    if (snapCoveIsMultiPointPending())
    {
        snapCoveFinishMultiPoint(true);
    }
    else if (snapCoveDragMode_ == DragMode::Creating || snapCoveDragMode_ == DragMode::Freehand)
    {
        snapCoveFinishCreation(false);
    }
    else if (snapCoveDragMode_ == DragMode::CustomHandle)
    {
        if (snapCoveCustomHandleItem_ && !snapCoveCustomHandleBefore_.isEmpty())
        {
            snapCoveCustomHandleItem_->fromJson(snapCoveCustomHandleBefore_);
        }
        snapCoveCustomHandleItem_ = nullptr;
        snapCoveCustomHandleBefore_ = {};
        snapCoveDragMode_ = DragMode::None;
    }

    std::unique_ptr<SnapCoveAnnotationToolInterface> tool;
    if (!toolId.isEmpty())
    {
        if (!snapCoveRegistry_)
        {
            return false;
        }
        tool = snapCoveRegistry_->createTool(toolId);
        if (!tool)
        {
            return false;
        }
    }

    snapCoveTool_ = std::move(tool);
    snapCoveToolId_ = toolId;
    if (snapCoveScene_)
    {
        snapCoveScene_->clearSelection();
    }
    applyToolCursor();
    setFocus(Qt::OtherFocusReason);
    snapCoveEmitSelectionStyle();
    return true;
}

QString SnapCoveAnnotationView::toolId() const
{
    return snapCoveToolId_;
}

QCursor SnapCoveAnnotationView::toolCursor() const
{
    const qreal dpr = devicePixelRatioF();
    const QString key =
        snapCoveToolId_ + QLatin1Char('|') + QString::number(snapCoveCursorScale(dpr), 'f', 3);
    if (snapCoveCursorCacheKey_ != key)
    {
        snapCoveCursorCacheKey_ = key;
        snapCoveCachedToolCursor_ = snapCoveCursorForTool(snapCoveToolId_, dpr);
    }
    return snapCoveCachedToolCursor_;
}

void SnapCoveAnnotationView::applyToolCursor()
{
    snapCoveApplyCursor(toolCursor());
}

void SnapCoveAnnotationView::snapCoveApplyCursor(const QCursor& cursor)
{
    setCursor(cursor);
    if (viewport())
    {
        viewport()->setCursor(cursor);
    }
}

void SnapCoveAnnotationView::snapCoveApplyCursor(Qt::CursorShape shape)
{
    snapCoveApplyCursor(QCursor(shape));
}

QCursor SnapCoveAnnotationView::snapCoveCursorForHandle(int handle) const
{
    if (const SnapCoveAnnotationItem* item = snapCoveSingleSelectedItem())
    {
        if (item->hasVertexHandles())
        {
            return QCursor(Qt::CrossCursor);
        }
    }
    switch (handle)
    {
    case HandleTopLeft:
    case HandleBottomRight:
        return QCursor(Qt::SizeFDiagCursor);
    case HandleTopRight:
    case HandleBottomLeft:
        return QCursor(Qt::SizeBDiagCursor);
    case HandleTop:
    case HandleBottom:
        return QCursor(Qt::SizeVerCursor);
    case HandleLeft:
    case HandleRight:
        return QCursor(Qt::SizeHorCursor);
    default:
        return QCursor(Qt::ArrowCursor);
    }
}

void SnapCoveAnnotationView::snapCoveUpdateHoverCursor(const QPointF& scenePoint)
{
    switch (snapCoveDragMode_)
    {
    case DragMode::Moving:
        snapCoveApplyCursor(Qt::SizeAllCursor);
        return;
    case DragMode::Resizing:
        snapCoveApplyCursor(snapCoveCursorForHandle(snapCoveResizeHandle_));
        return;
    case DragMode::CustomHandle:
        snapCoveApplyCursor(Qt::CrossCursor);
        return;
    case DragMode::Creating:
    case DragMode::Freehand:
    case DragMode::MultiPoint:
    case DragMode::Erasing:
        applyToolCursor();
        return;
    case DragMode::Panning:
        return;
    case DragMode::None:
        break;
    }

    const int handle = snapCoveHandleAt(scenePoint);
    if (handle != HandleNone)
    {
        snapCoveApplyCursor(snapCoveCursorForHandle(handle));
        return;
    }
    if (SnapCoveAnnotationItem* item = snapCoveItemAt(scenePoint))
    {
        if (snapCoveToolId_.endsWith(QStringLiteral("text")) && item->supportsTextEditing())
        {
            snapCoveApplyCursor(Qt::IBeamCursor);
        }
        else
        {
            snapCoveApplyCursor(Qt::SizeAllCursor);
        }
        return;
    }
    applyToolCursor();
}

void SnapCoveAnnotationView::setStyle(const SnapCoveAnnotationStyle& style)
{
    snapCoveStyle_ = style;
}

const SnapCoveAnnotationStyle& SnapCoveAnnotationView::style() const
{
    return snapCoveStyle_;
}

void SnapCoveAnnotationView::applyStyleToSelection(const SnapCoveAnnotationStyle& style)
{
    snapCoveStyle_ = style;
    const QVector<SnapCoveAnnotationItem*> items = selectedAnnotationItems();
    if (items.isEmpty())
    {
        return;
    }

    QVector<SnapCoveStyleCommand::Entry> entries;
    entries.reserve(items.size());
    for (SnapCoveAnnotationItem* item : items)
    {
        SnapCoveStyleCommand::Entry entry;
        entry.item = item;
        entry.oldStyle = item->style();
        entry.oldRect = item->geometryRect();
        item->setStyle(style);
        entry.newStyle = item->style();
        entry.newRect = item->geometryRect();
        if (entry.oldStyle.toJson() != entry.newStyle.toJson() || entry.oldRect != entry.newRect)
        {
            entries.append(entry);
        }
    }
    if (entries.isEmpty())
    {
        return;
    }
    snapCoveUndoStack_->push(new SnapCoveStyleCommand(entries, QStringLiteral("修改标注样式")));
    snapCoveUpdateSelectionOverlay();
}

void SnapCoveAnnotationView::setConstrainToCanvas(bool constrain)
{
    snapCoveConstrain_ = constrain;
}

bool SnapCoveAnnotationView::constrainToCanvas() const
{
    return snapCoveConstrain_;
}

void SnapCoveAnnotationView::setFitOnResizeEnabled(bool enabled)
{
    snapCoveFitPending_ = enabled;
}

void SnapCoveAnnotationView::fitToWindow()
{
    if (!snapCoveScene_ || snapCoveScene_->sceneRect().isEmpty())
    {
        return;
    }
    const QRectF target = snapCoveScene_->sceneRect();
    const QSize viewportSize = viewport()->size();
    if (viewportSize.isEmpty() || target.isEmpty())
    {
        return;
    }
    const qreal fitScale = std::min(
        {viewportSize.width() / target.width(), viewportSize.height() / target.height(), 1.0});
    resetTransform();
    scale(fitScale, fitScale);
    snapCoveZoom_ = fitScale;
    emit zoomChanged(snapCoveZoom_);
}

void SnapCoveAnnotationView::actualSize()
{
    resetTransform();
    snapCoveZoom_ = 1.0;
    emit zoomChanged(snapCoveZoom_);
}

qreal SnapCoveAnnotationView::zoom() const
{
    return snapCoveZoom_;
}

void SnapCoveAnnotationView::setWheelZoomEnabled(bool enabled)
{
    snapCoveWheelZoom_ = enabled;
}

bool SnapCoveAnnotationView::wheelZoomEnabled() const
{
    return snapCoveWheelZoom_;
}

void SnapCoveAnnotationView::setFixedZoom(qreal zoom)
{
    const qreal clamped = std::clamp(zoom, 0.01, 16.0);
    resetTransform();
    scale(clamped, clamped);
    snapCoveZoom_ = clamped;
    emit zoomChanged(snapCoveZoom_);
}

bool SnapCoveAnnotationView::hasInteractiveItemAt(const QPoint& viewportPos) const
{
    if (!snapCoveScene_)
    {
        return false;
    }
    const QPointF scenePoint = mapToScene(viewportPos);
    if (snapCoveItemAt(scenePoint))
    {
        return true;
    }
    const QVector<SnapCoveAnnotationItem*> selected = selectedAnnotationItems();
    if (selected.size() == 1)
    {
        const qreal tolerance = 10.0 / std::max<qreal>(0.05, snapCoveZoom_);
        const QVector<QPointF> handles = snapCoveHandlePoints(selected.first()->geometryRect());
        for (const QPointF& handle : handles)
        {
            if (QLineF(handle, scenePoint).length() <= tolerance)
            {
                return true;
            }
        }
    }
    return false;
}

bool SnapCoveAnnotationView::isEditingText() const
{
    return snapCoveTextEditor_ != nullptr;
}

QPointF SnapCoveAnnotationView::snapCoveClampPoint(const QPointF& point) const
{
    if (!snapCoveConstrain_ || !snapCoveScene_)
    {
        return point;
    }
    const QRectF bounds = snapCoveScene_->sceneRect();
    if (bounds.isEmpty())
    {
        return point;
    }
    return QPointF(std::clamp(point.x(), bounds.left(), bounds.right()),
                   std::clamp(point.y(), bounds.top(), bounds.bottom()));
}

QRectF SnapCoveAnnotationView::snapCoveClampMovedRect(const QRectF& rect,
                                                      const QRectF& bounds) const
{
    if (!snapCoveConstrain_ || bounds.isEmpty())
    {
        return rect;
    }
    QRectF result = rect;
    if (result.width() >= bounds.width())
    {
        result.moveLeft(bounds.left());
    }
    else
    {
        if (result.left() < bounds.left())
        {
            result.moveLeft(bounds.left());
        }
        if (result.right() > bounds.right())
        {
            result.moveRight(bounds.right());
        }
    }
    if (result.height() >= bounds.height())
    {
        result.moveTop(bounds.top());
    }
    else
    {
        if (result.top() < bounds.top())
        {
            result.moveTop(bounds.top());
        }
        if (result.bottom() > bounds.bottom())
        {
            result.moveBottom(bounds.bottom());
        }
    }
    return result;
}

SnapCoveAnnotationItem* SnapCoveAnnotationView::snapCoveItemAt(const QPointF& scenePoint) const
{
    if (!snapCoveScene_)
    {
        return nullptr;
    }
    const QVector<SnapCoveAnnotationItem*> items = snapCoveScene_->annotationItems();
    const qreal tolerance = snapCoveHitTolerance / std::max<qreal>(0.05, snapCoveZoom_);
    for (int index = items.size() - 1; index >= 0; --index)
    {
        SnapCoveAnnotationItem* item = items.at(index);
        if (item && item->hitTest(scenePoint, tolerance))
        {
            return item;
        }
    }
    return nullptr;
}

QVector<QPointF> SnapCoveAnnotationView::snapCoveHandlePoints(const QRectF& rect) const
{
    const SnapCoveAnnotationItem* item = snapCoveSingleSelectedItem();
    if (item && item->hasVertexHandles())
    {
        const QVector<QPointF> handles = item->vertexHandles();
        if (!handles.isEmpty())
        {
            return handles;
        }
    }
    const QRectF r = rect.normalized();
    const QPointF center = r.center();
    return {r.topLeft(),     QPointF(center.x(), r.top()),
            r.topRight(),    QPointF(r.right(), center.y()),
            r.bottomRight(), QPointF(center.x(), r.bottom()),
            r.bottomLeft(),  QPointF(r.left(), center.y())};
}

QRectF SnapCoveAnnotationView::snapCoveForegroundSceneBounds() const
{
    QRectF bounds;
    const QVector<SnapCoveAnnotationItem*> selected = selectedAnnotationItems();
    for (SnapCoveAnnotationItem* item : selected)
    {
        const QRectF r = item->geometryRect().normalized();
        const qreal pad = snapCoveHandleSize / std::max<qreal>(0.05, snapCoveZoom_);
        bounds = bounds.isNull() ? r.adjusted(-pad, -pad, pad, pad)
                                 : bounds.united(r.adjusted(-pad, -pad, pad, pad));
    }
    if (snapCoveTool_ && !snapCoveToolId_.isEmpty() &&
        snapCoveTool_->descriptor().interaction == SnapCoveAnnotationToolInteraction::Erase &&
        snapCoveCursorValid_)
    {
        const qreal radius = snapCoveEraseRadius / std::max<qreal>(0.05, snapCoveZoom_);
        const QRectF cursor(snapCoveCursorScene_.x() - radius, snapCoveCursorScene_.y() - radius,
                            radius * 2.0, radius * 2.0);
        bounds = bounds.isNull() ? cursor : bounds.united(cursor);
    }
    return bounds;
}

int SnapCoveAnnotationView::snapCoveHandleAt(const QPointF& scenePoint) const
{
    const SnapCoveAnnotationItem* item = snapCoveSingleSelectedItem();
    if (!item)
    {
        return HandleNone;
    }
    const qreal half = snapCoveHandleSize / std::max<qreal>(0.05, snapCoveZoom_) / 2.0;
    const qreal hitHalf = item->hasVertexHandles()
                              ? snapCoveHandleSize * 0.9 / std::max<qreal>(0.05, snapCoveZoom_)
                              : half;
    const QVector<QPointF> handles = snapCoveHandlePoints(item->geometryRect());
    for (int index = 0; index < handles.size(); ++index)
    {
        const QRectF area(handles.at(index).x() - hitHalf, handles.at(index).y() - hitHalf,
                          hitHalf * 2.0, hitHalf * 2.0);
        if (area.contains(scenePoint))
        {
            return index;
        }
    }
    return HandleNone;
}

QRectF SnapCoveAnnotationView::snapCoveResizedRect(const QRectF& rect, int handle,
                                                   const QPointF& scenePoint,
                                                   bool preserveAspect) const
{
    qreal left = rect.left();
    qreal top = rect.top();
    qreal right = rect.right();
    qreal bottom = rect.bottom();

    const bool touchesLeft =
        handle == HandleTopLeft || handle == HandleLeft || handle == HandleBottomLeft;
    const bool touchesRight =
        handle == HandleTopRight || handle == HandleRight || handle == HandleBottomRight;
    const bool touchesTop =
        handle == HandleTopLeft || handle == HandleTop || handle == HandleTopRight;
    const bool touchesBottom =
        handle == HandleBottomLeft || handle == HandleBottom || handle == HandleBottomRight;

    if (touchesLeft)
    {
        left = scenePoint.x();
    }
    if (touchesRight)
    {
        right = scenePoint.x();
    }
    if (touchesTop)
    {
        top = scenePoint.y();
    }
    if (touchesBottom)
    {
        bottom = scenePoint.y();
    }

    constexpr qreal minimum = 6.0;
    if (std::abs(right - left) < minimum)
    {
        if (touchesLeft)
        {
            left = right - minimum;
        }
        else
        {
            right = left + minimum;
        }
    }
    if (std::abs(bottom - top) < minimum)
    {
        if (touchesTop)
        {
            top = bottom - minimum;
        }
        else
        {
            bottom = top + minimum;
        }
    }

    QRectF result(QPointF(std::min(left, right), std::min(top, bottom)),
                  QPointF(std::max(left, right), std::max(top, bottom)));
    if (preserveAspect && rect.width() > 0.0 && rect.height() > 0.0)
    {
        const QRectF anchor = result;
        const qreal aspect = rect.width() / rect.height();
        qreal width = anchor.width();
        qreal height = anchor.height();
        if ((touchesLeft || touchesRight) && (touchesTop || touchesBottom))
        {
            if (width / height > aspect)
            {
                height = width / aspect;
            }
            else
            {
                width = height * aspect;
            }
        }
        else if (touchesLeft || touchesRight)
        {
            height = width / aspect;
        }
        else
        {
            width = height * aspect;
        }
        if (width < minimum || height < minimum)
        {
            const qreal scale = std::max(minimum / width, minimum / height);
            width *= scale;
            height *= scale;
        }
        qreal anchorLeft = anchor.left();
        qreal anchorRight = anchor.right();
        qreal anchorTop = anchor.top();
        qreal anchorBottom = anchor.bottom();
        if (touchesLeft)
        {
            anchorLeft = anchorRight - width;
        }
        else if (touchesRight)
        {
            anchorRight = anchorLeft + width;
        }
        else
        {
            anchorLeft = anchor.center().x() - width / 2.0;
            anchorRight = anchorLeft + width;
        }
        if (touchesTop)
        {
            anchorTop = anchorBottom - height;
        }
        else if (touchesBottom)
        {
            anchorBottom = anchorTop + height;
        }
        else
        {
            anchorTop = anchor.center().y() - height / 2.0;
            anchorBottom = anchorTop + height;
        }
        result =
            QRectF(QPointF(anchorLeft, anchorTop), QPointF(anchorRight, anchorBottom)).normalized();
    }
    if (snapCoveConstrain_ && snapCoveScene_)
    {
        const QRectF bounds = snapCoveScene_->sceneRect();
        result.setLeft(std::clamp(result.left(), bounds.left(), bounds.right()));
        result.setRight(std::clamp(result.right(), bounds.left(), bounds.right()));
        result.setTop(std::clamp(result.top(), bounds.top(), bounds.bottom()));
        result.setBottom(std::clamp(result.bottom(), bounds.top(), bounds.bottom()));
    }
    result.setLeft(qRound(result.left()));
    result.setRight(qRound(result.right()));
    result.setTop(qRound(result.top()));
    result.setBottom(qRound(result.bottom()));
    return result;
}

QPointF SnapCoveAnnotationView::snapCoveConstrainedDragPoint(const QPointF& start,
                                                             const QPointF& current) const
{
    const bool linear = snapCoveToolId_.endsWith(QStringLiteral(".line")) ||
                        snapCoveToolId_.endsWith(QStringLiteral(".arrow"));
    return linear ? snapCoveAngularPoint(start, current) : snapCoveSquarePoint(start, current);
}

QPointF SnapCoveAnnotationView::snapCoveConstrainedVertexPoint(SnapCoveAnnotationItem* item,
                                                               int index,
                                                               const QPointF& current) const
{
    if (!item || !item->hasVertexHandles())
    {
        return current;
    }
    const QVector<QPointF> handles = item->vertexHandles();
    if (index < 0 || index >= handles.size() || handles.size() < 2)
    {
        return current;
    }
    int anchor = index > 0 ? index - 1 : 1;
    if (anchor >= handles.size() || anchor == index)
    {
        anchor = 0;
    }
    return snapCoveAngularPoint(handles.at(anchor), current);
}

void SnapCoveAnnotationView::snapCoveTrackItem(SnapCoveAnnotationItem* item)
{
    if (!item)
    {
        return;
    }
    for (const QPointer<SnapCoveAnnotationItem>& tracked : snapCoveItems_)
    {
        if (tracked.data() == item)
        {
            return;
        }
    }
    snapCoveItems_.append(QPointer<SnapCoveAnnotationItem>(item));
}

void SnapCoveAnnotationView::snapCoveUntrackItem(SnapCoveAnnotationItem* item)
{
    for (int index = snapCoveItems_.size() - 1; index >= 0; --index)
    {
        if (snapCoveItems_.at(index).data() == item)
        {
            snapCoveItems_.removeAt(index);
        }
    }
}

void SnapCoveAnnotationView::adoptSceneItems()
{
    if (!snapCoveScene_)
    {
        return;
    }
    for (SnapCoveAnnotationItem* item : snapCoveScene_->annotationItems())
    {
        snapCoveTrackItem(item);
        const QJsonObject json = item->toJson();
        const QJsonValue number = json.value(QStringLiteral("number"));
        if (number.isDouble())
        {
            snapCoveNextSequence_ = std::max(snapCoveNextSequence_, number.toInt() + 1);
        }
    }
    snapCoveUpdateSelectionOverlay();
}

void SnapCoveAnnotationView::deleteTrackedItems()
{
    for (int index = snapCoveItems_.size() - 1; index >= 0; --index)
    {
        SnapCoveAnnotationItem* item = snapCoveItems_.at(index).data();
        if (!item)
        {
            continue;
        }
        if (item->scene())
        {
            item->scene()->removeItem(item);
        }
        delete item;
    }
    snapCoveItems_.clear();
    snapCovePendingItem_ = nullptr;
    snapCoveEditingItem_ = nullptr;
    snapCoveResizeItem_ = nullptr;
    snapCoveErasedItems_.clear();
}

QVector<SnapCoveAnnotationItem*> SnapCoveAnnotationView::selectedAnnotationItems() const
{
    QVector<SnapCoveAnnotationItem*> result;
    if (!snapCoveScene_)
    {
        return result;
    }
    for (QGraphicsItem* item : snapCoveScene_->selectedItems())
    {
        if (auto* annotation = dynamic_cast<SnapCoveAnnotationItem*>(item))
        {
            result.append(annotation);
        }
    }
    return result;
}

SnapCoveAnnotationItem* SnapCoveAnnotationView::snapCoveSingleSelectedItem() const
{
    const QVector<SnapCoveAnnotationItem*> items = selectedAnnotationItems();
    return items.size() == 1 ? items.first() : nullptr;
}

void SnapCoveAnnotationView::deleteSelection()
{
    snapCoveFinishTextEditing(true);
    const QVector<SnapCoveAnnotationItem*> items = selectedAnnotationItems();
    if (!items.isEmpty())
    {
        snapCovePushRemoveCommand(items);
    }
}

void SnapCoveAnnotationView::clearAnnotations()
{
    if (!snapCoveScene_)
    {
        return;
    }
    snapCoveFinishTextEditing(true);
    const QVector<SnapCoveAnnotationItem*> items = snapCoveScene_->annotationItems();
    if (items.isEmpty())
    {
        return;
    }
    snapCoveUndoStack_->push(
        new SnapCoveClearAnnotationsCommand(snapCoveScene_, items, QStringLiteral("清空标注")));
    snapCoveUpdateSelectionOverlay();
}

void SnapCoveAnnotationView::selectAll()
{
    if (!snapCoveScene_)
    {
        return;
    }
    for (SnapCoveAnnotationItem* item : snapCoveScene_->annotationItems())
    {
        item->setSelected(true);
    }
}

void SnapCoveAnnotationView::cancelTransientInteraction()
{
    snapCoveFinishTextEditing(false);

    if (snapCoveIsMultiPointPending())
    {
        snapCoveFinishMultiPoint(false);
    }
    else if (snapCoveDragMode_ == DragMode::Creating || snapCoveDragMode_ == DragMode::Freehand)
    {
        snapCoveFinishCreation(false);
    }
    else if (snapCoveDragMode_ == DragMode::Moving || snapCoveDragMode_ == DragMode::Resizing)
    {
        for (const SnapCoveGeometryCommand::Entry& entry : std::as_const(snapCoveGeometryEntries_))
        {
            if (entry.item)
            {
                entry.item->setGeometryRect(entry.oldRect);
                entry.item->setGeometryInteractive(false);
            }
        }
    }
    else if (snapCoveDragMode_ == DragMode::CustomHandle)
    {
        if (snapCoveCustomHandleItem_ && !snapCoveCustomHandleBefore_.isEmpty())
        {
            snapCoveCustomHandleItem_->fromJson(snapCoveCustomHandleBefore_);
        }
        if (snapCoveCustomHandleItem_)
        {
            snapCoveCustomHandleItem_->setGeometryInteractive(false);
        }
    }
    else if (snapCoveDragMode_ == DragMode::Erasing && snapCoveScene_)
    {
        for (SnapCoveAnnotationItem* item : std::as_const(snapCoveErasedItems_))
        {
            if (item)
            {
                snapCoveScene_->addAnnotationItem(item);
            }
        }
    }

    snapCovePendingItem_ = nullptr;
    snapCoveResizeItem_ = nullptr;
    snapCoveResizeHandle_ = HandleNone;
    snapCoveCustomHandleItem_ = nullptr;
    snapCoveCustomHandleBefore_ = {};
    snapCoveGeometryEntries_.clear();
    snapCoveErasedItems_.clear();
    snapCoveDragMode_ = DragMode::None;
    snapCoveCancelOnRelease_ = false;
    applyToolCursor();
    viewport()->update();
}

int SnapCoveAnnotationView::nextSequence() const
{
    return snapCoveNextSequence_;
}

void SnapCoveAnnotationView::setNextSequence(int sequence)
{
    snapCoveNextSequence_ = std::max(1, sequence);
}

void SnapCoveAnnotationView::snapCovePushAddCommand(SnapCoveAnnotationItem* item)
{
    if (!item || !snapCoveUndoStack_)
    {
        return;
    }
    snapCoveUndoStack_->push(
        new SnapCoveAddAnnotationItemsCommand(snapCoveScene_, {item}, QStringLiteral("添加标注")));
}

void SnapCoveAnnotationView::snapCovePushRemoveCommand(
    const QVector<SnapCoveAnnotationItem*>& items)
{
    if (items.isEmpty() || !snapCoveUndoStack_)
    {
        return;
    }
    snapCoveUndoStack_->push(new SnapCoveRemoveAnnotationItemsCommand(snapCoveScene_, items,
                                                                      QStringLiteral("删除标注")));
}

void SnapCoveAnnotationView::snapCoveBeginDragCreate(const QPointF& scenePoint)
{
    if (!snapCoveTool_ || !snapCoveScene_)
    {
        return;
    }
    std::unique_ptr<SnapCoveAnnotationItem> created = snapCoveTool_->createItem(snapCoveStyle_);
    if (!created)
    {
        return;
    }
    qreal topZ = 0.0;
    for (SnapCoveAnnotationItem* item : snapCoveScene_->annotationItems())
    {
        topZ = std::max(topZ, item->zValue());
    }
    created->setZValue(topZ + 1.0);
    created->setPreviewMode(true);
    SnapCoveAnnotationItem* item = created.release();
    snapCoveTrackItem(item);
    snapCoveScene_->addAnnotationItem(item);
    snapCoveTool_->updateItemGeometry(*item, snapCoveClampPoint(scenePoint),
                                      snapCoveClampPoint(scenePoint));
    snapCovePendingItem_ = item;
    snapCoveStartPoint_ = snapCoveClampPoint(scenePoint);
    snapCoveLastPoint_ = snapCoveStartPoint_;
    snapCoveDragMode_ = DragMode::Creating;
    snapCoveUpdateSelectionOverlay();
}

void SnapCoveAnnotationView::snapCoveBeginFreehand(const QPointF& scenePoint)
{
    if (!snapCoveTool_ || !snapCoveScene_)
    {
        return;
    }
    std::unique_ptr<SnapCoveAnnotationItem> created = snapCoveTool_->createItem(snapCoveStyle_);
    if (!created)
    {
        return;
    }
    qreal topZ = 0.0;
    for (SnapCoveAnnotationItem* item : snapCoveScene_->annotationItems())
    {
        topZ = std::max(topZ, item->zValue());
    }
    created->setZValue(topZ + 1.0);
    SnapCoveAnnotationItem* item = created.release();
    snapCoveTrackItem(item);
    snapCoveScene_->addAnnotationItem(item);
    snapCoveStartPoint_ = snapCoveClampPoint(scenePoint);
    snapCoveTool_->appendPoint(*item, snapCoveStartPoint_);
    snapCovePendingItem_ = item;
    snapCoveLastPoint_ = snapCoveStartPoint_;
    snapCoveDragMode_ = DragMode::Freehand;
}

bool SnapCoveAnnotationView::snapCoveIsMultiPointPending() const
{
    return snapCoveDragMode_ == DragMode::MultiPoint && snapCovePendingItem_;
}

void SnapCoveAnnotationView::snapCoveBeginMultiPoint(const QPointF& scenePoint, bool constrain)
{
    if (!snapCoveTool_ || !snapCoveScene_)
    {
        return;
    }
    const QPointF clamped = snapCoveClampPoint(
        constrain && snapCovePendingItem_ ? snapCoveAngularPoint(snapCoveLastPoint_, scenePoint)
                                          : scenePoint);
    if (snapCovePendingItem_)
    {
        snapCoveTool_->appendPoint(*snapCovePendingItem_, clamped);
        snapCoveLastPoint_ = clamped;
        snapCoveDragMode_ = DragMode::MultiPoint;
        return;
    }

    std::unique_ptr<SnapCoveAnnotationItem> created = snapCoveTool_->createItem(snapCoveStyle_);
    if (!created)
    {
        return;
    }
    qreal topZ = 0.0;
    for (SnapCoveAnnotationItem* item : snapCoveScene_->annotationItems())
    {
        topZ = std::max(topZ, item->zValue());
    }
    created->setZValue(topZ + 1.0);
    created->setPreviewMode(true);
    SnapCoveAnnotationItem* item = created.release();
    snapCoveTrackItem(item);
    snapCoveScene_->addAnnotationItem(item);
    snapCoveStartPoint_ = clamped;
    snapCoveTool_->appendPoint(*item, clamped);
    snapCovePendingItem_ = item;
    snapCoveLastPoint_ = clamped;
    snapCoveDragMode_ = DragMode::MultiPoint;
    snapCoveScene_->clearSelection();
    item->setSelected(true);
    snapCoveUpdateSelectionOverlay();
}

void SnapCoveAnnotationView::snapCoveFinishMultiPoint(bool commit)
{
    if (!snapCovePendingItem_)
    {
        return;
    }
    SnapCoveAnnotationItem* item = snapCovePendingItem_;
    snapCovePendingItem_ = nullptr;
    bool valid = true;
    const QJsonArray points = item->toJson().value(QStringLiteral("points")).toArray();
    valid = points.size() >= 2;
    if (!commit || !valid)
    {
        if (item->scene())
        {
            item->scene()->removeItem(item);
        }
        snapCoveUntrackItem(item);
        delete item;
    }
    else
    {
        item->setPreviewMode(false);
        snapCovePushAddCommand(item);
        snapCoveScene_->clearSelection();
        item->setSelected(true);
        snapCoveRaiseSelection();
    }
    snapCoveDragMode_ = DragMode::None;
    snapCoveUpdateSelectionOverlay();
    viewport()->update();
}

void SnapCoveAnnotationView::snapCoveBeginClickTool(const QPointF& scenePoint)
{
    snapCoveStartPoint_ = snapCoveClampPoint(scenePoint);
    snapCoveDragMode_ = DragMode::None;
}

void SnapCoveAnnotationView::snapCoveFinishClickTool()
{
    if (!snapCoveTool_ || !snapCoveScene_ || snapCoveTextEditor_)
    {

        return;
    }
    std::unique_ptr<SnapCoveAnnotationItem> created = snapCoveTool_->createItem(snapCoveStyle_);
    if (!created)
    {
        return;
    }

    qreal topZ = 0.0;
    for (SnapCoveAnnotationItem* item : snapCoveScene_->annotationItems())
    {
        topZ = std::max(topZ, item->zValue());
    }
    created->setZValue(topZ + 1.0);
    SnapCoveAnnotationItem* item = created.release();
    snapCoveTrackItem(item);
    snapCoveScene_->addAnnotationItem(item);

    if (item->supportsTextEditing())
    {
        item->setGeometryRect(QRectF(snapCoveStartPoint_, QSizeF(0.0, 0.0)));
        snapCoveBeginTextEditing(item, true);
        return;
    }

    const qreal side = snapCoveToolId_.endsWith(QStringLiteral("number"))
                           ? std::max<qreal>(8.0, item->style().strokeWidth)
                           : std::max<qreal>(24.0, snapCoveStyle_.fontSize * 2.0);
    item->setGeometryRect(
        QRectF(snapCoveStartPoint_ - QPointF(side / 2.0, side / 2.0), QSizeF(side, side)));
    snapCoveTool_->setItemSequence(*item, snapCoveNextSequence_);
    ++snapCoveNextSequence_;
    snapCovePushAddCommand(item);
    item->setSelected(true);
}

void SnapCoveAnnotationView::snapCoveBeginErase(const QPointF& scenePoint)
{
    snapCoveErasedItems_.clear();
    snapCoveEraseLast_ = scenePoint;
    snapCoveDragMode_ = DragMode::Erasing;
    snapCoveEraseAt(scenePoint);
}

void SnapCoveAnnotationView::snapCoveEraseAt(const QPointF& scenePoint)
{
    if (!snapCoveScene_)
    {
        return;
    }
    const qreal radius = snapCoveEraseRadius / std::max<qreal>(0.05, snapCoveZoom_);
    const QVector<SnapCoveAnnotationItem*> items = snapCoveScene_->annotationItems();
    for (SnapCoveAnnotationItem* item : items)
    {
        if (snapCoveErasedItems_.contains(item))
        {
            continue;
        }
        if (item->hitTest(scenePoint, radius))
        {
            snapCoveScene_->removeAnnotationItem(item);
            snapCoveErasedItems_.append(item);
        }
    }
    viewport()->update();
}

void SnapCoveAnnotationView::snapCoveEraseSegment(const QPointF& from, const QPointF& to)
{
    const qreal radius = snapCoveEraseRadius / std::max<qreal>(0.05, snapCoveZoom_);
    const QPointF delta = to - from;
    const qreal length = std::hypot(delta.x(), delta.y());
    const int steps = std::max(1, int(length / std::max<qreal>(1.0, radius / 2.0)));
    for (int step = 0; step <= steps; ++step)
    {
        snapCoveEraseAt(from + delta * (qreal(step) / steps));
    }
}

void SnapCoveAnnotationView::snapCoveBeginSelection(const QPointF& scenePoint,
                                                    Qt::KeyboardModifiers modifiers)
{
    if (snapCoveBeginResize(scenePoint))
    {
        return;
    }

    SnapCoveAnnotationItem* item = snapCoveItemAt(scenePoint);
    const bool control = modifiers.testFlag(Qt::ControlModifier);
    if (!item)
    {
        if (!control && snapCoveScene_)
        {
            snapCoveScene_->clearSelection();
        }
        return;
    }

    if (control)
    {
        item->setSelected(!item->isSelected());
        if (!item->isSelected())
        {
            return;
        }
    }
    else if (!item->isSelected())
    {
        snapCoveScene_->clearSelection();
        item->setSelected(true);
    }
    snapCoveRaiseSelection();
    snapCoveBeginMove(scenePoint);
}

void SnapCoveAnnotationView::snapCoveRaiseSelection()
{
    if (!snapCoveScene_)
    {
        return;
    }
    const QVector<SnapCoveAnnotationItem*> selected = selectedAnnotationItems();
    if (selected.isEmpty())
    {
        return;
    }
    qreal topZ = 0.0;
    for (SnapCoveAnnotationItem* item : snapCoveScene_->annotationItems())
    {
        topZ = std::max(topZ, item->zValue());
    }
    for (SnapCoveAnnotationItem* item : selected)
    {
        item->setZValue(++topZ);
    }
}

void SnapCoveAnnotationView::snapCoveBeginMove(const QPointF& scenePoint)
{
    snapCoveGeometryEntries_.clear();
    for (SnapCoveAnnotationItem* item : selectedAnnotationItems())
    {
        SnapCoveGeometryCommand::Entry entry;
        entry.item = item;
        entry.oldRect = item->geometryRect();
        entry.newRect = entry.oldRect;
        item->setGeometryInteractive(true);
        snapCoveGeometryEntries_.append(entry);
    }
    snapCovePressPoint_ = scenePoint;
    snapCoveDragMode_ = DragMode::Moving;
    snapCoveApplyCursor(Qt::SizeAllCursor);
}

bool SnapCoveAnnotationView::snapCoveBeginResize(const QPointF& scenePoint)
{
    const int handle = snapCoveHandleAt(scenePoint);
    if (handle == HandleNone)
    {
        return false;
    }
    SnapCoveAnnotationItem* item = snapCoveSingleSelectedItem();
    if (!item)
    {
        return false;
    }
    if (item->hasVertexHandles())
    {
        snapCoveCustomHandleItem_ = item;
        snapCoveCustomHandleBefore_ = item->toJson();
        item->setGeometryInteractive(true);
        snapCoveResizeHandle_ = handle;
        snapCoveDragMode_ = DragMode::CustomHandle;
        snapCoveApplyCursor(Qt::CrossCursor);
        return true;
    }
    snapCoveResizeItem_ = item;
    snapCoveResizeHandle_ = handle;
    snapCoveGeometryEntries_.clear();
    SnapCoveGeometryCommand::Entry entry;
    entry.item = item;
    entry.oldRect = item->geometryRect();
    entry.newRect = entry.oldRect;
    snapCoveGeometryEntries_.append(entry);
    snapCoveDragMode_ = DragMode::Resizing;
    snapCoveApplyCursor(snapCoveCursorForHandle(handle));
    return true;
}

void SnapCoveAnnotationView::snapCoveFinishCreation(bool commit)
{
    if (!snapCovePendingItem_)
    {
        return;
    }
    SnapCoveAnnotationItem* item = snapCovePendingItem_;
    snapCovePendingItem_ = nullptr;

    const QRectF rect = item->geometryRect();
    bool valid = rect.width() >= 1.0 && rect.height() >= 1.0;
    if (snapCoveDragMode_ == DragMode::Freehand)
    {
        const QJsonArray points = item->toJson().value(QStringLiteral("points")).toArray();
        valid = points.size() >= 2;
    }
    else if (snapCoveToolId_.endsWith(QStringLiteral(".line")) ||
             snapCoveToolId_.endsWith(QStringLiteral(".arrow")))
    {
        valid = std::hypot(rect.width(), rect.height()) >= 1.0;
    }
    else if (snapCoveToolId_.endsWith(QStringLiteral(".watermark")))
    {
        valid = rect.width() >= 2.0 && rect.height() >= 2.0;
    }
    else if (snapCoveToolId_.contains(QStringLiteral("mosaic"), Qt::CaseInsensitive) ||
             snapCoveToolId_.endsWith(QStringLiteral(".blur")) ||
             snapCoveToolId_.endsWith(QStringLiteral(".rectEraser")))
    {
        valid = rect.width() >= 3.0 && rect.height() >= 3.0;
    }
    else if (snapCoveToolId_.endsWith(QStringLiteral(".magnifier")))
    {
        valid = rect.width() >= 8.0 && rect.height() >= 8.0;
    }

    if (!commit || !valid)
    {
        if (item->scene())
        {
            item->scene()->removeItem(item);
        }
        snapCoveUntrackItem(item);
        delete item;
    }
    else
    {
        item->setPreviewMode(false);
        snapCovePushAddCommand(item);
        item->setSelected(true);
    }
    snapCoveDragMode_ = DragMode::None;
    snapCoveUpdateSelectionOverlay();
}

void SnapCoveAnnotationView::snapCoveBeginTextEditing(SnapCoveAnnotationItem* item, bool isNew)
{
    if (!item || !snapCoveScene_)
    {
        return;
    }
    if (snapCoveTextEditor_)
    {
        snapCoveFinishTextEditing(true);
    }

    snapCoveEditingItem_ = item;
    snapCoveEditingOriginalText_ = item->textContent();
    snapCoveEditingOriginalRect_ = item->geometryRect();
    snapCoveEditingIsNew_ = isNew;
    item->setEditing(true);

    auto* editor = new SnapCoveInlineTextEditor(
        [guard = QPointer<SnapCoveAnnotationView>(this)](bool commit)
        {
            if (guard)
            {
                guard->snapCoveFinishTextEditing(commit);
            }
        });
    const SnapCoveAnnotationStyle itemStyle = item->style();
    QFont font(itemStyle.fontFamily);
    font.setPixelSize(std::max(1, itemStyle.fontSize));
    font.setBold(itemStyle.bold);
    font.setItalic(itemStyle.italic);
    editor->setFont(font);
    editor->setDefaultTextColor(itemStyle.strokeColor);
    editor->document()->setDocumentMargin(0.0);
    editor->setPlainText(item->textContent());
    const qreal editWidth = isNew ? -1.0 : item->geometryRect().width();
    editor->setTextWidth(editWidth > 4.0 ? editWidth : -1.0);
    editor->setPos(item->geometryRect().topLeft());
    editor->setZValue(item->zValue() + 1000.0);
    editor->setTextInteractionFlags(Qt::TextEditorInteraction);
    editor->setFlag(QGraphicsItem::ItemIsFocusable, true);
    editor->setFlag(QGraphicsItem::ItemAcceptsInputMethod, true);
    snapCoveScene_->addItem(editor);
    QTextCursor cursor = editor->textCursor();
    cursor.movePosition(QTextCursor::End);
    editor->setTextCursor(cursor);
    editor->setFocus(Qt::OtherFocusReason);
    snapCoveScene_->setFocusItem(editor);
    snapCoveTextEditor_ = editor;
    setFocus(Qt::OtherFocusReason);

    emit editingStateChanged(true);
    viewport()->update();
}

void SnapCoveAnnotationView::snapCoveFinishTextEditing(bool commit)
{
    if (!snapCoveTextEditor_ || !snapCoveEditingItem_)
    {
        return;
    }
    auto* editor = static_cast<SnapCoveInlineTextEditor*>(snapCoveTextEditor_);
    SnapCoveAnnotationItem* item = snapCoveEditingItem_;
    const QString original = snapCoveEditingOriginalText_;
    const QRectF originalRect = snapCoveEditingOriginalRect_;
    const bool isNew = snapCoveEditingIsNew_;
    const QString text = editor->toPlainText();

    snapCoveTextEditor_ = nullptr;
    snapCoveEditingItem_ = nullptr;
    snapCoveEditingIsNew_ = false;
    item->setEditing(false);
    if (editor->scene())
    {
        editor->scene()->removeItem(editor);
    }
    editor->deleteLater();

    const QString finalText = commit ? text : original;
    if (finalText.isEmpty())
    {
        if (isNew)
        {
            if (item->scene())
            {
                item->scene()->removeItem(item);
            }
            snapCoveUntrackItem(item);
            delete item;
        }
        else
        {
            item->setTextContent(original);
            item->setGeometryRect(originalRect);
        }
    }
    else if (isNew)
    {
        item->setTextContent(finalText);
        snapCovePushAddCommand(item);
        item->setSelected(true);
    }
    else if (finalText != original)
    {
        item->setTextContent(finalText);
        const QRectF newRect = item->geometryRect();
        snapCoveUndoStack_->push(new SnapCoveTextCommand(item, original, finalText, originalRect,
                                                         newRect, QStringLiteral("编辑文字")));
    }

    emit editingStateChanged(false);
    snapCoveUpdateSelectionOverlay();
    setFocus(Qt::OtherFocusReason);
}

void SnapCoveAnnotationView::commitTextEditing()
{
    snapCoveFinishTextEditing(true);
}

void SnapCoveAnnotationView::cancelTextEditing()
{
    snapCoveFinishTextEditing(false);
}

void SnapCoveAnnotationView::setShotHistoryKeys(const QKeySequence& prev, const QKeySequence& next)
{
    snapCoveShotPrevKey_ = prev;
    snapCoveShotNextKey_ = next;
}

void SnapCoveAnnotationView::mousePressEvent(QMouseEvent* event)
{
    if (event->button() == Qt::MiddleButton ||
        (event->button() == Qt::LeftButton && snapCoveSpaceHeld_))
    {
        snapCoveDragMode_ = DragMode::Panning;
        snapCovePressViewPos_ = event->position().toPoint();
        snapCovePanStartScroll_ =
            QPoint(horizontalScrollBar()->value(), verticalScrollBar()->value());
        snapCoveApplyCursor(Qt::ClosedHandCursor);
        event->accept();
        return;
    }
    if (event->button() == Qt::RightButton)
    {
        const QPointF scenePoint = mapToScene(event->position().toPoint());
        if (snapCoveTextEditor_ && snapCoveTextEditor_->sceneBoundingRect()
                                       .adjusted(-6.0, -6.0, 6.0, 6.0)
                                       .contains(scenePoint))
        {
            QGraphicsView::mousePressEvent(event);
            return;
        }
        snapCoveCancelOnRelease_ = true;
        event->accept();
        return;
    }
    if (event->button() != Qt::LeftButton)
    {
        QGraphicsView::mousePressEvent(event);
        return;
    }

    const QPointF scenePoint = mapToScene(event->position().toPoint());
    if (snapCoveTextEditor_ && snapCoveTextEditor_->sceneBoundingRect()
                                   .adjusted(-6.0, -6.0, 6.0, 6.0)
                                   .contains(scenePoint))
    {
        QGraphicsView::mousePressEvent(event);
        return;
    }

    snapCoveFinishTextEditing(true);

    if (!snapCoveTool_)
    {
        snapCoveBeginSelection(scenePoint, event->modifiers());
        snapCovePressViewPos_ = event->position().toPoint();
        event->accept();
        return;
    }

    const SnapCoveAnnotationToolInteraction interaction = snapCoveTool_->descriptor().interaction;
    if (!event->modifiers().testFlag(Qt::AltModifier) && !snapCoveIsMultiPointPending() &&
        interaction != SnapCoveAnnotationToolInteraction::Erase)
    {
        if (SnapCoveAnnotationItem* hitItem = snapCoveItemAt(scenePoint))
        {
            if (interaction == SnapCoveAnnotationToolInteraction::Click &&
                hitItem->supportsTextEditing())
            {
                snapCoveScene_->clearSelection();
                hitItem->setSelected(true);
                snapCoveRaiseSelection();
                snapCoveBeginTextEditing(hitItem, false);
                event->accept();
                return;
            }
            snapCoveBeginSelection(scenePoint, event->modifiers());
            snapCovePressViewPos_ = event->position().toPoint();
            event->accept();
            return;
        }
    }
    snapCovePressViewPos_ = event->position().toPoint();
    switch (interaction)
    {
    case SnapCoveAnnotationToolInteraction::Drag:
        snapCoveBeginDragCreate(scenePoint);
        break;
    case SnapCoveAnnotationToolInteraction::Freehand:
        snapCoveBeginFreehand(scenePoint);
        break;
    case SnapCoveAnnotationToolInteraction::Click:
        snapCoveBeginClickTool(scenePoint);
        break;
    case SnapCoveAnnotationToolInteraction::MultiPoint:
        snapCoveBeginMultiPoint(scenePoint, event->modifiers().testFlag(Qt::ShiftModifier));
        break;
    case SnapCoveAnnotationToolInteraction::Erase:
        snapCoveBeginErase(scenePoint);
        break;
    }
    event->accept();
}

void SnapCoveAnnotationView::mouseMoveEvent(QMouseEvent* event)
{

    const QRectF beforeDragBounds = snapCoveForegroundSceneBounds();
    snapCoveCursorScene_ = mapToScene(event->position().toPoint());
    snapCoveCursorValid_ = true;

    if (snapCoveDragMode_ == DragMode::Panning)
    {
        const QPoint delta = event->position().toPoint() - snapCovePressViewPos_;
        horizontalScrollBar()->setValue(snapCovePanStartScroll_.x() - delta.x());
        verticalScrollBar()->setValue(snapCovePanStartScroll_.y() - delta.y());
        event->accept();
        return;
    }

    if (snapCoveTextEditor_ && snapCoveDragMode_ == DragMode::None)
    {
        QGraphicsView::mouseMoveEvent(event);
        return;
    }

    const QPointF scenePoint = mapToScene(event->position().toPoint());
    const QPointF clamped = snapCoveClampPoint(scenePoint);
    const bool shift = event->modifiers().testFlag(Qt::ShiftModifier);
    snapCoveUpdateHoverCursor(scenePoint);

    switch (snapCoveDragMode_)
    {
    case DragMode::Creating:
        if (snapCovePendingItem_ && snapCoveTool_)
        {
            const QPointF target = shift ? snapCoveClampPoint(snapCoveConstrainedDragPoint(
                                               snapCoveStartPoint_, scenePoint))
                                         : clamped;
            snapCoveTool_->updateItemGeometry(*snapCovePendingItem_, snapCoveStartPoint_, target);
        }
        break;
    case DragMode::Freehand:
        if (snapCovePendingItem_ && snapCoveTool_)
        {
            if (shift)
            {
                snapCoveTool_->updateItemGeometry(
                    *snapCovePendingItem_, snapCoveStartPoint_,
                    snapCoveClampPoint(snapCoveAngularPoint(snapCoveStartPoint_, scenePoint)));
            }
            else
            {
                snapCoveTool_->appendPoint(*snapCovePendingItem_, clamped);
            }
            snapCoveLastPoint_ = clamped;
        }
        break;
    case DragMode::Moving:
    {
        QPointF delta = scenePoint - snapCovePressPoint_;
        if (shift)
        {
            if (std::abs(delta.x()) >= std::abs(delta.y()))
            {
                delta.setY(0.0);
            }
            else
            {
                delta.setX(0.0);
            }
        }
        const QRectF bounds = snapCoveScene_ ? snapCoveScene_->sceneRect() : QRectF();
        for (SnapCoveGeometryCommand::Entry& entry : snapCoveGeometryEntries_)
        {
            if (entry.item)
            {
                QRectF moved = snapCoveClampMovedRect(entry.oldRect.translated(delta), bounds);
                moved.moveTopLeft(QPointF(qRound(moved.left()), qRound(moved.top())));
                entry.newRect = moved;
                entry.item->setGeometryRect(entry.newRect);
            }
        }
        break;
    }
    case DragMode::Resizing:
        if (snapCoveResizeItem_ && !snapCoveGeometryEntries_.isEmpty())
        {
            SnapCoveGeometryCommand::Entry& entry = snapCoveGeometryEntries_.first();
            entry.newRect =
                snapCoveResizedRect(entry.oldRect, snapCoveResizeHandle_, scenePoint, shift);
            snapCoveResizeItem_->setGeometryRect(entry.newRect);
        }
        break;
    case DragMode::CustomHandle:
        if (snapCoveCustomHandleItem_)
        {
            const QPointF target =
                shift ? snapCoveClampPoint(snapCoveConstrainedVertexPoint(
                            snapCoveCustomHandleItem_, snapCoveResizeHandle_, scenePoint))
                      : clamped;
            snapCoveCustomHandleItem_->moveVertexHandle(snapCoveResizeHandle_, target);
        }
        break;
    case DragMode::MultiPoint:
        if (snapCovePendingItem_ && snapCoveTool_)
        {
            const QPointF target =
                shift ? snapCoveClampPoint(snapCoveAngularPoint(snapCoveLastPoint_, scenePoint))
                      : clamped;
            snapCoveTool_->setPreviewPoint(*snapCovePendingItem_, target);
        }
        break;
    case DragMode::Erasing:
        snapCoveEraseSegment(snapCoveEraseLast_, scenePoint);
        snapCoveEraseLast_ = scenePoint;
        break;
    case DragMode::None:
    case DragMode::Panning:
        break;
    }

    if (snapCoveDragMode_ != DragMode::MultiPoint)
    {
        snapCoveLastPoint_ = scenePoint;
    }
    if (snapCoveTool_ && !snapCoveToolId_.isEmpty())
    {
        const auto interaction = snapCoveTool_->descriptor().interaction;
        if (interaction != SnapCoveAnnotationToolInteraction::Erase &&
            snapCoveDragMode_ == DragMode::None)
        {
            QGraphicsView::mouseMoveEvent(event);
        }
    }
    else if (snapCoveDragMode_ == DragMode::None)
    {
        QGraphicsView::mouseMoveEvent(event);
    }
    QRectF dirty = snapCoveForegroundSceneBounds();
    const bool eraseCursor =
        snapCoveTool_ && !snapCoveToolId_.isEmpty() &&
        snapCoveTool_->descriptor().interaction == SnapCoveAnnotationToolInteraction::Erase;
    if (eraseCursor || snapCoveDragMode_ == DragMode::Moving ||
        snapCoveDragMode_ == DragMode::Resizing || snapCoveDragMode_ == DragMode::CustomHandle)
    {
        if (beforeDragBounds.isValid())
        {
            dirty = dirty.united(beforeDragBounds);
        }
    }
    if (dirty.isValid())
    {
        const QPolygonF poly = mapFromScene(dirty);
        QRect viewportRect = poly.boundingRect().toAlignedRect().adjusted(-2, -2, 2, 2);
        viewportRect = viewportRect.intersected(viewport()->rect());
        if (!viewportRect.isEmpty())
        {
            viewport()->update(viewportRect);
        }
    }
}

void SnapCoveAnnotationView::mouseReleaseEvent(QMouseEvent* event)
{
    if (snapCoveDragMode_ == DragMode::Panning)
    {
        snapCoveDragMode_ = DragMode::None;
        if (snapCoveSpaceHeld_)
        {
            snapCoveApplyCursor(Qt::OpenHandCursor);
        }
        else
        {
            applyToolCursor();
        }
        event->accept();
        return;
    }
    if (event->button() == Qt::RightButton)
    {
        if (snapCoveIsMultiPointPending())
        {
            snapCoveFinishMultiPoint(true);
            event->accept();
            return;
        }
        event->accept();
        if (snapCoveCancelOnRelease_)
        {
            snapCoveCancelOnRelease_ = false;
            emit cancelRequested();
        }
        return;
    }
    if (event->button() != Qt::LeftButton)
    {
        QGraphicsView::mouseReleaseEvent(event);
        return;
    }

    const QPointF scenePoint = mapToScene(event->position().toPoint());
    const bool shift = event->modifiers().testFlag(Qt::ShiftModifier);
    switch (snapCoveDragMode_)
    {
    case DragMode::Creating:
        if (snapCovePendingItem_ && snapCoveTool_ && shift)
        {
            snapCoveTool_->updateItemGeometry(
                *snapCovePendingItem_, snapCoveStartPoint_,
                snapCoveClampPoint(snapCoveConstrainedDragPoint(snapCoveStartPoint_, scenePoint)));
        }
        snapCoveFinishCreation(true);
        break;
    case DragMode::Freehand:
        if (snapCovePendingItem_ && snapCoveTool_ && shift)
        {
            snapCoveTool_->updateItemGeometry(
                *snapCovePendingItem_, snapCoveStartPoint_,
                snapCoveClampPoint(snapCoveAngularPoint(snapCoveStartPoint_, scenePoint)));
        }
        snapCoveFinishCreation(true);
        break;
    case DragMode::Moving:
    case DragMode::Resizing:
    {
        const bool changed =
            std::any_of(snapCoveGeometryEntries_.cbegin(), snapCoveGeometryEntries_.cend(),
                        [](const SnapCoveGeometryCommand::Entry& entry)
                        { return entry.oldRect != entry.newRect; });
        if (changed)
        {
            snapCoveUndoStack_->push(new SnapCoveGeometryCommand(
                snapCoveScene_, snapCoveGeometryEntries_, QStringLiteral("移动/缩放标注")));
        }
        for (const SnapCoveGeometryCommand::Entry& entry : std::as_const(snapCoveGeometryEntries_))
        {
            if (entry.item)
            {
                entry.item->setGeometryInteractive(false);
            }
        }
        snapCoveGeometryEntries_.clear();
        snapCoveResizeItem_ = nullptr;
        snapCoveResizeHandle_ = HandleNone;
        snapCoveDragMode_ = DragMode::None;
        break;
    }
    case DragMode::Erasing:
        if (!snapCoveErasedItems_.isEmpty())
        {
            const QVector<SnapCoveAnnotationItem*> erased = snapCoveErasedItems_;
            snapCoveErasedItems_.clear();
            snapCovePushRemoveCommand(erased);
        }
        snapCoveDragMode_ = DragMode::None;
        break;
    case DragMode::CustomHandle:
    {
        if (snapCoveCustomHandleItem_)
        {
            snapCoveCustomHandleItem_->setGeometryInteractive(false);
        }
        if (snapCoveCustomHandleItem_)
        {
            const QJsonObject after = snapCoveCustomHandleItem_->toJson();
            if (after != snapCoveCustomHandleBefore_)
            {
                snapCoveUndoStack_->push(new SnapCoveItemSnapshotCommand(
                    {{snapCoveCustomHandleItem_, snapCoveCustomHandleBefore_, after}},
                    QStringLiteral("调整标注顶点")));
            }
        }
        snapCoveCustomHandleItem_ = nullptr;
        snapCoveCustomHandleBefore_ = {};
        snapCoveResizeHandle_ = HandleNone;
        snapCoveDragMode_ = DragMode::None;
        break;
    }
    case DragMode::MultiPoint:
        break;
    case DragMode::None:
        if (snapCoveTool_ &&
            snapCoveTool_->descriptor().interaction == SnapCoveAnnotationToolInteraction::Click)
        {
            snapCoveFinishClickTool();
        }
        break;
    case DragMode::Panning:
        break;
    }

    if (snapCoveDragMode_ != DragMode::MultiPoint)
    {
        snapCoveLastPoint_ = scenePoint;
    }
    if (!snapCoveTextEditor_)
    {
        if (snapCoveSpaceHeld_)
        {
            snapCoveApplyCursor(Qt::OpenHandCursor);
        }
        else
        {
            applyToolCursor();
        }
    }
    viewport()->update();
    event->accept();
}

void SnapCoveAnnotationView::mouseDoubleClickEvent(QMouseEvent* event)
{
    if (event->button() != Qt::LeftButton)
    {
        QGraphicsView::mouseDoubleClickEvent(event);
        return;
    }
    if (snapCoveTextEditor_)
    {
        QGraphicsView::mouseDoubleClickEvent(event);
        return;
    }

    if (snapCoveIsMultiPointPending())
    {
        snapCoveFinishMultiPoint(true);
        event->accept();
        return;
    }

    const QPointF scenePoint = mapToScene(event->position().toPoint());
    SnapCoveAnnotationItem* item = snapCoveItemAt(scenePoint);
    if (item && item->supportsTextEditing())
    {
        snapCoveScene_->clearSelection();
        item->setSelected(true);
        snapCoveRaiseSelection();
        snapCoveBeginTextEditing(item, false);
        event->accept();
        return;
    }
    if (item)
    {
        snapCoveScene_->clearSelection();
        item->setSelected(true);
        snapCoveRaiseSelection();
    }
    event->accept();
}

bool SnapCoveAnnotationView::snapCoveAdjustMagnifierZoom(SnapCoveAnnotationItem* item, int steps)
{
    if (!item || !item->supportsMagnifierZoom() || steps == 0)
    {
        return false;
    }
    const SnapCoveAnnotationStyle oldStyle = item->style();
    SnapCoveAnnotationStyle newStyle = oldStyle;
    newStyle.magnifierScale = std::clamp<qreal>(item->magnifierZoom() + steps * 0.1, 1.0, 8.0);
    if (qFuzzyCompare(newStyle.magnifierScale + 1.0, oldStyle.magnifierScale + 1.0))
    {
        return true;
    }
    item->setStyle(newStyle);
    if (snapCoveUndoStack_)
    {
        snapCoveUndoStack_->push(new SnapCoveStyleCommand(
            {{item, oldStyle, newStyle, item->geometryRect(), item->geometryRect()}},
            QStringLiteral("缩放放大镜")));
    }
    if (snapCoveToolId_.endsWith(QStringLiteral("magnifier")))
    {
        snapCoveStyle_ = newStyle;
        emit toolStyleAdjusted(newStyle);
    }
    if (item->isSelected())
    {
        emit selectionStyleChanged(newStyle, true);
    }
    viewport()->update();
    return true;
}

bool SnapCoveAnnotationView::snapCoveAdjustStyleForWheel(int steps)
{
    if (!snapCoveTool_ || snapCoveToolId_.isEmpty() || steps == 0)
    {
        return false;
    }
    SnapCoveAnnotationStyle style = snapCoveStyle_;
    const QString id = snapCoveToolId_;
    if (id.endsWith(QStringLiteral("text")) || id.endsWith(QStringLiteral("watermark")))
    {
        style.fontSize = std::clamp(style.fontSize + steps * 2, 5, 240);
    }
    else if (id.endsWith(QStringLiteral("magnifier")))
    {
        style.magnifierScale = std::clamp<qreal>(style.magnifierScale + steps * 0.1, 1.0, 8.0);
    }
    else if (id.endsWith(QStringLiteral("pathMosaic")) ||
             id.endsWith(QStringLiteral("brushBlur")) || id.endsWith(QStringLiteral("pixelEraser")))
    {
        style.strokeWidth = std::clamp<qreal>(style.strokeWidth + steps, 1.0, 160.0);
    }
    else if (id.contains(QStringLiteral("mosaic"), Qt::CaseInsensitive))
    {
        style.mosaicBlockSize = std::clamp(style.mosaicBlockSize + steps, 2, 160);
    }
    else if (id.endsWith(QStringLiteral("blur")))
    {
        style.blurRadius = std::clamp(style.blurRadius + steps, 1, 60);
    }
    else if (id.endsWith(QStringLiteral("eraser")))
    {
        return false;
    }
    else if (id.endsWith(QStringLiteral("rectEraser")))
    {
        return false;
    }
    else
    {
        style.strokeWidth = std::clamp<qreal>(style.strokeWidth + steps, 1.0, 80.0);
    }
    if (style.toJson() == snapCoveStyle_.toJson())
    {
        return false;
    }
    snapCoveStyle_ = style;
    if (!selectedAnnotationItems().isEmpty())
    {
        applyStyleToSelection(style);
    }
    emit toolStyleAdjusted(style);
    viewport()->update();
    return true;
}

void SnapCoveAnnotationView::wheelEvent(QWheelEvent* event)
{
    const int delta = event->angleDelta().y();
    if (delta == 0)
    {
        event->ignore();
        return;
    }
    int steps = delta / 120;
    if (steps == 0)
    {
        steps = delta > 0 ? 1 : -1;
    }

    if (event->modifiers().testFlag(Qt::ControlModifier))
    {
        if (!snapCoveWheelZoom_)
        {
            event->accept();
            return;
        }
        const qreal factor = std::pow(1.15, steps);
        const qreal current = transform().m11();
        const qreal target = std::clamp(current * factor, 0.05, 8.0);
        const qreal applied = target / current;
        if (std::abs(applied - 1.0) < 1e-6)
        {
            event->accept();
            return;
        }
        setTransformationAnchor(QGraphicsView::AnchorUnderMouse);
        scale(applied, applied);
        setTransformationAnchor(QGraphicsView::NoAnchor);
        snapCoveZoom_ = target;
        emit zoomChanged(snapCoveZoom_);
        event->accept();
        return;
    }

    const QPointF scenePoint = mapToScene(event->position().toPoint());
    SnapCoveAnnotationItem* magnifier = snapCoveItemAt(scenePoint);
    if (!magnifier)
    {
        magnifier = snapCoveSingleSelectedItem();
    }
    if (magnifier && magnifier->supportsMagnifierZoom() &&
        snapCoveAdjustMagnifierZoom(magnifier, steps))
    {
        event->accept();
        return;
    }
    if (snapCoveTool_ && !snapCoveToolId_.isEmpty() && snapCoveAdjustStyleForWheel(steps))
    {
        event->accept();
        return;
    }

    if (!snapCoveWheelZoom_)
    {
        event->accept();
        return;
    }
    const qreal factor = std::pow(1.15, steps);
    const qreal current = transform().m11();
    const qreal target = std::clamp(current * factor, 0.05, 8.0);
    const qreal applied = target / current;
    if (std::abs(applied - 1.0) < 1e-6)
    {
        event->accept();
        return;
    }
    setTransformationAnchor(QGraphicsView::AnchorUnderMouse);
    scale(applied, applied);
    setTransformationAnchor(QGraphicsView::NoAnchor);
    snapCoveZoom_ = target;
    emit zoomChanged(snapCoveZoom_);
    event->accept();
}

void SnapCoveAnnotationView::keyPressEvent(QKeyEvent* event)
{
    if (snapCoveTextEditor_)
    {
        QGraphicsView::keyPressEvent(event);
        return;
    }

    if (!event->isAutoRepeat() &&
        (!snapCoveShotPrevKey_.isEmpty() || !snapCoveShotNextKey_.isEmpty()))
    {
        const QKeySequence pressed(event->keyCombination());
        if (!snapCoveShotPrevKey_.isEmpty() && pressed == snapCoveShotPrevKey_)
        {
            emit shotHistoryNavigateRequested(-1);
            event->accept();
            return;
        }
        if (!snapCoveShotNextKey_.isEmpty() && pressed == snapCoveShotNextKey_)
        {
            emit shotHistoryNavigateRequested(1);
            event->accept();
            return;
        }
    }

    if (event->key() == Qt::Key_Space)
    {
        if (!event->isAutoRepeat())
        {
            snapCoveSpaceHeld_ = true;
            snapCoveApplyCursor(Qt::OpenHandCursor);
        }
        event->accept();
        return;
    }
    if (snapCoveIsMultiPointPending())
    {
        if (event->key() == Qt::Key_Return || event->key() == Qt::Key_Enter)
        {
            snapCoveFinishMultiPoint(true);
            event->accept();
            return;
        }
        if (event->key() == Qt::Key_Backspace || event->key() == Qt::Key_Delete)
        {
            event->accept();
            return;
        }
    }
    if (event->key() == Qt::Key_Escape)
    {
        if (snapCoveDragMode_ == DragMode::Creating || snapCoveDragMode_ == DragMode::Freehand)
        {
            snapCoveFinishCreation(false);
        }
        else if (snapCoveDragMode_ == DragMode::MultiPoint)
        {
            snapCoveFinishMultiPoint(false);
        }
        else if (snapCoveDragMode_ == DragMode::Moving || snapCoveDragMode_ == DragMode::Resizing)
        {
            for (const SnapCoveGeometryCommand::Entry& entry : snapCoveGeometryEntries_)
            {
                if (entry.item)
                {
                    entry.item->setGeometryRect(entry.oldRect);
                    entry.item->setGeometryInteractive(false);
                }
            }
            snapCoveGeometryEntries_.clear();
            snapCoveResizeItem_ = nullptr;
            snapCoveDragMode_ = DragMode::None;
        }
        else if (snapCoveDragMode_ == DragMode::CustomHandle)
        {
            if (snapCoveCustomHandleItem_ && !snapCoveCustomHandleBefore_.isEmpty())
            {
                snapCoveCustomHandleItem_->fromJson(snapCoveCustomHandleBefore_);
            }
            if (snapCoveCustomHandleItem_)
            {
                snapCoveCustomHandleItem_->setGeometryInteractive(false);
            }
            snapCoveCustomHandleItem_ = nullptr;
            snapCoveCustomHandleBefore_ = {};
            snapCoveResizeHandle_ = HandleNone;
            snapCoveDragMode_ = DragMode::None;
        }
        else if (!selectedAnnotationItems().isEmpty())
        {
            snapCoveScene_->clearSelection();
        }
        else
        {
            emit requestClose();
        }
        viewport()->update();
        event->accept();
        return;
    }
    if (event->key() == Qt::Key_Delete || event->key() == Qt::Key_Backspace)
    {
        if (snapCoveDragMode_ != DragMode::None)
        {
            event->accept();
            return;
        }
        deleteSelection();
        event->accept();
        return;
    }
    if (event->modifiers().testFlag(Qt::ControlModifier))
    {
        if (event->key() == Qt::Key_A)
        {
            selectAll();
            event->accept();
            return;
        }
        if (event->key() == Qt::Key_Z)
        {
            if (event->modifiers().testFlag(Qt::ShiftModifier))
            {
                snapCoveUndoStack_->redo();
            }
            else
            {
                snapCoveUndoStack_->undo();
            }
            event->accept();
            return;
        }
        if (event->key() == Qt::Key_Y)
        {
            snapCoveUndoStack_->redo();
            event->accept();
            return;
        }
    }
    if (event->key() == Qt::Key_Left || event->key() == Qt::Key_Right ||
        event->key() == Qt::Key_Up || event->key() == Qt::Key_Down)
    {
        const int step = event->modifiers().testFlag(Qt::ShiftModifier) ? 10 : 1;
        const int dx =
            event->key() == Qt::Key_Left ? -step : (event->key() == Qt::Key_Right ? step : 0);
        const int dy =
            event->key() == Qt::Key_Up ? -step : (event->key() == Qt::Key_Down ? step : 0);
        snapCoveMoveSelection(dx, dy, false);
        event->accept();
        return;
    }
    if (event->modifiers() == Qt::NoModifier && !event->text().isEmpty())
    {
        if (event->text().compare(QStringLiteral("V"), Qt::CaseInsensitive) == 0)
        {
            emit toolRequested(QString());
            event->accept();
            return;
        }
        if (snapCoveRegistry_)
        {
            const QString key = event->text();
            for (const SnapCoveAnnotationToolDescriptor& descriptor : snapCoveRegistry_->tools())
            {
                if (!descriptor.shortcut.isEmpty() &&
                    descriptor.shortcut.compare(key, Qt::CaseInsensitive) == 0)
                {
                    emit toolRequested(descriptor.id);
                    event->accept();
                    return;
                }
            }
        }
    }
    QGraphicsView::keyPressEvent(event);
}

void SnapCoveAnnotationView::keyReleaseEvent(QKeyEvent* event)
{
    if (event->key() == Qt::Key_Space && !event->isAutoRepeat())
    {
        snapCoveSpaceHeld_ = false;
        applyToolCursor();
        event->accept();
        return;
    }
    QGraphicsView::keyReleaseEvent(event);
}

void SnapCoveAnnotationView::snapCoveMoveSelection(int dx, int dy, bool fast)
{
    Q_UNUSED(fast)
    const QVector<SnapCoveAnnotationItem*> items = selectedAnnotationItems();
    if (items.isEmpty())
    {
        return;
    }
    const QRectF bounds = snapCoveScene_ ? snapCoveScene_->sceneRect() : QRectF();
    QVector<SnapCoveGeometryCommand::Entry> entries;
    for (SnapCoveAnnotationItem* item : items)
    {
        SnapCoveGeometryCommand::Entry entry;
        entry.item = item;
        entry.oldRect = item->geometryRect();
        entry.newRect = snapCoveClampMovedRect(entry.oldRect.translated(dx, dy), bounds);
        if (entry.oldRect != entry.newRect)
        {
            item->setGeometryRect(entry.newRect);
            entries.append(entry);
        }
    }
    if (!entries.isEmpty())
    {
        snapCoveUndoStack_->push(
            new SnapCoveGeometryCommand(snapCoveScene_, entries, QStringLiteral("移动标注")));
    }
    viewport()->update();
}

void SnapCoveAnnotationView::snapCoveEmitSelectionStyle()
{
    const QVector<SnapCoveAnnotationItem*> items = selectedAnnotationItems();
    if (items.isEmpty())
    {
        emit selectionStyleChanged(snapCoveStyle_, false);
        return;
    }
    SnapCoveAnnotationStyle common = items.first()->style();
    for (int index = 1; index < items.size(); ++index)
    {
        const SnapCoveAnnotationStyle& other = items.at(index)->style();
        if (other.toJson() != common.toJson())
        {
            emit selectionStyleChanged(SnapCoveAnnotationStyle(), true);
            return;
        }
    }
    emit selectionStyleChanged(common, true);
}

void SnapCoveAnnotationView::snapCoveUpdateSelectionOverlay()
{
    viewport()->update();
}

void SnapCoveAnnotationView::drawForeground(QPainter* painter, const QRectF& rect)
{
    QGraphicsView::drawForeground(painter, rect);
    if (!painter || !snapCoveScene_)
    {
        return;
    }

    const qreal handleSize = snapCoveHandleSize / std::max<qreal>(0.05, snapCoveZoom_);
    const QVector<SnapCoveAnnotationItem*> selected = selectedAnnotationItems();
    painter->save();
    for (SnapCoveAnnotationItem* item : selected)
    {
        if (item->hasVertexHandles())
        {
            continue;
        }
        QPen pen(snapCoveSelectionColor);
        pen.setStyle(Qt::DashLine);
        pen.setWidthF(0.0);
        painter->setPen(pen);
        painter->setBrush(Qt::NoBrush);
        painter->drawRect(item->geometryRect());
    }

    if (selected.size() == 1)
    {
        const bool vertexHandles = selected.first()->hasVertexHandles();
        const QVector<QPointF> handles = snapCoveHandlePoints(selected.first()->geometryRect());
        painter->setPen(QPen(snapCoveSelectionColor, vertexHandles ? 1.6 : 0.0));
        painter->setBrush(Qt::white);
        for (const QPointF& handle : handles)
        {
            if (vertexHandles)
            {
                const qreal radius = handleSize * 0.62;
                painter->drawEllipse(handle, radius, radius);
            }
            else
            {
                painter->drawRect(QRectF(handle.x() - handleSize / 2.0,
                                         handle.y() - handleSize / 2.0, handleSize, handleSize));
            }
        }
    }

    if (snapCoveTool_ && !snapCoveToolId_.isEmpty() &&
        snapCoveTool_->descriptor().interaction == SnapCoveAnnotationToolInteraction::Erase &&
        snapCoveCursorValid_)
    {
        const qreal radius = snapCoveEraseRadius / std::max<qreal>(0.05, snapCoveZoom_);
        painter->setPen(QPen(snapCoveSelectionColor, 0.0));
        painter->setBrush(QColor(59, 130, 246, 40));
        painter->drawEllipse(snapCoveCursorScene_, radius, radius);
    }
    painter->restore();
}

void SnapCoveAnnotationView::resizeEvent(QResizeEvent* event)
{
    QGraphicsView::resizeEvent(event);
    if (snapCoveFitPending_)
    {
        snapCoveFitPending_ = false;
        fitToWindow();
    }
}

}
