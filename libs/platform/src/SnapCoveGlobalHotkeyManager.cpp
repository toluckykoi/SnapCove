// @Author      ：幸运锦鲤
// @Time        : 2026-11-12
// @version     : C++
// @Update time : 2026-12-23
// @Description : 全局热键注册与管理实现

#include <snapcove/SnapCoveGlobalHotkeyManager.h>

#include <snapcove/SnapCoveLog.h>

#include <QCoreApplication>
#include <QHash>
#include <QSet>
#include <QStringList>
#include <QThread>
#include <QVector>

#include <algorithm>
#include <atomic>
#include <exception>
#include <functional>
#include <mutex>
#include <thread>

#if defined(Q_OS_WIN)
#include <windows.h>
#elif defined(Q_OS_MACOS)
#include <snapcove/SnapCoveMacSupport.h>
#elif defined(Q_OS_LINUX)
#include <snapcove/SnapCoveGnomeShortcutSync.h>
#include <snapcove/SnapCoveLinuxSession.h>
#include <snapcove/SnapCoveX11Support.h>

#include <X11/XKBlib.h>
#include <X11/Xlib.h>
#include <X11/extensions/XInput2.h>
#include <X11/keysym.h>
#include <chrono>
#include <poll.h>
#endif

namespace snapcove
{

constexpr int snapCoveHotkeyFirstId = 1;
constexpr int snapCoveHotkeyLastId = 0xBFFF;

#if defined(Q_OS_WIN)

namespace
{

constexpr wchar_t snapCoveHotkeyWindowClass[] = L"SnapCove.GlobalHotkeyWindow";

void snapCoveEnsureWindowClass()
{
    static std::once_flag once;
    std::call_once(
        once,
        []
        {
            WNDCLASSEXW windowClass{};
            windowClass.cbSize = sizeof(windowClass);
            windowClass.lpfnWndProc = [](HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam)
            {
                if (message == WM_NCCREATE)
                {
                    auto* createStruct = reinterpret_cast<CREATESTRUCTW*>(lParam);
                    SetWindowLongPtrW(hwnd, GWLP_USERDATA,
                                      reinterpret_cast<LONG_PTR>(createStruct->lpCreateParams));
                }
                auto* callback = reinterpret_cast<std::function<void(unsigned)>*>(
                    GetWindowLongPtrW(hwnd, GWLP_USERDATA));
                if (message == WM_HOTKEY && callback && *callback)
                {
                    try
                    {
                        (*callback)(static_cast<unsigned>(wParam));
                    }
                    catch (...)
                    {
                    }
                    return LRESULT(0);
                }
                if (message == WM_NCDESTROY)
                {
                    SetWindowLongPtrW(hwnd, GWLP_USERDATA, 0);
                }
                return DefWindowProcW(hwnd, message, wParam, lParam);
            };
            windowClass.hInstance = GetModuleHandleW(nullptr);
            windowClass.lpszClassName = snapCoveHotkeyWindowClass;
            if (!RegisterClassExW(&windowClass))
            {
                SNAPCOVE_LOG_WARN(logcategory::Platform,
                                  QStringLiteral("注册全局热键窗口类失败: %1").arg(GetLastError()));
            }
        });
}

bool snapCoveMapKey(const QKeyCombination& combination, UINT* virtualKey)
{
    const int key = combination.key();
    const Qt::KeyboardModifiers modifiers = combination.keyboardModifiers();
    const bool keypad = modifiers.testFlag(Qt::KeypadModifier);

    if (key >= Qt::Key_A && key <= Qt::Key_Z)
    {
        *virtualKey = UINT('A' + (key - Qt::Key_A));
        return true;
    }
    if (key >= Qt::Key_0 && key <= Qt::Key_9)
    {
        *virtualKey = keypad ? UINT(VK_NUMPAD0 + (key - Qt::Key_0)) : UINT('0' + (key - Qt::Key_0));
        return true;
    }
    if (key >= Qt::Key_F1 && key <= Qt::Key_F24)
    {
        *virtualKey = UINT(VK_F1 + (key - Qt::Key_F1));
        return true;
    }

    switch (key)
    {
    case Qt::Key_Escape:
        *virtualKey = VK_ESCAPE;
        return true;
    case Qt::Key_Tab:
        *virtualKey = VK_TAB;
        return true;
    case Qt::Key_Backspace:
        *virtualKey = VK_BACK;
        return true;
    case Qt::Key_Return:
    case Qt::Key_Enter:
        *virtualKey = VK_RETURN;
        return true;
    case Qt::Key_Insert:
        *virtualKey = VK_INSERT;
        return true;
    case Qt::Key_Delete:
        *virtualKey = VK_DELETE;
        return true;
    case Qt::Key_Home:
        *virtualKey = VK_HOME;
        return true;
    case Qt::Key_End:
        *virtualKey = VK_END;
        return true;
    case Qt::Key_PageUp:
        *virtualKey = VK_PRIOR;
        return true;
    case Qt::Key_PageDown:
        *virtualKey = VK_NEXT;
        return true;
    case Qt::Key_Left:
        *virtualKey = VK_LEFT;
        return true;
    case Qt::Key_Right:
        *virtualKey = VK_RIGHT;
        return true;
    case Qt::Key_Up:
        *virtualKey = VK_UP;
        return true;
    case Qt::Key_Down:
        *virtualKey = VK_DOWN;
        return true;
    case Qt::Key_Space:
        *virtualKey = VK_SPACE;
        return true;
    case Qt::Key_Pause:
        *virtualKey = VK_PAUSE;
        return true;
    case Qt::Key_Print:
        *virtualKey = VK_SNAPSHOT;
        return true;
    case Qt::Key_ScrollLock:
        *virtualKey = VK_SCROLL;
        return true;
    case Qt::Key_CapsLock:
        *virtualKey = VK_CAPITAL;
        return true;
    case Qt::Key_Menu:
        *virtualKey = VK_APPS;
        return true;
    case Qt::Key_Help:
        *virtualKey = VK_HELP;
        return true;
    case Qt::Key_Semicolon:
        *virtualKey = VK_OEM_1;
        return true;
    case Qt::Key_Equal:
        *virtualKey = VK_OEM_PLUS;
        return true;
    case Qt::Key_Comma:
        *virtualKey = VK_OEM_COMMA;
        return true;
    case Qt::Key_Minus:
        *virtualKey = VK_OEM_MINUS;
        return true;
    case Qt::Key_Period:
        *virtualKey = VK_OEM_PERIOD;
        return true;
    case Qt::Key_Slash:
        *virtualKey = VK_OEM_2;
        return true;
    case Qt::Key_QuoteLeft:
        *virtualKey = VK_OEM_3;
        return true;
    case Qt::Key_BracketLeft:
        *virtualKey = VK_OEM_4;
        return true;
    case Qt::Key_Backslash:
        *virtualKey = VK_OEM_5;
        return true;
    case Qt::Key_BracketRight:
        *virtualKey = VK_OEM_6;
        return true;
    case Qt::Key_Apostrophe:
        *virtualKey = VK_OEM_7;
        return true;
    case Qt::Key_MediaPlay:
        *virtualKey = VK_MEDIA_PLAY_PAUSE;
        return true;
    case Qt::Key_MediaStop:
        *virtualKey = VK_MEDIA_STOP;
        return true;
    case Qt::Key_MediaPrevious:
        *virtualKey = VK_MEDIA_PREV_TRACK;
        return true;
    case Qt::Key_MediaNext:
        *virtualKey = VK_MEDIA_NEXT_TRACK;
        return true;
    case Qt::Key_VolumeUp:
        *virtualKey = VK_VOLUME_UP;
        return true;
    case Qt::Key_VolumeDown:
        *virtualKey = VK_VOLUME_DOWN;
        return true;
    case Qt::Key_VolumeMute:
        *virtualKey = VK_VOLUME_MUTE;
        return true;
    default:
        return false;
    }
}

bool snapCoveMapModifiers(Qt::KeyboardModifiers modifiers, UINT* nativeModifiers)
{
    UINT result = MOD_NOREPEAT;
    if (modifiers.testFlag(Qt::ShiftModifier))
    {
        result |= MOD_SHIFT;
    }
    if (modifiers.testFlag(Qt::ControlModifier))
    {
        result |= MOD_CONTROL;
    }
    if (modifiers.testFlag(Qt::AltModifier))
    {
        result |= MOD_ALT;
    }
    if (modifiers.testFlag(Qt::MetaModifier))
    {
        result |= MOD_WIN;
    }
    *nativeModifiers = result;
    return true;
}

}

class SnapCoveGlobalHotkeyManager::Impl
{
  public:
    ~Impl()
    {
        shutdown();
    }

