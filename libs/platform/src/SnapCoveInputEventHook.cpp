// @Author      ：幸运锦鲤
// @Time        : 2026-11-17
// @version     : C++
// @Update time : 2026-12-23
// @Description : 全局输入事件钩子实现

#include <snapcove/SnapCoveInputEventHook.h>

#include <utility>

#if defined(Q_OS_WIN)
#include <atomic>
#include <chrono>
#include <memory>
#include <thread>
#include <windows.h>
#elif defined(Q_OS_MACOS)
#include <snapcove/SnapCoveMacSupport.h>

#include <mutex>
#elif defined(Q_OS_LINUX)
#include <snapcove/SnapCoveLinuxSession.h>
#include <snapcove/SnapCoveX11Support.h>

#include <mutex>
#endif

namespace snapcove
{

#if defined(Q_OS_WIN)

namespace
{

template <typename T> class SnapCoveHandlerSlot
{
  public:
    std::shared_ptr<T> get()
    {
        while (snapCoveLock_.test_and_set(std::memory_order_acquire))
        {
            std::this_thread::yield();
        }
        std::shared_ptr<T> handler = snapCoveHandler_;
        snapCoveLock_.clear(std::memory_order_release);
        return handler;
    }

    void set(std::shared_ptr<T> handler)
    {
        while (snapCoveLock_.test_and_set(std::memory_order_acquire))
        {
            std::this_thread::yield();
        }
        snapCoveHandler_.swap(handler);
        snapCoveLock_.clear(std::memory_order_release);
    }

  private:
    std::atomic_flag snapCoveLock_ = ATOMIC_FLAG_INIT;
    std::shared_ptr<T> snapCoveHandler_;
};

SnapCoveHandlerSlot<SnapCoveInputEventHook::MouseHandler> snapCoveMouseHandlerSlot;
SnapCoveHandlerSlot<SnapCoveInputEventHook::KeyboardHandler> snapCoveKeyboardHandlerSlot;
std::atomic<int> snapCoveMouseCallbacksInFlight{0};
std::atomic<int> snapCoveKeyboardCallbacksInFlight{0};
std::atomic<HHOOK> snapCoveMouseEventHook{nullptr};
std::atomic<HHOOK> snapCoveKeyboardEventHook{nullptr};
constexpr int snapCoveUninstallTimeoutMs = 200;

void snapCoveDispatchMouse(UINT message, const MSLLHOOKSTRUCT* info,
                           SnapCoveInputEventHook::MouseHandler* handler)
{
    if (!info || !handler)
    {
        return;
    }
    SnapCoveTrackEvent event;
    event.x = int(info->pt.x);
    event.y = int(info->pt.y);
    bool deliver = true;
    switch (message)
    {
    case WM_MOUSEMOVE:
        event.type = SnapCoveTrackEvent::Type::MouseMove;
        break;
    case WM_LBUTTONDOWN:
        event.type = SnapCoveTrackEvent::Type::MouseDown;
        event.button = 1;
        break;
    case WM_RBUTTONDOWN:
        event.type = SnapCoveTrackEvent::Type::MouseDown;
        event.button = 2;
        break;
    case WM_MBUTTONDOWN:
        event.type = SnapCoveTrackEvent::Type::MouseDown;
        event.button = 3;
        break;
    case WM_LBUTTONUP:
        event.type = SnapCoveTrackEvent::Type::MouseUp;
        event.button = 1;
        break;
    case WM_RBUTTONUP:
        event.type = SnapCoveTrackEvent::Type::MouseUp;
        event.button = 2;
        break;
    case WM_MBUTTONUP:
        event.type = SnapCoveTrackEvent::Type::MouseUp;
        event.button = 3;
        break;
    case WM_MOUSEWHEEL:
        event.type = SnapCoveTrackEvent::Type::Wheel;
        event.button = int(short(HIWORD(info->mouseData)));
        break;
    default:
        deliver = false;
        break;
    }
    if (!deliver)
    {
        return;
    }
    try
    {
        (*handler)(event);
    }
    catch (...)
    {
    }
}

LRESULT CALLBACK snapCoveLowLevelMouseProc(int code, WPARAM wParam, LPARAM lParam)
{
    if (code == HC_ACTION)
    {
        std::shared_ptr<SnapCoveInputEventHook::MouseHandler> handler =
            snapCoveMouseHandlerSlot.get();
        if (handler)
        {
            snapCoveMouseCallbacksInFlight.fetch_add(1, std::memory_order_acq_rel);
            snapCoveDispatchMouse(UINT(wParam), reinterpret_cast<const MSLLHOOKSTRUCT*>(lParam),
                                  handler.get());
            snapCoveMouseCallbacksInFlight.fetch_sub(1, std::memory_order_acq_rel);
        }
    }
    return CallNextHookEx(snapCoveMouseEventHook.load(std::memory_order_acquire), code, wParam,
                          lParam);
}

LRESULT CALLBACK snapCoveLowLevelKeyboardProc(int code, WPARAM wParam, LPARAM lParam)
{
    if (code == HC_ACTION)
    {
        std::shared_ptr<SnapCoveInputEventHook::KeyboardHandler> handler =
            snapCoveKeyboardHandlerSlot.get();
        if (handler)
        {
            snapCoveKeyboardCallbacksInFlight.fetch_add(1, std::memory_order_acq_rel);
            const auto* info = reinterpret_cast<const KBDLLHOOKSTRUCT*>(lParam);
            if (info)
            {
                SnapCoveTrackEvent event;
                event.key = int(info->vkCode);
                event.extended = (info->flags & LLKHF_EXTENDED) != 0;
                switch (wParam)
                {
                case WM_KEYDOWN:
                case WM_SYSKEYDOWN:
                    event.type = SnapCoveTrackEvent::Type::KeyDown;
                    break;
                case WM_KEYUP:
                case WM_SYSKEYUP:
                    event.type = SnapCoveTrackEvent::Type::KeyUp;
                    break;
                default:
                    event.type = SnapCoveTrackEvent::Type::KeyDown;
                    break;
                }
                try
                {
                    (*handler)(event);
                }
                catch (...)
                {
                }
            }
            snapCoveKeyboardCallbacksInFlight.fetch_sub(1, std::memory_order_acq_rel);
        }
    }
    return CallNextHookEx(snapCoveKeyboardEventHook.load(std::memory_order_acquire), code, wParam,
                          lParam);
}

}

#endif

class SnapCoveInputEventHook::Impl
{
  public:
    ~Impl()
    {
        uninstallMouse();
        uninstallKeyboard();
    }

