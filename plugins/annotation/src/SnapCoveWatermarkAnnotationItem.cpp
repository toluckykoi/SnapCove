// @Author      ：幸运锦鲤
// @Time        : 2026-11-22
// @version     : C++
// @Update time : 2026-12-23
// @Description : 水印标注图元实现

#include <snapcove/SnapCoveWatermarkAnnotationItem.h>

#include <QFont>
#include <QFontMetricsF>
#include <QPainter>
#include <QPen>
#include <QPolygonF>
#include <QTransform>

#include <algorithm>
#include <cmath>

namespace snapcove
{

namespace
{

constexpr qreal snapCoveWatermarkAngle = -30.0;
constexpr qreal snapCoveWatermarkColumnFactor = 0.45;
constexpr qreal snapCoveWatermarkRowFactor = 2.2;

}

SnapCoveWatermarkAnnotationItem::SnapCoveWatermarkAnnotationItem()
    : snapCoveText_(QStringLiteral("仅供内部使用"))
{
}

QString SnapCoveWatermarkAnnotationItem::typeId() const
{
    return QStringLiteral("snapcove.annotation.watermark");
}

QRectF SnapCoveWatermarkAnnotationItem::geometryRect() const
{
    return snapCoveRect_;
}

void SnapCoveWatermarkAnnotationItem::setGeometryRect(const QRectF& rect)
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

bool SnapCoveWatermarkAnnotationItem::hitTest(const QPointF& point, qreal tolerance) const
{
    return snapCoveRect_.normalized()
        .adjusted(-tolerance, -tolerance, tolerance, tolerance)
        .contains(point);
}

bool SnapCoveWatermarkAnnotationItem::supportsTextEditing() const
{
    return true;
}

void SnapCoveWatermarkAnnotationItem::setTextContent(const QString& text)
{
    if (snapCoveText_ == text)
    {
        return;
    }
    snapCoveText_ = text;
    update();
}

QString SnapCoveWatermarkAnnotationItem::textContent() const
{
    return snapCoveText_;
}

QRectF SnapCoveWatermarkAnnotationItem::boundingRect() const
{
    return snapCoveRect_.normalized().adjusted(-2.0, -2.0, 2.0, 2.0);
}

void SnapCoveWatermarkAnnotationItem::paint(QPainter* painter,
                                            const QStyleOptionGraphicsItem* option, QWidget* widget)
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

    if (snapCovePreviewMode_ || snapCoveEditing_)
    {
        painter->save();
        painter->setRenderHint(QPainter::Antialiasing, true);
        painter->setPen(QPen(QColor(59, 130, 246, 180), 0.0, Qt::DashLine));
        painter->setBrush(QColor(59, 130, 246, 40));
        painter->drawRect(rect);
        painter->restore();
        return;
    }
    if (snapCoveText_.isEmpty())
    {
        return;
    }

    QFont font(style().fontFamily);
    font.setPixelSize(std::max(1, int(std::lround(style().fontSize))));
    font.setBold(style().bold);
    font.setItalic(style().italic);

    const QFontMetricsF metrics(font);
    const qreal textWidth = metrics.horizontalAdvance(snapCoveText_);
    const qreal textHeight = metrics.height();
    if (textWidth <= 0.0 || textHeight <= 0.0)
    {
        return;
    }

    const qreal columnGap =
        textWidth + std::max<qreal>(8.0, textWidth * snapCoveWatermarkColumnFactor);
    const qreal rowGap = std::max<qreal>(8.0, textHeight * snapCoveWatermarkRowFactor);
    const qreal radius =
        std::hypot(rect.width(), rect.height()) / 2.0 + std::max(columnGap, rowGap);

    QColor color = style().strokeColor;
    if (!color.isValid())
    {
        color = QColor(120, 120, 128);
    }
    Q_UNUSED(style().opacity)

    painter->save();
    painter->setClipRect(rect);
    const QRectF clipBounds = painter->clipBoundingRect();
    painter->setRenderHint(QPainter::Antialiasing, true);
    painter->setRenderHint(QPainter::TextAntialiasing, true);
    painter->translate(rect.center());
    painter->rotate(snapCoveWatermarkAngle);
    painter->setFont(font);
    painter->setPen(color);

    const QTransform toLocal = painter->transform().inverted();
    QPolygonF clipCorners;
    clipCorners << clipBounds.topLeft() << clipBounds.topRight() << clipBounds.bottomRight()
                << clipBounds.bottomLeft();
    const QRectF visible = toLocal.map(clipCorners).boundingRect();

    const int rowMin = std::max(0, int(std::ceil((visible.top() + radius) / rowGap)));
    const int rowMax = std::min(int(std::floor((visible.bottom() + radius) / rowGap)),
                                int(std::floor((radius * 2.0) / rowGap)));
    for (int row = rowMin; row <= rowMax; ++row)
    {
        const qreal y = -radius + row * rowGap;
        const qreal halfChord = std::sqrt(std::max(0.0, radius * radius - y * y));
        const qreal offset = (row % 2 == 0) ? 0.0 : -columnGap / 2.0;
        const qreal xStart =
            std::max(-halfChord, std::max(-radius + offset, visible.left() - textWidth));
        const qreal xEnd = std::min(halfChord, std::min(radius, visible.right() + textWidth));
        if (xEnd < xStart)
        {
            continue;
        }
        const int columnMin = int(std::ceil((xStart + radius - offset) / columnGap));
        const int columnMax = int(std::floor((xEnd + radius - offset) / columnGap));
        for (int column = columnMin; column <= columnMax; ++column)
        {
            painter->drawText(QPointF(-radius + offset + column * columnGap, y), snapCoveText_);
        }
    }
    painter->restore();
}

QJsonObject SnapCoveWatermarkAnnotationItem::toJson() const
{
    QJsonObject object = SnapCoveAnnotationItem::toJson();
    object.insert(QStringLiteral("geometry"), rectToJson(snapCoveRect_));
    object.insert(QStringLiteral("text"), snapCoveText_);
    return object;
}

void SnapCoveWatermarkAnnotationItem::fromJson(const QJsonObject& object)
{
    SnapCoveAnnotationItem::fromJson(object);
    prepareGeometryChange();
    snapCoveRect_ = rectFromJson(object.value(QStringLiteral("geometry"))).normalized();
    if (object.contains(QStringLiteral("text")))
    {
        snapCoveText_ = object.value(QStringLiteral("text")).toString();
    }
    update();
}

}
