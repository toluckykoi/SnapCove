// @Author      ：幸运锦鲤
// @Time        : 2026-11-17
// @version     : C++
// @Update time : 2026-12-23
// @Description : 长截图帧偏移匹配实现

#include <snapcove/SnapCoveLongShotMatcher.h>


#include <algorithm>
#include <cmath>
#include <limits>
#include <utility>
#include <vector>


#if defined(SNAPCOVE_HAVE_OPENCV)
#include <opencv2/core.hpp>
#include <opencv2/core/utility.hpp>
#include <opencv2/imgproc.hpp>
#endif

namespace snapcove
{

namespace
{

constexpr double snapCoveMaxShiftRatio = 0.85;

constexpr int snapCoveAmbiguousContinuitySlack = 48;

constexpr double snapCoveStillnessRatio = 0.7;
constexpr double snapCoveStillnessEpsilon = 0.0008;
constexpr double snapCoveStillnessAbsolute = 0.002;

constexpr double snapCoveAmbiguousRatio = 1.5;
constexpr double snapCoveAmbiguousFloor = 0.004;

constexpr double snapCoveComparableRatio = 1.15;
constexpr double snapCoveComparableFloor = 0.0015;

constexpr double snapCoveRelativeAdvantage = 0.85;

constexpr int snapCoveRefineRadius = 2;

constexpr int snapCoveSecondScoreGapPx = 16;

constexpr int snapCoveStrongGradient = 6;
constexpr int snapCoveStrongPairColumnStep = 2;
constexpr int snapCoveMiningRowStep = 1;
constexpr size_t snapCoveMaxStrongPairs = 32768;
constexpr size_t snapCoveScanStrongPairs = 2048;
constexpr size_t snapCoveFinalStrongPairs = 8192;
constexpr size_t snapCoveStatsStrongPairs = 1024;

constexpr int snapCoveStatsOffsetStep = 8;

constexpr int snapCoveRefineColumnStep = 8;
constexpr int snapCoveStatsColumnStep = 16;

constexpr int snapCoveProjectionColumnStep = 4;
constexpr int snapCoveProjectionRowStep = 2;
constexpr int snapCoveProjectionCandidateLimit = 24;
constexpr int snapCoveProjectionMinGap = 4;
constexpr double snapCoveProjectionMarginRatio = 0.5;
constexpr double snapCoveProjectionMarginFloor = 4.0;

constexpr int snapCoveFinalistCount = 8;

struct SnapCoveGrayView
{
    const uchar* data = nullptr;
    int step = 0;
    int rows = 0;
    int cols = 0;

    const uchar* line(int row) const
    {
        return data + size_t(row) * size_t(step);
    }
};

struct SnapCoveStrongPair
{
    int row;
    int column;
};

struct SnapCoveScore
{
    double mismatch = 1.0;
    double rowMedian = 1.0;
    bool valid = false;
};

struct SnapCoveScorer
{
    SnapCoveGrayView previous;
    SnapCoveGrayView current;
    SnapCoveGrayView mask;
    std::vector<SnapCoveStrongPair> pairs;
    int diffThreshold = SnapCoveLongShotMatcher::snapCoveSadDiffThreshold;

    SnapCoveScore scoreByPairs(int shift, const std::vector<SnapCoveStrongPair>& list) const
    {
        SnapCoveScore result;
        const int rows = previous.rows;
        quint64 mismatch = 0;
        quint64 compared = 0;
        for (const SnapCoveStrongPair& pair : list)
        {
            const int currentRow = pair.row - shift;
            if (currentRow < 0 || currentRow >= rows)
            {
                continue;
            }
            const int delta = int(previous.line(pair.row)[pair.column]) -
                              int(current.line(currentRow)[pair.column]);
            ++compared;
            if (delta < 0 ? -delta > diffThreshold : delta > diffThreshold)
            {
                ++mismatch;
            }
        }
        if (compared <= 0)
        {
            return result;
        }
        result.mismatch = double(mismatch) / double(compared);
        result.rowMedian = result.mismatch;
        result.valid = true;
        return result;
    }

