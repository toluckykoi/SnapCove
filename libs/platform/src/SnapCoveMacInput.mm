// @Author      ：幸运锦鲤
// @Time        : 2026-12-01
// @version     : Objective-C++
// @Update time : 2026-12-23
// @Description : macOS 全局输入事件监听实现

#include <snapcove/SnapCoveMacSupport.h>

#if defined(Q_OS_MACOS)

#include <QHash>
#include <QKeyCombination>
#include <QKeySequence>
#include <QString>
#include <QVector>

#import <ApplicationServices/ApplicationServices.h>
#import <Carbon/Carbon.h>

#include <atomic>
#include <chrono>
#include <mutex>
#include <thread>

namespace snapcove::mac
{

namespace
{


struct SnapCoveHotkeyEntry
{
    EventHotKeyRef ref = nullptr;
    void* context = nullptr;
    MacHotkeyHandler handler = nullptr;
};

std::recursive_mutex& snapCoveHotkeyMutex()
{
    static std::recursive_mutex mutex;
    return mutex;
}

QHash<int, SnapCoveHotkeyEntry>& snapCoveHotkeys()
{
    static QHash<int, SnapCoveHotkeyEntry> entries;
    return entries;
}

EventHandlerRef& snapCoveHotkeyHandlerRef()
{
    static EventHandlerRef ref = nullptr;
    return ref;
}

OSStatus snapCoveHotkeyCallback(EventHandlerCallRef, EventRef event, void*)
{
    EventHotKeyID hotkeyId{};
    if (GetEventParameter(event, kEventParamDirectObject, typeEventHotKeyID, nullptr,
                          sizeof(hotkeyId), nullptr, &hotkeyId)
        != noErr) {
        return eventNotHandledErr;
    }
    void* context = nullptr;
    MacHotkeyHandler handler = nullptr;
    {
        std::lock_guard<std::recursive_mutex> lock(snapCoveHotkeyMutex());
        const auto it = snapCoveHotkeys().constFind(int(hotkeyId.id));
        if (it == snapCoveHotkeys().constEnd()) {
            return eventNotHandledErr;
        }
        context = it->context;
        handler = it->handler;
    }
    if (handler) {
        handler(context, int(hotkeyId.id));
    }
    return noErr;
}


UInt32 snapCoveCarbonModifiers(Qt::KeyboardModifiers modifiers)
{
    UInt32 result = 0;
    if (modifiers.testFlag(Qt::ControlModifier)) {
        result |= cmdKey;
    }
    if (modifiers.testFlag(Qt::ShiftModifier)) {
        result |= shiftKey;
    }
    if (modifiers.testFlag(Qt::AltModifier)) {
        result |= optionKey;
    }
    if (modifiers.testFlag(Qt::MetaModifier)) {
        result |= controlKey;
    }
    return result;
}


struct SnapCoveInputSubscription
{
    void* token = nullptr;
    void* context = nullptr;
    MacInputHandler handler = nullptr;
};

struct SnapCoveInputMonitor
{

    std::recursive_mutex mutex;
    QVector<SnapCoveInputSubscription> subscriptions;
    CGEventTapCallBack callback = nullptr;


