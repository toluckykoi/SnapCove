// @Author      ：幸运锦鲤
// @Time        : 2026-11-12
// @version     : C++
// @Update time : 2026-12-23
// @Description : 序号标注图元实现

#include <snapcove/SnapCoveNumberAnnotationItem.h>

#include <QFont>
#include <QPainter>
#include <QPen>

#include <algorithm>
#include <cmath>

namespace snapcove
{

SnapCoveNumberAnnotationItem::SnapCoveNumberAnnotationItem() = default;

int SnapCoveNumberAnnotationItem::number() const
{
    return snapCoveNumber_;
}

void SnapCoveNumberAnnotationItem::setNumber(int number)
{
    if (snapCoveNumber_ == number)
    {
        return;
    }
    snapCoveNumber_ = std::max(1, number);
    update();
}

QString SnapCoveNumberAnnotationItem::typeId() const
{
    return QStringLiteral("snapcove.annotation.number");
}

QRectF SnapCoveNumberAnnotationItem::geometryRect() const
{
    return snapCoveRect_;
}

void SnapCoveNumberAnnotationItem::setGeometryRect(const QRectF& rect)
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

void SnapCoveNumberAnnotationItem::setStyle(const SnapCoveAnnotationStyle& style)
{
    const qreal previousSize = this->style().strokeWidth;
    SnapCoveAnnotationItem::setStyle(style);
    const qreal size = std::max<qreal>(8.0, style.strokeWidth);
    if (snapCoveRect_.isEmpty() || std::abs(size - previousSize) < 0.01)
    {
        return;
    }
    const QPointF center = snapCoveRect_.center();
    prepareGeometryChange();
    snapCoveRect_ = QRectF(center.x() - size / 2.0, center.y() - size / 2.0, size, size);
    update();
}

QRectF SnapCoveNumberAnnotationItem::boundingRect() const
{
    const qreal side = std::min(snapCoveRect_.width(), snapCoveRect_.height());
    const qreal extent = side > 0.0 ? std::max<qreal>(1.0, side * 0.04) + 2.0 : 3.0;
    return snapCoveRect_.normalized().adjusted(-extent, -extent, extent, extent);
}

bool SnapCoveNumberAnnotationItem::hitTest(const QPointF& point, qreal tolerance) const
{
    return snapCoveRect_.normalized()
        .adjusted(-tolerance, -tolerance, tolerance, tolerance)
        .contains(point);
}

void SnapCoveNumberAnnotationItem::paint(QPainter* painter, const QStyleOptionGraphicsItem* option,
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
    const qreal side = std::min(rect.width(), rect.height());
    if (side < 2.0)
    {
        return;
    }
    const QRectF badge(rect.center().x() - side / 2.0, rect.center().y() - side / 2.0, side, side);

    painter->save();
    painter->setRenderHint(QPainter::Antialiasing, true);

    const QColor background = style().fillEnabled ? style().fillColor : style().strokeColor;
    QPen border(style().strokeColor, std::max<qreal>(1.0, side * 0.04));
    painter->setPen(border);
    painter->setBrush(background);
    if (style().numberSquare)
    {
        painter->drawRoundedRect(badge, std::max<qreal>(2.0, side * 0.15),
                                 std::max<qreal>(2.0, side * 0.15));
    }
    else
    {
        painter->drawEllipse(badge);
    }

    QFont font(style().fontFamily);
    const qreal scaledSize = side * 0.48 * std::clamp<qreal>(style().fontSize / 24.0, 0.25, 2.0);
    font.setPixelSize(std::max(1, int(std::lround(std::min<qreal>(scaledSize, side * 0.82)))));
    font.setBold(style().bold);
    font.setItalic(style().italic);
    painter->setFont(font);
    painter->setPen(QColor(255, 255, 255));
    painter->drawText(badge, Qt::AlignCenter, QString::number(snapCoveNumber_));
    painter->restore();
}

QJsonObject SnapCoveNumberAnnotationItem::toJson() const
{
    QJsonObject object = SnapCoveAnnotationItem::toJson();
    object.insert(QStringLiteral("geometry"), rectToJson(snapCoveRect_));
    object.insert(QStringLiteral("number"), snapCoveNumber_);
    return object;
}

void SnapCoveNumberAnnotationItem::fromJson(const QJsonObject& object)
{
    SnapCoveAnnotationItem::fromJson(object);
    const QRectF loadedRect = rectFromJson(object.value(QStringLiteral("geometry"))).normalized();
    SnapCoveAnnotationStyle adjusted = style();
    if (adjusted.strokeWidth < 8.0)
    {
        const qreal side = std::min(loadedRect.width(), loadedRect.height());
        if (side >= 8.0)
        {
            adjusted.strokeWidth = side;
            setStyle(adjusted);
        }
    }
    prepareGeometryChange();
    snapCoveRect_ = loadedRect;
    const QJsonValue numberValue = object.value(QStringLiteral("number"));
    if (numberValue.isDouble())
    {
        const double number = numberValue.toDouble();
        if (number >= 1.0 && number < 1.0e9)
        {
            snapCoveNumber_ = std::max(1, int(std::llround(number)));
        }
    }
    update();
}

}