    SnapCoveScore scoreByPixels(int shift, int columnStep) const
    {
        SnapCoveScore result;
        const int rows = previous.rows;
        const int cols = previous.cols;
        const int magnitude = std::abs(shift);
        const int overlapRows = rows - magnitude;
        if (overlapRows < SnapCoveLongShotMatcher::snapCoveMinOverlapRows)
        {
            return result;
        }
        const int previousStart = shift > 0 ? shift : 0;
        const int currentStart = shift > 0 ? 0 : magnitude;
        const int step = std::max(1, columnStep);

        quint64 mismatch = 0;
        quint64 compared = 0;
        std::vector<int> rowScores;
        rowScores.reserve(size_t(overlapRows));
        for (int row = 0; row < overlapRows; ++row)
        {
            const uchar* p = previous.line(previousStart + row);
            const uchar* c = current.line(currentStart + row);
            const uchar* m = mask.data != nullptr ? mask.line(previousStart + row) : nullptr;
            quint64 rowTotal = 0;
            int rowCount = 0;
            for (int x = 0; x < cols; x += step)
            {
                if (m != nullptr && m[x] == 0)
                {
                    continue;
                }
                const int delta = int(p[x]) - int(c[x]);
                ++compared;
                if (delta < 0 ? -delta > diffThreshold : delta > diffThreshold)
                {
                    ++mismatch;
                }
                rowTotal += quint64(delta < 0 ? -delta : delta);
                ++rowCount;
            }
            rowScores.push_back(rowCount > 0 ? int(rowTotal / quint64(rowCount)) : 255);
        }
        if (compared <= 0 || rowScores.empty())
        {
            return result;
        }
        result.mismatch = double(mismatch) / double(compared);
        const size_t middle = rowScores.size() / 2;
        std::nth_element(rowScores.begin(), rowScores.begin() + std::ptrdiff_t(middle),
                         rowScores.end());
        result.rowMedian = double(rowScores[middle]) / 255.0;
        result.valid = true;
        return result;
    }

