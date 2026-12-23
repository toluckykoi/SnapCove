// @Author      ：幸运锦鲤
// @Time        : 2026-11-17
// @version     : C++
// @Update time : 2026-12-23
// @Description : 长截图测试目标程序核心逻辑

#include <windows.h>
#include <shellapi.h>

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cwchar>
#include <string>

namespace
{

constexpr wchar_t kWindowClass[] = L"SnapCoveLongShotTargetWnd";
constexpr wchar_t kWindowTitle[] = L"SnapCoveLongShotTarget";

struct TargetState
{
    int pageWidth = 480;
    int viewportHeight = 400;
    int pageRows = 3000;
    int notchPx = 100;
    int windowX = 100;
    int windowY = 100;
    bool startBottom = false;

    int scrollTop = 0;
    int maxTop = 0;
    int lineheight = 20;
    bool animate = false;
    int animateMs = 4200;
    int ballX = 60;
    int ballDir = 1;
    ULONGLONG animStart = 0;

    HDC pageDc = nullptr;
    HBITMAP pageBitmap = nullptr;
    void* pageBits = nullptr;
    int pageStride = 0;
    HWND window = nullptr;
    std::wstring pageOutPath;
};

TargetState g_state;

void snapCoveTargetLog(const wchar_t* text)
{
    if (g_state.pageOutPath.empty())
    {
        return;
    }
    std::wstring logPath = g_state.pageOutPath + L".log";
    HANDLE file = CreateFileW(logPath.c_str(), FILE_APPEND_DATA, 0, nullptr, OPEN_ALWAYS,
                              FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE)
    {
        return;
    }
    wchar_t line[512];
    const int written = swprintf_s(line, L"[%u] %s\r\n", GetTickCount(), text);
    DWORD ignored = 0;
    WriteFile(file, line, DWORD(written) * sizeof(wchar_t), &ignored, nullptr);
    CloseHandle(file);
}

void snapCoveTargetRenderPage()
{
    const int width = g_state.pageWidth;
    const int rows = g_state.pageRows;
    const int lineheight = g_state.lineheight;

    BITMAPINFO info{};
    info.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    info.bmiHeader.biWidth = width;
    info.bmiHeader.biHeight = -rows;
    info.bmiHeader.biPlanes = 1;
    info.bmiHeader.biBitCount = 32;
    info.bmiHeader.biCompression = BI_RGB;

    HDC screen = GetDC(nullptr);
    g_state.pageDc = CreateCompatibleDC(screen);
    g_state.pageBitmap =
        CreateDIBSection(screen, &info, DIB_RGB_COLORS, &g_state.pageBits, nullptr, 0);
    ReleaseDC(nullptr, screen);
    if (!g_state.pageDc || !g_state.pageBitmap)
    {
        snapCoveTargetLog(L"CreateDIBSection failed");
        return;
    }
    BITMAP bitmap{};
    GetObjectW(g_state.pageBitmap, sizeof(BITMAP), &bitmap);
    g_state.pageStride = bitmap.bmWidthBytes;

    HDC memory = g_state.pageDc;
    SelectObject(memory, g_state.pageBitmap);

    RECT full{0, 0, width, rows};
    HBRUSH background = CreateSolidBrush(RGB(245, 245, 245));
    FillRect(memory, &full, background);
    DeleteObject(background);

    HFONT font = CreateFontW(-14, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                             OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                             FIXED_PITCH | FF_MODERN, L"Consolas");
    HGDIOBJ oldFont = SelectObject(memory, font);
    SetBkMode(memory, TRANSPARENT);

    for (int line = 0; line * lineheight < rows; ++line)
    {
        const int y = line * lineheight;
        wchar_t text[160];
        swprintf_s(text, L"Row %04d The quick brown fox jumps over the lazy dog %d", line,
                   (line * 13) % 997);
        SetTextColor(memory, RGB(10, 10, 10));
        TextOutW(memory, 8, y + 3, text, int(wcslen(text)));

        const int barX = 300 + (line * 37) % 150;
        HBRUSH bar = CreateSolidBrush(RGB(200 - (line * 61) % 160, 30, 30));
        RECT barRect{barX, y + 2, barX + 3, y + lineheight - 4};
        FillRect(memory, &barRect, bar);
        DeleteObject(bar);
    }

    SelectObject(memory, oldFont);
    DeleteObject(font);
    GdiFlush();

    auto* bytes = static_cast<unsigned char*>(g_state.pageBits);
    const int markerX = width - 6;
    for (int row = 0; row < rows; ++row)
    {
        unsigned char* pixel =
            bytes + size_t(row) * size_t(g_state.pageStride) + size_t(markerX) * 4;
        pixel[0] = unsigned char(row % 256);
        pixel[1] = unsigned char((row * 7) % 256);
        pixel[2] = unsigned char((row * 13) % 256);
        pixel[3] = 0xFF;
    }
}

bool snapCoveTargetWritePageRaw()
{
    if (g_state.pageOutPath.empty() || !g_state.pageBits)
    {
        return false;
    }
    HANDLE file = CreateFileW(g_state.pageOutPath.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS,
                              FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE)
    {
        snapCoveTargetLog(L"page raw create failed");
        return false;
    }
    char header[16];
    header[0] = 'S';
    header[1] = 'C';
    header[2] = 'L';
    header[3] = 'T';
    const int width = g_state.pageWidth;
    const int rows = g_state.pageRows;
    const int stride = g_state.pageStride;
    memcpy(header + 4, &width, 4);
    memcpy(header + 8, &rows, 4);
    memcpy(header + 12, &stride, 4);
    DWORD written = 0;
    WriteFile(file, header, 16, &written, nullptr);
    const DWORD bytes = DWORD(rows) * DWORD(stride);
    WriteFile(file, g_state.pageBits, bytes, &written, nullptr);
    CloseHandle(file);
    wchar_t log[256];
    swprintf_s(log, L"page raw written %ld bytes to %s", long(written),
               g_state.pageOutPath.c_str());
    snapCoveTargetLog(log);
    return written == bytes;
}

void snapCoveTargetUpdateTitle()
{
    wchar_t title[128];
    swprintf_s(title, L"%s top=%d max=%d", kWindowTitle, g_state.scrollTop, g_state.maxTop);
    SetWindowTextW(g_state.window, title);
}

void snapCoveTargetScrollTo(int top)
{
    if (top < 0)
    {
        top = 0;
    }
    if (top > g_state.maxTop)
    {
        top = g_state.maxTop;
    }
    if (top == g_state.scrollTop)
    {
        return;
    }
    g_state.scrollTop = top;
    snapCoveTargetUpdateTitle();
    if (g_state.window)
    {
        InvalidateRect(g_state.window, nullptr, FALSE);
        UpdateWindow(g_state.window);
    }
}

LRESULT CALLBACK snapCoveTargetWndProc(HWND window, UINT message, WPARAM wParam, LPARAM lParam)
{
    switch (message)
    {
    case WM_PAINT:
    {
        PAINTSTRUCT paint{};
        HDC dc = BeginPaint(window, &paint);
        if (g_state.pageDc)
        {
            BitBlt(dc, 0, 0, g_state.pageWidth, g_state.viewportHeight, g_state.pageDc, 0,
                   g_state.scrollTop, SRCCOPY);
        }
        if (g_state.animate)
        {
            const ULONGLONG elapsed = GetTickCount() - g_state.animStart;
            const int phase = int(elapsed / 1500) % 2;
            HBRUSH brush = CreateSolidBrush(RGB(20, 160, 90));
            HBRUSH oldBrush = (HBRUSH)SelectObject(dc, brush);
            HPEN pen = CreatePen(PS_SOLID, 2, RGB(240, 240, 240));
            HPEN oldPen = (HPEN)SelectObject(dc, pen);
            Ellipse(dc, g_state.ballX, 150, g_state.ballX + 60, 210);
            SelectObject(dc, oldBrush);
            DeleteObject(brush);
            SelectObject(dc, oldPen);
            DeleteObject(pen);
            if (phase == 1)
            {
                HBRUSH bar = CreateSolidBrush(RGB(200, 60, 60));
                RECT barRect{20, 240, g_state.pageWidth - 20, 250};
                FillRect(dc, &barRect, bar);
                DeleteObject(bar);
            }
        }
        EndPaint(window, &paint);
        return 0;
    }
    case WM_ERASEBKGND:
        return 1;
    case WM_MOUSEWHEEL:
    {
        const int delta = int(short(HIWORD(wParam)));
        const int notches = delta / WHEEL_DELTA;
        if (notches != 0)
        {
            snapCoveTargetScrollTo(g_state.scrollTop - notches * g_state.notchPx);
        }
        return 0;
    }
    case WM_VSCROLL:
    {
        switch (LOWORD(wParam))
        {
        case SB_LINEUP:
            snapCoveTargetScrollTo(g_state.scrollTop - g_state.notchPx);
            break;
        case SB_LINEDOWN:
            snapCoveTargetScrollTo(g_state.scrollTop + g_state.notchPx);
            break;
        case SB_PAGEUP:
            snapCoveTargetScrollTo(g_state.scrollTop - 4 * g_state.notchPx);
            break;
        case SB_PAGEDOWN:
            snapCoveTargetScrollTo(g_state.scrollTop + 4 * g_state.notchPx);
            break;
        case SB_TOP:
            snapCoveTargetScrollTo(0);
            break;
        case SB_BOTTOM:
            snapCoveTargetScrollTo(g_state.maxTop);
            break;
        default:
            break;
        }
        return 0;
    }
    case WM_TIMER:
        if (wParam == 1 && g_state.animate)
        {
            const ULONGLONG elapsed = GetTickCount() - g_state.animStart;
            if (elapsed > ULONGLONG(g_state.animateMs))
            {
                KillTimer(g_state.window, 1);
                PostQuitMessage(0);
                return 0;
            }
            const int phase = int(elapsed / 1500) % 2;
            if (phase == 0)
            {
                g_state.ballX += g_state.ballDir * 6;
                if (g_state.ballX > g_state.pageWidth - 90)
                {
                    g_state.ballDir = -1;
                }
                if (g_state.ballX < 40)
                {
                    g_state.ballDir = 1;
                }
            }
            InvalidateRect(g_state.window, nullptr, FALSE);
            UpdateWindow(g_state.window);
        }
        return 0;
    case WM_DESTROY:
        PostQuitMessage(0);
        return 0;
    default:
        return DefWindowProcW(window, message, wParam, lParam);
    }
}

}

