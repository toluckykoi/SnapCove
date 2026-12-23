// @Author      ：幸运锦鲤
// @Time        : 2026-11-30
// @version     : C++
// @Update time : 2026-12-23
// @Description : 导航光标管理实现

#include <snapcove/SnapCoveNavigationCursor.h>

#include <algorithm>

namespace snapcove
{

void SnapCoveNavigationCursor::setCount(int count)
{
    snapCoveCount_ = std::max(0, count);
    snapCoveIndex_ = std::clamp(snapCoveIndex_, -snapCoveCount_, 0);
}

int SnapCoveNavigationCursor::count() const
{
    return snapCoveCount_;
}

int SnapCoveNavigationCursor::index() const
{
    return snapCoveIndex_;
}

void SnapCoveNavigationCursor::setIndex(int index)
{
    snapCoveIndex_ = std::clamp(index, -snapCoveCount_, 0);
}

void SnapCoveNavigationCursor::reset()
{
    snapCoveIndex_ = 0;
}

bool SnapCoveNavigationCursor::isCurrent() const
{
    return snapCoveIndex_ == 0;
}

bool SnapCoveNavigationCursor::step(int delta, int* newIndex)
{
    if (delta == 0 || snapCoveCount_ <= 0)
    {
        if (newIndex)
        {
            *newIndex = snapCoveIndex_;
        }
        return false;
    }

    int next = snapCoveIndex_ + delta;
    if (next >= 0)
    {
        next = 0;
    }
    else if (next < -snapCoveCount_)
    {
        next = -snapCoveCount_;
    }

    const bool changed = next != snapCoveIndex_;
    snapCoveIndex_ = next;
    if (newIndex)
    {
        *newIndex = snapCoveIndex_;
    }
    return changed;
}

}
