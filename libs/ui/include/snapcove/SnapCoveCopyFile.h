// @Author      ：幸运锦鲤
// @Time        : 2026-12-05
// @version     : C++
// @Update time : 2026-12-23
// @Description : 复制图片文件写入辅助

#pragma once

#include <QByteArray>
#include <QImage>
#include <QString>

namespace snapcove
{

struct SnapCoveCopyFileResult
{
    QString filePath;
    QString format;
    QString error;
};

bool snapCoveWriteCopyImageFile(const QImage& image, const QByteArray& pngBytes,
                                const QString& requestedFormat, int quality,
                                SnapCoveCopyFileResult* result);

}
