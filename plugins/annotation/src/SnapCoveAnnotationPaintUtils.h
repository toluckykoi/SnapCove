// @Author      ：幸运锦鲤
// @Time        : 2026-11-30
// @version     : C++
// @Update time : 2026-12-23
// @Description : 标注绘制辅助（描边、箭头等）

#pragma once

#include <snapcove/SnapCoveAnnotationTypes.h>

#include <QColor>
#include <QPainterPath>
#include <QPen>
#include <QPointF>
#include <QPolygonF>

class QPainter;

namespace snapcove
{

QPen snapCoveAnnotationStrokePen(const SnapCoveAnnotationStyle& style, qreal width);

QPainterPath snapCoveAnnotationStrokePath(const QPainterPath& basePath, int strokeStyle,
                                          qreal width);

void snapCovePaintAnnotationStroke(QPainter* painter, const QPainterPath& basePath,
                                   const SnapCoveAnnotationStyle& style, qreal width);

QPolygonF snapCoveAnnotationArrowHeadPolygon(const QPointF& tip, const QPointF& from, qreal width,
                                             int headStyle);

QPointF snapCoveAnnotationArrowShaftPoint(const QPointF& tip, const QPointF& from, qreal width,
                                          int headStyle);

void snapCovePaintTaperedArrowBody(QPainter* painter, const QPointF& start, const QPointF& end,
                                   qreal width, const QColor& color, qreal tailScale = 0.08,
                                   qreal baseScale = 0.5);

void snapCovePaintDoubleTaperedArrowBody(QPainter* painter, const QPointF& start,
                                         const QPointF& end, qreal width, const QColor& color);

void snapCovePaintAnnotationArrowHead(QPainter* painter, const QPointF& tip, const QPointF& from,
                                      qreal width, int headStyle, const QColor& color);

}
