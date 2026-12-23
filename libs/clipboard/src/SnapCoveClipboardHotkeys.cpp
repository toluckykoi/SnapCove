// @Author      ：幸运锦鲤
// @Time        : 2026-11-30
// @version     : C++
// @Update time : 2026-12-23
// @Description : 剪贴板快捷操作热键管理实现

#include <snapcove/SnapCoveClipboardHotkeys.h>

#include <QKeyCombination>
#include <QSet>

#if defined(Q_OS_WIN)
#include <windows.h>
#elif defined(Q_OS_LINUX) || defined(Q_OS_MACOS)
#include <snapcove/SnapCoveGlobalHotkeyManager.h>

#include <memory>
#endif

namespace snapcove
{

namespace
{

#if defined(Q_OS_WIN)

constexpr wchar_t snapCoveHotkeyWindowClass[] = L"SnapCoveClipboardHotkeyWindow";

UINT snapCoveVirtualKeyFromQtKey(int key)
{
    if (key >= Qt::Key_A && key <= Qt::Key_Z)
    {
        return static_cast<UINT>('A' + (key - Qt::Key_A));
    }
    if (key >= Qt::Key_0 && key <= Qt::Key_9)
    {
        return static_cast<UINT>('0' + (key - Qt::Key_0));
    }
    if (key >= Qt::Key_F1 && key <= Qt::Key_F24)
    {
        return VK_F1 + static_cast<UINT>(key - Qt::Key_F1);
    }
    switch (key)
    {
    case Qt::Key_Escape:
        return VK_ESCAPE;
    case Qt::Key_Tab:
        return VK_TAB;
    case Qt::Key_Backspace:
        return VK_BACK;
    case Qt::Key_Return:
    case Qt::Key_Enter:
        return VK_RETURN;
    case Qt::Key_Insert:
        return VK_INSERT;
    case Qt::Key_Delete:
        return VK_DELETE;
    case Qt::Key_Home:
        return VK_HOME;
    case Qt::Key_End:
        return VK_END;
    case Qt::Key_PageUp:
        return VK_PRIOR;
    case Qt::Key_PageDown:
        return VK_NEXT;
    case Qt::Key_Left:
        return VK_LEFT;
    case Qt::Key_Right:
        return VK_RIGHT;
    case Qt::Key_Up:
        return VK_UP;
    case Qt::Key_Down:
        return VK_DOWN;
    case Qt::Key_Space:
        return VK_SPACE;
    case Qt::Key_Comma:
        return VK_OEM_COMMA;
    case Qt::Key_Period:
        return VK_OEM_PERIOD;
    case Qt::Key_Slash:
        return VK_OEM_2;
    case Qt::Key_Backslash:
        return VK_OEM_5;
    case Qt::Key_Semicolon:
        return VK_OEM_1;
    case Qt::Key_Apostrophe:
        return VK_OEM_7;
    case Qt::Key_BracketLeft:
        return VK_OEM_4;
    case Qt::Key_BracketRight:
        return VK_OEM_6;
    case Qt::Key_Minus:
        return VK_OEM_MINUS;
    case Qt::Key_Equal:
        return VK_OEM_PLUS;
    case Qt::Key_QuoteLeft:
        return VK_OEM_3;
    case Qt::Key_Print:
        return VK_SNAPSHOT;
    case Qt::Key_Pause:
        return VK_PAUSE;
    case Qt::Key_CapsLock:
        return VK_CAPITAL;
    case Qt::Key_NumLock:
        return VK_NUMLOCK;
    case Qt::Key_ScrollLock:
        return VK_SCROLL;
    case Qt::Key_Plus:
        return VK_OEM_PLUS;
    case Qt::Key_Asterisk:
        return VK_MULTIPLY;
    default:
        return 0;
    }
}

bool snapCoveEnsureHotkeyWindowClass(WNDPROC windowProc)
{
    WNDCLASSEXW windowClass{};
    windowClass.cbSize = sizeof(windowClass);
    windowClass.lpfnWndProc = windowProc;
    windowClass.hInstance = ::GetModuleHandleW(nullptr);
    windowClass.lpszClassName = snapCoveHotkeyWindowClass;
    if (::RegisterClassExW(&windowClass))
    {
        return true;
    }
    return ::GetLastError() == ERROR_CLASS_ALREADY_EXISTS;
}

#endif

}

struct SnapCoveClipboardHotkeys::Private
{
    explicit Private(SnapCoveClipboardHotkeys* hotkeyOwner) : owner(hotkeyOwner) {}