    bool installMouse(SnapCoveInputEventHook::MouseHandler handler, QString* error)
    {
#if defined(Q_OS_WIN)
        if (snapCoveMouseEventHook.load(std::memory_order_acquire))
        {
            if (error)
            {
                *error = QStringLiteral("鼠标钩子已由其他实例安装");
            }
            return false;
        }
        snapCoveMouseHandlerSlot.set(std::make_shared<MouseHandler>(std::move(handler)));
        HHOOK hook = SetWindowsHookExW(WH_MOUSE_LL, snapCoveLowLevelMouseProc, nullptr, 0);
        if (!hook)
        {
            snapCoveMouseHandlerSlot.set(nullptr);
            if (error)
            {
                *error = QStringLiteral("安装鼠标钩子失败 (%1)").arg(GetLastError());
            }
            return false;
        }
        snapCoveMouseEventHook.store(hook, std::memory_order_release);
        return true;
#elif defined(Q_OS_LINUX)
        if (snapcove::snapCoveIsWaylandSession())
        {
            if (error)
            {
                *error = QStringLiteral("Wayland 会话不支持全局鼠标钩子");
            }
            return false;
        }
        uninstallMouse();
        {
            std::lock_guard<std::mutex> lock(snapCoveMutex_);
            snapCoveMouseHandler_ = std::move(handler);
        }
        const bool started = snapCoveMouseMonitor_.startRaw(
            [this](snapcove::x11::RawEventKind kind, int detail, unsigned int state,
                   const QPoint& pointer)
            {
                Q_UNUSED(state)
                MouseHandler callback;
                {
                    std::lock_guard<std::mutex> lock(snapCoveMutex_);
                    callback = snapCoveMouseHandler_;
                }
                if (!callback)
                {
                    return;
                }
                SnapCoveTrackEvent event;
                event.x = pointer.x();
                event.y = pointer.y();
                switch (kind)
                {
                case snapcove::x11::RawEventKind::MotionEvent:
                    event.type = SnapCoveTrackEvent::Type::MouseMove;
                    break;
                case snapcove::x11::RawEventKind::ButtonDown:
                case snapcove::x11::RawEventKind::ButtonUp:
                {
                    const bool press = kind == snapcove::x11::RawEventKind::ButtonDown;
                    if (detail >= 4 && detail <= 7)
                    {

                        if (!press || (detail != 4 && detail != 5))
                        {
                            return;
                        }
                        event.type = SnapCoveTrackEvent::Type::Wheel;
                        event.button = detail == 4 ? 120 : -120;
                        break;
                    }
                    event.type = press ? SnapCoveTrackEvent::Type::MouseDown
                                       : SnapCoveTrackEvent::Type::MouseUp;

                    event.button = detail == 3 ? 2 : (detail == 2 ? 3 : detail);
                    break;
                }
                default:
                    return;
                }
                try
                {
                    callback(event);
                }
                catch (...)
                {
                }
            },
            error);
        if (!started)
        {
            std::lock_guard<std::mutex> lock(snapCoveMutex_);
            snapCoveMouseHandler_ = nullptr;
            if (error && error->isEmpty())
            {
                *error = QStringLiteral("安装鼠标钩子失败");
            }
            return false;
        }
        snapCoveMouseInstalled_ = true;
        return true;
#elif defined(Q_OS_MACOS)
        uninstallMouse();
        {
            std::lock_guard<std::mutex> lock(snapCoveMutex_);
            snapCoveMouseHandler_ = std::move(handler);
        }
        const bool started = snapcove::mac::inputMonitorAddMouse(
            this, this,
            [](void* context, const snapcove::mac::MacInputEvent& source)
            {
                auto* self = static_cast<Impl*>(context);
                if (!self)
                {
                    return;
                }
                MouseHandler callback;
                {
                    std::lock_guard<std::mutex> lock(self->snapCoveMutex_);
                    callback = self->snapCoveMouseHandler_;
                }
                if (!callback)
                {
                    return;
                }
                SnapCoveTrackEvent event;
                event.timestampMs = source.timestampMs;
                event.x = source.x;
                event.y = source.y;
                switch (source.kind)
                {
                case snapcove::mac::MacInputKind::MouseMove:
                    event.type = SnapCoveTrackEvent::Type::MouseMove;
                    break;
                case snapcove::mac::MacInputKind::MouseDown:
                case snapcove::mac::MacInputKind::MouseUp:
                    event.type = source.kind == snapcove::mac::MacInputKind::MouseDown
                                     ? SnapCoveTrackEvent::Type::MouseDown
                                     : SnapCoveTrackEvent::Type::MouseUp;

                    event.button = source.detail;
                    break;
                case snapcove::mac::MacInputKind::Wheel:

                    if (source.horizontal || source.detail == 0)
                    {
                        return;
                    }
                    event.type = SnapCoveTrackEvent::Type::Wheel;
                    event.button = source.detail;
                    break;
                default:
                    return;
                }
                try
                {
                    callback(event);
                }
                catch (...)
                {
                }
            },
            error);
        if (!started)
        {
            std::lock_guard<std::mutex> lock(snapCoveMutex_);
            snapCoveMouseHandler_ = nullptr;
            if (error && error->isEmpty())
            {
                *error = QStringLiteral("安装鼠标钩子失败");
            }
            return false;
        }
        snapCoveMouseInstalled_ = true;
        return true;
#else
        Q_UNUSED(handler)
        if (error)
        {
            *error = QStringLiteral("仅支持 Windows、Linux/X11 与 macOS");
        }
        return false;
#endif
    }

