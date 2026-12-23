// @Author      ：幸运锦鲤
// @Time        : 2026-11-30
// @version     : C++
// @Update time : 2026-12-23
// @Description : 路径马赛克标注图元实现

#include <snapcove/SnapCovePathPixelateAnnotationItem.h>

#include "SnapCovePixelateUtils.h"

#include <QLineF>
#include <QPainter>
#include <QPainterPath>
#include <QPainterPathStroker>
#include <QPen>

#include <algorithm>

namespace snapcove
{

SnapCovePathPixelateAnnotationItem::SnapCovePathPixelateAnnotationItem(Mode mode)
    : snapCoveMode_(mode)
{
}

SnapCovePathPixelateAnnotationItem::Mode SnapCovePathPixelateAnnotationItem::mode() const
{
    return snapCoveMode_;
}

void SnapCovePathPixelateAnnotationItem::appendPoint(const QPointF& point)
{
    if (!snapCovePoints_.isEmpty() && QLineF(snapCovePoints_.last(), point).length() < 0.75)
    {
        return;
    }
    prepareGeometryChange();
    snapCovePoints_.append(point);
    snapCoveInvalidatePathCaches();
    snapCoveCacheDirty_ = true;
    update();
}

void SnapCovePathPixelateAnnotationItem::setPoints(const QVector<QPointF>& points)
{
    prepareGeometryChange();
    snapCovePoints_ = points;
    snapCoveInvalidatePathCaches();
    snapCoveCacheDirty_ = true;
    update();
}

const QVector<QPointF>& SnapCovePathPixelateAnnotationItem::points() const
{
    return snapCovePoints_;
}

QString SnapCovePathPixelateAnnotationItem::typeId() const
{
    switch (snapCoveMode_)
    {
    case Mode::PixelEraser:
        return QStringLiteral("snapcove.annotation.pixelEraser");
    case Mode::BlurPath:
        return QStringLiteral("snapcove.annotation.brushBlur");
    case Mode::MosaicPath:
        break;
    }
    return QStringLiteral("snapcove.annotation.pathMosaic");
}

QRectF SnapCovePathPixelateAnnotationItem::geometryRect() const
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

void SnapCovePathPixelateAnnotationItem::setGeometryRect(const QRectF& rect)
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
    snapCoveInvalidatePathCaches();
    if (!snapCoveGeometryInteractive_)
    {
        snapCoveCacheDirty_ = true;
    }
    update();
}

void SnapCovePathPixelateAnnotationItem::setGeometryInteractive(bool interactive)
{
    if (snapCoveGeometryInteractive_ == interactive)
    {
        return;
    }
    snapCoveGeometryInteractive_ = interactive;
    if (interactive && snapCoveCacheDirty_)
    {
        snapCoveRegenerate();
    }
    else if (!interactive)
    {
        snapCoveCacheDirty_ = true;
        update();
    }
}

void SnapCovePathPixelateAnnotationItem::setStyle(const SnapCoveAnnotationStyle& style)
{
    if (style.strokeWidth != snapCoveStyle_.strokeWidth)
    {
        snapCoveInvalidatePathCaches();
    }
    if (!qFuzzyCompare(style.strokeWidth + 1.0, snapCoveStyle_.strokeWidth + 1.0) ||
        style.mosaicBlockSize != snapCoveStyle_.mosaicBlockSize ||
        style.blurRadius != snapCoveStyle_.blurRadius)
    {
        snapCoveCacheDirty_ = true;
    }
    SnapCoveAnnotationItem::setStyle(style);
}

void SnapCovePathPixelateAnnotationItem::setBackgroundImage(const QImage& image)
{
    SnapCoveAnnotationItem::setBackgroundImage(image);
    snapCoveCacheDirty_ = true;
    update();
}

void SnapCovePathPixelateAnnotationItem::setPreviewMode(bool preview)
{
    SnapCoveAnnotationItem::setPreviewMode(preview);
    if (!preview)
    {
        snapCoveCacheDirty_ = true;
        update();
    }
}

