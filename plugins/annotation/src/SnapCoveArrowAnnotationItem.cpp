// @Author      ：幸运锦鲤
// @Time        : 2026-11-12
// @version     : C++
// @Update time : 2026-12-23
// @Description : 箭头标注图元实现

#include <snapcove/SnapCoveArrowAnnotationItem.h>

#include "SnapCoveAnnotationPaintUtils.h"

#include <QLineF>
#include <QPainter>
#include <QPainterPath>
#include <QPainterPathStroker>
#include <QPolygonF>

#include <algorithm>
#include <cmath>
#include <utility>

namespace snapcove
{

namespace
{

qreal snapCoveDistanceToSegment(const QPointF& point, const QPointF& start, const QPointF& end)
{
    const QPointF segment = end - start;
    const qreal lengthSquared = segment.x() * segment.x() + segment.y() * segment.y();
    if (lengthSquared <= 0.0)
    {
        return QLineF(point, start).length();
    }
    const QPointF offset = point - start;
    const qreal t =
        std::clamp((offset.x() * segment.x() + offset.y() * segment.y()) / lengthSquared, 0.0, 1.0);
    const QPointF projection = start + segment * t;
    return QLineF(point, projection).length();
}

}

SnapCoveArrowAnnotationItem::SnapCoveArrowAnnotationItem(QString typeId)
    : snapCoveTypeId_(std::move(typeId))
{
    if (snapCoveTypeId_.isEmpty())
    {
        snapCoveTypeId_ = QStringLiteral("snapcove.annotation.arrow");
    }
}

void SnapCoveArrowAnnotationItem::setStyle(const SnapCoveAnnotationStyle& style)
{
    SnapCoveAnnotationStyle adjusted = style;
    if (snapCoveTypeId_ == QStringLiteral("snapcove.annotation.arrow"))
    {
        adjusted.strokeStyle = SnapCoveAnnotationStrokeSolid;
    }
    SnapCoveAnnotationItem::setStyle(adjusted);
}

QPointF SnapCoveArrowAnnotationItem::startPoint() const
{
    return snapCoveStart_;
}

QPointF SnapCoveArrowAnnotationItem::endPoint() const
{
    return snapCoveEnd_;
}

void SnapCoveArrowAnnotationItem::setPoints(const QPointF& start, const QPointF& end)
{
    if (start == snapCoveStart_ && end == snapCoveEnd_)
    {
        return;
    }
    prepareGeometryChange();
    snapCoveStart_ = start;
    snapCoveEnd_ = end;
    update();
}

QString SnapCoveArrowAnnotationItem::typeId() const
{
    return snapCoveTypeId_;
}

QRectF SnapCoveArrowAnnotationItem::geometryRect() const
{
    return QRectF(snapCoveStart_, snapCoveEnd_).normalized();
}

void SnapCoveArrowAnnotationItem::setGeometryRect(const QRectF& rect)
{
    const QRectF target = rect.normalized();
    const QRectF old = geometryRect();
    if (old == target)
    {
        return;
    }

    auto mapPoint = [&old, &target](const QPointF& point)
    {
        const qreal x = old.width() > 0.0 ? target.left() + (point.x() - old.left()) / old.width() *
                                                                target.width()
                                          : target.left();
        const qreal y = old.height() > 0.0 ? target.top() + (point.y() - old.top()) / old.height() *
                                                                target.height()
                                           : target.top();
        return QPointF(x, y);
    };

    if (old.isNull())
    {
        setPoints(target.topLeft(), target.bottomRight());
        return;
    }
    setPoints(mapPoint(snapCoveStart_), mapPoint(snapCoveEnd_));
}

qreal SnapCoveArrowAnnotationItem::snapCoveHeadLength() const
{
    return std::max<qreal>(10.0, style().strokeWidth * 4.0);
}

qreal SnapCoveArrowAnnotationItem::snapCoveExtent() const
{
    return snapCoveHeadLength() + std::max<qreal>(1.0, style().strokeWidth) + 2.0;
}

QRectF SnapCoveArrowAnnotationItem::boundingRect() const
{
    const qreal extent = snapCoveExtent();
    QRectF rect(snapCoveStart_, snapCoveEnd_);
    rect = rect.normalized().adjusted(-extent, -extent, extent, extent);
    return rect;
}

QPainterPath SnapCoveArrowAnnotationItem::shape() const
{
    QPainterPath path;
    path.moveTo(snapCoveStart_);
    path.lineTo(snapCoveEnd_);
    return path;
}

void SnapCoveArrowAnnotationItem::paint(QPainter* painter, const QStyleOptionGraphicsItem* option,
                                        QWidget* widget)
{
    Q_UNUSED(option)
    Q_UNUSED(widget)
    if (!painter)
    {
        return;
    }

    const qreal width = std::max<qreal>(1.0, style().strokeWidth);
    painter->setRenderHint(QPainter::Antialiasing, true);
    QPointF lineStart = snapCoveStart_;
    QPointF lineEnd = snapCoveEnd_;
    if (style().arrowStart)
    {
        lineStart = snapCoveAnnotationArrowShaftPoint(snapCoveStart_, snapCoveEnd_, width,
                                                      style().arrowStartStyle);
    }
    if (style().arrowEnd)
    {
        lineEnd = snapCoveAnnotationArrowShaftPoint(snapCoveEnd_, snapCoveStart_, width,
                                                    style().arrowEndStyle);
    }
    const bool doubleTapered = style().arrowStart && style().arrowEnd &&
                               style().arrowStartStyle == SnapCoveAnnotationArrowTapered &&
                               style().arrowEndStyle == SnapCoveAnnotationArrowTapered;
    const bool taperedEnd =
        style().arrowEnd && style().arrowEndStyle == SnapCoveAnnotationArrowTapered;
    const bool hollowEnd =
        style().arrowEnd && style().arrowEndStyle == SnapCoveAnnotationArrowHollow;
    const bool isArrowTool = snapCoveTypeId_ == QStringLiteral("snapcove.annotation.arrow");
    if (isArrowTool && doubleTapered)
    {
        snapCovePaintDoubleTaperedArrowBody(painter, snapCoveStart_, snapCoveEnd_, width,
                                            style().strokeColor);
    }
    else if (isArrowTool && taperedEnd)
    {
        snapCovePaintTaperedArrowBody(painter, lineStart, snapCoveEnd_, width, style().strokeColor);
    }
    else if (isArrowTool && hollowEnd)
    {
        snapCovePaintTaperedArrowBody(painter, lineStart, snapCoveEnd_, width, style().strokeColor,
                                      0.18, 0.55);
    }
    else
    {
        QPainterPath linePath;
        linePath.moveTo(lineStart);
        linePath.lineTo(lineEnd);
        snapCovePaintAnnotationStroke(painter, linePath, style(), width);
    }

    if (style().arrowEnd)
    {
        snapCovePaintAnnotationArrowHead(painter, snapCoveEnd_, snapCoveStart_, width,
                                         style().arrowEndStyle, style().strokeColor);
    }
    if (style().arrowStart)
    {
        snapCovePaintAnnotationArrowHead(painter, snapCoveStart_, snapCoveEnd_, width,
                                         style().arrowStartStyle, style().strokeColor);
    }
}

bool SnapCoveArrowAnnotationItem::hitTest(const QPointF& point, qreal tolerance) const
{
    const qreal threshold = std::max<qreal>(6.0, style().strokeWidth) + tolerance;
    if (snapCoveDistanceToSegment(point, snapCoveStart_, snapCoveEnd_) <= threshold)
    {
        return true;
    }
    const QPolygonF endHead = snapCoveAnnotationArrowHeadPolygon(
        snapCoveEnd_, snapCoveStart_, style().strokeWidth, style().arrowEndStyle);
    if (style().arrowEnd && !endHead.isEmpty() && endHead.containsPoint(point, Qt::OddEvenFill))
    {
        return true;
    }
    const qreal headRadius = std::max<qreal>(8.0, style().strokeWidth * 2.5);
    if (style().arrowEnd && QLineF(point, snapCoveEnd_).length() <= headRadius)
    {
        return true;
    }
    const QPolygonF startHead = snapCoveAnnotationArrowHeadPolygon(
        snapCoveStart_, snapCoveEnd_, style().strokeWidth, style().arrowStartStyle);
    if (style().arrowStart && !startHead.isEmpty() &&
        startHead.containsPoint(point, Qt::OddEvenFill))
    {
        return true;
    }
    return style().arrowStart && QLineF(point, snapCoveStart_).length() <= headRadius;
}

bool SnapCoveArrowAnnotationItem::hasVertexHandles() const
{
    return true;
}

QVector<QPointF> SnapCoveArrowAnnotationItem::vertexHandles() const
{
    return {snapCoveStart_, snapCoveEnd_};
}

void SnapCoveArrowAnnotationItem::moveVertexHandle(int index, const QPointF& point)
{
    if (index == 0)
    {
        setPoints(point, snapCoveEnd_);
    }
    else if (index == 1)
    {
        setPoints(snapCoveStart_, point);
    }
}

QJsonObject SnapCoveArrowAnnotationItem::toJson() const
{
    QJsonObject object = SnapCoveAnnotationItem::toJson();
    object.insert(QStringLiteral("points"), pointsToJson({snapCoveStart_, snapCoveEnd_}));
    return object;
}

void SnapCoveArrowAnnotationItem::fromJson(const QJsonObject& object)
{
    SnapCoveAnnotationItem::fromJson(object);
    prepareGeometryChange();
    const QVector<QPointF> points = pointsFromJson(object.value(QStringLiteral("points")));
    if (points.size() >= 2)
    {
        snapCoveStart_ = points.at(0);
        snapCoveEnd_ = points.at(1);
    }
    else
    {
        const QRectF fallback = rectFromJson(object.value(QStringLiteral("geometry")));
        if (!fallback.isNull())
        {
            snapCoveStart_ = fallback.topLeft();
            snapCoveEnd_ = fallback.bottomRight();
        }
    }
    update();
}

}
