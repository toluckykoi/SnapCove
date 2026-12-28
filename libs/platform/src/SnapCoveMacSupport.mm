// @Author      ：幸运锦鲤
// @Time        : 2026-12-01
// @version     : Objective-C++
// @Update time : 2026-12-23
// @Description : macOS 权限与系统能力检查实现

#include <snapcove/SnapCoveMacSupport.h>

#if defined(Q_OS_MACOS)

#include <QKeyCombination>
#include <QGuiApplication>
#include <QMutex>
#include <QMutexLocker>

#import <ApplicationServices/ApplicationServices.h>
#import <Cocoa/Cocoa.h>
#import <CoreGraphics/CoreGraphics.h>

#include <unistd.h>

#include <algorithm>
#include <cmath>
#include <vector>

namespace snapcove::mac
{

namespace
{

QString& snapCoveLastErrorStorage()
{
    static QString storage;
    return storage;
}

QMutex& snapCoveLastErrorMutex()
{
    static QMutex mutex;
    return mutex;
}

void snapCoveSetLastError(const QString& message)
{
    QMutexLocker locker(&snapCoveLastErrorMutex());
    snapCoveLastErrorStorage() = message;
}

struct SnapCoveDisplayInfo
{
    CGDirectDisplayID id = 0;
    CGRect boundsDip = CGRectZero;
    CGFloat scale = 1.0;
};


QVector<SnapCoveDisplayInfo> snapCoveDisplays()
{
    QVector<SnapCoveDisplayInfo> displays;
    uint32_t count = 0;
    if (CGGetActiveDisplayList(0, nullptr, &count) != kCGErrorSuccess || count == 0) {
        return displays;
    }
    std::vector<CGDirectDisplayID> ids(count, 0);
    if (CGGetActiveDisplayList(count, ids.data(), &count) != kCGErrorSuccess) {
        return displays;
    }
    displays.reserve(int(count));
    for (uint32_t index = 0; index < count; ++index) {
        SnapCoveDisplayInfo info;
        info.id = ids[index];
        info.boundsDip = CGDisplayBounds(ids[index]);
        CGFloat scale = 0.0;
        if (CGDisplayModeRef mode = CGDisplayCopyDisplayMode(ids[index])) {
            const size_t pixelWidth = CGDisplayModeGetPixelWidth(mode);
            const size_t pixelHeight = CGDisplayModeGetPixelHeight(mode);
            CGDisplayModeRelease(mode);
            const CGFloat dipWidth = info.boundsDip.size.width;
            const CGFloat dipHeight = info.boundsDip.size.height;
            if (dipWidth > 0.0 && dipHeight > 0.0 && pixelWidth > 0 && pixelHeight > 0) {
                scale = std::max(CGFloat(pixelWidth) / dipWidth,
                                 CGFloat(pixelHeight) / dipHeight);
            }
        }
        if (scale <= 0.0) {
            const size_t pixelWidth = CGDisplayPixelsWide(ids[index]);
            const CGFloat dipWidth = info.boundsDip.size.width;
            scale = (dipWidth > 0.0 && pixelWidth > 0)
                        ? CGFloat(pixelWidth) / dipWidth
                        : CGFloat(1.0);
        }
        info.scale = scale;
        displays.append(info);
    }
    return displays;
}

const SnapCoveDisplayInfo* snapCoveDisplayContainingDip(const QVector<SnapCoveDisplayInfo>& displays,
                                                        CGPoint point)
{
    for (const SnapCoveDisplayInfo& display : displays) {
        if (CGRectContainsPoint(display.boundsDip, point)) {
            return &display;
        }
    }
    return displays.isEmpty() ? nullptr : &displays.first();
}

CGFloat snapCoveScaleForDipPoint(CGPoint point)
{
    const QVector<SnapCoveDisplayInfo> displays = snapCoveDisplays();
    const SnapCoveDisplayInfo* display = snapCoveDisplayContainingDip(displays, point);
    return display ? display->scale : CGFloat(1.0);
}

CGFloat snapCoveScaleForPhysicalPoint(QPointF point)
{
    const QVector<SnapCoveDisplayInfo> displays = snapCoveDisplays();
    for (const SnapCoveDisplayInfo& display : displays) {
        const CGRect physical =
            CGRectMake(display.boundsDip.origin.x * display.scale,
                       display.boundsDip.origin.y * display.scale,
                       display.boundsDip.size.width * display.scale,
                       display.boundsDip.size.height * display.scale);
        if (CGRectContainsPoint(physical, CGPointMake(point.x(), point.y()))) {
            return display.scale;
        }
    }
    return displays.isEmpty() ? CGFloat(1.0) : displays.first().scale;
}

NSDictionary* snapCoveWindowDescription(CGWindowID windowId)
{
    if (windowId == 0) {
        return nil;
    }
    CFArrayRef descriptions =
        CGWindowListCopyWindowInfo(kCGWindowListOptionIncludingWindow, windowId);
    if (!descriptions) {
        return nil;
    }
    NSArray* array = (__bridge_transfer NSArray*)descriptions;
    for (id entry in array) {
        if (![entry isKindOfClass:[NSDictionary class]]) {
            continue;
        }
        NSDictionary* description = (NSDictionary*)entry;
        id number = description[(__bridge NSString*)kCGWindowNumber];
        if ([number respondsToSelector:@selector(integerValue)]
            && [number integerValue] == NSInteger(windowId)) {
            return description;
        }
    }
    return nil;
}

QString snapCoveStringValue(NSDictionary* description, CFStringRef key)
{
    if (!description) {
        return {};
    }
    id value = description[(__bridge NSString*)key];
    if ([value isKindOfClass:[NSString class]]) {
        return QString::fromNSString((NSString*)value);
    }
    return {};
}

NSInteger snapCoveIntegerValue(NSDictionary* description, CFStringRef key)
{
    if (!description) {
        return 0;
    }
    id value = description[(__bridge NSString*)key];
    if ([value respondsToSelector:@selector(integerValue)]) {
        return [value integerValue];
    }
    return 0;
}

CGRect snapCoveWindowBoundsDip(NSDictionary* description)
{
    if (!description) {
        return CGRectZero;
    }
    id value = description[(__bridge NSString*)kCGWindowBounds];
    if (!value) {
        return CGRectZero;
    }
    CGRect rect = CGRectZero;
    if (!CGRectMakeWithDictionaryRepresentation((__bridge CFDictionaryRef)value, &rect)) {
        return CGRectZero;
    }
    return rect;
}

QRect snapCovePhysicalRectFromDip(CGRect rectDip)
{
    if (CGRectIsEmpty(rectDip)) {
        return {};
    }
    const CGFloat scale = snapCoveScaleForDipPoint(
        CGPointMake(CGRectGetMidX(rectDip), CGRectGetMidY(rectDip)));
    const int left = qRound(rectDip.origin.x * scale);
    const int top = qRound(rectDip.origin.y * scale);
    const int right = qRound((rectDip.origin.x + rectDip.size.width) * scale);
    const int bottom = qRound((rectDip.origin.y + rectDip.size.height) * scale);
    return QRect(QPoint(left, top), QPoint(right, bottom));
}


NSArray* snapCoveOnScreenWindows()
{
    CFArrayRef windows = CGWindowListCopyWindowInfo(
        kCGWindowListOptionOnScreenOnly | kCGWindowListExcludeDesktopElements,
        kCGNullWindowID);
    if (!windows) {
        return @[];
    }
    return (__bridge_transfer NSArray*)windows;
}

bool snapCoveIsOwnProcessPid(pid_t pid)
{
    return pid == getpid();
}

bool snapCoveIsShellOwner(NSString* owner)
{
    if (owner.length == 0) {
        return true;
    }
    static NSArray<NSString*>* shellOwners = @[
        @"Window Server", @"Dock", @"SystemUIServer", @"Control Center", @"Notification Center",
        @"Spotlight", @"loginwindow"
    ];
    return [shellOwners containsObject:owner];
}

NSWindow* snapCoveWindowForNumber(quintptr number)
{
    if (number == 0) {
        return nil;
    }
    return [NSApp windowWithWindowNumber:NSInteger(number)];
}

bool gOverlayChromeGuardActive = false;
NSMutableDictionary<NSNumber*, NSNumber*>* gOverlayPromotedWindowLevels = nil;
NSMutableArray<id>* gOverlayWindowObservers = nil;

void snapCovePromoteOverlayWindow(NSWindow* window)
{
    if (!gOverlayChromeGuardActive || !window) {
        return;
    }
    const NSInteger level = window.level;
    if (level >= overlayChromeWindowLevel || level == statusWindowLevel) {
        return;
    }
    const NSInteger number = window.windowNumber;
    if (number == 0) {
        return;
    }
    if (!gOverlayPromotedWindowLevels) {
        gOverlayPromotedWindowLevels = [NSMutableDictionary dictionary];
    }
    NSNumber* key = @(number);
    if (!gOverlayPromotedWindowLevels[key]) {
        gOverlayPromotedWindowLevels[key] = @(level);
    }
    [window setLevel:NSWindowLevel(overlayChromeWindowLevel)];
}

AXUIElementRef snapCoveAxWindowForPid(pid_t pid)
{
    if (pid <= 0) {
        return nullptr;
    }
    AXUIElementRef application = AXUIElementCreateApplication(pid);
    if (!application) {
        return nullptr;
    }
    CFTypeRef focused = nullptr;
    if (AXUIElementCopyAttributeValue(application, kAXFocusedWindowAttribute, &focused)
            != kAXErrorSuccess
        || !focused) {
        CFRelease(application);
        return nullptr;
    }
    CFRelease(application);
    return (AXUIElementRef)focused;
}

unsigned short snapCoveKeyCodeForQtKey(int key)
{
    switch (key) {
    case Qt::Key_A: return 0;
    case Qt::Key_S: return 1;
    case Qt::Key_D: return 2;
    case Qt::Key_F: return 3;
    case Qt::Key_H: return 4;
    case Qt::Key_G: return 5;
    case Qt::Key_Z: return 6;
    case Qt::Key_X: return 7;
    case Qt::Key_C: return 8;
    case Qt::Key_V: return 9;
    case Qt::Key_B: return 11;
    case Qt::Key_Q: return 12;
    case Qt::Key_W: return 13;
    case Qt::Key_E: return 14;
    case Qt::Key_R: return 15;
    case Qt::Key_Y: return 16;
    case Qt::Key_T: return 17;
    case Qt::Key_1: return 18;
    case Qt::Key_2: return 19;
    case Qt::Key_3: return 20;
    case Qt::Key_4: return 21;
    case Qt::Key_6: return 22;
    case Qt::Key_5: return 23;
    case Qt::Key_Equal: return 24;
    case Qt::Key_9: return 25;
    case Qt::Key_7: return 26;
    case Qt::Key_Minus: return 27;
    case Qt::Key_8: return 28;
    case Qt::Key_0: return 29;
    case Qt::Key_BracketRight: return 30;
    case Qt::Key_O: return 31;
    case Qt::Key_U: return 32;
    case Qt::Key_BracketLeft: return 33;
    case Qt::Key_I: return 34;
    case Qt::Key_P: return 35;
    case Qt::Key_Return:
    case Qt::Key_Enter: return 36;
    case Qt::Key_L: return 37;
    case Qt::Key_J: return 38;
    case Qt::Key_Apostrophe: return 39;
    case Qt::Key_K: return 40;
    case Qt::Key_Semicolon: return 41;
    case Qt::Key_Backslash: return 42;
    case Qt::Key_Comma: return 43;
    case Qt::Key_Slash: return 44;
    case Qt::Key_N: return 45;
    case Qt::Key_M: return 46;
    case Qt::Key_Period: return 47;
    case Qt::Key_Tab: return 48;
    case Qt::Key_Space: return 49;
    case Qt::Key_QuoteLeft: return 50;
    case Qt::Key_Backspace: return 51;
    case Qt::Key_Escape: return 53;
    case Qt::Key_Right: return 124;
    case Qt::Key_Left: return 123;
    case Qt::Key_Down: return 125;
    case Qt::Key_Up: return 126;
    case Qt::Key_F1: return 122;
    case Qt::Key_F2: return 120;
    case Qt::Key_F3: return 99;
    case Qt::Key_F4: return 118;
    case Qt::Key_F5: return 96;
    case Qt::Key_F6: return 97;
    case Qt::Key_F7: return 98;
    case Qt::Key_F8: return 100;
    case Qt::Key_F9: return 101;
    case Qt::Key_F10: return 109;
    case Qt::Key_F11: return 103;
    case Qt::Key_F12: return 111;
    case Qt::Key_Home: return 115;
    case Qt::Key_End: return 119;
    case Qt::Key_PageUp: return 116;
    case Qt::Key_PageDown: return 121;
    case Qt::Key_Delete: return 117;
    default: return 0xFFFF;
    }
}

CGEventFlags snapCoveFlagsForModifiers(Qt::KeyboardModifiers modifiers)
{


    CGEventFlags flags = 0;
    if (modifiers & Qt::ShiftModifier) {
        flags |= kCGEventFlagMaskShift;
    }
    if (modifiers & Qt::ControlModifier) {
        flags |= kCGEventFlagMaskCommand;
    }
    if (modifiers & Qt::AltModifier) {
        flags |= kCGEventFlagMaskAlternate;
    }
    if (modifiers & Qt::MetaModifier) {
        flags |= kCGEventFlagMaskControl;
    }
    return flags;
}

CGEventFlags snapCoveFlagsForModifierKey(int key)
{
    switch (key) {
    case Qt::Key_Shift: return kCGEventFlagMaskShift;
    case Qt::Key_Control: return kCGEventFlagMaskCommand;
    case Qt::Key_Alt: return kCGEventFlagMaskAlternate;
    case Qt::Key_Meta: return kCGEventFlagMaskControl;
    default: return 0;
    }
}

bool snapCovePostChord(unsigned short keyCode, CGEventFlags flags, QString* error)
{
    if (keyCode == 0xFFFF) {
        if (error) {
            *error = QStringLiteral("无法把按键映射为 macOS 虚拟键码");
        }
        return false;
    }
    CGEventSourceRef source = CGEventSourceCreate(kCGEventSourceStateHIDSystemState);
    if (!source) {
        if (error) {
            *error = QStringLiteral("无法创建事件源");
        }
        return false;
    }
    CGEventRef down = CGEventCreateKeyboardEvent(source, keyCode, true);
    CGEventRef up = CGEventCreateKeyboardEvent(source, keyCode, false);
    if (down) {
        CGEventSetFlags(down, flags);
        CGEventPost(kCGHIDEventTap, down);
        CFRelease(down);
    }
    if (up) {
        CGEventSetFlags(up, flags);
        CGEventPost(kCGHIDEventTap, up);
        CFRelease(up);
    }
    CFRelease(source);
    return true;
}

}

bool available()
{
    return true;
}

QVector<quintptr> displayIds()
{
    QVector<quintptr> ids;
    const QVector<SnapCoveDisplayInfo> displays = snapCoveDisplays();
    ids.reserve(displays.size());
    for (const SnapCoveDisplayInfo& display : displays) {
        ids.append(quintptr(display.id));
    }
    return ids;
}

quintptr displayIdAtDipPoint(const QPoint& dipPoint)
{
    const QVector<SnapCoveDisplayInfo> displays = snapCoveDisplays();
    const SnapCoveDisplayInfo* display = snapCoveDisplayContainingDip(
        displays, CGPointMake(dipPoint.x(), dipPoint.y()));
    return display ? quintptr(display->id) : quintptr(0);
}

QString lastError()
{
    QMutexLocker locker(&snapCoveLastErrorMutex());
    return snapCoveLastErrorStorage();
}

bool screenCaptureAuthorized()
{
    if (@available(macOS 10.15, *)) {
        return CGPreflightScreenCaptureAccess();
    }
    return true;
}

bool requestScreenCaptureAccess()
{
    if (@available(macOS 10.15, *)) {
        return CGRequestScreenCaptureAccess();
    }
    return true;
}

bool openScreenCapturePrivacySettings()
{
    NSArray<NSString*>* candidates = @[
        @"x-apple.systempreferences:com.apple.settings.PrivacySecurity.extension"
         "?Privacy_ScreenCapture",
        @"x-apple.systempreferences:com.apple.preference.security?Privacy_ScreenCapture"
    ];
    for (NSString* candidate in candidates) {
        NSURL* url = [NSURL URLWithString:candidate];
        if (url && [[NSWorkspace sharedWorkspace] openURL:url]) {
            return true;
        }
    }
    return false;
}

bool accessibilityAuthorized()
{
    return AXIsProcessTrusted() ? true : false;
}

bool promptAccessibilityAccess()
{
    NSDictionary* options = @{(__bridge NSString*)kAXTrustedCheckOptionPrompt: @YES};
    return AXIsProcessTrustedWithOptions((__bridge CFDictionaryRef)options) ? true : false;
}

QPoint physicalToDip(const QPoint& physical)
{
    const CGFloat scale = snapCoveScaleForPhysicalPoint(
        QPointF(physical.x(), physical.y()));
    if (scale <= 0.0) {
        return physical;
    }
    return QPoint(qRound(physical.x() / scale), qRound(physical.y() / scale));
}

QRect physicalToDip(const QRect& physical)
{
    const CGFloat scale = snapCoveScaleForPhysicalPoint(
        QPointF(physical.center().x(), physical.center().y()));
    if (scale <= 0.0) {
        return physical;
    }
    return QRect(qRound(physical.left() / scale), qRound(physical.top() / scale),
                 qRound(physical.width() / scale), qRound(physical.height() / scale));
}

QPoint dipToPhysical(const QPoint& dip)
{
    const CGFloat scale = snapCoveScaleForDipPoint(CGPointMake(dip.x(), dip.y()));
    return QPoint(qRound(dip.x() * scale), qRound(dip.y() * scale));
}

QRect dipToPhysical(const QRect& dip)
{
    const CGFloat scale = snapCoveScaleForDipPoint(
        CGPointMake(CGRectGetMidX(CGRectMake(dip.x(), dip.y(), dip.width(), dip.height())),
                    CGRectGetMidY(CGRectMake(dip.x(), dip.y(), dip.width(), dip.height()))));
    return QRect(qRound(dip.x() * scale), qRound(dip.y() * scale), qRound(dip.width() * scale),
                 qRound(dip.height() * scale));
}

QVector<quintptr> windowsIntersecting(const QRect& physicalRect, bool ownOnly)
{
    QVector<quintptr> results;
    if (physicalRect.isEmpty()) {
        return results;
    }
    const QRect dipRect = physicalToDip(physicalRect);
    const CGRect target = CGRectMake(dipRect.x(), dipRect.y(), dipRect.width(), dipRect.height());
    for (id entry in snapCoveOnScreenWindows()) {
        NSDictionary* description = (NSDictionary*)entry;
        const pid_t pid = pid_t(snapCoveIntegerValue(description, kCGWindowOwnerPID));
        if (ownOnly && !snapCoveIsOwnProcessPid(pid)) {
            continue;
        }
        if (!ownOnly && snapCoveIsOwnProcessPid(pid)) {
            continue;
        }
        if (snapCoveIntegerValue(description, kCGWindowAlpha) <= 0) {
            continue;
        }
        const CGRect bounds = snapCoveWindowBoundsDip(description);
        if (CGRectIsEmpty(bounds) || !CGRectIntersectsRect(bounds, target)) {
            continue;
        }
        results.append(quintptr(snapCoveIntegerValue(description, kCGWindowNumber)));
    }
    return results;
}

quintptr windowAt(const QPoint& physicalPoint, bool includeOwn)
{
    const QPoint dipPoint = physicalToDip(physicalPoint);
    const CGPoint target = CGPointMake(dipPoint.x(), dipPoint.y());
    for (id entry in snapCoveOnScreenWindows()) {
        NSDictionary* description = (NSDictionary*)entry;
        const NSInteger layer = snapCoveIntegerValue(description, kCGWindowLayer);
        if (layer != 0) {
            continue;
        }
        const pid_t pid = pid_t(snapCoveIntegerValue(description, kCGWindowOwnerPID));
        if (!includeOwn && snapCoveIsOwnProcessPid(pid)) {
            continue;
        }
        if (snapCoveIntegerValue(description, kCGWindowAlpha) <= 0) {
            continue;
        }
        NSString* owner = description[(__bridge NSString*)kCGWindowOwnerName];
        if (snapCoveIsShellOwner(owner)) {
            continue;
        }
        const CGRect bounds = snapCoveWindowBoundsDip(description);
        if (CGRectIsEmpty(bounds) || !CGRectContainsPoint(bounds, target)) {
            continue;
        }
        return quintptr(snapCoveIntegerValue(description, kCGWindowNumber));
    }
    return 0;
}

QString windowTitle(quintptr window)
{
    return snapCoveStringValue(snapCoveWindowDescription(CGWindowID(window)), kCGWindowName);
}

QString windowClassName(quintptr window)
{
    NSDictionary* description = snapCoveWindowDescription(CGWindowID(window));
    const NSInteger layer = snapCoveIntegerValue(description, kCGWindowLayer);
    if (layer == 0) {
        return QStringLiteral("AXWindow");
    }
    return QStringLiteral("AXWindow.layer%1").arg(layer);
}

QString processName(quintptr window)
{
    return snapCoveStringValue(snapCoveWindowDescription(CGWindowID(window)), kCGWindowOwnerName);
}

quint32 processId(quintptr window)
{
    return quint32(snapCoveIntegerValue(snapCoveWindowDescription(CGWindowID(window)),
                                        kCGWindowOwnerPID));
}

bool isMapped(quintptr window)
{
    NSDictionary* description = snapCoveWindowDescription(CGWindowID(window));
    if (!description) {
        return false;
    }
    id onScreen = description[(__bridge NSString*)kCGWindowIsOnscreen];
    if (onScreen) {
        return [onScreen boolValue];
    }
    return snapCoveIntegerValue(description, kCGWindowAlpha) > 0;
}

bool isOwnWindow(quintptr window)
{
    return snapCoveIsOwnProcessPid(pid_t(processId(window)));
}

bool isShellLikeWindow(quintptr window)
{
    NSDictionary* description = snapCoveWindowDescription(CGWindowID(window));
    if (!description) {
        return true;
    }
    if (snapCoveIntegerValue(description, kCGWindowLayer) != 0) {
        return true;
    }
    return snapCoveIsShellOwner(description[(__bridge NSString*)kCGWindowOwnerName]);
}

QRect frameRect(quintptr window)
{
    return snapCovePhysicalRectFromDip(
        snapCoveWindowBoundsDip(snapCoveWindowDescription(CGWindowID(window))));
}

QRect clientRect(quintptr window)
{

    return frameRect(window);
}

quintptr topLevelAncestor(quintptr window)
{
    return window;
}

quintptr childAt(quintptr window, const QPoint&, int)
{
    return window;
}

quintptr activeWindow()
{
    NSRunningApplication* front = [[NSWorkspace sharedWorkspace] frontmostApplication];
    if (!front) {
        return 0;
    }
    const pid_t targetPid = front.processIdentifier;
    for (id entry in snapCoveOnScreenWindows()) {
        NSDictionary* description = (NSDictionary*)entry;
        if (pid_t(snapCoveIntegerValue(description, kCGWindowOwnerPID)) != targetPid) {
            continue;
        }
        if (snapCoveIntegerValue(description, kCGWindowLayer) != 0) {
            continue;
        }
        if (snapCoveIntegerValue(description, kCGWindowAlpha) <= 0) {
            continue;
        }
        const CGRect bounds = snapCoveWindowBoundsDip(description);
        if (CGRectIsEmpty(bounds)) {
            continue;
        }
        return quintptr(snapCoveIntegerValue(description, kCGWindowNumber));
    }
    return 0;
}

bool activateWindow(quintptr window)
{
    const pid_t pid = pid_t(processId(window));
    if (pid <= 0) {
        snapCoveSetLastError(QStringLiteral("目标窗口进程无效"));
        return false;
    }
    if (snapCoveIsOwnProcessPid(pid)) {
        [NSApp activateIgnoringOtherApps:YES];
        NSWindow* own = snapCoveWindowForNumber(window);
        if (own) {
            [own makeKeyAndOrderFront:nil];
        }
        return true;
    }
    NSRunningApplication* application =
        [NSRunningApplication runningApplicationWithProcessIdentifier:pid];
    if (!application) {
        snapCoveSetLastError(QStringLiteral("无法获取目标应用"));
        return false;
    }
    [application activateWithOptions:NSApplicationActivateIgnoringOtherApps];
    AXUIElementRef axWindow = snapCoveAxWindowForPid(pid);
    if (axWindow) {
        AXUIElementPerformAction(axWindow, kAXRaiseAction);
        AXUIElementSetAttributeValue(axWindow, kAXMainAttribute, kCFBooleanTrue);
        CFRelease(axWindow);
    }

    [NSRunLoop.currentRunLoop runUntilDate:[NSDate dateWithTimeIntervalSinceNow:0.08]];
    return true;
}

bool raiseWindow(quintptr window)
{
    NSWindow* own = snapCoveWindowForNumber(window);
    if (own) {
        [own orderFrontRegardless];
        return true;
    }
    const pid_t pid = pid_t(processId(window));
    AXUIElementRef axWindow = snapCoveAxWindowForPid(pid);
    if (!axWindow) {
        return false;
    }
    const AXError error = AXUIElementPerformAction(axWindow, kAXRaiseAction);
    CFRelease(axWindow);
    return error == kAXErrorSuccess;
}

bool setWindowMapped(quintptr window, bool mapped)
{
    NSWindow* own = snapCoveWindowForNumber(window);
    if (!own) {
        return false;
    }
    if (mapped) {
        [own orderFrontRegardless];
    } else {
        [own orderOut:nil];
    }
    return true;
}

QPoint cursorPosition()
{


    const NSPoint location = [NSEvent mouseLocation];
    const CGFloat flipBase = CGDisplayBounds(CGMainDisplayID()).size.height;
    const CGFloat globalX = location.x;
    const CGFloat globalY = flipBase - location.y;
    const CGFloat scale = snapCoveScaleForDipPoint(CGPointMake(globalX, globalY));
    return QPoint(qRound(globalX * scale), qRound(globalY * scale));
}

quint64 clipboardChangeCount()
{
    return quint64([[NSPasteboard generalPasteboard] changeCount]);
}

quintptr windowNumberForNativeView(quintptr nativeView)
{
    if (nativeView == 0
        || QGuiApplication::platformName() != QStringLiteral("cocoa")) {
        return 0;
    }
    NSView* view = (__bridge NSView*)reinterpret_cast<void*>(nativeView);
    if (![view isKindOfClass:[NSView class]]) {
        return 0;
    }
    NSWindow* window = view.window;
    return window ? quintptr(window.windowNumber) : 0;
}

bool setWindowLevel(quintptr window, int level)
{
    NSWindow* own = snapCoveWindowForNumber(window);
    if (!own) {
        return false;
    }
    [own setLevel:NSWindowLevel(level)];
    return true;
}

void setOverlayChromeGuard(bool active)
{
    if (active == gOverlayChromeGuardActive) {
        return;
    }
    gOverlayChromeGuardActive = active;
    if (active) {
        if (!gOverlayWindowObservers) {
            gOverlayWindowObservers = [NSMutableArray array];
        }
        NSNotificationCenter* center = [NSNotificationCenter defaultCenter];
        const NSArray<NSNotificationName>* keyNames = @[
            NSWindowDidBecomeKeyNotification, NSWindowDidBecomeMainNotification
        ];
        for (NSNotificationName name in keyNames) {
            id token = [center addObserverForName:name
                                           object:nil
                                            queue:nil
                                       usingBlock:^(NSNotification* note) {
                                           snapCovePromoteOverlayWindow(note.object);
                                       }];
            if (token) {
                [gOverlayWindowObservers addObject:token];
            }
        }
        id exposeToken = [center addObserverForName:NSWindowDidExposeNotification
                                             object:nil
                                              queue:nil
                                         usingBlock:^(NSNotification* note) {
                                             NSWindow* window = note.object;
                                             if (![window isKindOfClass:[NSSavePanel class]]
                                                 && ![window isKindOfClass:[NSColorPanel class]]) {
                                                 return;
                                             }
                                             snapCovePromoteOverlayWindow(window);
                                         }];
        if (exposeToken) {
            [gOverlayWindowObservers addObject:exposeToken];
        }
        return;
    }
    NSNotificationCenter* center = [NSNotificationCenter defaultCenter];
    for (id token in gOverlayWindowObservers) {
        [center removeObserver:token];
    }
    [gOverlayWindowObservers removeAllObjects];
    NSMutableDictionary<NSNumber*, NSNumber*>* promoted = gOverlayPromotedWindowLevels;
    gOverlayPromotedWindowLevels = nil;
    for (NSNumber* key in promoted) {
        NSWindow* window = snapCoveWindowForNumber(quintptr(key.unsignedIntegerValue));
        if (window && window.level == NSWindowLevel(overlayChromeWindowLevel)) {
            [window setLevel:NSWindowLevel(promoted[key].intValue)];
        }
    }
}

int topmostWindowLevel()
{
    return gOverlayChromeGuardActive ? overlayChromeWindowLevel : floatingWindowLevel;
}

bool promoteOverlayWindow(quintptr windowNumber)
{
    if (!gOverlayChromeGuardActive) {
        return false;
    }
    NSWindow* window = snapCoveWindowForNumber(windowNumber);
    if (!window) {
        return false;
    }
    snapCovePromoteOverlayWindow(window);
    return true;
}

bool setTopmostWindowLevel(quintptr windowNumber)
{
    if (gOverlayChromeGuardActive) {
        return promoteOverlayWindow(windowNumber);
    }
    return setWindowLevel(windowNumber, floatingWindowLevel);
}

bool setWindowSharingNone(quintptr window, bool excludeFromCapture)
{
    NSWindow* own = snapCoveWindowForNumber(window);
    if (!own) {
        return false;
    }
    [own setSharingType:excludeFromCapture ? NSWindowSharingNone : NSWindowSharingReadOnly];
    return true;
}

bool setWindowIgnoresMouseEvents(quintptr window, bool ignores)
{
    NSWindow* own = snapCoveWindowForNumber(window);
    if (!own) {
        return false;
    }
    [own setIgnoresMouseEvents:ignores ? YES : NO];
    return true;
}

bool bringApplicationToFront()
{
    [NSApp activateIgnoringOtherApps:YES];
    return true;
}

bool warpCursor(const QPoint& physicalPoint)
{
    const QPoint dip = physicalToDip(physicalPoint);
    CGWarpMouseCursorPosition(CGPointMake(dip.x(), dip.y()));
    CGAssociateMouseAndMouseCursorPosition(true);
    return true;
}

bool sendWheelAt(const QPoint& physicalPoint, int notches, bool horizontal, QString* error)
{
    if (notches == 0) {
        return true;
    }
    if (!accessibilityAuthorized()) {
        if (error) {
            *error = QStringLiteral("缺少辅助功能权限，无法注入滚轮事件");
        }
        return false;
    }
    warpCursor(physicalPoint);
    CGEventSourceRef source = CGEventSourceCreate(kCGEventSourceStateHIDSystemState);
    if (!source) {
        if (error) {
            *error = QStringLiteral("无法创建事件源");
        }
        return false;
    }

    int32_t amount = int32_t(-notches);
    if (horizontal) {
        amount = int32_t(notches);
    }
    CGEventRef event = horizontal
                           ? CGEventCreateScrollWheelEvent(source, kCGScrollEventUnitLine, 2, 0,
                                                           amount)
                           : CGEventCreateScrollWheelEvent(source, kCGScrollEventUnitLine, 1,
                                                           amount);
    bool ok = false;
    if (event) {
        CGEventSetLocation(event, CGPointMake(physicalToDip(physicalPoint).x(),
                                              physicalToDip(physicalPoint).y()));
        CGEventPost(kCGHIDEventTap, event);
        CFRelease(event);
        ok = true;
    } else if (error) {
        *error = QStringLiteral("无法创建滚轮事件");
    }
    CFRelease(source);
    return ok;
}

namespace
{

bool snapCoveSendClick(const QPoint& physicalPoint, CGMouseButton button, QString* error)
{
    if (!accessibilityAuthorized()) {
        if (error) {
            *error = QStringLiteral("缺少辅助功能权限，无法注入鼠标事件");
        }
        return false;
    }
    warpCursor(physicalPoint);
    const QPoint dip = physicalToDip(physicalPoint);
    const CGPoint point = CGPointMake(dip.x(), dip.y());
    const CGEventType downType =
        button == kCGMouseButtonRight ? kCGEventRightMouseDown : kCGEventLeftMouseDown;
    const CGEventType upType =
        button == kCGMouseButtonRight ? kCGEventRightMouseUp : kCGEventLeftMouseUp;
    CGEventSourceRef source = CGEventSourceCreate(kCGEventSourceStateHIDSystemState);
    if (!source) {
        if (error) {
            *error = QStringLiteral("无法创建事件源");
        }
        return false;
    }
    CGEventRef down = CGEventCreateMouseEvent(source, downType, point, button);
    CGEventRef up = CGEventCreateMouseEvent(source, upType, point, button);
    bool ok = down != nullptr && up != nullptr;
    if (down) {
        CGEventPost(kCGHIDEventTap, down);
        CFRelease(down);
    }
    if (up) {
        CGEventPost(kCGHIDEventTap, up);
        CFRelease(up);
    }
    CFRelease(source);
    if (!ok && error) {
        *error = QStringLiteral("无法创建鼠标事件");
    }
    return ok;
}

}

bool sendLeftClick(const QPoint& physicalPoint, QString* error)
{
    return snapCoveSendClick(physicalPoint, kCGMouseButtonLeft, error);
}

bool sendRightClick(const QPoint& physicalPoint, QString* error)
{
    return snapCoveSendClick(physicalPoint, kCGMouseButtonRight, error);
}

bool sendKeySequence(const QKeySequence& sequence, QString* error)
{
    if (sequence.isEmpty()) {
        return true;
    }
    if (!accessibilityAuthorized()) {
        if (error) {
            *error = QStringLiteral("缺少辅助功能权限，无法注入按键事件");
        }
        return false;
    }
    for (int index = 0; index < sequence.count(); ++index) {
        const QKeyCombination combination = sequence[index];
        const int key = combination.key();
        CGEventFlags flags = snapCoveFlagsForModifiers(combination.keyboardModifiers());


        const unsigned short keyCode = snapCoveKeyCodeForQtKey(key);
        if (keyCode == 0xFFFF) {
            const CGEventFlags modifierFlag = snapCoveFlagsForModifierKey(key);
            if (modifierFlag != 0) {
                flags |= modifierFlag;
                continue;
            }
            if (error) {
                *error = QStringLiteral("无法把按键映射为 macOS 虚拟键码: %1").arg(key);
            }
            return false;
        }
        if (!snapCovePostChord(keyCode, flags, error)) {
            return false;
        }
    }
    return true;
}

bool keyCodeForQtKey(int qtKey, unsigned short* keyCode)
{
    if (!keyCode) {
        return false;
    }
    const unsigned short mapped = snapCoveKeyCodeForQtKey(qtKey);
    if (mapped == 0xFFFF) {
        return false;
    }
    *keyCode = mapped;
    return true;
}

unsigned long long eventFlagsForQtKey(int qtKey)
{
    return static_cast<unsigned long long>(snapCoveFlagsForModifierKey(qtKey));
}

}

#endif
