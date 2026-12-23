// @Author      ：幸运锦鲤
// @Time        : 2026-11-14
// @version     : C++
// @Update time : 2026-12-23
// @Description : 操作栏位置计算实现

#include <snapcove/SnapCoveActionsBarGeometry.h>

#include <QVector>

#include <algorithm>
#include <limits>

namespace snapcove
{

namespace
{

QRect snapCoveClampInto(const QRect& rect, const QRect& available)
{
    if (available.isEmpty())
    {
        return rect;
    }
    int x = rect.x();
    int y = rect.y();
    if (rect.width() <= available.width())
    {
        x = std::clamp(x, available.left(), available.left() + available.width() - rect.width());
    }
    else
    {
        x = available.left();
    }
    if (rect.height() <= available.height())
    {
        y = std::clamp(y, available.top(), available.top() + available.height() - rect.height());
    }
    else
    {
        y = available.top();
    }
    return QRect(QPoint(x, y), rect.size());
}

qint64 snapCoveOverlapArea(const QRect& rect, const QRect& other)
{
    if (other.isEmpty() || !rect.intersects(other))
    {
        return 0;
    }
    const QRect overlap = rect.intersected(other);
    return qint64(overlap.width()) * qint64(overlap.height());
}

struct Candidate
{
    QRect rect;
    SnapCoveActionsBarPlacement placement = SnapCoveActionsBarPlacement::Below;
    bool clamped = false;
    bool clampedVertically = false;
};

}

SnapCoveActionsBarPlacementResult snapCovePlaceActionsBar(const QSize& barSize,
                                                          const QRect& primaryRef,
                                                          const QRect& available,
                                                          const QRect& limitRef, int gap)
{
    SnapCoveActionsBarPlacementResult result;
    if (barSize.isEmpty())
    {
        result.rect = QRect();
        return result;
    }

    const QRect primary = primaryRef.isEmpty() ? available : primaryRef;
    const QRect screen = available.isEmpty() ? primary : available;

    const int barWidth = barSize.width();
    const int barHeight = barSize.height();
    const int centerX = primary.center().x() - barWidth / 2;

    QVector<Candidate> candidates;
    candidates.reserve(4);
    const auto append = [&](const QPoint& topLeft, SnapCoveActionsBarPlacement placement)
    {
        const QRect desired(topLeft, barSize);
        const QRect clamped = snapCoveClampInto(desired, screen);
        candidates.append({clamped, placement, clamped != desired,
                           clamped.top() != desired.top() || clamped.height() != desired.height()});
    };

    append(QPoint(centerX, primary.bottom() + 1 + gap), SnapCoveActionsBarPlacement::Below);
    append(QPoint(centerX, primary.top() - barHeight - gap), SnapCoveActionsBarPlacement::Above);
    append(QPoint(primary.right() + 1 + gap, primary.center().y() - barHeight / 2),
           SnapCoveActionsBarPlacement::Right);
    append(QPoint(primary.left() - barWidth - gap, primary.center().y() - barHeight / 2),
           SnapCoveActionsBarPlacement::Left);

    int bestIndex = 0;
    int bestRank = std::numeric_limits<int>::max();
    qint64 bestOverlap = std::numeric_limits<qint64>::max();
    for (int index = 0; index < candidates.size(); ++index)
    {
        const Candidate& candidate = candidates.at(index);
        const qint64 overlap = snapCoveOverlapArea(candidate.rect, limitRef);
        const int rank = overlap == 0 ? (candidate.clampedVertically ? 1 : 0) : 2;
        if (rank < bestRank || (rank == bestRank && overlap < bestOverlap))
        {
            bestRank = rank;
            bestOverlap = overlap;
            bestIndex = index;
        }
    }

    const Candidate& best = candidates.at(bestIndex);
    result.rect = best.rect;
    result.placement = best.placement;
    result.flipped = best.placement != SnapCoveActionsBarPlacement::Below;
    result.clamped = best.clamped;
    result.overlapsLimit = bestOverlap > 0;
    return result;
}

}
