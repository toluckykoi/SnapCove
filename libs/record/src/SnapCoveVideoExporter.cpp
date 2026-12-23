// @Author      ：幸运锦鲤
// @Time        : 2026-11-17
// @version     : C++
// @Update time : 2026-12-23
// @Description : 视频导出实现

#include <snapcove/SnapCoveVideoExporter.h>

#include <snapcove/SnapCoveAudioSegmentWriter.h>
#include <snapcove/SnapCoveEventTrack.h>
#include <snapcove/SnapCoveIntermediateTrack.h>
#include <snapcove/SnapCoveRecordEffects.h>

#include "SnapCoveVideoEncoderProbe.h"

#include <QDir>
#include <QFile>
#include <QImage>

#include <algorithm>
#include <cstring>
#include <memory>
#include <thread>
#include <vector>

#if defined(SNAPCOVE_HAVE_FFMPEG)
extern "C"
{
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libavutil/avutil.h>
#include <libavutil/opt.h>
#include <libswresample/swresample.h>
#include <libswscale/swscale.h>
}
#endif

namespace snapcove
{

namespace
{

constexpr double snapCoveAudioMakeupGain = 1.7;

int snapCoveExportFps(int qualityLevel)
{
    switch (qBound(1, qualityLevel, 5))
    {
    case 1:
        return 10;
    case 2:
        return 15;
    case 3:
        return 24;
    default:
        return 30;
    }
}

qint64 snapCoveExportBitrate(const QSize& size, int fps, int qualityLevel)
{
    const qint64 base = static_cast<qint64>(size.width()) * size.height() * fps;
    const double bitsPerPixel = 0.06 + 0.02 * qBound(1, qualityLevel, 5);
    return std::max<qint64>(base * bitsPerPixel, 1000000);
}

#if defined(SNAPCOVE_HAVE_FFMPEG)

QString snapCoveAvError(int code, const char* what)
{
    char buffer[AV_ERROR_MAX_STRING_SIZE] = {0};
    av_strerror(code, buffer, sizeof(buffer));
    return QString::fromUtf8("%1: %2").arg(QString::fromUtf8(what), QString::fromUtf8(buffer));
}

const AVCodec* snapCoveFindVideoEncoder(bool hardwareAcceleration, AVHWDeviceType* hwType,
                                        int width, int height, int fps, int64_t bitRate)
{
    if (hardwareAcceleration)
    {
#if defined(Q_OS_MACOS)

        static const struct
        {
            const char* name;
            AVHWDeviceType type;
        } chain[] = {
            {"h264_videotoolbox", AV_HWDEVICE_TYPE_NONE},
        };
#else
        static const struct
        {
            const char* name;
            AVHWDeviceType type;
        } chain[] = {
            {"h264_nvenc", AV_HWDEVICE_TYPE_CUDA},
            {"h264_amf", AV_HWDEVICE_TYPE_D3D11VA},
            {"h264_qsv", AV_HWDEVICE_TYPE_QSV},
        };
#endif
        for (const auto& candidate : chain)
        {
            const AVCodec* encoder = avcodec_find_encoder_by_name(candidate.name);
            if (!encoder)
            {
                continue;
            }
            if (snapCoveProbeVideoEncoder(encoder, width, height, fps, bitRate))
            {
                *hwType = candidate.type;
                return encoder;
            }
        }
    }
    *hwType = AV_HWDEVICE_TYPE_NONE;
    const AVCodec* encoder = avcodec_find_encoder_by_name("libx264");
    if (!encoder)
    {
        encoder = avcodec_find_encoder(AV_CODEC_ID_H264);
    }
    return encoder;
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

class SnapCoveFfmpegMuxSession
{
  public:
    SnapCoveFfmpegMuxSession() = default;
    ~SnapCoveFfmpegMuxSession()
    {
        finish(nullptr);
    }

    SnapCoveFfmpegMuxSession(const SnapCoveFfmpegMuxSession&) = delete;
    SnapCoveFfmpegMuxSession& operator=(const SnapCoveFfmpegMuxSession&) = delete;

    bool start(const QString& path, const QSize& frameSize, int fps, qint64 videoBitrate,
               bool hardwareAcceleration, int qualityLevel, bool withAudio, QString* error)
    {
        if (error)
        {
            error->clear();
        }
        const int ret =
            avformat_alloc_output_context2(&format_, nullptr, "mp4", path.toUtf8().constData());
        if (ret < 0 || !format_)
        {
            if (error)
                *error = snapCoveAvError(ret, "无法创建 MP4 容器");
            return false;
        }
        AVHWDeviceType hwType = AV_HWDEVICE_TYPE_NONE;
        const AVCodec* encoder =
            snapCoveFindVideoEncoder(hardwareAcceleration, &hwType, frameSize.width(),
                                     frameSize.height(), fps, videoBitrate);
        if (!encoder)
        {
            if (error)
                *error = QString::fromUtf8("未找到可用的 H.264 编码器");
            return false;
        }
        const auto configureVideo = [&](const AVCodec* codec, bool hardware) -> bool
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
            context->time_base = AVRational{1, fps};
            context->framerate = AVRational{fps, 1};
            context->gop_size = fps * 2;
            context->max_b_frames = 0;
            const unsigned hardwareThreads = std::thread::hardware_concurrency();
            context->thread_count = int(std::max(2u, std::min(8u, hardwareThreads)));
            if (format_->oformat->flags & AVFMT_GLOBALHEADER)
            {
                context->flags |= AV_CODEC_FLAG_GLOBAL_HEADER;
            }
            if (hardware)
            {
                snapCoveApplyVideoEncoderOptions(context, codec, true);
                context->bit_rate = videoBitrate;
            }
            else
            {
                av_opt_set(context->priv_data, "preset", "ultrafast", 0);
                av_opt_set(context->priv_data, "tune", "zerolatency", 0);
                av_opt_set_int(context->priv_data, "crf", snapCoveQualityCrf(qualityLevel), 0);
            }
            const int ret = avcodec_open2(context, codec, nullptr);
            if (ret < 0)
            {
                if (error)
                    *error = snapCoveAvError(ret, "打开视频编码器失败");
                avcodec_free_context(&context);
                return false;
            }
            videoCodec_ = context;
            return true;
        };
        if (!configureVideo(encoder, hwType != AV_HWDEVICE_TYPE_NONE))
        {
            if (hwType == AV_HWDEVICE_TYPE_NONE)
            {
                return false;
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
            if (!fallback || !configureVideo(fallback, false))
            {
                return false;
            }
        }
        videoStream_ = avformat_new_stream(format_, nullptr);
        if (!videoStream_)
        {
            if (error)
                *error = QString::fromUtf8("无法创建视频流");
            return false;
        }
        videoStream_->time_base = videoCodec_->time_base;
        if (avcodec_parameters_from_context(videoStream_->codecpar, videoCodec_) < 0)
        {
            if (error)
                *error = QString::fromUtf8("写入视频流参数失败");
            return false;
        }

        if (withAudio)
        {
            const AVCodec* aac = avcodec_find_encoder(AV_CODEC_ID_AAC);
            if (!aac)
            {
                if (error)
                {
                    *error = QString::fromUtf8("未找到可用的 AAC 编码器");
                }
                return false;
            }
            audioCodec_ = avcodec_alloc_context3(aac);
            if (!audioCodec_)
            {
                if (error)
                {
                    *error = QString::fromUtf8("无法分配音频编码器上下文");
                }
                return false;
            }
            audioCodec_->sample_rate = 48000;
            audioCodec_->sample_fmt = AV_SAMPLE_FMT_FLTP;
#if LIBAVUTIL_VERSION_MAJOR >= 57
            av_channel_layout_default(&audioCodec_->ch_layout, 2);
#else
            audioCodec_->channel_layout = av_get_default_channel_layout(2);
            audioCodec_->channels = 2;
#endif
            audioCodec_->bit_rate = 128000;
            audioCodec_->time_base = AVRational{1, 48000};
            if (format_->oformat->flags & AVFMT_GLOBALHEADER)
            {
                audioCodec_->flags |= AV_CODEC_FLAG_GLOBAL_HEADER;
            }
            if (avcodec_open2(audioCodec_, aac, nullptr) < 0)
            {
                if (error)
                {
                    *error = QString::fromUtf8("打开 AAC 编码器失败");
                }
                avcodec_free_context(&audioCodec_);
                return false;
            }
            audioStream_ = avformat_new_stream(format_, nullptr);
            if (!audioStream_)
            {
                if (error)
                {
                    *error = QString::fromUtf8("无法创建音频流");
                }
                avcodec_free_context(&audioCodec_);
                return false;
            }
            audioStream_->time_base = AVRational{1, 48000};
            if (avcodec_parameters_from_context(audioStream_->codecpar, audioCodec_) < 0)
            {
                if (error)
                {
                    *error = QString::fromUtf8("写入音频流参数失败");
                }
                avcodec_free_context(&audioCodec_);
                return false;
            }
            audioFrameSize_ = audioCodec_->frame_size > 0 ? audioCodec_->frame_size : 1024;
        }

        if (!(format_->oformat->flags & AVFMT_NOFILE))
        {
            if (avio_open(&format_->pb, path.toUtf8().constData(), AVIO_FLAG_WRITE) < 0)
            {
                if (error)
                    *error = QString::fromUtf8("无法打开输出文件");
                return false;
            }
        }
        av_dict_set(&format_->metadata, "encoding_tool", "SnapCove", 0);
        AVDictionary* muxOptions = nullptr;
        av_dict_set(&muxOptions, "movflags", "+faststart", 0);
        if (avformat_write_header(format_, &muxOptions) < 0)
        {
            av_dict_free(&muxOptions);
            if (error)
                *error = QString::fromUtf8("写入 MP4 头失败");
            return false;
        }
        headerWritten_ = true;
        av_dict_free(&muxOptions);
        frame_ = av_frame_alloc();
        packet_ = av_packet_alloc();
        audioFrame_ = withAudio ? av_frame_alloc() : nullptr;
        if (!frame_ || !packet_ || (withAudio && !audioFrame_))
        {
            if (error)
                *error = QString::fromUtf8("无法分配编码缓冲");
            return false;
        }
        frame_->format = videoCodec_->pix_fmt;
        frame_->width = videoCodec_->width;
        frame_->height = videoCodec_->height;
        if (av_frame_get_buffer(frame_, 32) < 0)
        {
            if (error)
                *error = QString::fromUtf8("无法分配视频帧缓冲");
            return false;
        }
        if (audioFrame_)
        {
            audioFrame_->format = AV_SAMPLE_FMT_FLTP;
            audioFrame_->sample_rate = 48000;
#if LIBAVUTIL_VERSION_MAJOR >= 57
            av_channel_layout_default(&audioFrame_->ch_layout, 2);
#else
            audioFrame_->channel_layout = av_get_default_channel_layout(2);
            audioFrame_->channels = 2;
#endif
            audioFrame_->nb_samples = audioFrameSize_;
            if (av_frame_get_buffer(audioFrame_, 0) < 0)
            {
                if (error)
                    *error = QString::fromUtf8("无法分配音频帧缓冲");
                return false;
            }
        }
        return true;
    }

    AVFrame* videoFrame()
    {
        return frame_;
    }

    AVPixelFormat videoPixelFormat() const
    {
        return videoCodec_ ? videoCodec_->pix_fmt : AV_PIX_FMT_YUV420P;
    }

    bool writeVideoFrame(AVFrame* frame, qint64 pts, QString* error)
    {
        if (!videoCodec_ || !packet_ || !videoStream_)
        {
            if (error)
                *error = QString::fromUtf8("视频编码器未就绪");
            return false;
        }
        frame->pts = pts;
        int ret = avcodec_send_frame(videoCodec_, frame);
        if (ret < 0)
        {
            if (error)
                *error = snapCoveAvError(ret, "发送视频帧失败");
            return false;
        }
        return drainVideo(error);
    }

    bool writeAudioSamples(const int16_t* interleaved, int frames, qint64 pts, QString* error)
    {
        Q_UNUSED(pts)
        if (!audioCodec_ || !audioFrame_)
        {
            return true;
        }
        float* left = reinterpret_cast<float*>(audioFrame_->data[0]);
        float* right = reinterpret_cast<float*>(audioFrame_->data[1]);
        int copied = 0;
        while (copied < frames)
        {
            const int room = audioFrameSize_ - audioFrameFill_;
            const int take = std::min(room, frames - copied);
            for (int i = 0; i < take; ++i)
            {
                const int16_t l = interleaved[(copied + i) * 2];
                const int16_t r = interleaved[(copied + i) * 2 + 1];
                left[audioFrameFill_ + i] = l / 32768.0f;
                right[audioFrameFill_ + i] = r / 32768.0f;
            }
            copied += take;
            audioFrameFill_ += take;
            if (audioFrameFill_ < audioFrameSize_)
            {
                break;
            }
            audioFrame_->pts = audioPts_;
            audioPts_ += audioFrameSize_;
            if (!drainAudio(audioFrame_, error))
            {
                return false;
            }
            audioFrameFill_ = 0;
        }
        return true;
    }

    bool finish(QString* error)
    {
        bool ok = true;
        if (videoCodec_ && packet_ && videoStream_)
        {
            avcodec_send_frame(videoCodec_, nullptr);
            ok = drainVideo(error) && ok;
        }
        if (audioCodec_ && audioFrame_ && audioFrameFill_ > 0)
        {
            float* left = reinterpret_cast<float*>(audioFrame_->data[0]);
            float* right = reinterpret_cast<float*>(audioFrame_->data[1]);
            for (int i = audioFrameFill_; i < audioFrameSize_; ++i)
            {
                left[i] = 0.0f;
                right[i] = 0.0f;
            }
            audioFrame_->pts = audioPts_;
            audioPts_ += audioFrameSize_;
            audioFrameFill_ = 0;
            ok = drainAudio(audioFrame_, error) && ok;
        }
        if (audioCodec_ && audioStream_ && packet_)
        {
            avcodec_send_frame(audioCodec_, nullptr);
            ok = drainAudio(nullptr, error) && ok;
        }
        if (format_)
        {
            if (headerWritten_ && av_write_trailer(format_) < 0 && ok)
            {
                ok = false;
                if (error)
                    *error = QString::fromUtf8("写入 MP4 尾失败");
            }
            if (format_->pb)
            {
                avio_closep(&format_->pb);
            }
        }
        if (packet_)
            av_packet_free(&packet_);
        if (frame_)
            av_frame_free(&frame_);
        if (audioFrame_)
            av_frame_free(&audioFrame_);
        if (videoCodec_)
            avcodec_free_context(&videoCodec_);
        if (audioCodec_)
            avcodec_free_context(&audioCodec_);
        if (format_)
            avformat_free_context(format_);
        format_ = nullptr;
        videoCodec_ = nullptr;
        audioCodec_ = nullptr;
        return ok;
    }

  private:
    bool drainVideo(QString* error)
    {
        if (!videoCodec_ || !packet_ || !videoStream_)
        {
            if (error)
                *error = QString::fromUtf8("视频编码器未就绪");
            return false;
        }
        while (true)
        {
            const int ret = avcodec_receive_packet(videoCodec_, packet_);
            if (ret == AVERROR(EAGAIN) || ret == AVERROR_EOF)
            {
                return true;
            }
            if (ret < 0)
            {
                if (error)
                    *error = snapCoveAvError(ret, "视频编码失败");
                return false;
            }
            av_packet_rescale_ts(packet_, videoCodec_->time_base, videoStream_->time_base);
            packet_->stream_index = videoStream_->index;
            if (av_interleaved_write_frame(format_, packet_) < 0)
            {
                if (error)
                    *error = QString::fromUtf8("写入视频包失败");
                return false;
            }
            av_packet_unref(packet_);
        }
    }

    bool drainAudio(AVFrame* frame, QString* error)
    {
        if (!audioCodec_ || !audioStream_ || !packet_)
        {
            if (error)
                *error = QString::fromUtf8("音频编码器未就绪");
            return false;
        }
        int ret = avcodec_send_frame(audioCodec_, frame);
        if (ret < 0 && frame)
        {
            if (error)
                *error = snapCoveAvError(ret, "发送音频帧失败");
            return false;
        }
        while (true)
        {
            ret = avcodec_receive_packet(audioCodec_, packet_);
            if (ret == AVERROR(EAGAIN) || ret == AVERROR_EOF)
            {
                return true;
            }
            if (ret < 0)
            {
                if (error)
                    *error = snapCoveAvError(ret, "音频编码失败");
                return false;
            }
            av_packet_rescale_ts(packet_, AVRational{1, 48000}, audioStream_->time_base);
            packet_->stream_index = audioStream_->index;
            if (av_interleaved_write_frame(format_, packet_) < 0)
            {
                if (error)
                    *error = QString::fromUtf8("写入音频包失败");
                return false;
            }
            av_packet_unref(packet_);
        }
    }

    AVFormatContext* format_ = nullptr;
    AVCodecContext* videoCodec_ = nullptr;
    AVCodecContext* audioCodec_ = nullptr;
    AVStream* videoStream_ = nullptr;
    AVStream* audioStream_ = nullptr;
    AVFrame* frame_ = nullptr;
    AVFrame* audioFrame_ = nullptr;
    AVPacket* packet_ = nullptr;
    int audioFrameSize_ = 1024;
    int audioFrameFill_ = 0;
    qint64 audioPts_ = 0;
    bool headerWritten_ = false;
};

#endif

}

bool SnapCoveVideoExporter::exportVideo(const QString& path, int qualityLevel,
                                        const SnapCoveRecordConfig& config,
                                        const SnapCoveRecordSession& session,
                                        const SnapCoveEventTrackWriter& eventTrack, qint64 startMs,
                                        qint64 endMs, const std::function<bool(int, int)>& progress,
                                        const std::function<bool()>& cancelled, QString* error)
{
    if (error)
    {
        error->clear();
    }
    SnapCoveIntermediateTrackReader reader;
    if (!reader.open(session.directory, error))
    {
        return false;
    }
    if (reader.logicalCount() <= 0)
    {
        if (error)
            *error = QStringLiteral("录制内容为空");
        return false;
    }
    qint64 clampedStart = qBound<qint64>(0, startMs, session.durationMs);
    qint64 clampedEnd = qBound<qint64>(0, endMs, session.durationMs);
    if (clampedEnd <= clampedStart)
    {
        clampedStart = 0;
        clampedEnd = session.durationMs;
    }
    const qint64 duration = clampedEnd - clampedStart;
    if (duration <= 0)
    {
        if (error)
            *error = QStringLiteral("无有效录制内容");
        return false;
    }

#if defined(SNAPCOVE_HAVE_FFMPEG)
    const int fps = snapCoveExportFps(qualityLevel);
    const qint64 bitrate = snapCoveExportBitrate(session.frameSize, fps, qualityLevel);
    struct SnapCoveMuxFileGuard
    {
        QString path;
        bool armed = true;
        ~SnapCoveMuxFileGuard()
        {
            if (armed)
            {
                QFile::remove(path);
            }
        }
    } muxFileGuard;
    muxFileGuard.path = path;
    SnapCoveFfmpegMuxSession mux;
    if (!mux.start(path, session.frameSize, fps, bitrate, config.hardwareAcceleration, qualityLevel,
                   session.hasAudio(), error))
    {
        return false;
    }

    SnapCoveCameraTrackReader cameraTrack;
    if (config.cameraEnabled)
    {
        cameraTrack.load(QDir(session.directory).filePath(QStringLiteral("camera_record.dat")));
    }

    const qint64 outputFrames = (duration * fps + 999) / 1000;
    struct SwsGuard
    {
        SwsContext* ctx = nullptr;
        ~SwsGuard()
        {
            if (ctx)
                sws_freeContext(ctx);
        }
    } swsGuard;
    SwsContext* sws =
        sws_getContext(session.frameSize.width(), session.frameSize.height(), AV_PIX_FMT_RGB32,
                       session.frameSize.width(), session.frameSize.height(),
                       mux.videoPixelFormat(), SWS_POINT, nullptr, nullptr, nullptr);
    if (!sws)
    {
        if (error)
            *error = QStringLiteral("无法创建像素转换器");
        return false;
    }
    swsGuard.ctx = sws;
    qint64 previousPhysical = -1;
    QImage previousFrame;
    const SnapCoveEventTrackSnapshot eventSnapshot = eventTrack.snapshot();
    for (qint64 i = 0; i < outputFrames; ++i)
    {
        if (cancelled && cancelled())
        {
            if (error)
                *error = QStringLiteral("导出已取消");
            return false;
        }
        const qint64 timeline = clampedStart + i * 1000 / fps;
        const qint64 logical = snapCoveLogicalIndexAt(reader, timeline);
        QImage frame =
            snapCoveDecodeFrameCached(reader, logical, &previousPhysical, &previousFrame, error);
        if (frame.isNull())
        {
            return false;
        }
        const qint64 nextTime = timeline + 1000 / fps;
        frame = SnapCoveRecordEffects::apply(frame, eventSnapshot, timeline, nextTime, session,
                                             &config);
        if (!cameraTrack.isEmpty())
        {
            const QImage cameraImage = cameraTrack.frameAt(timeline);
            if (!cameraImage.isNull())
            {
                SnapCoveRecordEffects::drawCameraOverlay(&frame, cameraImage, config);
            }
        }
        AVFrame* yuv = mux.videoFrame();
        if (av_frame_make_writable(yuv) < 0)
        {
            if (error)
                *error = QStringLiteral("视频帧缓冲不可写");
            return false;
        }
        const uint8_t* srcPlanes[4] = {frame.constBits(), nullptr, nullptr, nullptr};
        const int srcStride[4] = {static_cast<int>(frame.bytesPerLine()), 0, 0, 0};
        uint8_t* dstPlanes[4] = {yuv->data[0], yuv->data[1], yuv->data[2], nullptr};
        const int dstStride[4] = {yuv->linesize[0], yuv->linesize[1], yuv->linesize[2], 0};
        sws_scale(sws, srcPlanes, srcStride, 0, frame.height(), dstPlanes, dstStride);
        if (!mux.writeVideoFrame(yuv, i, error))
        {
            return false;
        }
        if (progress && !progress(static_cast<int>((i + 1) * 85 / outputFrames),
                                  static_cast<int>(SnapCoveRecordExportStage::VideoTrack)))
        {
            if (error)
                *error = QStringLiteral("导出已取消");
            return false;
        }
    }

    if (session.hasAudio())
    {
        if (progress && !progress(85, static_cast<int>(SnapCoveRecordExportStage::AudioMix)))
        {
            if (error)
                *error = QStringLiteral("导出已取消");
            return false;
        }
        struct MixSource
        {
            SnapCoveAudioSegment segment;
            QString kind;
            double gain = 1.0;
            int inRate = 48000;
            int inChannels = 2;
            qint64 inFrames = 0;
            qint64 outFrames = 0;
            QFile file;
            QByteArray window;
            qint64 windowStart = 0;
            qint64 windowFrames = 0;
        };
        std::vector<std::unique_ptr<MixSource>> sources;
        const QVector<SnapCoveAudioSegment> allSegments = session.allSegments();
        sources.reserve(allSegments.size());
        for (const SnapCoveAudioSegment& segment : allSegments)
        {
            auto source = std::make_unique<MixSource>();
            source->segment = segment;
            source->kind = segment.kind;
            if (source->kind.isEmpty())
            {
                source->kind =
                    segment.filePath.contains(QStringLiteral("microphone"), Qt::CaseInsensitive)
                        ? QStringLiteral("microphone")
                        : QStringLiteral("system");
            }
            const double configuredGain = source->kind == QStringLiteral("microphone")
                                              ? config.microphoneGain
                                              : config.systemAudioGain;
            source->gain = std::clamp(configuredGain * snapCoveAudioMakeupGain, 0.0, 4.0);
            source->inRate =
                segment.sampleRate > 0 ? qBound(8000, segment.sampleRate, 192000) : 48000;
            source->inChannels = segment.channels > 0 ? qBound(1, segment.channels, 32) : 2;
            source->inFrames = segment.sampleCount;
            if (source->inFrames <= 0)
            {
                QFileInfo info(segment.filePath);
                source->inFrames = std::max<qint64>(
                    qint64(0), (info.size() - 44) /
                                   (source->inChannels * static_cast<qint64>(sizeof(int16_t))));
            }
            if (source->inFrames <= 0)
            {
                continue;
            }
            source->outFrames = (source->inFrames * 48000 + source->inRate - 1) / source->inRate;
            if (source->outFrames <= 0)
            {
                continue;
            }
            source->file.setFileName(segment.filePath);
            if (!source->file.open(QIODevice::ReadOnly))
            {
                continue;
            }
            sources.push_back(std::move(source));
        }
        if (sources.empty())
        {
            if (error)
            {
                *error = QStringLiteral("音频段不可读，无法混音");
            }
            return false;
        }
        auto ensureWindow = [](MixSource& source, qint64 needStart, qint64 needEnd)
        {
            needStart = std::max<qint64>(0, needStart);
            needEnd = std::min(needEnd, source.inFrames);
            if (needEnd <= needStart)
            {
                source.windowFrames = 0;
                return;
            }
            if (needStart >= source.windowStart &&
                needEnd <= source.windowStart + source.windowFrames)
            {
                return;
            }
            source.windowStart = needStart;
            source.windowFrames = needEnd - needStart;
            source.file.seek(44 +
                             needStart * source.inChannels * static_cast<qint64>(sizeof(int16_t)));
            source.window = source.file.read(source.windowFrames * source.inChannels *
                                             static_cast<qint64>(sizeof(int16_t)));
            source.windowFrames =
                source.window.size() / (source.inChannels * static_cast<qint64>(sizeof(int16_t)));
        };
        auto sampleAt = [](const MixSource& source, qint64 frame, int channel) -> double
        {
            frame = qBound<qint64>(0, frame, source.inFrames - 1);
            const qint64 index = (frame - source.windowStart) * source.inChannels + channel;
            const qint64 samples = source.windowFrames * source.inChannels;
            if (index < 0 || index >= samples)
            {
                return 0.0;
            }
            int16_t value = 0;
            memcpy(&value, source.window.constData() + index * sizeof(int16_t), sizeof(int16_t));
            return value * source.gain;
        };

        const int rate = 48000;
        const qint64 totalFrames = duration * rate / 1000;
        const int chunkFrames = rate / 10;
        std::vector<int16_t> mixBuffer(static_cast<size_t>(chunkFrames) * 2);
        for (qint64 offset = 0; offset < totalFrames; offset += chunkFrames)
        {
            if (cancelled && cancelled())
            {
                if (error)
                    *error = QStringLiteral("导出已取消");
                return false;
            }
            const int frames =
                static_cast<int>(std::min<qint64>(chunkFrames, totalFrames - offset));
            std::fill(mixBuffer.begin(), mixBuffer.begin() + frames * 2, 0);
            for (int s = 0; s < static_cast<int>(sources.size()); ++s)
            {
                MixSource& source = *sources[s];
                const qint64 segOutStart =
                    (source.segment.timelineOffsetMs - clampedStart) * rate / 1000;
                const qint64 segOffset = offset - segOutStart;
                if (segOffset >= source.outFrames || segOffset + frames <= 0)
                {
                    continue;
                }
                const qint64 inStart = segOffset * source.inRate / rate;
                const qint64 inEnd = (segOffset + frames) * source.inRate / rate + 2;
                ensureWindow(source, inStart, inEnd);
                for (int i = 0; i < frames; ++i)
                {
                    const qint64 outPos = segOffset + i;
                    if (outPos < 0 || outPos >= source.outFrames)
                    {
                        continue;
                    }
                    const double srcPos = outPos * static_cast<double>(source.inRate) / rate;
                    const qint64 pos = static_cast<qint64>(srcPos);
                    const double frac = srcPos - static_cast<double>(pos);
                    const double l = sampleAt(source, pos, 0) * (1.0 - frac) +
                                     sampleAt(source, pos + 1, 0) * frac;
                    const double r = source.inChannels >= 2
                                         ? sampleAt(source, pos, 1) * (1.0 - frac) +
                                               sampleAt(source, pos + 1, 1) * frac
                                         : l;
                    const int base = i * 2;
                    mixBuffer[base] = static_cast<int16_t>(
                        qBound(-32768, static_cast<int>(mixBuffer[base] + l), 32767));
                    mixBuffer[base + 1] = static_cast<int16_t>(
                        qBound(-32768, static_cast<int>(mixBuffer[base + 1] + r), 32767));
                }
            }
            if (!mux.writeAudioSamples(mixBuffer.data(), frames, offset, error))
            {
                return false;
            }
            if (progress && !progress(85 + static_cast<int>((offset + frames) * 14 / totalFrames),
                                      static_cast<int>(SnapCoveRecordExportStage::AudioMix)))
            {
                if (error)
                    *error = QStringLiteral("导出已取消");
                return false;
            }
        }
    }

    if (progress && !progress(99, static_cast<int>(SnapCoveRecordExportStage::Complete)))
    {
        if (error)
            *error = QStringLiteral("导出已取消");
        return false;
    }
    if (!mux.finish(error))
    {
        sws_freeContext(sws);
        swsGuard.ctx = nullptr;
        return false;
    }
    sws_freeContext(sws);
    swsGuard.ctx = nullptr;
    if (progress && !progress(100, static_cast<int>(SnapCoveRecordExportStage::Complete)))
    {
        if (error)
            *error = QStringLiteral("导出已取消");
        return false;
    }
    muxFileGuard.armed = false;
    return true;
#else
    Q_UNUSED(qualityLevel);
    Q_UNUSED(config);
    Q_UNUSED(eventTrack);
    Q_UNUSED(cancelled);
    Q_UNUSED(progress);
    if (error)
        *error = QStringLiteral("当前平台不支持视频导出");
    return false;
#endif
}

}