    bool initialize(QString* error)
    {
        if (snapCoveWindow_)
        {
            return true;
        }
        snapCoveEnsureWindowClass();
        snapCoveCallback_ =
            new std::function<void(unsigned)>([this](unsigned id) { dispatch(id); });
        snapCoveWindow_ =
            CreateWindowExW(0, snapCoveHotkeyWindowClass, L"SnapCove", 0, 0, 0, 0, 0, HWND_MESSAGE,
                            nullptr, GetModuleHandleW(nullptr), snapCoveCallback_);
        if (!snapCoveWindow_)
        {
            delete snapCoveCallback_;
            snapCoveCallback_ = nullptr;
            if (error)
            {
                *error = QStringLiteral("创建全局热键消息窗口失败，错误码 %1").arg(GetLastError());
            }
            return false;
        }
        return true;
    }

    void shutdown()
    {
        if (!snapCoveWindow_)
        {
            return;
        }
        unregisterAll();
        DestroyWindow(snapCoveWindow_);
        snapCoveWindow_ = nullptr;
        delete snapCoveCallback_;
        snapCoveCallback_ = nullptr;
    }

    bool registerShortcut(const QString& actionId, const QKeySequence& sequence, QString* error)
    {
        if (!snapCoveWindow_)
        {
            if (error)
            {
                *error = QStringLiteral("全局热键管理器未初始化");
            }
            return false;
        }
        if (actionId.isEmpty())
        {
            if (error)
            {
                *error = QStringLiteral("动作 ID 为空");
            }
            return false;
        }
        if (sequence.isEmpty() || sequence.count() != 1)
        {
            if (error)
            {
                *error = QStringLiteral("全局热键必须是单段组合键: %1")
                             .arg(sequence.toString(QKeySequence::PortableText));
            }
            return false;
        }

        const QKeyCombination combination = sequence[0];
        UINT virtualKey = 0;
        if (!snapCoveMapKey(combination, &virtualKey))
        {
            if (error)
            {
                *error = QStringLiteral("不支持的全局热键按键: %1")
                             .arg(sequence.toString(QKeySequence::PortableText));
            }
            return false;
        }

        Qt::KeyboardModifiers modifiers = combination.keyboardModifiers();
        if (modifiers.testFlag(Qt::KeypadModifier))
        {
            modifiers &= ~Qt::KeypadModifier;
        }
        UINT nativeModifiers = 0;
        snapCoveMapModifiers(modifiers, &nativeModifiers);

        unregisterShortcut(actionId);

        int id = snapCoveNextId_;
        while (snapCoveIdToAction_.contains(id))
        {
            ++id;
            if (id > snapCoveHotkeyLastId)
            {
                id = snapCoveHotkeyFirstId;
            }
            if (id == snapCoveNextId_)
            {
                if (error)
                {
                    *error = QStringLiteral("全局热键 ID 已耗尽");
                }
                return false;
            }
        }
        snapCoveNextId_ = id + 1;
        if (snapCoveNextId_ > snapCoveHotkeyLastId)
        {
            snapCoveNextId_ = snapCoveHotkeyFirstId;
        }

        if (!RegisterHotKey(snapCoveWindow_, id, nativeModifiers, virtualKey))
        {
            const DWORD nativeError = GetLastError();
            if (error)
            {
                if (nativeError == ERROR_HOTKEY_ALREADY_REGISTERED)
                {
                    *error = QStringLiteral("快捷键 %1 已被其他程序占用")
                                 .arg(sequence.toString(QKeySequence::NativeText));
                }
                else
                {
                    *error = QStringLiteral("注册快捷键 %1 失败，错误码 %2")
                                 .arg(sequence.toString(QKeySequence::NativeText))
                                 .arg(nativeError);
                }
            }
            return false;
        }

        snapCoveIdToAction_.insert(id, actionId);
        snapCoveActionToId_.insert(actionId, id);
        return true;
    }

