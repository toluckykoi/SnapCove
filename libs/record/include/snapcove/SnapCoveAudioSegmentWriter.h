// @Author      ：幸运锦鲤
// @Time        : 2026-11-17
// @version     : C++
// @Update time : 2026-12-23
// @Description : 音频分段写入

#pragma once

#include <snapcove/SnapCoveRecordTypes.h>

#include <QByteArray>
#include <QMutex>
#include <QString>
#include <QVector>

#include <cstdint>

namespace snapcove
{

class SnapCoveAudioSegmentWriter final
{
  public:
    SnapCoveAudioSegmentWriter(const QString& kind);
    ~SnapCoveAudioSegmentWriter();

    bool startSegment(const QString& directory, qint64 timelineOffsetMs, int sampleRate,
                      int channels, QString* error = nullptr);
    bool writeSamples(const qint16* samples, int frames, int channels, QString* error = nullptr);
    bool finishSegment(QString* error = nullptr);

    void updateFormat(int sampleRate, int channels);

    bool isOpen() const;
    QVector<SnapCoveAudioSegment> segments() const;
    qint64 totalDurationMs() const;

    void reset();

  private:
    bool writeHeader(qint64 dataBytes, QString* error);
    bool finishSegmentLocked(QString* error);
    bool startSegmentLocked(const QString& directory, qint64 timelineOffsetMs, int sampleRate,
                            int channels, QString* error);
    bool flushPendingLocked(QString* error);

    mutable QMutex snapCoveMutex_;
    QString snapCoveKind_;
    QString snapCoveDirectory_;
    QVector<SnapCoveAudioSegment> snapCoveSegments_;
    FILE* snapCoveFile_ = nullptr;
    SnapCoveAudioSegment snapCoveCurrent_;
    qint64 snapCoveDataBytes_ = 0;
    qint64 snapCovePartCounter_ = 0;
    QByteArray snapCovePendingSamples_;
    bool snapCoveFormatLocked_ = false;
};

}
