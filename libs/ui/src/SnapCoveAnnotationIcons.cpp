// @Author      ：幸运锦鲤
// @Time        : 2026-11-12
// @version     : C++
// @Update time : 2026-12-23
// @Description : 标注图标与色块图标生成实现

#include <snapcove/SnapCoveAnnotationIcons.h>

#include <QConicalGradient>
#include <QFont>
#include <QFont>
#include <QGuiApplication>
#include <QPainter>
#include <QPainterPath>
#include <QPixmap>
#include <QPixmapCache>
#include <QPolygonF>
#include <QScreen>
#include <QTransform>

#include <cmath>

namespace snapcove
{

namespace
{
constexpr qreal snapCoveIconStrokeWidth = 1.8;

QPixmap snapCoveRenderAnnotationPixmap(const QString& name, const QColor& color, int pixelSize)
{
    pixelSize = qMax(8, pixelSize);
    QPixmap pixmap(pixelSize, pixelSize);
    pixmap.fill(Qt::transparent);
    QPainter painter(&pixmap);
    painter.setRenderHint(QPainter::Antialiasing, true);
    const qreal drawScale = qreal(pixelSize) / 24.0;
    painter.scale(drawScale, drawScale);

    QPen pen(color, snapCoveIconStrokeWidth);
    pen.setCapStyle(Qt::RoundCap);
    pen.setJoinStyle(Qt::RoundJoin);
    pen.setWidthF(snapCoveIconStrokeWidth);
    painter.setPen(pen);
    painter.setBrush(Qt::NoBrush);

    const auto withAlpha = [&color](int alpha)
    { return QColor(color.red(), color.green(), color.blue(), alpha); };

    if (name == QStringLiteral("select"))
    {
        QPainterPath path;
        path.moveTo(6.0, 3.5);
        path.lineTo(18.5, 11.0);
        path.lineTo(12.5, 12.5);
        path.lineTo(9.5, 19.5);
        path.closeSubpath();
        painter.setBrush(color);
        painter.setPen(Qt::NoPen);
        painter.drawPath(path);
    }
    else if (name == QStringLiteral("rect"))
    {
        painter.setBrush(withAlpha(26));
        painter.drawRoundedRect(QRectF(4.6, 5.6, 14.8, 12.8), 3.0, 3.0);
    }
    else if (name == QStringLiteral("ellipse"))
    {
        painter.setBrush(withAlpha(26));
        painter.drawEllipse(QRectF(4.6, 5.6, 14.8, 12.8));
    }
    else if (name == QStringLiteral("arrow"))
    {
        QPainterPath shaft;
        shaft.moveTo(5.4, 18.6);
        shaft.lineTo(17.8, 6.2);
        painter.drawPath(shaft);
        QPainterPath head;
        head.moveTo(10.8, 6.2);
        head.lineTo(17.8, 6.2);
        head.lineTo(17.8, 13.2);
        painter.drawPath(head);
    }
    else if (name == QStringLiteral("pen"))
    {
        painter.save();
        painter.translate(12.0, 12.0);
        painter.rotate(45.0);
        QPainterPath body;
        body.moveTo(-2.6, -8.2);
        body.lineTo(2.6, -8.2);
        body.lineTo(2.6, 3.4);
        body.lineTo(-2.6, 3.4);
        body.closeSubpath();
        painter.drawPath(body);
        QPainterPath tip;
        tip.moveTo(-2.6, 3.4);
        tip.lineTo(2.6, 3.4);
        tip.lineTo(0.0, 8.6);
        tip.closeSubpath();
        painter.drawPath(tip);
        painter.drawLine(QPointF(-2.6, -5.4), QPointF(2.6, -5.4));
        painter.restore();
    }
    else if (name == QStringLiteral("highlight"))
    {
        painter.save();
        painter.translate(12.0, 12.0);
        painter.rotate(45.0);
        QPen shaft(withAlpha(82), 5.5);
        shaft.setCapStyle(Qt::FlatCap);
        painter.setPen(shaft);
        painter.setBrush(Qt::NoBrush);
        painter.drawLine(QPointF(0.0, -5.6), QPointF(0.0, 3.2));
        painter.setPen(QPen(color, 1.5));
        painter.setBrush(withAlpha(82));
        painter.drawRect(QRectF(-2.75, -5.9, 5.5, 9.4));
        painter.setPen(Qt::NoPen);
        painter.setBrush(color);
        painter.drawRect(QRectF(-2.75, 3.2, 5.5, 4.2));
        painter.restore();
    }
    else if (name == QStringLiteral("line"))
    {
        painter.drawLine(QPointF(5.2, 18.6), QPointF(18.8, 5.4));
        painter.setBrush(color);
        painter.setPen(Qt::NoPen);
        painter.drawEllipse(QPointF(5.2, 18.6), 1.8, 1.8);
        painter.drawEllipse(QPointF(18.8, 5.4), 1.8, 1.8);
    }
    else if (name == QStringLiteral("polyline"))
    {
        QPainterPath zigzag;
        zigzag.moveTo(4.2, 17.4);
        zigzag.lineTo(9.0, 6.8);
        zigzag.lineTo(14.4, 15.2);
        zigzag.lineTo(19.8, 5.4);
        painter.drawPath(zigzag);
        painter.setBrush(color);
        painter.setPen(Qt::NoPen);
        painter.drawEllipse(QPointF(4.2, 17.4), 1.45, 1.45);
        painter.drawEllipse(QPointF(9.0, 6.8), 1.45, 1.45);
        painter.drawEllipse(QPointF(14.4, 15.2), 1.45, 1.45);
        painter.drawEllipse(QPointF(19.8, 5.4), 1.45, 1.45);
    }
    else if (name == QStringLiteral("marker"))
    {
        painter.save();
        painter.translate(12.0, 12.0);
        painter.rotate(42.0);
        QPen stroke(color, 6.4);
        stroke.setCapStyle(Qt::FlatCap);
        painter.setPen(stroke);
        painter.setBrush(Qt::NoBrush);
        painter.drawLine(QPointF(0.0, -5.4), QPointF(0.0, 5.4));
        painter.setPen(QPen(color, 1.6));
        painter.setBrush(withAlpha(40));
        QPainterPath tip;
        tip.moveTo(-3.3, 5.4);
        tip.lineTo(3.3, 5.4);
        tip.lineTo(2.4, 9.4);
        tip.lineTo(-2.4, 9.4);
        tip.closeSubpath();
        painter.drawPath(tip);
        painter.restore();
    }
    else if (name == QStringLiteral("magnifier"))
    {
        painter.setBrush(withAlpha(26));
        painter.drawEllipse(QRectF(4.4, 4.4, 11.2, 11.2));
        QPen handle(color, 2.4);
        handle.setCapStyle(Qt::RoundCap);
        painter.setPen(handle);
        painter.drawLine(QPointF(14.4, 14.4), QPointF(19.8, 19.8));
        painter.setPen(QPen(color, 1.7));
        painter.drawLine(QPointF(7.4, 10.0), QPointF(12.6, 10.0));
        painter.drawLine(QPointF(10.0, 7.4), QPointF(10.0, 12.6));
    }
    else if (name == QStringLiteral("text"))
    {
        QPen glyph(color, 2.2);
        glyph.setCapStyle(Qt::RoundCap);
        painter.setPen(glyph);
        painter.setBrush(Qt::NoBrush);
        painter.drawLine(QPointF(5.4, 6.6), QPointF(18.6, 6.6));
        painter.drawLine(QPointF(12.0, 6.6), QPointF(12.0, 17.9));
        painter.drawLine(QPointF(9.4, 17.9), QPointF(14.6, 17.9));
    }
    else if (name == QStringLiteral("watermark"))
    {
        painter.setBrush(withAlpha(26));
        painter.drawRoundedRect(QRectF(9.2, 5.2, 5.6, 6.2), 1.6, 1.6);
        painter.drawRoundedRect(QRectF(6.2, 11.4, 11.6, 5.2), 1.8, 1.8);
        painter.setBrush(Qt::NoBrush);
        QPen ink(color, snapCoveIconStrokeWidth);
        ink.setCapStyle(Qt::RoundCap);
        painter.setPen(ink);
        painter.drawLine(QPointF(5.6, 19.2), QPointF(18.4, 19.2));
    }
    else if (name == QStringLiteral("number"))
    {
        QPen ring(color, 2.0);
        painter.setPen(ring);
        painter.setBrush(Qt::NoBrush);
        painter.drawEllipse(QRectF(4.2, 4.2, 15.6, 15.6));
        QPen numberPen(color, 2.3);
        numberPen.setCapStyle(Qt::RoundCap);
        numberPen.setJoinStyle(Qt::RoundJoin);
        painter.setPen(numberPen);
        QPainterPath digit;
        digit.moveTo(11.0, 9.8);
        digit.lineTo(12.5, 8.2);
        digit.lineTo(12.5, 16.2);
        painter.drawPath(digit);
    }
    else if (name == QStringLiteral("mosaic"))
    {
        painter.setPen(Qt::NoPen);
        const qreal cell = 5.0;
        for (int row = 0; row < 3; ++row)
        {
            for (int column = 0; column < 3; ++column)
            {
                if ((row + column) % 2 != 0)
                {
                    continue;
                }
                painter.setBrush(color);
                painter.drawRect(QRectF(4.5 + column * cell, 4.5 + row * cell, cell, cell));
            }
        }
    }
    else if (name == QStringLiteral("autoMosaic"))
    {
        painter.setPen(Qt::NoPen);
        const qreal cell = 4.6;
        for (int row = 0; row < 3; ++row)
        {
            for (int column = 0; column < 3; ++column)
            {
                painter.setBrush(withAlpha((row + column) % 2 == 0 ? 210 : 90));
                painter.drawRect(
                    QRectF(4.4 + column * cell, 5.2 + row * cell, cell - 0.6, cell - 0.6));
            }
        }
        QPen sparkle(color, 1.7);
        sparkle.setCapStyle(Qt::RoundCap);
        painter.setPen(sparkle);
        painter.setBrush(Qt::NoBrush);
        painter.drawLine(QPointF(18.0, 4.2), QPointF(18.0, 9.0));
        painter.drawLine(QPointF(15.6, 6.6), QPointF(20.4, 6.6));
    }
    else if (name == QStringLiteral("pathMosaic"))
    {
        painter.save();
        QPainterPath wave;
        wave.moveTo(3.8, 17.2);
        wave.cubicTo(7.4, 8.2, 11.2, 19.4, 15.0, 11.0);
        wave.cubicTo(17.4, 5.6, 19.2, 10.2, 20.4, 6.4);
        QPen brush(QColor(color.red(), color.green(), color.blue(), 46), 7.2);
        brush.setCapStyle(Qt::RoundCap);
        painter.setPen(brush);
        painter.drawPath(wave);
        painter.setPen(Qt::NoPen);
        const QVector<QPointF> cells{QPointF(6.4, 13.2), QPointF(9.8, 12.0), QPointF(13.2, 13.6),
                                     QPointF(16.4, 10.0), QPointF(18.8, 8.0)};
        for (int index = 0; index < cells.size(); ++index)
        {
            painter.setBrush(withAlpha(index % 2 == 0 ? 230 : 150));
            painter.drawRect(QRectF(cells.at(index) - QPointF(1.4, 1.4), QSizeF(2.8, 2.8)));
        }
        painter.restore();
    }
    else if (name == QStringLiteral("blur"))
    {
        QPainterPath drop;
        drop.moveTo(12.0, 4.6);
        drop.cubicTo(9.4, 9.0, 7.2, 12.0, 7.2, 14.4);
        drop.cubicTo(7.2, 17.2, 9.4, 19.2, 12.0, 19.2);
        drop.cubicTo(14.6, 19.2, 16.8, 17.2, 16.8, 14.4);
        drop.cubicTo(16.8, 12.0, 14.6, 9.0, 12.0, 4.6);
        drop.closeSubpath();
        painter.setBrush(withAlpha(30));
        painter.drawPath(drop);
        painter.setBrush(Qt::NoBrush);
        painter.setPen(QPen(withAlpha(150), 2.0));
        painter.drawArc(QRectF(9.2, 12.0, 5.6, 4.8), 200 * 16, 140 * 16);
    }
    else if (name == QStringLiteral("eraser"))
    {
        painter.save();
        painter.translate(12.0, 11.4);
        painter.rotate(-34.0);
        painter.setBrush(withAlpha(24));
        painter.drawRoundedRect(QRectF(-6.5, -3.7, 13.0, 7.4), 2.4, 2.4);
        painter.setBrush(Qt::NoBrush);
        painter.drawLine(QPointF(1.8, -3.7), QPointF(1.8, 3.7));
        painter.restore();
        painter.drawLine(QPointF(6.2, 19.2), QPointF(18.4, 19.2));
    }
    else if (name == QStringLiteral("pixelEraser"))
    {
        painter.save();
        painter.translate(12.0, 11.4);
        painter.rotate(-34.0);
        painter.setBrush(withAlpha(24));
        painter.drawRoundedRect(QRectF(-6.5, -3.7, 13.0, 7.4), 2.4, 2.4);
        painter.setPen(Qt::NoPen);
        painter.setBrush(withAlpha(120));
        for (int row = 0; row < 2; ++row)
        {
            for (int column = 0; column < 3; ++column)
            {
                if ((row + column) % 2 == 0)
                {
                    painter.drawRect(QRectF(-5.0 + column * 3.4, -2.4 + row * 3.0, 2.6, 2.2));
                }
            }
        }
        painter.restore();
        painter.setPen(QPen(color, snapCoveIconStrokeWidth));
        painter.setBrush(Qt::NoBrush);
        painter.drawLine(QPointF(6.2, 19.2), QPointF(18.4, 19.2));
    }
    else if (name == QStringLiteral("rectEraser"))
    {
        QPen dashed(color, 1.4);
        dashed.setStyle(Qt::DashLine);
        painter.setPen(dashed);
        painter.setBrush(withAlpha(18));
        painter.drawRoundedRect(QRectF(4.8, 6.2, 14.4, 11.6), 2.0, 2.0);
        painter.setPen(QPen(color, 1.6));
        painter.setBrush(withAlpha(50));
        QPainterPath block;
        block.moveTo(7.0, 15.4);
        block.lineTo(12.8, 8.0);
        block.lineTo(16.6, 10.8);
        block.lineTo(10.8, 18.2);
        block.closeSubpath();
        painter.drawPath(block);
    }
    else if (name == QStringLiteral("undo") || name == QStringLiteral("redo"))
    {
        const bool redo = name == QStringLiteral("redo");
        painter.save();
        if (redo)
        {
            painter.translate(24.0, 0.0);
            painter.scale(-1.0, 1.0);
        }
        QPainterPath path;
        path.moveTo(18.5, 16.8);
        path.cubicTo(18.0, 10.2, 14.0, 7.4, 8.0, 7.4);
        painter.drawPath(path);
        painter.drawLine(QPointF(8.0, 7.4), QPointF(11.6, 4.2));
        painter.drawLine(QPointF(8.0, 7.4), QPointF(11.6, 10.6));
        painter.restore();
    }
    else if (name == QStringLiteral("delete") || name == QStringLiteral("clear"))
    {
        if (name == QStringLiteral("clear"))
        {
            painter.setPen(QPen(color, snapCoveIconStrokeWidth));
            painter.drawLine(QPointF(4.5, 19.5), QPointF(19.5, 4.5));
            painter.setPen(QPen(QColor(color.red(), color.green(), color.blue(), 120), 1.4));
            painter.drawLine(QPointF(10.0, 18.0), QPointF(18.0, 10.0));
        }
        else
        {
            painter.drawLine(QPointF(5.0, 7.0), QPointF(19.0, 7.0));
            painter.drawLine(QPointF(9.5, 7.0), QPointF(10.0, 4.5));
            painter.drawLine(QPointF(14.5, 7.0), QPointF(14.0, 4.5));
            painter.drawLine(QPointF(10.0, 4.5), QPointF(14.0, 4.5));
            painter.drawRoundedRect(QRectF(6.5, 7.0, 11.0, 12.5), 1.8, 1.8);
            painter.drawLine(QPointF(10.5, 10.0), QPointF(10.5, 16.5));
            painter.drawLine(QPointF(13.5, 10.0), QPointF(13.5, 16.5));
        }
    }
    else if (name == QStringLiteral("style"))
    {
        painter.setPen(QPen(color, 2.0));
        painter.drawLine(QPointF(4.5, 7.0), QPointF(19.5, 7.0));
        painter.drawLine(QPointF(4.5, 12.0), QPointF(19.5, 12.0));
        painter.drawLine(QPointF(4.5, 17.0), QPointF(19.5, 17.0));
        painter.setPen(Qt::NoPen);
        painter.setBrush(color);
        painter.drawEllipse(QPointF(15.0, 7.0), 2.6, 2.6);
        painter.drawEllipse(QPointF(9.0, 12.0), 2.6, 2.6);
        painter.drawEllipse(QPointF(13.0, 17.0), 2.6, 2.6);
    }
    else if (name == QStringLiteral("copy"))
    {
        painter.drawRoundedRect(QRectF(4.0, 7.5, 11.0, 12.5), 2.0, 2.0);
        painter.drawRoundedRect(QRectF(9.0, 4.0, 11.0, 12.5), 2.0, 2.0);
    }
    else if (name == QStringLiteral("save"))
    {
        painter.drawRoundedRect(QRectF(4.0, 4.0, 16.0, 16.0), 2.4, 2.4);
        painter.drawRect(QRectF(8.0, 4.5, 8.0, 6.0));
        painter.drawRect(QRectF(7.5, 13.0, 9.0, 6.5));
    }
    else if (name == QStringLiteral("chevronDown") || name == QStringLiteral("chevronUp") ||
             name == QStringLiteral("chevronLeft") || name == QStringLiteral("chevronRight"))
    {
        QPen chevron(color, 2.2);
        chevron.setCapStyle(Qt::RoundCap);
        chevron.setJoinStyle(Qt::RoundJoin);
        painter.setPen(chevron);
        painter.setBrush(Qt::NoBrush);
        const bool down = name == QStringLiteral("chevronDown");
        const bool up = name == QStringLiteral("chevronUp");
        const bool left = name == QStringLiteral("chevronLeft");
        QPainterPath path;
        if (down || up)
        {
            path.moveTo(7.6, up ? 14.4 : 10.6);
            path.lineTo(12.0, up ? 10.2 : 14.4);
            path.lineTo(16.4, up ? 14.4 : 10.6);
        }
        else
        {
            path.moveTo(left ? 14.4 : 10.6, 7.6);
            path.lineTo(left ? 10.2 : 14.4, 12.0);
            path.lineTo(left ? 14.4 : 10.6, 16.4);
        }
        painter.drawPath(path);
    }
    else if (name == QStringLiteral("horizontal"))
    {
        painter.drawRoundedRect(QRectF(2.5, 5.0, 7.5, 14.0), 1.8, 1.8);
        painter.drawRoundedRect(QRectF(14.0, 5.0, 7.5, 14.0), 1.8, 1.8);
        painter.drawLine(QPointF(9.5, 12.0), QPointF(12.5, 12.0));
        painter.setBrush(color);
        painter.setPen(Qt::NoPen);
        QPolygonF head;
        head << QPointF(14.0, 12.0) << QPointF(11.4, 9.6) << QPointF(11.4, 14.4);
        painter.drawPolygon(head);
    }
    else if (name == QStringLiteral("check"))
    {
        QPen check(color, 2.6);
        check.setCapStyle(Qt::RoundCap);
        check.setJoinStyle(Qt::RoundJoin);
        painter.setPen(check);
        painter.drawLine(QPointF(5.0, 12.5), QPointF(9.8, 17.2));
        painter.drawLine(QPointF(9.8, 17.2), QPointF(19.0, 6.8));
    }
    else if (name == QStringLiteral("close"))
    {
        painter.setPen(QPen(color, snapCoveIconStrokeWidth));
        painter.drawLine(QPointF(6.0, 6.0), QPointF(18.0, 18.0));
        painter.drawLine(QPointF(18.0, 6.0), QPointF(6.0, 18.0));
    }
    else if (name == QStringLiteral("fit"))
    {
        painter.drawLine(QPointF(4.0, 9.0), QPointF(4.0, 4.0));
        painter.drawLine(QPointF(4.0, 4.0), QPointF(9.0, 4.0));
        painter.drawLine(QPointF(20.0, 9.0), QPointF(20.0, 4.0));
        painter.drawLine(QPointF(20.0, 4.0), QPointF(15.0, 4.0));
        painter.drawLine(QPointF(4.0, 15.0), QPointF(4.0, 20.0));
        painter.drawLine(QPointF(4.0, 20.0), QPointF(9.0, 20.0));
        painter.drawLine(QPointF(20.0, 15.0), QPointF(20.0, 20.0));
        painter.drawLine(QPointF(20.0, 20.0), QPointF(15.0, 20.0));
    }
    else if (name == QStringLiteral("actual"))
    {
        QFont font = painter.font();
        font.setPixelSize(qRound(10 * (drawScale / 8.0)));
        font.setBold(true);
        painter.setFont(font);
        painter.setPen(color);
        painter.drawText(QRectF(0.0, 0.0, 24.0, 24.0), Qt::AlignCenter, QStringLiteral("1:1"));
    }
    else if (name == QStringLiteral("translate") || name == QStringLiteral("language"))
    {
        painter.setBrush(withAlpha(30));
        QPainterPath leftBubble;
        leftBubble.moveTo(6.0, 3.8);
        leftBubble.lineTo(15.8, 3.8);
        leftBubble.quadTo(18.2, 3.8, 18.2, 6.2);
        leftBubble.lineTo(18.2, 9.8);
        leftBubble.quadTo(18.2, 12.2, 15.8, 12.2);
        leftBubble.lineTo(10.4, 12.2);
        leftBubble.lineTo(7.0, 15.0);
        leftBubble.lineTo(7.0, 12.2);
        leftBubble.lineTo(6.0, 12.2);
        leftBubble.quadTo(3.6, 12.2, 3.6, 9.8);
        leftBubble.lineTo(3.6, 6.2);
        leftBubble.quadTo(3.6, 3.8, 6.0, 3.8);
        leftBubble.closeSubpath();
        painter.drawPath(leftBubble);

        painter.setBrush(withAlpha(64));
        QPainterPath rightBubble;
        rightBubble.moveTo(8.8, 10.8);
        rightBubble.lineTo(18.0, 10.8);
        rightBubble.quadTo(20.4, 10.8, 20.4, 13.2);
        rightBubble.lineTo(20.4, 16.8);
        rightBubble.quadTo(20.4, 19.2, 18.0, 19.2);
        rightBubble.lineTo(16.8, 19.2);
        rightBubble.lineTo(16.8, 21.5);
        rightBubble.lineTo(13.8, 19.2);
        rightBubble.lineTo(8.8, 19.2);
        rightBubble.quadTo(6.4, 19.2, 6.4, 16.8);
        rightBubble.lineTo(6.4, 13.2);
        rightBubble.quadTo(6.4, 10.8, 8.8, 10.8);
        rightBubble.closeSubpath();
        painter.drawPath(rightBubble);

        painter.setPen(QPen(color, 1.55));
        painter.drawLine(QPointF(7.2, 6.5), QPointF(14.4, 6.5));
        painter.drawLine(QPointF(7.2, 8.8), QPointF(12.6, 8.8));
        painter.drawLine(QPointF(9.5, 13.7), QPointF(17.2, 13.7));
        painter.drawLine(QPointF(10.8, 16.0), QPointF(15.8, 16.0));
        painter.setBrush(Qt::NoBrush);
        painter.setPen(pen);
    }
    else if (name == QStringLiteral("longCapture"))
    {
        painter.drawRoundedRect(QRectF(5.0, 2.5, 14.0, 7.5), 1.8, 1.8);
        painter.drawRoundedRect(QRectF(5.0, 14.0, 14.0, 7.5), 1.8, 1.8);
        painter.drawLine(QPointF(12.0, 9.5), QPointF(12.0, 12.5));
        painter.setBrush(color);
        painter.setPen(Qt::NoPen);
        QPolygonF head;
        head << QPointF(12.0, 14.0) << QPointF(9.6, 11.4) << QPointF(14.4, 11.4);
        painter.drawPolygon(head);
    }
    else if (name == QStringLiteral("record"))
    {
        painter.setBrush(QColor(235, 70, 70));
        painter.setPen(Qt::NoPen);
        painter.drawEllipse(QRectF(7.0, 7.0, 10.0, 10.0));
        painter.setBrush(Qt::NoBrush);
        painter.setPen(QPen(color, 1.8));
        painter.drawEllipse(QRectF(3.5, 3.5, 17.0, 17.0));
    }
    else if (name == QStringLiteral("recordPlay"))
    {
        painter.setPen(Qt::NoPen);
        painter.setBrush(color);
        painter.drawEllipse(QRectF(3.6, 3.6, 16.8, 16.8));
        painter.setBrush(QColor(255, 255, 255, 235));
        QPolygonF playHead;
        playHead << QPointF(9.6, 7.8) << QPointF(17.0, 12.0) << QPointF(9.6, 16.2);
        painter.drawPolygon(playHead);
    }
    else if (name == QStringLiteral("recordStop"))
    {
        painter.setPen(Qt::NoPen);
        painter.setBrush(color);
        painter.drawEllipse(QRectF(3.6, 3.6, 16.8, 16.8));
        painter.setBrush(QColor(255, 255, 255, 235));
        painter.drawRoundedRect(QRectF(8.2, 8.2, 7.6, 7.6), 1.4, 1.4);
    }
    else if (name == QStringLiteral("recordPause"))
    {
        painter.setPen(Qt::NoPen);
        painter.setBrush(color);
        painter.drawEllipse(QRectF(3.6, 3.6, 16.8, 16.8));
        painter.setBrush(QColor(255, 255, 255, 235));
        painter.drawRoundedRect(QRectF(8.0, 7.6, 2.8, 8.8), 1.2, 1.2);
        painter.drawRoundedRect(QRectF(13.2, 7.6, 2.8, 8.8), 1.2, 1.2);
    }
    else if (name == QStringLiteral("recordResume"))
    {
        painter.setPen(Qt::NoPen);
        painter.setBrush(color);
        painter.drawEllipse(QRectF(3.6, 3.6, 16.8, 16.8));
        painter.setBrush(QColor(255, 255, 255, 235));
        QPolygonF resumeHead;
        resumeHead << QPointF(9.6, 7.8) << QPointF(17.0, 12.0) << QPointF(9.6, 16.2);
        painter.drawPolygon(resumeHead);
    }
    else if (name == QStringLiteral("recordMouse"))
    {
        painter.drawRoundedRect(QRectF(7.0, 3.4, 10.0, 17.2), 5.0, 5.0);
        painter.drawLine(QPointF(12.0, 3.8), QPointF(12.0, 9.6));
        painter.setBrush(withAlpha(70));
        painter.setPen(Qt::NoPen);
        QPainterPath leftKey;
        leftKey.moveTo(12.0, 3.8);
        leftKey.lineTo(8.4, 3.8);
        leftKey.arcTo(QRectF(6.6, 2.8, 10.8, 13.6), 90.0, -90.0);
        leftKey.lineTo(12.0, 9.6);
        leftKey.closeSubpath();
        painter.drawPath(leftKey);
    }
    else if (name == QStringLiteral("recordKeyboard"))
    {
        painter.drawRoundedRect(QRectF(3.4, 6.4, 17.2, 11.2), 2.4, 2.4);
        painter.setBrush(color);
        painter.setPen(Qt::NoPen);
        const QPointF keyDots[] = {QPointF(7.2, 9.6),   QPointF(10.4, 9.6), QPointF(13.6, 9.6),
                                   QPointF(16.8, 9.6),  QPointF(7.2, 12.4), QPointF(10.4, 12.4),
                                   QPointF(13.6, 12.4), QPointF(16.8, 12.4)};
        for (const QPointF& dot : keyDots)
        {
            painter.drawEllipse(dot, 0.95, 0.95);
        }
        painter.drawRoundedRect(QRectF(7.4, 14.6, 9.2, 1.7), 0.85, 0.85);
    }
    else if (name == QStringLiteral("recordMic"))
    {
        painter.setBrush(withAlpha(72));
        painter.drawRoundedRect(QRectF(9.0, 3.0, 6.0, 9.2), 3.0, 3.0);
        painter.setBrush(Qt::NoBrush);
        QPen meshPen(color);
        meshPen.setWidthF(snapCoveIconStrokeWidth * 0.62);
        meshPen.setCapStyle(Qt::RoundCap);
        QColor meshColor = color;
        meshColor.setAlpha(150);
        meshPen.setColor(meshColor);
        painter.setPen(meshPen);
        painter.drawLine(QPointF(10.2, 6.0), QPointF(13.8, 6.0));
        painter.drawLine(QPointF(10.2, 8.4), QPointF(13.8, 8.4));
        painter.setPen(pen);
        painter.drawArc(QRectF(6.8, 5.4, 10.4, 10.4), 200 * 16, 140 * 16);
        painter.drawLine(QPointF(12.0, 16.6), QPointF(12.0, 19.2));
        painter.drawLine(QPointF(8.8, 19.2), QPointF(15.2, 19.2));
    }
    else if (name == QStringLiteral("recordAudio"))
    {
        painter.setBrush(withAlpha(60));
        QPainterPath horn;
        horn.moveTo(5.4, 9.4);
        horn.lineTo(9.2, 9.4);
        horn.lineTo(13.8, 5.2);
        horn.lineTo(13.8, 18.8);
        horn.lineTo(9.2, 14.6);
        horn.lineTo(5.4, 14.6);
        horn.closeSubpath();
        painter.drawPath(horn);
        painter.setBrush(Qt::NoBrush);
        painter.drawArc(QRectF(14.6, 8.4, 5.6, 7.2), -55 * 16, 110 * 16);
        painter.drawArc(QRectF(16.2, 6.4, 6.4, 11.2), -55 * 16, 110 * 16);
    }
    else if (name == QStringLiteral("recordCamera"))
    {
        painter.setBrush(withAlpha(50));
        painter.drawRoundedRect(QRectF(3.6, 6.8, 12.2, 10.4), 2.6, 2.6);
        painter.setBrush(Qt::NoBrush);
        painter.drawEllipse(QPointF(9.7, 12.0), 3.1, 3.1);
        painter.setBrush(color);
        painter.setPen(Qt::NoPen);
        painter.drawEllipse(QPointF(9.7, 12.0), 1.2, 1.2);
        painter.setPen(pen);
        painter.setBrush(Qt::NoBrush);
        QPainterPath arm;
        arm.moveTo(17.6, 10.2);
        arm.lineTo(20.4, 7.8);
        arm.lineTo(20.4, 16.2);
        arm.lineTo(17.6, 13.8);
        painter.drawPath(arm);
    }
    else if (name == QStringLiteral("recordGif"))
    {
        painter.drawRoundedRect(QRectF(3.4, 5.4, 17.2, 13.2), 2.4, 2.4);
        painter.setBrush(color);
        painter.setPen(Qt::NoPen);
        for (int index = 0; index < 4; ++index)
        {
            painter.drawRoundedRect(QRectF(5.4 + index * 3.6, 6.8, 1.9, 1.5), 0.6, 0.6);
            painter.drawRoundedRect(QRectF(5.4 + index * 3.6, 15.7, 1.9, 1.5), 0.6, 0.6);
        }
        painter.setPen(QPen(color, 1.9));
        painter.setBrush(Qt::NoBrush);
        QFont gifFont = painter.font();
        gifFont.setPixelSize(qRound(6 * (drawScale / 8.0)));
        gifFont.setBold(true);
        painter.setFont(gifFont);
        painter.drawText(QRectF(3.4, 8.6, 17.2, 6.8), Qt::AlignCenter, QStringLiteral("GIF"));
    }
    else if (name == QStringLiteral("recordVideo"))
    {
        painter.drawRoundedRect(QRectF(3.4, 5.4, 17.2, 13.2), 2.4, 2.4);
        painter.setBrush(color);
        painter.setPen(Qt::NoPen);
        for (int index = 0; index < 4; ++index)
        {
            painter.drawRoundedRect(QRectF(5.4 + index * 3.6, 6.8, 1.9, 1.5), 0.6, 0.6);
            painter.drawRoundedRect(QRectF(5.4 + index * 3.6, 15.7, 1.9, 1.5), 0.6, 0.6);
        }
        QPolygonF filmPlay;
        filmPlay << QPointF(10.4, 9.6) << QPointF(15.2, 12.0) << QPointF(10.4, 14.4);
        painter.drawPolygon(filmPlay);
    }
    else if (name == QStringLiteral("dragHandle"))
    {
        painter.setPen(Qt::NoPen);
        painter.setBrush(color);
        for (int row = -1; row <= 1; ++row)
        {
            for (int column = 0; column < 2; ++column)
            {
                const qreal x = 12.0 + (column == 0 ? -3.2 : 3.2);
                painter.drawEllipse(QPointF(x, 12.0 + row * 4.6), 1.5, 1.5);
            }
        }
    }
    else if (name == QStringLiteral("pin"))
    {
        painter.setPen(Qt::NoPen);
        const auto withAlphaPin = [&color](int alpha)
        { return QColor(color.red(), color.green(), color.blue(), alpha); };
        painter.translate(-0.35, 3.55);
        painter.setBrush(withAlphaPin(170));
        QPainterPath needle;
        needle.moveTo(7.97, 14.43);
        needle.lineTo(6.27, 12.73);
        needle.lineTo(2.17, 17.68);
        needle.lineTo(3.02, 18.53);
        needle.closeSubpath();
        painter.drawPath(needle);
        painter.setBrush(color);
        QPainterPath pinBody;
        pinBody.moveTo(4.8, 1.8);
        pinBody.lineTo(19.2, 1.8);
        pinBody.lineTo(19.2, 5.4);
        pinBody.lineTo(16.6, 5.4);
        pinBody.lineTo(16.6, 8.4);
        pinBody.lineTo(18.2, 8.4);
        pinBody.lineTo(18.2, 11.6);
        pinBody.lineTo(14.8, 11.6);
        pinBody.lineTo(14.8, 15.6);
        pinBody.lineTo(9.2, 15.6);
        pinBody.lineTo(9.2, 11.6);
        pinBody.lineTo(5.8, 11.6);
        pinBody.lineTo(5.8, 8.4);
        pinBody.lineTo(7.4, 8.4);
        pinBody.lineTo(7.4, 5.4);
        pinBody.lineTo(4.8, 5.4);
        pinBody.closeSubpath();
        painter.save();
        painter.translate(12.0, 8.7);
        painter.rotate(45.0);
        painter.translate(-12.0, -8.7);
        painter.drawPath(pinBody);
        painter.restore();
    }
    else if (name == QStringLiteral("copyClose"))
    {
        painter.drawRoundedRect(QRectF(3.0, 3.0, 9.0, 11.0), 1.8, 1.8);
        painter.drawRoundedRect(QRectF(6.5, 6.5, 9.0, 11.0), 1.8, 1.8);
        painter.setPen(QPen(color, 2.0));
        painter.drawLine(QPointF(15.5, 14.5), QPointF(21.0, 20.0));
        painter.drawLine(QPointF(21.0, 14.5), QPointF(15.5, 20.0));
    }
    else if (name == QStringLiteral("fillOff"))
    {
        QPen dashed(color, 2.0);
        dashed.setCapStyle(Qt::RoundCap);
        QVector<qreal> pattern;
        pattern << 2.6 << 2.2;
        dashed.setDashPattern(pattern);
        painter.setPen(dashed);
        painter.drawRoundedRect(QRectF(5.0, 5.0, 14.0, 14.0), 3.0, 3.0);
    }
    else if (name == QStringLiteral("fillOn"))
    {
        painter.setPen(Qt::NoPen);
        painter.setBrush(color);
        painter.drawRoundedRect(QRectF(5.0, 5.0, 14.0, 14.0), 3.0, 3.0);
    }
    else if (name == QStringLiteral("thickness"))
    {
        QPen thick(color, 4.6);
        thick.setCapStyle(Qt::RoundCap);
        painter.setPen(thick);
        painter.drawLine(QPointF(4.0, 12.0), QPointF(20.0, 12.0));
    }
    else if (name == QStringLiteral("download"))
    {
        painter.drawLine(QPointF(12.0, 4.0), QPointF(12.0, 15.0));
        painter.drawLine(QPointF(12.0, 15.0), QPointF(7.5, 10.8));
        painter.drawLine(QPointF(12.0, 15.0), QPointF(16.5, 10.8));
        painter.drawLine(QPointF(4.5, 19.5), QPointF(19.5, 19.5));
    }
    else if (name == QStringLiteral("more"))
    {
        painter.setPen(Qt::NoPen);
        painter.setBrush(color);
        painter.drawEllipse(QPointF(5.5, 12.0), 2.1, 2.1);
        painter.drawEllipse(QPointF(12.0, 12.0), 2.1, 2.1);
        painter.drawEllipse(QPointF(18.5, 12.0), 2.1, 2.1);
    }
    else if (name == QStringLiteral("dashedRect"))
    {
        QPen dashed(color, 2.2);
        dashed.setCapStyle(Qt::RoundCap);
        QVector<qreal> pattern;
        pattern << 3.4 << 2.6;
        dashed.setDashPattern(pattern);
        painter.setPen(dashed);
        painter.drawRoundedRect(QRectF(4.5, 5.5, 15.0, 13.0), 2.4, 2.4);
    }
    else if (name == QStringLiteral("expand"))
    {
        painter.drawLine(QPointF(9.5, 4.5), QPointF(4.5, 4.5));
        painter.drawLine(QPointF(4.5, 4.5), QPointF(4.5, 9.5));
        painter.drawLine(QPointF(4.5, 4.5), QPointF(10.5, 10.5));
        painter.drawLine(QPointF(14.5, 19.5), QPointF(19.5, 19.5));
        painter.drawLine(QPointF(19.5, 19.5), QPointF(19.5, 14.5));
        painter.drawLine(QPointF(19.5, 19.5), QPointF(13.5, 13.5));
    }
    else if (name == QStringLiteral("contrast"))
    {
        painter.drawEllipse(QRectF(4.0, 4.0, 16.0, 16.0));
        painter.setPen(Qt::NoPen);
        painter.setBrush(color);
        QPainterPath half;
        half.moveTo(12.0, 4.0);
        half.arcTo(QRectF(4.0, 4.0, 16.0, 16.0), 90.0, -180.0);
        half.closeSubpath();
        painter.drawPath(half);
    }
    else if (name == QStringLiteral("fillCircle"))
    {
        painter.drawEllipse(QRectF(4.6, 4.6, 14.8, 14.8));
    }
    else if (name == QStringLiteral("fillCircleOn"))
    {
        painter.setPen(Qt::NoPen);
        painter.setBrush(color);
        painter.drawEllipse(QRectF(4.0, 4.0, 16.0, 16.0));
    }
    else if (name == QStringLiteral("cornerRadius"))
    {
        QPainterPath corner;
        corner.moveTo(6.0, 18.0);
        corner.lineTo(6.0, 12.0);
        corner.quadTo(6.0, 6.0, 12.0, 6.0);
        corner.lineTo(18.0, 6.0);
        painter.drawPath(corner);
        QPen hint(color, 2.0);
        hint.setCapStyle(Qt::RoundCap);
        painter.setPen(hint);
        painter.drawLine(QPointF(11.0, 18.0), QPointF(18.0, 18.0));
        painter.drawLine(QPointF(6.0, 11.0), QPointF(6.0, 11.0));
    }
    else if (name == QStringLiteral("flip"))
    {
        painter.drawLine(QPointF(12.0, 3.5), QPointF(12.0, 20.5));
        QPainterPath left;
        left.moveTo(9.0, 7.0);
        left.lineTo(3.5, 12.0);
        left.lineTo(9.0, 17.0);
        left.closeSubpath();
        painter.drawPath(left);
        QPainterPath right;
        right.moveTo(15.0, 7.0);
        right.lineTo(20.5, 12.0);
        right.lineTo(15.0, 17.0);
        right.closeSubpath();
        painter.drawPath(right);
    }
    else if (name == QStringLiteral("settingsGeneral"))
    {
        QPainterPath gear;
        const int gearTeeth = 8;
        const qreal gearOuter = 8.6;
        const qreal gearInner = 6.6;
        for (int index = 0; index <= gearTeeth * 4; ++index)
        {
            const int step = index % 4;
            const qreal angle =
                (index * (360.0 / (gearTeeth * 4.0)) - 90.0) * 3.14159265358979323846 / 180.0;
            const qreal radius = (step == 0 || step == 3) ? gearInner : gearOuter;
            const QPointF point(12.0 + radius * std::cos(angle), 12.0 + radius * std::sin(angle));
            if (index == 0)
            {
                gear.moveTo(point);
            }
            else
            {
                gear.lineTo(point);
            }
        }
        gear.closeSubpath();
        painter.drawPath(gear);
        painter.drawEllipse(QPointF(12.0, 12.0), 2.6, 2.6);
    }
    else if (name == QStringLiteral("settingsScreenshot"))
    {
        painter.setBrush(withAlpha(40));
        painter.drawRoundedRect(QRectF(3.6, 6.6, 16.8, 12.4), 3.0, 3.0);
        painter.setBrush(Qt::NoBrush);
        painter.drawRoundedRect(QRectF(8.6, 4.2, 6.8, 3.0), 1.4, 1.4);
        painter.drawEllipse(QPointF(12.0, 12.6), 3.6, 3.6);
        painter.setBrush(color);
        painter.setPen(Qt::NoPen);
        painter.drawEllipse(QPointF(12.0, 12.6), 1.5, 1.5);
        painter.setPen(pen);
        painter.setBrush(Qt::NoBrush);
    }
    else if (name == QStringLiteral("settingsAnnotation"))
    {
        painter.save();
        painter.translate(12.0, 12.0);
        painter.rotate(45.0);
        painter.setBrush(withAlpha(30));
        QPainterPath body;
        body.moveTo(-2.9, -7.4);
        body.lineTo(2.9, -7.4);
        body.lineTo(2.9, 3.6);
        body.lineTo(-2.9, 3.6);
        body.closeSubpath();
        painter.drawPath(body);
        painter.setBrush(Qt::NoBrush);
        painter.drawLine(QPointF(-2.9, -4.6), QPointF(2.9, -4.6));
        QPainterPath tip;
        tip.moveTo(-2.9, 3.6);
        tip.lineTo(2.9, 3.6);
        tip.lineTo(0.0, 8.2);
        tip.closeSubpath();
        painter.drawPath(tip);
        painter.setBrush(color);
        painter.setPen(Qt::NoPen);
        painter.drawEllipse(QPointF(0.0, 7.4), 0.9, 0.9);
        painter.restore();
    }
    else if (name == QStringLiteral("settingsPin"))
    {
        painter.setPen(Qt::NoPen);
        painter.setBrush(withAlpha(170));
        QPainterPath needle;
        needle.moveTo(7.97, 14.43);
        needle.lineTo(6.27, 12.73);
        needle.lineTo(2.17, 17.68);
        needle.lineTo(3.02, 18.53);
        needle.closeSubpath();
        painter.drawPath(needle);
        painter.setBrush(color);
        QPainterPath pinBody;
        pinBody.moveTo(4.8, 1.8);
        pinBody.lineTo(19.2, 1.8);
        pinBody.lineTo(19.2, 5.4);
        pinBody.lineTo(16.6, 5.4);
        pinBody.lineTo(16.6, 8.4);
        pinBody.lineTo(18.2, 8.4);
        pinBody.lineTo(18.2, 11.6);
        pinBody.lineTo(14.8, 11.6);
        pinBody.lineTo(14.8, 15.6);
        pinBody.lineTo(9.2, 15.6);
        pinBody.lineTo(9.2, 11.6);
        pinBody.lineTo(5.8, 11.6);
        pinBody.lineTo(5.8, 8.4);
        pinBody.lineTo(7.4, 8.4);
        pinBody.lineTo(7.4, 5.4);
        pinBody.lineTo(4.8, 5.4);
        pinBody.closeSubpath();
        painter.save();
        painter.translate(12.0, 8.7);
        painter.rotate(45.0);
        painter.translate(-12.0, -8.7);
        painter.drawPath(pinBody);
        painter.restore();
        painter.translate(-0.35, 3.55);
    }
    else if (name == QStringLiteral("settingsOutput"))
    {
        painter.setBrush(withAlpha(30));
        QPainterPath shell;
        shell.moveTo(4.6, 4.6);
        shell.lineTo(17.8, 4.6);
        shell.lineTo(19.4, 6.2);
        shell.lineTo(19.4, 19.4);
        shell.lineTo(4.6, 19.4);
        shell.closeSubpath();
        painter.drawPath(shell);
        painter.setBrush(Qt::NoBrush);
        painter.drawRoundedRect(QRectF(8.2, 4.6, 7.4, 5.2), 1.0, 1.0);
        painter.drawLine(QPointF(12.4, 5.6), QPointF(12.4, 8.8));
        painter.drawRoundedRect(QRectF(7.4, 11.4, 9.2, 8.0), 1.2, 1.2);
    }
    else if (name == QStringLiteral("settingsHistory"))
    {
        painter.drawEllipse(QRectF(5.2, 5.2, 13.6, 13.6));
        painter.drawLine(QPointF(12.0, 8.0), QPointF(12.0, 12.4));
        painter.drawLine(QPointF(12.0, 12.4), QPointF(15.2, 14.4));
        QPainterPath arrow;
        arrow.moveTo(3.4, 9.6);
        arrow.lineTo(6.6, 10.6);
        arrow.lineTo(5.6, 13.8);
        arrow.closeSubpath();
        painter.setBrush(color);
        painter.setPen(Qt::NoPen);
        painter.drawPath(arrow);
        painter.setPen(pen);
        painter.setBrush(Qt::NoBrush);
    }
    else if (name == QStringLiteral("settingsShortcuts"))
    {
        painter.drawRoundedRect(QRectF(3.8, 6.0, 16.4, 12.0), 3.0, 3.0);
        painter.drawLine(QPointF(3.8, 10.2), QPointF(20.2, 10.2));
        painter.drawLine(QPointF(8.4, 6.0), QPointF(8.4, 10.2));
        painter.drawLine(QPointF(6.4, 14.6), QPointF(12.8, 14.6));
        painter.drawEllipse(QPointF(16.2, 14.6), 1.3, 1.3);
    }
    else if (name == QStringLiteral("settingsClipboard"))
    {
        painter.setBrush(withAlpha(30));
        painter.drawRoundedRect(QRectF(5.2, 4.8, 13.6, 15.0), 2.2, 2.2);
        painter.setBrush(Qt::NoBrush);
        painter.drawRoundedRect(QRectF(8.2, 3.4, 7.6, 3.2), 1.5, 1.5);
        painter.drawLine(QPointF(8.0, 9.2), QPointF(16.0, 9.2));
        painter.drawLine(QPointF(8.0, 12.6), QPointF(14.8, 12.6));
        painter.drawLine(QPointF(8.0, 16.0), QPointF(13.2, 16.0));
    }
    else if (name == QStringLiteral("settingsClipboardTypes"))
    {
        painter.setBrush(withAlpha(25));
        painter.drawRoundedRect(QRectF(4.2, 4.2, 7.0, 7.0), 1.4, 1.4);
        painter.drawRoundedRect(QRectF(12.8, 4.2, 7.0, 7.0), 1.4, 1.4);
        painter.drawRoundedRect(QRectF(4.2, 12.8, 7.0, 7.0), 1.4, 1.4);
        painter.setBrush(Qt::NoBrush);
        painter.drawRoundedRect(QRectF(12.8, 12.8, 7.0, 7.0), 1.4, 1.4);
        painter.drawLine(QPointF(15.0, 14.8), QPointF(18.0, 17.8));
        painter.drawLine(QPointF(18.0, 14.8), QPointF(15.0, 17.8));
    }
    else if (name == QStringLiteral("settingsClipboardQuickPaste"))
    {
        painter.drawRoundedRect(QRectF(3.8, 5.0, 16.4, 14.0), 2.4, 2.4);
        painter.setBrush(withAlpha(70));
        painter.setPen(Qt::NoPen);
        painter.drawRoundedRect(QRectF(6.2, 8.0, 11.6, 2.6), 1.0, 1.0);
        painter.drawRoundedRect(QRectF(6.2, 12.0, 8.8, 2.2), 1.0, 1.0);
        painter.setBrush(Qt::NoBrush);
        painter.setPen(pen);
        painter.drawLine(QPointF(18.6, 3.4), QPointF(20.6, 5.4));
        painter.drawLine(QPointF(20.6, 3.4), QPointF(18.6, 5.4));
    }
    else if (name == QStringLiteral("settingsClipboardShortcuts"))
    {
        painter.drawRoundedRect(QRectF(3.8, 7.2, 16.4, 10.0), 2.6, 2.6);
        painter.drawLine(QPointF(3.8, 10.6), QPointF(20.2, 10.6));
        painter.drawLine(QPointF(9.0, 7.2), QPointF(9.0, 10.6));
        painter.drawLine(QPointF(15.0, 7.2), QPointF(15.0, 10.6));
        painter.drawLine(QPointF(6.6, 14.6), QPointF(17.4, 14.6));
        painter.setBrush(withAlpha(70));
        painter.setPen(Qt::NoPen);
        painter.drawEllipse(QPointF(18.0, 5.0), 2.4, 2.4);
        painter.setBrush(Qt::NoBrush);
        painter.setPen(pen);
    }
    else if (name == QStringLiteral("settingsClipboardBuffers"))
    {
        painter.setBrush(withAlpha(20));
        painter.drawRoundedRect(QRectF(6.2, 7.4, 13.6, 12.2), 1.8, 1.8);
        painter.drawRoundedRect(QRectF(4.4, 5.2, 13.6, 12.2), 1.8, 1.8);
        painter.setBrush(withAlpha(45));
        painter.drawRoundedRect(QRectF(2.6, 3.0, 13.6, 12.2), 1.8, 1.8);
        painter.setBrush(Qt::NoBrush);
        painter.drawLine(QPointF(5.6, 7.2), QPointF(13.2, 7.2));
        painter.drawLine(QPointF(5.6, 10.2), QPointF(11.2, 10.2));
    }
    else if (name == QStringLiteral("settingsClipboardStats"))
    {
        painter.drawLine(QPointF(4.0, 19.4), QPointF(20.0, 19.4));
        painter.setBrush(withAlpha(55));
        painter.setPen(Qt::NoPen);
        painter.drawRoundedRect(QRectF(5.4, 13.0, 2.8, 5.6), 0.8, 0.8);
        painter.drawRoundedRect(QRectF(10.6, 8.6, 2.8, 10.0), 0.8, 0.8);
        painter.drawRoundedRect(QRectF(15.8, 5.0, 2.8, 13.6), 0.8, 0.8);
        painter.setBrush(Qt::NoBrush);
        painter.setPen(pen);
    }
    else if (name == QStringLiteral("aboutRegion"))
    {
        painter.drawRoundedRect(QRectF(8.0, 8.0, 8.0, 8.0), 2.2, 2.2);
        QPainterPath corners;
        corners.moveTo(3.5, 7.5);
        corners.lineTo(3.5, 3.5);
        corners.lineTo(7.5, 3.5);
        corners.moveTo(16.5, 3.5);
        corners.lineTo(20.5, 3.5);
        corners.lineTo(20.5, 7.5);
        corners.moveTo(20.5, 16.5);
        corners.lineTo(20.5, 20.5);
        corners.lineTo(16.5, 20.5);
        corners.moveTo(7.5, 20.5);
        corners.lineTo(3.5, 20.5);
        corners.lineTo(3.5, 16.5);
        painter.drawPath(corners);
    }
    else if (name == QStringLiteral("aboutLongShot"))
    {
        painter.drawRoundedRect(QRectF(5.6, 3.6, 12.4, 16.8), 2.2, 2.2);
        painter.drawLine(QPointF(8.6, 8.4), QPointF(15.0, 8.4));
        painter.drawLine(QPointF(8.6, 12.0), QPointF(15.0, 12.0));
        painter.drawLine(QPointF(8.6, 15.6), QPointF(13.0, 15.6));
        QPainterPath roll;
        roll.moveTo(18.0, 3.6);
        roll.quadTo(20.6, 3.6, 20.6, 5.4);
        roll.quadTo(20.6, 6.8, 18.6, 6.8);
        roll.moveTo(18.0, 20.4);
        roll.quadTo(20.6, 20.4, 20.6, 18.6);
        roll.quadTo(20.6, 17.2, 18.6, 17.2);
        painter.drawPath(roll);
    }
    else if (name == QStringLiteral("aboutRecord"))
    {
        painter.drawRoundedRect(QRectF(3.6, 6.6, 16.8, 12.0), 3.0, 3.0);
        QPainterPath hump;
        hump.moveTo(14.6, 6.6);
        hump.lineTo(14.6, 5.4);
        hump.quadTo(14.6, 4.2, 15.8, 4.2);
        hump.lineTo(18.2, 4.2);
        hump.quadTo(19.4, 4.2, 19.4, 5.4);
        hump.lineTo(19.4, 6.6);
        painter.drawPath(hump);
        painter.drawRoundedRect(QRectF(8.6, 9.6, 6.8, 6.0), 1.8, 1.8);
    }
    else if (name == QStringLiteral("aboutAnnotate"))
    {
        painter.drawRoundedRect(QRectF(3.8, 4.6, 16.4, 14.8), 3.0, 3.0);
        painter.save();
        painter.translate(13.0, 12.0);
        painter.rotate(-45.0);
        QPainterPath body;
        body.addRoundedRect(QRectF(-1.7, -6.2, 3.4, 12.4), 1.7, 1.7);
        painter.setCompositionMode(QPainter::CompositionMode_Clear);
        painter.setPen(Qt::NoPen);
        painter.setBrush(Qt::black);
        painter.drawPath(body);
        painter.setCompositionMode(QPainter::CompositionMode_SourceOver);
        painter.setBrush(Qt::NoBrush);
        painter.setPen(pen);
        painter.drawPath(body);
        painter.drawLine(QPointF(-1.7, -3.0), QPointF(1.7, -3.0));
        painter.restore();
    }
    else if (name == QStringLiteral("aboutOcr"))
    {
        painter.drawRoundedRect(QRectF(4.2, 4.2, 15.6, 15.6), 3.2, 3.2);
        painter.drawLine(QPointF(8.0, 9.2), QPointF(16.0, 9.2));
        painter.drawLine(QPointF(8.0, 12.4), QPointF(16.0, 12.4));
        painter.drawLine(QPointF(8.0, 15.6), QPointF(13.2, 15.6));
    }
    else if (name == QStringLiteral("aboutClipboard"))
    {
        painter.drawRoundedRect(QRectF(5.0, 5.0, 14.0, 15.2), 2.4, 2.4);
        painter.setBrush(color);
        painter.setPen(Qt::NoPen);
        painter.drawRoundedRect(QRectF(8.4, 3.2, 7.2, 3.8), 1.6, 1.6);
        painter.setBrush(Qt::NoBrush);
        painter.setPen(pen);
        painter.drawLine(QPointF(8.2, 10.2), QPointF(15.8, 10.2));
        painter.drawLine(QPointF(8.2, 13.6), QPointF(14.6, 13.6));
        painter.drawLine(QPointF(8.2, 17.0), QPointF(12.8, 17.0));
    }
    else if (name == QStringLiteral("aboutShotTranslate"))
    {
        painter.drawRoundedRect(QRectF(3.6, 5.2, 9.6, 13.6), 2.2, 2.2);
        painter.drawLine(QPointF(6.0, 9.2), QPointF(10.8, 9.2));
        painter.drawLine(QPointF(6.0, 12.0), QPointF(10.8, 12.0));
        painter.drawLine(QPointF(6.0, 14.8), QPointF(9.0, 14.8));
        painter.drawRoundedRect(QRectF(15.6, 5.2, 4.8, 13.6), 1.8, 1.8);
        painter.setBrush(color);
        painter.setPen(Qt::NoPen);
        painter.drawEllipse(QPointF(18.0, 9.2), 1.05, 1.05);
        painter.drawEllipse(QPointF(18.0, 12.0), 1.05, 1.05);
        painter.drawEllipse(QPointF(18.0, 14.8), 1.05, 1.05);
        painter.setBrush(Qt::NoBrush);
        painter.setPen(pen);
    }
    else if (name == QStringLiteral("aboutTextTranslate"))
    {
        painter.drawLine(QPointF(6.2, 6.2), QPointF(6.2, 17.8));
        painter.drawLine(QPointF(4.4, 6.2), QPointF(8.0, 6.2));
        painter.drawLine(QPointF(4.4, 17.8), QPointF(8.0, 17.8));
        painter.drawLine(QPointF(9.2, 13.8), QPointF(12.8, 13.8));
        painter.drawLine(QPointF(11.2, 12.0), QPointF(13.0, 13.8));
        painter.drawLine(QPointF(11.2, 15.6), QPointF(13.0, 13.8));
        QPainterPath letterA;
        letterA.moveTo(14.2, 18.0);
        letterA.lineTo(17.2, 6.6);
        letterA.lineTo(20.2, 18.0);
        painter.drawPath(letterA);
        painter.drawLine(QPointF(15.4, 14.4), QPointF(19.0, 14.4));
    }
    else if (name == QStringLiteral("aboutGitee"))
    {
        painter.drawEllipse(QRectF(3.6, 3.6, 16.8, 16.8));
        QFont font;
        font.setPixelSize(11);
        font.setWeight(QFont::Bold);
        QPainterPath glyph;
        glyph.addText(0.0, 0.0, font, QStringLiteral("G"));
        const QRectF bounds = glyph.boundingRect();
        glyph.translate(12.0 - bounds.center().x(), 12.0 - bounds.center().y());
        painter.setPen(Qt::NoPen);
        painter.setBrush(color);
        painter.drawPath(glyph);
        painter.setBrush(Qt::NoBrush);
        painter.setPen(pen);
    }
    else if (name == QStringLiteral("aboutGithub"))
    {
        painter.drawEllipse(QRectF(3.6, 3.6, 16.8, 16.8));
        QFont font;
        font.setPixelSize(10);
        font.setWeight(QFont::Bold);
        QPainterPath glyph;
        glyph.addText(0.0, 0.0, font, QStringLiteral("GH"));
        const QRectF rawBounds = glyph.boundingRect();
        const qreal maxWidth = 13.0;
        const qreal scale = rawBounds.width() > maxWidth ? maxWidth / rawBounds.width() : 1.0;
        painter.setPen(Qt::NoPen);
        painter.setBrush(color);
        painter.save();
        painter.translate(12.0 - rawBounds.center().x() * scale,
                          12.0 - rawBounds.center().y() * scale);
        painter.scale(scale, scale);
        painter.drawPath(glyph);
        painter.restore();
        painter.setBrush(Qt::NoBrush);
        painter.setPen(pen);
    }
    else if (name == QStringLiteral("aboutFolder"))
    {
        QPainterPath folder;
        folder.moveTo(3.6, 7.4);
        folder.quadTo(3.6, 5.6, 5.4, 5.6);
        folder.lineTo(9.2, 5.6);
        folder.lineTo(11.2, 8.0);
        folder.lineTo(18.6, 8.0);
        folder.quadTo(20.4, 8.0, 20.4, 9.8);
        folder.lineTo(20.4, 17.2);
        folder.quadTo(20.4, 19.0, 18.6, 19.0);
        folder.lineTo(5.4, 19.0);
        folder.quadTo(3.6, 19.0, 3.6, 17.2);
        folder.closeSubpath();
        painter.drawPath(folder);
    }
    else if (name == QStringLiteral("aboutExportLog"))
    {
        QPainterPath pagePath;
        pagePath.moveTo(5.8, 4.2);
        pagePath.lineTo(13.8, 4.2);
        pagePath.lineTo(18.4, 8.8);
        pagePath.lineTo(18.4, 19.8);
        pagePath.lineTo(5.8, 19.8);
        pagePath.closeSubpath();
        painter.drawPath(pagePath);
        QPainterPath fold;
        fold.moveTo(13.8, 4.2);
        fold.lineTo(13.8, 8.8);
        fold.lineTo(18.4, 8.8);
        painter.drawPath(fold);
        painter.drawLine(QPointF(8.8, 12.8), QPointF(15.4, 12.8));
        painter.drawLine(QPointF(8.8, 16.0), QPointF(13.4, 16.0));
    }
    else if (name == QStringLiteral("settingsAbout"))
    {
        painter.drawEllipse(QRectF(4.2, 4.2, 15.6, 15.6));
        painter.setBrush(color);
        painter.setPen(Qt::NoPen);
        painter.drawEllipse(QPointF(12.0, 7.9), 1.15, 1.15);
        QPen stem(color, 2.2);
        stem.setCapStyle(Qt::RoundCap);
        painter.setPen(stem);
        painter.drawLine(QPointF(12.0, 11.2), QPointF(12.0, 16.2));
    }
    else if (name == QStringLiteral("settingsGroupAppearance"))
    {
        painter.drawEllipse(QRectF(4.4, 4.4, 15.2, 15.2));
        painter.setBrush(color);
        painter.setPen(Qt::NoPen);
        QPainterPath half;
        half.moveTo(12.0, 4.4);
        half.arcTo(QRectF(4.4, 4.4, 15.2, 15.2), 90.0, -180.0);
        half.closeSubpath();
        painter.drawPath(half);
        painter.setBrush(Qt::NoBrush);
    }
    else if (name == QStringLiteral("settingsGroupBehavior"))
    {
        painter.drawRoundedRect(QRectF(3.8, 7.6, 16.4, 8.8), 4.4, 4.4);
        painter.setBrush(color);
        painter.setPen(Qt::NoPen);
        painter.drawEllipse(QPointF(15.8, 12.0), 2.9, 2.9);
        painter.setPen(pen);
        painter.setBrush(Qt::NoBrush);
    }
    else if (name == QStringLiteral("settingsGroupAdvanced"))
    {
        painter.drawLine(QPointF(4.4, 8.2), QPointF(19.6, 8.2));
        painter.drawLine(QPointF(4.4, 15.8), QPointF(19.6, 15.8));
        painter.setBrush(withAlpha(30));
        painter.drawEllipse(QPointF(14.6, 8.2), 2.6, 2.6);
        painter.drawEllipse(QPointF(8.6, 15.8), 2.6, 2.6);
        painter.setBrush(Qt::NoBrush);
    }
    else if (name == QStringLiteral("settingsGroupStorage"))
    {
        painter.drawEllipse(QPointF(12.0, 6.4), 7.2, 2.5);
        painter.drawLine(QPointF(4.8, 6.4), QPointF(4.8, 17.6));
        painter.drawLine(QPointF(19.2, 6.4), QPointF(19.2, 17.6));
        painter.drawArc(QRectF(4.8, 15.1, 14.4, 5.0), 180 * 16, 180 * 16);
        painter.drawArc(QRectF(4.8, 8.9, 14.4, 5.0), 180 * 16, 180 * 16);
    }
    else
    {
        painter.drawRoundedRect(QRectF(4.5, 4.5, 15.0, 15.0), 3.0, 3.0);
    }

    painter.end();
    return pixmap;
}
} // namespace

QIcon snapCoveAnnotationIcon(const QString& name, const QColor& color, int targetSize)
{
    if (targetSize <= 0)
    {
        targetSize = 24;
    }
    targetSize = qBound(8, targetSize, 96);

    const qreal dpr = QGuiApplication::primaryScreen()
                          ? qMax(1.0, QGuiApplication::primaryScreen()->devicePixelRatio())
                          : 1.0;

    const QString cacheKey = QStringLiteral("snapcove.annotation.icon/%1/%2/%3/%4")
                                 .arg(name, color.name(QColor::HexRgb), QString::number(targetSize),
                                      QString::number(dpr, 'g', 4));
    QPixmap cached;
    if (QPixmapCache::find(cacheKey, &cached))
    {
        return QIcon(cached);
    }

    // 以 2 倍物理像素绘制，逻辑尺寸保持为 targetSize，缩放时保持清晰。
    const int physicalSize = qRound(targetSize * dpr * 2.0);
    QPixmap pixmap = snapCoveRenderAnnotationPixmap(name, color, physicalSize);
    pixmap.setDevicePixelRatio(2.0 * dpr);
    QPixmapCache::insert(cacheKey, pixmap);
    return QIcon(pixmap);
}

QPixmap snapCoveAnnotationPixmap(const QString& name, const QColor& color, int pixelSize)
{
    pixelSize = qBound(8, pixelSize, 512);
    const QString cacheKey = QStringLiteral("snapcove.annotation.pixmap/%1/%2/%3")
                                 .arg(name, color.name(QColor::HexRgb), QString::number(pixelSize));
    QPixmap cached;
    if (QPixmapCache::find(cacheKey, &cached))
    {
        return cached;
    }

    // 2 倍超采样后缩小到目标物理像素，避免小尺寸图标笔画发虚。
    const QPixmap high = snapCoveRenderAnnotationPixmap(name, color, pixelSize * 2);
    QPixmap pixmap =
        high.scaled(pixelSize, pixelSize, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
    QPixmapCache::insert(cacheKey, pixmap);
    return pixmap;
}

QIcon snapCoveSwatchIcon(const QColor& fill, const QColor& border, int diameter)
{
    QPixmap pixmap(diameter, diameter);
    pixmap.fill(Qt::transparent);
    QPainter painter(&pixmap);
    painter.setRenderHint(QPainter::Antialiasing, true);
    painter.setPen(QPen(border, 2.0));
    painter.setBrush(fill);
    painter.drawEllipse(QRectF(1.0, 1.0, qreal(diameter - 2.0), qreal(diameter - 2.0)));
    painter.end();
    return QIcon(pixmap);
}

QIcon snapCoveSwatchSquareIcon(const QColor& fill, const QColor& border, int size, bool rainbow)
{
    QPixmap pixmap(size, size);
    pixmap.fill(Qt::transparent);
    pixmap.fill(Qt::transparent);
    QPainter painter(&pixmap);
    painter.setRenderHint(QPainter::Antialiasing, true);
    const qreal inset = rainbow ? 3.0 : 1.6;
    const qreal radius = size >= 26 ? 7.0 : 5.0;
    QRectF box(inset, inset, qreal(size) - 2.0 * inset, qreal(size) - 2.0 * inset);
    if (rainbow)
    {
        QConicalGradient ring(qreal(size) / 2.0, qreal(size) / 2.0, 0.0);
        ring.setColorAt(0.00, QColor(0xff, 0x5f, 0x57));
        ring.setColorAt(0.20, QColor(0xff, 0xb3, 0x40));
        ring.setColorAt(0.40, QColor(0x4c, 0xaf, 0x50));
        ring.setColorAt(0.60, QColor(0x42, 0x84, 0xf5));
        ring.setColorAt(0.80, QColor(0x9b, 0x59, 0xd6));
        ring.setColorAt(1.00, QColor(0xff, 0x5f, 0x57));
        painter.setBrush(fill);
        painter.setPen(QPen(QBrush(ring), 2.0));
        painter.drawRoundedRect(box, radius, radius);
    }
    else
    {
        painter.setBrush(fill);
        painter.setPen(QPen(border, 1.6));
        painter.drawRoundedRect(box, radius, radius);
    }
    painter.end();
    return QIcon(pixmap);
}

}
