// @Author      ：幸运锦鲤
// @Time        : 2026-11-12
// @version     : C++
// @Update time : 2026-12-23
// @Description : 窗口检测实现

#include <snapcove/SnapCoveWindowDetector.h>

#include <snapcove/SnapCoveUiAutomationDetector.h>

#include <QFileInfo>
#include <QHash>
#include <QMutex>
#include <QStringList>
#include <QVector>

#include <algorithm>
#include <cstdlib>

#if defined(Q_OS_WIN)
#include <dwmapi.h>
#include <windows.h>
#elif defined(Q_OS_LINUX)
#include <snapcove/SnapCoveLinuxSession.h>
#include <snapcove/SnapCoveX11Support.h>

#include <unistd.h>
#elif defined(Q_OS_MACOS)
#include <snapcove/SnapCoveMacSupport.h>
#endif

namespace snapcove
{

#if defined(Q_OS_WIN)

namespace
{

bool snapCoveIsShellWindowClass(const QString& className)
{
    static const QStringList blocked = {QStringLiteral("Progman"),
                                        QStringLiteral("WorkerW"),
                                        QStringLiteral("Shell_TrayWnd"),
                                        QStringLiteral("Shell_SecondaryTrayWnd"),
                                        QStringLiteral("Windows.Internal.Shell.TabProxyWindow"),
                                        QStringLiteral("MultitaskingViewFrame"),
                                        QStringLiteral("ForegroundStaging"),
                                        QStringLiteral("tooltips_class32"),
                                        QStringLiteral("#32768"),
                                        QStringLiteral("SysShadow"),
                                        QStringLiteral("TaskListThumbnailWnd"),
                                        QStringLiteral("XamlExplorerHostIslandWindow")};
    return blocked.contains(className, Qt::CaseInsensitive);
}

QString snapCoveWindowClassName(HWND hwnd)
{
    wchar_t buffer[256] = {};
    const int length = GetClassNameW(hwnd, buffer, 256);
    return length > 0 ? QString::fromWCharArray(buffer, length) : QString();
}

QString snapCoveWindowTitle(HWND hwnd)
{
    const int length = GetWindowTextLengthW(hwnd);
    if (length <= 0)
    {
        return QString();
    }
    QVector<wchar_t> buffer(length + 1, wchar_t(0));
    const int copied = GetWindowTextW(hwnd, buffer.data(), length + 1);
    return copied > 0 ? QString::fromWCharArray(buffer.constData(), copied).trimmed() : QString();
}

bool snapCoveIsOwnOverlayWindow(HWND hwnd, DWORD processId)
{
    return processId == GetCurrentProcessId() &&
           snapCoveWindowTitle(hwnd) == QStringLiteral("SnapCove Overlay");
}

QString snapCoveProcessName(quint32 processId)
{
    static QMutex cacheMutex;
    static QHash<quint32, QString> cache;
    {
        QMutexLocker lock(&cacheMutex);
        const auto cached = cache.constFind(processId);
        if (cached != cache.constEnd())
        {
            return cached.value();
        }
    }

    QString name;
    HANDLE process = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, processId);
    if (process)
    {
        wchar_t buffer[1024] = {};
        DWORD size = 1024;
        if (QueryFullProcessImageNameW(process, 0, buffer, &size))
        {
            name = QFileInfo(QString::fromWCharArray(buffer, int(size))).fileName();
        }
        CloseHandle(process);
    }
    QMutexLocker lock(&cacheMutex);
    if (cache.size() > 256)
    {
        cache.clear();
    }
    cache.insert(processId, name);
    return name;
}

bool snapCoveIsCloaked(HWND hwnd)
{
    DWORD cloaked = 0;
    return SUCCEEDED(DwmGetWindowAttribute(hwnd, DWMWA_CLOAKED, &cloaked, sizeof(cloaked))) &&
           cloaked != 0;
}

bool snapCoveIsFullyTransparentLayered(HWND hwnd)
{
    const LONG_PTR exStyle = GetWindowLongPtrW(hwnd, GWL_EXSTYLE);
    if ((exStyle & WS_EX_LAYERED) == 0)
    {
        return false;
    }
    BYTE alpha = 255;
    DWORD flags = 0;
    COLORREF key = 0;
    if (GetLayeredWindowAttributes(hwnd, &key, &alpha, &flags) && (flags & LWA_ALPHA) != 0 &&
        alpha == 0)
    {
        return true;
    }
    return false;
}

QRect snapCoveWindowRoughFrame(HWND hwnd)
{
    RECT rect{};
    if (!GetWindowRect(hwnd, &rect))
    {
        return QRect();
    }
    return QRect(rect.left, rect.top, rect.right - rect.left, rect.bottom - rect.top);
}

QRect snapCoveWindowFrame(HWND hwnd)
{
    RECT rect{};
    if (FAILED(DwmGetWindowAttribute(hwnd, DWMWA_EXTENDED_FRAME_BOUNDS, &rect, sizeof(rect))) &&
        !GetWindowRect(hwnd, &rect))
    {
        return QRect();
    }
    return QRect(rect.left, rect.top, rect.right - rect.left, rect.bottom - rect.top);
}

HWND snapCoveDeepestChildAt(HWND root, const QRect& rootFrame, const QPoint& screenPoint)
{
    HWND current = root;
    for (int depth = 0; depth < 8; ++depth)
    {
        POINT local{screenPoint.x(), screenPoint.y()};
        if (!ScreenToClient(current, &local))
        {
            break;
        }
        HWND child = ChildWindowFromPointEx(
            current, local, CWP_SKIPINVISIBLE | CWP_SKIPDISABLED | CWP_SKIPTRANSPARENT);
        if (!child || child == current)
        {
            break;
        }
        const QRect childFrame = snapCoveWindowRoughFrame(child);
        if (childFrame.width() < 8 || childFrame.height() < 8 || !childFrame.contains(screenPoint))
        {
            break;
        }
        if (childFrame.width() >= rootFrame.width() - 2 &&
            childFrame.height() >= rootFrame.height() - 2)
        {
            break;
        }
        current = child;
    }
    return current;
}

bool snapCoveFrameNearlyEqual(const QRect& first, const QRect& second, int tolerance)
{
    return std::abs(first.x() - second.x()) <= tolerance &&
           std::abs(first.y() - second.y()) <= tolerance &&
           std::abs(first.width() - second.width()) <= tolerance &&
           std::abs(first.height() - second.height()) <= tolerance;
}

bool snapCoveUiAutomationBelongsToWindow(const SnapCoveUiAutomationElement& element, HWND hwnd,
                                         bool allowUnknownHandle)
{
    if (element.rootHandle != 0)
    {
        const HWND root = reinterpret_cast<HWND>(element.rootHandle);
        return IsWindow(root) && root == hwnd;
    }
    if (element.nativeHandle != 0)
    {
        const HWND native = reinterpret_cast<HWND>(element.nativeHandle);
        const HWND root = IsWindow(native) ? GetAncestor(native, GA_ROOT) : nullptr;
        return root != nullptr && root == hwnd;
    }
    return allowUnknownHandle;
}

bool snapCoveUiAutomationRefines(const SnapCoveUiAutomationElement& element,
                                 const QRect& currentFrame, const QRect& topLevelFrame,
                                 const QPoint& point)
{
    const QRect frame = element.framePhysical;
    if (frame.width() < 8 || frame.height() < 8)
    {
        return false;
    }
    if (!frame.contains(point))
    {
        return false;
    }
    if (frame.width() >= topLevelFrame.width() - 2 && frame.height() >= topLevelFrame.height() - 2)
    {
        return false;
    }
    if (!topLevelFrame.adjusted(-2, -2, 2, 2).contains(frame))
    {
        return false;
    }
    const qint64 frameArea = qint64(frame.width()) * frame.height();
    const qint64 currentArea = qint64(currentFrame.width()) * currentFrame.height();
    if (frameArea >= currentArea)
    {
        return false;
    }
    return !snapCoveFrameNearlyEqual(frame, currentFrame, 2);
}

}

