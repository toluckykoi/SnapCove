// @Author      ：幸运锦鲤
// @Time        : 2026-11-12
// @version     : C++
// @Update time : 2026-12-23
// @Description : 标注场景

#pragma once

#include <QGraphicsScene>
#include <QImage>
#include <QRectF>
#include <QVector>

class QGraphicsPixmapItem;

namespace snapcove
{

class SnapCoveAnnotationItem;

class SnapCoveAnnotationScene final : public QGraphicsScene
{
    Q_OBJECT

  public:
    explicit SnapCoveAnnotationScene(QObject* parent = nullptr);
    ~SnapCoveAnnotationScene() override;

    void setBackgroundImage(const QImage& image);
    void setBackgroundImage(const QImage& image, bool materializePixmap);
    const QImage& backgroundImage() const;

    void setBackgroundItemVisible(bool visible);
    bool isBackgroundItemVisible() const;

    void addAnnotationItem(SnapCoveAnnotationItem* item);
    void removeAnnotationItem(SnapCoveAnnotationItem* item);
    QVector<SnapCoveAnnotationItem*> annotationItems() const;

    QImage renderImage() const;
    QImage renderImage(const QRectF& sourceRect) const;

  private:
    QImage snapCoveBackground_;
    QGraphicsPixmapItem* snapCoveBackgroundItem_ = nullptr;
};

}
