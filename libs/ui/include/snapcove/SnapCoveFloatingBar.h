// @Author      ：幸运锦鲤
// @Time        : 2026-11-24
// @version     : C++
// @Update time : 2026-12-23
// @Description : 浮动工具栏绘制辅助

#pragma once

#include <snapcove/SnapCoveUiTheme.h>

#include <QColor>
#include <QPainter>
#include <QRectF>

namespace snapcove
{

inline constexpr int snapCoveFloatingBarRadius = 10;
inline constexpr int snapCoveFloatingBarPadding = 4;
inline constexpr qreal snapCoveFloatingBarShadowBottom = 5.0;
inline constexpr qreal snapCoveFloatingBarShadowOffset = 2.0;

inline QColor snapCoveFloatingBarShadowColor(const SnapCoveUiTheme& theme)
{
    return QColor(0, 0, 0, theme.dark ? 90 : 45);
}

inline void snapCovePaintFloatingBar(QPainter& painter, const QRectF& bounds,
                                     const QColor& background, const QColor& border,
                                     const QColor& shadowColor,
                                     qreal radius = snapCoveFloatingBarRadius,
                                     qreal shadowBottom = snapCoveFloatingBarShadowBottom,
                                     qreal shadowOffset = snapCoveFloatingBarShadowOffset)
{
    painter.save();
    painter.setRenderHint(QPainter::Antialiasing, true);

    const QRectF body(bounds.left(), bounds.top(), bounds.width(), bounds.height() - shadowBottom);

    if (shadowColor.alpha() > 0)
    {
        constexpr int layers = 6;
        for (int i = layers; i >= 1; --i)
        {
            const qreal t = qreal(i) / qreal(layers + 2);
            painter.setPen(Qt::NoPen);
            painter.setBrush(QColor(shadowColor.red(), shadowColor.green(), shadowColor.blue(),
                                    int(qRound(shadowColor.alpha() * (1.0 - t)))));
            painter.drawRoundedRect(body.translated(0.0, shadowOffset * 2.0 * t), radius, radius);
        }
    }

    painter.setPen(QPen(border, 1.0));
    painter.setBrush(background);
    painter.drawRoundedRect(body.adjusted(0.5, 0.5, -0.5, -0.5), radius, radius);
    painter.restore();
}

}
