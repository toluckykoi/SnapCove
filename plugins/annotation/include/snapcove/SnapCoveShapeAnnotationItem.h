// @Author      ：幸运锦鲤
// @Time        : 2026-11-12
// @version     : C++
// @Update time : 2026-12-23
// @Description : 形状（矩形 / 椭圆）标注图元

#pragma once

#include <snapcove/SnapCoveAnnotationItem.h>

namespace snapcove
{

class SnapCoveShapeAnnotationItem final : public SnapCoveAnnotationItem
{
  public:
    enum class Shape
    {
        Rectangle,
        Ellipse
    };

    explicit SnapCoveShapeAnnotationItem(Shape shape);

    Shape shapeKind() const;
    void setShapeKind(Shape shape);

    QString typeId() const override;
    QRectF geometryRect() const override;
    void setGeometryRect(const QRectF& rect) override;
    bool hitTest(const QPointF& point, qreal tolerance) const override;

    QRectF boundingRect() const override;
    QPainterPath shape() const override;
    void paint(QPainter* painter, const QStyleOptionGraphicsItem* option, QWidget* widget) override;

    QJsonObject toJson() const override;
    void fromJson(const QJsonObject& object) override;

  private:
    qreal snapCoveOutlineExtent() const;
    qreal shapeCornerRadius() const;

    Shape snapCoveShape_ = Shape::Rectangle;
    QRectF snapCoveRect_;
};

}
