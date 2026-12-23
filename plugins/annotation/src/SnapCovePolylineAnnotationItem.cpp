// @Author      ：幸运锦鲤
// @Time        : 2026-11-30
// @version     : C++
// @Update time : 2026-12-23
// @Description : 折线标注图元实现

#include <snapcove/SnapCovePolylineAnnotationItem.h>

#include "SnapCoveAnnotationPaintUtils.h"

#include <QLineF>
#include <QPainter>
#include <QPainterPath>
#include <QPainterPathStroker>
#include <QPen>
#include <QPolygonF>

#include <algorithm>
#include <cmath>

namespace snapcove
{

SnapCovePolylineAnnotationItem::SnapCovePolylineAnnotationItem() = default;

void SnapCovePolylineAnnotationItem::appendPoint(const QPointF& point)
{
    if (!snapCovePoints_.isEmpty() && QLineF(snapCovePoints_.last(), point).length() < 0.75)
    {
        return;
    }
    prepareGeometryChange();
    snapCovePoints_.append(point);
    update();
}

void SnapCovePolylineAnnotationItem::setPoints(const QVector<QPointF>& points)
{
    prepareGeometryChange();
    snapCovePoints_ = points;
    update();
}

const QVector<QPointF>& SnapCovePolylineAnnotationItem::points() const
{
    return snapCovePoints_;
}

int SnapCovePolylineAnnotationItem::pointCount() const
{
    return snapCovePoints_.size();
}

void SnapCovePolylineAnnotationItem::setCursorPoint(const QPointF& point)
{
    if (snapCoveHasCursor_ && snapCoveCursorPoint_ == point)
    {
        return;
    }
    prepareGeometryChange();
    snapCoveHasCursor_ = true;
    snapCoveCursorPoint_ = point;
    update();
}

void SnapCovePolylineAnnotationItem::clearCursorPoint()
{
    if (!snapCoveHasCursor_)
    {
        return;
    }
    prepareGeometryChange();
    snapCoveHasCursor_ = false;
    update();
}

QString SnapCovePolylineAnnotationItem::typeId() const
{
    return QStringLiteral("snapcove.annotation.polyline");
}

QVector<QPointF> SnapCovePolylineAnnotationItem::snapCoveEffectivePoints() const
{
    QVector<QPointF> result = snapCovePoints_;
    if (snapCoveHasCursor_ && !result.isEmpty() &&
        QLineF(result.last(), snapCoveCursorPoint_).length() >= 0.75)
    {
        result.append(snapCoveCursorPoint_);
    }
    return result;
}

QPainterPath SnapCovePolylineAnnotationItem::snapCoveBuildPath(const QVector<QPointF>& points) const
{
    QPainterPath path;
    if (points.isEmpty())
    {
        return path;
    }
    path.moveTo(points.first());
    for (int index = 1; index < points.size(); ++index)
    {
        path.lineTo(points.at(index));
    }
    return path;
}

QRectF SnapCovePolylineAnnotationItem::geometryRect() const
{
    const QVector<QPointF> points = snapCoveEffectivePoints();
    if (points.isEmpty())
    {
        return {};
    }
    QRectF rect(points.first(), QSizeF(1.0, 1.0));
    for (const QPointF& point : points)
    {
        rect = rect.united(QRectF(point, QSizeF(1.0, 1.0)));
    }
    return rect;
}

void SnapCovePolylineAnnotationItem::setGeometryRect(const QRectF& rect)
{
    if (snapCovePoints_.isEmpty())
    {
        return;
    }
    const QRectF old = geometryRect();
    const QRectF target = rect.normalized();
    if (old == target)
    {
        return;
    }
    prepareGeometryChange();
    for (QPointF& point : snapCovePoints_)
    {
        const qreal x = old.width() > 0.0 ? target.left() + (point.x() - old.left()) / old.width() *
                                                                target.width()
                                          : target.left();
        const qreal y = old.height() > 0.0 ? target.top() + (point.y() - old.top()) / old.height() *
                                                                target.height()
                                           : target.top();
        point = QPointF(x, y);
    }
    snapCoveHasCursor_ = false;
    update();
}

bool SnapCovePolylineAnnotationItem::hasVertexHandles() const
{
    return true;
}

QVector<QPointF> SnapCovePolylineAnnotationItem::vertexHandles() const
{
    return snapCovePoints_;
}

void SnapCovePolylineAnnotationItem::moveVertexHandle(int index, const QPointF& point)
{
    if (index < 0 || index >= snapCovePoints_.size())
    {
        return;
    }
    if (snapCovePoints_.at(index) == point)
    {
        return;
    }
    prepareGeometryChange();
    snapCovePoints_[index] = point;
    update();
}

void SnapCovePolylineAnnotationItem::setPreviewMode(bool preview)
{
    SnapCoveAnnotationItem::setPreviewMode(preview);
    if (!preview)
    {
        clearCursorPoint();
    }
}

qreal SnapCovePolylineAnnotationItem::snapCoveExtent() const
{
    return std::max<qreal>(1.0, style().strokeWidth) * 2.0 + 4.0;
}

QRectF SnapCovePolylineAnnotationItem::boundingRect() const
{
    const QRectF rect = geometryRect();
    if (rect.isNull())
    {
        return {};
    }
    const qreal extent = snapCoveExtent();
    return rect.adjusted(-extent, -extent, extent, extent);
}

QPainterPath SnapCovePolylineAnnotationItem::shape() const
{
    QPainterPathStroker stroker;
    stroker.setWidth(std::max<qreal>(2.0, style().strokeWidth));
    stroker.setCapStyle(Qt::RoundCap);
    stroker.setJoinStyle(Qt::RoundJoin);
    return stroker.createStroke(snapCoveBuildPath(snapCoveEffectivePoints()));
}

void SnapCovePolylineAnnotationItem::paint(QPainter* painter,
                                           const QStyleOptionGraphicsItem* option, QWidget* widget)
{
    Q_UNUSED(option)
    Q_UNUSED(widget)
    if (!painter)
    {
        return;
    }
    QVector<QPointF> points = snapCoveEffectivePoints();
    if (points.isEmpty())
    {
        return;
    }

    const qreal width = std::max<qreal>(1.0, style().strokeWidth);
    const QVector<QPointF> originalPoints = points;
    if (points.size() >= 2)
    {
        if (style().arrowStart)
        {
            points[0] = snapCoveAnnotationArrowShaftPoint(points.at(0), points.at(1), width,
                                                          style().arrowStartStyle);
        }
        if (style().arrowEnd)
        {
            const int last = points.size() - 1;
            points[last] = snapCoveAnnotationArrowShaftPoint(points.at(last), points.at(last - 1),
                                                             width, style().arrowEndStyle);
        }
    }
    const QPainterPath linePath = snapCoveBuildPath(points);
    painter->save();
    painter->setRenderHint(QPainter::Antialiasing, true);
    if (points.size() == 1)
    {
        painter->setPen(snapCoveAnnotationStrokePen(style(), width));
        painter->drawPoint(points.first());
    }
    else
    {
        snapCovePaintAnnotationStroke(painter, linePath, style(), width);
    }

    if (style().arrowEnd && originalPoints.size() >= 2)
    {
        snapCovePaintAnnotationArrowHead(painter, originalPoints.last(),
                                         originalPoints.at(originalPoints.size() - 2), width,
                                         style().arrowEndStyle, style().strokeColor);
    }
    if (style().arrowStart && originalPoints.size() >= 2)
    {
        snapCovePaintAnnotationArrowHead(painter, originalPoints.first(), originalPoints.at(1),
                                         width, style().arrowStartStyle, style().strokeColor);
    }
    painter->restore();
}

bool SnapCovePolylineAnnotationItem::hitTest(const QPointF& point, qreal tolerance) const
{
    const QVector<QPointF> points = snapCoveEffectivePoints();
    if (points.isEmpty())
    {
        return false;
    }
    if (points.size() == 1)
    {
        return QLineF(point, points.first()).length() <=
               std::max<qreal>(6.0, style().strokeWidth) + tolerance;
    }
    QPainterPathStroker stroker;
    stroker.setWidth(std::max<qreal>(6.0, style().strokeWidth) + tolerance * 2.0);
    stroker.setCapStyle(Qt::RoundCap);
    stroker.setJoinStyle(Qt::RoundJoin);
    if (stroker.createStroke(snapCoveBuildPath(points)).contains(point))
    {
        return true;
    }

    const qreal headRadius = std::max<qreal>(8.0, style().strokeWidth * 2.5);
    if (style().arrowEnd && QLineF(point, points.last()).length() <= headRadius)
    {
        return true;
    }
    if (style().arrowStart && QLineF(point, points.first()).length() <= headRadius)
    {
        return true;
    }

    const QPolygonF endHead = snapCoveAnnotationArrowHeadPolygon(
        points.last(), points.at(points.size() - 2), style().strokeWidth, style().arrowEndStyle);
    if (style().arrowEnd && !endHead.isEmpty() && endHead.containsPoint(point, Qt::OddEvenFill))
    {
        return true;
    }
    const QPolygonF startHead = snapCoveAnnotationArrowHeadPolygon(
        points.first(), points.at(1), style().strokeWidth, style().arrowStartStyle);
    return style().arrowStart && !startHead.isEmpty() &&
           startHead.containsPoint(point, Qt::OddEvenFill);
}

QJsonObject SnapCovePolylineAnnotationItem::toJson() const
{
    QJsonObject object = SnapCoveAnnotationItem::toJson();
    object.insert(QStringLiteral("points"), pointsToJson(snapCovePoints_));
    return object;
}

void SnapCovePolylineAnnotationItem::fromJson(const QJsonObject& object)
{
    SnapCoveAnnotationItem::fromJson(object);
    prepareGeometryChange();
    snapCovePoints_ = pointsFromJson(object.value(QStringLiteral("points")));
    snapCoveHasCursor_ = false;
    update();
}

}