    SnapCoveClipboardHotkeys* owner = nullptr;
    QSet<int> registered;
#if defined(Q_OS_WIN)
    HWND window = nullptr;
#elif defined(Q_OS_LINUX) || defined(Q_OS_MACOS)
    std::unique_ptr<SnapCoveGlobalHotkeyManager> manager;
#endif
};

#if defined(Q_OS_LINUX) || defined(Q_OS_MACOS)
namespace
{
QString snapCoveClipboardHotkeyAction(int id)
{
    return QStringLiteral("snapcove.clipboard.hotkey.%1").arg(id);
}
}
#endif

SnapCoveClipboardHotkeys::SnapCoveClipboardHotkeys(QObject* parent)
    : QObject(parent), snapCovePrivate_(new Private(this))
{
}

SnapCoveClipboardHotkeys::~SnapCoveClipboardHotkeys()
{
    shutdown();
    delete snapCovePrivate_;
    snapCovePrivate_ = nullptr;
}

bool SnapCoveClipboardHotkeys::initialize(QString* error)
{
#if defined(Q_OS_LINUX) || defined(Q_OS_MACOS)
    if (error)
    {
        error->clear();
    }
    if (!snapCovePrivate_->manager)
    {
        snapCovePrivate_->manager = std::make_unique<SnapCoveGlobalHotkeyManager>();
        snapCovePrivate_->manager->setHandler(
            [this](const QString& actionId)
            {
                if (!actionId.startsWith(QStringLiteral("snapcove.clipboard.hotkey.")))
                {
                    return;
                }
                bool ok = false;
                const int id = actionId.section(QLatin1Char('.'), -1).toInt(&ok);
                if (ok)
                {
                    emit snapCoveHotkeyPressed(id);
                }
            });
    }
    return snapCovePrivate_->manager->initialize(error);
#elif !defined(Q_OS_WIN)
    Q_UNUSED(error)
    return false;
#else
    if (error)
    {
        error->clear();
    }
    if (snapCovePrivate_->window)
    {
        return true;
    }
    if (!snapCoveEnsureHotkeyWindowClass(
            reinterpret_cast<WNDPROC>(&SnapCoveClipboardHotkeys::snapCoveWindowProc)))
    {
        if (error)
        {
            *error = QStringLiteral("无法注册全局热键窗口类");
        }
        return false;
    }
    snapCovePrivate_->window = ::CreateWindowExW(
        0, snapCoveHotkeyWindowClass, L"SnapCove Clipboard Hotkeys", WS_POPUP, 0, 0, 0, 0,
        HWND_MESSAGE, nullptr, ::GetModuleHandleW(nullptr), snapCovePrivate_);
    if (!snapCovePrivate_->window)
    {
        if (error)
        {
            *error = QStringLiteral("无法创建全局热键窗口");
        }
        return false;
    }
    return true;
#endif
}

void SnapCoveClipboardHotkeys::shutdown()
{
#if defined(Q_OS_LINUX) || defined(Q_OS_MACOS)
    if (!snapCovePrivate_ || !snapCovePrivate_->manager)
    {
        return;
    }
    snapCovePrivate_->manager->shutdown();
    snapCovePrivate_->manager.reset();
    snapCovePrivate_->registered.clear();
#elif defined(Q_OS_WIN)
    if (!snapCovePrivate_)
    {
        return;
    }
    unregisterAll();
    if (snapCovePrivate_->window)
    {
        ::DestroyWindow(snapCovePrivate_->window);
        snapCovePrivate_->window = nullptr;
    }
#endif
}

bool SnapCoveClipboardHotkeys::registerHotkey(int id, const QKeySequence& sequence, QString* error)
{
#if defined(Q_OS_LINUX) || defined(Q_OS_MACOS)
    if (error)
    {
        error->clear();
    }
    if (!snapCovePrivate_->manager && !initialize(error))
    {
        return false;
    }
    if (id <= 0 || id > 0xBFFF)
    {
        if (error)
        {
            *error = QStringLiteral("全局热键 ID 超出范围");
        }
        return false;
    }
    if (sequence.isEmpty())
    {
        unregisterHotkey(id);
        return true;
    }
    const QString actionId = snapCoveClipboardHotkeyAction(id);
    if (snapCovePrivate_->registered.contains(id))
    {
        snapCovePrivate_->manager->unregisterShortcut(actionId);
        snapCovePrivate_->registered.remove(id);
    }
    if (!snapCovePrivate_->manager->registerShortcut(actionId, sequence, error))
    {
        return false;
    }
    snapCovePrivate_->registered.insert(id);
    return true;
#elif !defined(Q_OS_WIN)
    Q_UNUSED(id)
    Q_UNUSED(sequence)
    Q_UNUSED(error)
    return false;
#else
    if (error)
    {
        error->clear();
    }
    if (!snapCovePrivate_->window && !initialize(error))
    {
        return false;
    }
    if (id <= 0 || id > 0xBFFF)
    {
        if (error)
        {
            *error = QStringLiteral("全局热键 ID 超出范围");
        }
        return false;
    }
    if (sequence.isEmpty())
    {
        unregisterHotkey(id);
        return true;
    }

    const QKeyCombination combination = sequence[0];
    const int key = combination.key();
    const Qt::KeyboardModifiers modifiers =
        combination.keyboardModifiers() &
        (Qt::ShiftModifier | Qt::ControlModifier | Qt::AltModifier | Qt::MetaModifier);
    if (key == Qt::Key_Control || key == Qt::Key_Shift || key == Qt::Key_Alt || key == Qt::Key_Meta)
    {
        if (error)
        {
            *error = QStringLiteral("全局热键必须包含非修饰键");
        }
        return false;
    }
    const UINT virtualKey = snapCoveVirtualKeyFromQtKey(key);
    if (virtualKey == 0)
    {
        if (error)
        {
            *error = QStringLiteral("该按键组合不支持注册为全局热键");
        }
        return false;
    }
    UINT winModifiers = MOD_NOREPEAT;
    if (modifiers.testFlag(Qt::ControlModifier))
    {
        winModifiers |= MOD_CONTROL;
    }
    if (modifiers.testFlag(Qt::AltModifier))
    {
        winModifiers |= MOD_ALT;
    }
    if (modifiers.testFlag(Qt::ShiftModifier))
    {
        winModifiers |= MOD_SHIFT;
    }
    if (modifiers.testFlag(Qt::MetaModifier))
    {
        winModifiers |= MOD_WIN;
    }

    if (snapCovePrivate_->registered.contains(id))
    {
        ::UnregisterHotKey(snapCovePrivate_->window, id);
        snapCovePrivate_->registered.remove(id);
    }
    if (!::RegisterHotKey(snapCovePrivate_->window, id, winModifiers, virtualKey))
    {
        if (error)
        {
            *error = QStringLiteral("全局热键 %1 注册失败（可能已被占用）")
                         .arg(sequence.toString(QKeySequence::NativeText));
        }
        return false;
    }
    snapCovePrivate_->registered.insert(id);
    return true;
#endif
}

void SnapCoveClipboardHotkeys::unregisterHotkey(int id)
{
#if defined(Q_OS_LINUX) || defined(Q_OS_MACOS)
    if (!snapCovePrivate_ || !snapCovePrivate_->manager)
    {
        return;
    }
    if (snapCovePrivate_->registered.remove(id))
    {
        snapCovePrivate_->manager->unregisterShortcut(snapCoveClipboardHotkeyAction(id));
    }
#elif defined(Q_OS_WIN)
    if (!snapCovePrivate_ || !snapCovePrivate_->window)
    {
        return;
    }
    if (snapCovePrivate_->registered.remove(id))
    {
        ::UnregisterHotKey(snapCovePrivate_->window, id);
    }
#else
    Q_UNUSED(id)
#endif
}

void SnapCoveClipboardHotkeys::unregisterAll()
{
#if defined(Q_OS_LINUX) || defined(Q_OS_MACOS)
    if (!snapCovePrivate_ || !snapCovePrivate_->manager)
    {
        return;
    }
    snapCovePrivate_->manager->unregisterAll();
    snapCovePrivate_->registered.clear();
#elif defined(Q_OS_WIN)
    if (!snapCovePrivate_ || !snapCovePrivate_->window)
    {
        return;
    }
    for (const int id : snapCovePrivate_->registered)
    {
        ::UnregisterHotKey(snapCovePrivate_->window, id);
    }
    snapCovePrivate_->registered.clear();
#endif
}

QVector<int> SnapCoveClipboardHotkeys::registeredIds() const
{
    QVector<int> ids;
#if defined(Q_OS_WIN) || defined(Q_OS_LINUX) || defined(Q_OS_MACOS)
    if (snapCovePrivate_)
    {
        ids.reserve(snapCovePrivate_->registered.size());
        for (const int id : snapCovePrivate_->registered)
        {
            ids.append(id);
        }
    }
#endif
    return ids;
}

qintptr SnapCoveClipboardHotkeys::snapCoveWindowProc(void* window, unsigned int message,
                                                     quintptr wParam, qintptr lParam)
{
#if defined(Q_OS_WIN)
    const HWND hwnd = reinterpret_cast<HWND>(window);
    auto* state = reinterpret_cast<Private*>(::GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    switch (message)
    {
    case WM_NCCREATE:
    {
        const auto* create = reinterpret_cast<const CREATESTRUCTW*>(lParam);
        state = static_cast<Private*>(create->lpCreateParams);
        ::SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(state));
        return TRUE;
    }
    case WM_HOTKEY:
        if (state && state->owner)
        {
            emit state->owner->snapCoveHotkeyPressed(static_cast<int>(wParam));
        }
        return 0;
    case WM_DESTROY:
        return 0;
    default:
        break;
    }
    return ::DefWindowProcW(hwnd, message, wParam, lParam);
#else
    Q_UNUSED(window)
    Q_UNUSED(message)
    Q_UNUSED(wParam)
    Q_UNUSED(lParam)
    return 0;
#endif
}

}
