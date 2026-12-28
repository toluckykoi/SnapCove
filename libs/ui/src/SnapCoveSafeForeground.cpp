// @Author      ：幸运锦鲤
// @Time        : 2026-11-12
// @version     : C++
// @Update time : 2026-12-23
// @Description : 窗口安全置前实现

#include <snapcove/SnapCoveSafeForeground.h>

#include <QWidget>

#if defined(Q_OS_WIN)
#include <windows.h>
#elif defined(Q_OS_MACOS)
#include <snapcove/SnapCoveMacSupport.h>
#endif

namespace snapcove
{

namespace
{

#if defined(Q_OS_WIN)
bool snapCoveWindowResponsive(HWND window, UINT timeoutMs)
{
    if (!window)
    {
        return false;
    }
    if (IsHungAppWindow(window))
    {
        return false;
    }
    DWORD_PTR result = 0;
    return SendMessageTimeoutW(window, WM_NULL, 0, 0, SMTO_ABORTIFHUNG | SMTO_BLOCK, timeoutMs,
                               &result) != 0;
}
#endif

}

bool snapCoveBringToForeground(QWidget* window, QString* detail, bool topMost)
{
    if (!window)
    {
        if (detail)
        {
            *detail = QStringLiteral("窗口为空");
        }
        return false;
    }

#if defined(Q_OS_WIN)
    const HWND hwnd = reinterpret_cast<HWND>(window->winId());
    if (!hwnd)
    {
        if (detail)
        {
            *detail = QStringLiteral("窗口句柄无效");
        }
        return false;
    }

    SetWindowPos(hwnd, topMost ? HWND_TOPMOST : HWND_TOP, 0, 0, 0, 0,
                 SWP_NOMOVE | SWP_NOSIZE | SWP_SHOWWINDOW);
    if (GetForegroundWindow() == hwnd)
    {
        SetFocus(hwnd);
        return true;
    }

    const HWND foreground = GetForegroundWindow();
    const DWORD foregroundThread = foreground ? GetWindowThreadProcessId(foreground, nullptr) : 0;
    const DWORD currentThread = GetCurrentThreadId();

    bool activated = false;
    if (foregroundThread != 0 && foregroundThread != currentThread &&
        snapCoveWindowResponsive(foreground, 150))
    {
        if (AttachThreadInput(foregroundThread, currentThread, TRUE))
        {
            SetForegroundWindow(hwnd);
            BringWindowToTop(hwnd);
            AttachThreadInput(foregroundThread, currentThread, FALSE);
        }
        activated = GetForegroundWindow() == hwnd;
    }

    if (!activated)
    {
        BringWindowToTop(hwnd);
        SetForegroundWindow(hwnd);
        activated = GetForegroundWindow() == hwnd;
    }
    SetFocus(hwnd);
    window->activateWindow();

    if (!activated && detail)
    {
        *detail = QStringLiteral("系统拒绝把该窗口切到前台");
    }
    return activated;
#elif defined(Q_OS_MACOS)

    const quintptr windowNumber = mac::windowNumberForNativeView(quintptr(window->winId()));
    if (!windowNumber)
    {
        if (detail)
        {
            *detail = QStringLiteral("窗口句柄无效");
        }
        return false;
    }
    mac::bringApplicationToFront();
    if (topMost)
    {

        mac::setTopmostWindowLevel(windowNumber);
    }
    window->raise();
    window->activateWindow();
    window->setFocus(Qt::OtherFocusReason);
    return true;
#else
    Q_UNUSED(topMost);
    window->raise();
    window->activateWindow();
    window->setFocus(Qt::OtherFocusReason);
    Q_UNUSED(detail)
    return true;
#endif
}

}
