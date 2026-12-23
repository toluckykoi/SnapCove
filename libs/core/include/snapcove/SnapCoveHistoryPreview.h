// @Author      ：幸运锦鲤
// @Time        : 2026-11-30
// @version     : C++
// @Update time : 2026-12-23
// @Description : 历史记录桌面预览图合成

#pragma once

#include <QImage>
#include <QRect>
#include <QSize>

namespace snapcove
{

QImage snapCoveComposeDesktopHistoryPreview(const QImage& desktopImage, const QRect& selectionRect,
                                            const QSize& maxSize = QSize());

}
