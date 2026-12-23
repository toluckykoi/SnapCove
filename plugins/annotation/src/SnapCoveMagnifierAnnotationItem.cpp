// @Author      ：幸运锦鲤
// @Time        : 2026-11-30
// @version     : C++
// @Update time : 2026-12-23
// @Description : 放大镜标注图元实现

#include <snapcove/SnapCoveMagnifierAnnotationItem.h>

#include <QFont>
#include <QPainter>
#include <QPainterPath>
#include <QPen>

#include <algorithm>
#include <cmath>

namespace snapcove
{

SnapCoveMagnifierAnnotationItem::SnapCoveMagnifierAnnotationItem() = default;

QString SnapCoveMagnifierAnnotationItem::typeId() const
{
    return QStringLiteral("snapcove.annotation.magnifier");
}

QRectF SnapCoveMagnifierAnnotationItem::geometryRect() const
{
    return snapCoveRect_;
}

void SnapCoveMagnifierAnnotationItem::setGeometryRect(const QRectF& rect)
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

bool SnapCoveMagnifierAnnotationItem::hitTest(const QPointF& point, qreal tolerance) const
{
    return snapCoveRect_.normalized()
        .adjusted(-tolerance, -tolerance, tolerance, tolerance)
        .contains(point);
}

qreal SnapCoveMagnifierAnnotationItem::snapCoveRadius() const
{
    const QRectF rect = snapCoveRect_.normalized();
    return std::clamp(std::min(rect.width(), rect.height()) * 0.14, 4.0, 18.0);
}

qreal SnapCoveMagnifierAnnotationItem::snapCoveBorderWidth() const
{
    return std::clamp<qreal>(style().strokeWidth, 1.0, 12.0);
}

QRectF SnapCoveMagnifierAnnotationItem::boundingRect() const
{
    const qreal extent = snapCoveBorderWidth() + 4.0;
    return snapCoveRect_.normalized().adjusted(-extent, -extent, extent, extent);
}

QPainterPath SnapCoveMagnifierAnnotationItem::shape() const
{
    QPainterPath path;
    const QRectF rect = snapCoveRect_.normalized();
    path.addRoundedRect(rect, snapCoveRadius(), snapCoveRadius());
    return path;
}

bool SnapCoveMagnifierAnnotationItem::supportsMagnifierZoom() const
{
    return true;
}

qreal SnapCoveMagnifierAnnotationItem::magnifierZoom() const
{
    return std::clamp<qreal>(style().magnifierScale, 1.0, 8.0);
}

void SnapCoveMagnifierAnnotationItem::setMagnifierZoom(qreal zoom)
{
    SnapCoveAnnotationStyle updated = style();
    updated.magnifierScale = std::clamp<qreal>(zoom, 1.0, 8.0);
    if (qFuzzyCompare(updated.magnifierScale + 1.0, style().magnifierScale + 1.0))
    {
        return;
    }
    setStyle(updated);
}

void SnapCoveMagnifierAnnotationItem::paint(QPainter* painter,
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

    const qreal radius = snapCoveRadius();
    const qreal border = snapCoveBorderWidth();
    const qreal zoom = magnifierZoom();
    QPainterPath clip;
    clip.addRoundedRect(rect, radius, radius);

    painter->save();
    painter->setRenderHint(QPainter::Antialiasing, true);
    painter->setClipPath(clip);

    if (snapCovePreviewMode_)
    {
        painter->fillRect(rect, QColor(59, 130, 246, 40));
    }
    else if (!snapCoveBackgroundImage_.isNull())
    {
        const QPointF center = rect.center();
        const QSizeF sourceSize(rect.width() / zoom, rect.height() / zoom);
        QRectF source(center.x() - sourceSize.width() / 2.0, center.y() - sourceSize.height() / 2.0,
                      sourceSize.width(), sourceSize.height());
        source = source.intersected(QRectF(snapCoveBackgroundImage_.rect()));
        if (!source.isEmpty())
        {
            painter->setRenderHint(QPainter::SmoothPixmapTransform, true);
            painter->drawImage(rect, snapCoveBackgroundImage_, source);
        }
    }
    else
    {
        painter->fillRect(rect, QColor(30, 32, 38, 180));
    }

    painter->setClipping(false);
    QPen inner(QColor(255, 255, 255, 90));
    inner.setWidthF(1.0);
    painter->setPen(inner);
    painter->setBrush(Qt::NoBrush);
    const QRectF innerRect = rect.adjusted(1.0, 1.0, -1.0, -1.0);
    painter->drawRoundedRect(innerRect, std::max<qreal>(0.0, radius - 1.0),
                             std::max<qreal>(0.0, radius - 1.0));

    QPen borderPen(style().strokeColor, border);
    borderPen.setJoinStyle(Qt::RoundJoin);
    painter->setPen(borderPen);
    painter->setBrush(Qt::NoBrush);
    painter->drawRoundedRect(
        rect.adjusted(border / 2.0, border / 2.0, -border / 2.0, -border / 2.0),
        std::max<qreal>(0.0, radius - border / 2.0), std::max<qreal>(0.0, radius - border / 2.0));

    if (!snapCovePreviewMode_ && rect.width() >= 56.0 && rect.height() >= 36.0)
    {
        const QString label = QStringLiteral("%1x").arg(QString::number(zoom, 'g', 3));
        QFont font(style().fontFamily);
        font.setPixelSize(std::clamp(int(std::lround(rect.height() * 0.16)), 9, 18));
        painter->setFont(font);
        const QFontMetricsF metrics(font);
        const qreal textWidth = metrics.horizontalAdvance(label) + 10.0;
        const qreal textHeight = metrics.height() + 4.0;
        const QRectF badge(rect.right() - textWidth - border - 4.0,
                           rect.bottom() - textHeight - border - 4.0, textWidth, textHeight);
        painter->setPen(Qt::NoPen);
        painter->setBrush(QColor(0, 0, 0, 120));
        painter->drawRoundedRect(badge, textHeight / 2.0, textHeight / 2.0);
        painter->setPen(QColor(255, 255, 255, 230));
        painter->drawText(badge, Qt::AlignCenter, label);
    }

    painter->restore();
}

QJsonObject SnapCoveMagnifierAnnotationItem::toJson() const
{
    QJsonObject object = SnapCoveAnnotationItem::toJson();
    object.insert(QStringLiteral("geometry"), rectToJson(snapCoveRect_));
    return object;
}

void SnapCoveMagnifierAnnotationItem::fromJson(const QJsonObject& object)
{
    SnapCoveAnnotationItem::fromJson(object);
    prepareGeometryChange();
    snapCoveRect_ = rectFromJson(object.value(QStringLiteral("geometry"))).normalized();
    update();
}

}
