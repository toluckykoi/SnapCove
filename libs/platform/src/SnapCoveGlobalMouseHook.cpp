// @Author      ：幸运锦鲤
// @Time        : 2026-11-16
// @version     : C++
// @Update time : 2026-12-23
// @Description : 全局鼠标钩子实现

#include <snapcove/SnapCoveGlobalMouseHook.h>

#include <snapcove/SnapCoveLog.h>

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
#include <snapcove/SnapCoveX11Support.h>

#include <mutex>
#endif

namespace snapcove
{

#if defined(Q_OS_WIN)

namespace
{

class SnapCoveWheelHandlerSlot
{
  public:
    std::shared_ptr<SnapCoveGlobalMouseHook::WheelHandler> get()
    {
        while (snapCoveLock_.test_and_set(std::memory_order_acquire))
        {
            std::this_thread::yield();
        }
        std::shared_ptr<SnapCoveGlobalMouseHook::WheelHandler> handler = snapCoveHandler_;
        snapCoveLock_.clear(std::memory_order_release);
        return handler;
    }

    void set(std::shared_ptr<SnapCoveGlobalMouseHook::WheelHandler> handler)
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
    std::shared_ptr<SnapCoveGlobalMouseHook::WheelHandler> snapCoveHandler_;
};

SnapCoveWheelHandlerSlot snapCoveWheelHandlerSlot;
std::atomic<int> snapCoveWheelCallbacksInFlight{0};
std::atomic<HHOOK> snapCoveMouseHookHandle{nullptr};

LRESULT CALLBACK snapCoveLowLevelMouseProc(int code, WPARAM wParam, LPARAM lParam)
{
    if (code == HC_ACTION)
    {
        std::shared_ptr<SnapCoveGlobalMouseHook::WheelHandler> handler =
            snapCoveWheelHandlerSlot.get();
        if (handler)
        {
            snapCoveWheelCallbacksInFlight.fetch_add(1, std::memory_order_acq_rel);
            const auto* info = reinterpret_cast<const MSLLHOOKSTRUCT*>(lParam);
            if (info)
            {
                int delta = 0;
                bool isWheel = false;
                SnapCoveScrollAxis axis = SnapCoveScrollAxis::Vertical;
                switch (wParam)
                {
                case WM_MOUSEWHEEL:
                    delta = int(short(HIWORD(info->mouseData)));
                    axis = SnapCoveScrollAxis::Vertical;
                    if ((GetAsyncKeyState(VK_SHIFT) & 0x8000) != 0)
                    {
                        axis = SnapCoveScrollAxis::Horizontal;
                        delta = -delta;
                    }
                    isWheel = true;
                    break;
                case WM_MOUSEHWHEEL:
                    delta = int(short(HIWORD(info->mouseData)));
                    axis = SnapCoveScrollAxis::Horizontal;
                    isWheel = true;
                    break;
                default:
                    break;
                }
                const bool injected = (info->flags & LLMHF_INJECTED) != 0 ||
                                      (info->flags & LLMHF_LOWER_IL_INJECTED) != 0;
                if (isWheel && delta != 0 && !injected)
                {
                    try
                    {
                        (*handler)(delta, QPoint(int(info->pt.x), int(info->pt.y)), axis);
                    }
                    catch (...)
                    {
                    }
                }
            }
            snapCoveWheelCallbacksInFlight.fetch_sub(1, std::memory_order_acq_rel);
        }
    }
    return CallNextHookEx(snapCoveMouseHookHandle.load(std::memory_order_acquire), code, wParam,
                          lParam);
}

}

class SnapCoveGlobalMouseHook::Impl
{
  public:
    ~Impl()
    {
        uninstall();
    }

    bool install(WheelHandler handler, QString* error)
    {
        if (!handler)
        {
            if (error)
            {
                *error = QStringLiteral("滚轮钩子回调为空");
            }
            return false;
        }
        uninstall();

        snapCoveWheelHandlerSlot.set(std::make_shared<WheelHandler>(std::move(handler)));
        HHOOK hook = SetWindowsHookExW(WH_MOUSE_LL, snapCoveLowLevelMouseProc, nullptr, 0);
        if (!hook)
        {
            const DWORD nativeError = GetLastError();
            snapCoveWheelHandlerSlot.set(nullptr);
            if (error)
            {
                *error = QStringLiteral("安装全局滚轮钩子失败，错误码 %1").arg(nativeError);
            }
            return false;
        }
        snapCoveMouseHookHandle.store(hook, std::memory_order_release);
        SNAPCOVE_LOG_INFO(logcategory::Platform,
                          QStringLiteral("全局滚轮钩子已安装（长截图手动模式）"));
        return true;
    }

    void uninstall()
    {
        HHOOK hook = snapCoveMouseHookHandle.load(std::memory_order_acquire);
        if (hook)
        {
            snapCoveWheelHandlerSlot.set(nullptr);
            int waitedMs = 0;
            while (snapCoveWheelCallbacksInFlight.load(std::memory_order_acquire) > 0 &&
                   waitedMs < 200)
            {
                std::this_thread::sleep_for(std::chrono::milliseconds(1));
                ++waitedMs;
            }
            UnhookWindowsHookEx(hook);
            snapCoveMouseHookHandle.store(nullptr, std::memory_order_release);
            SNAPCOVE_LOG_INFO(logcategory::Platform, QStringLiteral("全局滚轮钩子已卸载"));
        }
        snapCoveWheelHandlerSlot.set(nullptr);
    }

    bool isInstalled() const
    {
        return snapCoveMouseHookHandle.load(std::memory_order_acquire) != nullptr;
    }
};

#elif defined(Q_OS_LINUX)

class SnapCoveGlobalMouseHook::Impl
{
  public:
    ~Impl()
    {
        uninstall();
    }