    void uninstallMouse()
    {
#if defined(Q_OS_WIN)
        HHOOK hook = snapCoveMouseEventHook.load(std::memory_order_acquire);
        if (hook)
        {
            snapCoveMouseHandlerSlot.set(nullptr);
            int waitedMs = 0;
            while (snapCoveMouseCallbacksInFlight.load(std::memory_order_acquire) > 0 &&
                   waitedMs < snapCoveUninstallTimeoutMs)
            {
                std::this_thread::sleep_for(std::chrono::milliseconds(1));
                ++waitedMs;
            }
            UnhookWindowsHookEx(hook);
            snapCoveMouseEventHook.store(nullptr, std::memory_order_release);
            snapCoveMouseHandlerSlot.set(nullptr);
        }
#elif defined(Q_OS_LINUX)
        if (snapCoveMouseInstalled_)
        {
            snapCoveMouseMonitor_.stop();
            snapCoveMouseInstalled_ = false;
        }
        std::lock_guard<std::mutex> lock(snapCoveMutex_);
        snapCoveMouseHandler_ = nullptr;
#elif defined(Q_OS_MACOS)
        if (snapCoveMouseInstalled_)
        {
            snapcove::mac::inputMonitorRemoveMouse(this);
            snapCoveMouseInstalled_ = false;
        }
        std::lock_guard<std::mutex> lock(snapCoveMutex_);
        snapCoveMouseHandler_ = nullptr;
#endif
    }

