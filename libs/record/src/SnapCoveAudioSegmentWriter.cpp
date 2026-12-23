// @Author      ：幸运锦鲤
// @Time        : 2026-11-17
// @version     : C++
// @Update time : 2026-12-23
// @Description : 音频分段写入实现

#include <snapcove/SnapCoveAudioSegmentWriter.h>
#include <snapcove/SnapCoveLog.h>

#include <QDir>

#include <cstdio>
#include <cstring>
#include <limits>

namespace snapcove
{

namespace
{

void snapCovePutU16(char* out, quint16 value)
{
    out[0] = char(value & 0xFF);
    out[1] = char((value >> 8) & 0xFF);
}

void snapCovePutU32(char* out, quint32 value)
{
    out[0] = char(value & 0xFF);
    out[1] = char((value >> 8) & 0xFF);
    out[2] = char((value >> 16) & 0xFF);
    out[3] = char((value >> 24) & 0xFF);
}

bool snapCoveWriteAll(std::FILE* file, const void* data, size_t size)
{
    return size == 0 || std::fwrite(data, 1, size, file) == size;
}

}

SnapCoveAudioSegmentWriter::SnapCoveAudioSegmentWriter(const QString& kind) : snapCoveKind_(kind) {}

SnapCoveAudioSegmentWriter::~SnapCoveAudioSegmentWriter()
{
    finishSegment();
}

bool SnapCoveAudioSegmentWriter::startSegment(const QString& directory, qint64 timelineOffsetMs,
                                              int sampleRate, int channels, QString* error)
{
    QMutexLocker locker(&snapCoveMutex_);
    return startSegmentLocked(directory, timelineOffsetMs, sampleRate, channels, error);
}

bool SnapCoveAudioSegmentWriter::startSegmentLocked(const QString& directory,
                                                    qint64 timelineOffsetMs, int sampleRate,
                                                    int channels, QString* error)
{
    if (sampleRate <= 0 || sampleRate > 192000 || channels <= 0 || channels > 32)
    {
        if (error)
        {
            *error = QStringLiteral("音频格式无效: %1Hz %2声道").arg(sampleRate).arg(channels);
        }
        return false;
    }
    QString previousError;
    if (!finishSegmentLocked(&previousError))
    {
        if (error)
        {
            *error = QStringLiteral("上一音频段收尾失败: %1").arg(previousError);
        }
        return false;
    }
    QDir dir(directory);
    if (!dir.exists() && !dir.mkpath(QStringLiteral(".")))
    {
        if (error)
        {
            *error = QStringLiteral("无法创建录制目录: %1").arg(directory);
        }
        return false;
    }
    snapCoveDirectory_ = directory;
    const QString path = dir.filePath(
        QStringLiteral("%1_part%2.wav").arg(snapCoveKind_).arg(snapCovePartCounter_++));
    snapCoveFile_ = std::fopen(path.toLocal8Bit().constData(), "wb");
    if (!snapCoveFile_)
    {
        if (error)
        {
            *error = QStringLiteral("无法创建 WAV 段文件: %1").arg(path);
        }
        return false;
    }

    snapCoveCurrent_ = SnapCoveAudioSegment{};
    snapCoveCurrent_.filePath = path;
    snapCoveCurrent_.kind = snapCoveKind_;
    snapCoveCurrent_.timelineOffsetMs = timelineOffsetMs;
    snapCoveCurrent_.sampleRate = sampleRate;
    snapCoveCurrent_.channels = channels;
    snapCoveDataBytes_ = 0;
    snapCovePendingSamples_.clear();
    snapCoveFormatLocked_ = false;

    char header[44];
    std::memset(header, 0, sizeof(header));
    if (!snapCoveWriteAll(snapCoveFile_, header, sizeof(header)))
    {
        std::fclose(snapCoveFile_);
        snapCoveFile_ = nullptr;
        std::remove(path.toLocal8Bit().constData());
        if (error)
        {
            *error = QStringLiteral("WAV 头写入失败: %1").arg(path);
        }
        return false;
    }
    return true;
}

void SnapCoveAudioSegmentWriter::updateFormat(int sampleRate, int channels)
{
    QMutexLocker locker(&snapCoveMutex_);
    if (sampleRate <= 0 || sampleRate > 192000 || channels <= 0 || channels > 32)
    {
        return;
    }
    if (snapCoveFile_)
    {
        snapCoveCurrent_.sampleRate = sampleRate;
        snapCoveCurrent_.channels = channels;
        snapCoveFormatLocked_ = true;
        QString flushError;
        if (!flushPendingLocked(&flushError))
        {
            SNAPCOVE_LOG_WARN(logcategory::Capture,
                              QStringLiteral("音频段缓存样本落盘失败: %1").arg(flushError));
        }
    }
}

bool SnapCoveAudioSegmentWriter::flushPendingLocked(QString* error)
{
    if (snapCovePendingSamples_.isEmpty())
    {
        return true;
    }
    const char* data = snapCovePendingSamples_.constData();
    const qint64 bytes = qint64(snapCovePendingSamples_.size());
    if (!snapCoveWriteAll(snapCoveFile_, data, size_t(bytes)))
    {
        if (error)
        {
            *error = QStringLiteral("WAV 数据写入失败");
        }
        snapCovePendingSamples_.clear();
        return false;
    }
    snapCoveDataBytes_ += bytes;
    snapCovePendingSamples_.clear();
    return true;
}

bool SnapCoveAudioSegmentWriter::writeSamples(const qint16* samples, int frames, int channels,
                                              QString* error)
{
    QMutexLocker locker(&snapCoveMutex_);
    if (!snapCoveFile_)
    {
        if (error)
        {
            *error = QStringLiteral("WAV 段未打开");
        }
        return false;
    }
    if (frames <= 0)
    {
        return true;
    }
    if (channels <= 0 || channels > 32)
    {
        return true;
    }
    const size_t sampleCount = size_t(frames) * size_t(channels);
    if (sampleCount > size_t(std::numeric_limits<int>::max()) / sizeof(qint16))
    {
        if (error)
        {
            *error = QStringLiteral("音频回调样本数过大");
        }
        return false;
    }
    const int byteCount = int(sampleCount * sizeof(qint16));
    if (!snapCoveFormatLocked_)
    {
        constexpr int snapCoveMaxPendingBytes = 64 * 1024 * 1024;
        if (snapCovePendingSamples_.size() + byteCount > snapCoveMaxPendingBytes)
        {
            if (error)
            {
                *error = QStringLiteral("音频格式确认前缓存超过上限");
            }
            return false;
        }
        snapCovePendingSamples_.append(reinterpret_cast<const char*>(samples), byteCount);
        return true;
    }
    if (channels != snapCoveCurrent_.channels)
    {
        if (error)
        {
            *error = QStringLiteral("音频回调声道数与段格式不一致: %1 != %2")
                         .arg(channels)
                         .arg(snapCoveCurrent_.channels);
        }
        return false;
    }
    const size_t bytes = size_t(byteCount);
    if (bytes == 0)
    {
        return true;
    }
    constexpr qint64 snapCoveWavDataLimit = 0xFFFFFFDCLL - 36;
    if (snapCoveDataBytes_ + qint64(bytes) > snapCoveWavDataLimit)
    {
        QString rotateError;
        const int rate = snapCoveCurrent_.sampleRate;
        const int segmentChannels = snapCoveCurrent_.channels;
        if (!finishSegmentLocked(&rotateError))
        {
            if (error)
            {
                *error = QStringLiteral("WAV 段轮转收尾失败: %1").arg(rotateError);
            }
            return false;
        }
        const qint64 offset =
            snapCoveSegments_.isEmpty()
                ? snapCoveCurrent_.timelineOffsetMs
                : snapCoveSegments_.last().timelineOffsetMs + snapCoveSegments_.last().durationMs;
        if (!startSegmentLocked(snapCoveDirectory_, offset, rate, segmentChannels, &rotateError))
        {
            if (error)
            {
                *error = QStringLiteral("WAV 段轮转开启失败: %1").arg(rotateError);
            }
            return false;
        }
        snapCoveFormatLocked_ = true;
    }
    if (!snapCoveWriteAll(snapCoveFile_, samples, bytes))
    {
        if (error)
        {
            *error = QStringLiteral("WAV 数据写入失败");
        }
        return false;
    }
    snapCoveDataBytes_ += qint64(bytes);
    return true;
}

bool SnapCoveAudioSegmentWriter::writeHeader(qint64 dataBytes, QString* error)
{
    if (!snapCoveFile_)
    {
        return false;
    }
    const int sampleRate = snapCoveCurrent_.sampleRate;
    const int channels = snapCoveCurrent_.channels;
    const quint16 blockAlign = quint16(channels * sizeof(qint16));
    const quint32 byteRate = quint32(sampleRate) * blockAlign;
    if (dataBytes > 0xFFFFFFDCLL - 36)
    {
        if (error)
        {
            *error = QStringLiteral("WAV 段超出 4GB 容量上限");
        }
        return false;
    }

    char header[44];
    std::memcpy(header, "RIFF", 4);
    snapCovePutU32(header + 4, quint32(36 + dataBytes));
    std::memcpy(header + 8, "WAVE", 4);
    std::memcpy(header + 12, "fmt ", 4);
    snapCovePutU32(header + 16, 16);
    snapCovePutU16(header + 20, 1);
    snapCovePutU16(header + 22, quint16(channels));
    snapCovePutU32(header + 24, quint32(sampleRate));
    snapCovePutU32(header + 28, byteRate);
    snapCovePutU16(header + 32, blockAlign);
    snapCovePutU16(header + 34, 16);
    std::memcpy(header + 36, "data", 4);
    snapCovePutU32(header + 40, quint32(dataBytes));

    if (std::fseek(snapCoveFile_, 0, SEEK_SET) != 0 ||
        !snapCoveWriteAll(snapCoveFile_, header, sizeof(header)) || std::fflush(snapCoveFile_) != 0)
    {
        if (error)
        {
            *error = QStringLiteral("WAV 头回写失败");
        }
        return false;
    }
    return true;
}

bool SnapCoveAudioSegmentWriter::finishSegment(QString* error)
{
    QMutexLocker locker(&snapCoveMutex_);
    return finishSegmentLocked(error);
}

bool SnapCoveAudioSegmentWriter::finishSegmentLocked(QString* error)
{
    if (!snapCoveFile_)
    {
        return true;
    }
    QString flushError;
    if (!flushPendingLocked(&flushError))
    {
        if (error && error->isEmpty())
        {
            *error = flushError;
        }
        std::fclose(snapCoveFile_);
        snapCoveFile_ = nullptr;
        std::remove(snapCoveCurrent_.filePath.toLocal8Bit().constData());
        snapCoveCurrent_ = SnapCoveAudioSegment{};
        snapCoveDataBytes_ = 0;
        return false;
    }
    if (snapCoveDataBytes_ <= 0)
    {
        std::fclose(snapCoveFile_);
        snapCoveFile_ = nullptr;
        const QByteArray path = snapCoveCurrent_.filePath.toLocal8Bit();
        if (!path.isEmpty())
        {
            std::remove(path.constData());
        }
        snapCoveCurrent_ = SnapCoveAudioSegment{};
        return true;
    }
    const bool headerOk = writeHeader(snapCoveDataBytes_, error);
    std::fclose(snapCoveFile_);
    snapCoveFile_ = nullptr;

    if (!headerOk)
    {
        std::remove(snapCoveCurrent_.filePath.toLocal8Bit().constData());
        snapCoveDataBytes_ = 0;
        return false;
    }
    snapCoveCurrent_.sampleCount =
        snapCoveDataBytes_ / (sizeof(qint16) * qint64(snapCoveCurrent_.channels));
    snapCoveCurrent_.durationMs =
        snapCoveCurrent_.sampleRate > 0
            ? qint64(snapCoveCurrent_.sampleCount) * 1000 / snapCoveCurrent_.sampleRate
            : 0;
    snapCoveSegments_.append(snapCoveCurrent_);
    snapCoveDataBytes_ = 0;
    return true;
}

bool SnapCoveAudioSegmentWriter::isOpen() const
{
    QMutexLocker locker(&snapCoveMutex_);
    return snapCoveFile_ != nullptr;
}

QVector<SnapCoveAudioSegment> SnapCoveAudioSegmentWriter::segments() const
{
    QMutexLocker locker(&snapCoveMutex_);
    return snapCoveSegments_;
}

qint64 SnapCoveAudioSegmentWriter::totalDurationMs() const
{
    QMutexLocker locker(&snapCoveMutex_);
    qint64 total = 0;
    for (const SnapCoveAudioSegment& segment : snapCoveSegments_)
    {
        total += segment.durationMs;
    }
    return total;
}

void SnapCoveAudioSegmentWriter::reset()
{
    QMutexLocker locker(&snapCoveMutex_);
    finishSegmentLocked(nullptr);
    snapCoveSegments_.clear();
}

}