bool SnapCoveWindowDetector::windowAtPhysical(const QPoint& point, SnapCoveWindowInfo* window,
                                              bool includeOwnProcess, bool detectElements,
                                              bool uiAutomation)
{
    if (!window)
    {
        return false;
    }
    *window = SnapCoveWindowInfo{};

    const DWORD ownProcessId = GetCurrentProcessId();
    for (HWND hwnd = GetTopWindow(nullptr); hwnd != nullptr; hwnd = GetWindow(hwnd, GW_HWNDNEXT))
    {
        if (!IsWindowVisible(hwnd) || IsIconic(hwnd))
        {
            continue;
        }

        DWORD processId = 0;
        GetWindowThreadProcessId(hwnd, &processId);
        const bool ownWindow = processId == ownProcessId;
        if (!includeOwnProcess && ownWindow)
        {
            continue;
        }
        if (ownWindow && snapCoveIsOwnOverlayWindow(hwnd, processId))
        {
            continue;
        }

        const QRect rough = snapCoveWindowRoughFrame(hwnd);
        if (rough.width() < 2 || rough.height() < 2 || !rough.contains(point))
        {
            continue;
        }
        const QRect frame = snapCoveWindowFrame(hwnd);
        if (frame.width() < 2 || frame.height() < 2 || !frame.contains(point))
        {
            continue;
        }

        const LONG_PTR exStyle = GetWindowLongPtrW(hwnd, GWL_EXSTYLE);
        if ((exStyle & WS_EX_TRANSPARENT) != 0)
        {
            continue;
        }

        const QString className = snapCoveWindowClassName(hwnd);
        const bool shellWindow = snapCoveIsShellWindowClass(className);
        if (snapCoveIsCloaked(hwnd) || snapCoveIsFullyTransparentLayered(hwnd))
        {
            continue;
        }

        SnapCoveUiAutomationElement hit;
        bool hasUiAutomationHit = false;

        if (shellWindow)
        {
            if (!detectElements || !uiAutomation)
            {
                continue;
            }
            SnapCoveUiAutomationDetector::requestAsync(point, reinterpret_cast<quintptr>(hwnd));
            hasUiAutomationHit = SnapCoveUiAutomationDetector::takeAsyncResult(
                point, reinterpret_cast<quintptr>(hwnd), 3, 600, &hit);
            const bool elementUsable = hasUiAutomationHit &&
                                       snapCoveUiAutomationBelongsToWindow(hit, hwnd, true) &&
                                       (snapCoveUiAutomationRefines(hit, frame, frame, point) ||
                                        hit.framePhysical.intersects(frame));
            if (!elementUsable)
            {
                if (!hasUiAutomationHit)
                {
                    return false;
                }
                window->nativeHandle = reinterpret_cast<quintptr>(hwnd);
                window->topLevelHandle = reinterpret_cast<quintptr>(hwnd);
                window->framePhysical = frame;
                window->topLevelFramePhysical = frame;
                window->title = snapCoveWindowTitle(hwnd);
                window->topLevelTitle = window->title;
                window->className = className;
                window->topLevelClassName = className;
                window->processId = processId;
                window->processName = snapCoveProcessName(processId);
                window->shellHost = true;
                window->valid = true;
                return true;
            }
            window->nativeHandle =
                hit.nativeHandle != 0 ? hit.nativeHandle : reinterpret_cast<quintptr>(hwnd);
            window->topLevelHandle = reinterpret_cast<quintptr>(hwnd);
            window->framePhysical = hit.framePhysical;
            window->topLevelFramePhysical = frame;
            window->title = snapCoveWindowTitle(hwnd);
            window->topLevelTitle = window->title;
            window->className = className;
            window->topLevelClassName = className;
            window->uiElementName = hit.name;
            window->processId = processId;
            window->processName = snapCoveProcessName(processId);
            window->uiControlType = hit.controlType;
            window->uiAutomationHit = true;
            window->shellHost = true;
            window->valid = true;
            return true;
        }

        if (detectElements && uiAutomation)
        {
            SnapCoveUiAutomationDetector::requestAsync(point, reinterpret_cast<quintptr>(hwnd));
            hasUiAutomationHit = SnapCoveUiAutomationDetector::takeAsyncResult(
                point, reinterpret_cast<quintptr>(hwnd), 3, 600, &hit);
        }

        window->nativeHandle = reinterpret_cast<quintptr>(hwnd);
        window->topLevelHandle = reinterpret_cast<quintptr>(hwnd);
        window->framePhysical = frame;
        window->topLevelFramePhysical = frame;
        window->title = snapCoveWindowTitle(hwnd);
        window->topLevelTitle = window->title;
        window->className = className;
        window->topLevelClassName = className;
        window->processId = processId;
        window->processName = snapCoveProcessName(processId);
        window->valid = true;

        QRect elementFrame = frame;
        HWND elementHandle = hwnd;
        QString elementClass = className;
        bool elementRefined = false;

        if (detectElements)
        {
            const HWND deepest = snapCoveDeepestChildAt(hwnd, frame, point);
            if (deepest && deepest != hwnd)
            {
                const QRect childFrame = snapCoveWindowRoughFrame(deepest);
                if (!childFrame.isEmpty())
                {
                    elementFrame = childFrame;
                    elementHandle = deepest;
                    elementClass = snapCoveWindowClassName(deepest);
                    elementRefined = true;
                }
            }
        }

        if (hasUiAutomationHit && snapCoveUiAutomationBelongsToWindow(hit, hwnd, true) &&
            snapCoveUiAutomationRefines(hit, elementFrame, frame, point))
        {
            elementFrame = hit.framePhysical;
            elementRefined = true;
            window->uiAutomationHit = true;
            window->uiControlType = hit.controlType;
            window->uiElementName = hit.name;
            if (hit.nativeHandle != 0)
            {
                HWND hitWindow = reinterpret_cast<HWND>(hit.nativeHandle);
                const QString hitClass = snapCoveWindowClassName(hitWindow);
                if (IsWindow(hitWindow) && !snapCoveIsShellWindowClass(hitClass))
                {
                    elementHandle = hitWindow;
                    elementClass = hitClass;
                }
            }
        }

        if (elementRefined)
        {
            window->nativeHandle = reinterpret_cast<quintptr>(elementHandle);
            window->framePhysical = elementFrame;
            window->className = elementClass;
        }
        return true;
    }
    return false;
}

