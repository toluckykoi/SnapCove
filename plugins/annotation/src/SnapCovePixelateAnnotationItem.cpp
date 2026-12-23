// @Author      ：幸运锦鲤
// @Time        : 2026-11-12
// @version     : C++
// @Update time : 2026-12-23
// @Description : 区域马赛克标注图元实现

#include <snapcove/SnapCovePixelateAnnotationItem.h>

#include <QPainter>
#include <QPen>

#include <algorithm>
#include <cstddef>
#include <vector>

namespace snapcove
{

namespace
{

QImage snapCoveBoxBlur(QImage image, int radius)
{
    if (radius <= 0 || image.isNull())
    {
        return image;
    }
    image = image.convertToFormat(QImage::Format_ARGB32);
    const int width = image.width();
    const int height = image.height();
    if (width <= 1 || height <= 1)
    {
        return image;
    }

    QImage horizontal(width, height, QImage::Format_ARGB32);
    QImage vertical(width, height, QImage::Format_ARGB32);
    const int diameter = radius * 2 + 1;

    for (int y = 0; y < height; ++y)
    {
        const QRgb* source = reinterpret_cast<const QRgb*>(image.scanLine(y));
        QRgb* target = reinterpret_cast<QRgb*>(horizontal.scanLine(y));
        int red = 0;
        int green = 0;
        int blue = 0;
        int alpha = 0;
        for (int offset = -radius; offset <= radius; ++offset)
        {
            const QRgb pixel = source[std::clamp(offset, 0, width - 1)];
            red += qRed(pixel);
            green += qGreen(pixel);
            blue += qBlue(pixel);
            alpha += qAlpha(pixel);
        }
        for (int x = 0; x < width; ++x)
        {
            target[x] = qRgba(red / diameter, green / diameter, blue / diameter, alpha / diameter);
            const QRgb added = source[std::clamp(x + radius + 1, 0, width - 1)];
            const QRgb removed = source[std::clamp(x - radius, 0, width - 1)];
            red += qRed(added) - qRed(removed);
            green += qGreen(added) - qGreen(removed);
            blue += qBlue(added) - qBlue(removed);
            alpha += qAlpha(added) - qAlpha(removed);
        }
    }

    std::vector<const QRgb*> sourceRows(static_cast<std::size_t>(height));
    std::vector<QRgb*> targetRows(static_cast<std::size_t>(height));
    const qsizetype horizontalStride = horizontal.bytesPerLine();
    const uchar* horizontalBits = horizontal.constBits();
    for (int y = 0; y < height; ++y)
    {
        sourceRows[static_cast<std::size_t>(y)] = reinterpret_cast<const QRgb*>(
            horizontalBits + static_cast<qsizetype>(y) * horizontalStride);
        targetRows[static_cast<std::size_t>(y)] = reinterpret_cast<QRgb*>(vertical.scanLine(y));
    }
    for (int x = 0; x < width; ++x)
    {
        int red = 0;
        int green = 0;
        int blue = 0;
        int alpha = 0;
        for (int offset = -radius; offset <= radius; ++offset)
        {
            const QRgb pixel =
                sourceRows[static_cast<std::size_t>(std::clamp(offset, 0, height - 1))][x];
            red += qRed(pixel);
            green += qGreen(pixel);
            blue += qBlue(pixel);
            alpha += qAlpha(pixel);
        }
        for (int y = 0; y < height; ++y)
        {
            targetRows[static_cast<std::size_t>(y)][x] =
                qRgba(red / diameter, green / diameter, blue / diameter, alpha / diameter);
            const QRgb added =
                sourceRows[static_cast<std::size_t>(std::clamp(y + radius + 1, 0, height - 1))][x];
            const QRgb removed =
                sourceRows[static_cast<std::size_t>(std::clamp(y - radius, 0, height - 1))][x];
            red += qRed(added) - qRed(removed);
            green += qGreen(added) - qGreen(removed);
            blue += qBlue(added) - qBlue(removed);
            alpha += qAlpha(added) - qAlpha(removed);
        }
    }
    return vertical;
}

QImage snapCoveBlurRegion(const QImage& region, int radius)
{
    const int factor = std::max(1, radius / 2);
    QSize reducedSize(std::max(1, region.width() / factor), std::max(1, region.height() / factor));
    QImage reduced = region.scaled(reducedSize, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
    reduced = snapCoveBoxBlur(reduced, 2);
    reduced = snapCoveBoxBlur(reduced, 2);
    reduced = snapCoveBoxBlur(reduced, 2);
    return reduced.scaled(region.size(), Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
}

}

SnapCovePixelateAnnotationItem::SnapCovePixelateAnnotationItem(Mode mode) : snapCoveMode_(mode) {}

SnapCovePixelateAnnotationItem::Mode SnapCovePixelateAnnotationItem::mode() const
{
    return snapCoveMode_;
}

QString SnapCovePixelateAnnotationItem::typeId() const
{
    switch (snapCoveMode_)
    {
    case Mode::Blur:
        return QStringLiteral("snapcove.annotation.blur");
    case Mode::AutoMosaic:
        return QStringLiteral("snapcove.annotation.autoMosaic");
    case Mode::Erase:
        return QStringLiteral("snapcove.annotation.rectEraser");
    case Mode::Mosaic:
        break;
    }
    return QStringLiteral("snapcove.annotation.mosaic");
}

QRectF SnapCovePixelateAnnotationItem::geometryRect() const
{
    return snapCoveRect_;
}

void SnapCovePixelateAnnotationItem::setGeometryRect(const QRectF& rect)
{
    const QRectF normalized = rect.normalized();
    if (normalized == snapCoveRect_)
    {
        return;
    }
    prepareGeometryChange();
    snapCoveRect_ = normalized;
    if (!snapCoveGeometryInteractive_)
    {
        snapCoveCacheDirty_ = true;
    }
    update();
}

void SnapCovePixelateAnnotationItem::setGeometryInteractive(bool interactive)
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

void SnapCovePixelateAnnotationItem::setStyle(const SnapCoveAnnotationStyle& style)
{
    if (style.mosaicBlockSize != snapCoveStyle_.mosaicBlockSize ||
        style.blurRadius != snapCoveStyle_.blurRadius)
    {
        snapCoveCacheDirty_ = true;
    }
    SnapCoveAnnotationItem::setStyle(style);
}

void SnapCovePixelateAnnotationItem::setBackgroundImage(const QImage& image)
{
    SnapCoveAnnotationItem::setBackgroundImage(image);
    snapCoveCacheDirty_ = true;
    update();
}

void SnapCovePixelateAnnotationItem::setPreviewMode(bool preview)
{
    SnapCoveAnnotationItem::setPreviewMode(preview);
    if (!preview)
    {
        snapCoveCacheDirty_ = true;
        update();
    }
}

QRectF SnapCovePixelateAnnotationItem::boundingRect() const
{
    return snapCoveRect_.normalized().adjusted(-2.0, -2.0, 2.0, 2.0);
}

bool SnapCovePixelateAnnotationItem::hitTest(const QPointF& point, qreal tolerance) const
{
    return snapCoveRect_.normalized()
        .adjusted(-tolerance, -tolerance, tolerance, tolerance)
        .contains(point);
}

void SnapCovePixelateAnnotationItem::snapCoveRegenerate()
{
    snapCoveCache_ = QImage();
    snapCoveCacheRect_ = QRectF();
    snapCoveCacheDirty_ = false;

    if (snapCoveBackgroundImage_.isNull())
    {
        return;
    }
    QRect crop =
        snapCoveRect_.normalized().toAlignedRect().intersected(snapCoveBackgroundImage_.rect());
    if (snapCoveMode_ == Mode::Erase)
    {
        crop = crop.adjusted(-2, -2, 2, 2).intersected(snapCoveBackgroundImage_.rect());
    }
    if (crop.isEmpty())
    {
        return;
    }

    QImage region = snapCoveBackgroundImage_.copy(crop);
    if (snapCoveMode_ == Mode::Mosaic || snapCoveMode_ == Mode::AutoMosaic)
    {
        const int autoBlock = std::clamp(std::min(crop.width(), crop.height()) / 9, 4, 64);
        const int block =
            snapCoveMode_ == Mode::AutoMosaic
                ? std::clamp(std::max(autoBlock, snapCoveStyle_.mosaicBlockSize), 2, 160)
                : std::clamp(snapCoveStyle_.mosaicBlockSize, 2, 160);
        const QSize smallSize(std::max(1, crop.width() / block),
                              std::max(1, crop.height() / block));
        region = region.scaled(smallSize, Qt::IgnoreAspectRatio, Qt::SmoothTransformation)
                     .scaled(crop.size(), Qt::IgnoreAspectRatio, Qt::FastTransformation);
    }
    else if (snapCoveMode_ == Mode::Blur)
    {
        region = snapCoveBlurRegion(region, std::clamp(snapCoveStyle_.blurRadius, 1, 60));
    }

    snapCoveCache_ = region;
    snapCoveCacheRect_ = QRectF(crop);
}

void SnapCovePixelateAnnotationItem::paint(QPainter* painter,
                                           const QStyleOptionGraphicsItem* option, QWidget* widget)
{
    Q_UNUSED(option)
    Q_UNUSED(widget)
    if (!painter || snapCoveRect_.normalized().isEmpty())
    {
        return;
    }

    if (snapCovePreviewMode_)
    {
        painter->save();
        painter->setRenderHint(QPainter::Antialiasing, true);
        painter->setPen(QPen(QColor(59, 130, 246, 180), 0.0, Qt::DashLine));
        painter->setBrush(QColor(59, 130, 246, 40));
        painter->drawRect(snapCoveRect_.normalized());
        painter->restore();
        return;
    }

    if (snapCoveCacheDirty_)
    {
        snapCoveRegenerate();
    }
    if (snapCoveCache_.isNull())
    {
        return;
    }
    painter->save();
    painter->setRenderHint(QPainter::SmoothPixmapTransform, !snapCoveGeometryInteractive_);
    const QRectF target =
        snapCoveGeometryInteractive_ ? snapCoveRect_.normalized() : snapCoveCacheRect_;
    painter->drawImage(target, snapCoveCache_);
    painter->restore();
}

QJsonObject SnapCovePixelateAnnotationItem::toJson() const
{
    QJsonObject object = SnapCoveAnnotationItem::toJson();
    object.insert(QStringLiteral("geometry"), rectToJson(snapCoveRect_));
    QString mode = QStringLiteral("mosaic");
    switch (snapCoveMode_)
    {
    case Mode::Blur:
        mode = QStringLiteral("blur");
        break;
    case Mode::AutoMosaic:
        mode = QStringLiteral("autoMosaic");
        break;
    case Mode::Erase:
        mode = QStringLiteral("rectEraser");
        break;
    case Mode::Mosaic:
        break;
    }
    object.insert(QStringLiteral("mode"), mode);
    return object;
}

void SnapCovePixelateAnnotationItem::fromJson(const QJsonObject& object)
{
    SnapCoveAnnotationItem::fromJson(object);
    prepareGeometryChange();
    snapCoveRect_ = rectFromJson(object.value(QStringLiteral("geometry"))).normalized();
    snapCoveCacheDirty_ = true;
    update();
}

}
