// @Author      ：幸运锦鲤
// @Time        : 2026-11-12
// @version     : C++
// @Update time : 2026-12-23
// @Description : 历史记录与历史快照数据结构

#pragma once

#include <QDateTime>
#include <QImage>
#include <QPoint>
#include <QRect>
#include <QSize>
#include <QString>

namespace snapcove
{

struct SnapCoveHistoryRecord
{
    qint64 id = 0;
    QString imagePath;
    QString thumbnailPath;
    QString sourceId;
    QSize imageSize;
    QDateTime createdAt;
    bool hasAnnotation = false;

    QString desktopPath;
    QPoint desktopOrigin;
    QRect selectionRect;
};

struct SnapCoveHistorySnapshot
{
    QImage desktopImage;
    QPoint desktopOrigin;
    QRect selectionRect;

    bool isValid() const
    {
        return !desktopImage.isNull() && !selectionRect.isEmpty();
    }
};

}
