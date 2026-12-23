// @Author      ：幸运锦鲤
// @Time        : 2026-11-12
// @version     : C++
// @Update time : 2026-12-23
// @Description : 区域马赛克标注图元

#pragma once

#include <snapcove/SnapCoveAnnotationItem.h>

namespace snapcove
{

class SnapCovePixelateAnnotationItem final : public SnapCoveAnnotationItem
{
  public:
    enum class Mode
    {
        Mosaic,
        Blur,
        AutoMosaic,
        Erase
    };

    explicit SnapCovePixelateAnnotationItem(Mode mode);

    Mode mode() const;

    QString typeId() const override;
    QRectF geometryRect() const override;
    void setGeometryRect(const QRectF& rect) override;
    void setGeometryInteractive(bool interactive) override;
    bool hitTest(const QPointF& point, qreal tolerance) const override;

    void setStyle(const SnapCoveAnnotationStyle& style) override;
    void setBackgroundImage(const QImage& image) override;
    void setPreviewMode(bool preview) override;

    QRectF boundingRect() const override;
    void paint(QPainter* painter, const QStyleOptionGraphicsItem* option, QWidget* widget) override;

    QJsonObject toJson() const override;
    void fromJson(const QJsonObject& object) override;

  private:
    void snapCoveRegenerate();

    Mode snapCoveMode_ = Mode::Mosaic;
    QRectF snapCoveRect_;
    QImage snapCoveCache_;
    QRectF snapCoveCacheRect_;
    bool snapCoveCacheDirty_ = true;
    bool snapCoveGeometryInteractive_ = false;
};

}