    void unregisterShortcut(const QString& actionId)
    {
        const auto it = snapCoveActionToId_.find(actionId);
        if (it == snapCoveActionToId_.end())
        {
            return;
        }
        const int id = it.value();
        if (snapCoveWindow_)
        {
            UnregisterHotKey(snapCoveWindow_, id);
        }
        snapCoveActionToId_.erase(it);
        snapCoveIdToAction_.remove(id);
    }

    void unregisterAll()
    {
        if (snapCoveWindow_)
        {
            for (auto it = snapCoveIdToAction_.cbegin(); it != snapCoveIdToAction_.cend(); ++it)
            {
                UnregisterHotKey(snapCoveWindow_, it.key());
            }
        }
        snapCoveIdToAction_.clear();
        snapCoveActionToId_.clear();
    }

    void dispatch(unsigned id)
    {
        std::function<void(const QString&)> handler;
        {
            std::lock_guard<std::mutex> lock(snapCoveHandlerMutex_);
            handler = snapCoveHandler_;
        }
        const QString actionId = snapCoveIdToAction_.value(int(id));
        if (actionId.isEmpty() || !handler)
        {
            return;
        }
        try
        {
            handler(actionId);
        }
        catch (const std::exception& exception)
        {
            SNAPCOVE_LOG_ERROR(logcategory::Platform,
                               QStringLiteral("全局热键回调异常 action=%1 error=%2")
                                   .arg(actionId, QString::fromUtf8(exception.what())));
        }
        catch (...)
        {
            SNAPCOVE_LOG_ERROR(logcategory::Platform,
                               QStringLiteral("全局热键回调未知异常 action=%1").arg(actionId));
        }
    }

    void setHandler(std::function<void(const QString&)> handler)
    {
        std::lock_guard<std::mutex> lock(snapCoveHandlerMutex_);
        snapCoveHandler_ = std::move(handler);
    }

    bool isRegistered(const QString& actionId) const
    {
        return snapCoveActionToId_.contains(actionId);
    }

  private:
    HWND snapCoveWindow_ = nullptr;
    std::function<void(unsigned)>* snapCoveCallback_ = nullptr;
    std::mutex snapCoveHandlerMutex_;
    std::function<void(const QString&)> snapCoveHandler_;
    QHash<int, QString> snapCoveIdToAction_;
    QHash<QString, int> snapCoveActionToId_;
    int snapCoveNextId_ = snapCoveHotkeyFirstId;
};

#elif defined(Q_OS_LINUX)

class SnapCoveGlobalHotkeyManager::Impl
{
  public:
    ~Impl()
    {
        shutdown();
    }

