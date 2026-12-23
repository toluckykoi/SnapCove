// @Author      ：幸运锦鲤
// @Time        : 2026-11-17
// @version     : C++
// @Update time : 2026-12-23
// @Description : 录屏端到端校验数据结构与 MP4/GIF 输出验证接口

#pragma once

#include <QString>

namespace snapcove
{

struct SnapCoveRecordE2eVerification
{
    bool ok = false;
    int mp4Frames = -1;
    qint64 mp4DurationMs = -1;
    int mp4Width = -1;
    int mp4Height = -1;
    int gifFrames = -1;
    int gifWidth = -1;
    int gifHeight = -1;
    bool gifLoop = false;
    int mouseMoveEvents = -1;
    int mouseClickEvents = -1;
    int keyEvents = -1;
    int logicalFrames = -1;
    int physicalFrames = -1;
    QString error;
};

bool snapCoveVerifyRecordOutputs(const QString& mp4Path, const QString& gifPath,
                                 const QString& recordDirectory, SnapCoveRecordE2eVerification* out,
                                 QString* error);

}
