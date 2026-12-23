// @Author      ：幸运锦鲤
// @Time        : 2026-11-16
// @version     : C++
// @Update time : 2026-12-23
// @Description : 长截图拼接实现

#include <snapcove/SnapCoveLongShotStitcher.h>

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <utility>

namespace snapcove
{

namespace
{

QImage snapCoveToArgb32(const QImage& image)
{
    if (image.isNull())
    {
        return {};
    }
    if (image.format() == QImage::Format_ARGB32_Premultiplied)
    {
        return image;
    }
    return image.convertToFormat(QImage::Format_ARGB32_Premultiplied);
}

int snapCovePopCount(quint64 value)
{
    int count = 0;
    while (value != 0)
    {
        value &= value - 1;
        ++count;
    }
    return count;
}

QImage snapCoveSampleGray(const QImage& image, int maximumWidth)
{
    if (image.isNull())
    {
        return {};
    }
    const QImage reduced = maximumWidth > 0 && image.width() > maximumWidth
                               ? image.scaledToWidth(maximumWidth, Qt::FastTransformation)
                               : image;
    if (reduced.isNull())
    {
        return {};
    }
    return reduced.convertToFormat(QImage::Format_Grayscale8);
}

quint64 snapCoveAverageHash(const QImage& gray)
{
    if (gray.isNull() || gray.width() <= 0 || gray.height() <= 0)
    {
        return 0;
    }
    const QImage sample = gray.scaled(8, 8, Qt::IgnoreAspectRatio, Qt::FastTransformation)
                              .convertToFormat(QImage::Format_Grayscale8);
    if (sample.isNull())
    {
        return 0;
    }
    quint64 sum = 0;
    for (int y = 0; y < sample.height(); ++y)
    {
        const uchar* line = sample.constScanLine(y);
        for (int x = 0; x < sample.width(); ++x)
        {
            sum += line[x];
        }
    }
    const int average = int(sum / quint64(sample.width() * sample.height()));
    quint64 hash = 0;
    int bit = 0;
    for (int y = 0; y < sample.height(); ++y)
    {
        const uchar* line = sample.constScanLine(y);
        for (int x = 0; x < sample.width(); ++x)
        {
            if (int(line[x]) >= average)
            {
                hash |= quint64(1) << bit;
            }
            ++bit;
        }
    }
    return hash;
}

quint64 snapCoveDifferenceHash(const QImage& gray)
{
    if (gray.isNull() || gray.width() <= 1 || gray.height() <= 0)
    {
        return 0;
    }
    const QImage sample = gray.scaled(9, 8, Qt::IgnoreAspectRatio, Qt::FastTransformation)
                              .convertToFormat(QImage::Format_Grayscale8);
    if (sample.isNull())
    {
        return 0;
    }
    quint64 hash = 0;
    int bit = 0;
    for (int y = 0; y < 8; ++y)
    {
        const uchar* line = sample.constScanLine(y);
        for (int x = 0; x < 8; ++x)
        {
            if (line[x] > line[x + 1])
            {
                hash |= quint64(1) << bit;
            }
            ++bit;
        }
    }
    return hash;
}

struct SnapCoveFrameDelta
{
    bool exact = false;
    double changedRatio = 1.0;
    int averageHashDistance = 64;
    int differenceHashDistance = 64;
};

SnapCoveFrameDelta snapCoveCompareFrames(const QImage& previous, const QImage& current)
{
    SnapCoveFrameDelta delta;
    if (previous.isNull() || current.isNull() || previous.size() != current.size())
    {
        return delta;
    }

    const QImage previousArgb = snapCoveToArgb32(previous);
    const QImage currentArgb = snapCoveToArgb32(current);
    if (previousArgb.isNull() || currentArgb.isNull() || previousArgb.size() != currentArgb.size())
    {
        return delta;
    }

    bool exact = true;
    const int exactBytes = previousArgb.width() * 4;
    for (int y = 0; y < previousArgb.height() && exact; ++y)
    {
        if (std::memcmp(previousArgb.constScanLine(y), currentArgb.constScanLine(y),
                        size_t(exactBytes)) != 0)
        {
            exact = false;
        }
    }
    if (exact)
    {
        delta.exact = true;
        delta.changedRatio = 0.0;
        delta.averageHashDistance = 0;
        delta.differenceHashDistance = 0;
        return delta;
    }

    const QImage previousGray = snapCoveSampleGray(previous, 256);
    const QImage currentGray = snapCoveSampleGray(current, 256);
    if (previousGray.isNull() || currentGray.isNull() || previousGray.size() != currentGray.size())
    {
        return delta;
    }

    qint64 changed = 0;
    qint64 compared = 0;
    for (int y = 0; y < previousGray.height(); ++y)
    {
        const uchar* a = previousGray.constScanLine(y);
        const uchar* b = currentGray.constScanLine(y);
        for (int x = 0; x < previousGray.width(); ++x)
        {
            ++compared;
            if (std::abs(int(a[x]) - int(b[x])) > 12)
            {
                ++changed;
            }
        }
    }
    if (compared > 0)
    {
        delta.changedRatio = double(changed) / double(compared);
    }
    delta.averageHashDistance =
        snapCovePopCount(snapCoveAverageHash(previousGray) ^ snapCoveAverageHash(currentGray));
    delta.differenceHashDistance = snapCovePopCount(snapCoveDifferenceHash(previousGray) ^
                                                    snapCoveDifferenceHash(currentGray));
    return delta;
}

}

void SnapCoveLongShotStitcher::reset(int maxHeight)
{
    snapCoveChunks_.clear();
    snapCoveLastFrame_ = QImage();
    snapCoveSize_ = QSize();
    snapCoveTotalHeight_ = 0;
    snapCoveViewTop_ = 0;
    snapCoveFrameCount_ = 0;
    snapCoveMatcher_.reset();
    snapCoveMaxHeight_ = std::clamp(maxHeight, 1000, snapCoveHardMaxHeight);
}

void SnapCoveLongShotStitcher::setHorizontal(bool horizontal)
{
    snapCoveHorizontal_ = horizontal;
}

bool SnapCoveLongShotStitcher::isHorizontal() const
{
    return snapCoveHorizontal_;
}

void SnapCoveLongShotStitcher::setAutoCrop(bool enabled)
{
    snapCoveAutoCrop_ = enabled;
}

bool SnapCoveLongShotStitcher::autoCrop() const
{
    return snapCoveAutoCrop_;
}

bool SnapCoveLongShotStitcher::isEmpty() const
{
    return snapCoveTotalHeight_ <= 0 || snapCoveChunks_.isEmpty();
}

QSize SnapCoveLongShotStitcher::size() const
{
    return QSize(snapCoveSize_.width(), snapCoveTotalHeight_);
}

int SnapCoveLongShotStitcher::width() const
{
    return snapCoveSize_.width();
}

int SnapCoveLongShotStitcher::height() const
{
    return snapCoveTotalHeight_;
}

int SnapCoveLongShotStitcher::frameCount() const
{
    return snapCoveFrameCount_;
}

int SnapCoveLongShotStitcher::maxHeight() const
{
    return snapCoveMaxHeight_;
}

bool SnapCoveLongShotStitcher::trimHeadRows(int rows)
{
    if (rows <= 0 || snapCoveTotalHeight_ <= 0)
    {
        return false;
    }

    if (rows > snapCoveViewTop_ || rows >= snapCoveTotalHeight_)
    {
        return false;
    }
    snapCoveRemoveHeadRows(rows);
    snapCoveViewTop_ -= rows;
    if (snapCoveViewTop_ < 0)
    {
        snapCoveViewTop_ = 0;
    }
    return true;
}

QImage SnapCoveLongShotStitcher::snapCoveOrientFrame(const QImage& frame) const
{
    const QImage argb = snapCoveToArgb32(frame);
    if (argb.isNull() || !snapCoveHorizontal_)
    {
        return argb;
    }
    return argb.transformed(QTransform().rotate(90));
}

bool SnapCoveLongShotStitcher::setFirstFrame(const QImage& frame, QString* error)
{
    if (frame.isNull() || frame.width() <= 0 || frame.height() <= 0)
    {
        if (error)
        {
            *error = QStringLiteral("首帧为空");
        }
        return false;
    }

    reset(snapCoveMaxHeight_);
    const QImage normalized = snapCoveOrientFrame(frame);
    if (normalized.isNull())
    {
        if (error)
        {
            *error = QStringLiteral("首帧格式无法转换");
        }
        return false;
    }

    snapCoveSize_ = QSize(normalized.width(), 0);
    snapCoveLastFrame_ = normalized;
    snapCoveViewTop_ = 0;

    const int rows = std::min(normalized.height(), snapCoveMaxHeight_);
    snapCoveAppendRows(normalized, 0, rows);
    snapCoveFrameCount_ = 1;
    return snapCoveTotalHeight_ > 0;
}

SnapCoveLongShotAppendResult
SnapCoveLongShotStitcher::appendFrame(const QImage& frame, int directionHint, int searchDownMax,
                                      int searchUpMax, const QImage& mask)
{
    SnapCoveLongShotAppendResult result;
    result.totalHeight = snapCoveTotalHeight_;

    if (frame.isNull() || snapCoveLastFrame_.isNull())
    {
        result.status = SnapCoveLongShotAppendResult::Status::MatchFailed;
        result.detail = QStringLiteral("帧为空或尚未初始化首帧");
        return result;
    }
    const QImage normalized = snapCoveOrientFrame(frame);
    if (normalized.isNull() || normalized.size() != snapCoveLastFrame_.size())
    {
        result.status = SnapCoveLongShotAppendResult::Status::MatchFailed;
        result.detail = QStringLiteral("帧尺寸变化 %1x%2 -> %3x%4")
                            .arg(snapCoveLastFrame_.width())
                            .arg(snapCoveLastFrame_.height())
                            .arg(frame.width())
                            .arg(frame.height());
        return result;
    }

    const SnapCoveFrameDelta delta = snapCoveCompareFrames(snapCoveLastFrame_, normalized);
    if (delta.exact || (delta.changedRatio <= 0.005 &&
                        (delta.averageHashDistance <= 2 || delta.differenceHashDistance <= 2)))
    {
        result.status = SnapCoveLongShotAppendResult::Status::NoChange;
        result.duplicate = true;
        result.detail = QStringLiteral("帧内容与上一帧几乎相同（像素变化 %1%），判定页面未滚动")
                            .arg(delta.changedRatio * 100.0, 0, 'f', 2);
        snapCoveLastFrame_ = normalized;
        ++snapCoveFrameCount_;
        return result;
    }

    const SnapCoveOffsetMatch match = snapCoveMatcher_.detect(
        snapCoveLastFrame_, normalized, searchDownMax, searchUpMax, directionHint, mask);

    result.displacement = match.bestOffset;
    result.score = match.bestScore;
    result.secondScore = match.secondScore;

    if (!match.ok)
    {
        result.status = SnapCoveLongShotAppendResult::Status::MatchFailed;
        result.detail = match.detail;
        return result;
    }
    if (match.bestOffset == 0)
    {
        result.status = SnapCoveLongShotAppendResult::Status::NoChange;
        result.detail = match.detail;
        snapCoveLastFrame_ = normalized;
        return result;
    }

    const int shift = match.bestOffset;
    int newViewTop = snapCoveViewTop_ + shift;
    const int available = snapCoveMaxHeight_ - snapCoveTotalHeight_;

    if (newViewTop < 0)
    {
        const int wanted = -newViewTop;
        const int rows = std::min(wanted, std::max(0, available));
        if (rows > 0)
        {
            snapCovePrependRows(normalized, 0, rows);
            result.addedHeight = rows;
        }
        snapCoveViewTop_ = newViewTop + rows;
        result.status = rows < wanted ? SnapCoveLongShotAppendResult::Status::LimitReached
                                      : SnapCoveLongShotAppendResult::Status::Appended;
        if (rows > 0)
        {
            snapCoveLastGrowDirection_ = -1;
        }
        if (result.status == SnapCoveLongShotAppendResult::Status::LimitReached && rows < wanted)
        {
            newViewTop = snapCoveViewTop_;
        }
    }
    else if (newViewTop + normalized.height() > snapCoveTotalHeight_)
    {
        const int extra = newViewTop + normalized.height() - snapCoveTotalHeight_;
        const int rows = std::min(extra, std::max(0, available));
        if (rows > 0)
        {
            snapCoveAppendRows(normalized, normalized.height() - extra, rows);
            result.addedHeight = rows;
        }
        snapCoveViewTop_ = newViewTop;
        result.status = rows < extra ? SnapCoveLongShotAppendResult::Status::LimitReached
                                     : SnapCoveLongShotAppendResult::Status::Appended;
        if (rows > 0)
        {
            snapCoveLastGrowDirection_ = 1;
        }
        if (result.status == SnapCoveLongShotAppendResult::Status::LimitReached && rows < extra)
        {
            newViewTop = snapCoveViewTop_;
        }
    }
    else
    {
        snapCoveViewTop_ = newViewTop;
        result.status = SnapCoveLongShotAppendResult::Status::NoNewContent;
        result.detail = QStringLiteral("画面在已拼接范围内");

        if (snapCoveAutoCrop_ && shift < 0 && snapCoveLastGrowDirection_ > 0)
        {
            const int surplus = snapCoveTotalHeight_ - (snapCoveViewTop_ + normalized.height());
            if (surplus > 0)
            {
                snapCoveRemoveTailRows(surplus);
                result.detail = QStringLiteral("回滚：已裁掉尾部多余 %1 行").arg(surplus);
            }
            snapCoveLastGrowDirection_ = 0;
        }
        else if (snapCoveAutoCrop_ && shift > 0 && snapCoveLastGrowDirection_ < 0)
        {
            const int surplus = snapCoveViewTop_;
            if (surplus > 0)
            {
                snapCoveRemoveHeadRows(surplus);
                snapCoveViewTop_ -= surplus;
                result.detail = QStringLiteral("回滚：已裁掉头部多余 %1 行").arg(surplus);
            }
            snapCoveLastGrowDirection_ = 0;
        }
    }

    result.totalHeight = snapCoveTotalHeight_;
    snapCoveLastFrame_ = normalized;
    ++snapCoveFrameCount_;
    return result;
}

void SnapCoveLongShotStitcher::snapCoveAppendRows(const QImage& frame, int fromRow, int rowCount)
{
    if (rowCount <= 0 || fromRow < 0 || snapCoveSize_.width() <= 0)
    {
        return;
    }
    const int width = snapCoveSize_.width();
    const int bytes = width * 4;
    const int sourceStride = frame.bytesPerLine();
    int remaining = std::min(rowCount, frame.height() - fromRow);
    int sourceRow = fromRow;

    while (remaining > 0)
    {
        Chunk* tail = snapCoveChunks_.isEmpty() ? nullptr : &snapCoveChunks_.last();
        if (!tail || tail->validTo >= snapCoveMaxChunkRows)
        {
            Chunk chunk;
            chunk.image = QImage(width, snapCoveMaxChunkRows, QImage::Format_ARGB32_Premultiplied);
            chunk.validFrom = 0;
            chunk.validTo = 0;
            snapCoveChunks_.append(std::move(chunk));
            tail = &snapCoveChunks_.last();
        }

        const int capacity = snapCoveMaxChunkRows - tail->validTo;
        const int rows = std::min(remaining, capacity);
        if (sourceStride == bytes && tail->image.bytesPerLine() == bytes)
        {
            std::memcpy(tail->image.scanLine(tail->validTo), frame.constScanLine(sourceRow),
                        size_t(bytes) * size_t(rows));
        }
        else
        {
            for (int row = 0; row < rows; ++row)
            {
                std::memcpy(tail->image.scanLine(tail->validTo + row),
                            frame.constScanLine(sourceRow + row), size_t(bytes));
            }
        }
        tail->validTo += rows;
        sourceRow += rows;
        remaining -= rows;
        snapCoveTotalHeight_ += rows;
    }
}

void SnapCoveLongShotStitcher::snapCovePrependRows(const QImage& frame, int fromRow, int rowCount)
{
    if (rowCount <= 0 || fromRow < 0 || snapCoveSize_.width() <= 0)
    {
        return;
    }
    const int width = snapCoveSize_.width();
    const int bytes = width * 4;
    const int sourceStride = frame.bytesPerLine();
    int remaining = std::min(rowCount, frame.height() - fromRow);
    int sourceRow = fromRow;

    while (remaining > 0)
    {
        Chunk* head = snapCoveChunks_.isEmpty() ? nullptr : &snapCoveChunks_.first();
        if (!head || head->validFrom <= 0)
        {
            Chunk chunk;
            chunk.image = QImage(width, snapCoveMaxChunkRows, QImage::Format_ARGB32_Premultiplied);
            chunk.validFrom = snapCoveMaxChunkRows;
            chunk.validTo = snapCoveMaxChunkRows;
            snapCoveChunks_.prepend(std::move(chunk));
            head = &snapCoveChunks_.first();
        }

        const int capacity = head->validFrom;
        const int rows = std::min(remaining, capacity);
        if (rows < remaining)
        {
            const int tailSource = sourceRow + (remaining - rows);
            const int targetRow = head->validFrom - rows;
            if (sourceStride == bytes && head->image.bytesPerLine() == bytes)
            {
                std::memcpy(head->image.scanLine(targetRow), frame.constScanLine(tailSource),
                            size_t(bytes) * size_t(rows));
            }
            else
            {
                for (int row = 0; row < rows; ++row)
                {
                    std::memcpy(head->image.scanLine(targetRow + row),
                                frame.constScanLine(tailSource + row), size_t(bytes));
                }
            }
            head->validFrom -= rows;
            remaining -= rows;
            snapCoveTotalHeight_ += rows;
            continue;
        }
        const int targetRow = head->validFrom - rows;
        if (sourceStride == bytes && head->image.bytesPerLine() == bytes)
        {
            std::memcpy(head->image.scanLine(targetRow), frame.constScanLine(sourceRow),
                        size_t(bytes) * size_t(rows));
        }
        else
        {
            for (int row = 0; row < rows; ++row)
            {
                std::memcpy(head->image.scanLine(targetRow + row),
                            frame.constScanLine(sourceRow + row), size_t(bytes));
            }
        }
        head->validFrom -= rows;
        sourceRow += rows;
        remaining -= rows;
        snapCoveTotalHeight_ += rows;
    }
}

void SnapCoveLongShotStitcher::snapCoveRemoveTailRows(int rows)
{
    if (rows <= 0)
    {
        return;
    }
    int remaining = std::min(rows, snapCoveTotalHeight_);
    while (remaining > 0 && !snapCoveChunks_.isEmpty())
    {
        Chunk& tail = snapCoveChunks_.last();
        const int used = tail.usedRows();
        if (used <= 0)
        {
            snapCoveChunks_.removeLast();
            continue;
        }
        const int cut = std::min(remaining, used);
        tail.validTo -= cut;
        snapCoveTotalHeight_ -= cut;
        remaining -= cut;
        if (tail.validTo <= tail.validFrom)
        {
            snapCoveChunks_.removeLast();
        }
    }
    if (snapCoveTotalHeight_ <= 0)
    {
        snapCoveTotalHeight_ = 0;
        snapCoveChunks_.clear();
    }
}

void SnapCoveLongShotStitcher::snapCoveRemoveHeadRows(int rows)
{
    if (rows <= 0)
    {
        return;
    }
    int remaining = std::min(rows, snapCoveTotalHeight_);
    while (remaining > 0 && !snapCoveChunks_.isEmpty())
    {
        Chunk& head = snapCoveChunks_.first();
        const int used = head.usedRows();
        if (used <= 0)
        {
            snapCoveChunks_.removeFirst();
            continue;
        }
        const int cut = std::min(remaining, used);
        head.validFrom += cut;
        snapCoveTotalHeight_ -= cut;
        remaining -= cut;
        if (head.validFrom >= head.validTo)
        {
            snapCoveChunks_.removeFirst();
        }
    }
    if (snapCoveTotalHeight_ <= 0)
    {
        snapCoveTotalHeight_ = 0;
        snapCoveChunks_.clear();
    }
}

int SnapCoveLongShotStitcher::tileCount() const
{
    return snapCoveChunks_.size();
}

QImage SnapCoveLongShotStitcher::tileImage(int index) const
{
    if (index < 0 || index >= snapCoveChunks_.size())
    {
        return {};
    }
    return snapCoveChunks_.at(index).image;
}

int SnapCoveLongShotStitcher::tileValidFrom(int index) const
{
    if (index < 0 || index >= snapCoveChunks_.size())
    {
        return 0;
    }
    return snapCoveChunks_.at(index).validFrom;
}

int SnapCoveLongShotStitcher::tileValidTo(int index) const
{
    if (index < 0 || index >= snapCoveChunks_.size())
    {
        return 0;
    }
    return snapCoveChunks_.at(index).validTo;
}

QImage SnapCoveLongShotStitcher::image(QString* error) const
{
    if (isEmpty())
    {
        if (error)
        {
            *error = QStringLiteral("拼接结果为空");
        }
        return {};
    }

    constexpr qint64 snapCoveMaxBytes = qint64(1200) * 1024 * 1024;
    const qint64 requiredBytes = qint64(snapCoveSize_.width()) * qint64(snapCoveTotalHeight_) * 4;
    if (requiredBytes > snapCoveMaxBytes)
    {
        if (error)
        {
            *error = QStringLiteral("长图过大（%1×%2 需要约 %3 MB），"
                                    "请缩小选区宽度或降低最大高度")
                         .arg(snapCoveSize_.width())
                         .arg(snapCoveTotalHeight_)
                         .arg(requiredBytes / (1024 * 1024));
        }
        return {};
    }

    QImage result(snapCoveSize_.width(), snapCoveTotalHeight_, QImage::Format_ARGB32_Premultiplied);
    if (result.isNull())
    {
        if (error)
        {
            *error = QStringLiteral("无法分配长图 %1x%2（内存不足）")
                         .arg(snapCoveSize_.width())
                         .arg(snapCoveTotalHeight_);
        }
        return {};
    }
    const int bytes = snapCoveSize_.width() * 4;
    int destinationRow = 0;
    for (const Chunk& chunk : snapCoveChunks_)
    {
        const int rows = chunk.usedRows();
        if (rows <= 0)
        {
            continue;
        }
        if (result.bytesPerLine() == bytes && chunk.image.bytesPerLine() == bytes)
        {
            std::memcpy(result.scanLine(destinationRow), chunk.image.constScanLine(chunk.validFrom),
                        size_t(bytes) * size_t(rows));
        }
        else
        {
            for (int row = 0; row < rows; ++row)
            {
                std::memcpy(result.scanLine(destinationRow + row),
                            chunk.image.constScanLine(chunk.validFrom + row), size_t(bytes));
            }
        }
        destinationRow += rows;
    }
    if (snapCoveHorizontal_)
    {
        const QImage rotated = result.transformed(QTransform().rotate(-90));
        return rotated.isNull() ? result : rotated;
    }
    return result;
}

QImage SnapCoveLongShotStitcher::previewImage(const QSize& maximum) const
{
    if (isEmpty() || maximum.isEmpty() || maximum.width() <= 0 || maximum.height() <= 0)
    {
        return {};
    }
    const int sourceWidth = snapCoveSize_.width();
    const int sourceHeight = snapCoveTotalHeight_;
    if (sourceWidth <= 0 || sourceHeight <= 0)
    {
        return {};
    }

    const double sampleScale = std::min({1.0, double(maximum.width() * 4) / double(sourceWidth),
                                         double(maximum.height() * 4) / double(sourceHeight)});
    const int sampleWidth =
        std::max(1, std::min(maximum.width() * 4, int(std::lround(sourceWidth * sampleScale))));
    const int sampleHeight =
        std::max(1, std::min(maximum.height() * 4, int(std::lround(sourceHeight * sampleScale))));
    QImage sampled(sampleWidth, sampleHeight, QImage::Format_ARGB32_Premultiplied);
    if (sampled.isNull())
    {
        return {};
    }

    QVector<int> sourceColumns(sampleWidth);
    for (int x = 0; x < sampleWidth; ++x)
    {
        sourceColumns[x] = std::min(sourceWidth - 1, int((qint64(x) * sourceWidth) / sampleWidth));
    }
    const bool wholeRows = sampleWidth == sourceWidth;
    const int rowBytes = sampleWidth * 4;

    int chunkSourceStart = 0;
    int destinationRow = 0;
    for (const Chunk& chunk : snapCoveChunks_)
    {
        const int used = chunk.usedRows();
        if (used <= 0)
        {
            continue;
        }
        const int chunkSourceEnd = chunkSourceStart + used;

        const int firstDestinationRow =
            int((qint64(chunkSourceStart) * sampleHeight + sourceHeight - 1) / sourceHeight);
        for (int y = std::max(destinationRow, firstDestinationRow); y < sampleHeight; ++y)
        {
            const int mappedRow = int((qint64(y) * sourceHeight) / sampleHeight);
            if (mappedRow >= chunkSourceEnd)
            {
                break;
            }
            const int chunkRow = std::clamp(chunk.validFrom + (mappedRow - chunkSourceStart),
                                            chunk.validFrom, chunk.validTo - 1);
            const uchar* sourceRowData = chunk.image.constScanLine(chunkRow);
            uchar* destinationRowData = sampled.scanLine(y);
            if (wholeRows && sampled.bytesPerLine() == rowBytes &&
                chunk.image.bytesPerLine() == rowBytes)
            {
                std::memcpy(destinationRowData, sourceRowData, size_t(rowBytes));
            }
            else
            {
                const QRgb* source = reinterpret_cast<const QRgb*>(sourceRowData);
                QRgb* destination = reinterpret_cast<QRgb*>(destinationRowData);
                for (int x = 0; x < sampleWidth; ++x)
                {
                    destination[x] = source[sourceColumns[x]];
                }
            }
            destinationRow = y + 1;
        }
        chunkSourceStart = chunkSourceEnd;
        if (destinationRow >= sampleHeight)
        {
            break;
        }
    }
    if (destinationRow <= 0)
    {
        return {};
    }
    QImage cropped =
        destinationRow == sampleHeight ? sampled : sampled.copy(0, 0, sampleWidth, destinationRow);
    if (snapCoveHorizontal_)
    {
        cropped = cropped.transformed(QTransform().rotate(-90));
    }
    return cropped.scaled(maximum, Qt::KeepAspectRatio, Qt::SmoothTransformation);
}

}
