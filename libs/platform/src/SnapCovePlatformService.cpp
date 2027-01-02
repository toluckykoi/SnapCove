// @Author      ：幸运锦鲤
// @Time        : 2026-11-12
// @version     : C++
// @Update time : 2026-12-23
// @Description : 平台服务实现

#include <snapcove/SnapCovePlatformService.h>

#include <snapcove/SnapCoveGlobalHotkeyManager.h>
#include <snapcove/SnapCoveGlobalMouseHook.h>
#include <snapcove/SnapCoveLog.h>
#include <snapcove/SnapCoveScreenTopology.h>
#include <snapcove/SnapCoveUiAutomationDetector.h>
#include <snapcove/SnapCoveWindowDetector.h>

#include <QCursor>
#include <QGuiApplication>

#include <cmath>
#include <utility>

#if defined(Q_OS_WIN)
#include <dwmapi.h>
#include <windows.h>
#elif defined(Q_OS_MACOS)
#include <snapcove/SnapCoveMacSupport.h>
#elif defined(Q_OS_LINUX)
#include <snapcove/SnapCoveLinuxSession.h>
#include <snapcove/SnapCoveX11Support.h>
#endif

namespace snapcove
{

#if defined(Q_OS_WIN)
namespace
{

constexpr int snapCoveMaxWheelNotches = 32767 / WHEEL_DELTA;

int snapCoveClampWheelNotches(int notches)
{
    if (notches > snapCoveMaxWheelNotches)
    {
        return snapCoveMaxWheelNotches;
    }
    if (notches < -snapCoveMaxWheelNotches)
    {
        return -snapCoveMaxWheelNotches;
    }
    return notches;
}

}
#endif

SnapCovePlatformService::SnapCovePlatformService()
    : snapCoveHotkeys_(std::make_unique<SnapCoveGlobalHotkeyManager>()),
      snapCoveMouseHook_(std::make_unique<SnapCoveGlobalMouseHook>())
{
}

SnapCovePlatformService::~SnapCovePlatformService()
{
    shutdown();
}

bool SnapCovePlatformService::initialize(QString* error)
{
    SnapCoveUiAutomationDetector::initialize();

    QString refreshError;
    if (!refreshScreens(&refreshError))
    {
        if (error)
        {
            *error = refreshError;
        }
        return false;
    }

    QString hotkeyError;
    if (!snapCoveHotkeys_->initialize(&hotkeyError))
    {
        SNAPCOVE_LOG_WARN(logcategory::Platform,
                          QStringLiteral("全局热键初始化失败: %1").arg(hotkeyError));
    }
    return true;
}

bool SnapCovePlatformService::refreshScreens(QString* error)
{
    const QVector<SnapCoveScreenInfo> current = SnapCoveScreenTopology::currentScreens();
    if (current.isEmpty())
    {
        if (error)
        {
            *error = QStringLiteral("没有检测到可用屏幕");
        }
        return false;
    }
    snapCoveScreens_ = current;
    return true;
}

void SnapCovePlatformService::shutdown()
{
    if (snapCoveMouseHook_)
    {
        snapCoveMouseHook_->uninstall();
    }
    if (snapCoveHotkeys_)
    {
        snapCoveHotkeys_->shutdown();
    }
}

QString SnapCovePlatformService::platformName() const
{
#if defined(Q_OS_WIN)
    return QStringLiteral("windows");
#elif defined(Q_OS_MACOS)
    return QStringLiteral("macos");
#else
    return QStringLiteral("linux");
#endif
}

QVector<SnapCoveScreenInfo> SnapCovePlatformService::screens() const
{
    return snapCoveScreens_;
}

QRect SnapCovePlatformService::virtualDesktopPhysical() const
{
    return SnapCoveScreenTopology::virtualDesktopPhysical(snapCoveScreens_);
}

QPoint SnapCovePlatformService::cursorPositionPhysical() const
{
#if defined(Q_OS_WIN)
    POINT point{};
    if (GetCursorPos(&point))
    {
        return QPoint(point.x, point.y);
    }
#elif defined(Q_OS_MACOS)

    return snapcove::mac::cursorPosition();
#elif defined(Q_OS_LINUX)
    const bool waylandPlatform =
        QGuiApplication::platformName().startsWith(QLatin1String("wayland"));
    if (!waylandPlatform && snapcove::x11::available())
    {
        return snapcove::x11::cursorPosition();
    }
#endif
    return SnapCoveScreenTopology::mapDipPointToPhysical(snapCoveScreens_, QCursor::pos());
}

bool SnapCovePlatformService::screenAtPhysical(const QPoint& point,
                                               SnapCoveScreenInfo* screen) const
{
    return SnapCoveScreenTopology::screenAtPhysical(snapCoveScreens_, point, screen);
}

bool SnapCovePlatformService::windowAtPhysical(const QPoint& point, SnapCoveWindowInfo* window,
                                               bool detectElements, bool uiAutomation) const
{
    return SnapCoveWindowDetector::windowAtPhysical(point, window, true, detectElements,
                                                    uiAutomation);
}

bool SnapCovePlatformService::uiAutomationPending() const
{
    return SnapCoveUiAutomationDetector::asyncPending();
}

bool SnapCovePlatformService::windowCompositingAvailable() const
{
#if defined(Q_OS_LINUX)
    if (snapcove::snapCoveIsWaylandSession())
    {
        return true;
    }
    return snapcove::x11::compositingAvailable();
#else
    return true;
#endif
}

void SnapCovePlatformService::requestFocusedTextInputProbe() const
{
    SnapCoveUiAutomationDetector::requestFocusedTextInputProbe();
}

bool SnapCovePlatformService::focusedTextInputProbePending() const
{
    return SnapCoveUiAutomationDetector::focusedTextInputProbePending();
}

bool SnapCovePlatformService::takeFocusedTextInputRect(QRect* rectPhysical, qint64 maxAgeMs) const
{
    return SnapCoveUiAutomationDetector::takeFocusedTextInputRect(rectPhysical, maxAgeMs);
}

#if defined(Q_OS_WIN)
namespace
{

bool snapCoveIsOwnTopLevel(HWND window)
{
    DWORD processId = 0;
    GetWindowThreadProcessId(window, &processId);
    return processId == GetCurrentProcessId();
}

bool snapCoveIsCloakedWindow(HWND window)
{
    DWORD cloaked = 0;
    return SUCCEEDED(DwmGetWindowAttribute(window, DWMWA_CLOAKED, &cloaked, sizeof(cloaked))) &&
           cloaked != 0;
}

bool snapCoveIsFullyTransparentLayered(HWND window)
{
    const LONG_PTR exStyle = GetWindowLongPtrW(window, GWL_EXSTYLE);
    if ((exStyle & WS_EX_LAYERED) == 0)
    {
        return false;
    }
    BYTE alpha = 255;
    DWORD flags = 0;
    COLORREF key = 0;
    return GetLayeredWindowAttributes(window, &key, &alpha, &flags) && (flags & LWA_ALPHA) != 0 &&
           alpha == 0;
}

struct SnapCovePointHitContext
{
    POINT point;
    HWND hit = nullptr;
    bool skipOwn = true;
};

BOOL CALLBACK snapCoveHitTestTopLevelProc(HWND window, LPARAM lParam)
{
    auto* context = reinterpret_cast<SnapCovePointHitContext*>(lParam);
    if (!IsWindowVisible(window) || IsIconic(window))
    {
        return TRUE;
    }
    const LONG_PTR exStyle = GetWindowLongPtrW(window, GWL_EXSTYLE);
    if (exStyle & WS_EX_TRANSPARENT)
    {
        return TRUE;
    }
    if (snapCoveIsCloakedWindow(window) || snapCoveIsFullyTransparentLayered(window))
    {
        return TRUE;
    }
    RECT rect{};
    if (!GetWindowRect(window, &rect))
    {
        return TRUE;
    }
    if (!PtInRect(&rect, context->point))
    {
        return TRUE;
    }
    if (context->skipOwn && snapCoveIsOwnTopLevel(window))
    {
        return TRUE;
    }
    context->hit = window;
    return FALSE;
}

HWND snapCoveHitTestWindowAt(POINT point)
{
    SnapCovePointHitContext context;
    context.point = point;
    context.skipOwn = true;
    EnumWindows(snapCoveHitTestTopLevelProc, reinterpret_cast<LPARAM>(&context));
    HWND window = context.hit;
    for (int depth = 0; depth < 8 && window; ++depth)
    {
        POINT client{point.x, point.y};
        ScreenToClient(window, &client);
        HWND child = ChildWindowFromPointEx(
            window, client, CWP_SKIPINVISIBLE | CWP_SKIPDISABLED | CWP_SKIPTRANSPARENT);
        if (!child || child == window)
        {
            break;
        }
        window = child;
    }
    return window;
}

struct SnapCoveOwnWindowContext
{
    RECT rect;
    QVector<quintptr>* results;
};

BOOL CALLBACK snapCoveCollectOwnWindowsProc(HWND window, LPARAM lParam)
{
    auto* context = reinterpret_cast<SnapCoveOwnWindowContext*>(lParam);
    if (!IsWindowVisible(window) || IsIconic(window))
    {
        return TRUE;
    }
    if (!snapCoveIsOwnTopLevel(window))
    {
        return TRUE;
    }
    RECT rect{};
    if (!GetWindowRect(window, &rect))
    {
        return TRUE;
    }
    RECT intersection{};
    if (!IntersectRect(&intersection, &rect, &context->rect))
    {
        return TRUE;
    }
    context->results->append(reinterpret_cast<quintptr>(window));
    return TRUE;
}

}
#endif

quintptr SnapCovePlatformService::windowHandleAtPhysical(const QPoint& physicalPoint) const
{
#if defined(Q_OS_WIN)
    return reinterpret_cast<quintptr>(
        snapCoveHitTestWindowAt(POINT{physicalPoint.x(), physicalPoint.y()}));
#elif defined(Q_OS_MACOS)

    return snapcove::mac::windowAt(physicalPoint, false);
#elif defined(Q_OS_LINUX)
    if (snapcove::snapCoveIsWaylandSession())
    {
        return 0;
    }
    return snapcove::x11::windowAt(physicalPoint, false, true);
#else
    Q_UNUSED(physicalPoint)
    return 0;
#endif
}

QRect SnapCovePlatformService::windowContentRectPhysical(quintptr nativeHandle) const
{
#if defined(Q_OS_WIN)
    if (nativeHandle == 0)
    {
        return {};
    }
    const HWND window = reinterpret_cast<HWND>(nativeHandle);
    if (!IsWindow(window))
    {
        return {};
    }
    RECT client{};
    if (!GetClientRect(window, &client))
    {
        return {};
    }
    POINT origin{client.left, client.top};
    if (!ClientToScreen(window, &origin))
    {
        return {};
    }
    const int width = client.right - client.left;
    const int height = client.bottom - client.top;
    if (width <= 0 || height <= 0)
    {
        return {};
    }
    return QRect(origin.x, origin.y, width, height);
#elif defined(Q_OS_MACOS)

    return snapcove::mac::clientRect(nativeHandle);
#elif defined(Q_OS_LINUX)
    if (snapcove::snapCoveIsWaylandSession())
    {
        return {};
    }
    return snapcove::x11::contentRect(nativeHandle);
#else
    Q_UNUSED(nativeHandle)
    return {};
#endif
}

QRect SnapCovePlatformService::windowFrameRectPhysical(quintptr nativeHandle) const
{
#if defined(Q_OS_WIN)
    if (nativeHandle == 0)
    {
        return {};
    }
    const HWND window = reinterpret_cast<HWND>(nativeHandle);
    if (!IsWindow(window))
    {
        return {};
    }
    RECT bounds{};
    if (DwmGetWindowAttribute(window, DWMWA_EXTENDED_FRAME_BOUNDS, &bounds, sizeof(bounds)) != S_OK)
    {
        if (!GetWindowRect(window, &bounds))
        {
            return {};
        }
    }
    const int width = bounds.right - bounds.left;
    const int height = bounds.bottom - bounds.top;
    if (width <= 0 || height <= 0)
    {
        return {};
    }
    return QRect(bounds.left, bounds.top, width, height);
#elif defined(Q_OS_MACOS)

    return snapcove::mac::frameRect(nativeHandle);
#elif defined(Q_OS_LINUX)
    if (snapcove::snapCoveIsWaylandSession())
    {
        return {};
    }
    return snapcove::x11::frameRect(nativeHandle);
#else
    Q_UNUSED(nativeHandle)
    return {};
#endif
}

QVector<quintptr>
SnapCovePlatformService::ownTopLevelHandlesIntersecting(const QRect& physicalRect) const
{
    QVector<quintptr> results;
#if defined(Q_OS_WIN)
    if (physicalRect.isEmpty())
    {
        return results;
    }
    SnapCoveOwnWindowContext context;
    context.rect = RECT{physicalRect.left(), physicalRect.top(), physicalRect.right() + 1,
                        physicalRect.bottom() + 1};
    context.results = &results;
    EnumWindows(snapCoveCollectOwnWindowsProc, reinterpret_cast<LPARAM>(&context));
#elif defined(Q_OS_MACOS)
    results = snapcove::mac::windowsIntersecting(physicalRect, true);
#elif defined(Q_OS_LINUX)
    if (!snapcove::snapCoveIsWaylandSession())
    {
        results = snapcove::x11::windowsIntersecting(physicalRect, true);
    }
#else
    Q_UNUSED(physicalRect)
#endif
    return results;
}

bool SnapCovePlatformService::ensureWindowForeground(quintptr windowHandle)
{
#if defined(Q_OS_WIN)
    HWND window = reinterpret_cast<HWND>(windowHandle);
    if (!window || !IsWindow(window))
    {
        SNAPCOVE_LOG_WARN(logcategory::Platform, QStringLiteral("前台切换失败: 目标窗口句柄无效"));
        return false;
    }
    HWND root = GetAncestor(window, GA_ROOT);
    if (!root)
    {
        root = window;
    }
    HWND foreground = GetForegroundWindow();
    if (foreground == root)
    {
        return true;
    }
    if (IsHungAppWindow(root))
    {
        SNAPCOVE_LOG_WARN(logcategory::Platform,
                          QStringLiteral("前台切换失败: 目标窗口线程无响应"));
        return false;
    }
    DWORD foregroundPid = 0;
    if (foreground)
    {
        GetWindowThreadProcessId(foreground, &foregroundPid);
    }
    const DWORD targetThread = GetWindowThreadProcessId(root, nullptr);
    const DWORD currentThread = GetCurrentThreadId();
    bool attached = false;
    if (targetThread != 0 && targetThread != currentThread)
    {
        attached = AttachThreadInput(currentThread, targetThread, TRUE) != 0;
    }
    bool ok = SetForegroundWindow(root) != 0;
    if (attached)
    {
        AttachThreadInput(currentThread, targetThread, FALSE);
    }
    const bool ghostForeground = foreground == nullptr && foregroundPid == 0;
    if (!ok || ghostForeground)
    {
        using SwitchToThisWindowPtr = void(WINAPI*)(HWND, BOOL);
        static SwitchToThisWindowPtr switchToThisWindow = []()
        {
            HMODULE user32 = GetModuleHandleW(L"user32.dll");
            return user32 ? reinterpret_cast<SwitchToThisWindowPtr>(
                                GetProcAddress(user32, "SwitchToThisWindow"))
                          : nullptr;
        }();
        if (switchToThisWindow)
        {
            switchToThisWindow(root, TRUE);
            ok = GetForegroundWindow() == root;
        }
        if (!ok)
        {
            ShowWindow(root, SW_MINIMIZE);
            ShowWindow(root, SW_RESTORE);
            ok = GetForegroundWindow() == root;
        }
    }
    SNAPCOVE_LOG_INFO(logcategory::Platform,
                      QStringLiteral("长截图前台切换: ok=%1 原前台=%2 (pid=%3) 目标=%4")
                          .arg(ok)
                          .arg(reinterpret_cast<quintptr>(foreground))
                          .arg(foregroundPid)
                          .arg(reinterpret_cast<quintptr>(root)));
    return ok;
#elif defined(Q_OS_LINUX)
    if (snapcove::snapCoveIsWaylandSession())
    {
        SNAPCOVE_LOG_WARN(logcategory::Platform,
                          QStringLiteral("前台切换失败: Wayland 会话不支持切换其他应用窗口"));
        return false;
    }
    if (windowHandle == 0)
    {
        SNAPCOVE_LOG_WARN(logcategory::Platform, QStringLiteral("前台切换失败: 目标窗口句柄无效"));
        return false;
    }
    const quintptr previous = snapcove::x11::activeWindow();
    const bool ok = snapcove::x11::activateWindow(windowHandle);
    SNAPCOVE_LOG_INFO(logcategory::Platform,
                      QStringLiteral("长截图前台切换: ok=%1 原前台=%2 目标=%3")
                          .arg(ok)
                          .arg(previous)
                          .arg(windowHandle));
    return ok;
#elif defined(Q_OS_MACOS)
    if (windowHandle == 0)
    {
        SNAPCOVE_LOG_WARN(logcategory::Platform, QStringLiteral("前台切换失败: 目标窗口句柄无效"));
        return false;
    }
    const quintptr previous = snapcove::mac::activeWindow();
    const bool ok = snapcove::mac::activateWindow(windowHandle);
    SNAPCOVE_LOG_INFO(logcategory::Platform,
                      QStringLiteral("长截图前台切换: ok=%1 原前台=%2 目标=%3")
                          .arg(ok)
                          .arg(previous)
                          .arg(windowHandle));
    return ok;
#else
    Q_UNUSED(windowHandle)
    return false;
#endif
}

bool SnapCovePlatformService::sendScrollLines(quintptr windowHandle, int lines, QString* error,
                                              SnapCoveScrollAxis axis)
{
#if defined(Q_OS_WIN)
    HWND window = reinterpret_cast<HWND>(windowHandle);
    if (!window || !IsWindow(window))
    {
        if (error)
        {
            *error = QStringLiteral("目标窗口句柄已失效");
        }
        return false;
    }
    if (lines == 0)
    {
        return true;
    }
    const bool horizontal = axis == SnapCoveScrollAxis::Horizontal;
    WPARAM scrollCode = 0;
    if (horizontal)
    {
        scrollCode = lines > 0 ? MAKEWPARAM(SB_LINERIGHT, 0) : MAKEWPARAM(SB_LINELEFT, 0);
    }
    else
    {
        scrollCode = lines > 0 ? MAKEWPARAM(SB_LINEDOWN, 0) : MAKEWPARAM(SB_LINEUP, 0);
    }
    const UINT scrollMessage = horizontal ? WM_HSCROLL : WM_VSCROLL;
    int count = std::abs(lines);
    constexpr int snapCoveMaxScrollLinesPerCall = 24;
    if (count > snapCoveMaxScrollLinesPerCall)
    {
        count = snapCoveMaxScrollLinesPerCall;
    }
    HWND current = window;
    bool delivered = false;
    for (int depth = 0; depth < 4 && current; ++depth)
    {
        if (IsHungAppWindow(current))
        {
            break;
        }
        for (int line = 0; line < count; ++line)
        {
            DWORD_PTR ignored = 0;
            SetLastError(0);
            const LRESULT result = SendMessageTimeoutW(current, scrollMessage, scrollCode, 0,
                                                       SMTO_ABORTIFHUNG | SMTO_BLOCK, 60, &ignored);
            if (result != 0 || GetLastError() == 0)
            {
                delivered = true;
            }
        }
        current = GetParent(current);
    }
    if (!delivered)
    {
        if (error)
        {
            *error = QStringLiteral("滚动消息发送失败（目标窗口无响应）");
        }
        return false;
    }
    return true;
#elif defined(Q_OS_LINUX)
    if (snapcove::snapCoveIsWaylandSession())
    {
        if (error)
        {
            *error = QStringLiteral("Wayland 会话不支持向指定窗口发送滚动事件");
        }
        return false;
    }
    if (windowHandle == 0)
    {
        if (error)
        {
            *error = QStringLiteral("目标窗口句柄已失效");
        }
        return false;
    }
    if (lines == 0)
    {
        return true;
    }
    int clampedLines = std::abs(lines);
    constexpr int snapCoveMaxScrollLinesPerCall = 24;
    if (clampedLines > snapCoveMaxScrollLinesPerCall)
    {
        clampedLines = snapCoveMaxScrollLinesPerCall;
    }

    int notches = std::max(1, clampedLines / 3);
    if (lines < 0)
    {
        notches = -notches;
    }
    const QRect frame = snapcove::x11::frameRect(windowHandle);
    const QPoint point = frame.isEmpty() ? snapcove::x11::cursorPosition() : frame.center();

    const int wheelNotches = axis == SnapCoveScrollAxis::Horizontal ? notches : -notches;
    return snapcove::x11::sendWheelAt(point, wheelNotches, axis == SnapCoveScrollAxis::Horizontal,
                                      error);
#elif defined(Q_OS_MACOS)
    if (windowHandle == 0)
    {
        if (error)
        {
            *error = QStringLiteral("目标窗口句柄已失效");
        }
        return false;
    }
    if (lines == 0)
    {
        return true;
    }
    int clampedLines = std::abs(lines);
    constexpr int snapCoveMaxScrollLinesPerCall = 24;
    if (clampedLines > snapCoveMaxScrollLinesPerCall)
    {
        clampedLines = snapCoveMaxScrollLinesPerCall;
    }

    int notches = std::max(1, clampedLines / 3);
    if (lines < 0)
    {
        notches = -notches;
    }
    const QRect frame = snapcove::mac::frameRect(windowHandle);
    const QPoint point = frame.isEmpty() ? snapcove::mac::cursorPosition() : frame.center();

    return snapcove::mac::sendWheelAt(point, notches, axis == SnapCoveScrollAxis::Horizontal,
                                      error);
#else
    Q_UNUSED(windowHandle)
    Q_UNUSED(lines)
    Q_UNUSED(axis)
    if (error)
    {
        *error = QStringLiteral("当前平台不支持滚动消息");
    }
    return false;
#endif
}

bool SnapCovePlatformService::sendScrollWheelToWindow(quintptr windowHandle,
                                                      const QPoint& physicalPoint, int notches,
                                                      QString* error, SnapCoveScrollAxis axis)
{
    if (notches == 0)
    {
        return true;
    }
#if defined(Q_OS_WIN)
    HWND window = reinterpret_cast<HWND>(windowHandle);
    if (!window || !IsWindow(window))
    {
        if (error)
        {
            *error = QStringLiteral("目标窗口句柄已失效");
        }
        return false;
    }

    const bool horizontal = axis == SnapCoveScrollAxis::Horizontal;
    const int clampedNotches = snapCoveClampWheelNotches(notches);
    const int delta = horizontal ? (WHEEL_DELTA * clampedNotches) : (-WHEEL_DELTA * clampedNotches);
    const WPARAM wParam = MAKEWPARAM(0, int(short(delta)));
    const LPARAM lParam = MAKELPARAM(physicalPoint.x(), physicalPoint.y());
    const UINT wheelMessage = horizontal ? WM_MOUSEHWHEEL : WM_MOUSEWHEEL;

    HWND current = window;
    for (int depth = 0; depth < 8 && current; ++depth)
    {
        DWORD_PTR ignored = 0;
        SetLastError(0);
        const LRESULT result = SendMessageTimeoutW(current, wheelMessage, wParam, lParam,
                                                   SMTO_ABORTIFHUNG | SMTO_BLOCK, 120, &ignored);
        const DWORD sendError = GetLastError();
        if (result != 0 || sendError == 0)
        {
            return true;
        }
        current = GetParent(current);
    }

    if (PostMessageW(window, wheelMessage, wParam, lParam))
    {
        return true;
    }
    if (error)
    {
        *error = QStringLiteral("投递滚轮消息失败 (%1)").arg(int(GetLastError()));
    }
    return false;
#elif defined(Q_OS_LINUX)
    Q_UNUSED(windowHandle)

    if (snapcove::snapCoveIsWaylandSession())
    {
        if (error)
        {
            *error = QStringLiteral("Wayland 会话不支持向指定窗口注入滚轮事件");
        }
        return false;
    }
    const int wheelNotches = axis == SnapCoveScrollAxis::Horizontal ? notches : -notches;
    return snapcove::x11::sendWheelAt(physicalPoint, wheelNotches,
                                      axis == SnapCoveScrollAxis::Horizontal, error);
#elif defined(Q_OS_MACOS)
    Q_UNUSED(windowHandle)

    return snapcove::mac::sendWheelAt(physicalPoint, notches,
                                      axis == SnapCoveScrollAxis::Horizontal, error);
#else
    Q_UNUSED(windowHandle)
    Q_UNUSED(physicalPoint)
    Q_UNUSED(axis)
    if (error)
    {
        *error = QStringLiteral("当前平台不支持模拟滚轮");
    }
    return false;
#endif
}

bool SnapCovePlatformService::sendScrollWheelInput(const QPoint& physicalPoint, int notches,
                                                   QString* error, SnapCoveScrollAxis axis)
{
    if (notches == 0)
    {
        return true;
    }
#if defined(Q_OS_WIN)
    auto hitIsOwn = [](const POINT& point)
    {
        SnapCovePointHitContext context;
        context.point = point;
        context.skipOwn = false;
        EnumWindows(snapCoveHitTestTopLevelProc, reinterpret_cast<LPARAM>(&context));
        if (context.hit)
        {
            return snapCoveIsOwnTopLevel(context.hit);
        }
        HWND any = WindowFromPoint(point);
        return any && snapCoveIsOwnTopLevel(GetAncestor(any, GA_ROOT));
    };

    POINT target{physicalPoint.x(), physicalPoint.y()};
    if (hitIsOwn(target))
    {
        bool found = false;
        for (int ring = 1; ring <= 8 && !found; ++ring)
        {
            for (int step = 0; step < 16 && !found; ++step)
            {
                const double angle = step * 3.14159265358979 / 8.0;
                POINT candidate{target.x + int(ring * 20.0 * std::cos(angle)),
                                target.y + int(ring * 20.0 * std::sin(angle))};
                if (!hitIsOwn(candidate))
                {
                    target = candidate;
                    found = true;
                }
            }
        }
        if (!found)
        {
            SNAPCOVE_LOG_WARN(logcategory::Platform,
                              QStringLiteral("SendInput 注入点被自身窗口覆盖，"
                                             "附近无可用的替代点"));
            if (error)
            {
                *error = QStringLiteral("注入点被 SnapCove 自身窗口覆盖");
            }
            return false;
        }
    }

    POINT previous{};
    const bool hadPrevious = GetCursorPos(&previous) != 0;

    INPUT inputs[3]{};
    for (INPUT& input : inputs)
    {
        input.type = INPUT_MOUSE;
    }
    inputs[0].mi.dwFlags = MOUSEEVENTF_MOVE | MOUSEEVENTF_ABSOLUTE | MOUSEEVENTF_VIRTUALDESK;
    const int virtualX = GetSystemMetrics(SM_XVIRTUALSCREEN);
    const int virtualY = GetSystemMetrics(SM_YVIRTUALSCREEN);
    const int virtualWidth = GetSystemMetrics(SM_CXVIRTUALSCREEN);
    const int virtualHeight = GetSystemMetrics(SM_CYVIRTUALSCREEN);
    if (virtualWidth <= 1 || virtualHeight <= 1)
    {
        if (error)
        {
            *error = QStringLiteral("虚拟屏幕尺寸无效，无法注入滚轮事件");
        }
        return false;
    }
    inputs[0].mi.dx = LONG((target.x - virtualX) * 65535.0 / (virtualWidth - 1));
    inputs[0].mi.dy = LONG((target.y - virtualY) * 65535.0 / (virtualHeight - 1));
    const int clampedNotches = snapCoveClampWheelNotches(notches);
    if (axis == SnapCoveScrollAxis::Horizontal)
    {
        inputs[1].mi.dwFlags = MOUSEEVENTF_HWHEEL;
        inputs[1].mi.mouseData = DWORD(clampedNotches * WHEEL_DELTA);
    }
    else
    {
        inputs[1].mi.dwFlags = MOUSEEVENTF_WHEEL;
        inputs[1].mi.mouseData = DWORD(-clampedNotches * WHEEL_DELTA);
    }
    if (hadPrevious)
    {
        inputs[2].mi.dwFlags = MOUSEEVENTF_MOVE | MOUSEEVENTF_ABSOLUTE | MOUSEEVENTF_VIRTUALDESK;
        inputs[2].mi.dx = LONG((previous.x - virtualX) * 65535.0 / (virtualWidth - 1));
        inputs[2].mi.dy = LONG((previous.y - virtualY) * 65535.0 / (virtualHeight - 1));
        const UINT sent = SendInput(3, inputs, sizeof(INPUT));
        if (sent != 3)
        {
            if (error)
            {
                *error = QStringLiteral("SendInput 注入滚轮不完整 (%1/3, %2)")
                             .arg(int(sent))
                             .arg(int(GetLastError()));
            }
            return false;
        }
        return true;
    }

    const UINT sent = SendInput(2, inputs, sizeof(INPUT));
    if (sent != 2)
    {
        if (error)
        {
            *error = QStringLiteral("SendInput 注入滚轮不完整 (%1/2, %2)")
                         .arg(int(sent))
                         .arg(int(GetLastError()));
        }
        return false;
    }
    return true;
#elif defined(Q_OS_LINUX)
    if (snapcove::snapCoveIsWaylandSession())
    {
        if (error)
        {
            *error = QStringLiteral("Wayland 会话不支持注入滚轮事件");
        }
        return false;
    }
    auto hitIsOwn = [](const QPoint& point)
    {
        const quintptr hit = snapcove::x11::windowAt(point, true, true);
        return hit != 0 && snapcove::x11::isOwnWindow(hit);
    };
    QPoint target = physicalPoint;
    if (hitIsOwn(target))
    {
        bool found = false;
        for (int ring = 1; ring <= 8 && !found; ++ring)
        {
            for (int step = 0; step < 16 && !found; ++step)
            {
                const double angle = step * 3.14159265358979 / 8.0;
                const QPoint candidate(target.x() + int(ring * 20.0 * std::cos(angle)),
                                       target.y() + int(ring * 20.0 * std::sin(angle)));
                if (!hitIsOwn(candidate))
                {
                    target = candidate;
                    found = true;
                }
            }
        }
        if (!found)
        {
            SNAPCOVE_LOG_WARN(logcategory::Platform, QStringLiteral("XTest 注入点被自身窗口覆盖，"
                                                                    "附近无可用的替代点"));
            if (error)
            {
                *error = QStringLiteral("注入点被 SnapCove 自身窗口覆盖");
            }
            return false;
        }
    }
    const bool horizontal = axis == SnapCoveScrollAxis::Horizontal;
    const int wheelNotches = horizontal ? notches : -notches;
    return snapcove::x11::sendWheelAt(target, wheelNotches, horizontal, error);
#elif defined(Q_OS_MACOS)
    auto hitIsOwn = [](const QPoint& point)
    {
        const quintptr hit = snapcove::mac::windowAt(point, true);
        return hit != 0 && snapcove::mac::isOwnWindow(hit);
    };
    QPoint target = physicalPoint;
    if (hitIsOwn(target))
    {
        bool found = false;
        for (int ring = 1; ring <= 8 && !found; ++ring)
        {
            for (int step = 0; step < 16 && !found; ++step)
            {
                const double angle = step * 3.14159265358979 / 8.0;
                const QPoint candidate(target.x() + int(ring * 20.0 * std::cos(angle)),
                                       target.y() + int(ring * 20.0 * std::sin(angle)));
                if (!hitIsOwn(candidate))
                {
                    target = candidate;
                    found = true;
                }
            }
        }
        if (!found)
        {
            SNAPCOVE_LOG_WARN(logcategory::Platform, QStringLiteral("CGEvent 注入点被自身窗口覆盖，"
                                                                    "附近无可用的替代点"));
            if (error)
            {
                *error = QStringLiteral("注入点被 SnapCove 自身窗口覆盖");
            }
            return false;
        }
    }

    return snapcove::mac::sendWheelAt(target, notches, axis == SnapCoveScrollAxis::Horizontal,
                                      error);
#else
    Q_UNUSED(physicalPoint)
    Q_UNUSED(axis)
    if (error)
    {
        *error = QStringLiteral("当前平台不支持注入滚轮事件");
    }
    return false;
#endif
}

bool SnapCovePlatformService::installWheelHook(
    std::function<void(int delta, const QPoint& point, SnapCoveScrollAxis axis)> handler,
    QString* error)
{
#if defined(Q_OS_LINUX)
    if (snapcove::snapCoveIsWaylandSession())
    {
        if (error)
        {
            *error = QStringLiteral("Wayland 会话不支持全局滚轮钩子");
        }
        return false;
    }
#endif
    if (!snapCoveMouseHook_)
    {
        if (error)
        {
            *error = QStringLiteral("滚轮钩子未初始化");
        }
        return false;
    }
    return snapCoveMouseHook_->install(std::move(handler), error);
}

void SnapCovePlatformService::uninstallWheelHook()
{
    if (snapCoveMouseHook_)
    {
        snapCoveMouseHook_->uninstall();
    }
}

bool SnapCovePlatformService::registerGlobalShortcut(const QString& actionId,
                                                     const QKeySequence& sequence, QString* error)
{
    return snapCoveHotkeys_->registerShortcut(actionId, sequence, error);
}

void SnapCovePlatformService::unregisterGlobalShortcut(const QString& actionId)
{
    snapCoveHotkeys_->unregisterShortcut(actionId);
}

void SnapCovePlatformService::setGlobalShortcutHandler(std::function<void(const QString&)> handler)
{
    snapCoveHotkeys_->setHandler(std::move(handler));
}

void SnapCovePlatformService::unregisterAllGlobalShortcuts()
{
    snapCoveHotkeys_->unregisterAll();
}

}