int APIENTRY wWinMain(HINSTANCE instance, HINSTANCE, LPWSTR commandLine, int showCommand)
{
    (void)instance;
    (void)commandLine;
    (void)showCommand;
    SetProcessDPIAware();

    int argc = 0;
    LPWSTR* argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    if (argv)
    {
        for (int i = 1; i < argc; ++i)
        {
            const std::wstring arg = argv[i];
            auto next = [&]() -> const wchar_t* { return (i + 1 < argc) ? argv[i + 1] : nullptr; };
            if (arg == L"--page-out" && next())
            {
                g_state.pageOutPath = argv[++i];
            }
            else if (arg == L"--start-bottom")
            {
                g_state.startBottom = true;
            }
            else if (arg == L"--rows" && next())
            {
                g_state.pageRows = wcstol(argv[++i], nullptr, 10);
            }
            else if (arg == L"--notch-px" && next())
            {
                g_state.notchPx = wcstol(argv[++i], nullptr, 10);
            }
            else if (arg == L"--x" && next())
            {
                g_state.windowX = wcstol(argv[++i], nullptr, 10);
            }
            else if (arg == L"--y" && next())
            {
                g_state.windowY = wcstol(argv[++i], nullptr, 10);
            }
            else if (arg == L"--animate")
            {
                g_state.animate = true;
            }
            else if (arg == L"--animate-ms" && next())
            {
                g_state.animateMs = wcstol(argv[++i], nullptr, 10);
            }
        }
        LocalFree(argv);
    }
    g_state.maxTop = g_state.pageRows - g_state.viewportHeight;

    snapCoveTargetLog(L"target starting");
    snapCoveTargetRenderPage();
    if (!snapCoveTargetWritePageRaw())
    {
        snapCoveTargetLog(L"page raw write failed (continuing)");
    }

    WNDCLASSEXW windowClass{};
    windowClass.cbSize = sizeof(windowClass);
    windowClass.lpfnWndProc = snapCoveTargetWndProc;
    windowClass.hInstance = GetModuleHandleW(nullptr);
    windowClass.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    windowClass.hbrBackground = nullptr;
    windowClass.lpszClassName = kWindowClass;
    if (!RegisterClassExW(&windowClass))
    {
        snapCoveTargetLog(L"RegisterClassExW failed");
        return 1;
    }

    const DWORD windowStyle = WS_POPUP | WS_VISIBLE;
    RECT adjusted{0, 0, g_state.pageWidth, g_state.viewportHeight};
    AdjustWindowRect(&adjusted, windowStyle, FALSE);
    const int windowWidth = adjusted.right - adjusted.left;
    const int windowHeight = adjusted.bottom - adjusted.top;

    g_state.window = CreateWindowExW(0, kWindowClass, kWindowTitle, windowStyle, g_state.windowX,
                                     g_state.windowY, windowWidth, windowHeight, nullptr, nullptr,
                                     GetModuleHandleW(nullptr), nullptr);
    if (!g_state.window)
    {
        snapCoveTargetLog(L"CreateWindowExW failed");
        return 1;
    }

    g_state.scrollTop = g_state.startBottom ? g_state.maxTop : 0;
    ShowWindow(g_state.window, SW_SHOW);
    UpdateWindow(g_state.window);
    snapCoveTargetUpdateTitle();
    SetForegroundWindow(g_state.window);
    snapCoveTargetLog(g_state.startBottom ? L"shown at bottom" : L"shown at top");
    if (g_state.animate)
    {
        g_state.animStart = GetTickCount();
        SetTimer(g_state.window, 1, 33, nullptr);
    }

    MSG message;
    while (GetMessageW(&message, nullptr, 0, 0) > 0)
    {
        TranslateMessage(&message);
        DispatchMessageW(&message);
    }
    snapCoveTargetLog(L"target exiting");
    return 0;
}
