// @Author      ：幸运锦鲤
// @Time        : 2026-11-30
// @version     : C++
// @Update time : 2026-12-23
// @Description : 折线标注图元

#pragma once

#include <snapcove/SnapCoveAnnotationItem.h>

namespace snapcove
{

class SnapCovePolylineAnnotationItem final : public SnapCoveAnnotationItem
{
  public:
    SnapCovePolylineAnnotationItem();

    void appendPoint(const QPointF& point);
    void setPoints(const QVector<QPointF>& points);
    const QVector<QPointF>& points() const;
    int pointCount() const;
    void setCursorPoint(const QPointF& point);
    void clearCursorPoint();

    QString typeId() const override;
    QRectF geometryRect() const override;
    void setGeometryRect(const QRectF& rect) override;
    bool hitTest(const QPointF& point, qreal tolerance) const override;

    bool hasVertexHandles() const override;
    QVector<QPointF> vertexHandles() const override;
    void moveVertexHandle(int index, const QPointF& point) override;
    void setPreviewMode(bool preview) override;

    QRectF boundingRect() const override;
    QPainterPath shape() const override;
    void paint(QPainter* painter, const QStyleOptionGraphicsItem* option, QWidget* widget) override;

    QJsonObject toJson() const override;
    void fromJson(const QJsonObject& object) override;

  private:
    QVector<QPointF> snapCoveEffectivePoints() const;
    QPainterPath snapCoveBuildPath(const QVector<QPointF>& points) const;
    qreal snapCoveExtent() const;

    QVector<QPointF> snapCovePoints_;
    QPointF snapCoveCursorPoint_;
    bool snapCoveHasCursor_ = false;
};

}