    bool initialize(QString* error)
    {
        std::lock_guard<std::recursive_mutex> lock(snapCoveMutex_);
        if (snapCoveWayland_)
        {
            return true;
        }
        if (snapCoveDisplay_)
        {
            return true;
        }
        if (snapcove::snapCoveIsWaylandSession())
        {
            QString reason;
            if (!SnapCoveGnomeShortcutSync::available(&reason))
            {
                if (error)
                {
                    *error = QStringLiteral("Wayland 会话全局热键需要 GNOME 自定义快捷键支持: %1")
                                 .arg(reason);
                }
                return false;
            }
            snapCoveWayland_ = true;
            SNAPCOVE_LOG_INFO(logcategory::Platform,
                              QStringLiteral("全局热键使用 GNOME 自定义快捷键通道"));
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
        snapCoveDisplay_ = XOpenDisplay(nullptr);
        if (!snapCoveDisplay_)
        {
            if (error)
            {
                *error = QStringLiteral("无法连接 X11 显示");
            }
            return false;
        }
        snapcove::x11::installErrorHandler();
        Bool detectable = False;
        XkbSetDetectableAutoRepeat(snapCoveDisplay_, True, &detectable);
        snapCoveRoot_ = DefaultRootWindow(snapCoveDisplay_);
        snapCoveSetupRawKeyChannel();
        XFlush(snapCoveDisplay_);

        snapCoveRunning_.store(true);
        snapCoveThread_ = std::thread([this] { snapCoveRunLoop(); });
        return true;
    }

    void shutdown()
    {
        {
            std::lock_guard<std::recursive_mutex> lock(snapCoveMutex_);
            if (snapCoveWayland_)
            {
                unregisterAllLocked();
                snapCoveWayland_ = false;
                return;
            }
            if (!snapCoveDisplay_)
            {
                return;
            }
            snapCoveRunning_.store(false);
        }
        if (snapCoveThread_.joinable())
        {
            snapCoveThread_.join();
        }
        std::lock_guard<std::recursive_mutex> lock(snapCoveMutex_);
        unregisterAllLocked();
        snapCoveRawKeysReady_ = false;
        snapCoveXiOpcode_ = 0;
        snapCoveRawPressed_.clear();
        snapCoveRawLastPressMs_.clear();
        snapCoveLastFireMs_.clear();
        if (snapCoveRawKeysReady_ && snapCoveDisplay_)
        {

            unsigned char mask[XIMaskLen(XI_LASTEVENT)]{};
            XIEventMask eventMask{};
            eventMask.deviceid = XIAllDevices;
            eventMask.mask_len = sizeof(mask);
            eventMask.mask = mask;
            XISelectEvents(snapCoveDisplay_, snapCoveRoot_, &eventMask, 1);
            XSync(snapCoveDisplay_, False);
        }
        XCloseDisplay(snapCoveDisplay_);
        snapCoveDisplay_ = nullptr;
        snapCoveRoot_ = 0;
    }

    bool registerShortcut(const QString& actionId, const QKeySequence& sequence, QString* error)
    {
        std::lock_guard<std::recursive_mutex> lock(snapCoveMutex_);
        if (snapCoveWayland_)
        {
            return registerWaylandShortcutLocked(actionId, sequence, error);
        }
        if (!snapCoveDisplay_)
        {
            if (error)
            {
                *error = QStringLiteral("全局热键管理器未初始化");
            }
            return false;
        }
        if (actionId.isEmpty())
        {
            if (error)
            {
                *error = QStringLiteral("动作 ID 为空");
            }
            return false;
        }
        if (sequence.isEmpty() || sequence.count() != 1)
        {
            if (error)
            {
                *error = QStringLiteral("全局热键必须是单段组合键: %1")
                             .arg(sequence.toString(QKeySequence::PortableText));
            }
            return false;
        }

        const QKeyCombination combination = sequence[0];
        const unsigned long keySym = snapcove::x11::keySymbolForQtKey(combination.key());
        const KeyCode keyCode = keySym ? XKeysymToKeycode(snapCoveDisplay_, KeySym(keySym)) : 0;
        if (!keySym || !keyCode)
        {
            if (error)
            {
                *error = QStringLiteral("不支持的全局热键按键: %1")
                             .arg(sequence.toString(QKeySequence::PortableText));
            }
            return false;
        }

        Qt::KeyboardModifiers modifiers = combination.keyboardModifiers();
        modifiers &= ~Qt::KeypadModifier;
        unsigned int nativeModifiers = 0;
        if (modifiers.testFlag(Qt::ShiftModifier))
        {
            nativeModifiers |= ShiftMask;
        }
        if (modifiers.testFlag(Qt::ControlModifier))
        {
            nativeModifiers |= ControlMask;
        }
        if (modifiers.testFlag(Qt::AltModifier))
        {
            nativeModifiers |= Mod1Mask;
        }
        if (modifiers.testFlag(Qt::MetaModifier))
        {
            nativeModifiers |= Mod4Mask;
        }

        unregisterShortcutLocked(actionId);

        int id = snapCoveNextId_;
        while (snapCoveIdToAction_.contains(id))
        {
            ++id;
            if (id > snapCoveHotkeyLastId)
            {
                id = snapCoveHotkeyFirstId;
            }
            if (id == snapCoveNextId_)
            {
                if (error)
                {
                    *error = QStringLiteral("全局热键 ID 已耗尽");
                }
                return false;
            }
        }
        snapCoveNextId_ = id + 1;
        if (snapCoveNextId_ > snapCoveHotkeyLastId)
        {
            snapCoveNextId_ = snapCoveHotkeyFirstId;
        }

        const unsigned int lockedModifiers[] = {
            nativeModifiers,
            nativeModifiers | Mod2Mask,
            nativeModifiers | LockMask,
            nativeModifiers | LockMask | Mod2Mask,
        };
        x11::clearLastErrorCode();
        for (const unsigned int variant : lockedModifiers)
        {
            XGrabKey(snapCoveDisplay_, int(keyCode), variant, snapCoveRoot_, False, GrabModeAsync,
                     GrabModeAsync);
        }
        XSync(snapCoveDisplay_, False);
        const int grabError = x11::lastErrorCode();
        if (grabError != 0)
        {
            for (const unsigned int variant : lockedModifiers)
            {
                XUngrabKey(snapCoveDisplay_, int(keyCode), variant, snapCoveRoot_);
            }
            XSync(snapCoveDisplay_, False);
            if (error)
            {
                if (grabError == BadAccess)
                {
                    *error = QStringLiteral("快捷键 %1 已被其他程序占用")
                                 .arg(sequence.toString(QKeySequence::NativeText));
                }
                else
                {
                    *error = QStringLiteral("注册快捷键 %1 失败，错误码 %2")
                                 .arg(sequence.toString(QKeySequence::NativeText))
                                 .arg(grabError);
                }
            }
            return false;
        }

        GrabEntry entry;
        entry.id = id;
        entry.keyCode = keyCode;
        entry.modifiers = nativeModifiers;
        snapCoveGrabs_.append(entry);
        snapCoveIdToGrab_.insert(id, entry);
        snapCoveIdToAction_.insert(id, actionId);
        snapCoveActionToId_.insert(actionId, id);
        return true;
    }

    void unregisterShortcut(const QString& actionId)
    {
        std::lock_guard<std::recursive_mutex> lock(snapCoveMutex_);
        unregisterShortcutLocked(actionId);
    }

    void unregisterAll()
    {
        std::lock_guard<std::recursive_mutex> lock(snapCoveMutex_);
        unregisterAllLocked();
    }

    void setHandler(std::function<void(const QString&)> handler)
    {
        std::lock_guard<std::mutex> lock(snapCoveHandlerMutex_);
        snapCoveHandler_ = std::move(handler);
    }

    bool isRegistered(const QString& actionId) const
    {
        std::lock_guard<std::recursive_mutex> lock(snapCoveMutex_);
        if (snapCoveWayland_)
        {
            return snapCoveWaylandShortcuts_.contains(actionId);
        }
        return snapCoveActionToId_.contains(actionId);
    }

  private:
    struct GrabEntry
    {
        int id = 0;
        KeyCode keyCode = 0;
        unsigned int modifiers = 0;
    };

    static QString snapCoveWaylandShortcutName(const QString& actionId)
    {
        static const QHash<QString, QString> names = {
            {QStringLiteral("snapcove.capture.region"), QStringLiteral("SnapCove 区域截图")},
            {QStringLiteral("snapcove.capture.fullscreen"), QStringLiteral("SnapCove 全屏截图")},
            {QStringLiteral("snapcove.capture.currentScreen"),
             QStringLiteral("SnapCove 当前屏幕截图")},
            {QStringLiteral("snapcove.capture.translate"), QStringLiteral("SnapCove 截图翻译")},
            {QStringLiteral("snapcove.capture.longShot"), QStringLiteral("SnapCove 长截图")},
            {QStringLiteral("snapcove.translate.text"), QStringLiteral("SnapCove 文本翻译")},
            {QStringLiteral("snapcove.pin.capture"), QStringLiteral("SnapCove 贴图截图")},
            {QStringLiteral("snapcove.pin.clipboard"), QStringLiteral("SnapCove 贴图剪贴板")},
            {QStringLiteral("snapcove.pin.file"), QStringLiteral("SnapCove 贴图文件")},
            {QStringLiteral("snapcove.pin.toggleAll"), QStringLiteral("SnapCove 显示/隐藏贴图")},
            {QStringLiteral("snapcove.pin.restoreLast"), QStringLiteral("SnapCove 恢复最近贴图")},
            {QStringLiteral("snapcove.pin.group"), QStringLiteral("SnapCove 贴图分组")},
            {QStringLiteral("snapcove.pin.closeAll"), QStringLiteral("SnapCove 关闭全部贴图")},
            {QStringLiteral("snapcove.pin.disableMouseThrough"),
             QStringLiteral("SnapCove 取消贴图穿透")},
            {QStringLiteral("snapcove.history.prevShot"), QStringLiteral("SnapCove 上一张历史")},
            {QStringLiteral("snapcove.history.nextShot"), QStringLiteral("SnapCove 下一张历史")},
            {QStringLiteral("snapcove.history.prevArea"), QStringLiteral("SnapCove 上一选区")},
            {QStringLiteral("snapcove.history.nextArea"), QStringLiteral("SnapCove 下一选区")},
            {QStringLiteral("snapcove.clipboard.hotkey.1"),
             QStringLiteral("SnapCove 剪贴板快捷粘贴")},
        };
        const auto it = names.constFind(actionId);
        if (it != names.constEnd())
        {
            return it.value();
        }
        return QStringLiteral("SnapCove %1").arg(actionId);
    }

    bool registerWaylandShortcutLocked(const QString& actionId, const QKeySequence& sequence,
                                       QString* error)
    {
        if (actionId.isEmpty())
        {
            if (error)
            {
                *error = QStringLiteral("动作 ID 为空");
            }
            return false;
        }
        if (sequence.isEmpty() || sequence.count() != 1)
        {
            if (error)
            {
                *error = QStringLiteral("全局热键必须是单段组合键: %1")
                             .arg(sequence.toString(QKeySequence::PortableText));
            }
            return false;
        }
        const Qt::KeyboardModifiers modifiers = sequence[0].keyboardModifiers();
        if (!modifiers.testFlag(Qt::ControlModifier) && !modifiers.testFlag(Qt::AltModifier) &&
            !modifiers.testFlag(Qt::MetaModifier))
        {
            if (error)
            {
                *error = QStringLiteral("Wayland 会话全局热键必须包含 Ctrl、Alt 或 Super 修饰键: %1")
                             .arg(sequence.toString(QKeySequence::NativeText));
            }
            return false;
        }
        bool ok = false;
        const QString accelerator = SnapCoveGnomeShortcutSync::acceleratorForSequence(sequence, &ok);
        if (!ok || accelerator.isEmpty())
        {
            if (error)
            {
                *error = QStringLiteral("不支持的全局热键按键: %1")
                             .arg(sequence.toString(QKeySequence::NativeText));
            }
            return false;
        }
        if (snapCoveWaylandShortcuts_.value(actionId) == accelerator)
        {
            return true;
        }
        QString registerError;
        if (!SnapCoveGnomeShortcutSync::registerShortcut(
                actionId, snapCoveWaylandShortcutName(actionId), accelerator, &registerError))
        {
            if (error)
            {
                *error = QStringLiteral("注册快捷键 %1 失败: %2")
                             .arg(sequence.toString(QKeySequence::NativeText), registerError);
            }
            return false;
        }
        snapCoveWaylandShortcuts_.insert(actionId, accelerator);
        return true;
    }

    void unregisterShortcutLocked(const QString& actionId)
    {
        if (snapCoveWayland_)
        {
            if (snapCoveWaylandShortcuts_.remove(actionId) > 0)
            {
                SnapCoveGnomeShortcutSync::unregisterShortcut(actionId, nullptr);
            }
            return;
        }
        const auto it = snapCoveActionToId_.find(actionId);
        if (it == snapCoveActionToId_.end())
        {
            return;
        }
        const int id = it.value();
        const GrabEntry entry = snapCoveIdToGrab_.take(id);
        if (snapCoveDisplay_ && entry.keyCode)
        {
            XUngrabKey(snapCoveDisplay_, int(entry.keyCode), entry.modifiers, snapCoveRoot_);
            XUngrabKey(snapCoveDisplay_, int(entry.keyCode), entry.modifiers | Mod2Mask,
                       snapCoveRoot_);
            XUngrabKey(snapCoveDisplay_, int(entry.keyCode), entry.modifiers | LockMask,
                       snapCoveRoot_);
            XUngrabKey(snapCoveDisplay_, int(entry.keyCode), entry.modifiers | LockMask | Mod2Mask,
                       snapCoveRoot_);
            XSync(snapCoveDisplay_, False);
        }
        snapCoveGrabs_.erase(std::remove_if(snapCoveGrabs_.begin(), snapCoveGrabs_.end(),
                                            [id](const GrabEntry& grab) { return grab.id == id; }),
                             snapCoveGrabs_.end());
        snapCoveActionToId_.erase(it);
        snapCoveIdToAction_.remove(id);
        snapCoveLastFireMs_.remove(id);
    }

    void unregisterAllLocked()
    {
        if (snapCoveWayland_)
        {
            if (!snapCoveWaylandShortcuts_.isEmpty())
            {
                SnapCoveGnomeShortcutSync::unregisterAll();
                snapCoveWaylandShortcuts_.clear();
            }
            return;
        }
        if (snapCoveDisplay_)
        {
            for (auto it = snapCoveIdToGrab_.cbegin(); it != snapCoveIdToGrab_.cend(); ++it)
            {
                const GrabEntry& entry = it.value();
                XUngrabKey(snapCoveDisplay_, int(entry.keyCode), entry.modifiers, snapCoveRoot_);
                XUngrabKey(snapCoveDisplay_, int(entry.keyCode), entry.modifiers | Mod2Mask,
                           snapCoveRoot_);
                XUngrabKey(snapCoveDisplay_, int(entry.keyCode), entry.modifiers | LockMask,
                           snapCoveRoot_);
                XUngrabKey(snapCoveDisplay_, int(entry.keyCode),
                           entry.modifiers | LockMask | Mod2Mask, snapCoveRoot_);
            }
            XSync(snapCoveDisplay_, False);
        }
        snapCoveGrabs_.clear();
        snapCoveIdToGrab_.clear();
        snapCoveIdToAction_.clear();
        snapCoveActionToId_.clear();
    }

    void snapCoveRunLoop()
    {
        const int fd = ConnectionNumber(snapCoveDisplay_);
        QSet<KeyCode> pressedKeys;
        while (snapCoveRunning_.load())
        {
            while (XPending(snapCoveDisplay_) > 0)
            {
                XEvent event{};
                XNextEvent(snapCoveDisplay_, &event);
                if (event.type == KeyPress)
                {
                    if (pressedKeys.contains(event.xkey.keycode))
                    {
                        continue;
                    }
                    pressedKeys.insert(event.xkey.keycode);
                    snapCoveHandleKeyPress(event.xkey);
                }
                else if (event.type == KeyRelease)
                {
                    pressedKeys.remove(event.xkey.keycode);
                }
                else if (event.type == GenericEvent &&
                         event.xcookie.extension == snapCoveXiOpcode_ && snapCoveRawKeysReady_)
                {
                    XGenericEventCookie* cookie = &event.xcookie;
                    if (!XGetEventData(snapCoveDisplay_, cookie))
                    {
                        continue;
                    }
                    if (cookie->extension == snapCoveXiOpcode_ &&
                        (cookie->evtype == XI_RawKeyPress || cookie->evtype == XI_RawKeyRelease))
                    {
                        const auto* raw = static_cast<const XIRawEvent*>(cookie->data);
                        snapCoveHandleRawKey(cookie->evtype == XI_RawKeyPress,
                                             KeyCode(raw->detail));
                    }
                    XFreeEventData(snapCoveDisplay_, cookie);
                }
            }
            pollfd descriptor{};
            descriptor.fd = fd;
            descriptor.events = POLLIN;
            poll(&descriptor, 1, 20);
        }
    }

    static qint64 snapCoveNowMs()
    {
        using namespace std::chrono;
        return duration_cast<milliseconds>(steady_clock::now().time_since_epoch()).count();
    }

    void snapCoveSetupRawKeyChannel()
    {
        int opcode = 0;
        int firstEvent = 0;
        int firstError = 0;
        if (!XQueryExtension(snapCoveDisplay_, "XInputExtension", &opcode, &firstEvent,
                             &firstError))
        {
            SNAPCOVE_LOG_INFO(logcategory::Platform,
                              QStringLiteral("XInput2 扩展不可用，全局热键仅使用 XGrabKey"));
            return;
        }
        int major = 2;
        int minor = 0;
        if (XIQueryVersion(snapCoveDisplay_, &major, &minor) != Success)
        {
            SNAPCOVE_LOG_INFO(logcategory::Platform,
                              QStringLiteral("XInput2 版本协商失败，全局热键仅使用 XGrabKey"));
            return;
        }

        unsigned char mask[XIMaskLen(XI_LASTEVENT)]{};
        XISetMask(mask, XI_RawKeyPress);
        XISetMask(mask, XI_RawKeyRelease);
        XIEventMask eventMask{};

        eventMask.deviceid = XIAllDevices;
        eventMask.mask_len = sizeof(mask);
        eventMask.mask = mask;

        x11::clearLastErrorCode();
        if (XISelectEvents(snapCoveDisplay_, snapCoveRoot_, &eventMask, 1) != Success ||
            x11::lastErrorCode() != 0)
        {
            SNAPCOVE_LOG_INFO(logcategory::Platform,
                              QStringLiteral("无法监听 XI2 raw key 事件，全局热键仅使用 XGrabKey"));
            return;
        }
        XSync(snapCoveDisplay_, False);

        snapCoveXiOpcode_ = opcode;
        snapCoveRawKeysReady_ = true;
        snapCoveRebuildModifierMap();

        Window rootReturn = None;
        Window childReturn = None;
        int rootX = 0;
        int rootY = 0;
        int winX = 0;
        int winY = 0;
        unsigned int pointerMask = 0;
        if (XQueryPointer(snapCoveDisplay_, snapCoveRoot_, &rootReturn, &childReturn, &rootX,
                          &rootY, &winX, &winY, &pointerMask))
        {
            snapCoveRawModifierState_ =
                pointerMask & (ShiftMask | LockMask | ControlMask | Mod1Mask | Mod4Mask);
        }
        SNAPCOVE_LOG_INFO(
            logcategory::Platform,
            QStringLiteral("XInput2 raw key 兜底通道已启用 (XI %1.%2)").arg(major).arg(minor));
    }

    void snapCoveRebuildModifierMap()
    {
        snapCoveModifierMasks_.clear();
        if (!snapCoveDisplay_)
        {
            return;
        }
        XModifierKeymap* map = XGetModifierMapping(snapCoveDisplay_);
        if (!map)
        {
            return;
        }
        for (int modifierIndex = 0; modifierIndex < 8; ++modifierIndex)
        {
            const unsigned int bit = 1u << modifierIndex;
            for (int slot = 0; slot < map->max_keypermod; ++slot)
            {
                const KeyCode keyCode = map->modifiermap[modifierIndex * map->max_keypermod + slot];
                if (keyCode)
                {
                    snapCoveModifierMasks_[keyCode] |= bit;
                }
            }
        }
        XFreeModifiermap(map);
    }

    void snapCoveHandleRawKey(bool pressed, KeyCode keyCode)
    {
        if (keyCode == 0)
        {
            return;
        }
        const unsigned int modifierBits = snapCoveModifierMasks_.value(keyCode, 0u);
        const qint64 now = snapCoveNowMs();

        if (!pressed)
        {
            snapCoveRawModifierState_ &= ~modifierBits;
            snapCoveRawPressed_.remove(keyCode);
            return;
        }

        const auto previousIt = snapCoveRawLastPressMs_.constFind(keyCode);
        const bool repeated =
            previousIt != snapCoveRawLastPressMs_.constEnd() && now - previousIt.value() < 100;
        snapCoveRawLastPressMs_.insert(keyCode, now);

        if (modifierBits != 0)
        {
            snapCoveRawModifierState_ |= modifierBits;
            return;
        }
        if (snapCoveRawPressed_.contains(keyCode))
        {
            return;
        }
        snapCoveRawPressed_.insert(keyCode);
        if (repeated)
        {
            return;
        }

        const unsigned int state =
            snapCoveRawModifierState_ & (ShiftMask | ControlMask | Mod1Mask | Mod4Mask);
        int matchedId = snapCoveMatchGrab(keyCode, state);
        if (matchedId == 0)
        {

            if (now - snapCoveRawLastResyncMs_ >= 1000)
            {
                snapCoveRawLastResyncMs_ = now;
                Window rootReturn = None;
                Window childReturn = None;
                int rootX = 0;
                int rootY = 0;
                int winX = 0;
                int winY = 0;
                unsigned int pointerMask = 0;
                if (XQueryPointer(snapCoveDisplay_, snapCoveRoot_, &rootReturn, &childReturn,
                                  &rootX, &rootY, &winX, &winY, &pointerMask))
                {
                    const unsigned int realState =
                        pointerMask & (ShiftMask | ControlMask | Mod1Mask | Mod4Mask);
                    if (realState != state)
                    {
                        snapCoveRawModifierState_ =
                            pointerMask &
                            (ShiftMask | LockMask | ControlMask | Mod1Mask | Mod4Mask);
                        matchedId = snapCoveMatchGrab(
                            keyCode, snapCoveRawModifierState_ &
                                         (ShiftMask | ControlMask | Mod1Mask | Mod4Mask));
                    }
                }
            }
        }
        if (matchedId == 0)
        {
            return;
        }
        SNAPCOVE_LOG_INFO(
            logcategory::Platform,
            QStringLiteral("全局热键经 XI2 raw 通道触发 keycode=%1").arg(int(keyCode)));
        snapCoveDispatch(matchedId);
    }

    int snapCoveMatchGrab(KeyCode keyCode, unsigned int state)
    {
        std::lock_guard<std::recursive_mutex> lock(snapCoveMutex_);
        for (const GrabEntry& grab : snapCoveGrabs_)
        {
            if (grab.keyCode == keyCode && grab.modifiers == state)
            {
                return grab.id;
            }
        }
        return 0;
    }

    void snapCoveHandleKeyPress(const XKeyEvent& event)
    {
        const unsigned int state = event.state & (ShiftMask | ControlMask | Mod1Mask | Mod4Mask);
        int matchedId = 0;
        {
            std::lock_guard<std::recursive_mutex> lock(snapCoveMutex_);
            for (const GrabEntry& grab : snapCoveGrabs_)
            {
                if (grab.keyCode == event.keycode && grab.modifiers == state)
                {
                    matchedId = grab.id;
                    break;
                }
            }
        }
        if (matchedId == 0)
        {
            return;
        }
        snapCoveDispatch(matchedId);
    }

    void snapCoveDispatch(int matchedId)
    {
        const qint64 now = snapCoveNowMs();
        {
            std::lock_guard<std::recursive_mutex> lock(snapCoveMutex_);
            const auto it = snapCoveLastFireMs_.constFind(matchedId);
            if (it != snapCoveLastFireMs_.constEnd() && now - it.value() < 100)
            {
                return;
            }
            snapCoveLastFireMs_.insert(matchedId, now);
        }
        std::function<void(const QString&)> handler;
        QString actionId;
        {
            std::lock_guard<std::mutex> lock(snapCoveHandlerMutex_);
            handler = snapCoveHandler_;
        }
        {
            std::lock_guard<std::recursive_mutex> lock(snapCoveMutex_);
            actionId = snapCoveIdToAction_.value(matchedId);
        }
        if (actionId.isEmpty() || !handler)
        {
            return;
        }

        QCoreApplication* app = QCoreApplication::instance();
        if (app && QThread::currentThread() != app->thread())
        {
            QMetaObject::invokeMethod(
                app,
                [handler = std::move(handler), actionId]()
                {
                    try
                    {
                        handler(actionId);
                    }
                    catch (const std::exception& exception)
                    {
                        SNAPCOVE_LOG_ERROR(logcategory::Platform,
                                           QStringLiteral("全局热键回调异常 action=%1 error=%2")
                                               .arg(actionId, QString::fromUtf8(exception.what())));
                    }
                    catch (...)
                    {
                        SNAPCOVE_LOG_ERROR(
                            logcategory::Platform,
                            QStringLiteral("全局热键回调未知异常 action=%1").arg(actionId));
                    }
                },
                Qt::QueuedConnection);
        }
    }

    mutable std::recursive_mutex snapCoveMutex_;
    std::mutex snapCoveHandlerMutex_;
    std::function<void(const QString&)> snapCoveHandler_;
    bool snapCoveWayland_ = false;
    QHash<QString, QString> snapCoveWaylandShortcuts_;
    Display* snapCoveDisplay_ = nullptr;
    Window snapCoveRoot_ = 0;
    std::thread snapCoveThread_;
    std::atomic<bool> snapCoveRunning_{false};
    QVector<GrabEntry> snapCoveGrabs_;
    QHash<int, GrabEntry> snapCoveIdToGrab_;
    QHash<int, QString> snapCoveIdToAction_;
    QHash<QString, int> snapCoveActionToId_;
    int snapCoveNextId_ = snapCoveHotkeyFirstId;

    bool snapCoveRawKeysReady_ = false;
    int snapCoveXiOpcode_ = 0;
    QHash<KeyCode, unsigned int> snapCoveModifierMasks_;
    QSet<KeyCode> snapCoveRawPressed_;
    QHash<KeyCode, qint64> snapCoveRawLastPressMs_;
    unsigned int snapCoveRawModifierState_ = 0;
    qint64 snapCoveRawLastResyncMs_ = 0;
    QHash<int, qint64> snapCoveLastFireMs_;
};

#elif defined(Q_OS_MACOS)

class SnapCoveGlobalHotkeyManager::Impl
{
  public:
    ~Impl()
    {
        shutdown();
    }

