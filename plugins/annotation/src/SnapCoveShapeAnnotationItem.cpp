// @Author      ：幸运锦鲤
// @Time        : 2026-11-12
// @version     : C++
// @Update time : 2026-12-23
// @Description : 形状（矩形 / 椭圆）标注图元实现

#include <snapcove/SnapCoveShapeAnnotationItem.h>

#include "SnapCoveAnnotationPaintUtils.h"

#include <QPainter>
#include <QPainterPath>
#include <QPainterPathStroker>
#include <QPen>

#include <algorithm>

#include <utility>

namespace snapcove
{

SnapCoveShapeAnnotationItem::SnapCoveShapeAnnotationItem(Shape shape) : snapCoveShape_(shape) {}

SnapCoveShapeAnnotationItem::Shape SnapCoveShapeAnnotationItem::shapeKind() const
{
    return snapCoveShape_;
}

void SnapCoveShapeAnnotationItem::setShapeKind(Shape shape)
{
    if (snapCoveShape_ == shape)
    {
        return;
    }
    snapCoveShape_ = shape;
    update();
}

QString SnapCoveShapeAnnotationItem::typeId() const
{
    return snapCoveShape_ == Shape::Ellipse ? QStringLiteral("snapcove.annotation.ellipse")
                                            : QStringLiteral("snapcove.annotation.rect");
}

QRectF SnapCoveShapeAnnotationItem::geometryRect() const
{
    return snapCoveRect_;
}

void SnapCoveShapeAnnotationItem::setGeometryRect(const QRectF& rect)
{
    const QRectF normalized = rect.normalized();
    if (normalized == snapCoveRect_)
    {
        return;
    }
    prepareGeometryChange();
    snapCoveRect_ = normalized;
    update();
}

qreal SnapCoveShapeAnnotationItem::snapCoveOutlineExtent() const
{
    return std::max<qreal>(1.0, style().strokeWidth / 2.0) + 2.0;
}

QRectF SnapCoveShapeAnnotationItem::boundingRect() const
{
    const qreal extent = snapCoveOutlineExtent();
    return snapCoveRect_.normalized().adjusted(-extent, -extent, extent, extent);
}

QPainterPath SnapCoveShapeAnnotationItem::shape() const
{
    QPainterPath path;
    if (snapCoveShape_ == Shape::Ellipse)
    {
        path.addEllipse(snapCoveRect_.normalized());
    }
    else
    {
        const qreal radius = shapeCornerRadius();
        if (radius > 0.0)
        {
            path.addRoundedRect(snapCoveRect_.normalized(), radius, radius);
        }
        else
        {
            path.addRect(snapCoveRect_.normalized());
        }
    }
    return path;
}

qreal SnapCoveShapeAnnotationItem::shapeCornerRadius() const
{
    if (snapCoveShape_ != Shape::Rectangle)
    {
        return 0.0;
    }
    const QRectF rect = snapCoveRect_.normalized();
    const qreal maxRadius = std::min(rect.width(), rect.height()) / 2.0;
    return std::clamp<qreal>(style().cornerRadius, 0.0, std::max<qreal>(0.0, maxRadius));
}

void SnapCoveShapeAnnotationItem::paint(QPainter* painter, const QStyleOptionGraphicsItem* option,
                                        QWidget* widget)
{
    Q_UNUSED(option)
    Q_UNUSED(widget)
    if (!painter)
    {
        return;
    }

    const QRectF rect = snapCoveRect_.normalized();
    if (rect.isEmpty())
    {
        return;
    }

    painter->setRenderHint(QPainter::Antialiasing, true);
    QPainterPath shapePath;
    if (snapCoveShape_ == Shape::Ellipse)
    {
        shapePath.addEllipse(rect);
    }
    else
    {
        const qreal radius = shapeCornerRadius();
        if (radius > 0.0)
        {
            shapePath.addRoundedRect(rect, radius, radius);
        }
        else
        {
            shapePath.addRect(rect);
        }
    }

    if (style().fillEnabled)
    {
        painter->setPen(Qt::NoPen);
        painter->setBrush(style().fillColor);
        painter->drawPath(shapePath);
    }
    snapCovePaintAnnotationStroke(painter, shapePath, style(), style().strokeWidth);
}

bool SnapCoveShapeAnnotationItem::hitTest(const QPointF& point, qreal tolerance) const
{
    const QRectF rect = snapCoveRect_.normalized();
    if (rect.isEmpty())
    {
        return false;
    }

    if (style().fillEnabled && shape().contains(point))
    {
        return true;
    }

    QPainterPathStroker stroker;
    stroker.setWidth(std::max<qreal>(6.0, style().strokeWidth) + tolerance * 2.0);
    return stroker.createStroke(shape()).contains(point);
}

QJsonObject SnapCoveShapeAnnotationItem::toJson() const
{
    QJsonObject object = SnapCoveAnnotationItem::toJson();
    object.insert(QStringLiteral("geometry"), rectToJson(snapCoveRect_));
    object.insert(QStringLiteral("shape"), snapCoveShape_ == Shape::Ellipse
                                               ? QStringLiteral("ellipse")
                                               : QStringLiteral("rect"));
    return object;
}

void SnapCoveShapeAnnotationItem::fromJson(const QJsonObject& object)
{
    SnapCoveAnnotationItem::fromJson(object);
    prepareGeometryChange();
    snapCoveRect_ = rectFromJson(object.value(QStringLiteral("geometry"))).normalized();
    update();
}

}
