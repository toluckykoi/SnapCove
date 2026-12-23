// @Author      ：幸运锦鲤
// @Time        : 2026-12-21
// @version     : C++
// @Update time : 2026-12-23
// @Description : 翻译窗口位置计算

#pragma once

#include <QList>
#include <QPoint>
#include <QRect>
#include <QSize>

namespace snapcove
{

QPoint snapCoveCenteredWindowPosition(const QSize& windowSize, const QPoint& cursorPosition,
                                      const QList<QRect>& screenGeometries,
                                      const QList<QRect>& availableGeometries, int primaryIndex);

} // namespace snapcove
