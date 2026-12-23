// @Author      ：幸运锦鲤
// @Time        : 2026-11-12
// @version     : C++
// @Update time : 2026-12-23
// @Description : 标注图元基类实现

#include <snapcove/SnapCoveAnnotationItem.h>

#include <QJsonValue>
#include <QPainter>

#include <algorithm>

namespace snapcove
{

SnapCoveAnnotationItem::SnapCoveAnnotationItem(QGraphicsItem* parent) : QGraphicsObject(parent)
{
    setFlag(QGraphicsItem::ItemIsSelectable, true);
    setFlag(QGraphicsItem::ItemSendsGeometryChanges, false);
    setAcceptedMouseButtons(Qt::NoButton);
    setOpacity(snapCoveStyle_.opacity);
}

const SnapCoveAnnotationStyle& SnapCoveAnnotationItem::style() const
{
    return snapCoveStyle_;
}

void SnapCoveAnnotationItem::setStyle(const SnapCoveAnnotationStyle& style)
{
    snapCoveStyle_ = style;
    snapCoveStyle_.opacity = std::clamp(style.opacity, 0.05, 1.0);
    setOpacity(snapCoveStyle_.opacity);
    update();
}

void SnapCoveAnnotationItem::setBackgroundImage(const QImage& image)
{
    snapCoveBackgroundImage_ = image;
}

void SnapCoveAnnotationItem::setPreviewMode(bool preview)
{
    if (snapCovePreviewMode_ == preview)
    {
        return;
    }
    snapCovePreviewMode_ = preview;
    update();
}

bool SnapCoveAnnotationItem::supportsTextEditing() const
{
    return false;
}

bool SnapCoveAnnotationItem::isEditing() const
{
    return snapCoveEditing_;
}

void SnapCoveAnnotationItem::setEditing(bool editing)
{
    snapCoveEditing_ = editing;
    update();
}

void SnapCoveAnnotationItem::setTextContent(const QString& text)
{
    Q_UNUSED(text)
}

QString SnapCoveAnnotationItem::textContent() const
{
    return {};
}

bool SnapCoveAnnotationItem::hasVertexHandles() const
{
    return false;
}

QVector<QPointF> SnapCoveAnnotationItem::vertexHandles() const
{
    return {};
}

void SnapCoveAnnotationItem::moveVertexHandle(int index, const QPointF& point)
{
    Q_UNUSED(index)
    Q_UNUSED(point)
}

bool SnapCoveAnnotationItem::supportsMagnifierZoom() const
{
    return false;
}

qreal SnapCoveAnnotationItem::magnifierZoom() const
{
    return 1.0;
}

void SnapCoveAnnotationItem::setMagnifierZoom(qreal zoom)
{
    Q_UNUSED(zoom)
}

QJsonObject SnapCoveAnnotationItem::toJson() const
{
    QJsonObject object;
    object.insert(QStringLiteral("type"), typeId());
    object.insert(QStringLiteral("z"), zValue());
    object.insert(QStringLiteral("style"), snapCoveStyle_.toJson());
    return object;
}

void SnapCoveAnnotationItem::fromJson(const QJsonObject& object)
{
    setStyle(SnapCoveAnnotationStyle::fromJson(object.value(QStringLiteral("style")).toObject()));
    const qreal z = object.value(QStringLiteral("z")).toDouble(zValue());
    if (qIsFinite(z))
    {
        setZValue(z);
    }
}

QJsonArray SnapCoveAnnotationItem::rectToJson(const QRectF& rect)
{
    QJsonArray array;
    array.append(rect.x());
    array.append(rect.y());
    array.append(rect.width());
    array.append(rect.height());
    return array;
}

QRectF SnapCoveAnnotationItem::rectFromJson(const QJsonValue& value)
{
    const QJsonArray array = value.toArray();
    if (array.size() != 4)
    {
        return {};
    }
    const qreal x = array.at(0).toDouble();
    const qreal y = array.at(1).toDouble();
    const qreal width = array.at(2).toDouble();
    const qreal height = array.at(3).toDouble();
    if (!qIsFinite(x) || !qIsFinite(y) || !qIsFinite(width) || !qIsFinite(height) || width <= 0.0 ||
        height <= 0.0)
    {
        return {};
    }
    return QRectF(x, y, width, height).normalized();
}

QJsonArray SnapCoveAnnotationItem::pointsToJson(const QVector<QPointF>& points)
{
    QJsonArray array;
    for (const QPointF& point : points)
    {
        QJsonArray coordinates;
        coordinates.append(point.x());
        coordinates.append(point.y());
        array.append(coordinates);
    }
    return array;
}

QVector<QPointF> SnapCoveAnnotationItem::pointsFromJson(const QJsonValue& value)
{
    QVector<QPointF> points;
    const QJsonArray array = value.toArray();
    points.reserve(array.size());
    for (const QJsonValue& entry : array)
    {
        const QJsonArray coordinates = entry.toArray();
        if (coordinates.size() == 2)
        {
            const qreal x = coordinates.at(0).toDouble();
            const qreal y = coordinates.at(1).toDouble();
            if (!qIsFinite(x) || !qIsFinite(y))
            {
                continue;
            }
            points.append(QPointF(x, y));
        }
    }
    return points;
}

void SnapCoveAnnotationItem::paintSelectionOutline(QPainter* painter) const
{
    if (!isSelected() || !painter)
    {
        return;
    }
    QPen pen(QColor(59, 130, 246));
    pen.setWidthF(0.0);
    pen.setStyle(Qt::DashLine);
    painter->setPen(pen);
    painter->setBrush(Qt::NoBrush);
    painter->drawRect(geometryRect());
}

}