qreal SnapCovePathPixelateAnnotationItem::snapCoveBrushWidth() const
{
    const qreal minimum = snapCoveMode_ == Mode::PixelEraser ? 6.0 : 2.0;
    return std::clamp<qreal>(style().strokeWidth, minimum, 160.0);
}

QPainterPath SnapCovePathPixelateAnnotationItem::snapCoveBuildCenterPath() const
{
    QPainterPath path;
    if (snapCovePoints_.isEmpty())
    {
        return path;
    }
    path.moveTo(snapCovePoints_.first());
    if (snapCovePoints_.size() == 1)
    {
        path.lineTo(snapCovePoints_.first());
        return path;
    }
    for (int index = 1; index < snapCovePoints_.size(); ++index)
    {
        const QPointF& previous = snapCovePoints_.at(index - 1);
        const QPointF& current = snapCovePoints_.at(index);
        path.quadTo(previous, (previous + current) / 2.0);
    }
    path.lineTo(snapCovePoints_.last());
    return path;
}

const QPainterPath& SnapCovePathPixelateAnnotationItem::snapCoveCenterPath() const
{
    snapCoveEnsurePathCaches();
    return snapCoveCenterPathCache_;
}

const QPainterPath& SnapCovePathPixelateAnnotationItem::snapCoveBrushPath() const
{
    snapCoveEnsurePathCaches();
    return snapCoveBrushPathCache_;
}

void SnapCovePathPixelateAnnotationItem::snapCoveEnsurePathCaches() const
{
    if (snapCovePathCachesValid_)
    {
        return;
    }

    snapCoveCenterPathCache_ = snapCoveBuildCenterPath();
    if (snapCovePoints_.isEmpty())
    {
        snapCoveBrushPathCache_ = QPainterPath();
        snapCoveBoundsCache_ = QRectF();
        snapCovePathCachesValid_ = true;
        return;
    }

    QPainterPathStroker stroker;
    stroker.setWidth(snapCoveBrushWidth());
    stroker.setCapStyle(Qt::RoundCap);
    stroker.setJoinStyle(Qt::RoundJoin);
    snapCoveBrushPathCache_ = stroker.createStroke(snapCoveCenterPathCache_);

    const QRectF rect = geometryRect();
    if (rect.isNull())
    {
        snapCoveBoundsCache_ = QRectF();
    }
    else
    {
        const qreal extent = snapCoveBrushWidth() / 2.0 + 2.0;
        snapCoveBoundsCache_ = rect.adjusted(-extent, -extent, extent, extent);
    }
    snapCovePathCachesValid_ = true;
}

void SnapCovePathPixelateAnnotationItem::snapCoveInvalidatePathCaches()
{
    snapCovePathCachesValid_ = false;
    snapCoveHitPathWidth_ = -1.0;
    snapCoveHitPathCache_ = QPainterPath();
}

QRectF SnapCovePathPixelateAnnotationItem::boundingRect() const
{
    snapCoveEnsurePathCaches();
    return snapCoveBoundsCache_;
}

QPainterPath SnapCovePathPixelateAnnotationItem::shape() const
{
    return snapCoveBrushPath();
}

void SnapCovePathPixelateAnnotationItem::snapCoveRegenerate()
{
    snapCoveCache_ = QImage();
    snapCoveCacheRect_ = QRect();
    snapCoveCacheDirty_ = false;

    if (snapCoveBackgroundImage_.isNull() || snapCovePoints_.isEmpty())
    {
        return;
    }
    const QRect region = snapCoveBrushPath().boundingRect().toAlignedRect().intersected(
        snapCoveBackgroundImage_.rect());
    if (region.isEmpty())
    {
        return;
    }
    QImage patch = snapCoveBackgroundImage_.copy(region);
    if (snapCoveMode_ == Mode::MosaicPath)
    {
        const int block = std::clamp(snapCoveStyle_.mosaicBlockSize, 2, 160);
        const QSize smallSize(std::max(1, region.width() / block),
                              std::max(1, region.height() / block));
        patch = patch.scaled(smallSize, Qt::IgnoreAspectRatio, Qt::SmoothTransformation)
                    .scaled(region.size(), Qt::IgnoreAspectRatio, Qt::FastTransformation);
    }
    else if (snapCoveMode_ == Mode::BlurPath)
    {
        patch = snapCoveBlurRegion(patch, std::clamp(snapCoveStyle_.blurRadius, 1, 60));
    }
    snapCoveCache_ = patch;
    snapCoveCacheRect_ = region;
}

