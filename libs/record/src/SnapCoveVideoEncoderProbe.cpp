// @Author      ：幸运锦鲤
// @Time        : 2026-11-30
// @version     : C++
// @Update time : 2026-12-23
// @Description : 视频编码器选项、像素格式与能力探测实现

#include "SnapCoveVideoEncoderProbe.h"

#include <QString>

#include <algorithm>
#include <cstring>
#include <mutex>
#include <string>
#include <unordered_map>

#if defined(SNAPCOVE_HAVE_FFMPEG)
extern "C"
{
#include <libavutil/opt.h>
}
#endif

namespace snapcove
{

#if defined(SNAPCOVE_HAVE_FFMPEG)

namespace
{

std::mutex snapCoveProbeCacheMutex;
std::unordered_map<std::string, bool> snapCoveProbeCache;

void snapCoveFillProbeFrame(AVFrame* frame)
{
    const int lumaBytes = std::min(frame->linesize[0], frame->width);
    for (int y = 0; y < frame->height; ++y)
    {
        std::memset(frame->data[0] + y * frame->linesize[0], 16, size_t(std::max(0, lumaBytes)));
    }

    const int chromaWidth = (frame->width + 1) / 2;
    const int chromaHeight = (frame->height + 1) / 2;
    if (frame->format == AV_PIX_FMT_YUV420P)
    {
        for (int y = 0; y < chromaHeight; ++y)
        {
            const int rowBytes = std::min(frame->linesize[1], chromaWidth);
            std::memset(frame->data[1] + y * frame->linesize[1], 128,
                        size_t(std::max(0, rowBytes)));
            const int rowBytesV = std::min(frame->linesize[2], chromaWidth);
            std::memset(frame->data[2] + y * frame->linesize[2], 128,
                        size_t(std::max(0, rowBytesV)));
        }
    }
    else if (frame->format == AV_PIX_FMT_NV12)
    {
        const int uvWidthBytes = chromaWidth * 2;
        for (int y = 0; y < chromaHeight; ++y)
        {
            const int rowBytes = std::min(frame->linesize[1], uvWidthBytes);
            std::memset(frame->data[1] + y * frame->linesize[1], 128,
                        size_t(std::max(0, rowBytes)));
        }
    }
}

}

void snapCoveApplyVideoEncoderOptions(AVCodecContext* context, const AVCodec* codec, bool hardware)
{
    if (!context || !context->priv_data || !codec)
    {
        return;
    }
    if (!hardware)
    {
        return;
    }

    if (std::strcmp(codec->name, "h264_nvenc") == 0)
    {
        av_opt_set(context->priv_data, "preset", "medium", 0);
        av_opt_set(context->priv_data, "tune", "ll", 0);
        av_opt_set(context->priv_data, "rc", "vbr", 0);
        av_opt_set_int(context->priv_data, "zerolatency", 1, 0);
    }
    else if (std::strcmp(codec->name, "h264_qsv") == 0)
    {
        av_opt_set(context->priv_data, "preset", "veryfast", 0);
        av_opt_set_int(context->priv_data, "async_depth", 1, 0);
        av_opt_set_int(context->priv_data, "look_ahead", 0, 0);
    }
    else if (std::strcmp(codec->name, "h264_amf") == 0)
    {
        av_opt_set(context->priv_data, "usage", "transcoding", 0);
        av_opt_set(context->priv_data, "quality", "speed", 0);
    }
    else if (std::strcmp(codec->name, "h264_videotoolbox") == 0)
    {

        av_opt_set_int(context->priv_data, "realtime", 1, 0);
        av_opt_set_int(context->priv_data, "allow_sw", 1, 0);
    }
}

AVPixelFormat snapCoveSelectVideoEncoderPixelFormat(const AVCodec* codec)
{
    if (!codec)
    {
        return AV_PIX_FMT_YUV420P;
    }

    bool hasYuv420p = false;
    bool hasNv12 = false;
#if LIBAVCODEC_VERSION_MAJOR >= 61
    const void* supported = nullptr;
    int count = 0;
    const int ret = avcodec_get_supported_config(nullptr, codec, AV_CODEC_CONFIG_PIX_FORMAT, 0,
                                                 &supported, &count);
    if (ret >= 0 && supported && count > 0)
    {
        const auto* formats = static_cast<const AVPixelFormat*>(supported);
        for (int i = 0; i < count; ++i)
        {
            if (formats[i] == AV_PIX_FMT_YUV420P)
            {
                hasYuv420p = true;
            }
            else if (formats[i] == AV_PIX_FMT_NV12)
            {
                hasNv12 = true;
            }
        }
    }
#else
    if (codec->pix_fmts)
    {
        for (const AVPixelFormat* format = codec->pix_fmts; *format != AV_PIX_FMT_NONE; ++format)
        {
            if (*format == AV_PIX_FMT_YUV420P)
            {
                hasYuv420p = true;
            }
            else if (*format == AV_PIX_FMT_NV12)
            {
                hasNv12 = true;
            }
        }
    }
#endif
    return hasYuv420p ? AV_PIX_FMT_YUV420P : (hasNv12 ? AV_PIX_FMT_NV12 : AV_PIX_FMT_YUV420P);
}

bool snapCoveProbeVideoEncoder(const AVCodec* codec, int width, int height, int fps,
                               int64_t bitRate)
{
    if (!codec || width <= 0 || height <= 0 || fps <= 0)
    {
        return false;
    }

    const QString cacheKey = QStringLiteral("%1|%2x%3@%4")
                                 .arg(QString::fromUtf8(codec->name))
                                 .arg(width)
                                 .arg(height)
                                 .arg(fps);
    const std::string key = cacheKey.toStdString();
    {
        std::lock_guard<std::mutex> lock(snapCoveProbeCacheMutex);
        const auto found = snapCoveProbeCache.find(key);
        if (found != snapCoveProbeCache.end())
        {
            return found->second;
        }
    }

    bool usable = false;
    const AVPixelFormat pixelFormat = snapCoveSelectVideoEncoderPixelFormat(codec);
    AVCodecContext* context = avcodec_alloc_context3(codec);
    if (context)
    {
        context->width = width;
        context->height = height;
        context->pix_fmt = pixelFormat;
        context->time_base = AVRational{1, fps};
        context->framerate = AVRational{fps, 1};
        context->gop_size = fps * 2;
        context->max_b_frames = 0;
        context->bit_rate = bitRate;
        snapCoveApplyVideoEncoderOptions(context, codec, true);

        if (avcodec_open2(context, codec, nullptr) >= 0 &&
            (context->pix_fmt == AV_PIX_FMT_YUV420P || context->pix_fmt == AV_PIX_FMT_NV12))
        {
            AVFrame* frame = av_frame_alloc();
            AVPacket* packet = av_packet_alloc();
            if (frame && packet)
            {
                frame->format = context->pix_fmt;
                frame->width = context->width;
                frame->height = context->height;
                if (av_frame_get_buffer(frame, 32) >= 0)
                {
                    snapCoveFillProbeFrame(frame);
                    frame->pts = 0;
                    int ret = avcodec_send_frame(context, frame);
                    if (ret >= 0)
                    {
                        ret = avcodec_receive_packet(context, packet);
                        if (ret >= 0)
                        {
                            usable = true;
                        }
                        else if (ret == AVERROR(EAGAIN) &&
                                 avcodec_send_frame(context, nullptr) >= 0)
                        {
                            for (int attempt = 0; attempt < 64; ++attempt)
                            {
                                ret = avcodec_receive_packet(context, packet);
                                if (ret >= 0)
                                {
                                    usable = true;
                                    break;
                                }
                                if (ret != AVERROR(EAGAIN))
                                {
                                    break;
                                }
                            }
                        }
                    }
                }
            }
            av_packet_free(&packet);
            av_frame_free(&frame);
        }
        avcodec_free_context(&context);
    }

    {
        std::lock_guard<std::mutex> lock(snapCoveProbeCacheMutex);
        snapCoveProbeCache[key] = usable;
    }
    return usable;
}

#endif

}