QRect SnapCoveWindowDetector::framePhysical(quintptr nativeHandle)
{
    HWND hwnd = reinterpret_cast<HWND>(nativeHandle);
    if (!hwnd || !IsWindow(hwnd))
    {
        return QRect();
    }
    return snapCoveWindowFrame(hwnd);
}

#elif defined(Q_OS_LINUX)

namespace
{

bool snapCoveX11IsOwnOverlay(quintptr handle, quint32 processId)
{
    return processId == quint32(::getpid()) &&
           snapcove::x11::windowTitle(handle) == QStringLiteral("SnapCove Overlay");
}

}

bool SnapCoveWindowDetector::windowAtPhysical(const QPoint& point, SnapCoveWindowInfo* window,
                                              bool includeOwnProcess, bool detectElements,
                                              bool uiAutomation)
{
    if (!window)
    {
        return false;
    }
    *window = SnapCoveWindowInfo{};
    if (snapcove::snapCoveIsWaylandSession())
    {
        return false;
    }
    if (!snapcove::x11::available())
    {
        return false;
    }

    const quint32 ownProcessId = quint32(::getpid());
    const QVector<quintptr> handles = snapcove::x11::topLevelWindows(true);
    for (const quintptr handle : handles)
    {
        if (!snapcove::x11::isMapped(handle) || snapcove::x11::isHidden(handle))
        {
            continue;
        }
        if (snapcove::x11::isOverrideRedirect(handle))
        {
            continue;
        }

        const quint32 processId = snapcove::x11::windowProcessId(handle);
        const bool ownWindow = processId == ownProcessId;
        if (!includeOwnProcess && ownWindow)
        {
            continue;
        }
        if (ownWindow && snapCoveX11IsOwnOverlay(handle, processId))
        {
            continue;
        }
        if (snapcove::x11::isShellLikeWindow(handle))
        {
            continue;
        }

        const QRect frame = snapcove::x11::frameRect(handle);

        const QRect content = snapcove::x11::contentRect(handle);
        if (frame.width() < 2 || frame.height() < 2 || !frame.contains(point) ||
            content.width() < 2 || content.height() < 2)
        {
            continue;
        }

        const QString className = snapcove::x11::windowClassName(handle);
        const QString title = snapcove::x11::windowTitle(handle);

        SnapCoveUiAutomationElement hit;
        bool hasUiAutomationHit = false;
        if (detectElements && uiAutomation)
        {
            SnapCoveUiAutomationDetector::requestAsync(point, handle);
            hasUiAutomationHit =
                SnapCoveUiAutomationDetector::takeAsyncResult(point, handle, 3, 1500, &hit);
        }

        window->nativeHandle = handle;
        window->topLevelHandle = handle;
        window->framePhysical = content;
        window->topLevelFramePhysical = content;
        window->title = title;
        window->topLevelTitle = title;
        window->className = className;
        window->topLevelClassName = className;
        window->processId = processId;
        window->processName = snapcove::x11::processName(processId);
        window->valid = true;

        const QRect elementFrame = hit.framePhysical.intersected(content);
        if (hasUiAutomationHit && elementFrame.width() >= 8 && elementFrame.height() >= 8 &&
            elementFrame.contains(point) && elementFrame != frame)
        {
            window->uiAutomationHit = true;
            window->uiControlType = hit.controlType;
            window->uiElementName = hit.name;
            window->framePhysical = elementFrame;
            return true;
        }

        if (detectElements)
        {
            const quintptr child = snapcove::x11::childAt(handle, point);
            if (child != 0 && child != handle)
            {
                const QRect childFrame = snapcove::x11::frameRect(child);
                const QRect childContent = snapcove::x11::contentRect(child);
                if (childFrame.width() >= 8 && childFrame.height() >= 8 &&
                    childFrame.contains(point) && childContent.width() >= 8 &&
                    childContent.height() >= 8)
                {
                    window->nativeHandle = child;
                    window->framePhysical = childContent;
                    const QString childClass = snapcove::x11::windowClassName(child);
                    if (!childClass.isEmpty())
                    {
                        window->className = childClass;
                    }
                }
            }
        }
        return true;
    }
    return false;
}