    bool initialize(QString* error)
    {
        std::lock_guard<std::recursive_mutex> lock(snapCoveMutex_);
        if (snapCoveInitialized_)
        {
            return true;
        }

        if (!QCoreApplication::instance())
        {
            if (error)
            {
                *error = QStringLiteral("全局热键初始化需要已创建 QApplication");
            }
            return false;
        }
        QString initError;
        if (!snapcove::mac::hotkeyInitialize(
                this, &SnapCoveGlobalHotkeyManager::Impl::snapCoveHotkeyTrampoline, &initError))
        {
            if (error)
            {
                *error = initError;
            }
            return false;
        }
        snapCoveInitialized_ = true;
        if (error)
        {
            error->clear();
        }
        return true;
    }

    void shutdown()
    {
        std::lock_guard<std::recursive_mutex> lock(snapCoveMutex_);
        if (!snapCoveInitialized_)
        {
            return;
        }
        snapcove::mac::hotkeyShutdown();
        snapCoveInitialized_ = false;
        snapCoveIdToAction_.clear();
        snapCoveActionToId_.clear();
        snapCoveNextId_ = snapCoveHotkeyFirstId;
    }

    bool registerShortcut(const QString& actionId, const QKeySequence& sequence, QString* error)
    {
        std::lock_guard<std::recursive_mutex> lock(snapCoveMutex_);
        if (!snapCoveInitialized_)
        {
            if (error)
            {
                *error = QStringLiteral("全局热键管理器未初始化");
            }
            return false;
        }
        if (actionId.isEmpty())
        {
            if (error)
            {
                *error = QStringLiteral("动作 ID 为空");
            }
            return false;
        }

        unregisterShortcutLocked(actionId);

        int id = snapCoveNextId_;
        while (snapCoveIdToAction_.contains(id))
        {
            ++id;
            if (id > snapCoveHotkeyLastId)
            {
                id = snapCoveHotkeyFirstId;
            }
            if (id == snapCoveNextId_)
            {
                if (error)
                {
                    *error = QStringLiteral("全局热键 ID 已耗尽");
                }
                return false;
            }
        }

        QString registerError;
        if (!snapcove::mac::hotkeyRegister(id, sequence, &registerError))
        {
            if (error)
            {
                *error = registerError;
            }
            return false;
        }

        snapcove::mac::hotkeySetHandler(
            id, this, &SnapCoveGlobalHotkeyManager::Impl::snapCoveHotkeyTrampoline);

        snapCoveNextId_ = id + 1;
        if (snapCoveNextId_ > snapCoveHotkeyLastId)
        {
            snapCoveNextId_ = snapCoveHotkeyFirstId;
        }
        snapCoveIdToAction_.insert(id, actionId);
        snapCoveActionToId_.insert(actionId, id);
        if (error)
        {
            error->clear();
        }
        return true;
    }

