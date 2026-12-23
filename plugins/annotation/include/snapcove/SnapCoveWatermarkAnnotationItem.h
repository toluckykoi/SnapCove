// @Author      ：幸运锦鲤
// @Time        : 2026-11-22
// @version     : C++
// @Update time : 2026-12-23
// @Description : 水印标注图元

#pragma once

#include <snapcove/SnapCoveAnnotationItem.h>

namespace snapcove
{

class SnapCoveWatermarkAnnotationItem final : public SnapCoveAnnotationItem
{
  public:
    SnapCoveWatermarkAnnotationItem();

    QString typeId() const override;
    QRectF geometryRect() const override;
    void setGeometryRect(const QRectF& rect) override;
    bool hitTest(const QPointF& point, qreal tolerance) const override;

    bool supportsTextEditing() const override;
    void setTextContent(const QString& text) override;
    QString textContent() const override;

    QRectF boundingRect() const override;
    void paint(QPainter* painter, const QStyleOptionGraphicsItem* option, QWidget* widget) override;

    QJsonObject toJson() const override;
    void fromJson(const QJsonObject& object) override;

  private:
    QRectF snapCoveRect_;
    QString snapCoveText_;
};

}
