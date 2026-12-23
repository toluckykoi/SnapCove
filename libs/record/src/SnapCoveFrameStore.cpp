// @Author      ：幸运锦鲤
// @Time        : 2026-11-17
// @version     : C++
// @Update time : 2026-12-23
// @Description : 帧存储读写与帧缓存解码实现

#include <snapcove/SnapCoveFrameStore.h>

#include <QBuffer>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QImageReader>

#include <cstdio>
#include <cstring>

namespace snapcove
{

namespace
{

constexpr char snapCoveMagic[4] = {'S', 'L', 'F', 'R'};
constexpr quint32 snapCoveVersion = 1;

bool snapCoveWriteAll(std::FILE* file, const void* data, size_t size)
{
    return size == 0 || std::fwrite(data, 1, size, file) == size;
}

bool snapCoveEncodePng(const QImage& frame, QByteArray* out)
{
    QBuffer buffer(out);
    buffer.open(QIODevice::WriteOnly);
    return frame.save(&buffer, "PNG");
}

}

SnapCoveFrameStoreWriter::SnapCoveFrameStoreWriter() = default;

SnapCoveFrameStoreWriter::~SnapCoveFrameStoreWriter()
{
    finish();
}

bool SnapCoveFrameStoreWriter::open(const QString& framesPath, const QString& indexesPath,
                                    const QSize& frameSize, QString* error)
{
    if (frameSize.width() <= 0 || frameSize.height() <= 0)
    {
        if (error)
        {
            *error = QStringLiteral("帧尺寸无效");
        }
        return false;
    }
    finish();

    snapCoveFrames_ = std::fopen(framesPath.toLocal8Bit().constData(), "wb");
    snapCoveIndexes_ = std::fopen(indexesPath.toLocal8Bit().constData(), "wb");
    if (!snapCoveFrames_ || !snapCoveIndexes_)
    {
        if (error)
        {
            *error = QStringLiteral("无法创建无损帧容器: %1").arg(framesPath);
        }
        finish();
        return false;
    }

    char header[20];
    std::memcpy(header, snapCoveMagic, 4);
    std::memcpy(header + 4, &snapCoveVersion, 4);
    const int width = frameSize.width();
    const int height = frameSize.height();
    std::memcpy(header + 8, &width, 4);
    std::memcpy(header + 12, &height, 4);
    std::memset(header + 16, 0, 4);
    if (!snapCoveWriteAll(snapCoveFrames_, header, sizeof(header)))
    {
        if (error)
        {
            *error = QStringLiteral("容器头写入失败");
        }
        finish();
        return false;
    }

    snapCoveFrameSize_ = frameSize;
    snapCoveLogical_ = 0;
    snapCovePhysical_ = 0;
    snapCovePreviousFrame_ = QImage();
    snapCovePreviousPhysical_ = -1;
    snapCoveDuplicateFrames_ = 0;
    snapCoveFailed_ = false;
    return true;
}

bool SnapCoveFrameStoreWriter::isOpen() const
{
    return snapCoveFrames_ != nullptr;
}

QSize SnapCoveFrameStoreWriter::frameSize() const
{
    return snapCoveFrameSize_;
}

qint64 SnapCoveFrameStoreWriter::logicalCount() const
{
    return snapCoveLogical_;
}

qint64 SnapCoveFrameStoreWriter::physicalCount() const
{
    return snapCovePhysical_;
}

qint64 SnapCoveFrameStoreWriter::appendFrame(const QImage& frame, qint64 timestampMs,
                                             QString* error)
{
    if (!snapCoveFrames_)
    {
        if (error)
        {
            *error = QStringLiteral("容器未打开");
        }
        return -1;
    }
    if (snapCoveFailed_)
    {
        if (error)
        {
            *error = QStringLiteral("容器已处于写入失败状态");
        }
        return -1;
    }
    if (frame.isNull() || frame.size() != snapCoveFrameSize_)
    {
        if (error)
        {
            *error = QStringLiteral("帧尺寸与容器不一致: %1x%2 != %3x%4")
                         .arg(frame.width())
                         .arg(frame.height())
                         .arg(snapCoveFrameSize_.width())
                         .arg(snapCoveFrameSize_.height());
        }
        return -1;
    }

    qint64 physical = -1;
    const bool duplicate = snapCovePreviousPhysical_ >= 0 && frame == snapCovePreviousFrame_;
    if (duplicate)
    {
        physical = snapCovePreviousPhysical_;
        ++snapCoveDuplicateFrames_;
    }
    else
    {
        QByteArray png;
        if (!snapCoveEncodePng(frame, &png))
        {
            if (error)
            {
                *error = QStringLiteral("无损帧压缩失败");
            }
            snapCoveFailed_ = true;
            return -1;
        }
        const quint32 size = quint32(png.size());
        if (!snapCoveWriteAll(snapCoveFrames_, &size, sizeof(size)) ||
            !snapCoveWriteAll(snapCoveFrames_, png.constData(), size_t(png.size())))
        {
            if (error)
            {
                *error = QStringLiteral("容器帧写入失败");
            }
            snapCoveFailed_ = true;
            return -1;
        }
        physical = snapCovePhysical_;
        ++snapCovePhysical_;
        snapCovePreviousFrame_ = frame;
    }
    snapCovePreviousPhysical_ = physical;

    char line[96];
    const int written = std::snprintf(
        line, sizeof(line), "%lld %lld %lld\n", static_cast<long long>(snapCoveLogical_),
        static_cast<long long>(physical), static_cast<long long>(timestampMs));
    if (!snapCoveWriteAll(snapCoveIndexes_, line, size_t(written)))
    {
        if (error)
        {
            *error = QStringLiteral("帧索引写入失败");
        }
        snapCoveFailed_ = true;
        return -1;
    }

    ++snapCoveLogical_;
    return physical;
}

bool SnapCoveFrameStoreWriter::finish(QString* error)
{
    bool ok = true;
    if (snapCoveIndexes_)
    {
        if (std::fflush(snapCoveIndexes_) != 0)
        {
            ok = false;
            if (error)
            {
                *error = QStringLiteral("帧索引提交失败");
            }
        }
        std::fclose(snapCoveIndexes_);
        snapCoveIndexes_ = nullptr;
    }
    if (snapCoveFrames_)
    {
        if (std::fflush(snapCoveFrames_) != 0)
        {
            ok = false;
            if (error && error->isEmpty())
            {
                *error = QStringLiteral("容器提交失败");
            }
        }
        std::fclose(snapCoveFrames_);
        snapCoveFrames_ = nullptr;
    }
    if (snapCoveFailed_)
    {
        if (error && error->isEmpty())
        {
            *error = QStringLiteral("容器曾发生写入失败");
        }
        return false;
    }
    return ok;
}

SnapCoveFrameStoreReader::SnapCoveFrameStoreReader() = default;

SnapCoveFrameStoreReader::~SnapCoveFrameStoreReader()
{
    close();
}

bool SnapCoveFrameStoreReader::open(const QString& framesPath, const QString& indexesPath,
                                    QString* error)
{
    close();
    snapCoveFramesPath_ = framesPath;

    const QString indexFile = indexesPath.isEmpty()
                                  ? QDir(QFileInfo(framesPath).absolutePath())
                                        .filePath(QStringLiteral("frame_indexes.dat"))
                                  : indexesPath;
    QFile index(indexFile);
    if (!index.open(QIODevice::ReadOnly | QIODevice::Text))
    {
        if (error)
        {
            *error = QStringLiteral("帧索引读取失败: %1").arg(indexFile);
        }
        return false;
    }

    while (!index.atEnd())
    {
        const QByteArray line = index.readLine().trimmed();
        if (line.isEmpty())
        {
            continue;
        }
        const QList<QByteArray> parts = line.split(' ');
        if (parts.size() < 3)
        {
            continue;
        }
        snapCovePhysicalIds_.append(parts.at(1).toLongLong());
        snapCoveTimestamps_.append(parts.at(2).toLongLong());
    }
    if (snapCovePhysicalIds_.isEmpty())
    {
        if (error)
        {
            *error = QStringLiteral("帧索引为空: %1").arg(indexFile);
        }
        return false;
    }

    QFile frames(framesPath);
    if (!frames.open(QIODevice::ReadOnly))
    {
        if (error)
        {
            *error = QStringLiteral("容器打开失败: %1").arg(framesPath);
        }
        return false;
    }
    char header[20];
    if (frames.read(header, sizeof(header)) != sizeof(header) ||
        std::memcmp(header, snapCoveMagic, 4) != 0)
    {
        if (error)
        {
            *error = QStringLiteral("容器头无效: %1").arg(framesPath);
        }
        return false;
    }
    int width = 0;
    int height = 0;
    std::memcpy(&width, header + 8, 4);
    std::memcpy(&height, header + 12, 4);
    if (width <= 0 || height <= 0 || width > 16384 || height > 16384)
    {
        if (error)
        {
            *error = QStringLiteral("容器头尺寸无效: %1x%2").arg(width).arg(height);
        }
        return false;
    }
    snapCoveFrameSize_ = QSize(width, height);

    snapCovePhysicalCount_ = 0;
    snapCoveOffsets_.clear();
    const qint64 containerSize = frames.size();
    while (!frames.atEnd())
    {
        const qint64 sizeFieldPos = frames.pos();
        quint32 size = 0;
        if (frames.read(reinterpret_cast<char*>(&size), sizeof(size)) != sizeof(size))
        {
            break;
        }
        const qint64 payloadStart = sizeFieldPos + qint64(sizeof(size));
        if (qint64(size) > containerSize - payloadStart)
        {
            break;
        }
        snapCoveOffsets_.append(sizeFieldPos);
        ++snapCovePhysicalCount_;
        if (!frames.seek(payloadStart + qint64(size)))
        {
            break;
        }
    }
    if (snapCovePhysicalCount_ == 0)
    {
        if (error)
        {
            *error = QStringLiteral("容器中没有物理帧");
        }
        return false;
    }
    return true;
}

bool SnapCoveFrameStoreReader::isOpen() const
{
    return snapCovePhysicalCount_ > 0;
}

void SnapCoveFrameStoreReader::close()
{
    if (snapCoveFramesFile_.isOpen())
    {
        snapCoveFramesFile_.close();
    }
    snapCoveFramesPath_.clear();
    snapCovePhysicalIds_.clear();
    snapCoveTimestamps_.clear();
    snapCoveOffsets_.clear();
    snapCoveFrameSize_ = QSize();
    snapCovePhysicalCount_ = 0;
}

QSize SnapCoveFrameStoreReader::frameSize() const
{
    return snapCoveFrameSize_;
}

qint64 SnapCoveFrameStoreReader::logicalCount() const
{
    return snapCovePhysicalIds_.size();
}

qint64 SnapCoveFrameStoreReader::physicalCount() const
{
    return snapCovePhysicalCount_;
}

qint64 SnapCoveFrameStoreReader::timestampAt(qint64 logicalIndex) const
{
    if (logicalIndex < 0 || logicalIndex >= qint64(snapCoveTimestamps_.size()))
    {
        return -1;
    }
    return snapCoveTimestamps_.at(int(logicalIndex));
}

qint64 SnapCoveFrameStoreReader::physicalIdAt(qint64 logicalIndex) const
{
    if (logicalIndex < 0 || logicalIndex >= qint64(snapCovePhysicalIds_.size()))
    {
        return -1;
    }
    return snapCovePhysicalIds_.at(int(logicalIndex));
}

QImage SnapCoveFrameStoreReader::decodeFrame(qint64 logicalIndex, QString* error) const
{
    const qint64 physical = physicalIdAt(logicalIndex);
    if (physical < 0 || physical >= qint64(snapCoveOffsets_.size()))
    {
        if (error)
        {
            *error = QStringLiteral("逻辑帧越界: %1").arg(logicalIndex);
        }
        return {};
    }

    if (!snapCoveFramesFile_.isOpen())
    {
        snapCoveFramesFile_.setFileName(snapCoveFramesPath_);
        if (!snapCoveFramesFile_.open(QIODevice::ReadOnly))
        {
            if (error)
            {
                *error = QStringLiteral("容器打开失败");
            }
            return {};
        }
    }
    QFile& frames = snapCoveFramesFile_;
    if (!frames.seek(snapCoveOffsets_.at(int(physical))))
    {
        if (error)
        {
            *error = QStringLiteral("容器定位失败");
        }
        return {};
    }
    quint32 size = 0;
    if (frames.read(reinterpret_cast<char*>(&size), sizeof(size)) != sizeof(size))
    {
        if (error)
        {
            *error = QStringLiteral("物理帧长度读取失败: %1").arg(physical);
        }
        return {};
    }
    QByteArray png = frames.read(size);
    if (png.size() != int(size))
    {
        if (error)
        {
            *error = QStringLiteral("物理帧数据缺失: %1").arg(physical);
        }
        return {};
    }
    QBuffer buffer(&png);
    buffer.open(QIODevice::ReadOnly);
    QImageReader reader(&buffer);
    QImage frame = reader.read();
    if (frame.isNull() && error)
    {
        *error = QStringLiteral("物理帧解码失败: %1").arg(physical);
    }
    return frame;
}

}
