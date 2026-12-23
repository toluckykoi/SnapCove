// @Author      ：幸运锦鲤
// @Time        : 2026-11-30
// @version     : C++
// @Update time : 2026-12-23
// @Description : X11 屏幕捕获后端实现

#include <snapcove/SnapCoveX11CaptureBackend.h>

#include <snapcove/SnapCoveLog.h>
#include <snapcove/SnapCoveX11Support.h>

#include <QElapsedTimer>
#include <QMutexLocker>

#include <cstring>

#if !defined(Q_OS_LINUX)
#include <QRect>
#else

#include <X11/Xlib.h>
#include <X11/Xutil.h>
#include <X11/extensions/XShm.h>
#include <X11/extensions/Xcomposite.h>
#include <X11/extensions/Xfixes.h>

#include <sys/ipc.h>
#include <sys/shm.h>

#include <algorithm>
#include <memory>
#include <vector>

#endif

namespace snapcove
{

#if defined(Q_OS_LINUX)

namespace
{

void snapCoveArmX11Errors(Display* display)
{
    if (!display)
    {
        return;
    }
    snapcove::x11::installErrorHandler();
    snapcove::x11::clearLastErrorCode();
}

int snapCoveCollectX11Errors(Display* display)
{
    if (!display)
    {
        return 0;
    }
    XSync(display, False);
    return snapcove::x11::lastErrorCode();
}

bool snapCoveEnsureDisplay(Display** display, bool* shmAvailable, QString* error)
{
    if (*display)
    {
        return true;
    }
    if (!snapcove::x11::available())
    {
        if (error)
        {
            *error = QStringLiteral("无法连接 X11 显示");
        }
        return false;
    }
    *display = XOpenDisplay(nullptr);
    if (!*display)
    {
        if (error)
        {
            *error = QStringLiteral("无法连接 X11 显示");
        }
        return false;
    }
    x11::installErrorHandler();
    int major = 0;
    int minor = 0;
    int sharedPixmaps = 0;
    *shmAvailable = XShmQueryExtension(*display) != 0 &&
                    XShmQueryVersion(*display, &major, &minor, &sharedPixmaps);
    return true;
}

struct SnapCoveShmSlot
{
    XImage* image = nullptr;
    XShmSegmentInfo info{};
    int width = 0;
    int height = 0;
    quint64 stamp = 0;
};

constexpr int snapCoveMaxShmSlots = 4;

std::vector<SnapCoveShmSlot*>& snapCoveShmSlotPool()
{
    static std::vector<SnapCoveShmSlot*> slotPool;
    return slotPool;
}

quint64& snapCoveShmStamp()
{
    static quint64 stamp = 0;
    return stamp;
}

void snapCoveDestroyShmSlot(Display* display, SnapCoveShmSlot* slot)
{
    if (!slot)
    {
        return;
    }
    if (slot->image)
    {
        if (display && slot->info.shmaddr)
        {
            XShmDetach(display, &slot->info);
        }
        XDestroyImage(slot->image);
        slot->image = nullptr;
    }
    if (slot->info.shmaddr && slot->info.shmaddr != reinterpret_cast<char*>(-1))
    {
        shmdt(slot->info.shmaddr);
    }
    slot->info.shmaddr = nullptr;
    if (slot->info.shmid >= 0)
    {
        shmctl(slot->info.shmid, IPC_RMID, nullptr);
        slot->info.shmid = -1;
    }
    delete slot;
}

void snapCoveDestroyAllShmSlots(Display* display)
{
    auto& slotPool = snapCoveShmSlotPool();
    for (SnapCoveShmSlot* slot : slotPool)
    {
        snapCoveDestroyShmSlot(display, slot);
    }
    slotPool.clear();
}

SnapCoveShmSlot* snapCoveCreateShmSlot(Display* display, int width, int height)
{
    auto* slot = new SnapCoveShmSlot();
    slot->width = width;
    slot->height = height;
    slot->info.shmid = -1;
    slot->image =
        XShmCreateImage(display, DefaultVisual(display, DefaultScreen(display)),
                        quint32(DefaultDepth(display, DefaultScreen(display))), ZPixmap, nullptr,
                        &slot->info, unsigned(width), unsigned(height));
    if (!slot->image)
    {
        delete slot;
        return nullptr;
    }
    slot->info.shmid =
        shmget(IPC_PRIVATE, size_t(slot->image->bytes_per_line) * size_t(slot->image->height),
               IPC_CREAT | 0600);
    if (slot->info.shmid < 0)
    {
        XDestroyImage(slot->image);
        delete slot;
        return nullptr;
    }
    slot->info.shmaddr =
        slot->image->data = reinterpret_cast<char*>(shmat(slot->info.shmid, nullptr, 0));
    slot->info.readOnly = False;
    if (slot->info.shmaddr == reinterpret_cast<char*>(-1))
    {
        slot->info.shmaddr = nullptr;
        shmctl(slot->info.shmid, IPC_RMID, nullptr);
        XDestroyImage(slot->image);
        delete slot;
        return nullptr;
    }
    if (XShmAttach(display, &slot->info) == 0)
    {
        shmdt(slot->info.shmaddr);
        shmctl(slot->info.shmid, IPC_RMID, nullptr);
        slot->info.shmaddr = nullptr;
        XDestroyImage(slot->image);
        delete slot;
        return nullptr;
    }
    XSync(display, False);
    return slot;
}

SnapCoveShmSlot* snapCoveAcquireShmSlot(Display* display, int width, int height)
{
    auto& slotPool = snapCoveShmSlotPool();
    for (SnapCoveShmSlot* slot : slotPool)
    {
        if (slot->width == width && slot->height == height)
        {
            slot->stamp = ++snapCoveShmStamp();
            return slot;
        }
    }
    if (slotPool.size() >= size_t(snapCoveMaxShmSlots))
    {
        size_t oldest = 0;
        for (size_t i = 1; i < slotPool.size(); ++i)
        {
            if (slotPool[i]->stamp < slotPool[oldest]->stamp)
            {
                oldest = i;
            }
        }
        snapCoveDestroyShmSlot(display, slotPool[oldest]);
        slotPool.erase(slotPool.begin() + qsizetype(oldest));
    }
    SnapCoveShmSlot* slot = snapCoveCreateShmSlot(display, width, height);
    if (!slot)
    {
        return nullptr;
    }
    slot->stamp = ++snapCoveShmStamp();
    slotPool.push_back(slot);
    return slot;
}

int snapCoveChannelFromMask(quint32 mask, int* shift)
{
    if (mask == 0)
    {
        *shift = 0;
        return 0;
    }
    int s = 0;
    while (((mask >> s) & 1u) == 0)
    {
        ++s;
    }
    *shift = s;
    return int(mask >> s);
}

QImage snapCoveXImageToQImage(XImage* image, bool keepAlpha = false)
{
    if (!image)
    {
        return {};
    }
    const int width = image->width;
    const int height = image->height;
    if (width <= 0 || height <= 0)
    {
        return {};
    }

    QImage result(width, height, keepAlpha ? QImage::Format_ARGB32 : QImage::Format_RGB32);
    if (result.isNull())
    {
        return {};
    }

    int redShift = 0;
    int greenShift = 0;
    int blueShift = 0;
    const int redMax = std::max(1, snapCoveChannelFromMask(quint32(image->red_mask), &redShift));
    const int greenMax =
        std::max(1, snapCoveChannelFromMask(quint32(image->green_mask), &greenShift));
    const int blueMax = std::max(1, snapCoveChannelFromMask(quint32(image->blue_mask), &blueShift));

    const bool fastPath = image->bits_per_pixel == 32 && image->byte_order == LSBFirst;

    const bool standardRgb = fastPath && quint32(image->red_mask) == 0x00ff0000u &&
                             quint32(image->green_mask) == 0x0000ff00u &&
                             quint32(image->blue_mask) == 0x000000ffu;
    if (standardRgb)
    {
        for (int y = 0; y < height; ++y)
        {
            const auto* src =
                reinterpret_cast<const quint32*>(image->data + y * image->bytes_per_line);
            auto* dst = reinterpret_cast<QRgb*>(result.scanLine(y));
            for (int x = 0; x < width; ++x)
            {
                dst[x] = keepAlpha ? src[x] : (0xff000000u | (src[x] & 0x00ffffffu));
            }
        }
    }
    for (int y = 0; y < height && !standardRgb; ++y)
    {
        auto* dst = reinterpret_cast<QRgb*>(result.scanLine(y));
        if (fastPath)
        {
            const auto* src =
                reinterpret_cast<const quint32*>(image->data + y * image->bytes_per_line);
            for (int x = 0; x < width; ++x)
            {
                const quint32 pixel = src[x];
                const int red = (redMax == 255)
                                    ? int(((pixel & image->red_mask) >> redShift))
                                    : int(((pixel & image->red_mask) >> redShift) * 255 / redMax);
                const int green =
                    (greenMax == 255)
                        ? int(((pixel & image->green_mask) >> greenShift))
                        : int(((pixel & image->green_mask) >> greenShift) * 255 / greenMax);
                const int blue =
                    (blueMax == 255)
                        ? int(((pixel & image->blue_mask) >> blueShift))
                        : int(((pixel & image->blue_mask) >> blueShift) * 255 / blueMax);
                const int alpha =
                    (keepAlpha && image->depth == 32) ? int((pixel >> 24) & 0xffu) : 255;
                dst[x] = qRgba(red, green, blue, alpha);
            }
        }
        else
        {
            for (int x = 0; x < width; ++x)
            {
                const unsigned long pixel = XGetPixel(image, x, y);
                const int red = int(((pixel & image->red_mask) >> redShift) * 255 / redMax);
                const int green = int(((pixel & image->green_mask) >> greenShift) * 255 / greenMax);
                const int blue = int(((pixel & image->blue_mask) >> blueShift) * 255 / blueMax);
                const int alpha =
                    (keepAlpha && image->depth == 32) ? int((pixel >> 24) & 0xffu) : 255;
                dst[x] = qRgba(red, green, blue, alpha);
            }
        }
    }
    result.setDevicePixelRatio(1.0);
    return result;
}

QImage snapCoveGrabRootRegion(Display* display, const QRect& region, bool useShm, QString* error)
{
    if (region.isEmpty())
    {
        if (error)
        {
            *error = QStringLiteral("无效的屏幕物理矩形");
        }
        return {};
    }
    const Window root = DefaultRootWindow(display);
    XImage* image = nullptr;
    if (useShm)
    {
        SnapCoveShmSlot* slot = snapCoveAcquireShmSlot(display, region.width(), region.height());
        if (slot)
        {
            snapCoveArmX11Errors(display);
            const Status shmStatus = XShmGetImage(display, root, slot->image, region.x(),
                                                 region.y(), AllPlanes);
            const int shmError = snapCoveCollectX11Errors(display);
            if (shmStatus != 0 && shmError == 0)
            {
                QImage converted = snapCoveXImageToQImage(slot->image);
                if (converted.isNull() && error)
                {
                    *error = QStringLiteral("屏幕图像转换失败");
                }
                return converted;
            }
            auto& slotPool = snapCoveShmSlotPool();
            for (size_t i = 0; i < slotPool.size(); ++i)
            {
                if (slotPool[i] == slot)
                {
                    slotPool.erase(slotPool.begin() + qsizetype(i));
                    break;
                }
            }
            snapCoveDestroyShmSlot(display, slot);
        }
    }
    if (!image)
    {
        snapCoveArmX11Errors(display);
        image = XGetImage(display, root, region.x(), region.y(), unsigned(region.width()),
                          unsigned(region.height()), AllPlanes, ZPixmap);
        if (snapCoveCollectX11Errors(display) != 0 && image)
        {
            XDestroyImage(image);
            image = nullptr;
        }
    }
    if (!image)
    {
        if (error)
        {
            *error = QStringLiteral("XGetImage 抓屏失败（窗口/根窗口不可读）");
        }
        return {};
    }
    QImage converted = snapCoveXImageToQImage(image);
    XDestroyImage(image);
    if (converted.isNull() && error)
    {
        *error = QStringLiteral("屏幕图像转换失败");
    }
    return converted;
}

void snapCoveBlendCursor(Display* display, QImage* image, const QRect& region)
{
    if (!image || image->isNull() || region.isEmpty())
    {
        return;
    }
    snapCoveArmX11Errors(display);
    XFixesCursorImage* cursor = XFixesGetCursorImage(display);
    if (snapCoveCollectX11Errors(display) != 0 && cursor)
    {
        XFree(cursor);
        cursor = nullptr;
    }
    if (!cursor)
    {
        return;
    }
    const int originX = cursor->x - cursor->xhot - region.x();
    const int originY = cursor->y - cursor->yhot - region.y();
    for (int y = 0; y < cursor->height; ++y)
    {
        const int targetY = originY + y;
        if (targetY < 0 || targetY >= image->height())
        {
            continue;
        }
        auto* dst = reinterpret_cast<QRgb*>(image->scanLine(targetY));
        for (int x = 0; x < cursor->width; ++x)
        {
            const int targetX = originX + x;
            if (targetX < 0 || targetX >= image->width())
            {
                continue;
            }
            const unsigned long pixel = cursor->pixels[y * cursor->width + x];
            const int alpha = int((pixel >> 24) & 0xFF);
            if (alpha == 0)
            {
                continue;
            }
            const int srcR = int((pixel >> 16) & 0xFF);
            const int srcG = int((pixel >> 8) & 0xFF);
            const int srcB = int(pixel & 0xFF);
            const QRgb old = dst[targetX];
            const int inv = 255 - alpha;
            const int r = std::min(255, srcR + (qRed(old) * inv) / 255);
            const int g = std::min(255, srcG + (qGreen(old) * inv) / 255);
            const int b = std::min(255, srcB + (qBlue(old) * inv) / 255);
            dst[targetX] = qRgb(r, g, b);
        }
    }
    XFree(cursor);
}

QRect snapCoveOpaqueBounds(const QImage& image)
{
    const int width = image.width();
    const int height = image.height();
    int left = width;
    int top = height;
    int right = -1;
    int bottom = -1;
    for (int y = 0; y < height; ++y)
    {
        const auto* line = reinterpret_cast<const QRgb*>(image.constScanLine(y));
        for (int x = 0; x < width; ++x)
        {
            if (qAlpha(line[x]) == 0)
            {
                continue;
            }
            left = std::min(left, x);
            right = std::max(right, x);
            top = std::min(top, y);
            bottom = std::max(bottom, y);
        }
    }
    if (right < left || bottom < top)
    {
        return {};
    }
    return QRect(left, top, right - left + 1, bottom - top + 1);
}

QImage snapCoveGrabWindowImage(Display* display, Window window, QRect* contentBounds,
                               QString* error)
{
    XWindowAttributes attributes{};
    snapCoveArmX11Errors(display);
    const Status attributeStatus = XGetWindowAttributes(display, window, &attributes);
    if (attributeStatus == 0 || snapCoveCollectX11Errors(display) != 0)
    {
        if (error)
        {
            *error = QStringLiteral("窗口句柄已失效或已被销毁");
        }
        return {};
    }
    if (attributes.map_state != IsViewable || attributes.width < 2 || attributes.height < 2)
    {
        if (error)
        {
            *error = QStringLiteral("窗口已最小化或不可见，无法采集窗口内容");
        }
        return {};
    }

    XImage* image = nullptr;
    Pixmap pixmap = None;
    int compositeEventBase = 0;
    int compositeErrorBase = 0;
    if (XCompositeQueryExtension(display, &compositeEventBase, &compositeErrorBase))
    {
        snapCoveArmX11Errors(display);
        pixmap = XCompositeNameWindowPixmap(display, window);
        if (snapCoveCollectX11Errors(display) != 0)
        {
            pixmap = None;
        }
        if (pixmap != None)
        {
            snapCoveArmX11Errors(display);
            image = XGetImage(display, pixmap, 0, 0, unsigned(attributes.width),
                              unsigned(attributes.height), AllPlanes, ZPixmap);
            if (snapCoveCollectX11Errors(display) != 0 && image)
            {
                XDestroyImage(image);
                image = nullptr;
            }
            XFreePixmap(display, pixmap);
        }
    }
    if (!image)
    {

        snapCoveArmX11Errors(display);
        image = XGetImage(display, window, 0, 0, unsigned(attributes.width),
                          unsigned(attributes.height), AllPlanes, ZPixmap);
        if (snapCoveCollectX11Errors(display) != 0 && image)
        {
            XDestroyImage(image);
            image = nullptr;
        }
    }
    if (!image)
    {
        if (error)
        {
            *error = QStringLiteral("窗口内容采集失败（窗口不可读或未重定向）");
        }
        return {};
    }

    if (image->red_mask == 0 && image->green_mask == 0 && image->blue_mask == 0 &&
        attributes.visual)
    {
        image->red_mask = attributes.visual->red_mask;
        image->green_mask = attributes.visual->green_mask;
        image->blue_mask = attributes.visual->blue_mask;
    }

    const bool alphaVisual = attributes.depth == 32;
    QImage converted = snapCoveXImageToQImage(image, alphaVisual);
    XDestroyImage(image);
    if (converted.isNull())
    {
        if (error)
        {
            *error = QStringLiteral("窗口图像转换失败");
        }
        return {};
    }
    if (alphaVisual)
    {
        const QRect bounds = snapCoveOpaqueBounds(converted);

        const bool safeToCrop = bounds.isValid() && bounds.width() >= converted.width() / 4 &&
                                bounds.height() >= converted.height() / 4 &&
                                bounds != converted.rect();
        if (safeToCrop)
        {
            converted = converted.copy(bounds);
            if (contentBounds)
            {
                *contentBounds = bounds;
            }
        }
        converted = converted.convertToFormat(QImage::Format_RGB32);
    }
    return converted;
}

}

#endif

SnapCoveX11CaptureBackend::~SnapCoveX11CaptureBackend()
{
    release();
}

QString SnapCoveX11CaptureBackend::id() const
{
    return QStringLiteral("X11");
}

int SnapCoveX11CaptureBackend::priority() const
{
    return 50;
}

bool SnapCoveX11CaptureBackend::isAvailable(QString* reason) const
{
#if defined(Q_OS_LINUX)
    if (!snapcove::x11::available())
    {
        if (reason)
        {
            *reason = QStringLiteral("非 X11 会话或无法连接显示");
        }
        return false;
    }
    return true;
#else
    if (reason)
    {
        *reason = QStringLiteral("X11 后端仅支持 Linux");
    }
    return false;
#endif
}

bool SnapCoveX11CaptureBackend::prewarm(const QVector<SnapCoveScreenInfo>& screens, QString* error)
{
    Q_UNUSED(screens)
#if defined(Q_OS_LINUX)
    QMutexLocker locker(&snapCoveMutex_);
    return snapCoveEnsureDisplay(&snapCoveDisplay_, &snapCoveShmAvailable_, error);
#else
    Q_UNUSED(error)
    return true;
#endif
}

void SnapCoveX11CaptureBackend::release()
{
#if defined(Q_OS_LINUX)
    QMutexLocker locker(&snapCoveMutex_);
    if (snapCoveDisplay_)
    {
        snapCoveDestroyAllShmSlots(snapCoveDisplay_);
        XCloseDisplay(snapCoveDisplay_);
        snapCoveDisplay_ = nullptr;
    }
    snapCoveShmAvailable_ = false;
#endif
}

void SnapCoveX11CaptureBackend::invalidate()
{
#if defined(Q_OS_LINUX)
    QMutexLocker locker(&snapCoveMutex_);
    snapCoveDestroyAllShmSlots(snapCoveDisplay_);
#endif
}

QVector<SnapCoveScreenCaptureResult>
SnapCoveX11CaptureBackend::captureScreens(const QVector<SnapCoveScreenInfo>& screens,
                                          const SnapCoveCaptureOptions& options)
{
    QVector<SnapCoveScreenCaptureResult> results;
    results.reserve(screens.size());

#if !defined(Q_OS_LINUX)
    Q_UNUSED(options)
    for (const SnapCoveScreenInfo& screen : screens)
    {
        SnapCoveScreenCaptureResult result;
        result.screen = screen;
        result.backendId = QStringLiteral("X11");
        result.error = QStringLiteral("X11 后端仅支持 Linux");
        results.append(std::move(result));
    }
    return results;
#else
    QMutexLocker locker(&snapCoveMutex_);
    QString displayError;
    if (!snapCoveEnsureDisplay(&snapCoveDisplay_, &snapCoveShmAvailable_, &displayError))
    {
        for (const SnapCoveScreenInfo& screen : screens)
        {
            SnapCoveScreenCaptureResult result;
            result.screen = screen;
            result.backendId = QStringLiteral("X11");
            result.error = displayError;
            results.append(std::move(result));
        }
        return results;
    }

    for (const SnapCoveScreenInfo& screen : screens)
    {
        QElapsedTimer timer;
        timer.start();
        SnapCoveScreenCaptureResult result;
        result.screen = screen;
        result.backendId = QStringLiteral("X11");

        const QImage image = snapCoveGrabRootRegion(snapCoveDisplay_, screen.geometryPx,
                                                    snapCoveShmAvailable_, &result.error);
        if (!image.isNull())
        {
            result.image = image;
            if (options.includeCursor)
            {
                snapCoveBlendCursor(snapCoveDisplay_, &result.image, screen.geometryPx);
            }
            SNAPCOVE_LOG_DEBUG(logcategory::Capture, QStringLiteral("X11 捕获成功 %1 %2x%3 %4ms")
                                                         .arg(screen.name)
                                                         .arg(result.image.width())
                                                         .arg(result.image.height())
                                                         .arg(timer.elapsed()));
        }
        else
        {
            SNAPCOVE_LOG_WARN(logcategory::Capture,
                              QStringLiteral("X11 捕获失败 %1: %2").arg(screen.name, result.error));
        }
        result.elapsedMs = timer.elapsed();
        results.append(std::move(result));
    }
    return results;
#endif
}

bool SnapCoveX11CaptureBackend::supportsWindowCapture() const
{
#if defined(Q_OS_LINUX)
    return true;
#else
    return false;
#endif
}

SnapCoveWindowCaptureResult
SnapCoveX11CaptureBackend::captureWindow(quintptr nativeHandle,
                                         const SnapCoveCaptureOptions& options)
{
    Q_UNUSED(options)
    SnapCoveWindowCaptureResult result;
    result.backendId = QStringLiteral("X11-Window");
    QElapsedTimer timer;
    timer.start();

#if !defined(Q_OS_LINUX)
    Q_UNUSED(nativeHandle)
    result.error = QStringLiteral("X11 后端仅支持 Linux");
    result.elapsedMs = timer.elapsed();
    return result;
#else
    QMutexLocker locker(&snapCoveMutex_);
    QString displayError;
    if (!snapCoveEnsureDisplay(&snapCoveDisplay_, &snapCoveShmAvailable_, &displayError))
    {
        result.error = displayError;
        result.elapsedMs = timer.elapsed();
        return result;
    }
    const QRect frame = snapcove::x11::clientRect(nativeHandle);
    if (frame.width() < 2 || frame.height() < 2)
    {
        result.error = QStringLiteral("窗口矩形无效");
        result.elapsedMs = timer.elapsed();
        return result;
    }
    result.framePhysical = frame;
    QRect contentBounds;
    result.image = snapCoveGrabWindowImage(snapCoveDisplay_, Window(nativeHandle), &contentBounds,
                                           &result.error);
    if (!result.image.isNull())
    {
        if (contentBounds.isValid())
        {

            result.framePhysical =
                QRect(frame.topLeft() + contentBounds.topLeft(), result.image.size());
        }
        else
        {

            result.framePhysical.setSize(result.image.size());

            const QRect content = snapcove::x11::contentRect(nativeHandle);
            if (content.isValid() && content.topLeft() != frame.topLeft())
            {
                const QRect local =
                    content.translated(-frame.topLeft()).intersected(result.image.rect());
                if (local.width() >= 2 && local.height() >= 2 &&
                    local.size() != result.image.size())
                {
                    result.image = result.image.copy(local);
                    result.framePhysical = QRect(frame.topLeft() + local.topLeft(), local.size());
                }
            }
        }
    }
    result.elapsedMs = timer.elapsed();
    return result;
#endif
}

}
