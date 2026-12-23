// @Author      ：幸运锦鲤
// @Time        : 2026-11-12
// @version     : C++
// @Update time : 2026-12-23
// @Description : 标注视图，处理交互与绘制

#pragma once

#include <snapcove/SnapCoveAnnotationCommands.h>
#include <snapcove/SnapCoveAnnotationTypes.h>

#include <QCursor>
#include <QGraphicsView>
#include <QKeySequence>
#include <QPointer>
#include <QVector>

#include <memory>

class QGraphicsTextItem;
class QUndoStack;

namespace snapcove
{

class SnapCoveAnnotationItem;
class SnapCoveAnnotationRegistryInterface;
class SnapCoveAnnotationScene;
class SnapCoveAnnotationToolInterface;

class SnapCoveAnnotationView final : public QGraphicsView
{
    Q_OBJECT

  public:
    SnapCoveAnnotationView(SnapCoveAnnotationScene* scene, QUndoStack* undoStack,
                           QWidget* parent = nullptr);
    ~SnapCoveAnnotationView() override;

    void setToolRegistry(SnapCoveAnnotationRegistryInterface* registry);
    bool selectTool(const QString& toolId);
    QString toolId() const;

    void setStyle(const SnapCoveAnnotationStyle& style);
    const SnapCoveAnnotationStyle& style() const;

    void applyStyleToSelection(const SnapCoveAnnotationStyle& style);

    void setConstrainToCanvas(bool constrain);
    bool constrainToCanvas() const;

    void fitToWindow();
    void actualSize();
    void setFitOnResizeEnabled(bool enabled);
    qreal zoom() const;
    void setWheelZoomEnabled(bool enabled);
    bool wheelZoomEnabled() const;
    void setFixedZoom(qreal zoom);
    bool hasInteractiveItemAt(const QPoint& viewportPos) const;

    QCursor toolCursor() const;
    void applyToolCursor();

    bool isEditingText() const;
    void commitTextEditing();
    void cancelTextEditing();

    void setShotHistoryKeys(const QKeySequence& prev, const QKeySequence& next);

    QVector<SnapCoveAnnotationItem*> selectedAnnotationItems() const;
    void deleteSelection();
    void clearAnnotations();
    void selectAll();
    void cancelTransientInteraction();

    void adoptSceneItems();
    void deleteTrackedItems();

    int nextSequence() const;
    void setNextSequence(int sequence);

  signals:
    void zoomChanged(qreal zoom);
    void selectionStyleChanged(const SnapCoveAnnotationStyle& style, bool hasSelection);
    void editingStateChanged(bool editing);
    void toolStyleAdjusted(const SnapCoveAnnotationStyle& style);
    void toolRequested(const QString& toolId);
    void requestClose();
    void cancelRequested();
    void statusMessage(const QString& message);
    void shotHistoryNavigateRequested(int delta);

  protected:
    bool snapCoveCancelOnRelease_ = false;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;
    void mouseDoubleClickEvent(QMouseEvent* event) override;
    void wheelEvent(QWheelEvent* event) override;
    void keyPressEvent(QKeyEvent* event) override;
    void keyReleaseEvent(QKeyEvent* event) override;
    void drawForeground(QPainter* painter, const QRectF& rect) override;
    void resizeEvent(QResizeEvent* event) override;

  private:
    enum class DragMode
    {
        None,
        Creating,
        Freehand,
        Moving,
        Resizing,
        CustomHandle,
        MultiPoint,
        Erasing,
        Panning
    };

    enum ResizeHandle
    {
        HandleNone = -1,
        HandleTopLeft = 0,
        HandleTop,
        HandleTopRight,
        HandleRight,
        HandleBottomRight,
        HandleBottom,
        HandleBottomLeft,
        HandleLeft
    };

    void snapCoveTrackItem(SnapCoveAnnotationItem* item);
    void snapCoveUntrackItem(SnapCoveAnnotationItem* item);
    SnapCoveAnnotationItem* snapCoveItemAt(const QPointF& scenePoint) const;
    int snapCoveHandleAt(const QPointF& scenePoint) const;
    QVector<QPointF> snapCoveHandlePoints(const QRectF& rect) const;
    QRectF snapCoveForegroundSceneBounds() const;
    QRectF snapCoveResizedRect(const QRectF& rect, int handle, const QPointF& scenePoint,
                               bool preserveAspect) const;
    QPointF snapCoveConstrainedDragPoint(const QPointF& start, const QPointF& current) const;
    QPointF snapCoveConstrainedVertexPoint(SnapCoveAnnotationItem* item, int index,
                                           const QPointF& current) const;
    QRectF snapCoveClampMovedRect(const QRectF& rect, const QRectF& bounds) const;
    QPointF snapCoveClampPoint(const QPointF& point) const;
    void snapCoveRaiseSelection();

