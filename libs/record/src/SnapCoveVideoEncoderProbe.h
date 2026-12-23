// @Author      ：幸运锦鲤
// @Time        : 2026-11-30
// @version     : C++
// @Update time : 2026-12-23
// @Description : 视频编码器选项、像素格式与能力探测

#pragma once

#include <QtGlobal>

#include <cstdint>

#if defined(SNAPCOVE_HAVE_FFMPEG)
extern "C"
{
#include <libavcodec/avcodec.h>
}
#endif

namespace snapcove
{

#if defined(SNAPCOVE_HAVE_FFMPEG)

void snapCoveApplyVideoEncoderOptions(AVCodecContext* context, const AVCodec* codec, bool hardware);

AVPixelFormat snapCoveSelectVideoEncoderPixelFormat(const AVCodec* codec);

bool snapCoveProbeVideoEncoder(const AVCodec* codec, int width, int height, int fps,
                               int64_t bitRate);

#endif

}