    void unregisterShortcut(const QString& actionId)
    {
        std::lock_guard<std::recursive_mutex> lock(snapCoveMutex_);
        unregisterShortcutLocked(actionId);
    }

    void unregisterAll()
    {
        std::lock_guard<std::recursive_mutex> lock(snapCoveMutex_);
        if (snapCoveInitialized_)
        {
            snapcove::mac::hotkeyUnregisterAll();
        }
        snapCoveIdToAction_.clear();
        snapCoveActionToId_.clear();
    }

    void setHandler(std::function<void(const QString&)> handler)
    {
        std::lock_guard<std::mutex> lock(snapCoveHandlerMutex_);
        snapCoveHandler_ = std::move(handler);
    }

    bool isRegistered(const QString& actionId) const
    {
        std::lock_guard<std::recursive_mutex> lock(snapCoveMutex_);
        return snapCoveActionToId_.contains(actionId);
    }

  private:
    static void snapCoveHotkeyTrampoline(void* context, int id)
    {
        auto* self = static_cast<Impl*>(context);
        if (!self)
        {
            return;
        }
        self->snapCoveDispatch(id);
    }

    void unregisterShortcutLocked(const QString& actionId)
    {
        const auto it = snapCoveActionToId_.find(actionId);
        if (it == snapCoveActionToId_.end())
        {
            return;
        }
        const int id = it.value();
        if (snapCoveInitialized_)
        {
            snapcove::mac::hotkeyUnregister(id);
        }
        snapCoveActionToId_.erase(it);
        snapCoveIdToAction_.remove(id);
    }

