// @Author      ：幸运锦鲤
// @Time        : 2026-11-17
// @version     : C++
// @Update time : 2026-12-23
// @Description : 长截图编码

#pragma once

#include <QSize>
#include <QString>

namespace snapcove
{

class SnapCoveLongShotStitcher;

class SnapCoveLongShotEncoder
{
  public:
    enum class Format
    {
        Png,
        Jpeg,
        WebP
    };

    static QSize snapCoveOutputSize(const SnapCoveLongShotStitcher& stitcher, bool horizontal);

    static bool snapCoveFormatForPath(const QString& path, Format* format);
    static bool snapCoveSupportsStreaming(Format format);
    static bool snapCoveCheckSize(Format format, int width, int height, QString* error);
    static bool snapCoveIsSuperLong(int width, int height);

    static bool snapCoveEncodeToFile(const SnapCoveLongShotStitcher& stitcher, const QString& path,
                                     Format format, int quality, bool horizontal, QString* error);
};

}
