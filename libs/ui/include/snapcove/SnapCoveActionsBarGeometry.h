// @Author      ：幸运锦鲤
// @Time        : 2026-11-14
// @version     : C++
// @Update time : 2026-12-23
// @Description : 操作栏位置计算

#pragma once

#include <QPoint>
#include <QRect>
#include <QSize>

namespace snapcove
{

enum class SnapCoveActionsBarPlacement
{
    Below,
    Above,
    Right,
    Left
};

struct SnapCoveActionsBarPlacementResult
{
    QRect rect;
    SnapCoveActionsBarPlacement placement = SnapCoveActionsBarPlacement::Below;
    bool flipped = false;
    bool clamped = false;
    bool overlapsLimit = false;
};

SnapCoveActionsBarPlacementResult
snapCovePlaceActionsBar(const QSize& barSize, const QRect& primaryRef, const QRect& available,
                        const QRect& limitRef = QRect(), int gap = 8);

}
