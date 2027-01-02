// @Author      ：幸运锦鲤
// @Time        : 2026-12-05
// @version     : C++
// @Update time : 2026-12-23
// @Description : 窗口置顶层级设置实现

#include <snapcove/SnapCoveWindowLevel.h>

#if defined(Q_OS_WIN)
#include <windows.h>
#elif defined(Q_OS_MACOS)
#include <snapcove/SnapCoveMacSupport.h>
#elif defined(Q_OS_LINUX)
#include <snapcove/SnapCoveLinuxSession.h>
#include <snapcove/SnapCoveX11Support.h>
#endif

namespace snapcove
{

bool setWindowTopmost(quintptr nativeWindow, bool topmost)
{
    if (nativeWindow == 0)
    {
        return false;
    }

#if defined(Q_OS_WIN)
    const HWND hwnd = reinterpret_cast<HWND>(nativeWindow);
    if (!IsWindow(hwnd))
    {
        return false;
    }
    return SetWindowPos(hwnd, topmost ? HWND_TOPMOST : HWND_NOTOPMOST, 0, 0, 0, 0,
                        SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_SHOWWINDOW) != FALSE;
#elif defined(Q_OS_MACOS)
    const quintptr windowNumber = mac::windowNumberForNativeView(nativeWindow);
    if (windowNumber == 0)
    {
        return false;
    }
    const bool changed = topmost ? mac::setTopmostWindowLevel(windowNumber)
                                 : mac::setWindowLevel(windowNumber, 0);
    if (topmost)
    {
        mac::raiseWindow(windowNumber);
    }
    return changed;
#elif defined(Q_OS_LINUX)
    if (snapCoveIsWaylandSession())
    {
        return false;
    }
    return x11::setWindowAbove(nativeWindow, topmost);
#else
    Q_UNUSED(topmost)
    return false;
#endif
}

}
