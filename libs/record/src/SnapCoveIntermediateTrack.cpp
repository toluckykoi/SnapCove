// @Author      ：幸运锦鲤
// @Time        : 2026-11-22
// @version     : C++
// @Update time : 2026-12-23
// @Description : 中间帧轨道读写实现

#include <snapcove/SnapCoveIntermediateTrack.h>

#include <QDebug>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <cstdio>
#include <cstring>

#include "SnapCoveVideoEncoderProbe.h"

extern "C"
{
#include <libavcodec/avcodec.h>
#include <libavfilter/avfilter.h>
#include <libavfilter/buffersink.h>
#include <libavfilter/buffersrc.h>
#include <libavformat/avformat.h>
#include <libavutil/avutil.h>
#include <libavutil/hwcontext.h>
#include <libavutil/imgutils.h>
#include <libavutil/opt.h>
#include <libavutil/pixdesc.h>
#include <libswscale/swscale.h>
}

#include <algorithm>
#include <atomic>
#include <mutex>
#include <thread>

namespace snapcove
{
namespace
{

std::once_flag snapCoveFfmpegOnce;

AVPixelFormat snapCoveSourcePixelFormat(QImage::Format format)
{
    switch (format)
    {
    case QImage::Format_RGB32:
    case QImage::Format_ARGB32:
    case QImage::Format_ARGB32_Premultiplied:
        return AV_PIX_FMT_BGRA;
    case QImage::Format_RGB888:
        return AV_PIX_FMT_RGB24;
    case QImage::Format_BGR888:
        return AV_PIX_FMT_BGR24;
    case QImage::Format_Grayscale8:
        return AV_PIX_FMT_GRAY8;
    default:
        return AV_PIX_FMT_NONE;
    }
}

quint64 snapCoveFrameHash(const QImage& frame)
{
    if (frame.isNull())
    {
        return 0;
    }
    constexpr quint64 prime = 1099511628211ULL;
    quint64 lanes[4] = {
        1469598103934665603ULL,
        1099511628211ULL,
        0x9E3779B97F4A7C15ULL,
        0xC2B2AE3D27D4EB4FULL,
    };
    lanes[0] ^= quint64(quint32(frame.width())) << 32 | quint32(frame.height());
    lanes[1] ^= quint64(quint32(frame.format()));
    const int bytesPerLine = frame.bytesPerLine();
    for (int y = 0; y < frame.height(); ++y)
    {
        const uchar* line = frame.constScanLine(y);
        int i = 0;
        for (; i + 32 <= bytesPerLine; i += 32)
        {
            quint64 values[4];
            std::memcpy(values, line + i, sizeof(values));
            for (int lane = 0; lane < 4; ++lane)
            {
                lanes[lane] ^= values[lane];
                lanes[lane] *= prime;
            }
        }
        for (; i + 8 <= bytesPerLine; i += 8)
        {
            quint64 value = 0;
            std::memcpy(&value, line + i, sizeof(value));
            lanes[0] ^= value;
            lanes[0] *= prime;
        }
        for (; i < bytesPerLine; ++i)
        {
            lanes[0] ^= quint64(line[i]);
            lanes[0] *= prime;
        }
    }
    quint64 hash = lanes[0] ^ ((lanes[1] << 13) | (lanes[1] >> 51)) ^
                   ((lanes[2] << 29) | (lanes[2] >> 35)) ^ ((lanes[3] << 47) | (lanes[3] >> 17));
    hash ^= hash >> 33;
    hash *= 0xFF51AFD7ED558CCDULL;
    hash ^= hash >> 33;
    return hash;
}

void snapCoveInitFfmpeg()
{
    std::call_once(snapCoveFfmpegOnce,
                   []()
                   {
#if LIBAVFORMAT_VERSION_INT < AV_VERSION_INT(58, 9, 100)
                       av_register_all();
#endif
                       avformat_network_init();
                   });
}

QString snapCoveAvError(int code, const char* what)
{
    char buffer[AV_ERROR_MAX_STRING_SIZE] = {0};
    av_strerror(code, buffer, sizeof(buffer));
    return QString::fromUtf8("%1: %2").arg(QString::fromUtf8(what), QString::fromUtf8(buffer));
}

struct SnapCoveEncoderCandidate
{
    const char* name;
    AVHWDeviceType hwType;
};

QVector<SnapCoveEncoderCandidate> snapCoveHardwareCandidates()
{
    QVector<SnapCoveEncoderCandidate> candidates;
    candidates.append({"h264_nvenc", AV_HWDEVICE_TYPE_CUDA});
    candidates.append({"h264_amf", AV_HWDEVICE_TYPE_D3D11VA});
    candidates.append({"h264_qsv", AV_HWDEVICE_TYPE_QSV});
    return candidates;
}

int snapCoveQualityCrf(int qualityLevel)
{
    switch (qBound(1, qualityLevel, 5))
    {
    case 1:
        return 30;
    case 2:
        return 26;
    case 3:
        return 23;
    case 4:
        return 20;
    default:
        return 17;
    }
}

bool snapCoveImageToYuv(const QImage& image, AVFrame* frame, SwsContext** cachedSws,
                        int* cachedWidth, int* cachedHeight, int* cachedFormat, QString* error)
{
    if (image.isNull())
    {
        if (error)
            *error = QString::fromUtf8("无法转换空帧");
        return false;
    }
    QImage converted;
    const QImage* source = &image;
    AVPixelFormat sourceFormat = snapCoveSourcePixelFormat(image.format());
    if (sourceFormat == AV_PIX_FMT_NONE)
    {
        converted = image.convertToFormat(QImage::Format_RGB32);
        source = &converted;
        sourceFormat = AV_PIX_FMT_BGRA;
    }
    const uint8_t* srcPlanes[4] = {source->constBits(), nullptr, nullptr, nullptr};
    const int srcStride[4] = {static_cast<int>(source->bytesPerLine()), 0, 0, 0};
    uint8_t* dstPlanes[4] = {frame->data[0], frame->data[1], frame->data[2], nullptr};
    const int dstStride[4] = {frame->linesize[0], frame->linesize[1], frame->linesize[2], 0};
    if (!cachedSws || !cachedWidth || !cachedHeight || !cachedFormat)
    {
        if (error)
            *error = QString::fromUtf8("无法创建像素格式转换器");
        return false;
    }
    if (*cachedSws && (*cachedWidth != source->width() || *cachedHeight != source->height() ||
                       *cachedFormat != int(sourceFormat)))
    {
        sws_freeContext(*cachedSws);
        *cachedSws = nullptr;
    }
    if (!*cachedSws)
    {
        const int scaleFlags = source->width() == frame->width && source->height() == frame->height
                                   ? SWS_POINT
                                   : SWS_BILINEAR;
        *cachedSws = sws_getContext(source->width(), source->height(), sourceFormat, frame->width,
                                    frame->height, AVPixelFormat(frame->format), scaleFlags,
                                    nullptr, nullptr, nullptr);
        if (*cachedSws)
        {
            *cachedWidth = source->width();
            *cachedHeight = source->height();
            *cachedFormat = int(sourceFormat);
        }
    }
    if (!*cachedSws)
    {
        if (error)
            *error = QString::fromUtf8("无法创建像素格式转换器");
        return false;
    }
    const int outHeight =
        sws_scale(*cachedSws, srcPlanes, srcStride, 0, source->height(), dstPlanes, dstStride);
    if (outHeight != frame->height)
    {
        if (error)
            *error = QString::fromUtf8("像素格式转换失败");
        return false;
    }
    return true;
}

}

struct SnapCoveIntermediateTrackWriter::Private
{
    AVFormatContext* formatContext = nullptr;
    AVCodecContext* codecContext = nullptr;
    AVFrame* frame = nullptr;
    AVPacket* packet = nullptr;
    SwsContext* cachedSws = nullptr;
    int cachedSwsWidth = 0;
    int cachedSwsHeight = 0;
    int cachedSwsFormat = -1;
    int videoStreamIndex = -1;
    qint64 nextPts = 0;
    qint64 lastTimestampMs = -1;
    bool hardware = false;
    AVHWDeviceType hwType = AV_HWDEVICE_TYPE_NONE;
    AVBufferRef* hwFrameContext = nullptr;
};

SnapCoveIntermediateTrackWriter::SnapCoveIntermediateTrackWriter() : d(new Private)
{
    snapCoveInitFfmpeg();
}

SnapCoveIntermediateTrackWriter::~SnapCoveIntermediateTrackWriter()
{
    finish(nullptr);
}

bool SnapCoveIntermediateTrackWriter::open(const QString& directory, const QSize& frameSize,
                                           int targetFps, int qualityLevel,
                                           bool hardwareAcceleration, QString* error)
{
    if (isOpen())
    {
        finish(nullptr);
    }
    if (!frameSize.isValid() || frameSize.width() <= 0 || frameSize.height() <= 0)
    {
        if (error)
            *error = QString::fromUtf8("无效的录制区域尺寸");
        return false;
    }
    if (frameSize.width() % 2 != 0 || frameSize.height() % 2 != 0)
    {
        if (error)
            *error = QString::fromUtf8("录制区域宽高必须为偶数");
        return false;
    }

    QDir dir(directory);
    if (!dir.exists() && !dir.mkpath(QString::fromLatin1(".")))
    {
        if (error)
            *error = QString::fromUtf8("无法创建录制目录: %1").arg(directory);
        return false;
    }
    const QString videoPath = dir.filePath(QStringLiteral("screen_record.mkv"));
    const QString indexName = QStringLiteral("frame_indexes.dat");

    auto fail = [this, error](const QString& message)
    {
        if (d->cachedSws)
            sws_freeContext(d->cachedSws);
        d->cachedSws = nullptr;
        if (d->packet)
            av_packet_free(&d->packet);
        if (d->frame)
            av_frame_free(&d->frame);
        if (d->codecContext)
            avcodec_free_context(&d->codecContext);
        if (d->formatContext)
        {
            if (d->formatContext->pb)
            {
                avio_closep(&d->formatContext->pb);
            }
            avformat_free_context(d->formatContext);
            d->formatContext = nullptr;
        }
        if (error)
            *error = message;
        return false;
    };

    const int64_t videoBitRate =
        static_cast<int64_t>(frameSize.width()) * frameSize.height() * qMax(1, targetFps) / 10;
    const AVCodec* encoder = nullptr;
    if (hardwareAcceleration)
    {
        const auto candidates = snapCoveHardwareCandidates();
        for (const auto& candidate : candidates)
        {
            const AVCodec* hwEncoder = avcodec_find_encoder_by_name(candidate.name);
            if (!hwEncoder)
            {
                continue;
            }
            if (snapCoveProbeVideoEncoder(hwEncoder, frameSize.width(), frameSize.height(),
                                          qMax(1, targetFps), videoBitRate))
            {
                encoder = hwEncoder;
                d->hwType = candidate.hwType;
                d->hardware = true;
                break;
            }
        }
        if (!encoder)
        {
            qWarning() << "硬件编码器均不可用，回退到 libx264 软件编码";
        }
    }
    if (!encoder)
    {
        encoder = avcodec_find_encoder_by_name("libx264");
        if (!encoder)
        {
            encoder = avcodec_find_encoder(AV_CODEC_ID_H264);
        }
        d->hardware = false;
    }
    if (!encoder)
    {
        return fail(QString::fromUtf8("未找到可用的 H.264 编码器"));
    }

    AVFormatContext* formatContext = nullptr;
    int ret = avformat_alloc_output_context2(&formatContext, nullptr, "matroska",
                                             videoPath.toUtf8().constData());
    if (ret < 0 || !formatContext)
    {
        return fail(snapCoveAvError(ret, "无法创建 Matroska 容器"));
    }
    d->formatContext = formatContext;

    const auto configureCodec = [&](const AVCodec* codec, bool hardware) -> bool
    {
        AVCodecContext* context = avcodec_alloc_context3(codec);
        if (!context)
        {
            if (error)
                *error = QString::fromUtf8("无法分配编码器上下文");
            return false;
        }
        context->width = frameSize.width();
        context->height = frameSize.height();
        context->pix_fmt = snapCoveSelectVideoEncoderPixelFormat(codec);
        context->time_base = AVRational{1, qMax(1, targetFps)};
        context->framerate = AVRational{qMax(1, targetFps), 1};
        context->gop_size = qMax(1, targetFps) * 2;
        context->max_b_frames = 0;
        const unsigned hardwareThreads = std::thread::hardware_concurrency();
        context->thread_count = int(std::max(2u, std::min(8u, hardwareThreads)));
        if (formatContext->oformat->flags & AVFMT_GLOBALHEADER)
        {
            context->flags |= AV_CODEC_FLAG_GLOBAL_HEADER;
        }
        if (hardware)
        {
            snapCoveApplyVideoEncoderOptions(context, codec, true);
            context->bit_rate = videoBitRate;
        }
        else
        {
            av_opt_set(context->priv_data, "preset", "ultrafast", 0);
            av_opt_set(context->priv_data, "tune", "zerolatency", 0);
            av_opt_set_int(context->priv_data, "crf", snapCoveQualityCrf(qualityLevel), 0);
        }
        AVDictionary* options = nullptr;
        const int openRet = avcodec_open2(context, codec, &options);
        av_dict_free(&options);
        if (openRet < 0)
        {
            if (error)
                *error = snapCoveAvError(openRet, "打开编码器失败");
            avcodec_free_context(&context);
            return false;
        }
        d->codecContext = context;
        d->hardware = hardware;
        return true;
    };
    if (!configureCodec(encoder, d->hardware))
    {
        if (!d->hardware)
        {
            return fail(QString::fromUtf8("打开编码器失败"));
        }
        if (error)
        {
            error->clear();
        }
        const AVCodec* fallback = avcodec_find_encoder_by_name("libx264");
        if (!fallback)
        {
            fallback = avcodec_find_encoder(AV_CODEC_ID_H264);
        }
        if (!fallback || !configureCodec(fallback, false))
        {
            return fail(QString::fromUtf8("硬件编码器初始化失败，且无可用软件编码器"));
        }
        d->hwType = AV_HWDEVICE_TYPE_NONE;
        qWarning() << "硬件编码器初始化失败，已回退到 libx264 软件编码";
    }
    AVCodecContext* codecContext = d->codecContext;

    AVStream* stream = avformat_new_stream(formatContext, nullptr);
    if (!stream)
    {
        return fail(QString::fromUtf8("无法创建视频流"));
    }
    d->videoStreamIndex = stream->index;
    stream->time_base = codecContext->time_base;
    ret = avcodec_parameters_from_context(stream->codecpar, codecContext);
    if (ret < 0)
    {
        return fail(snapCoveAvError(ret, "写入编码器参数失败"));
    }

    if (!(formatContext->oformat->flags & AVFMT_NOFILE))
    {
        ret = avio_open(&formatContext->pb, videoPath.toUtf8().constData(), AVIO_FLAG_WRITE);
        if (ret < 0)
        {
            return fail(snapCoveAvError(ret, "无法打开中间轨文件"));
        }
    }
    ret = avformat_write_header(formatContext, nullptr);
    if (ret < 0)
    {
        return fail(snapCoveAvError(ret, "写入容器头失败"));
    }

    d->frame = av_frame_alloc();
    d->packet = av_packet_alloc();
    if (!d->frame || !d->packet)
    {
        return fail(QString::fromUtf8("无法分配编码缓冲"));
    }
    d->frame->format = codecContext->pix_fmt;
    d->frame->width = codecContext->width;
    d->frame->height = codecContext->height;
    if (av_frame_get_buffer(d->frame, 32) < 0)
    {
        return fail(QString::fromUtf8("无法分配帧缓冲"));
    }

    snapCoveFrameSize_ = frameSize;
    snapCoveLogical_ = 0;
    snapCovePhysical_ = 0;
    snapCoveLastFrameHash_ = 0;
    snapCoveHasLastFrameHash_ = false;
    d->nextPts = 0;
    d->lastTimestampMs = -1;

    QFile indexFile(dir.filePath(indexName));
    if (!indexFile.open(QIODevice::WriteOnly | QIODevice::Truncate))
    {
        return fail(QString::fromUtf8("无法创建帧索引文件"));
    }
    indexFile.close();
    return true;
}

bool SnapCoveIntermediateTrackWriter::isOpen() const
{
    return d && d->formatContext && d->codecContext;
}

qint64 SnapCoveIntermediateTrackWriter::appendFrame(const QImage& frameImage, qint64 timestampMs,
                                                    QString* error)
{
    if (!isOpen())
    {
        if (error)
            *error = QString::fromUtf8("中间轨写入器未打开");
        return -1;
    }
    if (frameImage.isNull())
    {
        if (error)
            *error = QString::fromUtf8("帧尺寸与录制区域不一致");
        return -1;
    }

    QImage frameImageScaled;
    const QImage* source = &frameImage;
    if (frameImage.size() != snapCoveFrameSize_)
    {

        frameImageScaled =
            frameImage.scaled(snapCoveFrameSize_, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
        if (frameImageScaled.isNull())
        {
            if (error)
                *error = QString::fromUtf8("帧尺寸缩放失败");
            return -1;
        }
        source = &frameImageScaled;
    }

    const quint64 frameHash = snapCoveFrameHash(*source);
    if (snapCoveHasLastFrameHash_ && frameHash == snapCoveLastFrameHash_)
    {
        if (!snapCoveIndexFile_.isOpen())
        {
            snapCoveIndexFile_.setFileName(QFileInfo(d->formatContext->url)
                                               .dir()
                                               .filePath(QStringLiteral("frame_indexes.dat")));
            if (!snapCoveIndexFile_.open(QIODevice::WriteOnly | QIODevice::Append))
            {
                if (error)
                    *error = QString::fromUtf8("无法追加帧索引");
                return -1;
            }
        }
        const QByteArray line = QStringLiteral("%1 %2 %3\n")
                                    .arg(snapCoveLogical_)
                                    .arg(snapCovePhysical_ - 1)
                                    .arg(timestampMs)
                                    .toUtf8();
        if (snapCoveIndexFile_.write(line) != line.size())
        {
            if (error)
                *error = QString::fromUtf8("写入帧索引失败");
            d->lastTimestampMs = timestampMs;
            return -1;
        }
        d->lastTimestampMs = timestampMs;
        ++snapCoveLogical_;
        return snapCovePhysical_ - 1;
    }

    AVFrame* frame = d->frame;
    if (av_frame_make_writable(frame) < 0)
    {
        if (error)
            *error = QString::fromUtf8("帧缓冲不可写");
        return -1;
    }
    if (!snapCoveImageToYuv(*source, frame, &d->cachedSws, &d->cachedSwsWidth, &d->cachedSwsHeight,
                            &d->cachedSwsFormat, error))
    {
        return -1;
    }
    frame->pts = d->nextPts++;

    AVPacket* packet = d->packet;
    int ret = avcodec_send_frame(d->codecContext, frame);
    if (ret < 0)
    {
        if (error)
            *error = snapCoveAvError(ret, "发送编码帧失败");
        return -1;
    }
    qint64 written = 0;
    while (ret >= 0)
    {
        ret = avcodec_receive_packet(d->codecContext, packet);
        if (ret == AVERROR(EAGAIN) || ret == AVERROR_EOF)
        {
            break;
        }
        if (ret < 0)
        {
            if (error)
                *error = snapCoveAvError(ret, "编码失败");
            return -1;
        }
        av_packet_rescale_ts(packet, d->codecContext->time_base,
                             d->formatContext->streams[d->videoStreamIndex]->time_base);
        packet->stream_index = d->videoStreamIndex;
        ret = av_interleaved_write_frame(d->formatContext, packet);
        av_packet_unref(packet);
        if (ret < 0)
        {
            if (error)
                *error = snapCoveAvError(ret, "写入容器失败");
            return -1;
        }
        ++written;
    }

    if (!snapCoveIndexFile_.isOpen())
    {
        snapCoveIndexFile_.setFileName(
            QFileInfo(d->formatContext->url).dir().filePath(QStringLiteral("frame_indexes.dat")));
        if (!snapCoveIndexFile_.open(QIODevice::WriteOnly | QIODevice::Append))
        {
            if (error)
                *error = QString::fromUtf8("无法追加帧索引");
            return -1;
        }
    }
    const QByteArray line = QStringLiteral("%1 %2 %3\n")
                                .arg(snapCoveLogical_)
                                .arg(snapCovePhysical_)
                                .arg(timestampMs)
                                .toUtf8();
    if (snapCoveIndexFile_.write(line) != line.size())
    {
        if (error)
            *error = QString::fromUtf8("写入帧索引失败");
        ++snapCovePhysical_;
        d->lastTimestampMs = timestampMs;
        return -1;
    }

    d->lastTimestampMs = timestampMs;
    snapCoveLastFrameHash_ = frameHash;
    snapCoveHasLastFrameHash_ = true;
    ++snapCoveLogical_;
    ++snapCovePhysical_;
    return snapCovePhysical_ - 1;
}

bool SnapCoveIntermediateTrackWriter::finish(QString* error)
{
    if (!isOpen())
    {
        return true;
    }
    bool ok = true;
    avcodec_send_frame(d->codecContext, nullptr);
    AVPacket* packet = d->packet;
    while (true)
    {
        const int ret = avcodec_receive_packet(d->codecContext, packet);
        if (ret == AVERROR(EAGAIN) || ret == AVERROR_EOF)
        {
            break;
        }
        if (ret < 0)
        {
            ok = false;
            if (error)
                *error = snapCoveAvError(ret, "冲刷编码器失败");
            break;
        }
        av_packet_rescale_ts(packet, d->codecContext->time_base,
                             d->formatContext->streams[d->videoStreamIndex]->time_base);
        packet->stream_index = d->videoStreamIndex;
        if (av_interleaved_write_frame(d->formatContext, packet) < 0)
        {
            ok = false;
            if (error)
                *error = QString::fromUtf8("冲刷容器失败");
        }
        av_packet_unref(packet);
        if (!ok)
            break;
    }
    if (av_write_trailer(d->formatContext) < 0 && ok)
    {
        ok = false;
        if (error)
            *error = QString::fromUtf8("写入容器尾失败");
    }
    if (d->formatContext->pb)
    {
        avio_closep(&d->formatContext->pb);
    }
    if (snapCoveIndexFile_.isOpen())
    {
        if (!snapCoveIndexFile_.flush() || snapCoveIndexFile_.error() != QFileDevice::NoError)
        {
            ok = false;
            if (error && error->isEmpty())
            {
                *error = QString::fromUtf8("帧索引提交失败");
            }
        }
        snapCoveIndexFile_.close();
    }
    if (d->packet)
        av_packet_free(&d->packet);
    if (d->frame)
        av_frame_free(&d->frame);
    if (d->cachedSws)
        sws_freeContext(d->cachedSws);
    d->cachedSws = nullptr;
    if (d->codecContext)
        avcodec_free_context(&d->codecContext);
    if (d->formatContext)
        avformat_free_context(d->formatContext);
    d->formatContext = nullptr;
    d->codecContext = nullptr;
    d->frame = nullptr;
    d->packet = nullptr;
    return ok;
}

QSize SnapCoveIntermediateTrackWriter::frameSize() const
{
    return snapCoveFrameSize_;
}

qint64 SnapCoveIntermediateTrackWriter::logicalCount() const
{
    return snapCoveLogical_;
}

qint64 SnapCoveIntermediateTrackWriter::physicalCount() const
{
    return snapCovePhysical_;
}

qint64 SnapCoveIntermediateTrackWriter::encodedBytes() const
{
    if (!d || !d->formatContext)
        return 0;
    return d->formatContext->pb ? avio_tell(d->formatContext->pb) : 0;
}

struct SnapCoveIntermediateTrackReader::Private
{
    AVFormatContext* formatContext = nullptr;
    AVCodecContext* codecContext = nullptr;
    AVFrame* frame = nullptr;
    AVPacket* packet = nullptr;
    int videoStreamIndex = -1;
    SwsContext* cachedSws = nullptr;
    int cachedSwsWidth = 0;
    int cachedSwsHeight = 0;
    int cachedSwsFormat = -1;
    qint64 decodeCursorPhysical_ = -1;
};

SnapCoveIntermediateTrackReader::SnapCoveIntermediateTrackReader() : d(new Private)
{
    snapCoveInitFfmpeg();
}

SnapCoveIntermediateTrackReader::~SnapCoveIntermediateTrackReader()
{
    close();
}

bool SnapCoveIntermediateTrackReader::open(const QString& directory, QString* error)
{
    close();
    QDir dir(directory);
    const QString videoPath = dir.filePath(QStringLiteral("screen_record.mkv"));
    const QString indexPath = dir.filePath(QStringLiteral("frame_indexes.dat"));

    if (!QFile::exists(videoPath) || !QFile::exists(indexPath))
    {
        if (error)
            *error = QString::fromUtf8("中间轨文件不存在");
        return false;
    }

    QFile indexFile(indexPath);
    if (!indexFile.open(QIODevice::ReadOnly))
    {
        if (error)
            *error = QString::fromUtf8("无法读取帧索引");
        return false;
    }
    QVector<Entry> entries;
    qint64 lastTimestamp = -1;
    while (!indexFile.atEnd())
    {
        const QByteArray line = indexFile.readLine().trimmed();
        if (line.isEmpty())
            continue;
        const QList<QByteArray> parts = line.split(' ');
        if (parts.size() < 3)
            continue;
        bool okLogical = false, okPhysical = false, okTimestamp = false;
        const qint64 logical = parts[0].toLongLong(&okLogical);
        const qint64 physical = parts[1].toLongLong(&okPhysical);
        const qint64 timestamp = parts[2].toLongLong(&okTimestamp);
        if (!okLogical || !okPhysical || !okTimestamp)
            continue;
        if (physical < 0 || timestamp < 0)
            continue;
        if (logical != entries.size())
            continue;
        if (physical > entries.size())
            continue;
        Entry entry;
        entry.physicalId = physical;
        entry.timestampMs = timestamp;
        entries.append(entry);
        if (timestamp >= lastTimestamp)
        {
            lastTimestamp = timestamp;
        }
    }
    indexFile.close();
    if (entries.isEmpty())
    {
        if (error)
            *error = QString::fromUtf8("录制内容为空");
        return false;
    }

    AVFormatContext* formatContext = nullptr;
    int ret = avformat_open_input(&formatContext, videoPath.toUtf8().constData(), nullptr, nullptr);
    if (ret < 0)
    {
        if (error)
            *error = snapCoveAvError(ret, "无法打开中间轨视频");
        return false;
    }
    d->formatContext = formatContext;
    if (avformat_find_stream_info(formatContext, nullptr) < 0)
    {
        close();
        if (error)
            *error = QString::fromUtf8("无法解析中间轨流信息");
        return false;
    }
    const int streamIndex =
        av_find_best_stream(formatContext, AVMEDIA_TYPE_VIDEO, -1, -1, nullptr, 0);
    if (streamIndex < 0)
    {
        close();
        if (error)
            *error = QString::fromUtf8("中间轨缺少视频流");
        return false;
    }
    d->videoStreamIndex = streamIndex;
    const AVCodec* decoder =
        avcodec_find_decoder(formatContext->streams[streamIndex]->codecpar->codec_id);
    if (!decoder)
    {
        close();
        if (error)
            *error = QString::fromUtf8("未找到 H.264 解码器");
        return false;
    }
    d->codecContext = avcodec_alloc_context3(decoder);
    if (!d->codecContext ||
        avcodec_parameters_to_context(d->codecContext,
                                      formatContext->streams[streamIndex]->codecpar) < 0 ||
        avcodec_open2(d->codecContext, decoder, nullptr) < 0)
    {
        close();
        if (error)
            *error = QString::fromUtf8("打开解码器失败");
        return false;
    }
    d->frame = av_frame_alloc();
    d->packet = av_packet_alloc();
    if (!d->frame || !d->packet)
    {
        close();
        if (error)
            *error = QString::fromUtf8("无法分配解码缓冲");
        return false;
    }

    snapCoveVideoPath_ = videoPath;
    snapCoveEntries_ = entries;
    snapCoveFrameSize_ = QSize(d->codecContext->width, d->codecContext->height);
    qint64 maxPhysical = -1;
    for (const Entry& entry : snapCoveEntries_)
    {
        maxPhysical = qMax(maxPhysical, entry.physicalId);
    }
    snapCovePhysicalCount_ = maxPhysical + 1;
    snapCovePhysicalIds_.clear();
    for (const Entry& entry : snapCoveEntries_)
    {
        snapCovePhysicalIds_.append(entry.physicalId);
    }
    return true;
}

bool SnapCoveIntermediateTrackReader::isOpen() const
{
    return d && d->formatContext && d->codecContext;
}

void SnapCoveIntermediateTrackReader::close()
{
    if (d->packet)
        av_packet_free(&d->packet);
    if (d->frame)
        av_frame_free(&d->frame);
    if (d->codecContext)
        avcodec_free_context(&d->codecContext);
    if (d->formatContext)
        avformat_close_input(&d->formatContext);
    if (d->cachedSws)
        sws_freeContext(d->cachedSws);
    d->cachedSws = nullptr;
    d->cachedSwsWidth = 0;
    d->cachedSwsHeight = 0;
    d->cachedSwsFormat = -1;
    d->decodeCursorPhysical_ = -1;
    d->packet = nullptr;
    d->frame = nullptr;
    d->codecContext = nullptr;
    d->formatContext = nullptr;
    d->videoStreamIndex = -1;
    snapCoveEntries_.clear();
    snapCovePhysicalIds_.clear();
    snapCovePhysicalCount_ = 0;
    snapCoveFrameSize_ = QSize();
    snapCoveVideoPath_.clear();
    snapCoveCache_.clear();
}

QSize SnapCoveIntermediateTrackReader::frameSize() const
{
    return snapCoveFrameSize_;
}

qint64 SnapCoveIntermediateTrackReader::logicalCount() const
{
    return snapCoveEntries_.size();
}

qint64 SnapCoveIntermediateTrackReader::physicalCount() const
{
    return snapCovePhysicalCount_;
}

qint64 SnapCoveIntermediateTrackReader::timestampAt(qint64 logicalIndex) const
{
    if (logicalIndex < 0 || logicalIndex >= snapCoveEntries_.size())
    {
        return -1;
    }
    return snapCoveEntries_[static_cast<int>(logicalIndex)].timestampMs;
}

qint64 SnapCoveIntermediateTrackReader::physicalIdAt(qint64 logicalIndex) const
{
    if (logicalIndex < 0 || logicalIndex >= snapCoveEntries_.size())
    {
        return -1;
    }
    return snapCoveEntries_[static_cast<int>(logicalIndex)].physicalId;
}

QImage SnapCoveIntermediateTrackReader::decodeFrame(qint64 logicalIndex, QString* error) const
{
    if (!isOpen() || logicalIndex < 0 || logicalIndex >= snapCoveEntries_.size())
    {
        if (error)
            *error = QString::fromUtf8("帧索引越界");
        return QImage();
    }
    const qint64 physicalId = snapCoveEntries_[static_cast<int>(logicalIndex)].physicalId;
    if (physicalId < 0 || physicalId >= snapCovePhysicalCount_)
    {
        if (error)
            *error = QString::fromUtf8("帧索引物理号越界");
        return QImage();
    }
    if (!snapCoveCache_.isEmpty() && snapCoveCache_.last().physicalId == physicalId)
    {
        return snapCoveCache_.last().image;
    }
    QImage image;
    if (!decodeInto(physicalId, &image, error))
    {
        return QImage();
    }
    DecodedFrame cached;
    cached.physicalId = physicalId;
    cached.image = image;
    if (snapCoveCache_.size() >= 2)
    {
        snapCoveCache_.removeFirst();
    }
    snapCoveCache_.append(cached);
    return image;
}

bool SnapCoveIntermediateTrackReader::decodeInto(qint64 physicalId, QImage* image,
                                                 QString* error) const
{
    const qint64 entryCursor = d->decodeCursorPhysical_;
    const bool needRestart = physicalId < entryCursor;
    const qint64 savedPos = avio_tell(d->formatContext->pb);
    if (needRestart)
    {
        if (av_seek_frame(d->formatContext, -1, INT64_MIN, AVSEEK_FLAG_BACKWARD) < 0)
        {
            avio_seek(d->formatContext->pb, 0, SEEK_SET);
        }
        avcodec_flush_buffers(d->codecContext);
        d->decodeCursorPhysical_ = -1;
    }

    auto convertFrame = [&](QImage* out) -> bool
    {
        const int width = d->frame->width;
        const int height = d->frame->height;
        const int sourceFormat = d->frame->format;
        const int padWidth = width + 32;
        if (d->cachedSws && (d->cachedSwsWidth != width || d->cachedSwsHeight != height ||
                             d->cachedSwsFormat != sourceFormat))
        {
            sws_freeContext(d->cachedSws);
            d->cachedSws = nullptr;
        }
        if (!d->cachedSws)
        {
            d->cachedSws =
                sws_getContext(width, height, static_cast<AVPixelFormat>(sourceFormat), width,
                               height, AV_PIX_FMT_RGB32, SWS_BILINEAR, nullptr, nullptr, nullptr);
            if (!d->cachedSws)
            {
                return false;
            }
            d->cachedSwsWidth = width;
            d->cachedSwsHeight = height;
            d->cachedSwsFormat = sourceFormat;
        }
        QImage rgb(padWidth, height, QImage::Format_RGB32);
        uint8_t* dstPlanes[4] = {rgb.bits(), nullptr, nullptr, nullptr};
        const int dstStride[4] = {static_cast<int>(rgb.bytesPerLine()), 0, 0, 0};
        const uint8_t* srcPlanes[4] = {d->frame->data[0], d->frame->data[1], d->frame->data[2],
                                       nullptr};
        const int srcStride[4] = {d->frame->linesize[0], d->frame->linesize[1],
                                  d->frame->linesize[2], 0};
        sws_scale(d->cachedSws, srcPlanes, srcStride, 0, height, dstPlanes, dstStride);
        if (width > 0 && padWidth > width)
        {
            *out = rgb.copy(0, 0, width, height);
        }
        else
        {
            *out = rgb;
        }
        return true;
    };

    qint64 emitted = d->decodeCursorPhysical_ < 0 ? 0 : d->decodeCursorPhysical_;
    bool flush = false;
    bool hit = false;
    QString localError;
    while (true)
    {
        if (!flush)
        {
            const int readRet = av_read_frame(d->formatContext, d->packet);
            if (readRet < 0)
            {
                flush = true;
                avcodec_send_packet(d->codecContext, nullptr);
            }
            else
            {
                if (d->packet->stream_index != d->videoStreamIndex)
                {
                    av_packet_unref(d->packet);
                    continue;
                }
                const int sendRet = avcodec_send_packet(d->codecContext, d->packet);
                av_packet_unref(d->packet);
                if (sendRet < 0)
                {
                    continue;
                }
            }
        }
        while (true)
        {
            const int recvRet = avcodec_receive_frame(d->codecContext, d->frame);
            if (recvRet == AVERROR(EAGAIN))
            {
                if (flush)
                {
                    hit = false;
                    localError = QString::fromUtf8("中间轨中未找到目标帧");
                }
                av_frame_unref(d->frame);
                break;
            }
            if (recvRet == AVERROR_EOF)
            {
                hit = false;
                localError = QString::fromUtf8("中间轨中未找到目标帧");
                break;
            }
            if (recvRet < 0)
            {
                localError = snapCoveAvError(recvRet, "解码失败");
                break;
            }
            const bool isTarget = (emitted == physicalId);
            ++emitted;
            if (isTarget)
            {
                hit = convertFrame(image);
                if (!hit)
                {
                    localError = QString::fromUtf8("无法创建像素转换器");
                }
                av_frame_unref(d->frame);
                break;
            }
            av_frame_unref(d->frame);
        }
        if (hit || !localError.isEmpty())
        {
            break;
        }
        if (flush)
        {
            if (avcodec_receive_frame(d->codecContext, d->frame) == AVERROR(EAGAIN))
            {
                break;
            }
        }
    }
    if (hit)
    {
        d->decodeCursorPhysical_ = physicalId + 1;
    }
    else
    {
        avio_seek(d->formatContext->pb, savedPos < 0 ? 0 : savedPos, SEEK_SET);
        avcodec_flush_buffers(d->codecContext);
        d->decodeCursorPhysical_ = entryCursor;
    }
    if (!hit && error)
    {
        *error = localError.isEmpty() ? QString::fromUtf8("中间轨中未找到目标帧") : localError;
    }
    return hit;
}

}