QRect SnapCoveWindowDetector::framePhysical(quintptr nativeHandle)
{
    if (snapcove::snapCoveIsWaylandSession())
    {
        return {};
    }
    return snapcove::x11::contentRect(nativeHandle);
}

#elif defined(Q_OS_MACOS)

bool SnapCoveWindowDetector::windowAtPhysical(const QPoint& point, SnapCoveWindowInfo* window,
                                              bool includeOwnProcess, bool detectElements,
                                              bool uiAutomation)
{
    if (!window)
    {
        return false;
    }
    *window = SnapCoveWindowInfo{};
    if (!snapcove::mac::available())
    {
        return false;
    }

    const quintptr handle = snapcove::mac::windowAt(point, includeOwnProcess);
    if (handle == 0)
    {
        return false;
    }

    const QRect frame = snapcove::mac::frameRect(handle);
    const QRect content = snapcove::mac::clientRect(handle);
    if (frame.width() < 2 || frame.height() < 2 || !frame.contains(point) || content.width() < 2 ||
        content.height() < 2)
    {
        return false;
    }

    const QString title = snapcove::mac::windowTitle(handle);
    const QString className = snapcove::mac::windowClassName(handle);

    SnapCoveUiAutomationElement hit;
    bool hasUiAutomationHit = false;
    if (detectElements && uiAutomation)
    {
        SnapCoveUiAutomationDetector::requestAsync(point, handle);
        hasUiAutomationHit =
            SnapCoveUiAutomationDetector::takeAsyncResult(point, handle, 3, 600, &hit);
    }

    window->nativeHandle = handle;
    window->topLevelHandle = snapcove::mac::topLevelAncestor(handle);
    window->framePhysical = content;
    window->topLevelFramePhysical = frame;
    window->title = title;
    window->topLevelTitle = title;
    window->className = className;
    window->topLevelClassName = className;
    window->processId = snapcove::mac::processId(handle);
    window->processName = snapcove::mac::processName(handle);
    window->shellHost = snapcove::mac::isShellLikeWindow(handle);
    window->valid = true;

    if (hasUiAutomationHit && hit.framePhysical.width() >= 8 && hit.framePhysical.height() >= 8 &&
        hit.framePhysical.contains(point) && hit.framePhysical != frame)
    {
        window->uiAutomationHit = true;
        window->uiControlType = hit.controlType;
        window->uiElementName = hit.name;
        window->framePhysical = hit.framePhysical;
    }
    return true;
}

QRect SnapCoveWindowDetector::framePhysical(quintptr nativeHandle)
{
    return snapcove::mac::clientRect(nativeHandle);
}

#else

bool SnapCoveWindowDetector::windowAtPhysical(const QPoint& point, SnapCoveWindowInfo* window,
                                              bool includeOwnProcess, bool detectElements,
                                              bool uiAutomation)
{
    Q_UNUSED(point)
    Q_UNUSED(includeOwnProcess)
    Q_UNUSED(detectElements)
    Q_UNUSED(uiAutomation)
    if (window)
    {
        *window = SnapCoveWindowInfo{};
    }
    return false;
}

QRect SnapCoveWindowDetector::framePhysical(quintptr nativeHandle)
{
    Q_UNUSED(nativeHandle)
    return QRect();
}

#endif

}
