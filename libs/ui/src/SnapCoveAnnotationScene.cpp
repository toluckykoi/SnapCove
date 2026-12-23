// @Author      ：幸运锦鲤
// @Time        : 2026-11-12
// @version     : C++
// @Update time : 2026-12-23
// @Description : 标注场景实现

#include <snapcove/SnapCoveAnnotationScene.h>

#include <snapcove/SnapCoveAnnotationItem.h>

#include <QGraphicsPixmapItem>
#include <QPainter>
#include <QPixmap>

#include <algorithm>

namespace snapcove
{

SnapCoveAnnotationScene::SnapCoveAnnotationScene(QObject* parent) : QGraphicsScene(parent)
{
    setItemIndexMethod(QGraphicsScene::NoIndex);
}

SnapCoveAnnotationScene::~SnapCoveAnnotationScene() = default;

void SnapCoveAnnotationScene::setBackgroundImage(const QImage& image)
{
    setBackgroundImage(image, true);
}

void SnapCoveAnnotationScene::setBackgroundImage(const QImage& image, bool materializePixmap)
{
    snapCoveBackground_ = image;
    if (!snapCoveBackgroundItem_)
    {
        snapCoveBackgroundItem_ = new QGraphicsPixmapItem();
        snapCoveBackgroundItem_->setZValue(-10000.0);
        snapCoveBackgroundItem_->setAcceptedMouseButtons(Qt::NoButton);
        addItem(snapCoveBackgroundItem_);
    }
    if (materializePixmap)
    {
        snapCoveBackgroundItem_->setPixmap(QPixmap::fromImage(image));
    }
    else
    {
        snapCoveBackgroundItem_->setPixmap(QPixmap());
    }
    setSceneRect(image.isNull() ? QRectF() : QRectF(0.0, 0.0, image.width(), image.height()));
}

const QImage& SnapCoveAnnotationScene::backgroundImage() const
{
    return snapCoveBackground_;
}

void SnapCoveAnnotationScene::setBackgroundItemVisible(bool visible)
{
    if (snapCoveBackgroundItem_)
    {
        if (visible && snapCoveBackgroundItem_->pixmap().isNull() && !snapCoveBackground_.isNull())
        {
            snapCoveBackgroundItem_->setPixmap(QPixmap::fromImage(snapCoveBackground_));
        }
        snapCoveBackgroundItem_->setVisible(visible);
    }
}

bool SnapCoveAnnotationScene::isBackgroundItemVisible() const
{
    return snapCoveBackgroundItem_ && snapCoveBackgroundItem_->isVisible();
}

void SnapCoveAnnotationScene::addAnnotationItem(SnapCoveAnnotationItem* item)
{
    if (!item)
    {
        return;
    }
    item->setBackgroundImage(snapCoveBackground_);
    if (item->scene() != this)
    {
        addItem(item);
    }
    update();
}

void SnapCoveAnnotationScene::removeAnnotationItem(SnapCoveAnnotationItem* item)
{
    if (!item)
    {
        return;
    }
    if (item->scene() == this)
    {
        removeItem(item);
    }
    update();
}

QVector<SnapCoveAnnotationItem*> SnapCoveAnnotationScene::annotationItems() const
{
    QVector<SnapCoveAnnotationItem*> result;
    const QList<QGraphicsItem*> ordered = items(Qt::AscendingOrder);
    for (QGraphicsItem* item : ordered)
    {
        if (item->parentItem())
        {
            continue;
        }
        if (auto* annotation = dynamic_cast<SnapCoveAnnotationItem*>(item))
        {
            result.append(annotation);
        }
    }
    return result;
}

QImage SnapCoveAnnotationScene::renderImage() const
{
    if (snapCoveBackground_.isNull())
    {
        return {};
    }
    return renderImage(QRectF(snapCoveBackground_.rect()));
}

QImage SnapCoveAnnotationScene::renderImage(const QRectF& sourceRect) const
{
    if (snapCoveBackground_.isNull())
    {
        return {};
    }
    const QRect source = sourceRect.toAlignedRect().intersected(snapCoveBackground_.rect());
    if (source.isEmpty())
    {
        return {};
    }

    QImage image(source.size(), QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::transparent);
    QPainter painter(&image);
    painter.setRenderHint(QPainter::Antialiasing, true);
    painter.setRenderHint(QPainter::TextAntialiasing, true);
    painter.setRenderHint(QPainter::SmoothPixmapTransform, true);
    painter.translate(-source.topLeft());
    painter.drawImage(0, 0, snapCoveBackground_);

    const QVector<SnapCoveAnnotationItem*> annotations = annotationItems();
    for (SnapCoveAnnotationItem* item : annotations)
    {
        if (!item || !item->isVisible())
        {
            continue;
        }
        painter.save();
        painter.setOpacity(item->opacity());
        item->paint(&painter, nullptr, nullptr);
        painter.restore();
    }
    painter.end();
    return image;
}

}