    SnapCoveScore score(int shift, int columnStep,
                        const std::vector<SnapCoveStrongPair>* subset = nullptr) const
    {
        if (!pairs.empty())
        {
            return scoreByPairs(shift, subset ? *subset : pairs);
        }
        return scoreByPixels(shift, columnStep);
    }
};

void snapCoveMineStrongPairs(const SnapCoveGrayView& previous,
                             std::vector<SnapCoveStrongPair>& pairs,
                             const SnapCoveGrayView& allowed)
{
    pairs.clear();
    const int rows = previous.rows;
    const int cols = previous.cols;
    if (rows < 2 || cols <= 0)
    {
        return;
    }
    const bool masked = allowed.data != nullptr;
    const int columnStep = snapCoveStrongPairColumnStep;
    const int rowStep = cols > 0 ? std::max(1, snapCoveMiningRowStep) : 1;

    std::vector<SnapCoveStrongPair> raw;
    raw.reserve(size_t(rows / rowStep + 1) * 8);
    for (int row = 0; row + 1 < rows; row += rowStep)
    {
        const uchar* line = previous.line(row);
        const uchar* next = previous.line(row + 1);
        const uchar* maskRow = masked ? allowed.line(row) : nullptr;
        const uchar* maskNext = masked ? allowed.line(row + 1) : nullptr;
        for (int column = 0; column < cols; column += columnStep)
        {
            const int gradient = int(next[column]) - int(line[column]);
            if (gradient <= snapCoveStrongGradient && gradient >= -snapCoveStrongGradient)
            {
                continue;
            }
            if (masked && (maskRow[column] == 0 || maskNext[column] == 0))
            {
                continue;
            }
            raw.push_back({row, column});
        }
    }

    if (raw.empty())
    {
        return;
    }
    if (raw.size() <= snapCoveMaxStrongPairs)
    {
        pairs.swap(raw);
        return;
    }
    const double step = double(raw.size()) / double(snapCoveMaxStrongPairs);
    pairs.reserve(snapCoveMaxStrongPairs);
    double cursor = 0.0;
    for (size_t index = 0; index < snapCoveMaxStrongPairs; ++index)
    {
        const size_t source = std::min(raw.size() - 1, size_t(cursor));
        pairs.push_back(raw[source]);
        cursor += step;
    }
}

struct SnapCoveRowProjection
{
    std::vector<float> value;
    std::vector<quint8> valid;
};

void snapCoveBuildRowProjection(const SnapCoveGrayView& view, const SnapCoveGrayView& mask,
                                int columnStep, SnapCoveRowProjection& projection)
{
    const int rows = std::max(0, view.rows);
    projection.value.assign(size_t(rows), 0.0f);
    projection.valid.assign(size_t(rows), 0);
    const int step = std::max(1, columnStep);
    for (int row = 0; row < view.rows; ++row)
    {
        const uchar* line = view.line(row);
        const uchar* maskLine = mask.data != nullptr ? mask.line(row) : nullptr;
        quint64 sum = 0;
        int count = 0;
        for (int column = 0; column < view.cols; column += step)
        {
            if (maskLine != nullptr && maskLine[column] == 0)
            {
                continue;
            }
            sum += quint64(line[column]);
            ++count;
        }
        if (count > 0)
        {
            projection.value[size_t(row)] = float(double(sum) / double(count));
            projection.valid[size_t(row)] = 1;
        }
    }
}

double snapCoveProjectionSsd(const SnapCoveRowProjection& previousProjection,
                             const SnapCoveRowProjection& currentProjection, int shift, int rowStep)
{
    const int rows = int(previousProjection.value.size());
    if (rows <= 0 || int(currentProjection.value.size()) != rows)
    {
        return -1.0;
    }
    const int magnitude = std::abs(shift);
    const int overlap = rows - magnitude;
    if (overlap < SnapCoveLongShotMatcher::snapCoveMinOverlapRows)
    {
        return -1.0;
    }
    const int previousStart = shift > 0 ? shift : 0;
    const int currentStart = shift > 0 ? 0 : magnitude;
    const int step = std::max(1, rowStep);
    double sum = 0.0;
    int count = 0;
    for (int row = 0; row < overlap; row += step)
    {
        const size_t previousRow = size_t(previousStart + row);
        const size_t currentRow = size_t(currentStart + row);
        if (previousProjection.valid[previousRow] == 0 || currentProjection.valid[currentRow] == 0)
        {
            continue;
        }
        const double delta = double(previousProjection.value[previousRow]) -
                             double(currentProjection.value[currentRow]);
        sum += delta * delta;
        ++count;
    }
    if (count * step < SnapCoveLongShotMatcher::snapCoveMinOverlapRows)
    {
        return -1.0;
    }
    return sum / double(count);
}

void snapCoveProjectionCandidates(const SnapCoveRowProjection& previousProjection,
                                  const SnapCoveRowProjection& currentProjection, int searchUp,
                                  int searchDown, std::vector<int>& candidates)
{
    candidates.clear();
    if (previousProjection.value.empty() ||
        previousProjection.value.size() != currentProjection.value.size())
    {
        return;
    }
    struct Entry
    {
        double ssd = 0.0;
        int shift = 0;
    };
    std::vector<Entry> entries;
    entries.reserve(size_t(searchUp + searchDown + 1));
    for (int shift = -searchUp; shift <= searchDown; ++shift)
    {
        const double ssd =
            snapCoveProjectionSsd(previousProjection, currentProjection, shift,
                                  snapCoveProjectionRowStep);
        if (ssd < 0.0)
        {
            continue;
        }
        entries.push_back({ssd, shift});
    }
    if (entries.empty())
    {
        return;
    }
    std::sort(entries.begin(), entries.end(), [](const Entry& a, const Entry& b)
              {
                  if (a.ssd != b.ssd)
                  {
                      return a.ssd < b.ssd;
                  }
                  const int aMagnitude = std::abs(a.shift);
                  const int bMagnitude = std::abs(b.shift);
                  if (aMagnitude != bMagnitude)
                  {
                      return aMagnitude < bMagnitude;
                  }
                  return a.shift < b.shift;
              });
    const double bestSsd = entries.front().ssd;
    const double limit =
        bestSsd + std::max(bestSsd * snapCoveProjectionMarginRatio, snapCoveProjectionMarginFloor);
    for (const Entry& entry : entries)
    {
        if (int(candidates.size()) >= snapCoveProjectionCandidateLimit)
        {
            break;
        }
        if (entry.ssd > limit)
        {
            break;
        }
        bool tooClose = false;
        for (const int picked : candidates)
        {
            if (std::abs(picked - entry.shift) < snapCoveProjectionMinGap)
            {
                tooClose = true;
                break;
            }
        }
        if (tooClose)
        {
            continue;
        }
        candidates.push_back(entry.shift);
    }

    if (int(candidates.size()) >= snapCoveProjectionCandidateLimit / 2)
    {
        return;
    }
    const int span = std::max(searchUp, searchDown);
    const int gridStep = std::max(snapCoveProjectionMinGap, span / snapCoveProjectionCandidateLimit);
    for (int shift = -searchUp; shift <= searchDown; shift += gridStep)
    {
        candidates.push_back(shift);
    }
    for (int shift = searchDown; shift >= -searchUp; shift -= gridStep)
    {
        candidates.push_back(shift);
    }
}

std::vector<SnapCoveStrongPair> snapCoveStrideSubset(const std::vector<SnapCoveStrongPair>& pairs,
                                                     size_t limit)
{
    if (pairs.empty() || limit == 0)
    {
        return {};
    }
    if (pairs.size() <= limit)
    {
        return pairs;
    }
    std::vector<SnapCoveStrongPair> subset;
    subset.reserve(limit);
    const size_t stride = pairs.size() / limit + 1;
    for (size_t index = 0; index < pairs.size() && subset.size() < limit; index += stride)
    {
        subset.push_back(pairs[index]);
    }
    return subset;
}

QImage snapCoveBuildGrayImage(const QImage& frame, SnapCoveGrayView* view)
{
    if (frame.isNull())
    {
        return {};
    }
    const QImage::Format format = frame.format();
    if (format == QImage::Format_Grayscale8)
    {
        view->data = frame.constBits();
        view->step = frame.bytesPerLine();
        view->rows = frame.height();
        view->cols = frame.width();
        return frame;
    }
#if defined(SNAPCOVE_HAVE_OPENCV)
    QImage source = frame;
    if (format != QImage::Format_ARGB32_Premultiplied && format != QImage::Format_ARGB32 &&
        format != QImage::Format_RGB32)
    {
        source = frame.convertToFormat(QImage::Format_ARGB32_Premultiplied);
        if (source.isNull())
        {
            return {};
        }
    }
    const cv::Mat bgra(source.height(), source.width(), CV_8UC4,
                       const_cast<uchar*>(source.constBits()), size_t(source.bytesPerLine()));
    QImage result(source.width(), source.height(), QImage::Format_Grayscale8);
    if (result.isNull())
    {
        return {};
    }
    cv::Mat gray(result.height(), result.width(), CV_8UC1, result.bits(),
                 size_t(result.bytesPerLine()));
    cv::cvtColor(bgra, gray, cv::COLOR_BGRA2GRAY);
    view->data = result.constBits();
    view->step = result.bytesPerLine();
    view->rows = result.height();
    view->cols = result.width();
    return result;
#else
    QImage result = frame.convertToFormat(QImage::Format_Grayscale8);
    if (result.isNull())
    {
        return {};
    }
    view->data = result.constBits();
    view->step = result.bytesPerLine();
    view->rows = result.height();
    view->cols = result.width();
    return result;
#endif
}

}

SnapCoveLongShotMatcher::SnapCoveLongShotMatcher() = default;
SnapCoveLongShotMatcher::~SnapCoveLongShotMatcher() = default;

void SnapCoveLongShotMatcher::reset()
{
    snapCoveLastShift_ = 0;
    snapCoveCachedGray_ = QImage();
    snapCoveCachedGrayKey_ = 0;
}

SnapCoveOffsetMatch SnapCoveLongShotMatcher::detect(const QImage& previous, const QImage& current,
                                                    int searchDownMax, int searchUpMax,
                                                    int directionHint, const QImage& mask)
{
    SnapCoveOffsetMatch result;

    if (previous.isNull() || current.isNull() || previous.size() != current.size())
    {
        result.detail = QStringLiteral("帧为空或尺寸不一致");
        return result;
    }
    if (!mask.isNull() &&
        (mask.size() != previous.size() || mask.format() != QImage::Format_Grayscale8))
    {
        result.detail = QStringLiteral("比较掩膜尺寸或格式无效");
        return result;
    }

    SnapCoveGrayView previousGray;
    SnapCoveGrayView currentGray;
    QImage previousGrayImage;
    const bool grayCacheHit =
        snapCoveCachedGrayKey_ != 0 && snapCoveCachedGrayKey_ == previous.cacheKey() &&
        !snapCoveCachedGray_.isNull() && snapCoveCachedGray_.size() == previous.size();
    if (grayCacheHit)
    {
        previousGrayImage = snapCoveCachedGray_;
        previousGray.data = previousGrayImage.constBits();
        previousGray.step = previousGrayImage.bytesPerLine();
        previousGray.rows = previousGrayImage.height();
        previousGray.cols = previousGrayImage.width();
    }
    else
    {
        previousGrayImage = snapCoveBuildGrayImage(previous, &previousGray);
    }
    QImage currentGrayImage = snapCoveBuildGrayImage(current, &currentGray);
    if (previousGrayImage.isNull() || currentGrayImage.isNull())
    {
        result.detail = QStringLiteral("灰度转换失败");
        return result;
    }
    snapCoveCachedGray_ = currentGrayImage;
    snapCoveCachedGrayKey_ = current.cacheKey();

    SnapCoveGrayView maskGray;
    if (!mask.isNull())
    {
        maskGray.data = mask.constBits();
        maskGray.step = mask.bytesPerLine();
        maskGray.rows = mask.height();
        maskGray.cols = mask.width();
    }

    const int height = previousGray.rows;
    if (height < snapCoveMinOverlapRows * 2)
    {
        result.detail = QStringLiteral("画面太矮，无法匹配 height=%1").arg(height);
        return result;
    }
    int maxShift =
        std::min(int(double(height) * snapCoveMaxShiftRatio), height - snapCoveMinOverlapRows);
    if (maxShift < 1)
    {
        result.detail = QStringLiteral("画面太矮，位移范围不足");
        return result;
    }

    const int searchDown = std::clamp(searchDownMax, 0, maxShift);
    const int searchUp = std::clamp(searchUpMax, 0, maxShift);
    if (searchDown < 1 && searchUp < 1)
    {
        result.detail = QStringLiteral("搜索窗口为空");
        return result;
    }

    SnapCoveScorer scorer;
    scorer.previous = previousGray;
    scorer.current = currentGray;
    scorer.mask = maskGray;
    snapCoveMineStrongPairs(previousGray, scorer.pairs, maskGray);

    const std::vector<SnapCoveStrongPair> scanPairs =
        snapCoveStrideSubset(scorer.pairs, snapCoveScanStrongPairs);
    const std::vector<SnapCoveStrongPair> statsPairs =
        snapCoveStrideSubset(scorer.pairs, snapCoveStatsStrongPairs);
    const std::vector<SnapCoveStrongPair> finalPairs =
        snapCoveStrideSubset(scorer.pairs, snapCoveFinalStrongPairs);

    SnapCoveRowProjection previousProjection;
    SnapCoveRowProjection currentProjection;
    snapCoveBuildRowProjection(previousGray, maskGray, snapCoveProjectionColumnStep,
                               previousProjection);
    snapCoveBuildRowProjection(currentGray, maskGray, snapCoveProjectionColumnStep,
                               currentProjection);

    std::vector<int> candidateShifts;
    snapCoveProjectionCandidates(previousProjection, currentProjection, searchUp, searchDown,
                                 candidateShifts);
    if (candidateShifts.empty())
    {
        result.detail = QStringLiteral("没有可用的候选位移");
        return result;
    }
    candidateShifts.push_back(0);
    if (snapCoveLastShift_ != 0)
    {
        candidateShifts.push_back(-snapCoveLastShift_);
        candidateShifts.push_back(snapCoveLastShift_);
    }
    std::sort(candidateShifts.begin(), candidateShifts.end());
    candidateShifts.erase(std::unique(candidateShifts.begin(), candidateShifts.end()),
                          candidateShifts.end());

    struct SnapCoveCandidate
    {
        int shift = 0;
        SnapCoveScore stats;
    };

    QVector<SnapCoveCandidate> refined;
    QVector<int> refinedShifts;
    for (const int baseShift : candidateShifts)
    {
        int localShift = baseShift;
        SnapCoveScore localScore;
        for (int shift = baseShift - snapCoveRefineRadius;
             shift <= baseShift + snapCoveRefineRadius; ++shift)
        {
            if (std::abs(shift) > maxShift)
            {
                continue;
            }
            const SnapCoveScore score = scorer.score(shift, snapCoveRefineColumnStep, &scanPairs);
            if (score.valid && score.mismatch < localScore.mismatch)
            {
                localScore = score;
                localShift = shift;
            }
        }
        if (!localScore.valid)
        {
            continue;
        }
        if (!refinedShifts.contains(localShift))
        {
            refinedShifts.append(localShift);
            refined.append({localShift, localScore});
        }
    }
    if (refined.isEmpty())
    {
        result.detail = QStringLiteral("没有可用的候选位移");
        return result;
    }

    {
        const double sparseBest =
            std::accumulate(refined.begin(), refined.end(), 1.0,
                            [](double value, const SnapCoveCandidate& item)
                            { return std::min(value, item.stats.mismatch); });
        const double sparseTieLimit =
            std::max(sparseBest * snapCoveComparableRatio, sparseBest + snapCoveComparableFloor);
        QVector<int> order;
        order.reserve(refined.size());
        for (int index = 0; index < refined.size(); ++index)
        {
            order.append(index);
        }
        std::sort(order.begin(), order.end(), [&](int a, int b)
                  { return refined.at(a).stats.mismatch < refined.at(b).stats.mismatch; });
        QVector<bool> keep(size_t(refined.size()), false);
        const int headCount = std::min(snapCoveFinalistCount, int(order.size()));
        for (int index = 0; index < headCount; ++index)
        {
            keep[size_t(order.at(index))] = true;
        }
        for (int index = 0; index < refined.size(); ++index)
        {
            if (refined.at(index).stats.mismatch <= sparseTieLimit)
            {
                keep[size_t(index)] = true;
            }
        }
        QVector<SnapCoveCandidate> trimmed;
        trimmed.reserve(refined.size());
        for (int index = 0; index < refined.size(); ++index)
        {
            if (keep[size_t(index)])
            {
                trimmed.append(refined.at(index));
            }
        }
        refined = std::move(trimmed);
    }
    for (SnapCoveCandidate& item : refined)
    {
        const SnapCoveScore score = scorer.score(item.shift, 1, &finalPairs);
        if (score.valid)
        {
            item.stats = score;
        }
    }

    std::vector<double> validMismatch;
    std::vector<double> validMedian;
    {
        const int statsCount = searchUp + searchDown + 1;
        validMismatch.reserve(size_t(statsCount / snapCoveStatsOffsetStep + 2));
        validMedian.reserve(size_t(statsCount / snapCoveStatsOffsetStep + 2));
        for (int offset = -searchUp; offset <= searchDown; offset += snapCoveStatsOffsetStep)
        {
            const SnapCoveScore score = scorer.score(offset, snapCoveStatsColumnStep, &statsPairs);
            if (!score.valid)
            {
                continue;
            }
            validMismatch.push_back(score.mismatch);
            validMedian.push_back(score.rowMedian);
        }
    }

    const SnapCoveCandidate* best = &refined.first();
    for (const SnapCoveCandidate& item : refined)
    {
        if (item.stats.mismatch < best->stats.mismatch)
        {
            best = &item;
        }
    }
    const double tieLimit = std::max(best->stats.mismatch * snapCoveComparableRatio,
                                     best->stats.mismatch + snapCoveComparableFloor);
    const SnapCoveCandidate* chosen = best;
    auto prefersByPrior =
        [&](const SnapCoveCandidate& candidate, const SnapCoveCandidate& reference)
    {
        const bool reversalHint = directionHint != 0 && snapCoveLastShift_ != 0 &&
                                  (directionHint > 0) != (snapCoveLastShift_ > 0);
        if (reversalHint)
        {
            const bool candidateMatches =
                candidate.shift != 0 && (candidate.shift > 0) == (directionHint > 0);
            const bool referenceMatches =
                reference.shift != 0 && (reference.shift > 0) == (directionHint > 0);
            if (candidateMatches != referenceMatches)
            {
                return candidateMatches;
            }
            if (candidateMatches)
            {
                const int candidateDistance = std::abs(candidate.shift + snapCoveLastShift_);
                const int referenceDistance = std::abs(reference.shift + snapCoveLastShift_);
                if (candidateDistance != referenceDistance)
                {
                    return candidateDistance < referenceDistance;
                }
            }
        }
        if (snapCoveLastShift_ != 0)
        {
            const int candidateDistance = std::abs(candidate.shift - snapCoveLastShift_);
            const int referenceDistance = std::abs(reference.shift - snapCoveLastShift_);
            if (candidateDistance != referenceDistance)
            {
                return candidateDistance < referenceDistance;
            }
            const bool candidateSameDirection =
                candidate.shift != 0 && (candidate.shift > 0) == (snapCoveLastShift_ > 0);
            const bool referenceSameDirection =
                reference.shift != 0 && (reference.shift > 0) == (snapCoveLastShift_ > 0);
            if (candidateSameDirection != referenceSameDirection)
            {
                return candidateSameDirection;
            }
            return false;
        }
        if (directionHint != 0)
        {
            const bool candidateMatches =
                (candidate.shift > 0) == (directionHint > 0) && candidate.shift != 0;
            const bool referenceMatches =
                (reference.shift > 0) == (directionHint > 0) && reference.shift != 0;
            if (candidateMatches != referenceMatches)
            {
                return candidateMatches;
            }
            if (candidateMatches)
            {
                return std::abs(candidate.shift) < std::abs(reference.shift);
            }
        }
        return false;
    };
    for (const SnapCoveCandidate& item : refined)
    {
        if (item.stats.mismatch > tieLimit || item.shift == chosen->shift)
        {
            continue;
        }
        if (prefersByPrior(item, *chosen))
        {
            chosen = &item;
        }
    }

    result.bestOffset = chosen->shift;
    result.bestScore = chosen->stats.mismatch;
    result.secondScore = std::numeric_limits<double>::max();
    for (const SnapCoveCandidate& item : refined)
    {
        if (std::abs(item.shift - chosen->shift) < snapCoveSecondScoreGapPx)
        {
            continue;
        }
        result.secondScore = std::min(result.secondScore, item.stats.mismatch);
    }

    const bool continuitySupportsShift =
        snapCoveLastShift_ != 0 && (chosen->shift > 0) == (snapCoveLastShift_ > 0);
    SnapCoveScore cachedStillScore;
    if (chosen->shift != 0)
    {
        cachedStillScore = scorer.score(0, 1);
        const bool almostStill =
            cachedStillScore.valid && cachedStillScore.mismatch <= snapCoveStillnessAbsolute;
        const bool notSignificantlyBetter =
            cachedStillScore.valid && !continuitySupportsShift &&
            chosen->stats.mismatch >
                cachedStillScore.mismatch * snapCoveStillnessRatio + snapCoveStillnessEpsilon;
        if (almostStill || notSignificantlyBetter)
        {
            result.bestOffset = 0;
            result.stillScore = cachedStillScore.mismatch;
            result.ok = true;
            result.detail =
                almostStill
                    ? QStringLiteral("画面未滚动（静止得分 %1 低于阈值 %2）")
                          .arg(cachedStillScore.mismatch, 0, 'f', 4)
                          .arg(snapCoveStillnessAbsolute, 0, 'f', 4)
                    : QStringLiteral("画面未见可靠滚动（位移得分 %1 未显著优于静止得分 %2）")
                          .arg(chosen->stats.mismatch, 0, 'f', 4)
                          .arg(cachedStillScore.mismatch, 0, 'f', 4);
            return result;
        }
    }

    if (chosen->shift != 0 && !validMedian.empty())
    {
        const double ambiguousLimit = std::max(chosen->stats.rowMedian * snapCoveAmbiguousRatio,
                                               chosen->stats.rowMedian + snapCoveAmbiguousFloor);
        int ambiguousCount = 0;
        for (const double candidateMedian : validMedian)
        {
            if (candidateMedian <= ambiguousLimit)
            {
                ++ambiguousCount;
            }
        }
        if (double(ambiguousCount) / double(validMedian.size()) > 0.5)
        {
            const bool continuousWithLastShift =
                snapCoveLastShift_ != 0 && (chosen->shift > 0) == (snapCoveLastShift_ > 0) &&
                std::abs(chosen->shift - snapCoveLastShift_) <=
                    std::max(snapCoveAmbiguousContinuitySlack, std::abs(snapCoveLastShift_) / 2);
            const bool continuousWithReversalHint =
                snapCoveLastShift_ != 0 && directionHint != 0 &&
                (directionHint > 0) != (snapCoveLastShift_ > 0) && chosen->shift != 0 &&
                (chosen->shift > 0) == (directionHint > 0) &&
                std::abs(std::abs(chosen->shift) - std::abs(snapCoveLastShift_)) <=
                    std::max(snapCoveAmbiguousContinuitySlack, std::abs(snapCoveLastShift_) / 2);
            const bool continuousWithHintOnly = snapCoveLastShift_ == 0 && directionHint != 0 &&
                                                chosen->shift != 0 &&
                                                (chosen->shift > 0) == (directionHint > 0);
            if (!continuousWithLastShift && !continuousWithReversalHint && !continuousWithHintOnly)
            {
                result.ambiguous = true;
                result.detail = QStringLiteral("画面无特征，位移不可判定（%1/%2 个候选同样好）")
                                    .arg(ambiguousCount)
                                    .arg(validMedian.size());
                return result;
            }
        }
    }

    if (chosen->stats.mismatch > snapCoveFailThreshold)
    {
        result.detail = QStringLiteral("匹配失败 score=%1（滚动过快或已到底）")
                            .arg(chosen->stats.mismatch, 0, 'f', 4);
        return result;
    }

    double medianScore = 0.0;
    if (!validMismatch.empty())
    {
        std::vector<double> sorted = validMismatch;
        const size_t middle = sorted.size() / 2;
        std::nth_element(sorted.begin(), sorted.begin() + std::ptrdiff_t(middle), sorted.end());
        medianScore = sorted[middle];
    }
    if (chosen->shift != 0 && medianScore > 0.0 &&
        chosen->stats.mismatch > medianScore * snapCoveRelativeAdvantage)
    {
        result.detail = QStringLiteral("匹配不够显著 best=%1 median=%2")
                            .arg(chosen->stats.mismatch, 0, 'f', 4)
                            .arg(medianScore, 0, 'f', 4);
        return result;
    }

    result.ok = true;
    if (chosen->shift != 0)
    {
        snapCoveLastShift_ = chosen->shift;
        if (!cachedStillScore.valid)
        {
            cachedStillScore = scorer.score(0, 1);
        }
        result.stillScore = cachedStillScore.valid ? cachedStillScore.mismatch : 1.0;
    }
    else
    {
        result.stillScore = chosen->stats.mismatch;
    }
    result.detail = chosen->shift == 0 ? QStringLiteral("画面未滚动")
                                       : QStringLiteral("位移 %1（得分 %2）")
                                             .arg(chosen->shift)
                                             .arg(chosen->stats.mismatch, 0, 'f', 4);
    return result;
}

}
