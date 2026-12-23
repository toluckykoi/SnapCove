// @Author      ：幸运锦鲤
// @Time        : 2026-11-12
// @version     : C++
// @Update time : 2026-12-23
// @Description : 序号标注图元

#pragma once

#include <snapcove/SnapCoveAnnotationItem.h>

namespace snapcove
{

class SnapCoveNumberAnnotationItem final : public SnapCoveAnnotationItem
{
  public:
    SnapCoveNumberAnnotationItem();

    int number() const;
    void setNumber(int number);

    QString typeId() const override;
    QRectF geometryRect() const override;
    void setGeometryRect(const QRectF& rect) override;
    void setStyle(const SnapCoveAnnotationStyle& style) override;
    bool hitTest(const QPointF& point, qreal tolerance) const override;

    QRectF boundingRect() const override;
    void paint(QPainter* painter, const QStyleOptionGraphicsItem* option, QWidget* widget) override;

    QJsonObject toJson() const override;
    void fromJson(const QJsonObject& object) override;

  private:
    int snapCoveNumber_ = 1;
    QRectF snapCoveRect_;
};

}
