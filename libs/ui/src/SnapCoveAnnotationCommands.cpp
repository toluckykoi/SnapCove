// @Author      ：幸运锦鲤
// @Time        : 2026-11-12
// @version     : C++
// @Update time : 2026-12-23
// @Description : 标注撤销 / 重做命令实现

#include <snapcove/SnapCoveAnnotationCommands.h>

#include <snapcove/SnapCoveAnnotationItem.h>
#include <snapcove/SnapCoveAnnotationScene.h>

#include <QDateTime>

#include <utility>

namespace snapcove
{

namespace
{

constexpr qint64 snapCoveMergeWindowMs = 1000;

qint64 snapCoveNowMs()
{
    return QDateTime::currentMSecsSinceEpoch();
}

void snapCoveAddItems(SnapCoveAnnotationScene* scene, const QVector<SnapCoveAnnotationItem*>& items)
{
    if (!scene)
    {
        return;
    }
    for (SnapCoveAnnotationItem* item : items)
    {
        if (item && item->scene() != scene)
        {
            scene->addAnnotationItem(item);
        }
    }
}

void snapCoveRemoveItems(SnapCoveAnnotationScene* scene,
                         const QVector<SnapCoveAnnotationItem*>& items)
{
    if (!scene)
    {
        return;
    }
    for (SnapCoveAnnotationItem* item : items)
    {
        if (item && item->scene() == scene)
        {
            scene->removeAnnotationItem(item);
        }
    }
}

}

SnapCoveAddAnnotationItemsCommand::SnapCoveAddAnnotationItemsCommand(
    SnapCoveAnnotationScene* scene, QVector<SnapCoveAnnotationItem*> items, const QString& text,
    QUndoCommand* parent)
    : QUndoCommand(text, parent), snapCoveScene_(scene), snapCoveItems_(std::move(items))
{
}

void SnapCoveAddAnnotationItemsCommand::undo()
{
    snapCoveRemoveItems(snapCoveScene_, snapCoveItems_);
}

void SnapCoveAddAnnotationItemsCommand::redo()
{
    snapCoveAddItems(snapCoveScene_, snapCoveItems_);
}

SnapCoveRemoveAnnotationItemsCommand::SnapCoveRemoveAnnotationItemsCommand(
    SnapCoveAnnotationScene* scene, QVector<SnapCoveAnnotationItem*> items, const QString& text,
    QUndoCommand* parent)
    : QUndoCommand(text, parent), snapCoveScene_(scene), snapCoveItems_(std::move(items))
{
}

void SnapCoveRemoveAnnotationItemsCommand::undo()
{
    snapCoveAddItems(snapCoveScene_, snapCoveItems_);
}

void SnapCoveRemoveAnnotationItemsCommand::redo()
{
    snapCoveRemoveItems(snapCoveScene_, snapCoveItems_);
}

SnapCoveClearAnnotationsCommand::SnapCoveClearAnnotationsCommand(
    SnapCoveAnnotationScene* scene, QVector<SnapCoveAnnotationItem*> items, const QString& text,
    QUndoCommand* parent)
    : QUndoCommand(text, parent), snapCoveScene_(scene), snapCoveItems_(std::move(items))
{
}

void SnapCoveClearAnnotationsCommand::undo()
{
    snapCoveAddItems(snapCoveScene_, snapCoveItems_);
}

void SnapCoveClearAnnotationsCommand::redo()
{
    snapCoveRemoveItems(snapCoveScene_, snapCoveItems_);
}

SnapCoveGeometryCommand::SnapCoveGeometryCommand(SnapCoveAnnotationScene* scene,
                                                 QVector<Entry> entries, const QString& text,
                                                 QUndoCommand* parent)
    : QUndoCommand(text, parent), snapCoveScene_(scene), snapCoveEntries_(std::move(entries)),
      snapCoveTimestamp_(snapCoveNowMs())
{
    Q_UNUSED(snapCoveScene_)
}

void SnapCoveGeometryCommand::undo()
{
    for (const Entry& entry : snapCoveEntries_)
    {
        if (entry.item)
        {
            entry.item->setGeometryRect(entry.oldRect);
        }
    }
}

void SnapCoveGeometryCommand::redo()
{
    for (const Entry& entry : snapCoveEntries_)
    {
        if (entry.item)
        {
            entry.item->setGeometryRect(entry.newRect);
        }
    }
}

int SnapCoveGeometryCommand::id() const
{
    return 2202;
}

bool SnapCoveGeometryCommand::mergeWith(const QUndoCommand* other)
{
    const auto* incoming = dynamic_cast<const SnapCoveGeometryCommand*>(other);
    if (!incoming || incoming->snapCoveEntries_.size() != snapCoveEntries_.size())
    {
        return false;
    }
    if (incoming->snapCoveTimestamp_ - snapCoveTimestamp_ > snapCoveMergeWindowMs)
    {
        return false;
    }
    for (int index = 0; index < snapCoveEntries_.size(); ++index)
    {
        if (snapCoveEntries_.at(index).item != incoming->snapCoveEntries_.at(index).item)
        {
            return false;
        }
    }
    for (int index = 0; index < snapCoveEntries_.size(); ++index)
    {
        snapCoveEntries_[index].newRect = incoming->snapCoveEntries_.at(index).newRect;
    }
    snapCoveTimestamp_ = incoming->snapCoveTimestamp_;
    return true;
}

SnapCoveStyleCommand::SnapCoveStyleCommand(QVector<Entry> entries, const QString& text,
                                           QUndoCommand* parent)
    : QUndoCommand(text, parent), snapCoveEntries_(std::move(entries)),
      snapCoveTimestamp_(snapCoveNowMs())
{
}

void SnapCoveStyleCommand::undo()
{
    for (const Entry& entry : snapCoveEntries_)
    {
        if (!entry.item)
        {
            continue;
        }
        entry.item->setStyle(entry.oldStyle);
        entry.item->setGeometryRect(entry.oldRect);
    }
}

void SnapCoveStyleCommand::redo()
{
    for (const Entry& entry : snapCoveEntries_)
    {
        if (!entry.item)
        {
            continue;
        }
        entry.item->setStyle(entry.newStyle);
        entry.item->setGeometryRect(entry.newRect);
    }
}

int SnapCoveStyleCommand::id() const
{
    return 2201;
}

bool SnapCoveStyleCommand::mergeWith(const QUndoCommand* other)
{
    const auto* incoming = dynamic_cast<const SnapCoveStyleCommand*>(other);
    if (!incoming || incoming->snapCoveEntries_.size() != snapCoveEntries_.size())
    {
        return false;
    }
    if (incoming->snapCoveTimestamp_ - snapCoveTimestamp_ > snapCoveMergeWindowMs)
    {
        return false;
    }
    for (int index = 0; index < snapCoveEntries_.size(); ++index)
    {
        if (snapCoveEntries_.at(index).item != incoming->snapCoveEntries_.at(index).item)
        {
            return false;
        }
    }
    for (int index = 0; index < snapCoveEntries_.size(); ++index)
    {
        snapCoveEntries_[index].newStyle = incoming->snapCoveEntries_.at(index).newStyle;
        snapCoveEntries_[index].newRect = incoming->snapCoveEntries_.at(index).newRect;
    }
    snapCoveTimestamp_ = incoming->snapCoveTimestamp_;
    return true;
}

SnapCoveTextCommand::SnapCoveTextCommand(SnapCoveAnnotationItem* item, const QString& oldText,
                                         const QString& newText, const QRectF& oldRect,
                                         const QRectF& newRect, const QString& text,
                                         QUndoCommand* parent)
    : QUndoCommand(text, parent), snapCoveItem_(item), snapCoveOldText_(oldText),
      snapCoveNewText_(newText), snapCoveOldRect_(oldRect), snapCoveNewRect_(newRect)
{
}

void SnapCoveTextCommand::snapCoveApply(const QString& text, const QRectF& rect)
{
    if (!snapCoveItem_)
    {
        return;
    }
    snapCoveItem_->setTextContent(text);
    snapCoveItem_->setGeometryRect(rect);
}

void SnapCoveTextCommand::undo()
{
    snapCoveApply(snapCoveOldText_, snapCoveOldRect_);
}

void SnapCoveTextCommand::redo()
{
    snapCoveApply(snapCoveNewText_, snapCoveNewRect_);
}

SnapCoveItemSnapshotCommand::SnapCoveItemSnapshotCommand(QVector<Entry> entries,
                                                         const QString& text, QUndoCommand* parent)
    : QUndoCommand(text, parent), snapCoveEntries_(std::move(entries)),
      snapCoveTimestamp_(snapCoveNowMs())
{
}

void SnapCoveItemSnapshotCommand::undo()
{
    for (const Entry& entry : snapCoveEntries_)
    {
        if (entry.item)
        {
            entry.item->fromJson(entry.before);
        }
    }
}

void SnapCoveItemSnapshotCommand::redo()
{
    for (const Entry& entry : snapCoveEntries_)
    {
        if (entry.item)
        {
            entry.item->fromJson(entry.after);
        }
    }
}

int SnapCoveItemSnapshotCommand::id() const
{
    return 2203;
}

bool SnapCoveItemSnapshotCommand::mergeWith(const QUndoCommand* other)
{
    const auto* incoming = dynamic_cast<const SnapCoveItemSnapshotCommand*>(other);
    if (!incoming || incoming->snapCoveEntries_.size() != snapCoveEntries_.size())
    {
        return false;
    }
    if (incoming->snapCoveTimestamp_ - snapCoveTimestamp_ > snapCoveMergeWindowMs)
    {
        return false;
    }
    for (int index = 0; index < snapCoveEntries_.size(); ++index)
    {
        if (snapCoveEntries_.at(index).item != incoming->snapCoveEntries_.at(index).item)
        {
            return false;
        }
    }
    for (int index = 0; index < snapCoveEntries_.size(); ++index)
    {
        snapCoveEntries_[index].after = incoming->snapCoveEntries_.at(index).after;
    }
    snapCoveTimestamp_ = incoming->snapCoveTimestamp_;
    return true;
}

}
