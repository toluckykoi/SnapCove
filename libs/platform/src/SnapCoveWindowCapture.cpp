// @Author      ：幸运锦鲤
// @Time        : 2026-12-05
// @version     : C++
// @Update time : 2026-12-23
// @Description : 窗口鼠标捕获设置实现

#include <snapcove/SnapCoveWindowCapture.h>

#if defined(Q_OS_WIN)
#include <windows.h>
#endif

namespace snapcove
{

bool setWindowMouseCapture(quintptr nativeWindow, bool capture)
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
    if (capture)
    {
        SetCapture(hwnd);
        return GetCapture() == hwnd;
    }
    if (GetCapture() == hwnd)
    {
        ReleaseCapture();
    }
    return true;
#elif defined(Q_OS_MACOS) || defined(Q_OS_LINUX)
    Q_UNUSED(capture)
    return true;
#else
    Q_UNUSED(capture)
    return false;
#endif
}

}