    bool installKeyboard(SnapCoveInputEventHook::KeyboardHandler handler, QString* error)
    {
#if defined(Q_OS_WIN)
        if (snapCoveKeyboardEventHook.load(std::memory_order_acquire))
        {
            if (error)
            {
                *error = QStringLiteral("键盘钩子已由其他实例安装");
            }
            return false;
        }
        snapCoveKeyboardHandlerSlot.set(std::make_shared<KeyboardHandler>(std::move(handler)));
        HHOOK hook = SetWindowsHookExW(WH_KEYBOARD_LL, snapCoveLowLevelKeyboardProc, nullptr, 0);
        if (!hook)
        {
            snapCoveKeyboardHandlerSlot.set(nullptr);
            if (error)
            {
                *error = QStringLiteral("安装键盘钩子失败 (%1)").arg(GetLastError());
            }
            return false;
        }
        snapCoveKeyboardEventHook.store(hook, std::memory_order_release);
        return true;
#elif defined(Q_OS_LINUX)
        if (snapcove::snapCoveIsWaylandSession())
        {
            if (error)
            {
                *error = QStringLiteral("Wayland 会话不支持全局键盘钩子");
            }
            return false;
        }
        uninstallKeyboard();
        {
            std::lock_guard<std::mutex> lock(snapCoveMutex_);
            snapCoveKeyboardHandler_ = std::move(handler);
        }
        const bool started = snapCoveKeyboardMonitor_.startRaw(
            [this](snapcove::x11::RawEventKind kind, int detail, unsigned int state,
                   const QPoint& pointer)
            {
                Q_UNUSED(state)
                Q_UNUSED(pointer)
                if (kind != snapcove::x11::RawEventKind::KeyDown &&
                    kind != snapcove::x11::RawEventKind::KeyUp)
                {
                    return;
                }
                KeyboardHandler callback;
                {
                    std::lock_guard<std::mutex> lock(snapCoveMutex_);
                    callback = snapCoveKeyboardHandler_;
                }
                if (!callback)
                {
                    return;
                }
                SnapCoveTrackEvent event;
                event.type = kind == snapcove::x11::RawEventKind::KeyDown
                                 ? SnapCoveTrackEvent::Type::KeyDown
                                 : SnapCoveTrackEvent::Type::KeyUp;

                event.key = detail;
                event.extended = (detail & 0xFF00) == 0xFF00;
                try
                {
                    callback(event);
                }
                catch (...)
                {
                }
            },
            error);
        if (!started)
        {
            std::lock_guard<std::mutex> lock(snapCoveMutex_);
            snapCoveKeyboardHandler_ = nullptr;
            if (error && error->isEmpty())
            {
                *error = QStringLiteral("安装键盘钩子失败");
            }
            return false;
        }
        snapCoveKeyboardInstalled_ = true;
        return true;
#elif defined(Q_OS_MACOS)
        uninstallKeyboard();
        {
            std::lock_guard<std::mutex> lock(snapCoveMutex_);
            snapCoveKeyboardHandler_ = std::move(handler);
        }
        const bool started = snapcove::mac::inputMonitorAddKeyboard(
            this, this,
            [](void* context, const snapcove::mac::MacInputEvent& source)
            {
                auto* self = static_cast<Impl*>(context);
                if (!self)
                {
                    return;
                }
                if (source.kind != snapcove::mac::MacInputKind::KeyDown &&
                    source.kind != snapcove::mac::MacInputKind::KeyUp)
                {
                    return;
                }
                KeyboardHandler callback;
                {
                    std::lock_guard<std::mutex> lock(self->snapCoveMutex_);
                    callback = self->snapCoveKeyboardHandler_;
                }
                if (!callback)
                {
                    return;
                }
                SnapCoveTrackEvent event;
                event.timestampMs = source.timestampMs;
                event.type = source.kind == snapcove::mac::MacInputKind::KeyDown
                                 ? SnapCoveTrackEvent::Type::KeyDown
                                 : SnapCoveTrackEvent::Type::KeyUp;

                event.key = source.detail;
                event.extended = false;
                try
                {
                    callback(event);
                }
                catch (...)
                {
                }
            },
            error);
        if (!started)
        {
            std::lock_guard<std::mutex> lock(snapCoveMutex_);
            snapCoveKeyboardHandler_ = nullptr;
            if (error && error->isEmpty())
            {
                *error = QStringLiteral("安装键盘钩子失败");
            }
            return false;
        }
        snapCoveKeyboardInstalled_ = true;
        return true;
#else
        Q_UNUSED(handler)
        if (error)
        {
            *error = QStringLiteral("仅支持 Windows、Linux/X11 与 macOS");
        }
        return false;
#endif
    }

