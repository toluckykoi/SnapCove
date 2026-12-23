// @Author      ：幸运锦鲤
// @Time        : 2026-11-22
// @version     : C++
// @Update time : 2026-12-23
// @Description : 选区历史管理

#pragma once

#include <snapcove/SnapCoveNavigationCursor.h>

#include <QRect>
#include <QString>
#include <QVector>

namespace snapcove
{

class SnapCoveSelectionHistory final
{
  public:
    void setCapacity(int capacity);
    int capacity() const;

    void push(const QRect& physical);

    bool isEmpty() const;
    int size() const;

    int index() const;
    void setIndex(int index);
    void reset();

    bool step(int delta, int* newIndex = nullptr);

    QRect at(int index) const;

    void clear(QString* error = nullptr);

    void setStorePath(const QString& path);
    QString storePath() const;
    bool load(QString* error = nullptr);
    bool save(QString* error = nullptr) const;

  private:
    SnapCoveNavigationCursor snapCoveCursor_;
    QVector<QRect> snapCoveItems_;
    QString snapCoveStorePath_;
    int snapCoveCapacity_ = 100;
};

}
