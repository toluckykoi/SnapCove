// @Author      ：幸运锦鲤
// @Time        : 2026-11-12
// @version     : C++
// @Update time : 2026-12-23
// @Description : 标注撤销 / 重做命令

#pragma once

#include <snapcove/SnapCoveAnnotationTypes.h>

#include <QRectF>
#include <QString>
#include <QVector>

#include <QUndoCommand>

namespace snapcove
{

class SnapCoveAnnotationItem;
class SnapCoveAnnotationScene;

class SnapCoveAddAnnotationItemsCommand final : public QUndoCommand
{
  public:
    SnapCoveAddAnnotationItemsCommand(SnapCoveAnnotationScene* scene,
                                      QVector<SnapCoveAnnotationItem*> items, const QString& text,
                                      QUndoCommand* parent = nullptr);

    void undo() override;
    void redo() override;

  private:
    SnapCoveAnnotationScene* snapCoveScene_ = nullptr;
    QVector<SnapCoveAnnotationItem*> snapCoveItems_;
};

class SnapCoveRemoveAnnotationItemsCommand final : public QUndoCommand
{
  public:
    SnapCoveRemoveAnnotationItemsCommand(SnapCoveAnnotationScene* scene,
                                         QVector<SnapCoveAnnotationItem*> items,
                                         const QString& text, QUndoCommand* parent = nullptr);

    void undo() override;
    void redo() override;

  private:
    SnapCoveAnnotationScene* snapCoveScene_ = nullptr;
    QVector<SnapCoveAnnotationItem*> snapCoveItems_;
};

class SnapCoveClearAnnotationsCommand final : public QUndoCommand
{
  public:
    SnapCoveClearAnnotationsCommand(SnapCoveAnnotationScene* scene,
                                    QVector<SnapCoveAnnotationItem*> items, const QString& text,
                                    QUndoCommand* parent = nullptr);

    void undo() override;
    void redo() override;

  private:
    SnapCoveAnnotationScene* snapCoveScene_ = nullptr;
    QVector<SnapCoveAnnotationItem*> snapCoveItems_;
};

class SnapCoveGeometryCommand final : public QUndoCommand
{
  public:
    struct Entry
    {
        SnapCoveAnnotationItem* item = nullptr;
        QRectF oldRect;
        QRectF newRect;
    };

    SnapCoveGeometryCommand(SnapCoveAnnotationScene* scene, QVector<Entry> entries,
                            const QString& text, QUndoCommand* parent = nullptr);

    void undo() override;
    void redo() override;
    int id() const override;
    bool mergeWith(const QUndoCommand* other) override;

  private:
    SnapCoveAnnotationScene* snapCoveScene_ = nullptr;
    QVector<Entry> snapCoveEntries_;
    qint64 snapCoveTimestamp_ = 0;
};

class SnapCoveStyleCommand final : public QUndoCommand
{
  public:
    struct Entry
    {
        SnapCoveAnnotationItem* item = nullptr;
        SnapCoveAnnotationStyle oldStyle;
        SnapCoveAnnotationStyle newStyle;
        QRectF oldRect;
        QRectF newRect;
    };

    SnapCoveStyleCommand(QVector<Entry> entries, const QString& text,
                         QUndoCommand* parent = nullptr);

    void undo() override;
    void redo() override;
    int id() const override;
    bool mergeWith(const QUndoCommand* other) override;

  private:
    QVector<Entry> snapCoveEntries_;
    qint64 snapCoveTimestamp_ = 0;
};

class SnapCoveTextCommand final : public QUndoCommand
{
  public:
    SnapCoveTextCommand(SnapCoveAnnotationItem* item, const QString& oldText,
                        const QString& newText, const QRectF& oldRect, const QRectF& newRect,
                        const QString& text, QUndoCommand* parent = nullptr);

    void undo() override;
    void redo() override;

  private:
    void snapCoveApply(const QString& text, const QRectF& rect);

    SnapCoveAnnotationItem* snapCoveItem_ = nullptr;
    QString snapCoveOldText_;
    QString snapCoveNewText_;
    QRectF snapCoveOldRect_;
    QRectF snapCoveNewRect_;
};

class SnapCoveItemSnapshotCommand final : public QUndoCommand
{
  public:
    struct Entry
    {
        SnapCoveAnnotationItem* item = nullptr;
        QJsonObject before;
        QJsonObject after;
    };

    SnapCoveItemSnapshotCommand(QVector<Entry> entries, const QString& text,
                                QUndoCommand* parent = nullptr);

    void undo() override;
    void redo() override;
    int id() const override;
    bool mergeWith(const QUndoCommand* other) override;

  private:
    QVector<Entry> snapCoveEntries_;
    qint64 snapCoveTimestamp_ = 0;
};

}
