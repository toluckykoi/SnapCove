// @Author      ：幸运锦鲤
// @Time        : 2026-11-12
// @version     : C++
// @Update time : 2026-12-23
// @Description : 屏幕拓扑与布局管理实现

#include <snapcove/SnapCoveScreenTopology.h>

#include <snapcove/SnapCoveLog.h>

#include <QGuiApplication>
#include <QScreen>
#include <QString>

#include <algorithm>
#include <cmath>

#if defined(Q_OS_WIN)
#include <windows.h>
#elif defined(Q_OS_MACOS)
#include <snapcove/SnapCoveMacSupport.h>
#endif

namespace
{

#if defined(Q_OS_WIN)

struct SnapCoveMonitorRecord
{
    HMONITOR handle = nullptr;
    QRect physicalRect;
    QString deviceName;
    bool primary = false;
};

BOOL CALLBACK snapCoveEnumMonitorProc(HMONITOR monitor, HDC, LPRECT, LPARAM userData)
{
    auto* records = reinterpret_cast<QVector<SnapCoveMonitorRecord>*>(userData);
    MONITORINFOEXW info{};
    info.cbSize = sizeof(info);
    if (!GetMonitorInfoW(monitor, &info))
    {
        return TRUE;
    }

    SnapCoveMonitorRecord record;
    record.handle = monitor;
    record.physicalRect =
        QRect(info.rcMonitor.left, info.rcMonitor.top, info.rcMonitor.right - info.rcMonitor.left,
              info.rcMonitor.bottom - info.rcMonitor.top);
    record.deviceName = QString::fromWCharArray(info.szDevice);
    record.primary = (info.dwFlags & MONITORINFOF_PRIMARY) != 0;
    records->append(record);
    return TRUE;
}

QVector<SnapCoveMonitorRecord> snapCoveEnumerateMonitors()
{
    QVector<SnapCoveMonitorRecord> records;
    EnumDisplayMonitors(nullptr, nullptr, snapCoveEnumMonitorProc,
                        reinterpret_cast<LPARAM>(&records));
    return records;
}

QRect snapCoveRectFromDip(const QRectF& dipRect, qreal dpr)
{
    if (dpr <= 0.0)
    {
        dpr = 1.0;
    }
    const int left = qRound(dipRect.left() * dpr);
    const int top = qRound(dipRect.top() * dpr);
    const int width = qRound(dipRect.width() * dpr);
    const int height = qRound(dipRect.height() * dpr);
    return QRect(left, top, width, height);
}

int snapCoveRotationDegrees(const QScreen& screen)
{
    switch (screen.orientation())
    {
    case Qt::PortraitOrientation:
        return 90;
    case Qt::InvertedLandscapeOrientation:
        return 180;
    case Qt::InvertedPortraitOrientation:
        return 270;
    case Qt::LandscapeOrientation:
    default:
        return 0;
    }
}

#endif

}

