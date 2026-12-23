// @Author      ：幸运锦鲤
// @Time        : 2026-11-30
// @version     : C++
// @Update time : 2026-12-23
// @Description : 视频文件信息探测实现

#include <snapcove/SnapCoveVideoProbe.h>

#include <QFileInfo>

extern "C"
{
#include <libavformat/avformat.h>
}

namespace snapcove
{

bool snapCoveProbeVideoFile(const QString& path, SnapCoveVideoProbeResult* result, QString* error)
{
    if (error)
    {
        error->clear();
    }
    if (!result)
    {
        if (error)
        {
            *error = QStringLiteral("探测结果缓冲区为空");
        }
        return false;
    }
    if (!QFileInfo::exists(path))
    {
        if (error)
        {
            *error = QStringLiteral("视频文件不存在: %1").arg(path);
        }
        return false;
    }

    AVFormatContext* context = nullptr;
    const QByteArray utf8Path = path.toUtf8();
    int ret = avformat_open_input(&context, utf8Path.constData(), nullptr, nullptr);
    if (ret < 0 || !context)
    {
        if (error)
        {
            *error = QStringLiteral("视频打开失败 (%1)").arg(ret);
        }
        return false;
    }
    ret = avformat_find_stream_info(context, nullptr);
    if (ret < 0)
    {
        avformat_close_input(&context);
        if (error)
        {
            *error = QStringLiteral("视频流信息读取失败 (%1)").arg(ret);
        }
        return false;
    }

    const int streamIndex = av_find_best_stream(context, AVMEDIA_TYPE_VIDEO, -1, -1, nullptr, 0);
    if (streamIndex < 0)
    {
        avformat_close_input(&context);
        if (error)
        {
            *error = QStringLiteral("视频中没有可用的视频流");
        }
        return false;
    }

    AVStream* stream = context->streams[streamIndex];
    result->width = stream->codecpar ? stream->codecpar->width : 0;
    result->height = stream->codecpar ? stream->codecpar->height : 0;

    qint64 durationMs = 0;
    if (stream->duration != AV_NOPTS_VALUE && stream->time_base.den > 0)
    {
        durationMs = qint64(stream->duration * 1000.0 * av_q2d(stream->time_base));
    }
    else if (context->duration != AV_NOPTS_VALUE)
    {
        durationMs = context->duration / (AV_TIME_BASE / 1000);
    }

    int frames = 0;
    if (stream->nb_frames > 0)
    {
        frames = int(stream->nb_frames);
    }
    else
    {
        AVPacket* packet = av_packet_alloc();
        if (packet)
        {
            while (av_read_frame(context, packet) >= 0)
            {
                if (packet->stream_index == streamIndex)
                {
                    ++frames;
                }
                av_packet_unref(packet);
            }
            av_packet_free(&packet);
        }
    }

    result->frames = frames;
    result->durationMs = durationMs;
    avformat_close_input(&context);

    if (frames <= 0)
    {
        if (error)
        {
            *error = QStringLiteral("视频帧数为 0");
        }
        return false;
    }
    return true;
}

}
