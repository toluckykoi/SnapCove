// @Author      ：幸运锦鲤
// @Time        : 2026-11-12
// @version     : C++
// @Update time : 2026-12-23
// @Description : 箭头标注图元

#pragma once

#include <snapcove/SnapCoveAnnotationItem.h>

namespace snapcove
{

class SnapCoveArrowAnnotationItem final : public SnapCoveAnnotationItem
{
  public:
    explicit SnapCoveArrowAnnotationItem(
        QString typeId = QStringLiteral("snapcove.annotation.arrow"));

    QPointF startPoint() const;
    QPointF endPoint() const;
    void setPoints(const QPointF& start, const QPointF& end);
    void setStyle(const SnapCoveAnnotationStyle& style) override;

    QString typeId() const override;
    QRectF geometryRect() const override;
    void setGeometryRect(const QRectF& rect) override;
    bool hitTest(const QPointF& point, qreal tolerance) const override;
    bool hasVertexHandles() const override;
    QVector<QPointF> vertexHandles() const override;
    void moveVertexHandle(int index, const QPointF& point) override;

    QRectF boundingRect() const override;
    QPainterPath shape() const override;
    void paint(QPainter* painter, const QStyleOptionGraphicsItem* option, QWidget* widget) override;

    QJsonObject toJson() const override;
    void fromJson(const QJsonObject& object) override;

  private:
    qreal snapCoveHeadLength() const;
    qreal snapCoveExtent() const;

    QPointF snapCoveStart_;
    QPointF snapCoveEnd_;
    QString snapCoveTypeId_;
};

}