namespace snapcove
{

QVector<SnapCoveScreenInfo> SnapCoveScreenTopology::currentScreens()
{
    QVector<SnapCoveScreenInfo> result;
    const QList<QScreen*> screens = QGuiApplication::screens();
    if (screens.isEmpty())
    {
        return result;
    }

#if defined(Q_OS_WIN)
    const QVector<SnapCoveMonitorRecord> monitors = snapCoveEnumerateMonitors();
    QVector<bool> monitorUsed;
    monitorUsed.fill(false, monitors.size());

    for (QScreen* qtScreen : screens)
    {
        if (!qtScreen)
        {
            continue;
        }

        SnapCoveScreenInfo info;
        info.name = qtScreen->name();
        info.id = info.name;
        info.geometryDip = qtScreen->geometry();
        info.dpr = qtScreen->devicePixelRatio();
        info.winDpi = qRound(info.dpr * 96.0);
        info.isPrimary = (qtScreen == QGuiApplication::primaryScreen());
        info.rotation = snapCoveRotationDegrees(*qtScreen);

        int matchedIndex = -1;
        for (int index = 0; index < monitors.size(); ++index)
        {
            if (monitorUsed[index])
            {
                continue;
            }
            if (QString::compare(monitors[index].deviceName, info.name, Qt::CaseInsensitive) == 0)
            {
                matchedIndex = index;
                break;
            }
        }

        if (matchedIndex < 0)
        {
            const QRect approximate = snapCoveRectFromDip(QRectF(info.geometryDip), info.dpr);
            qint64 bestArea = 0;
            int bestIndex = -1;
            for (int index = 0; index < monitors.size(); ++index)
            {
                if (monitorUsed[index])
                {
                    continue;
                }
                const QRect overlap = approximate.intersected(monitors[index].physicalRect);
                const qint64 area = qint64(overlap.width()) * overlap.height();
                if (area > bestArea)
                {
                    bestArea = area;
                    bestIndex = index;
                }
            }
            if (bestIndex >= 0)
            {
                const qint64 qtArea = qint64(approximate.width()) * qint64(approximate.height());
                const qint64 monitorArea = qint64(monitors[bestIndex].physicalRect.width()) *
                                           qint64(monitors[bestIndex].physicalRect.height());
                const qint64 smaller = qMin(qtArea, monitorArea);
                if (smaller > 0 && bestArea * 100 >= smaller * 70)
                {
                    matchedIndex = bestIndex;
                }
            }
        }

        if (matchedIndex >= 0)
        {
            const SnapCoveMonitorRecord& record = monitors[matchedIndex];
            monitorUsed[matchedIndex] = true;
            info.geometryPx = record.physicalRect;
            info.nativeHandle = reinterpret_cast<quintptr>(record.handle);
            if (record.primary && QGuiApplication::primaryScreen() == nullptr)
            {
                info.isPrimary = true;
            }
        }
        else
        {
            info.geometryPx = snapCoveRectFromDip(QRectF(info.geometryDip), info.dpr);
            SNAPCOVE_LOG_WARN(
                logcategory::Platform,
                QStringLiteral("无法匹配 Win32 监视器，使用 DIP 缩放回退: %1").arg(info.name));
        }

        if (info.geometryPx.isEmpty())
        {
            SNAPCOVE_LOG_WARN(logcategory::Platform,
                              QStringLiteral("屏幕物理矩形为空，跳过: %1").arg(info.name));
            continue;
        }

        result.append(info);
    }
#else
    for (QScreen* qtScreen : screens)
    {
        if (!qtScreen)
        {
            continue;
        }
        SnapCoveScreenInfo info;
        info.name = qtScreen->name();
        info.id = info.name;
        info.geometryDip = qtScreen->geometry();
        info.dpr = qtScreen->devicePixelRatio();
        info.winDpi = qRound(info.dpr * 96.0);
        info.isPrimary = (qtScreen == QGuiApplication::primaryScreen());
        switch (qtScreen->orientation())
        {
        case Qt::PortraitOrientation:
            info.rotation = 90;
            break;
        case Qt::InvertedLandscapeOrientation:
            info.rotation = 180;
            break;
        case Qt::InvertedPortraitOrientation:
            info.rotation = 270;
            break;
        case Qt::LandscapeOrientation:
        default:
            info.rotation = 0;
            break;
        }
        const QRectF dipRect(info.geometryDip);
        info.geometryPx =
            QRect(qRound(dipRect.left() * info.dpr), qRound(dipRect.top() * info.dpr),
                  qRound(dipRect.width() * info.dpr), qRound(dipRect.height() * info.dpr));
#if defined(Q_OS_MACOS)

        info.nativeHandle = mac::displayIdAtDipPoint(info.geometryDip.center());
        if (info.nativeHandle == 0)
        {
            SNAPCOVE_LOG_WARN(logcategory::Platform,
                              QStringLiteral("无法匹配 CoreGraphics 显示器: %1").arg(info.name));
        }
#endif
        result.append(info);
    }
#endif

    std::sort(result.begin(), result.end(),
              [](const auto& left, const auto& right)
              {
                  if (left.geometryPx.x() != right.geometryPx.x())
                  {
                      return left.geometryPx.x() < right.geometryPx.x();
                  }
                  if (left.geometryPx.y() != right.geometryPx.y())
                  {
                      return left.geometryPx.y() < right.geometryPx.y();
                  }
                  return left.name < right.name;
              });

    return result;
}

QRect SnapCoveScreenTopology::virtualDesktopPhysical(const QVector<SnapCoveScreenInfo>& screens)
{
    QRect result;
    for (const SnapCoveScreenInfo& screen : screens)
    {
        result = result.isNull() ? screen.geometryPx : result.united(screen.geometryPx);
    }
    return result;
}

bool SnapCoveScreenTopology::screenAtPhysical(const QVector<SnapCoveScreenInfo>& screens,
                                              const QPoint& physicalPoint,
                                              SnapCoveScreenInfo* screen)
{
    const int index = indexAtPhysical(screens, physicalPoint);
    if (index < 0)
    {
        return false;
    }
    if (screen)
    {
        *screen = screens[index];
    }
    return true;
}

int SnapCoveScreenTopology::indexAtPhysical(const QVector<SnapCoveScreenInfo>& screens,
                                            const QPoint& physicalPoint)
{
    for (int index = 0; index < screens.size(); ++index)
    {
        if (screens[index].geometryPx.contains(physicalPoint))
        {
            return index;
        }
    }
    return -1;
}

QRect SnapCoveScreenTopology::mapDipRectToPhysical(const SnapCoveScreenInfo& screen,
                                                   const QRectF& dipRect)
{
    const qreal dpr = snapCoveSafeDpr(screen.dpr);
    const QPointF localTopLeft = dipRect.topLeft() - QPointF(screen.geometryDip.topLeft());
    const int left = screen.geometryPx.left() + qRound(localTopLeft.x() * dpr);
    const int top = screen.geometryPx.top() + qRound(localTopLeft.y() * dpr);
    const int width = qRound(dipRect.width() * dpr);
    const int height = qRound(dipRect.height() * dpr);
    return QRect(left, top, width, height);
}

QRectF SnapCoveScreenTopology::mapPhysicalRectToDip(const SnapCoveScreenInfo& screen,
                                                    const QRect& physicalRect)
{
    const qreal dpr = snapCoveSafeDpr(screen.dpr);
    const QPoint localTopLeft = physicalRect.topLeft() - screen.geometryPx.topLeft();
    return QRectF(QPointF(screen.geometryDip.topLeft()) +
                      QPointF(localTopLeft.x() / dpr, localTopLeft.y() / dpr),
                  QSizeF(physicalRect.width() / dpr, physicalRect.height() / dpr));
}

QPoint SnapCoveScreenTopology::mapDipPointToPhysical(const QVector<SnapCoveScreenInfo>& screens,
                                                     const QPointF& dipPoint, bool* ok)
{
    for (const SnapCoveScreenInfo& screen : screens)
    {
        if (!QRectF(screen.geometryDip).contains(dipPoint))
        {
            continue;
        }
        const qreal dpr = snapCoveSafeDpr(screen.dpr);
        const QPointF local = dipPoint - QPointF(screen.geometryDip.topLeft());
        if (ok)
        {
            *ok = true;
        }
        return QPoint(screen.geometryPx.left() + qRound(local.x() * dpr),
                      screen.geometryPx.top() + qRound(local.y() * dpr));
    }

    if (!screens.isEmpty())
    {
        auto primaryIt = std::find_if(screens.cbegin(), screens.cend(),
                                      [](const auto& screen) { return screen.isPrimary; });
        if (primaryIt == screens.cend())
        {
            primaryIt = screens.cbegin();
        }
        const SnapCoveScreenInfo& primary = *primaryIt;
        const qreal dpr = snapCoveSafeDpr(primary.dpr);
        const QPointF local = dipPoint - QPointF(primary.geometryDip.topLeft());
        if (ok)
        {
            *ok = false;
        }
        return QPoint(primary.geometryPx.left() + qRound(local.x() * dpr),
                      primary.geometryPx.top() + qRound(local.y() * dpr));
    }

    if (ok)
    {
        *ok = false;
    }
    return QPoint();
}

}
