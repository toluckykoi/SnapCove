// @Author      ：幸运锦鲤
// @Time        : 2026-11-12
// @version     : C++
// @Update time : 2026-12-23
// @Description : 画笔笔迹标注图元实现

#include <snapcove/SnapCoveStrokeAnnotationItem.h>

#include <QLineF>
#include <QPainter>
#include <QPainterPath>
#include <QPainterPathStroker>
#include <QPen>

#include <algorithm>

namespace snapcove
{

SnapCoveStrokeAnnotationItem::SnapCoveStrokeAnnotationItem(Mode mode) : snapCoveMode_(mode) {}

SnapCoveStrokeAnnotationItem::Mode SnapCoveStrokeAnnotationItem::mode() const
{
    return snapCoveMode_;
}

void SnapCoveStrokeAnnotationItem::appendPoint(const QPointF& point)
{
    if (!snapCovePoints_.isEmpty() && QLineF(snapCovePoints_.last(), point).length() < 0.75)
    {
        return;
    }
    prepareGeometryChange();
    snapCovePoints_.append(point);
    update();
}

void SnapCoveStrokeAnnotationItem::setPoints(const QVector<QPointF>& points)
{
    prepareGeometryChange();
    snapCovePoints_ = points;
    update();
}

int SnapCoveStrokeAnnotationItem::pointCount() const
{
    return snapCovePoints_.size();
}

const QVector<QPointF>& SnapCoveStrokeAnnotationItem::points() const
{
    return snapCovePoints_;
}

QString SnapCoveStrokeAnnotationItem::typeId() const
{
    switch (snapCoveMode_)
    {
    case Mode::Highlight:
        return QStringLiteral("snapcove.annotation.highlight");
    case Mode::Marker:
        return QStringLiteral("snapcove.annotation.marker");
    case Mode::Pen:
        break;
    }
    return QStringLiteral("snapcove.annotation.pen");
}

QRectF SnapCoveStrokeAnnotationItem::geometryRect() const
{
    if (snapCovePoints_.isEmpty())
    {
        return {};
    }
    QRectF rect(snapCovePoints_.first(), QSizeF(1.0, 1.0));
    for (const QPointF& point : snapCovePoints_)
    {
        rect = rect.united(QRectF(point, QSizeF(1.0, 1.0)));
    }
    return rect;
}

void SnapCoveStrokeAnnotationItem::setGeometryRect(const QRectF& rect)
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
    update();
}

qreal SnapCoveStrokeAnnotationItem::snapCoveExtent() const
{
    return std::max<qreal>(1.0, style().strokeWidth) + 2.0;
}

QRectF SnapCoveStrokeAnnotationItem::boundingRect() const
{
    if (snapCovePoints_.isEmpty())
    {
        return {};
    }
    const qreal extent = snapCoveExtent();
    return geometryRect().adjusted(-extent, -extent, extent, extent);
}

QPainterPath SnapCoveStrokeAnnotationItem::snapCoveBuildPath() const
{
    QPainterPath path;
    if (snapCovePoints_.isEmpty())
    {
        return path;
    }
    if (snapCovePoints_.size() == 1)
    {
        path.addEllipse(snapCovePoints_.first(), std::max<qreal>(1.0, style().strokeWidth) / 2.0,
                        std::max<qreal>(1.0, style().strokeWidth) / 2.0);
        return path;
    }

    path.moveTo(snapCovePoints_.first());
    for (int index = 1; index < snapCovePoints_.size(); ++index)
    {
        const QPointF& previous = snapCovePoints_.at(index - 1);
        const QPointF& current = snapCovePoints_.at(index);
        const QPointF middle = (previous + current) / 2.0;
        path.quadTo(previous, middle);
    }
    path.lineTo(snapCovePoints_.last());
    return path;
}

QPainterPath SnapCoveStrokeAnnotationItem::shape() const
{
    QPainterPathStroker stroker;
    stroker.setWidth(std::max<qreal>(2.0, style().strokeWidth));
    stroker.setCapStyle(Qt::RoundCap);
    stroker.setJoinStyle(Qt::RoundJoin);
    return stroker.createStroke(snapCoveBuildPath());
}

void SnapCoveStrokeAnnotationItem::paint(QPainter* painter, const QStyleOptionGraphicsItem* option,
                                         QWidget* widget)
{
    Q_UNUSED(option)
    Q_UNUSED(widget)
    if (!painter || snapCovePoints_.isEmpty())
    {
        return;
    }

    QPen pen(style().strokeColor, std::max<qreal>(1.0, style().strokeWidth));
    pen.setCapStyle(Qt::RoundCap);
    pen.setJoinStyle(Qt::RoundJoin);
    painter->setRenderHint(QPainter::Antialiasing, true);
    painter->setPen(pen);
    painter->setBrush(Qt::NoBrush);
    painter->drawPath(snapCoveBuildPath());
}

bool SnapCoveStrokeAnnotationItem::hitTest(const QPointF& point, qreal tolerance) const
{
    if (snapCovePoints_.isEmpty())
    {
        return false;
    }
    QPainterPathStroker stroker;
    stroker.setWidth(std::max<qreal>(6.0, style().strokeWidth) + tolerance * 2.0);
    stroker.setCapStyle(Qt::RoundCap);
    stroker.setJoinStyle(Qt::RoundJoin);
    return stroker.createStroke(snapCoveBuildPath()).contains(point);
}

QJsonObject SnapCoveStrokeAnnotationItem::toJson() const
{
    QJsonObject object = SnapCoveAnnotationItem::toJson();
    object.insert(QStringLiteral("points"), pointsToJson(snapCovePoints_));
    return object;
}

void SnapCoveStrokeAnnotationItem::fromJson(const QJsonObject& object)
{
    SnapCoveAnnotationItem::fromJson(object);
    prepareGeometryChange();
    snapCovePoints_ = pointsFromJson(object.value(QStringLiteral("points")));
    update();
}

}
