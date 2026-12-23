// @Author      ：幸运锦鲤
// @Time        : 2026-11-30
// @version     : C++
// @Update time : 2026-12-23
// @Description : 放大镜标注图元

#pragma once

#include <snapcove/SnapCoveAnnotationItem.h>

namespace snapcove
{

class SnapCoveMagnifierAnnotationItem final : public SnapCoveAnnotationItem
{
  public:
    SnapCoveMagnifierAnnotationItem();

    QString typeId() const override;
    QRectF geometryRect() const override;
    void setGeometryRect(const QRectF& rect) override;
    bool hitTest(const QPointF& point, qreal tolerance) const override;

    bool supportsMagnifierZoom() const override;
    qreal magnifierZoom() const override;
    void setMagnifierZoom(qreal zoom) override;

    QRectF boundingRect() const override;
    QPainterPath shape() const override;
    void paint(QPainter* painter, const QStyleOptionGraphicsItem* option, QWidget* widget) override;

    QJsonObject toJson() const override;
    void fromJson(const QJsonObject& object) override;

  private:
    qreal snapCoveRadius() const;
    qreal snapCoveBorderWidth() const;

    QRectF snapCoveRect_;
};

}
