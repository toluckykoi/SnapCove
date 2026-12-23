// @Author      ：幸运锦鲤
// @Time        : 2026-11-12
// @version     : C++
// @Update time : 2026-12-23
// @Description : Windows GDI 屏幕捕获后端实现

#include <snapcove/SnapCoveGdiCaptureBackend.h>

#include <snapcove/SnapCoveLog.h>
#include <snapcove/SnapCoveWindowDetector.h>

#include <QElapsedTimer>

#if defined(Q_OS_WIN)
#include <windows.h>
#endif

#include <cstring>
#include <limits>

namespace snapcove
{

namespace
{

#if defined(Q_OS_WIN)

void snapCoveForceOpaque(QImage* image)
{
    for (int y = 0; y < image->height(); ++y)
    {
        auto* pixels = reinterpret_cast<quint32*>(image->scanLine(y));
        for (int x = 0; x < image->width(); ++x)
        {
            pixels[x] |= 0xFF000000u;
        }
    }
}

SnapCoveScreenCaptureResult snapCoveCaptureOne(const SnapCoveScreenInfo& screen,
                                               const SnapCoveCaptureOptions& options)
{
    SnapCoveScreenCaptureResult result;
    result.screen = screen;
    result.backendId = QStringLiteral("GDI");

    QElapsedTimer timer;
    timer.start();

    const QRect rect = screen.geometryPx;
    if (rect.width() <= 0 || rect.height() <= 0)
    {
        result.error = QStringLiteral("无效的屏幕物理矩形");
        result.elapsedMs = timer.elapsed();
        return result;
    }

    HDC screenDc = GetDC(nullptr);
    if (!screenDc)
    {
        result.error = QStringLiteral("GetDC(nullptr) 失败");
        result.elapsedMs = timer.elapsed();
        return result;
    }

    HDC memoryDc = CreateCompatibleDC(screenDc);
    BITMAPINFO info{};
    info.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    info.bmiHeader.biWidth = rect.width();
    info.bmiHeader.biHeight = -rect.height();
    info.bmiHeader.biPlanes = 1;
    info.bmiHeader.biBitCount = 32;
    info.bmiHeader.biCompression = BI_RGB;

    void* bits = nullptr;
    HBITMAP bitmap = CreateDIBSection(screenDc, &info, DIB_RGB_COLORS, &bits, nullptr, 0);
    HGDIOBJ previous = nullptr;

    if (memoryDc && bitmap && bits)
    {
        previous = SelectObject(memoryDc, bitmap);
        const BOOL copied = BitBlt(memoryDc, 0, 0, rect.width(), rect.height(), screenDc, rect.x(),
                                   rect.y(), SRCCOPY);
        if (!copied)
        {
            result.error = QStringLiteral("BitBlt 失败，错误码 %1").arg(GetLastError());
        }
        else
        {
            if (options.includeCursor)
            {
                CURSORINFO cursorInfo{};
                cursorInfo.cbSize = sizeof(cursorInfo);
                if (GetCursorInfo(&cursorInfo) && (cursorInfo.flags & CURSOR_SHOWING) != 0)
                {
                    const QPoint local =
                        QPoint(cursorInfo.ptScreenPos.x, cursorInfo.ptScreenPos.y) - rect.topLeft();
                    DrawIconEx(memoryDc, local.x(), local.y(), cursorInfo.hCursor, 0, 0, 0, nullptr,
                               DI_NORMAL);
                }
            }

            QImage image(rect.size(), QImage::Format_ARGB32);
            if (image.isNull())
            {
                result.error = QStringLiteral("屏幕图像分配失败");
                SelectObject(memoryDc, previous);
                if (bitmap)
                {
                    DeleteObject(bitmap);
                }
                DeleteDC(memoryDc);
                ReleaseDC(nullptr, screenDc);
                result.elapsedMs = timer.elapsed();
                return result;
            }
            GdiFlush();
            const int lineBytes = rect.width() * 4;
            if (image.bytesPerLine() == lineBytes)
            {
                std::memcpy(image.bits(), bits, size_t(lineBytes) * size_t(rect.height()));
            }
            else
            {
                for (int y = 0; y < rect.height(); ++y)
                {
                    std::memcpy(image.scanLine(y),
                                static_cast<const BYTE*>(bits) + qsizetype(y) * lineBytes,
                                size_t(lineBytes));
                }
            }
            snapCoveForceOpaque(&image);
            image.setDevicePixelRatio(1.0);
            result.image = image;
        }

        SelectObject(memoryDc, previous);
    }
    else
    {
        result.error = QStringLiteral("创建 DIB 位图失败");
    }

    if (bitmap)
    {
        DeleteObject(bitmap);
    }
    if (memoryDc)
    {
        DeleteDC(memoryDc);
    }
    ReleaseDC(nullptr, screenDc);

    result.elapsedMs = timer.elapsed();
    return result;
}

#endif

}

QString SnapCoveGdiCaptureBackend::id() const
{
    return QStringLiteral("GDI");
}

int SnapCoveGdiCaptureBackend::priority() const
{
    return 50;
}

bool SnapCoveGdiCaptureBackend::isAvailable(QString* reason) const
{
#if defined(Q_OS_WIN)
    HDC screenDc = GetDC(nullptr);
    if (!screenDc)
    {
        if (reason)
        {
            *reason = QStringLiteral("无法获取屏幕 DC");
        }
        return false;
    }
    ReleaseDC(nullptr, screenDc);
    return true;
#else
    if (reason)
    {
        *reason = QStringLiteral("GDI 后端仅支持 Windows");
    }
    return false;
#endif
}

bool SnapCoveGdiCaptureBackend::prewarm(const QVector<SnapCoveScreenInfo>& screens, QString* error)
{
    Q_UNUSED(screens)
    Q_UNUSED(error)
    return true;
}

void SnapCoveGdiCaptureBackend::release() {}

void SnapCoveGdiCaptureBackend::invalidate() {}

QVector<SnapCoveScreenCaptureResult>
SnapCoveGdiCaptureBackend::captureScreens(const QVector<SnapCoveScreenInfo>& screens,
                                          const SnapCoveCaptureOptions& options)
{
    QVector<SnapCoveScreenCaptureResult> results;
    results.reserve(screens.size());

#if defined(Q_OS_WIN)
    for (const SnapCoveScreenInfo& screen : screens)
    {
        SnapCoveScreenCaptureResult result = snapCoveCaptureOne(screen, options);
        if (result.isOk())
        {
            SNAPCOVE_LOG_DEBUG(logcategory::Capture, QStringLiteral("GDI 捕获成功 %1 %2x%3 %4ms")
                                                         .arg(screen.name)
                                                         .arg(result.image.width())
                                                         .arg(result.image.height())
                                                         .arg(result.elapsedMs));
        }
        else
        {
            SNAPCOVE_LOG_WARN(logcategory::Capture,
                              QStringLiteral("GDI 捕获失败 %1: %2").arg(screen.name, result.error));
        }
        results.append(std::move(result));
    }
#else
    for (const SnapCoveScreenInfo& screen : screens)
    {
        SnapCoveScreenCaptureResult result;
        result.screen = screen;
        result.backendId = QStringLiteral("GDI");
        result.error = QStringLiteral("GDI 后端仅支持 Windows");
        results.append(std::move(result));
    }
#endif

    return results;
}

bool SnapCoveGdiCaptureBackend::supportsWindowCapture() const
{
#if defined(Q_OS_WIN)
    return true;
#else
    return false;
#endif
}

SnapCoveWindowCaptureResult
SnapCoveGdiCaptureBackend::captureWindow(quintptr nativeHandle,
                                         const SnapCoveCaptureOptions& options)
{
    SnapCoveWindowCaptureResult result;
    result.backendId = QStringLiteral("GDI-Window");

    QElapsedTimer timer;
    timer.start();

#if !defined(Q_OS_WIN)
    Q_UNUSED(nativeHandle)
    Q_UNUSED(options)
    result.error = QStringLiteral("GDI 后端仅支持 Windows");
    result.elapsedMs = timer.elapsed();
    return result;
#else
    Q_UNUSED(options)
    HWND hwnd = reinterpret_cast<HWND>(nativeHandle);
    if (!hwnd || !IsWindow(hwnd))
    {
        result.error = QStringLiteral("窗口句柄已失效");
        result.elapsedMs = timer.elapsed();
        return result;
    }
    if (IsIconic(hwnd))
    {
        result.error = QStringLiteral("窗口已最小化，无法采集窗口内容");
        result.elapsedMs = timer.elapsed();
        return result;
    }
    if (IsHungAppWindow(hwnd))
    {
        result.error = QStringLiteral("窗口无响应，跳过 PrintWindow 采集");
        result.elapsedMs = timer.elapsed();
        return result;
    }

    const QRect frame = SnapCoveWindowDetector::framePhysical(nativeHandle);
    if (frame.width() < 2 || frame.height() < 2)
    {
        result.error = QStringLiteral("窗口矩形无效");
        result.elapsedMs = timer.elapsed();
        return result;
    }
    result.framePhysical = frame;

    RECT windowRect{};
    if (!GetWindowRect(hwnd, &windowRect) || windowRect.right <= windowRect.left ||
        windowRect.bottom <= windowRect.top)
    {
        result.error = QStringLiteral("窗口矩形获取失败");
        result.elapsedMs = timer.elapsed();
        return result;
    }
    const qint64 windowWidth64 = qint64(windowRect.right) - qint64(windowRect.left);
    const qint64 windowHeight64 = qint64(windowRect.bottom) - qint64(windowRect.top);
    if (windowWidth64 < 2 || windowHeight64 < 2 ||
        windowWidth64 > std::numeric_limits<int>::max() ||
        windowHeight64 > std::numeric_limits<int>::max())
    {
        result.error = QStringLiteral("窗口矩形尺寸无效");
        result.elapsedMs = timer.elapsed();
        return result;
    }
    const int windowWidth = int(windowWidth64);
    const int windowHeight = int(windowHeight64);

    HDC windowDc = GetWindowDC(hwnd);
    if (!windowDc)
    {
        result.error = QStringLiteral("窗口 DC 获取失败");
        result.elapsedMs = timer.elapsed();
        return result;
    }
    HDC memoryDc = CreateCompatibleDC(windowDc);
    HBITMAP bitmap =
        memoryDc ? CreateCompatibleBitmap(windowDc, windowWidth, windowHeight) : nullptr;
    HGDIOBJ previous = (memoryDc && bitmap) ? SelectObject(memoryDc, bitmap) : nullptr;
    if (!memoryDc || !bitmap || !previous)
    {
        if (bitmap)
            DeleteObject(bitmap);
        if (memoryDc)
            DeleteDC(memoryDc);
        ReleaseDC(hwnd, windowDc);
        result.error = QStringLiteral("采集位图分配失败");
        result.elapsedMs = timer.elapsed();
        return result;
    }

    const BOOL printed = PrintWindow(hwnd, memoryDc, PW_RENDERFULLCONTENT);

    QImage image(windowWidth, windowHeight, QImage::Format_ARGB32_Premultiplied);
    SelectObject(memoryDc, previous);
    if (image.isNull())
    {
        DeleteObject(bitmap);
        DeleteDC(memoryDc);
        ReleaseDC(hwnd, windowDc);
        result.error = QStringLiteral("窗口图像分配失败");
        result.elapsedMs = timer.elapsed();
        return result;
    }
    if (printed)
    {
        BITMAPINFO info{};
        info.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
        info.bmiHeader.biWidth = windowWidth;
        info.bmiHeader.biHeight = -windowHeight;
        info.bmiHeader.biPlanes = 1;
        info.bmiHeader.biBitCount = 32;
        info.bmiHeader.biCompression = BI_RGB;
        const int lines =
            GetDIBits(memoryDc, bitmap, 0, windowHeight, image.bits(), &info, DIB_RGB_COLORS);
        if (lines != windowHeight)
        {
            result.error = QStringLiteral("窗口内容读取失败 (%1)").arg(lines);
        }
    }
    else
    {
        result.error = QStringLiteral("PrintWindow 采集失败");
    }

    DeleteObject(bitmap);
    DeleteDC(memoryDc);
    ReleaseDC(hwnd, windowDc);

    if (!result.error.isEmpty())
    {
        result.elapsedMs = timer.elapsed();
        return result;
    }

    snapCoveForceOpaque(&image);

    QRect crop(frame.left() - windowRect.left, frame.top() - windowRect.top, frame.width(),
               frame.height());
    crop = crop.intersected(QRect(0, 0, windowWidth, windowHeight));
    if (crop.isEmpty() || crop.size() != frame.size())
    {
        result.error = QStringLiteral("窗口帧超出可采集范围");
        result.elapsedMs = timer.elapsed();
        return result;
    }
    result.image = crop == image.rect() ? std::move(image) : image.copy(crop);
    result.elapsedMs = timer.elapsed();
    return result;
#endif
}

}
