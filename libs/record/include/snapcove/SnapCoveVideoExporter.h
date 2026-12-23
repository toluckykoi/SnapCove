// @Author      ：幸运锦鲤
// @Time        : 2026-11-17
// @version     : C++
// @Update time : 2026-12-23
// @Description : 视频导出

#pragma once

#include <snapcove/SnapCoveRecordTypes.h>

#include <QImage>

#include <functional>

namespace snapcove
{

class SnapCoveEventTrackWriter;

class SnapCoveMultiTrackRecorder;

class SnapCoveVideoExporter final
{
  public:
    static bool exportVideo(const QString& path, int qualityLevel,
                            const SnapCoveRecordConfig& config,
                            const SnapCoveRecordSession& session,
                            const SnapCoveEventTrackWriter& eventTrack, qint64 startMs,
                            qint64 endMs, const std::function<bool(int, int)>& progress,
                            const std::function<bool()>& cancelled, QString* error);
};

}