void SnapCovePathPixelateAnnotationItem::paint(QPainter* painter,
                                               const QStyleOptionGraphicsItem* option,
                                               QWidget* widget)
{
    Q_UNUSED(option)
    Q_UNUSED(widget)
    if (!painter || snapCovePoints_.isEmpty())
    {
        return;
    }

    const QPainterPath& brush = snapCoveBrushPath();
    if (snapCovePreviewMode_)
    {
        painter->save();
        painter->setRenderHint(QPainter::Antialiasing, true);
        painter->setPen(QPen(QColor(59, 130, 246, 180), 0.0, Qt::DashLine));
        painter->setBrush(QColor(59, 130, 246, 40));
        painter->drawPath(brush);
        painter->restore();
        return;
    }

    if (snapCoveMode_ == Mode::PixelEraser)
    {
        if (snapCoveBackgroundImage_.isNull())
        {
            return;
        }
        painter->save();
        painter->setClipPath(brush);
        painter->drawImage(QPointF(0.0, 0.0), snapCoveBackgroundImage_);
        painter->restore();
        return;
    }

    if (snapCoveCacheDirty_)
    {
        snapCoveRegenerate();
    }
    if (snapCoveCache_.isNull() || snapCoveCacheRect_.isEmpty())
    {
        return;
    }
    painter->save();
    painter->setClipPath(brush);
    painter->setRenderHint(QPainter::SmoothPixmapTransform, snapCoveGeometryInteractive_);
    if (snapCoveGeometryInteractive_)
    {
        const QRectF target = brush.boundingRect().toAlignedRect();
        if (!target.isEmpty())
        {
            painter->drawImage(target, snapCoveCache_);
        }
    }
    else
    {
        painter->drawImage(QPointF(snapCoveCacheRect_.topLeft()), snapCoveCache_);
    }
    painter->restore();
}

bool SnapCovePathPixelateAnnotationItem::hitTest(const QPointF& point, qreal tolerance) const
{
    if (snapCovePoints_.isEmpty())
    {
        return false;
    }
    const qreal hitWidth = snapCoveBrushWidth() + tolerance * 2.0;
    if (hitWidth != snapCoveHitPathWidth_)
    {
        QPainterPathStroker stroker;
        stroker.setWidth(hitWidth);
        stroker.setCapStyle(Qt::RoundCap);
        stroker.setJoinStyle(Qt::RoundJoin);
        snapCoveHitPathCache_ = stroker.createStroke(snapCoveCenterPath());
        snapCoveHitPathWidth_ = hitWidth;
    }
    return snapCoveHitPathCache_.contains(point);
}

QJsonObject SnapCovePathPixelateAnnotationItem::toJson() const
{
    QJsonObject object = SnapCoveAnnotationItem::toJson();
    object.insert(QStringLiteral("points"), pointsToJson(snapCovePoints_));
    const auto modeName = [this]()
    {
        switch (snapCoveMode_)
        {
        case Mode::PixelEraser:
            return QStringLiteral("pixelEraser");
        case Mode::BlurPath:
            return QStringLiteral("brushBlur");
        case Mode::MosaicPath:
            break;
        }
        return QStringLiteral("pathMosaic");
    }();
    object.insert(QStringLiteral("mode"), modeName);
    return object;
}

void SnapCovePathPixelateAnnotationItem::fromJson(const QJsonObject& object)
{
    SnapCoveAnnotationItem::fromJson(object);
    prepareGeometryChange();
    snapCovePoints_ = pointsFromJson(object.value(QStringLiteral("points")));
    snapCoveInvalidatePathCaches();
    snapCoveCacheDirty_ = true;
    update();
}

}
