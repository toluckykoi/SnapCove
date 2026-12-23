// @Author      ：幸运锦鲤
// @Time        : 2026-11-30
// @version     : C++
// @Update time : 2026-12-23
// @Description : 历史记录桌面预览图合成实现

#include <snapcove/SnapCoveHistoryPreview.h>

#include <QPainter>
#include <QPen>
#include <QRegion>

#include <algorithm>

namespace snapcove
{

namespace
{

constexpr int snapCovePreviewDimAlpha = 130;

qreal snapCovePreviewBorderWidth(const QSize& size)
{
    const int shortest = std::min(size.width(), size.height());
    return std::max<qreal>(1.0, qreal(shortest) / 180.0);
}

}

QImage snapCoveComposeDesktopHistoryPreview(const QImage& desktopImage, const QRect& selectionRect,
                                            const QSize& maxSize)
{
    if (desktopImage.isNull())
    {
        return {};
    }

    QImage canvas = desktopImage;
    QRect selection = selectionRect.normalized();
    if (maxSize.isValid() && canvas.size() != maxSize)
    {
        const QSize scaled = canvas.size().scaled(maxSize, Qt::KeepAspectRatio);
        if (scaled.isEmpty())
        {
            return canvas;
        }
        if (scaled != canvas.size())
        {
            const qreal scaleX = qreal(scaled.width()) / qreal(canvas.width());
            const qreal scaleY = qreal(scaled.height()) / qreal(canvas.height());
            if (!selection.isEmpty())
            {
                selection =
                    QRect(QPoint(qRound(selection.x() * scaleX), qRound(selection.y() * scaleY)),
                          QSize(std::max(1, qRound(selection.width() * scaleX)),
                                std::max(1, qRound(selection.height() * scaleY))));
            }
            canvas = canvas.scaled(scaled, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
        }
    }

    selection = selection.intersected(QRect(QPoint(0, 0), canvas.size()));
    if (selection.isEmpty())
    {
        return canvas;
    }

    if (canvas.format() != QImage::Format_ARGB32_Premultiplied &&
        canvas.format() != QImage::Format_RGB32)
    {
        canvas = canvas.convertToFormat(QImage::Format_ARGB32_Premultiplied);
    }

    QPainter painter(&canvas);
    painter.setRenderHint(QPainter::Antialiasing, false);
    painter.setRenderHint(QPainter::SmoothPixmapTransform, false);

    QRegion outside(QRect(QPoint(0, 0), canvas.size()));
    outside -= QRegion(selection);
    if (!outside.isEmpty())
    {
        painter.setClipRegion(outside);
        painter.fillRect(canvas.rect(), QColor(0, 0, 0, snapCovePreviewDimAlpha));
        painter.setClipping(false);
    }

    const qreal width = snapCovePreviewBorderWidth(canvas.size());
    const qreal outward = width / 2.0 + 1.0;
    const QRectF frame = QRectF(selection).adjusted(-outward, -outward, -outward, -outward);
    painter.setBrush(Qt::NoBrush);
    QPen shadow(QColor(0, 0, 0, 170));
    shadow.setWidthF(width);
    shadow.setJoinStyle(Qt::MiterJoin);
    painter.setPen(shadow);
    painter.drawRect(frame);

    QPen border(QColor(255, 255, 255, 235));
    border.setWidthF(width);
    border.setStyle(Qt::DashLine);
    border.setDashPattern({4.0, 3.0});
    border.setJoinStyle(Qt::MiterJoin);
    painter.setPen(border);
    painter.drawRect(frame);
    painter.end();

    return canvas;
}

}
