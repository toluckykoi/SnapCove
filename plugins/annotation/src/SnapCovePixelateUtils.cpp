// @Author      ：幸运锦鲤
// @Time        : 2026-11-30
// @version     : C++
// @Update time : 2026-12-23
// @Description : 马赛克模糊处理工具实现

#include "SnapCovePixelateUtils.h"

#include <algorithm>
#include <cstddef>
#include <vector>

namespace snapcove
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
