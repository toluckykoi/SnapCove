// @Author      ：幸运锦鲤
// @Time        : 2026-12-17
// @version     : C++
// @Update time : 2026-12-23
// @Description : 长截图选区裁剪

#pragma once

#include <QRect>

namespace snapcove
{

QRect snapCoveTrimSelectionToContent(const QRect& selection, const QRect& content, int tolerancePx);

}