    void snapCoveBeginDragCreate(const QPointF& scenePoint);
    void snapCoveBeginFreehand(const QPointF& scenePoint);
    void snapCoveBeginMultiPoint(const QPointF& scenePoint, bool constrain);
    void snapCoveFinishMultiPoint(bool commit);
    bool snapCoveIsMultiPointPending() const;
    void snapCoveBeginClickTool(const QPointF& scenePoint);
    void snapCoveFinishClickTool();
    void snapCoveBeginErase(const QPointF& scenePoint);
    void snapCoveEraseAt(const QPointF& scenePoint);
    void snapCoveEraseSegment(const QPointF& from, const QPointF& to);
    void snapCoveBeginSelection(const QPointF& scenePoint, Qt::KeyboardModifiers modifiers);
    void snapCoveBeginMove(const QPointF& scenePoint);
    bool snapCoveBeginResize(const QPointF& scenePoint);
    void snapCoveFinishCreation(bool commit);
    void snapCovePushAddCommand(SnapCoveAnnotationItem* item);
    void snapCovePushRemoveCommand(const QVector<SnapCoveAnnotationItem*>& items);
    void snapCoveUpdateSelectionOverlay();
    void snapCoveEmitSelectionStyle();

    void snapCoveApplyCursor(const QCursor& cursor);
    void snapCoveApplyCursor(Qt::CursorShape shape);
    QCursor snapCoveCursorForHandle(int handle) const;
    void snapCoveUpdateHoverCursor(const QPointF& scenePoint);

    void snapCoveBeginTextEditing(SnapCoveAnnotationItem* item, bool isNew);
    void snapCoveFinishTextEditing(bool commit);
    SnapCoveAnnotationItem* snapCoveSingleSelectedItem() const;
    void snapCoveMoveSelection(int dx, int dy, bool fast);
    bool snapCoveAdjustStyleForWheel(int steps);
    bool snapCoveAdjustMagnifierZoom(SnapCoveAnnotationItem* item, int steps);

    SnapCoveAnnotationScene* snapCoveScene_ = nullptr;
    QUndoStack* snapCoveUndoStack_ = nullptr;
    SnapCoveAnnotationRegistryInterface* snapCoveRegistry_ = nullptr;
    std::unique_ptr<SnapCoveAnnotationToolInterface> snapCoveTool_;
    QString snapCoveToolId_;
    mutable QString snapCoveCursorCacheKey_;
    mutable QCursor snapCoveCachedToolCursor_;
    SnapCoveAnnotationStyle snapCoveStyle_;
    bool snapCoveConstrain_ = true;

    QVector<QPointer<SnapCoveAnnotationItem>> snapCoveItems_;
    SnapCoveAnnotationItem* snapCovePendingItem_ = nullptr;

    DragMode snapCoveDragMode_ = DragMode::None;
    QPointF snapCoveStartPoint_;
    QPointF snapCoveLastPoint_;
    QPointF snapCovePressPoint_;
    QPoint snapCovePressViewPos_;
    QPoint snapCovePanStartScroll_;
    QVector<SnapCoveGeometryCommand::Entry> snapCoveGeometryEntries_;
    SnapCoveAnnotationItem* snapCoveResizeItem_ = nullptr;
    int snapCoveResizeHandle_ = HandleNone;
    QPointF snapCoveEraseLast_;
    SnapCoveAnnotationItem* snapCoveCustomHandleItem_ = nullptr;
    QJsonObject snapCoveCustomHandleBefore_;

    QVector<SnapCoveAnnotationItem*> snapCoveErasedItems_;

    QGraphicsTextItem* snapCoveTextEditor_ = nullptr;
    SnapCoveAnnotationItem* snapCoveEditingItem_ = nullptr;
    QString snapCoveEditingOriginalText_;
    QRectF snapCoveEditingOriginalRect_;
    bool snapCoveEditingIsNew_ = false;

    qreal snapCoveZoom_ = 1.0;
    bool snapCoveWheelZoom_ = true;
    QKeySequence snapCoveShotPrevKey_;
    QKeySequence snapCoveShotNextKey_;
    bool snapCoveSpaceHeld_ = false;
    bool snapCoveFitPending_ = true;
    int snapCoveNextSequence_ = 1;
    QPointF snapCoveCursorScene_;
    bool snapCoveCursorValid_ = false;
};

}
