// @Author      ：幸运锦鲤
// @Time        : 2026-11-30
// @version     : C++
// @Update time : 2026-12-23
// @Description : 视频文件信息探测

#pragma once

#include <QString>
#include <QtGlobal>

namespace snapcove
{

struct SnapCoveVideoProbeResult
{
    int frames = 0;
    qint64 durationMs = 0;
    int width = 0;
    int height = 0;
};

bool snapCoveProbeVideoFile(const QString& path, SnapCoveVideoProbeResult* result, QString* error);

}
