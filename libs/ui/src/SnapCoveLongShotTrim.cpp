// @Author      ：幸运锦鲤
// @Time        : 2026-12-17
// @version     : C++
// @Update time : 2026-12-23
// @Description : 长截图选区裁剪实现

#include <snapcove/SnapCoveLongShotTrim.h>

#include <algorithm>

namespace snapcove
{

QRect snapCoveTrimSelectionToContent(const QRect& selection, const QRect& content, int tolerancePx)
{
    if (selection.isEmpty() || content.isEmpty() || tolerancePx <= 0 ||
        !content.intersects(selection))
    {
        return {};
    }
    QRect trimmed = selection;
    bool changed = false;
    const int overflowLeft = content.left() - selection.left();
    const int overflowTop = content.top() - selection.top();
    const int overflowRight = selection.right() - content.right();
    const int overflowBottom = selection.bottom() - content.bottom();
    if (overflowLeft > 0 && overflowLeft <= tolerancePx)
    {
        trimmed.setLeft(content.left());
        changed = true;
    }
    if (overflowTop > 0 && overflowTop <= tolerancePx)
    {
        trimmed.setTop(content.top());
        changed = true;
    }
    if (overflowRight > 0 && overflowRight <= tolerancePx)
    {
        trimmed.setRight(content.right());
        changed = true;
    }
    if (overflowBottom > 0 && overflowBottom <= tolerancePx)
    {
        trimmed.setBottom(content.bottom());
        changed = true;
    }
    if (!changed || trimmed == selection || trimmed.width() < 8 || trimmed.height() < 8)
    {
        return {};
    }
    return trimmed;
}

}
