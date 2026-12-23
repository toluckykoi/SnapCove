// @Author      ：幸运锦鲤
// @Time        : 2026-11-12
// @version     : C++
// @Update time : 2026-12-23
// @Description : 逻辑坐标与物理坐标映射实现

#include <snapcove/SnapCoveCoordinateMapper.h>

#include <QPainter>

#include <algorithm>

namespace snapcove
{

QRect SnapCoveCoordinateMapper::screenIntersection(const QRect& selectionPhysical,
                                                   const SnapCoveScreenInfo& screen)
{
    if (selectionPhysical.isEmpty() || screen.geometryPx.isEmpty())
    {
        return {};
    }
    return selectionPhysical.intersected(screen.geometryPx);
}

QImage SnapCoveCoordinateMapper::composeSelection(const QVector<SnapCoveCaptureFrame>& frames,
                                                  const QRect& selectionPhysical,
                                                  QStringList* usedBackends, QString* error)
{
    if (selectionPhysical.isEmpty())
    {
        if (error)
        {
            *error = QStringLiteral("选区为空");
        }
        return {};
    }

    if (frames.size() == 1)
    {
        const SnapCoveCaptureFrame& frame = frames.first();
        const QRect screenPx = frame.screen.geometryPx;
        if (!frame.image.isNull() && !screenPx.isEmpty() && screenPx.contains(selectionPhysical) &&
            frame.image.size() == screenPx.size())
        {
            const QRect local = selectionPhysical.translated(-screenPx.topLeft());
            QImage cropped = local == frame.image.rect() ? frame.image : frame.image.copy(local);
            if (!qFuzzyCompare(cropped.devicePixelRatioF(), 1.0))
            {
                cropped.setDevicePixelRatio(1.0);
            }
            if (usedBackends && !frame.backendId.isEmpty())
            {
                *usedBackends = QStringList{frame.backendId};
            }
            return cropped;
        }
    }

    QImage output(selectionPhysical.size(), QImage::Format_ARGB32_Premultiplied);
    if (output.isNull())
    {
        if (error)
        {
            *error = QStringLiteral("无法分配选区图像 %1x%2")
                         .arg(selectionPhysical.width())
                         .arg(selectionPhysical.height());
        }
        return {};
    }
    output.fill(Qt::transparent);
    output.setDevicePixelRatio(1.0);

    bool coveredAny = false;
    QStringList backends;
    QPainter painter(&output);
    painter.setRenderHint(QPainter::SmoothPixmapTransform, false);

    for (const SnapCoveCaptureFrame& frame : frames)
    {
        if (frame.image.isNull())
        {
            continue;
        }
        const QRect intersection = screenIntersection(selectionPhysical, frame.screen);
        if (intersection.isEmpty())
        {
            continue;
        }

        const QRect screenPx = frame.screen.geometryPx;
        if (screenPx.isEmpty())
        {
            continue;
        }

        const QRect localPhysical = intersection.translated(-screenPx.topLeft());
        const qreal scaleX = qreal(frame.image.width()) / qreal(screenPx.width());
        const qreal scaleY = qreal(frame.image.height()) / qreal(screenPx.height());
        if (!qFuzzyCompare(scaleX, 1.0) || !qFuzzyCompare(scaleY, 1.0))
        {
            painter.setRenderHint(QPainter::SmoothPixmapTransform, true);
            const QRectF source(localPhysical.x() * scaleX, localPhysical.y() * scaleY,
                                localPhysical.width() * scaleX, localPhysical.height() * scaleY);
            const QRect target = intersection.translated(-selectionPhysical.topLeft());
            painter.drawImage(QRectF(target), frame.image, source);
            painter.setRenderHint(QPainter::SmoothPixmapTransform, false);
        }
        else
        {
            const QPoint target = intersection.topLeft() - selectionPhysical.topLeft();
            painter.drawImage(target, frame.image, localPhysical);
        }

        coveredAny = true;
        if (!frame.backendId.isEmpty() && !backends.contains(frame.backendId))
        {
            backends.append(frame.backendId);
        }
    }

    painter.end();

    if (!coveredAny)
    {
        if (error)
        {
            *error = QStringLiteral("选区未覆盖任何屏幕");
        }
        return {};
    }

    if (usedBackends)
    {
        *usedBackends = backends;
    }
    return output;
}

QImage SnapCoveCoordinateMapper::composeDesktop(const QVector<SnapCoveCaptureFrame>& frames,
                                                QRect* geometryPhysical, QString* error)
{
    QRect bounds;
    for (const SnapCoveCaptureFrame& frame : frames)
    {
        if (frame.image.isNull() || frame.screen.geometryPx.isEmpty())
        {
            continue;
        }
        bounds = bounds.isNull() ? frame.screen.geometryPx : bounds.united(frame.screen.geometryPx);
    }
    if (bounds.isEmpty())
    {
        if (error)
        {
            *error = QStringLiteral("没有可合成的桌面冻结帧");
        }
        return {};
    }
    if (geometryPhysical)
    {
        *geometryPhysical = bounds;
    }

    if (frames.size() == 1)
    {
        const SnapCoveCaptureFrame& frame = frames.first();
        if (!frame.image.isNull() && frame.screen.geometryPx == bounds &&
            frame.image.size() == bounds.size())
        {
            QImage direct = frame.image;
            if (!qFuzzyCompare(direct.devicePixelRatioF(), 1.0))
            {
                direct.setDevicePixelRatio(1.0);
            }
            return direct;
        }
    }

    QImage output(bounds.size(), QImage::Format_ARGB32_Premultiplied);
    if (output.isNull())
    {
        if (error)
        {
            *error =
                QStringLiteral("无法分配桌面图像 %1x%2").arg(bounds.width()).arg(bounds.height());
        }
        return {};
    }
    output.fill(Qt::transparent);
    output.setDevicePixelRatio(1.0);

    QPainter painter(&output);
    painter.setRenderHint(QPainter::SmoothPixmapTransform, false);
    for (const SnapCoveCaptureFrame& frame : frames)
    {
        if (frame.image.isNull() || frame.screen.geometryPx.isEmpty())
        {
            continue;
        }
        const QRect target = frame.screen.geometryPx.translated(-bounds.topLeft());
        if (frame.image.size() == frame.screen.geometryPx.size())
        {
            painter.drawImage(target.topLeft(), frame.image);
        }
        else
        {
            painter.setRenderHint(QPainter::SmoothPixmapTransform, true);
            painter.drawImage(QRectF(target), frame.image);
            painter.setRenderHint(QPainter::SmoothPixmapTransform, false);
        }
    }
    painter.end();
    return output;
}

QImage SnapCoveCoordinateMapper::cropWindowCapture(const SnapCoveWindowCaptureResult& capture,
                                                   const QRect& selectionPhysical, QString* error)
{
    if (!capture.isOk() || capture.framePhysical.isEmpty())
    {
        if (error)
        {
            *error = capture.error.isEmpty() ? QStringLiteral("窗口采集结果为空") : capture.error;
        }
        return {};
    }
    if (selectionPhysical.isEmpty())
    {
        if (error)
        {
            *error = QStringLiteral("选区为空");
        }
        return {};
    }
    if (!capture.framePhysical.contains(selectionPhysical))
    {
        if (error)
        {
            *error = QStringLiteral("选区超出窗口采集范围");
        }
        return {};
    }

    QImage source = capture.image;
    if (source.size() != capture.framePhysical.size())
    {
        source = source.scaled(capture.framePhysical.size(), Qt::IgnoreAspectRatio,
                               Qt::SmoothTransformation);
    }
    if (source.isNull())
    {
        if (error)
        {
            *error = QStringLiteral("窗口采集图像缩放失败");
        }
        return {};
    }

    const QRect local = selectionPhysical.translated(-capture.framePhysical.topLeft());
    QImage cropped = source.copy(local);
    if (cropped.isNull() || cropped.size() != selectionPhysical.size())
    {
        if (error)
        {
            *error = QStringLiteral("窗口采集选区裁剪失败");
        }
        return {};
    }
    cropped.setDevicePixelRatio(1.0);
    return cropped;
}

int SnapCoveCoordinateMapper::screenIndexAt(const QVector<SnapCoveScreenInfo>& screens,
                                            const QPoint& physicalPoint)
{
    for (int index = 0; index < screens.size(); ++index)
    {
        if (screens[index].geometryPx.contains(physicalPoint))
        {
            return index;
        }
    }
    return -1;
}

QPoint SnapCoveCoordinateMapper::clampToVirtualDesktop(const QVector<SnapCoveScreenInfo>& screens,
                                                       const QPoint& physicalPoint)
{
    if (screens.isEmpty())
    {
        return physicalPoint;
    }

    QRect bounds;
    for (const SnapCoveScreenInfo& screen : screens)
    {
        bounds = bounds.isNull() ? screen.geometryPx : bounds.united(screen.geometryPx);
    }
    if (bounds.isEmpty())
    {
        return physicalPoint;
    }

    QPoint result = physicalPoint;
    result.setX(std::clamp(result.x(), bounds.left(), bounds.right()));
    result.setY(std::clamp(result.y(), bounds.top(), bounds.bottom()));
    return result;
}

}
