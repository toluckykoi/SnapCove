// @Author      ：幸运锦鲤
// @Time        : 2026-11-22
// @version     : C++
// @Update time : 2026-12-23
// @Description : 中间帧轨道读写

#pragma once

#include <snapcove/SnapCoveRecordTypes.h>

#include <QFile>
#include <QImage>
#include <QSize>
#include <QString>
#include <QVector>

#include <cstdint>

namespace snapcove
{

class SnapCoveIntermediateTrackWriter final
{
  public:
    SnapCoveIntermediateTrackWriter();
    ~SnapCoveIntermediateTrackWriter();

    SnapCoveIntermediateTrackWriter(const SnapCoveIntermediateTrackWriter&) = delete;
    SnapCoveIntermediateTrackWriter& operator=(const SnapCoveIntermediateTrackWriter&) = delete;

    bool open(const QString& directory, const QSize& frameSize, int targetFps, int qualityLevel,
              bool hardwareAcceleration, QString* error = nullptr);
    bool isOpen() const;

    qint64 appendFrame(const QImage& frame, qint64 timestampMs, QString* error = nullptr);

    bool finish(QString* error = nullptr);

    QSize frameSize() const;
    qint64 logicalCount() const;
    qint64 physicalCount() const;
    qint64 encodedBytes() const;

  private:
    struct Private;
    Private* d = nullptr;

    QFile snapCoveIndexFile_;
    QSize snapCoveFrameSize_;
    qint64 snapCoveLogical_ = 0;
    qint64 snapCovePhysical_ = 0;
    quint64 snapCoveLastFrameHash_ = 0;
    bool snapCoveHasLastFrameHash_ = false;
};

class SnapCoveIntermediateTrackReader final
{
  public:
    SnapCoveIntermediateTrackReader();
    ~SnapCoveIntermediateTrackReader();

    SnapCoveIntermediateTrackReader(const SnapCoveIntermediateTrackReader&) = delete;
    SnapCoveIntermediateTrackReader& operator=(const SnapCoveIntermediateTrackReader&) = delete;

    bool open(const QString& directory, QString* error = nullptr);
    bool isOpen() const;
    void close();

    QSize frameSize() const;
    qint64 logicalCount() const;
    qint64 physicalCount() const;

    qint64 timestampAt(qint64 logicalIndex) const;
    qint64 physicalIdAt(qint64 logicalIndex) const;

    QImage decodeFrame(qint64 logicalIndex, QString* error = nullptr) const;

  private:
    struct Entry
    {
        qint64 physicalId = 0;
        qint64 timestampMs = 0;
    };
    struct DecodedFrame
    {
        qint64 physicalId = 0;
        QImage image;
    };

    bool decodeInto(qint64 physicalId, QImage* image, QString* error) const;

    struct Private;
    Private* d = nullptr;

    QString snapCoveVideoPath_;
    QVector<Entry> snapCoveEntries_;
    QVector<qint64> snapCovePhysicalIds_;
    mutable QVector<DecodedFrame> snapCoveCache_;
    QSize snapCoveFrameSize_;
    qint64 snapCovePhysicalCount_ = 0;
};

inline qint64 snapCoveLogicalIndexAt(const SnapCoveIntermediateTrackReader& reader,
                                     qint64 timestampMs)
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

inline QImage snapCoveDecodeFrameCached(const SnapCoveIntermediateTrackReader& reader,
                                        qint64 logicalIndex, qint64* previousPhysical,
                                        QImage* previous, QString* error)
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