    bool install(WheelHandler handler, QString* error)
    {
        if (!handler)
        {
            if (error)
            {
                *error = QStringLiteral("滚轮钩子回调为空");
            }
            return false;
        }
        uninstall();

        {
            std::lock_guard<std::mutex> lock(snapCoveMutex_);
            snapCoveHandler_ = std::move(handler);
        }
        const bool started = snapCoveMonitor_.start(
            [this](int delta, const QPoint& point, bool horizontal)
            {
                WheelHandler callback;
                {
                    std::lock_guard<std::mutex> lock(snapCoveMutex_);
                    callback = snapCoveHandler_;
                }
                if (!callback || delta == 0)
                {
                    return;
                }

                const int windowsDelta = horizontal ? delta : -delta;
                try
                {
                    callback(windowsDelta, point,
                             horizontal ? SnapCoveScrollAxis::Horizontal
                                        : SnapCoveScrollAxis::Vertical);
                }
                catch (...)
                {
                }
            },
            nullptr, error);
        if (!started)
        {
            std::lock_guard<std::mutex> lock(snapCoveMutex_);
            snapCoveHandler_ = nullptr;
            return false;
        }
        snapCoveInstalled_ = true;
        SNAPCOVE_LOG_INFO(logcategory::Platform,
                          QStringLiteral("全局滚轮钩子已安装（长截图手动模式，XInput2）"));
        return true;
    }

    void uninstall()
    {
        {
            std::lock_guard<std::mutex> lock(snapCoveMutex_);
            snapCoveHandler_ = nullptr;
        }
        if (snapCoveInstalled_)
        {
            snapCoveMonitor_.stop();
            snapCoveInstalled_ = false;
            SNAPCOVE_LOG_INFO(logcategory::Platform, QStringLiteral("全局滚轮钩子已卸载"));
        }
    }

    bool isInstalled() const
    {
        return snapCoveInstalled_;
    }

  private:
    snapcove::x11::GlobalInputMonitor snapCoveMonitor_;
    mutable std::mutex snapCoveMutex_;
    WheelHandler snapCoveHandler_;
    bool snapCoveInstalled_ = false;
};

#elif defined(Q_OS_MACOS)

class SnapCoveGlobalMouseHook::Impl
{
  public:
    ~Impl()
    {
        uninstall();
    }

    bool install(WheelHandler handler, QString* error)
    {
        if (!handler)
        {
            if (error)
            {
                *error = QStringLiteral("滚轮钩子回调为空");
            }
            return false;
        }
        uninstall();
        {
            std::lock_guard<std::mutex> lock(snapCoveMutex_);
            snapCoveHandler_ = std::move(handler);
        }

        const bool started = snapcove::mac::inputMonitorAddMouse(
            this, this,
            [](void* context, const snapcove::mac::MacInputEvent& event)
            {
                if (event.kind != snapcove::mac::MacInputKind::Wheel)
                {
                    return;
                }
                auto* self = static_cast<Impl*>(context);
                if (!self)
                {
                    return;
                }
                WheelHandler callback;
                {
                    std::lock_guard<std::mutex> lock(self->snapCoveMutex_);
                    callback = self->snapCoveHandler_;
                }
                if (!callback || event.detail == 0)
                {
                    return;
                }

                try
                {
                    callback(event.detail, QPoint(event.x, event.y),
                             event.horizontal ? SnapCoveScrollAxis::Horizontal
                                              : SnapCoveScrollAxis::Vertical);
                }
                catch (...)
                {
                }
            },
            error);
        if (!started)
        {
            std::lock_guard<std::mutex> lock(snapCoveMutex_);
            snapCoveHandler_ = nullptr;
            return false;
        }
        snapCoveInstalled_ = true;
        SNAPCOVE_LOG_INFO(logcategory::Platform,
                          QStringLiteral("全局滚轮钩子已安装（长截图手动模式，CGEventTap）"));
        return true;
    }

    void uninstall()
    {
        {
            std::lock_guard<std::mutex> lock(snapCoveMutex_);
            snapCoveHandler_ = nullptr;
        }
        if (snapCoveInstalled_)
        {
            snapcove::mac::inputMonitorRemoveMouse(this);
            snapCoveInstalled_ = false;
            SNAPCOVE_LOG_INFO(logcategory::Platform, QStringLiteral("全局滚轮钩子已卸载"));
        }
    }

    bool isInstalled() const
    {
        return snapCoveInstalled_;
    }

  private:
    mutable std::mutex snapCoveMutex_;
    WheelHandler snapCoveHandler_;
    bool snapCoveInstalled_ = false;
};

#else

class SnapCoveGlobalMouseHook::Impl
{
  public:
    bool install(WheelHandler, QString* error)
    {
        if (error)
        {
            *error = QStringLiteral("全局滚轮钩子暂仅支持 Windows、Linux/X11 与 macOS");
        }
        return false;
    }
    void uninstall() {}
    bool isInstalled() const
    {
        return false;
    }
};

#endif

SnapCoveGlobalMouseHook::SnapCoveGlobalMouseHook() : snapCoveImpl_(std::make_unique<Impl>()) {}

SnapCoveGlobalMouseHook::~SnapCoveGlobalMouseHook() = default;

bool SnapCoveGlobalMouseHook::install(WheelHandler handler, QString* error)
{
    return snapCoveImpl_->install(std::move(handler), error);
}

void SnapCoveGlobalMouseHook::uninstall()
{
    snapCoveImpl_->uninstall();
}

bool SnapCoveGlobalMouseHook::isInstalled() const
{
    return snapCoveImpl_->isInstalled();
}

}