    void uninstallKeyboard()
    {
#if defined(Q_OS_WIN)
        HHOOK hook = snapCoveKeyboardEventHook.load(std::memory_order_acquire);
        if (hook)
        {
            snapCoveKeyboardHandlerSlot.set(nullptr);
            int waitedMs = 0;
            while (snapCoveKeyboardCallbacksInFlight.load(std::memory_order_acquire) > 0 &&
                   waitedMs < snapCoveUninstallTimeoutMs)
            {
                std::this_thread::sleep_for(std::chrono::milliseconds(1));
                ++waitedMs;
            }
            UnhookWindowsHookEx(hook);
            snapCoveKeyboardEventHook.store(nullptr, std::memory_order_release);
            snapCoveKeyboardHandlerSlot.set(nullptr);
        }
#elif defined(Q_OS_LINUX)
        if (snapCoveKeyboardInstalled_)
        {
            snapCoveKeyboardMonitor_.stop();
            snapCoveKeyboardInstalled_ = false;
        }
        std::lock_guard<std::mutex> lock(snapCoveMutex_);
        snapCoveKeyboardHandler_ = nullptr;
#elif defined(Q_OS_MACOS)
        if (snapCoveKeyboardInstalled_)
        {
            snapcove::mac::inputMonitorRemoveKeyboard(this);
            snapCoveKeyboardInstalled_ = false;
        }
        std::lock_guard<std::mutex> lock(snapCoveMutex_);
        snapCoveKeyboardHandler_ = nullptr;
#endif
    }

#if defined(Q_OS_LINUX)
    bool isMouseInstalled() const
    {
        return snapCoveMouseInstalled_;
    }
    bool isKeyboardInstalled() const
    {
        return snapCoveKeyboardInstalled_;
    }

    std::mutex snapCoveMutex_;
    MouseHandler snapCoveMouseHandler_;
    KeyboardHandler snapCoveKeyboardHandler_;
    snapcove::x11::GlobalInputMonitor snapCoveMouseMonitor_;
    snapcove::x11::GlobalInputMonitor snapCoveKeyboardMonitor_;
    bool snapCoveMouseInstalled_ = false;
    bool snapCoveKeyboardInstalled_ = false;
#elif defined(Q_OS_MACOS)
    bool isMouseInstalled() const
    {
        return snapCoveMouseInstalled_;
    }
    bool isKeyboardInstalled() const
    {
        return snapCoveKeyboardInstalled_;
    }

    std::mutex snapCoveMutex_;
    MouseHandler snapCoveMouseHandler_;
    KeyboardHandler snapCoveKeyboardHandler_;
    bool snapCoveMouseInstalled_ = false;
    bool snapCoveKeyboardInstalled_ = false;
#endif
};

SnapCoveInputEventHook::SnapCoveInputEventHook() : snapCoveImpl_(new Impl) {}

SnapCoveInputEventHook::~SnapCoveInputEventHook() = default;

bool SnapCoveInputEventHook::installMouse(MouseHandler handler, QString* error)
{
    return snapCoveImpl_->installMouse(std::move(handler), error);
}

void SnapCoveInputEventHook::uninstallMouse()
{
    snapCoveImpl_->uninstallMouse();
}

bool SnapCoveInputEventHook::mouseInstalled() const
{
#if defined(Q_OS_WIN)
    return snapCoveMouseEventHook.load(std::memory_order_acquire) != nullptr;
#elif defined(Q_OS_LINUX) || defined(Q_OS_MACOS)
    return snapCoveImpl_->isMouseInstalled();
#else
    return false;
#endif
}

bool SnapCoveInputEventHook::installKeyboard(KeyboardHandler handler, QString* error)
{
    return snapCoveImpl_->installKeyboard(std::move(handler), error);
}

void SnapCoveInputEventHook::uninstallKeyboard()
{
    snapCoveImpl_->uninstallKeyboard();
}

bool SnapCoveInputEventHook::keyboardInstalled() const
{
#if defined(Q_OS_WIN)
    return snapCoveKeyboardEventHook.load(std::memory_order_acquire) != nullptr;
#elif defined(Q_OS_LINUX) || defined(Q_OS_MACOS)
    return snapCoveImpl_->isKeyboardInstalled();
#else
    return false;
#endif
}

}
