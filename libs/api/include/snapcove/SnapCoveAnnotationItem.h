// @Author      ：幸运锦鲤
// @Time        : 2026-11-12
// @version     : C++
// @Update time : 2026-12-23
// @Description : 标注图元基类，定义样式、序列化与几何操作接口

#pragma once

#include <snapcove/SnapCoveAnnotationTypes.h>

#include <QGraphicsObject>
#include <QImage>
#include <QJsonArray>
#include <QJsonObject>
#include <QPointF>
#include <QRectF>
#include <QVector>

namespace snapcove
{

class SnapCoveAnnotationItem : public QGraphicsObject
{
  public:
    explicit SnapCoveAnnotationItem(QGraphicsItem* parent = nullptr);
    ~SnapCoveAnnotationItem() override = default;

    virtual QString typeId() const = 0;

    const SnapCoveAnnotationStyle& style() const;
    virtual void setStyle(const SnapCoveAnnotationStyle& style);

    virtual QRectF geometryRect() const = 0;
    virtual void setGeometryRect(const QRectF& rect) = 0;
    virtual void setGeometryInteractive(bool interactive)
    {
        Q_UNUSED(interactive)
    }

    virtual bool hitTest(const QPointF& point, qreal tolerance) const = 0;

    virtual void setBackgroundImage(const QImage& image);

    virtual void setPreviewMode(bool preview);

    virtual bool supportsTextEditing() const;
    virtual bool isEditing() const;
    virtual void setEditing(bool editing);
    virtual void setTextContent(const QString& text);
    virtual QString textContent() const;

    virtual bool hasVertexHandles() const;
    virtual QVector<QPointF> vertexHandles() const;
    virtual void moveVertexHandle(int index, const QPointF& point);

    virtual bool supportsMagnifierZoom() const;
    virtual qreal magnifierZoom() const;
    virtual void setMagnifierZoom(qreal zoom);

    virtual QJsonObject toJson() const;
    virtual void fromJson(const QJsonObject& object);

    static QJsonArray rectToJson(const QRectF& rect);
    static QRectF rectFromJson(const QJsonValue& value);
    static QJsonArray pointsToJson(const QVector<QPointF>& points);
    static QVector<QPointF> pointsFromJson(const QJsonValue& value);

  protected:
    void paintSelectionOutline(QPainter* painter) const;

    SnapCoveAnnotationStyle snapCoveStyle_;
    QImage snapCoveBackgroundImage_;
    bool snapCovePreviewMode_ = false;
    bool snapCoveEditing_ = false;
};

}
