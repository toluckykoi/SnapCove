// @Author      ：幸运锦鲤
// @Time        : 2026-12-01
// @version     : Objective-C++
// @Update time : 2026-12-23
// @Description : macOS 屏幕捕获后端实现

#include <snapcove/SnapCoveMacCaptureBackend.h>

#include <snapcove/SnapCoveLog.h>
#include <snapcove/SnapCoveMacSupport.h>

#include <QElapsedTimer>
#include <QMutex>
#include <QMutexLocker>
#include <QPainter>

#if defined(Q_OS_MACOS)

#import <ApplicationServices/ApplicationServices.h>
#import <Cocoa/Cocoa.h>
#import <CoreGraphics/CoreGraphics.h>

#if __has_include(<ScreenCaptureKit/ScreenCaptureKit.h>)
#    import <ScreenCaptureKit/ScreenCaptureKit.h>
#    define SNAPCOVE_HAVE_SCK 1
#else
#    define SNAPCOVE_HAVE_SCK 0
#endif


#if SNAPCOVE_HAVE_SCK && defined(MAC_OS_VERSION_14_0)
#    define SNAPCOVE_HAVE_SCK_SCREENSHOT 1
#else
#    define SNAPCOVE_HAVE_SCK_SCREENSHOT 0
#endif

#include <algorithm>

