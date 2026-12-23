// @Author      ：幸运锦鲤
// @Time        : 2026-11-17
// @version     : C++
// @Update time : 2026-12-23
// @Description : 录制特效与摄像头轨道读取

#pragma once

#include <snapcove/SnapCoveRecordTypes.h>

#include <QFile>
#include <QImage>
#include <QVector>

#include <memory>

namespace snapcove
{

class SnapCoveEventTrackWriter;
struct SnapCoveEventTrackSnapshot;

class SnapCoveCameraTrackReader final
{
  public:
    bool load(const QString& path, QString* error = nullptr);
    bool isEmpty() const
    {
        return snapCoveEntries_.isEmpty();
    }

    QImage frameAt(qint64 timestampMs) const;

  private:
    struct Entry
    {
        qint64 timestampMs = 0;
        qint64 offset = 0;
        int size = 0;
    };

    std::unique_ptr<QFile> snapCoveFile_;
    QVector<Entry> snapCoveEntries_;
    mutable int snapCoveLastIndex_ = -1;
    mutable QImage snapCoveLastFrame_;
};

class SnapCoveRecordEffects final
{
  public:
    explicit SnapCoveRecordEffects(const SnapCoveEventTrackWriter& eventTrack);

    static QImage apply(const QImage& frame, const SnapCoveEventTrackWriter& eventTrack,
                        qint64 fromMs, qint64 toMs, const SnapCoveRecordSession& session,
                        const SnapCoveRecordConfig* config);
    static QImage apply(const QImage& frame, const SnapCoveEventTrackSnapshot& track, qint64 fromMs,
                        qint64 toMs, const SnapCoveRecordSession& session,
                        const SnapCoveRecordConfig* config);

    static void drawCameraOverlay(QImage* frame, const QImage& cameraFrame,
                                  const SnapCoveRecordConfig& config);

  private:
    const SnapCoveEventTrackWriter& snapCoveEventTrack_;
};

}
