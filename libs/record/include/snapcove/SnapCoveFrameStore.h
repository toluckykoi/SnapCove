// @Author      ：幸运锦鲤
// @Time        : 2026-11-17
// @version     : C++
// @Update time : 2026-12-23
// @Description : 帧存储读写与帧缓存解码

#pragma once

#include <snapcove/SnapCoveRecordTypes.h>

#include <QFile>
#include <QImage>
#include <QString>
#include <QVector>

#include <cstdint>
#include <cstdio>

namespace snapcove
{

class SnapCoveFrameStoreWriter final
{
  public:
    SnapCoveFrameStoreWriter();
    ~SnapCoveFrameStoreWriter();

    SnapCoveFrameStoreWriter(const SnapCoveFrameStoreWriter&) = delete;
    SnapCoveFrameStoreWriter& operator=(const SnapCoveFrameStoreWriter&) = delete;

    bool open(const QString& framesPath, const QString& indexesPath, const QSize& frameSize,
              QString* error = nullptr);
    bool isOpen() const;

    qint64 appendFrame(const QImage& frame, qint64 timestampMs, QString* error = nullptr);

    bool finish(QString* error = nullptr);

    QSize frameSize() const;
    qint64 logicalCount() const;
    qint64 physicalCount() const;

  private:
    std::FILE* snapCoveFrames_ = nullptr;
    std::FILE* snapCoveIndexes_ = nullptr;
    QSize snapCoveFrameSize_;
    qint64 snapCoveLogical_ = 0;
    qint64 snapCovePhysical_ = 0;
    QImage snapCovePreviousFrame_;
    qint64 snapCovePreviousPhysical_ = -1;
    qint64 snapCoveDuplicateFrames_ = 0;
    bool snapCoveFailed_ = false;
};

class SnapCoveFrameStoreReader final
{
  public:
    SnapCoveFrameStoreReader();
    ~SnapCoveFrameStoreReader();

    SnapCoveFrameStoreReader(const SnapCoveFrameStoreReader&) = delete;
    SnapCoveFrameStoreReader& operator=(const SnapCoveFrameStoreReader&) = delete;

    bool open(const QString& framesPath, const QString& indexesPath = QString(),
              QString* error = nullptr);
    bool isOpen() const;
    void close();

    QSize frameSize() const;
    qint64 logicalCount() const;
    qint64 physicalCount() const;

    qint64 timestampAt(qint64 logicalIndex) const;
    qint64 physicalIdAt(qint64 logicalIndex) const;

    QImage decodeFrame(qint64 logicalIndex, QString* error = nullptr) const;

  private:
    QString snapCoveFramesPath_;
    mutable QFile snapCoveFramesFile_;
    QVector<qint64> snapCovePhysicalIds_;
    QVector<qint64> snapCoveTimestamps_;
    QVector<qint64> snapCoveOffsets_;
    QSize snapCoveFrameSize_;
    qint64 snapCovePhysicalCount_ = 0;
};

inline qint64 snapCoveLogicalIndexAt(const SnapCoveFrameStoreReader& reader, qint64 timestampMs)
{
    qint64 low = 0;
    qint64 high = reader.logicalCount() - 1;
    while (low < high)
    {
        const qint64 mid = (low + high + 1) / 2;
        if (reader.timestampAt(mid) <= timestampMs)
        {
            low = mid;
        }
        else
        {
            high = mid - 1;
        }
    }
    return low < 0 ? 0 : low;
}

inline QImage snapCoveDecodeFrameCached(const SnapCoveFrameStoreReader& reader, qint64 logicalIndex,
                                        qint64* previousPhysical, QImage* previous, QString* error)
{
    const qint64 physical = reader.physicalIdAt(logicalIndex);
    if (previous && previousPhysical && physical == *previousPhysical && !previous->isNull())
    {
        return *previous;
    }
    const QImage frame = reader.decodeFrame(logicalIndex, error);
    if (frame.isNull())
    {
        return frame;
    }
    if (previous)
    {
        *previous = frame;
    }
    if (previousPhysical)
    {
        *previousPhysical = physical;
    }
    return frame;
}

}