namespace snapcove {

namespace {


#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wdeprecated-declarations"


QImage snapCoveImageFromCGImage(CGImageRef image)
{
    if (!image) {
        return {};
    }
    const size_t width = CGImageGetWidth(image);
    const size_t height = CGImageGetHeight(image);
    if (width == 0 || height == 0 || width > size_t(20000) || height > size_t(20000)) {
        return {};
    }
    QImage result(int(width), int(height), QImage::Format_RGB32);
    if (result.isNull()) {
        return {};
    }
    CGColorSpaceRef colorSpace = CGColorSpaceCreateWithName(kCGColorSpaceSRGB);
    CGContextRef context = CGBitmapContextCreate(result.bits(),
                                                 width,
                                                 height,
                                                 8,
                                                 size_t(result.bytesPerLine()),
                                                 colorSpace,
                                                 kCGImageAlphaNoneSkipFirst
                                                     | kCGBitmapByteOrder32Little);
    if (colorSpace) {
        CGColorSpaceRelease(colorSpace);
    }
    if (!context) {
        return {};
    }
    CGContextSetBlendMode(context, kCGBlendModeCopy);
    CGContextDrawImage(context, CGRectMake(0, 0, CGFloat(width), CGFloat(height)), image);
    CGContextRelease(context);
    result.setDevicePixelRatio(1.0);
    return result;
}


QImage snapCoveImageWithAlphaFromCGImage(CGImageRef image)
{
    if (!image) {
        return {};
    }
    const size_t width = CGImageGetWidth(image);
    const size_t height = CGImageGetHeight(image);
    if (width == 0 || height == 0) {
        return {};
    }
    QImage result(int(width), int(height), QImage::Format_ARGB32_Premultiplied);
    if (result.isNull()) {
        return {};
    }
    result.fill(Qt::transparent);
    CGColorSpaceRef colorSpace = CGColorSpaceCreateWithName(kCGColorSpaceSRGB);
    CGContextRef context = CGBitmapContextCreate(result.bits(),
                                                 width,
                                                 height,
                                                 8,
                                                 size_t(result.bytesPerLine()),
                                                 colorSpace,
                                                 kCGImageAlphaPremultipliedFirst
                                                     | kCGBitmapByteOrder32Little);
    if (colorSpace) {
        CGColorSpaceRelease(colorSpace);
    }
    if (!context) {
        return {};
    }
    CGContextSetBlendMode(context, kCGBlendModeCopy);
    CGContextDrawImage(context, CGRectMake(0, 0, CGFloat(width), CGFloat(height)), image);
    CGContextRelease(context);
    return result;
}


void snapCoveDrawCursor(QImage* image, const QRect& screenRectPx, qreal dpr)
{
    if (!image || image->isNull()) {
        return;
    }
    const QPoint localPx = mac::cursorPosition() - screenRectPx.topLeft();
    if (!QRect(QPoint(0, 0), image->size()).contains(localPx)) {
        return;
    }
    NSCursor* cursor = [NSCursor currentSystemCursor];
    NSImage* cursorImage = cursor ? cursor.image : nil;
    if (!cursorImage) {
        return;
    }
    const NSSize sizePoints = cursorImage.size;
    if (sizePoints.width <= 0.0 || sizePoints.height <= 0.0) {
        return;
    }
    NSRect proposedRect = NSMakeRect(0, 0, sizePoints.width, sizePoints.height);
    CGImageRef cursorCG = [cursorImage CGImageForProposedRect:&proposedRect
                                                      context:nil
                                                        hints:nil];
    if (!cursorCG) {
        return;
    }
    const QImage cursorPixels = snapCoveImageWithAlphaFromCGImage(cursorCG);
    if (cursorPixels.isNull()) {
        return;
    }

    const qreal scale = dpr > 0.0 ? dpr : 1.0;
    const NSPoint hotSpot = cursor.hotSpot;
    const QPointF target(localPx.x() - hotSpot.x * scale, localPx.y() - hotSpot.y * scale);
    const QSizeF targetSize(sizePoints.width * scale, sizePoints.height * scale);

    QPainter painter(image);
    painter.setRenderHint(QPainter::SmoothPixmapTransform, true);
    painter.drawImage(QRectF(target, targetSize), cursorPixels);
}

CGImageRef snapCoveCaptureDisplayWithCG(CGDirectDisplayID displayId, const QRect& rectPx)
{
    if (rectPx.isEmpty()) {
        return nullptr;
    }


    const QRect dipRect = mac::physicalToDip(rectPx);
    const CGRect displayDip = CGDisplayBounds(displayId);
    const CGRect localDip = CGRectMake(CGFloat(dipRect.x()) - displayDip.origin.x,
                                       CGFloat(dipRect.y()) - displayDip.origin.y,
                                       CGFloat(dipRect.width()),
                                       CGFloat(dipRect.height()));
    return CGDisplayCreateImageForRect(displayId, localDip);
}

#if SNAPCOVE_HAVE_SCK_SCREENSHOT
CGImageRef snapCoveCaptureDisplayWithSck(CGDirectDisplayID displayId,
                                         int widthPx,
                                         int heightPx,
                                         bool includeCursor,
                                         int timeoutMs,
                                         QString* error)
{
    __block CGImageRef captured = nullptr;
    __block QString failure;

    dispatch_semaphore_t semaphore = dispatch_semaphore_create(0);
    [SCShareableContent
        getShareableContentExcludingDesktopWindows:NO
                               onScreenWindowsOnly:YES
                                 completionHandler:^(SCShareableContent* content, NSError* err) {
                                     if (err || !content) {
                                         failure = QStringLiteral(
                                             "获取可共享内容失败: %1")
                                                       .arg(err ? QString::fromNSString(
                                                                      err.localizedDescription)
                                                                : QStringLiteral("空结果"));
                                         dispatch_semaphore_signal(semaphore);
                                         return;
                                     }
                                     SCDisplay* target = nil;
                                     for (SCDisplay* display in content.displays) {
                                         if (display.displayID == displayId) {
                                             target = display;
                                             break;
                                         }
                                     }
                                     if (!target) {
                                         failure =
                                             QStringLiteral("ScreenCaptureKit 未找到目标显示器");
                                         dispatch_semaphore_signal(semaphore);
                                         return;
                                     }
                                     SCContentFilter* filter =
                                         [[SCContentFilter alloc] initWithDisplay:target
                                                                 excludingWindows:@[]];
                                     SCStreamConfiguration* configuration =
                                         [[SCStreamConfiguration alloc] init];
                                     configuration.width = size_t(widthPx);
                                     configuration.height = size_t(heightPx);
                                     configuration.showsCursor = includeCursor ? YES : NO;
                                     configuration.capturesAudio = NO;
                                     [SCScreenshotManager
                                         captureImageWithFilter:filter
                                                  configuration:configuration
                                              completionHandler:^(CGImageRef image,
                                                                  NSError* captureError) {
                                                  if (captureError || !image) {
                                                      failure = QStringLiteral(
                                                          "ScreenCaptureKit 抓图失败: %1")
                                                                    .arg(captureError
                                                                             ? QString::fromNSString(
                                                                                   captureError
                                                                                       .localizedDescription)
                                                                             : QStringLiteral(
                                                                                   "空图像"));
                                                  } else {
                                                      captured = CGImageRetain(image);
                                                  }
                                                  dispatch_semaphore_signal(semaphore);
                                              }];
                                 }];

    const int64_t waitMs = int64_t(std::max(200, timeoutMs));
    const long waited = dispatch_semaphore_wait(
        semaphore, dispatch_time(DISPATCH_TIME_NOW, waitMs * NSEC_PER_MSEC));
    if (waited != 0) {
        if (error) {
            *error = QStringLiteral("ScreenCaptureKit 抓图超时 (%1ms)").arg(waitMs);
        }
        return nullptr;
    }
    if (!failure.isEmpty()) {
        if (error) {
            *error = failure;
        }
        return nullptr;
    }
    return captured;
}
#endif

CGImageRef snapCoveCaptureWindowWithCG(CGWindowID windowId)
{
    return CGWindowListCreateImage(CGRectNull,
                                   kCGWindowListOptionIncludingWindow,
                                   windowId,
                                   kCGWindowImageBoundsIgnoreFraming
                                       | kCGWindowImageBestResolution);
}

#pragma clang diagnostic pop

}

class SnapCoveMacCaptureBackend::Impl
{
public:
    mutable QMutex snapCoveMutex;
    bool snapCovePrewarmed = false;
    QString snapCoveLastReason;
};

SnapCoveMacCaptureBackend::SnapCoveMacCaptureBackend()
    : snapCoveImpl_(std::make_unique<Impl>())
{
}

SnapCoveMacCaptureBackend::~SnapCoveMacCaptureBackend() = default;

QString SnapCoveMacCaptureBackend::id() const
{
    return QStringLiteral("ScreenCaptureKit");
}

int SnapCoveMacCaptureBackend::priority() const
{

    return 100;
}

bool SnapCoveMacCaptureBackend::isAvailable(QString* reason) const
{
    if (!mac::screenCaptureAuthorized()) {
        if (reason) {
            *reason = QStringLiteral("未授予屏幕录制权限（系统设置 → 隐私与安全性 → 屏幕录制）");
        }
        return false;
    }
    return true;
}

bool SnapCoveMacCaptureBackend::prewarm(const QVector<SnapCoveScreenInfo>& screens, QString* error)
{
    Q_UNUSED(error)
    if (screens.isEmpty()) {
        return true;
    }
    QMutexLocker locker(&snapCoveImpl_->snapCoveMutex);
    if (snapCoveImpl_->snapCovePrewarmed) {
        return true;
    }

    const QRect probe = screens.first().geometryPx;
    if (probe.isEmpty()) {
        return true;
    }
    CGImageRef image = snapCoveCaptureDisplayWithCG(CGDirectDisplayID(screens.first().nativeHandle),
                                                    QRect(probe.topLeft(), QSize(1, 1)));
    if (image) {
        CGImageRelease(image);
        snapCoveImpl_->snapCovePrewarmed = true;
        return true;
    }
    SNAPCOVE_LOG_WARN(logcategory::Capture,
                      QStringLiteral("macOS 采集预热未取到图像，可能是权限未生效"));
    return true;
}

void SnapCoveMacCaptureBackend::release()
{
    QMutexLocker locker(&snapCoveImpl_->snapCoveMutex);
    snapCoveImpl_->snapCovePrewarmed = false;
}

void SnapCoveMacCaptureBackend::invalidate()
{
    QMutexLocker locker(&snapCoveImpl_->snapCoveMutex);
    snapCoveImpl_->snapCovePrewarmed = false;
}

QVector<SnapCoveScreenCaptureResult> SnapCoveMacCaptureBackend::captureScreens(
    const QVector<SnapCoveScreenInfo>& screens, const SnapCoveCaptureOptions& options)
{
    QVector<SnapCoveScreenCaptureResult> results;
    results.reserve(screens.size());

    for (const SnapCoveScreenInfo& screen : screens) {
        SnapCoveScreenCaptureResult result;
        result.screen = screen;
        result.backendId = QStringLiteral("ScreenCaptureKit");

        QElapsedTimer timer;
        timer.start();

        const QRect rectPx = screen.geometryPx;
        if (rectPx.width() <= 0 || rectPx.height() <= 0) {
            result.error = QStringLiteral("无效的屏幕物理矩形");
            result.elapsedMs = timer.elapsed();
            results.append(std::move(result));
            continue;
        }
        if (!mac::screenCaptureAuthorized()) {
            result.error = QStringLiteral("未授予屏幕录制权限");
            result.elapsedMs = timer.elapsed();
            results.append(std::move(result));
            continue;
        }

        CGImageRef image = nullptr;
        bool cursorHandledByBackend = false;
#if SNAPCOVE_HAVE_SCK_SCREENSHOT
        if (@available(macOS 14.0, *)) {
            QString sckError;
            image = snapCoveCaptureDisplayWithSck(CGDirectDisplayID(screen.nativeHandle),
                                                  rectPx.width(),
                                                  rectPx.height(),
                                                  options.includeCursor,
                                                  options.timeoutMs,
                                                  &sckError);
            cursorHandledByBackend = image != nullptr && options.includeCursor;
            if (!image) {

                SNAPCOVE_LOG_DEBUG(logcategory::Capture,
                                   QStringLiteral("ScreenCaptureKit 抓图回落 CoreGraphics: %1")
                                       .arg(sckError));
            }
        }
#endif
        if (!image) {
            image = snapCoveCaptureDisplayWithCG(CGDirectDisplayID(screen.nativeHandle), rectPx);
        }
        if (!image) {
            result.error = QStringLiteral("屏幕抓图失败");
            result.elapsedMs = timer.elapsed();
            SNAPCOVE_LOG_WARN(logcategory::Capture,
                              QStringLiteral("macOS 捕获失败 %1: %2")
                                  .arg(screen.name, result.error));
            results.append(std::move(result));
            continue;
        }

        QImage converted = snapCoveImageFromCGImage(image);
        CGImageRelease(image);
        if (converted.isNull()) {
            result.error = QStringLiteral("屏幕图像转换失败");
            result.elapsedMs = timer.elapsed();
            results.append(std::move(result));
            continue;
        }

        if (options.includeCursor && !cursorHandledByBackend
            && [NSThread isMainThread]) {
            snapCoveDrawCursor(&converted, rectPx, screen.dpr);
        } else if (options.includeCursor && !cursorHandledByBackend) {
            SNAPCOVE_LOG_DEBUG(
                logcategory::Capture,
                QStringLiteral("macOS 异步采集跳过光标合成: %1").arg(screen.name));
        }

        result.image = std::move(converted);
        result.elapsedMs = timer.elapsed();
        SNAPCOVE_LOG_DEBUG(logcategory::Capture,
                           QStringLiteral("macOS 捕获成功 %1 %2x%3 %4ms")
                               .arg(screen.name)
                               .arg(result.image.width())
                               .arg(result.image.height())
                               .arg(result.elapsedMs));
        results.append(std::move(result));
    }

    return results;
}

bool SnapCoveMacCaptureBackend::supportsWindowCapture() const
{
    return true;
}

SnapCoveWindowCaptureResult SnapCoveMacCaptureBackend::captureWindow(
    quintptr nativeHandle, const SnapCoveCaptureOptions& options)
{
    SnapCoveWindowCaptureResult result;
    result.backendId = QStringLiteral("ScreenCaptureKit-Window");

    QElapsedTimer timer;
    timer.start();

    if (nativeHandle == 0) {
        result.error = QStringLiteral("窗口句柄已失效");
        result.elapsedMs = timer.elapsed();
        return result;
    }
    if (!mac::screenCaptureAuthorized()) {
        result.error = QStringLiteral("未授予屏幕录制权限");
        result.elapsedMs = timer.elapsed();
        return result;
    }
    if (!mac::isMapped(nativeHandle)) {
        result.error = QStringLiteral("窗口已最小化或不可见，无法采集窗口内容");
        result.elapsedMs = timer.elapsed();
        return result;
    }

    const QRect frame = mac::frameRect(nativeHandle);
    if (frame.width() < 2 || frame.height() < 2) {
        result.error = QStringLiteral("窗口矩形无效");
        result.elapsedMs = timer.elapsed();
        return result;
    }
    result.framePhysical = frame;

    CGImageRef image = snapCoveCaptureWindowWithCG(CGWindowID(nativeHandle));
    if (!image) {
        result.error = QStringLiteral("窗口抓图失败");
        result.elapsedMs = timer.elapsed();
        return result;
    }
    QImage converted = snapCoveImageFromCGImage(image);
    CGImageRelease(image);
    if (converted.isNull()) {
        result.error = QStringLiteral("窗口图像转换失败");
        result.elapsedMs = timer.elapsed();
        return result;
    }


    if (converted.size() != frame.size()) {
        const QRect crop(QPoint(0, 0), frame.size());
        const QRect available(QPoint(0, 0), converted.size());
        if (!available.contains(crop)) {
            result.error = QStringLiteral("窗口帧超出可采集范围");
            result.elapsedMs = timer.elapsed();
            return result;
        }
        converted = converted.copy(crop);
    }

    if (options.includeCursor) {
        snapCoveDrawCursor(&converted, frame, 1.0);
    }

    result.image = std::move(converted);
    result.elapsedMs = timer.elapsed();
    return result;
}

void SnapCoveMacCaptureBackend::prepareWindowCapture(quintptr nativeHandle, bool includeCursor)
{


    Q_UNUSED(nativeHandle)
    Q_UNUSED(includeCursor)
}

}

#endif