    void snapCoveDispatch(int id)
    {
        QString actionId;
        {
            std::lock_guard<std::recursive_mutex> lock(snapCoveMutex_);
            actionId = snapCoveIdToAction_.value(id);
        }
        std::function<void(const QString&)> handler;
        {
            std::lock_guard<std::mutex> lock(snapCoveHandlerMutex_);
            handler = snapCoveHandler_;
        }
        if (actionId.isEmpty() || !handler)
        {
            return;
        }

        QCoreApplication* app = QCoreApplication::instance();
        if (app && QThread::currentThread() != app->thread())
        {
            QMetaObject::invokeMethod(
                app,
                [handler = std::move(handler), actionId]()
                {
                    try
                    {
                        handler(actionId);
                    }
                    catch (const std::exception& exception)
                    {
                        SNAPCOVE_LOG_ERROR(logcategory::Platform,
                                           QStringLiteral("全局热键回调异常 action=%1 error=%2")
                                               .arg(actionId, QString::fromUtf8(exception.what())));
                    }
                    catch (...)
                    {
                        SNAPCOVE_LOG_ERROR(
                            logcategory::Platform,
                            QStringLiteral("全局热键回调未知异常 action=%1").arg(actionId));
                    }
                },
                Qt::QueuedConnection);
        }
        else
        {
            try
            {
                handler(actionId);
            }
            catch (...)
            {
            }
        }
    }

