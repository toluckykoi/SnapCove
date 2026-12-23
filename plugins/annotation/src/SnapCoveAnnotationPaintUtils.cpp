// @Author      ：幸运锦鲤
// @Time        : 2026-11-30
// @version     : C++
// @Update time : 2026-12-23
// @Description : 标注绘制辅助实现（描边、箭头等）

#include "SnapCoveAnnotationPaintUtils.h"

#include <QLineF>
#include <QPainter>
#include <QVector>

#include <algorithm>
#include <cmath>

namespace snapcove
{

namespace
{

constexpr qreal snapCovePi = 3.14159265358979323846;

qreal snapCoveSafeWidth(qreal width)
{
    return std::max<qreal>(1.0, width);
}

QVector<qreal> snapCoveDashPattern(int strokeStyle)
{
    switch (strokeStyle)
    {
    case SnapCoveAnnotationStrokeDashed:
        return {3.4, 2.2};
    case SnapCoveAnnotationStrokeDotted:
        return {0.15, 1.55};
    case SnapCoveAnnotationStrokeDashDot:
        return {3.6, 1.6, 0.15, 1.6};
    default:
        return {};
    }
}

QPainterPath snapCoveBuildWavyPath(const QPainterPath& basePath, qreal width)
{
    const qreal pathLength = basePath.length();
    if (!std::isfinite(pathLength) || pathLength < 2.0)
    {
        return basePath;
    }

    const qreal amplitude = std::clamp<qreal>(width * 0.42, 0.8, 5.0);
    const qreal targetWaveLength = std::clamp<qreal>(width * 4.2, 9.0, 26.0);
    const qreal cycles = std::max<qreal>(1.0, std::round(pathLength / targetWaveLength));
    const qreal waveLength = pathLength / cycles;
    const int samples = std::clamp(int(std::ceil(pathLength / 2.0)), 12, 2400);

    QVector<QPointF> sampledPoints;
    sampledPoints.reserve(samples + 1);
    for (int index = 0; index <= samples; ++index)
    {
        sampledPoints.append(basePath.pointAtPercent(qreal(index) / qreal(samples)));
    }

    QPainterPath wavy;
    for (int index = 0; index <= samples; ++index)
    {
        const qreal percent = qreal(index) / qreal(samples);
        const QPointF point = sampledPoints.at(index);
        const QPointF before = sampledPoints.at(std::max(0, index - 1));
        const QPointF after = sampledPoints.at(std::min(samples, index + 1));
        const QPointF tangent = after - before;
        const qreal tangentLength = std::hypot(tangent.x(), tangent.y());
        const QPointF normal = tangentLength > 0.0001 ? QPointF(-tangent.y() / tangentLength,
                                                                tangent.x() / tangentLength)
                                                      : QPointF(0.0, 1.0);

        const qreal distance = pathLength * percent;
        const qreal offset = amplitude * std::sin(2.0 * snapCovePi * distance / waveLength);
        const QPointF wavePoint = point + normal * offset;
        if (index == 0)
        {
            wavy.moveTo(wavePoint);
        }
        else
        {
            wavy.lineTo(wavePoint);
        }
    }
    return wavy;
}

struct SnapCoveArrowGeometry
{
    QPointF tip;
    QPointF base;
    QPointF left;
    QPointF right;
    QPointF notch;
    QPointF normal;
    QPointF direction;
    qreal length = 0.0;
    qreal halfWidth = 0.0;
};

SnapCoveArrowGeometry snapCoveArrowGeometry(const QPointF& tip, const QPointF& from, qreal width)
{
    SnapCoveArrowGeometry geometry;
    geometry.tip = tip;

    const QLineF axis(from, tip);
    const qreal axisLength = axis.length();
    if (axisLength <= 0.0001)
    {
        return geometry;
    }

    geometry.length = std::clamp<qreal>(snapCoveSafeWidth(width) * 4.0, 10.0, 40.0);
    geometry.halfWidth = std::clamp<qreal>(snapCoveSafeWidth(width) * 1.3, 3.0, 30.0);
    geometry.direction =
        QPointF((tip.x() - from.x()) / axisLength, (tip.y() - from.y()) / axisLength);
    geometry.normal = QPointF(-geometry.direction.y(), geometry.direction.x());
    geometry.base = tip - geometry.direction * geometry.length;
    geometry.left = geometry.base + geometry.normal * geometry.halfWidth;
    geometry.right = geometry.base - geometry.normal * geometry.halfWidth;
    geometry.notch = tip - geometry.direction * (geometry.length * 0.58);
    return geometry;
}

QPolygonF snapCoveFilledHeadPolygon(const SnapCoveArrowGeometry& geometry, int headStyle)
{
    QPolygonF polygon;
    switch (headStyle)
    {
    case SnapCoveAnnotationArrowTriangle:
    case SnapCoveAnnotationArrowHollow:
    case SnapCoveAnnotationArrowTapered:
    case SnapCoveAnnotationArrowRounded:
    case SnapCoveAnnotationArrowBarTriangle:
        polygon << geometry.tip << geometry.left << geometry.right;
        break;
    case SnapCoveAnnotationArrowStealth:
        polygon << geometry.tip << geometry.left << geometry.notch << geometry.right;
        break;
    case SnapCoveAnnotationArrowDiamond:
    {
        const QPointF center = geometry.tip - geometry.direction * (geometry.length * 0.5);
        polygon << geometry.tip << center + geometry.normal * (geometry.length * 0.5)
                << geometry.base << center - geometry.normal * (geometry.length * 0.5);
        break;
    }
    case SnapCoveAnnotationArrowCircle:
        polygon << geometry.tip << geometry.base + geometry.normal * (geometry.length * 0.32)
                << geometry.base << geometry.base - geometry.normal * (geometry.length * 0.32);
        break;
    case SnapCoveAnnotationArrowBar:
        polygon << geometry.tip + geometry.normal * geometry.halfWidth
                << geometry.tip - geometry.normal * geometry.halfWidth << geometry.tip
                << geometry.tip;
        break;
    default:
        polygon << geometry.tip << geometry.left << geometry.right;
        break;
    }
    return polygon;
}

}

QPen snapCoveAnnotationStrokePen(const SnapCoveAnnotationStyle& style, qreal width)
{
    QPen pen(style.strokeColor, snapCoveSafeWidth(width));
    pen.setCapStyle(Qt::RoundCap);
    pen.setJoinStyle(Qt::RoundJoin);
    const QVector<qreal> pattern = snapCoveDashPattern(style.strokeStyle);
    if (!pattern.isEmpty())
    {
        pen.setDashPattern(pattern);
    }
    return pen;
}

QPainterPath snapCoveAnnotationStrokePath(const QPainterPath& basePath, int strokeStyle,
                                          qreal width)
{
    if (strokeStyle == SnapCoveAnnotationStrokeWavy)
    {
        return snapCoveBuildWavyPath(basePath, width);
    }
    return basePath;
}

void snapCovePaintAnnotationStroke(QPainter* painter, const QPainterPath& basePath,
                                   const SnapCoveAnnotationStyle& style, qreal width)
{
    if (!painter || basePath.isEmpty())
    {
        return;
    }

    painter->setBrush(Qt::NoBrush);
    painter->setPen(snapCoveAnnotationStrokePen(style, width));
    painter->drawPath(snapCoveAnnotationStrokePath(basePath, style.strokeStyle, width));
}

QPolygonF snapCoveAnnotationArrowHeadPolygon(const QPointF& tip, const QPointF& from, qreal width,
                                             int headStyle)
{
    const SnapCoveArrowGeometry geometry = snapCoveArrowGeometry(tip, from, width);
    if (geometry.length <= 0.0)
    {
        return {};
    }
    return snapCoveFilledHeadPolygon(geometry, headStyle);
}

QPointF snapCoveAnnotationArrowShaftPoint(const QPointF& tip, const QPointF& from, qreal width,
                                          int headStyle)
{
    const SnapCoveArrowGeometry geometry = snapCoveArrowGeometry(tip, from, width);
    if (geometry.length <= 0.0)
    {
        return tip;
    }

    qreal inset = 0.0;
    switch (headStyle)
    {
    case SnapCoveAnnotationArrowTriangle:
    case SnapCoveAnnotationArrowHollow:
    case SnapCoveAnnotationArrowStealth:
    case SnapCoveAnnotationArrowTapered:
    case SnapCoveAnnotationArrowRounded:
    case SnapCoveAnnotationArrowBarTriangle:
        inset = geometry.length;
        break;
    case SnapCoveAnnotationArrowDiamond:
        inset = geometry.length * 0.5;
        break;
    case SnapCoveAnnotationArrowCircle:
        inset = std::clamp<qreal>(snapCoveSafeWidth(width) * 1.35, 3.0, 12.0);
        break;
    default:
        break;
    }
    inset = std::min(inset, QLineF(tip, from).length() * 0.45);
    return tip - geometry.direction * inset;
}

void snapCovePaintTaperedArrowBody(QPainter* painter, const QPointF& start, const QPointF& end,
                                   qreal width, const QColor& color, qreal tailScale,
                                   qreal baseScale)
{
    if (!painter)
    {
        return;
    }
    const SnapCoveArrowGeometry geometry = snapCoveArrowGeometry(end, start, width);
    if (geometry.length <= 0.0)
    {
        return;
    }

    const QPointF shaftEnd =
        snapCoveAnnotationArrowShaftPoint(end, start, width, SnapCoveAnnotationArrowTapered);
    const qreal tailHalf = std::max<qreal>(0.35, snapCoveSafeWidth(width) * tailScale);
    const qreal baseHalf = std::clamp<qreal>(snapCoveSafeWidth(width) * baseScale, 0.8, 16.0);

    QPolygonF body;
    body << start + geometry.normal * tailHalf << shaftEnd + geometry.normal * baseHalf
         << shaftEnd - geometry.normal * baseHalf << start - geometry.normal * tailHalf;

    painter->save();
    painter->setRenderHint(QPainter::Antialiasing, true);
    painter->setPen(Qt::NoPen);
    painter->setBrush(color);
    painter->drawPolygon(body);
    painter->restore();
}

void snapCovePaintDoubleTaperedArrowBody(QPainter* painter, const QPointF& start,
                                         const QPointF& end, qreal width, const QColor& color)
{
    if (!painter)
    {
        return;
    }
    const SnapCoveArrowGeometry geometry = snapCoveArrowGeometry(end, start, width);
    if (geometry.length <= 0.0)
    {
        return;
    }

    const qreal axisLength = QLineF(start, end).length();
    const qreal inset = std::min(geometry.length, axisLength * 0.45);
    const QPointF startBase = start + geometry.direction * inset;
    const QPointF endBase = end - geometry.direction * inset;
    const QPointF middle = (startBase + endBase) / 2.0;
    const qreal baseHalf = std::clamp<qreal>(snapCoveSafeWidth(width) * 0.5, 0.8, 12.0);
    const qreal middleHalf = baseHalf * 0.72;

    QPolygonF body;
    body << startBase + geometry.normal * baseHalf << middle + geometry.normal * middleHalf
         << endBase + geometry.normal * baseHalf << endBase - geometry.normal * baseHalf
         << middle - geometry.normal * middleHalf << startBase - geometry.normal * baseHalf;

    painter->save();
    painter->setRenderHint(QPainter::Antialiasing, true);
    painter->setPen(Qt::NoPen);
    painter->setBrush(color);
    painter->drawPolygon(body);
    painter->restore();
}

void snapCovePaintAnnotationArrowHead(QPainter* painter, const QPointF& tip, const QPointF& from,
                                      qreal width, int headStyle, const QColor& color)
{
    if (!painter || headStyle == SnapCoveAnnotationArrowNone)
    {
        return;
    }

    const SnapCoveArrowGeometry geometry = snapCoveArrowGeometry(tip, from, width);
    if (geometry.length <= 0.0)
    {
        return;
    }

    painter->save();
    painter->setRenderHint(QPainter::Antialiasing, true);
    switch (headStyle)
    {
    case SnapCoveAnnotationArrowOpen:
    {
        QPen pen(color, snapCoveSafeWidth(width));
        pen.setCapStyle(Qt::RoundCap);
        pen.setJoinStyle(Qt::RoundJoin);
        painter->setPen(pen);
        painter->setBrush(Qt::NoBrush);
        painter->drawLine(geometry.tip, geometry.left);
        painter->drawLine(geometry.tip, geometry.right);
        break;
    }
    case SnapCoveAnnotationArrowHollow:
    {
        QPen pen(color, std::max<qreal>(1.4, snapCoveSafeWidth(width) * 0.72));
        pen.setCapStyle(Qt::RoundCap);
        pen.setJoinStyle(Qt::RoundJoin);
        painter->setPen(pen);
        painter->setBrush(Qt::NoBrush);
        QPolygonF triangle;
        triangle << geometry.tip << geometry.left << geometry.right;
        painter->drawPolygon(triangle);
        break;
    }
    case SnapCoveAnnotationArrowTapered:
    {
        QPolygonF triangle;
        triangle << geometry.tip << geometry.left << geometry.right;
        painter->setPen(Qt::NoPen);
        painter->setBrush(color);
        painter->drawPolygon(triangle);
        break;
    }
    case SnapCoveAnnotationArrowRounded:
    {
        QPainterPath head;
        head.moveTo(geometry.tip);
        head.cubicTo(geometry.tip - geometry.direction * (geometry.length * 0.32) +
                         geometry.normal * (geometry.halfWidth * 0.92),
                     geometry.left + geometry.direction * (geometry.length * 0.22), geometry.left);
        head.quadTo(geometry.base - geometry.direction * (geometry.length * 0.12), geometry.right);
        head.cubicTo(geometry.right + geometry.direction * (geometry.length * 0.22),
                     geometry.tip - geometry.direction * (geometry.length * 0.32) -
                         geometry.normal * (geometry.halfWidth * 0.92),
                     geometry.tip);
        painter->setPen(Qt::NoPen);
        painter->setBrush(color);
        painter->drawPath(head);
        break;
    }
    case SnapCoveAnnotationArrowBarTriangle:
    {
        QPolygonF triangle;
        triangle << geometry.tip << geometry.left << geometry.right;
        painter->setPen(Qt::NoPen);
        painter->setBrush(color);
        painter->drawPolygon(triangle);
        QPen barPen(color, std::max<qreal>(1.8, snapCoveSafeWidth(width) * 0.7));
        barPen.setCapStyle(Qt::FlatCap);
        painter->setPen(barPen);
        painter->setBrush(Qt::NoBrush);
        painter->drawLine(geometry.base + geometry.normal * (geometry.halfWidth * 1.35),
                          geometry.base - geometry.normal * (geometry.halfWidth * 1.35));
        break;
    }
    case SnapCoveAnnotationArrowDimension:
    {
        QPen barPen(color, std::max<qreal>(2.0, snapCoveSafeWidth(width) * 0.8));
        barPen.setCapStyle(Qt::FlatCap);
        painter->setPen(barPen);
        painter->setBrush(Qt::NoBrush);
        painter->drawLine(geometry.tip + geometry.normal * (geometry.halfWidth * 1.5),
                          geometry.tip - geometry.normal * (geometry.halfWidth * 1.5));
        break;
    }
    case SnapCoveAnnotationArrowCircle:
    {
        const qreal radius = std::clamp<qreal>(snapCoveSafeWidth(width) * 1.35, 3.0, 12.0);
        painter->setPen(Qt::NoPen);
        painter->setBrush(color);
        painter->drawEllipse(geometry.tip, radius, radius);
        break;
    }
    case SnapCoveAnnotationArrowBar:
    {
        QPen pen(color, snapCoveSafeWidth(width));
        pen.setCapStyle(Qt::RoundCap);
        painter->setPen(pen);
        painter->setBrush(Qt::NoBrush);
        painter->drawLine(geometry.tip + geometry.normal * geometry.halfWidth,
                          geometry.tip - geometry.normal * geometry.halfWidth);
        break;
    }
    default:
    {
        const QPolygonF polygon = snapCoveFilledHeadPolygon(geometry, headStyle);
        painter->setPen(Qt::NoPen);
        painter->setBrush(color);
        painter->drawPolygon(polygon);
        break;
    }
    }
    painter->restore();
}

}
