// @Author      ：幸运锦鲤
// @Time        : 2026-11-12
// @version     : C++
// @Update time : 2026-12-23
// @Description : 选区交互控制实现

#include <snapcove/SnapCoveSelectionController.h>

#include <algorithm>

namespace snapcove
{

namespace
{

QRect snapCoveNormalized(const QPoint& first, const QPoint& second)
{
    QRect rect;
    rect.setCoords(std::min(first.x(), second.x()), std::min(first.y(), second.y()),
                   std::max(first.x(), second.x()), std::max(first.y(), second.y()));
    return rect;
}

QPoint snapCoveClampPoint(const QPoint& point, const QRect& bounds)
{
    if (bounds.isEmpty())
    {
        return point;
    }
    return QPoint(std::clamp(point.x(), bounds.left(), bounds.right()),
                  std::clamp(point.y(), bounds.top(), bounds.bottom()));
}

}

SnapCoveSelectionController::SnapCoveSelectionController(int minimumSize, int handleRadius)
    : snapCoveMinimumSize_(std::max(1, minimumSize)),
      snapCoveHandleRadius_(std::max(1, handleRadius))
{
}

void SnapCoveSelectionController::setBounds(const QRect& boundsPhysical)
{
    snapCoveBounds_ = boundsPhysical.normalized();
    if (!snapCoveSelection_.isEmpty())
    {
        snapCoveSelection_ = snapCoveClampToBounds(snapCoveSelection_);
    }
}

QRect SnapCoveSelectionController::bounds() const
{
    return snapCoveBounds_;
}

void SnapCoveSelectionController::setHandleRadius(int radiusPhysical)
{
    snapCoveHandleRadius_ = std::max(1, radiusPhysical);
}

int SnapCoveSelectionController::handleRadius() const
{
    return snapCoveHandleRadius_;
}

void SnapCoveSelectionController::setSelection(const QRect& selectionPhysical)
{
    snapCoveSelection_ = snapCoveClampToBounds(selectionPhysical.normalized());
    if (snapCoveSelection_.width() < snapCoveMinimumSize_ ||
        snapCoveSelection_.height() < snapCoveMinimumSize_)
    {
        snapCoveSelection_ = {};
    }
}

void SnapCoveSelectionController::clear()
{
    snapCoveSelection_ = {};
    snapCoveInteraction_ = Interaction::None;
    snapCoveHandle_ = Handle::None;
}

bool SnapCoveSelectionController::hasSelection() const
{
    return !snapCoveSelection_.isEmpty();
}

QRect SnapCoveSelectionController::selection() const
{
    return snapCoveSelection_;
}

void SnapCoveSelectionController::press(const QPoint& physicalPoint)
{
    const QPoint point = snapCoveClampPoint(physicalPoint, snapCoveBounds_);
    snapCovePressPoint_ = point;
    snapCoveLastPoint_ = point;
    snapCoveHadSelectionOnPress_ = !snapCoveSelection_.isEmpty();

    if (snapCoveHadSelectionOnPress_)
    {
        const Handle handle = hitTest(snapCoveSelection_, point, snapCoveHandleRadius_);
        if (handle != Handle::None && handle != Handle::Body)
        {
            snapCoveBeginResize(handle, point);
            return;
        }
        if (snapCoveSelection_.contains(point))
        {
            snapCoveBeginMove(point);
            return;
        }
    }

    snapCoveBeginCreate(point);
}

void SnapCoveSelectionController::move(const QPoint& physicalPoint)
{
    const QPoint point = snapCoveClampPoint(physicalPoint, snapCoveBounds_);
    snapCoveLastPoint_ = point;
    switch (snapCoveInteraction_)
    {
    case Interaction::Creating:
        snapCoveUpdateCreate(point);
        break;
    case Interaction::Moving:
        snapCoveUpdateMove(point);
        break;
    case Interaction::Resizing:
        snapCoveUpdateResize(point);
        break;
    case Interaction::None:
        break;
    }
}

void SnapCoveSelectionController::release(const QPoint& physicalPoint)
{
    move(physicalPoint);

    if (snapCoveInteraction_ == Interaction::Creating)
    {
        if (snapCoveSelection_.width() < snapCoveMinimumSize_ ||
            snapCoveSelection_.height() < snapCoveMinimumSize_)
        {
            snapCoveSelection_ = {};
        }
    }

    if (!snapCoveSelection_.isEmpty())
    {
        snapCoveSelection_ = snapCoveClampToBounds(snapCoveSelection_);
    }

    snapCoveInteraction_ = Interaction::None;
    snapCoveHandle_ = Handle::None;
}

SnapCoveSelectionController::Interaction SnapCoveSelectionController::interaction() const
{
    return snapCoveInteraction_;
}

void SnapCoveSelectionController::nudge(int dx, int dy, bool resize, bool fast)
{
    if (snapCoveSelection_.isEmpty())
    {
        return;
    }
    const int step = fast ? 10 : 1;
    if (!resize)
    {
        snapCoveSelection_.translate(dx * step, dy * step);
        snapCoveSelection_ = snapCoveClampToBounds(snapCoveSelection_);
        return;
    }

    QRect adjusted = snapCoveSelection_;
    if (dx < 0)
    {
        adjusted.setLeft(adjusted.left() - step);
    }
    else if (dx > 0)
    {
        adjusted.setRight(adjusted.right() + step);
    }
    if (dy < 0)
    {
        adjusted.setTop(adjusted.top() - step);
    }
    else if (dy > 0)
    {
        adjusted.setBottom(adjusted.bottom() + step);
    }
    adjusted = snapCoveClampToBounds(adjusted.normalized());
    if (adjusted.width() >= snapCoveMinimumSize_ && adjusted.height() >= snapCoveMinimumSize_)
    {
        snapCoveSelection_ = adjusted;
    }
}

SnapCoveSelectionController::Handle
SnapCoveSelectionController::hitTest(const QRect& selection, const QPoint& point, int radius)
{
    if (selection.isEmpty())
    {
        return Handle::None;
    }

    const QRect outer = selection.adjusted(-radius, -radius, radius, radius);
    if (!outer.contains(point))
    {
        return Handle::None;
    }

    const bool nearLeft = std::abs(point.x() - selection.left()) <= radius;
    const bool nearRight = std::abs(point.x() - selection.right()) <= radius;
    const bool nearTop = std::abs(point.y() - selection.top()) <= radius;
    const bool nearBottom = std::abs(point.y() - selection.bottom()) <= radius;
    const bool insideX =
        point.x() >= selection.left() - radius && point.x() <= selection.right() + radius;
    const bool insideY =
        point.y() >= selection.top() - radius && point.y() <= selection.bottom() + radius;

    if (nearLeft && nearTop)
    {
        return Handle::TopLeft;
    }
    if (nearRight && nearTop)
    {
        return Handle::TopRight;
    }
    if (nearLeft && nearBottom)
    {
        return Handle::BottomLeft;
    }
    if (nearRight && nearBottom)
    {
        return Handle::BottomRight;
    }
    if (nearTop && insideX)
    {
        return Handle::Top;
    }
    if (nearBottom && insideX)
    {
        return Handle::Bottom;
    }
    if (nearLeft && insideY)
    {
        return Handle::Left;
    }
    if (nearRight && insideY)
    {
        return Handle::Right;
    }
    if (selection.contains(point))
    {
        return Handle::Body;
    }
    return Handle::None;
}

QRect SnapCoveSelectionController::snapCoveClampToBounds(const QRect& rect) const
{
    if (snapCoveBounds_.isEmpty())
    {
        return rect;
    }

    QRect result = rect;
    if (result.width() > snapCoveBounds_.width())
    {
        result.setWidth(snapCoveBounds_.width());
    }
    if (result.height() > snapCoveBounds_.height())
    {
        result.setHeight(snapCoveBounds_.height());
    }
    if (result.left() < snapCoveBounds_.left())
    {
        result.moveLeft(snapCoveBounds_.left());
    }
    if (result.top() < snapCoveBounds_.top())
    {
        result.moveTop(snapCoveBounds_.top());
    }
    if (result.right() > snapCoveBounds_.right())
    {
        result.moveRight(snapCoveBounds_.right());
    }
    if (result.bottom() > snapCoveBounds_.bottom())
    {
        result.moveBottom(snapCoveBounds_.bottom());
    }
    return result;
}

void SnapCoveSelectionController::snapCoveBeginCreate(const QPoint& point)
{
    snapCoveInteraction_ = Interaction::Creating;
    snapCoveHandle_ = Handle::None;
    snapCoveAnchor_ = point;
    snapCoveSelection_ = QRect(point, point);
}

void SnapCoveSelectionController::snapCoveBeginMove(const QPoint& point)
{
    snapCoveInteraction_ = Interaction::Moving;
    snapCoveHandle_ = Handle::Body;
    snapCoveInitialSelection_ = snapCoveSelection_;
    snapCovePressPoint_ = point;
}

void SnapCoveSelectionController::snapCoveBeginResize(Handle handle, const QPoint& point)
{
    snapCoveInteraction_ = Interaction::Resizing;
    snapCoveHandle_ = handle;
    snapCoveInitialSelection_ = snapCoveSelection_;
    snapCovePressPoint_ = point;
}

void SnapCoveSelectionController::snapCoveUpdateCreate(const QPoint& point)
{
    snapCoveSelection_ = snapCoveClampToBounds(snapCoveNormalized(snapCoveAnchor_, point));
}

void SnapCoveSelectionController::snapCoveUpdateMove(const QPoint& point)
{
    const QPoint delta = point - snapCovePressPoint_;
    snapCoveSelection_ = snapCoveClampToBounds(snapCoveInitialSelection_.translated(delta));
}

void SnapCoveSelectionController::snapCoveUpdateResize(const QPoint& point)
{
    QRect result = snapCoveInitialSelection_;
    switch (snapCoveHandle_)
    {
    case Handle::TopLeft:
        result.setTopLeft(point);
        break;
    case Handle::Top:
        result.setTop(point.y());
        break;
    case Handle::TopRight:
        result.setTopRight(point);
        break;
    case Handle::Right:
        result.setRight(point.x());
        break;
    case Handle::BottomRight:
        result.setBottomRight(point);
        break;
    case Handle::Bottom:
        result.setBottom(point.y());
        break;
    case Handle::BottomLeft:
        result.setBottomLeft(point);
        break;
    case Handle::Left:
        result.setLeft(point.x());
        break;
    case Handle::Body:
    case Handle::None:
        return;
    }

    result = result.normalized();
    if (result.width() < 1)
    {
        result.setWidth(1);
    }
    if (result.height() < 1)
    {
        result.setHeight(1);
    }
    snapCoveSelection_ = snapCoveClampToBounds(result);
}

}