    mutable std::recursive_mutex snapCoveMutex_;
    std::mutex snapCoveHandlerMutex_;
    std::function<void(const QString&)> snapCoveHandler_;
    bool snapCoveInitialized_ = false;
    QHash<int, QString> snapCoveIdToAction_;
    QHash<QString, int> snapCoveActionToId_;
    int snapCoveNextId_ = snapCoveHotkeyFirstId;
};

#else

class SnapCoveGlobalHotkeyManager::Impl
{
  public:
    bool initialize(QString* error)
    {
        if (error)
        {
            *error = QStringLiteral("全局热键暂仅支持 Windows、Linux/X11 与 macOS");
        }
        return false;
    }
    void shutdown() {}
    bool registerShortcut(const QString&, const QKeySequence&, QString* error)
    {
        if (error)
        {
            *error = QStringLiteral("全局热键暂仅支持 Windows、Linux/X11 与 macOS");
        }
        return false;
    }
    void unregisterShortcut(const QString&) {}
    void unregisterAll() {}
    void dispatch(unsigned) {}
    void setHandler(std::function<void(const QString&)>) {}
    bool isRegistered(const QString&) const
    {
        return false;
    }
};

#endif

SnapCoveGlobalHotkeyManager::SnapCoveGlobalHotkeyManager() : snapCoveImpl_(std::make_unique<Impl>())
{
}

SnapCoveGlobalHotkeyManager::~SnapCoveGlobalHotkeyManager() = default;

bool SnapCoveGlobalHotkeyManager::initialize(QString* error)
{
    return snapCoveImpl_->initialize(error);
}

void SnapCoveGlobalHotkeyManager::shutdown()
{
    snapCoveImpl_->shutdown();
}

bool SnapCoveGlobalHotkeyManager::registerShortcut(const QString& actionId,
                                                   const QKeySequence& sequence, QString* error)
{
    return snapCoveImpl_->registerShortcut(actionId, sequence, error);
}

void SnapCoveGlobalHotkeyManager::unregisterShortcut(const QString& actionId)
{
    snapCoveImpl_->unregisterShortcut(actionId);
}

void SnapCoveGlobalHotkeyManager::unregisterAll()
{
    snapCoveImpl_->unregisterAll();
}

void SnapCoveGlobalHotkeyManager::setHandler(std::function<void(const QString&)> handler)
{
    snapCoveImpl_->setHandler(std::move(handler));
}

bool SnapCoveGlobalHotkeyManager::isRegistered(const QString& actionId) const
{
    return snapCoveImpl_->isRegistered(actionId);
}

}
