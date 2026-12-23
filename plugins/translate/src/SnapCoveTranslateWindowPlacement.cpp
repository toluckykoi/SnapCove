// @Author      ：幸运锦鲤
// @Time        : 2026-12-21
// @version     : C++
// @Update time : 2026-12-23
// @Description : 翻译窗口位置计算实现

#include <snapcove/SnapCoveTranslateWindowPlacement.h>

#include <QtGlobal>

namespace snapcove
{

QPoint snapCoveCenteredWindowPosition(const QSize& windowSize, const QPoint& cursorPosition,
                                      const QList<QRect>& screenGeometries,
                                      const QList<QRect>& availableGeometries, int primaryIndex)
{
    const int width = qMax(0, windowSize.width());
    const int height = qMax(0, windowSize.height());
    const int screenCount = qMin(screenGeometries.size(), availableGeometries.size());
    if (screenCount == 0)
    {
        return QPoint(cursorPosition.x() - width / 2, cursorPosition.y() - height / 2);
    }

    int screenIndex = -1;
    for (int index = 0; index < screenCount; ++index)
    {
        if (screenGeometries.at(index).contains(cursorPosition))
        {
            screenIndex = index;
            break;
        }
    }
    if (screenIndex < 0)
    {
        screenIndex = (primaryIndex >= 0 && primaryIndex < screenCount)
                          ? primaryIndex
                          : 0;
    }

    const QRect available = availableGeometries.at(screenIndex);
    const int preferredX = available.x() + (available.width() - width) / 2;
    const int preferredY = available.y() + (available.height() - height) / 2;
    const int maxX = available.x() + qMax(0, available.width() - width);
    const int maxY = available.y() + qMax(0, available.height() - height);
    return QPoint(qBound(available.x(), preferredX, maxX),
                  qBound(available.y(), preferredY, maxY));
}

} // namespace snapcove