    std::atomic<CFMachPortRef> tap{nullptr};
    std::atomic<CFRunLoopRef> runLoop{nullptr};
    std::thread thread;
    std::atomic<bool> running{false};
    std::atomic<bool> ready{false};
    std::atomic<bool> tapCreated{false};
};

SnapCoveInputMonitor& snapCoveMouseMonitor()
{
    static SnapCoveInputMonitor monitor;
    return monitor;
}

SnapCoveInputMonitor& snapCoveKeyboardMonitor()
{
    static SnapCoveInputMonitor monitor;
    return monitor;
}

void snapCoveDispatchInput(SnapCoveInputMonitor& monitor, const MacInputEvent& event)
{
    std::lock_guard<std::recursive_mutex> lock(monitor.mutex);
    for (const SnapCoveInputSubscription& subscription : monitor.subscriptions) {
        if (!subscription.handler) {
            continue;
        }
        try {
            subscription.handler(subscription.context, event);
        } catch (...) {
        }
    }
}

CGEventRef snapCoveMouseTapCallback(CGEventTapProxy, CGEventType type, CGEventRef event,
                                    void* userInfo)
{
    auto* monitor = static_cast<SnapCoveInputMonitor*>(userInfo);
    if (!monitor) {
        return event;
    }
    if (type == kCGEventTapDisabledByTimeout || type == kCGEventTapDisabledByUserInput) {

        if (CFMachPortRef tap = monitor->tap.load()) {
            CGEventTapEnable(tap, true);
        }
        return event;
    }

    MacInputEvent mapped;
    mapped.timestampMs = qint64(CGEventGetTimestamp(event) / 1000);
    const CGPoint location = CGEventGetLocation(event);
    const QPoint physical = dipToPhysical(QPoint(qRound(location.x), qRound(location.y)));
    mapped.x = physical.x();
    mapped.y = physical.y();

    switch (type) {
    case kCGEventMouseMoved:
    case kCGEventLeftMouseDragged:
    case kCGEventRightMouseDragged:
    case kCGEventOtherMouseDragged:
        mapped.kind = MacInputKind::MouseMove;
        break;
    case kCGEventLeftMouseDown:
        mapped.kind = MacInputKind::MouseDown;
        mapped.detail = 1;
        break;
    case kCGEventLeftMouseUp:
        mapped.kind = MacInputKind::MouseUp;
        mapped.detail = 1;
        break;
    case kCGEventRightMouseDown:
        mapped.kind = MacInputKind::MouseDown;
        mapped.detail = 2;
        break;
    case kCGEventRightMouseUp:
        mapped.kind = MacInputKind::MouseUp;
        mapped.detail = 2;
        break;
    case kCGEventOtherMouseDown:
        mapped.kind = MacInputKind::MouseDown;
        mapped.detail = 3;
        break;
    case kCGEventOtherMouseUp:
        mapped.kind = MacInputKind::MouseUp;
        mapped.detail = 3;
        break;
    case kCGEventScrollWheel: {


        const int64_t vertical =
            CGEventGetIntegerValueField(event, kCGScrollWheelEventDeltaAxis1);
        const int64_t horizontal =
            CGEventGetIntegerValueField(event, kCGScrollWheelEventDeltaAxis2);
        if (vertical == 0 && horizontal == 0) {
            return event;
        }
        mapped.kind = MacInputKind::Wheel;
        if (vertical != 0) {
            mapped.detail = int(vertical) * 120;
            mapped.horizontal = false;
        } else {
            mapped.detail = int(-horizontal) * 120;
            mapped.horizontal = true;
        }
        break;
    }
    default:
        return event;
    }

    snapCoveDispatchInput(*monitor, mapped);
    return event;
}

CGEventRef snapCoveKeyboardTapCallback(CGEventTapProxy, CGEventType type, CGEventRef event,
                                       void* userInfo)
{
    auto* monitor = static_cast<SnapCoveInputMonitor*>(userInfo);
    if (!monitor) {
        return event;
    }
    if (type == kCGEventTapDisabledByTimeout || type == kCGEventTapDisabledByUserInput) {
        if (CFMachPortRef tap = monitor->tap.load()) {
            CGEventTapEnable(tap, true);
        }
        return event;
    }
    if (type != kCGEventKeyDown && type != kCGEventKeyUp) {
        return event;
    }

    MacInputEvent mapped;
    mapped.kind = type == kCGEventKeyDown ? MacInputKind::KeyDown : MacInputKind::KeyUp;
    mapped.timestampMs = qint64(CGEventGetTimestamp(event) / 1000);
    const CGPoint location = CGEventGetLocation(event);
    const QPoint physical = dipToPhysical(QPoint(qRound(location.x), qRound(location.y)));
    mapped.x = physical.x();
    mapped.y = physical.y();

    mapped.detail = int(CGEventGetIntegerValueField(event, kCGKeyboardEventKeycode));

    snapCoveDispatchInput(*monitor, mapped);
    return event;
}

CGEventMask snapCoveMouseMask()
{
    return CGEventMaskBit(kCGEventMouseMoved) | CGEventMaskBit(kCGEventLeftMouseDown)
           | CGEventMaskBit(kCGEventLeftMouseUp) | CGEventMaskBit(kCGEventRightMouseDown)
           | CGEventMaskBit(kCGEventRightMouseUp) | CGEventMaskBit(kCGEventOtherMouseDown)
           | CGEventMaskBit(kCGEventOtherMouseUp) | CGEventMaskBit(kCGEventLeftMouseDragged)
           | CGEventMaskBit(kCGEventRightMouseDragged)
           | CGEventMaskBit(kCGEventOtherMouseDragged) | CGEventMaskBit(kCGEventScrollWheel);
}

CGEventMask snapCoveKeyboardMask()
{
    return CGEventMaskBit(kCGEventKeyDown) | CGEventMaskBit(kCGEventKeyUp);
}


bool snapCoveStartMonitorThread(SnapCoveInputMonitor& monitor, CGEventMask mask,
                                CGEventTapCallBack callback, QString* error)
{
    if (!accessibilityAuthorized()) {
        if (error) {
            *error = QStringLiteral(
                "缺少辅助功能权限，无法监听全局输入（系统设置 → 隐私与安全性 → 辅助功能）");
        }
        return false;
    }

    monitor.callback = callback;
    monitor.ready.store(false);
    monitor.tapCreated.store(false);
    monitor.running.store(true);

    monitor.thread = std::thread([&monitor, mask, callback]() {
        CFMachPortRef tap = CGEventTapCreate(kCGHIDEventTap, kCGHeadInsertEventTap,
                                             kCGEventTapOptionListenOnly, mask, callback,
                                             &monitor);
        if (!tap) {
            monitor.running.store(false);
            monitor.ready.store(true);
            return;
        }
        CFRunLoopSourceRef source = CFMachPortCreateRunLoopSource(kCFAllocatorDefault, tap, 0);
        if (!source) {
            CFRelease(tap);
            monitor.running.store(false);
            monitor.ready.store(true);
            return;
        }
        CFRunLoopRef runLoop = CFRunLoopGetCurrent();
        CFRetain(runLoop);
        monitor.tap.store(tap);
        monitor.runLoop.store(runLoop);
        CFRunLoopAddSource(runLoop, source, kCFRunLoopCommonModes);
        CGEventTapEnable(tap, true);
        monitor.tapCreated.store(true);
        monitor.ready.store(true);

        while (monitor.running.load()) {
            CFRunLoopRunInMode(kCFRunLoopDefaultMode, 0.2, true);
        }

        CGEventTapEnable(tap, false);
        CFRunLoopRemoveSource(runLoop, source, kCFRunLoopCommonModes);
        CFRelease(source);

        monitor.tap.store(nullptr);
        monitor.runLoop.store(nullptr);
        CFRelease(runLoop);
        CFRelease(tap);
    });

    for (int waited = 0; waited < 2000 && !monitor.ready.load(); ++waited) {
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    if (!monitor.tapCreated.load()) {
        monitor.running.store(false);
        if (monitor.thread.joinable()) {
            monitor.thread.join();
        }
        monitor.callback = nullptr;
        if (error) {
            *error = QStringLiteral("创建全局输入监听失败");
        }
        return false;
    }
    if (error) {
        error->clear();
    }
    return true;
}

void snapCoveStopMonitorThread(SnapCoveInputMonitor& monitor)
{
    if (!monitor.running.exchange(false)) {
        return;
    }
    if (CFRunLoopRef runLoop = monitor.runLoop.load()) {
        CFRunLoopStop(runLoop);
    }


    if (monitor.thread.joinable()) {
        if (monitor.thread.get_id() == std::this_thread::get_id()) {
            monitor.thread.detach();
        } else {
            monitor.thread.join();
        }
    }
    monitor.callback = nullptr;
    monitor.tapCreated.store(false);
    monitor.ready.store(false);
}

bool snapCoveAddSubscription(SnapCoveInputMonitor& monitor, void* token, void* context,
                             MacInputHandler handler, CGEventMask mask,
                             CGEventTapCallBack callback, QString* error)
{
    if (!token || !handler) {
        if (error) {
            *error = QStringLiteral("输入监听订阅参数无效");
        }
        return false;
    }
    std::lock_guard<std::recursive_mutex> lock(monitor.mutex);
    for (const SnapCoveInputSubscription& existing : monitor.subscriptions) {
        if (existing.token == token) {
            if (error) {
                *error = QStringLiteral("输入监听订阅已存在");
            }
            return false;
        }
    }

    if (!monitor.tapCreated.load()) {
        if (!snapCoveStartMonitorThread(monitor, mask, callback, error)) {
            return false;
        }
    }
    SnapCoveInputSubscription subscription;
    subscription.token = token;
    subscription.context = context;
    subscription.handler = handler;
    monitor.subscriptions.append(subscription);
    return true;
}

void snapCoveRemoveSubscription(SnapCoveInputMonitor& monitor, void* token)
{


    bool shouldStop = false;
    {
        std::lock_guard<std::recursive_mutex> lock(monitor.mutex);
        for (int index = monitor.subscriptions.size() - 1; index >= 0; --index) {
            if (monitor.subscriptions[index].token == token) {
                monitor.subscriptions.removeAt(index);
            }
        }
        shouldStop = monitor.subscriptions.isEmpty();
    }
    if (shouldStop) {
        snapCoveStopMonitorThread(monitor);
    }
}

}


bool hotkeyInitialize(void* context, MacHotkeyHandler handler, QString* error)
{
    std::lock_guard<std::recursive_mutex> lock(snapCoveHotkeyMutex());
    if (snapCoveHotkeyHandlerRef()) {
        return true;
    }
    EventTypeSpec eventType{};
    eventType.eventClass = kEventClassKeyboard;
    eventType.eventKind = kEventHotKeyPressed;
    const OSStatus status = InstallApplicationEventHandler(
        NewEventHandlerUPP(snapCoveHotkeyCallback), 1, &eventType, context,
        &snapCoveHotkeyHandlerRef());
    if (status != noErr) {
        if (error) {
            *error = QStringLiteral("安装全局热键处理器失败 (%1)").arg(int(status));
        }
        return false;
    }

    Q_UNUSED(handler)
    if (error) {
        error->clear();
    }
    return true;
}

void hotkeyShutdown()
{
    hotkeyUnregisterAll();
    std::lock_guard<std::recursive_mutex> lock(snapCoveHotkeyMutex());
    if (snapCoveHotkeyHandlerRef()) {
        RemoveEventHandler(snapCoveHotkeyHandlerRef());
        snapCoveHotkeyHandlerRef() = nullptr;
    }
}

bool hotkeyRegister(int id, const QKeySequence& sequence, QString* error)
{
    if (sequence.isEmpty() || sequence.count() != 1) {
        if (error) {
            *error = QStringLiteral("全局热键必须是单段组合键: %1")
                         .arg(sequence.toString(QKeySequence::PortableText));
        }
        return false;
    }
    const QKeyCombination combination = sequence[0];
    unsigned short keyCode = 0;
    if (!keyCodeForQtKey(int(combination.key()), &keyCode)) {
        if (error) {
            *error = QStringLiteral("不支持的全局热键按键: %1")
                         .arg(sequence.toString(QKeySequence::PortableText));
        }
        return false;
    }

    Qt::KeyboardModifiers modifiers = combination.keyboardModifiers();
    modifiers &= ~Qt::KeypadModifier;
    const UInt32 carbonModifiers = snapCoveCarbonModifiers(modifiers);
    if (carbonModifiers == 0) {
        if (error) {
            *error = QStringLiteral("全局热键必须包含修饰键: %1")
                         .arg(sequence.toString(QKeySequence::PortableText));
        }
        return false;
    }

    std::lock_guard<std::recursive_mutex> lock(snapCoveHotkeyMutex());
    if (!snapCoveHotkeyHandlerRef()) {
        if (error) {
            *error = QStringLiteral("全局热键管理器未初始化");
        }
        return false;
    }


    const auto existing = snapCoveHotkeys().find(id);
    if (existing != snapCoveHotkeys().end()) {
        if (existing->ref) {
            UnregisterEventHotKey(existing->ref);
        }
        snapCoveHotkeys().erase(existing);
    }

    EventHotKeyID hotkeyId{};
    hotkeyId.signature = OSType('SnCv');
    hotkeyId.id = UInt32(id);

    SnapCoveHotkeyEntry entry;
    const OSStatus status = RegisterEventHotKey(UInt32(keyCode), carbonModifiers, hotkeyId,
                                                GetApplicationEventTarget(), 0, &entry.ref);
    if (status != noErr) {
        if (error) {
            *error = QStringLiteral("注册全局热键失败 (%1)，可能已被其它程序占用")
                         .arg(int(status));
        }
        return false;
    }
    snapCoveHotkeys().insert(id, entry);
    if (error) {
        error->clear();
    }
    return true;
}

void hotkeyUnregister(int id)
{
    std::lock_guard<std::recursive_mutex> lock(snapCoveHotkeyMutex());
    const auto it = snapCoveHotkeys().find(id);
    if (it == snapCoveHotkeys().end()) {
        return;
    }
    if (it->ref) {
        UnregisterEventHotKey(it->ref);
    }
    snapCoveHotkeys().erase(it);
}

void hotkeyUnregisterAll()
{
    std::lock_guard<std::recursive_mutex> lock(snapCoveHotkeyMutex());
    for (auto it = snapCoveHotkeys().begin(); it != snapCoveHotkeys().end(); ++it) {
        if (it->ref) {
            UnregisterEventHotKey(it->ref);
        }
    }
    snapCoveHotkeys().clear();
}

void hotkeySetHandler(int id, void* context, MacHotkeyHandler handler)
{
    std::lock_guard<std::recursive_mutex> lock(snapCoveHotkeyMutex());
    const auto it = snapCoveHotkeys().find(id);
    if (it == snapCoveHotkeys().end()) {
        return;
    }
    it->context = context;
    it->handler = handler;
}


bool inputMonitorAddMouse(void* token, void* context, MacInputHandler handler, QString* error)
{
    return snapCoveAddSubscription(snapCoveMouseMonitor(), token, context, handler,
                                   snapCoveMouseMask(), snapCoveMouseTapCallback, error);
}

void inputMonitorRemoveMouse(void* token)
{
    snapCoveRemoveSubscription(snapCoveMouseMonitor(), token);
}

bool inputMonitorAddKeyboard(void* token, void* context, MacInputHandler handler, QString* error)
{
    return snapCoveAddSubscription(snapCoveKeyboardMonitor(), token, context, handler,
                                   snapCoveKeyboardMask(), snapCoveKeyboardTapCallback, error);
}

void inputMonitorRemoveKeyboard(void* token)
{
    snapCoveRemoveSubscription(snapCoveKeyboardMonitor(), token);
}

}

#endif
