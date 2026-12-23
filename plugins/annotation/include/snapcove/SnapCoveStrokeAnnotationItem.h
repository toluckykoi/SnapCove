// @Author      ：幸运锦鲤
// @Time        : 2026-11-12
// @version     : C++
// @Update time : 2026-12-23
// @Description : 画笔笔迹标注图元

#pragma once

#include <snapcove/SnapCoveAnnotationItem.h>

namespace snapcove
{

class SnapCoveStrokeAnnotationItem final : public SnapCoveAnnotationItem
{
  public:
    enum class Mode
    {
        Pen,
        Highlight,
        Marker
    };

    explicit SnapCoveStrokeAnnotationItem(Mode mode);

    Mode mode() const;
    void appendPoint(const QPointF& point);
    void setPoints(const QVector<QPointF>& points);
    int pointCount() const;
    const QVector<QPointF>& points() const;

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
    QPainterPath snapCoveBuildPath() const;
    qreal snapCoveExtent() const;

    Mode snapCoveMode_ = Mode::Pen;
    QVector<QPointF> snapCovePoints_;
};

}
