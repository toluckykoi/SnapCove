// @Author      ：幸运锦鲤
// @Time        : 2026-11-12
// @version     : C++
// @Update time : 2026-12-23
// @Description : 文本标注图元

#pragma once

#include <snapcove/SnapCoveAnnotationItem.h>

#include <QColor>
#include <QFont>
#include <QImage>

#include <memory>

class QTextDocument;

namespace snapcove
{

class SnapCoveTextAnnotationItem final : public SnapCoveAnnotationItem
{
  public:
    SnapCoveTextAnnotationItem();
    ~SnapCoveTextAnnotationItem() override;

    QString typeId() const override;
    QRectF geometryRect() const override;
    void setGeometryRect(const QRectF& rect) override;
    bool hitTest(const QPointF& point, qreal tolerance) const override;

    void setStyle(const SnapCoveAnnotationStyle& style) override;

    bool supportsTextEditing() const override;
    void setTextContent(const QString& text) override;
    QString textContent() const override;

    QRectF boundingRect() const override;
    void paint(QPainter* painter, const QStyleOptionGraphicsItem* option, QWidget* widget) override;

    QJsonObject toJson() const override;
    void fromJson(const QJsonObject& object) override;

    QPointF textPosition() const;
    qreal textWidth() const;

  private:
    QFont snapCoveFont() const;
    void snapCoveEnsureDocument() const;
    void snapCoveInvalidateDocument();
    QSizeF snapCoveDocumentSize() const;
    qreal snapCoveOutlineExtent() const;

    QPointF snapCovePosition_;
    QString snapCoveText_;
    qreal snapCoveTextWidth_ = -1.0;
    mutable std::unique_ptr<QTextDocument> snapCoveDocument_;
    mutable bool snapCoveDocumentDirty_ = true;
    mutable QImage snapCoveOutlineCache_;
    mutable QColor snapCoveOutlineCacheColor_;
};

}
