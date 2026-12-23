// @Author      ：幸运锦鲤
// @Time        : 2026-11-30
// @version     : C++
// @Update time : 2026-12-23
// @Description : 路径马赛克标注图元

#pragma once

#include <snapcove/SnapCoveAnnotationItem.h>

#include <QPainterPath>

namespace snapcove
{

class SnapCovePathPixelateAnnotationItem final : public SnapCoveAnnotationItem
{
  public:
    enum class Mode
    {
        MosaicPath,
        BlurPath,
        PixelEraser
    };

    explicit SnapCovePathPixelateAnnotationItem(Mode mode);

    Mode mode() const;
    void appendPoint(const QPointF& point);
    void setPoints(const QVector<QPointF>& points);
    const QVector<QPointF>& points() const;

    QString typeId() const override;
    QRectF geometryRect() const override;
    void setGeometryRect(const QRectF& rect) override;
    void setGeometryInteractive(bool interactive) override;
    bool hitTest(const QPointF& point, qreal tolerance) const override;

    void setStyle(const SnapCoveAnnotationStyle& style) override;
    void setBackgroundImage(const QImage& image) override;
    void setPreviewMode(bool preview) override;

    QRectF boundingRect() const override;
    QPainterPath shape() const override;
    void paint(QPainter* painter, const QStyleOptionGraphicsItem* option, QWidget* widget) override;

    QJsonObject toJson() const override;
    void fromJson(const QJsonObject& object) override;

  private:
    qreal snapCoveBrushWidth() const;
    QPainterPath snapCoveBuildCenterPath() const;
    const QPainterPath& snapCoveCenterPath() const;
    const QPainterPath& snapCoveBrushPath() const;
    void snapCoveEnsurePathCaches() const;
    void snapCoveInvalidatePathCaches();
    void snapCoveRegenerate();

    Mode snapCoveMode_ = Mode::MosaicPath;
    QVector<QPointF> snapCovePoints_;
    QImage snapCoveCache_;
    QRect snapCoveCacheRect_;
    mutable QPainterPath snapCoveCenterPathCache_;
    mutable QPainterPath snapCoveBrushPathCache_;
    mutable QPainterPath snapCoveHitPathCache_;
    mutable QRectF snapCoveBoundsCache_;
    mutable qreal snapCoveHitPathWidth_ = -1.0;
    mutable bool snapCovePathCachesValid_ = false;
    bool snapCoveCacheDirty_ = true;
    bool snapCoveGeometryInteractive_ = false;
};

}
