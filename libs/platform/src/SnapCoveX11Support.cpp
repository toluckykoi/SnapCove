// @Author      ：幸运锦鲤
// @Time        : 2026-11-30
// @version     : C++
// @Update time : 2026-12-23
// @Description : X11 可用性与错误处理辅助实现

#include <snapcove/SnapCoveX11Support.h>

#include <QCoreApplication>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QMutex>
#include <QThread>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <mutex>
#include <thread>

#include <X11/XF86keysym.h>
#include <X11/XKBlib.h>
#include <X11/Xatom.h>
#include <X11/Xlib.h>
#include <X11/Xutil.h>
#include <X11/extensions/XInput2.h>
#include <X11/extensions/XTest.h>
#include <X11/extensions/shape.h>
#include <X11/keysym.h>

#include <poll.h>
#include <unistd.h>

namespace snapcove::x11
{

namespace
{

std::recursive_mutex g_displayMutex;
Display* g_display = nullptr;
bool g_initThreads = false;
thread_local int g_lastErrorCode = 0;
QString g_lastErrorText;
std::mutex g_errorHandlerMutex;

std::atomic<qint64> g_lastInjectionMs{0};

qint64 snapCoveNowMs()
{
    using namespace std::chrono;
    return duration_cast<milliseconds>(steady_clock::now().time_since_epoch()).count();
}

int snapCoveErrorHandler(Display* display, XErrorEvent* event)
{
    Q_UNUSED(display)
    if (event)
    {
        g_lastErrorCode = event->error_code;
    }

    return 0;
}

Display* snapCoveDisplayLocked()
{
    if (g_display)
    {
        return g_display;
    }
    if (!qEnvironmentVariableIsEmpty("QT_QPA_PLATFORM") &&
        !qEnvironmentVariable("QT_QPA_PLATFORM").startsWith(QStringLiteral("xcb")))
    {

        return nullptr;
    }
    if (!g_initThreads)
    {
        XInitThreads();
        g_initThreads = true;
    }
    g_display = XOpenDisplay(nullptr);
    if (g_display)
    {
        installErrorHandler();
        XInternAtom(g_display, "_NET_CLIENT_LIST_STACKING", False);
    }
    return g_display;
}

struct SnapCoveDisplayGuard
{
    SnapCoveDisplayGuard() : lock(g_displayMutex), display(snapCoveDisplayLocked())
    {

        installErrorHandler();
    }
    std::unique_lock<std::recursive_mutex> lock;
    Display* display;
    explicit operator bool() const
    {
        return display != nullptr;
    }
};

bool snapCoveSafeGetWindowAttributes(Display* display, Window window, XWindowAttributes* attributes)
{
    if (!display || window == None || !attributes)
    {
        return false;
    }
    installErrorHandler();
    g_lastErrorCode = 0;
    const Status status = XGetWindowAttributes(display, window, attributes);
    return status != 0 && g_lastErrorCode == 0;
}

bool snapCoveSafeQueryTree(Display* display, Window window, Window* rootReturn,
                           Window* parentReturn, Window** children, unsigned int* childCount)
{
    if (!display || window == None)
    {
        return false;
    }
    installErrorHandler();
    g_lastErrorCode = 0;
    const Status status =
        XQueryTree(display, window, rootReturn, parentReturn, children, childCount);
    if (status == 0 || g_lastErrorCode != 0)
    {
        if (children && *children)
        {
            XFree(*children);
            *children = nullptr;
        }
        if (childCount)
        {
            *childCount = 0;
        }
        return false;
    }
    return true;
}

Atom snapCoveAtom(const char* name)
{
    static QMutex mutex;
    static QHash<QByteArray, Atom> cache;
    if (!g_display)
    {
        return None;
    }
    QMutexLocker locker(&mutex);
    const QByteArray key(name);
    const auto it = cache.constFind(key);
    if (it != cache.constEnd())
    {
        return it.value();
    }
    const Atom atom = XInternAtom(g_display, name, False);
    cache.insert(key, atom);
    return atom;
}

bool snapCoveGetProperty(Display* display, Window window, Atom property, Atom type, long maxLength,
                         unsigned char** data, unsigned long* count)
{
    if (data)
    {
        *data = nullptr;
    }
    if (count)
    {
        *count = 0;
    }
    if (!display || window == None || property == None)
    {
        return false;
    }
    Atom actualType = None;
    int actualFormat = 0;
    unsigned long actualCount = 0;
    unsigned long remaining = 0;
    unsigned char* value = nullptr;
    installErrorHandler();
    g_lastErrorCode = 0;
    const int result =
        XGetWindowProperty(display, window, property, 0, maxLength, False, type, &actualType,
                           &actualFormat, &actualCount, &remaining, &value);
    if (result != Success || actualType == None || g_lastErrorCode != 0)
    {
        if (value)
        {
            XFree(value);
        }
        return false;
    }
    if (data)
    {
        *data = value;
    }
    else if (value)
    {
        XFree(value);
    }
    if (count)
    {
        *count = actualCount;
    }
    return true;
}

bool snapCoveGetCardinals(Display* display, Window window, Atom property, QVector<quint32>* out)
{
    unsigned char* data = nullptr;
    unsigned long count = 0;
    if (!snapCoveGetProperty(display, window, property, XA_CARDINAL, 64, &data, &count) || !data)
    {
        return false;
    }
    const auto* values = reinterpret_cast<const unsigned long*>(data);
    out->clear();
    out->reserve(int(count));
    for (unsigned long i = 0; i < count; ++i)
    {
        out->append(quint32(values[i]));
    }
    XFree(data);
    return true;
}

bool snapCoveGetAtoms(Display* display, Window window, Atom property, QVector<Atom>* out)
{
    unsigned char* data = nullptr;
    unsigned long count = 0;
    if (!snapCoveGetProperty(display, window, property, XA_ATOM, 256, &data, &count) || !data)
    {
        return false;
    }
    const auto* values = reinterpret_cast<const unsigned long*>(data);
    out->clear();
    out->reserve(int(count));
    for (unsigned long i = 0; i < count; ++i)
    {
        out->append(Atom(values[i]));
    }
    XFree(data);
    return true;
}

QString snapCoveGetUtf8Property(Display* display, Window window, Atom property)
{
    unsigned char* data = nullptr;
    unsigned long count = 0;
    if (!snapCoveGetProperty(display, window, property, AnyPropertyType, 1 << 20, &data, &count) ||
        !data)
    {
        return {};
    }
    QString value = QString::fromUtf8(reinterpret_cast<const char*>(data), int(count));
    XFree(data);
    return value;
}

bool snapCoveGetWindows(Display* display, Window window, Atom property, QVector<quint32>* out)
{
    unsigned char* data = nullptr;
    unsigned long count = 0;
    if (!snapCoveGetProperty(display, window, property, XA_WINDOW, 4096, &data, &count) || !data)
    {
        return false;
    }
    const auto* values = reinterpret_cast<const unsigned long*>(data);
    out->clear();
    out->reserve(int(count));
    for (unsigned long i = 0; i < count; ++i)
    {
        out->append(quint32(values[i]));
    }
    XFree(data);
    return true;
}

QVector<quint32> snapCoveStackingOrder(Display* display)
{
    QVector<quint32> result;
    const Window root = DefaultRootWindow(display);
    if (snapCoveGetWindows(display, root, snapCoveAtom("_NET_CLIENT_LIST_STACKING"), &result) &&
        !result.isEmpty())
    {
        return result;
    }
    result.clear();
    if (snapCoveGetWindows(display, root, snapCoveAtom("_NET_CLIENT_LIST"), &result) &&
        !result.isEmpty())
    {
        return result;
    }
    Window rootReturn = None;
    Window parentReturn = None;
    Window* children = nullptr;
    unsigned int childCount = 0;
    if (snapCoveSafeQueryTree(display, root, &rootReturn, &parentReturn, &children, &childCount) &&
        children)
    {
        for (unsigned int i = 0; i < childCount; ++i)
        {
            result.append(children[i]);
        }
        XFree(children);
    }
    return result;
}

QMargins snapCoveGtkShadowMargins(Display* display, Window window)
{
    QVector<quint32> extents;
    if (!snapCoveGetCardinals(display, window, snapCoveAtom("_GTK_FRAME_EXTENTS"), &extents) ||
        extents.size() < 4)
    {
        return {};
    }

    return QMargins(int(extents[0]), int(extents[2]), int(extents[1]), int(extents[3]));
}

bool snapCoveFrameContains(Display* display, Window window, const QPoint& point, QRect* frameOut)
{
    XWindowAttributes attributes{};
    if (!snapCoveSafeGetWindowAttributes(display, window, &attributes))
    {
        return false;
    }
    if (attributes.map_state != IsViewable || attributes.c_class == InputOnly)
    {
        return false;
    }
    int absoluteX = 0;
    int absoluteY = 0;
    Window child = None;
    if (!XTranslateCoordinates(display, window, DefaultRootWindow(display), 0, 0, &absoluteX,
                               &absoluteY, &child))
    {
        return false;
    }
    QRect frame(absoluteX, absoluteY, attributes.width, attributes.height);
    const QMargins shadow = snapCoveGtkShadowMargins(display, window);
    frame.adjust(shadow.left(), shadow.top(), -shadow.right(), -shadow.bottom());
    QVector<quint32> extents;
    if (snapCoveGetCardinals(display, window, snapCoveAtom("_NET_FRAME_EXTENTS"), &extents) &&
        extents.size() >= 4)
    {
        frame.adjust(-int(extents[0]), -int(extents[2]), int(extents[1]), int(extents[3]));
    }
    if (frameOut)
    {
        *frameOut = frame;
    }
    return frame.contains(point);
}

QVector<quint32> snapCoveWmState(Display* display, Window window)
{

    QVector<Atom> atoms;
    if (!snapCoveGetAtoms(display, window, snapCoveAtom("_NET_WM_STATE"), &atoms))
    {
        return {};
    }
    QVector<quint32> states;
    states.reserve(atoms.size());
    for (const Atom atom : atoms)
    {
        states.append(quint32(atom));
    }
    return states;
}

bool snapCoveHasAtomState(Display* display, Window window, const char* stateName)
{
    const Atom wanted = snapCoveAtom(stateName);
    if (wanted == None)
    {
        return false;
    }
    const QVector<quint32> states = snapCoveWmState(display, window);
    return states.contains(quint32(wanted));
}

bool snapCoveIsDesktopType(Display* display, Window window, bool* dockLike)
{
    QVector<Atom> types;
    if (!snapCoveGetAtoms(display, window, snapCoveAtom("_NET_WM_WINDOW_TYPE"), &types))
    {
        return false;
    }
    const Atom desktop = snapCoveAtom("_NET_WM_WINDOW_TYPE_DESKTOP");
    const Atom dock = snapCoveAtom("_NET_WM_WINDOW_TYPE_DOCK");
    const Atom tooltip = snapCoveAtom("_NET_WM_WINDOW_TYPE_TOOLTIP");
    const Atom notification = snapCoveAtom("_NET_WM_WINDOW_TYPE_NOTIFICATION");
    const Atom splash = snapCoveAtom("_NET_WM_WINDOW_TYPE_SPLASH");
    bool result = false;
    for (const Atom type : types)
    {
        if (type == desktop || type == dock || type == tooltip || type == notification ||
            type == splash)
        {
            result = true;
            if (dockLike && (type == dock || type == desktop))
            {
                *dockLike = true;
            }
        }
    }
    return result;
}

Window snapCoveDeepestChildLocked(Display* display, Window window, const QPoint& point,
                                  const QRect& parentFrame, int depth, int maxDepth)
{
    if (depth >= maxDepth)
    {
        return window;
    }
    Window rootReturn = None;
    Window parentReturn = None;
    Window* children = nullptr;
    unsigned int childCount = 0;
    if (!snapCoveSafeQueryTree(display, window, &rootReturn, &parentReturn, &children,
                               &childCount) ||
        !children)
    {
        return window;
    }
    Window best = None;
    QRect bestFrame;
    for (unsigned int i = childCount; i > 0; --i)
    {
        const Window child = children[i - 1];
        QRect childFrame;
        if (!snapCoveFrameContains(display, child, point, &childFrame))
        {
            continue;
        }
        if (childFrame.width() < 8 || childFrame.height() < 8)
        {
            continue;
        }
        if (childFrame.width() >= parentFrame.width() - 2 &&
            childFrame.height() >= parentFrame.height() - 2)
        {
            continue;
        }
        best = child;
        bestFrame = childFrame;
        break;
    }
    XFree(children);
    if (best == None)
    {
        return window;
    }
    const Window deeper =
        snapCoveDeepestChildLocked(display, best, point, bestFrame, depth + 1, maxDepth);
    return deeper != None ? deeper : best;
}

QString snapCoveReadProcessName(quint32 processId)
{
    if (processId == 0)
    {
        return {};
    }
    QFile exe(QStringLiteral("/proc/%1/exe").arg(processId));
    if (exe.exists())
    {
        const QString path = exe.symLinkTarget();
        if (!path.isEmpty())
        {
            return QFileInfo(path).fileName();
        }
    }
    QFile comm(QStringLiteral("/proc/%1/comm").arg(processId));
    if (comm.open(QIODevice::ReadOnly))
    {
        return QString::fromUtf8(comm.readAll()).trimmed();
    }
    return {};
}

quint32 snapCovePidLocked(Display* display, Window window)
{
    QVector<quint32> pids;
    if (snapCoveGetCardinals(display, window, snapCoveAtom("_NET_WM_PID"), &pids) &&
        !pids.isEmpty())
    {
        return pids.first();
    }
    return 0;
}

KeySym snapCoveKeySymForQtKey(int key)
{
    if (key >= Qt::Key_A && key <= Qt::Key_Z)
    {
        return KeySym(XK_a + (key - Qt::Key_A));
    }
    if (key >= Qt::Key_0 && key <= Qt::Key_9)
    {
        return KeySym(XK_0 + (key - Qt::Key_0));
    }
    if (key >= Qt::Key_F1 && key <= Qt::Key_F24)
    {
        return KeySym(XK_F1 + (key - Qt::Key_F1));
    }
    if (key >= 0x20 && key <= 0x7e)
    {
        return KeySym(key);
    }
    switch (key)
    {
    case Qt::Key_Escape:
        return XK_Escape;
    case Qt::Key_Tab:
    case Qt::Key_Backtab:
        return XK_Tab;
    case Qt::Key_Backspace:
        return XK_BackSpace;
    case Qt::Key_Return:
        return XK_Return;
    case Qt::Key_Enter:
        return XK_KP_Enter;
    case Qt::Key_Insert:
        return XK_Insert;
    case Qt::Key_Delete:
        return XK_Delete;
    case Qt::Key_Home:
        return XK_Home;
    case Qt::Key_End:
        return XK_End;
    case Qt::Key_PageUp:
        return XK_Page_Up;
    case Qt::Key_PageDown:
        return XK_Page_Down;
    case Qt::Key_Left:
        return XK_Left;
    case Qt::Key_Right:
        return XK_Right;
    case Qt::Key_Up:
        return XK_Up;
    case Qt::Key_Down:
        return XK_Down;
    case Qt::Key_Space:
        return XK_space;
    case Qt::Key_Menu:
        return XK_Menu;
    case Qt::Key_Pause:
        return XK_Pause;
    case Qt::Key_Print:
        return XK_Print;
    case Qt::Key_ScrollLock:
        return XK_Scroll_Lock;
    case Qt::Key_CapsLock:
        return XK_Caps_Lock;
    case Qt::Key_Plus:
        return XK_plus;
    case Qt::Key_Equal:
        return XK_equal;
    case Qt::Key_Minus:
        return XK_minus;
    case Qt::Key_Comma:
        return XK_comma;
    case Qt::Key_Period:
        return XK_period;
    case Qt::Key_Slash:
        return XK_slash;
    case Qt::Key_Semicolon:
        return XK_semicolon;
    case Qt::Key_Apostrophe:
        return XK_apostrophe;
    case Qt::Key_QuoteLeft:
        return XK_grave;
    case Qt::Key_BracketLeft:
        return XK_bracketleft;
    case Qt::Key_BracketRight:
        return XK_bracketright;
    case Qt::Key_Backslash:
        return XK_backslash;
    case Qt::Key_MediaPlay:
        return XF86XK_AudioPlay;
    case Qt::Key_MediaStop:
        return XF86XK_AudioStop;
    case Qt::Key_MediaPrevious:
        return XF86XK_AudioPrev;
    case Qt::Key_MediaNext:
        return XF86XK_AudioNext;
    case Qt::Key_VolumeUp:
        return XF86XK_AudioRaiseVolume;
    case Qt::Key_VolumeDown:
        return XF86XK_AudioLowerVolume;
    case Qt::Key_VolumeMute:
        return XF86XK_AudioMute;
    default:
        break;
    }
    if (key > 0)
    {
        return KeySym(0x01000000u | quint32(key));
    }
    return NoSymbol;
}

void snapCoveModifierSyms(Qt::KeyboardModifiers modifiers, QVector<KeySym>* syms)
{
    if (modifiers.testFlag(Qt::ControlModifier))
    {
        syms->append(XK_Control_L);
    }
    if (modifiers.testFlag(Qt::ShiftModifier))
    {
        syms->append(XK_Shift_L);
    }
    if (modifiers.testFlag(Qt::AltModifier))
    {
        syms->append(XK_Alt_L);
    }
    if (modifiers.testFlag(Qt::MetaModifier))
    {
        syms->append(XK_Super_L);
    }
}

}

void installErrorHandler()
{

    std::lock_guard<std::mutex> lock(g_errorHandlerMutex);
    XSetErrorHandler(snapCoveErrorHandler);
}

void clearLastErrorCode()
{
    g_lastErrorCode = 0;
}

int lastErrorCode()
{
    return g_lastErrorCode;
}

unsigned long keySymbolForQtKey(int key)
{
    return static_cast<unsigned long>(snapCoveKeySymForQtKey(key));
}

bool available()
{
    SnapCoveDisplayGuard guard;
    return guard.display != nullptr;
}

bool compositingAvailable()
{
    SnapCoveDisplayGuard guard;
    if (!guard)
    {

        return true;
    }

    const int screenCount = ScreenCount(guard.display);
    for (int i = 0; i < screenCount; ++i)
    {
        const QByteArray name = QStringLiteral("_NET_WM_CM_S%1").arg(i).toLatin1();
        const Atom atom = XInternAtom(guard.display, name.constData(), True);
        if (atom != None && XGetSelectionOwner(guard.display, atom) != None)
        {
            return true;
        }
    }
    return false;
}

void flush()
{
    SnapCoveDisplayGuard guard;
    if (guard)
    {
        XFlush(guard.display);
    }
}

QString lastError()
{
    std::lock_guard<std::recursive_mutex> lock(g_displayMutex);
    return g_lastErrorText;
}

QVector<quintptr> topLevelWindows(bool topMostFirst)
{
    SnapCoveDisplayGuard guard;
    QVector<quintptr> result;
    if (!guard)
    {
        return result;
    }
    const QVector<quint32> order = snapCoveStackingOrder(guard.display);
    result.reserve(order.size());
    for (const quint32 window : order)
    {
        result.append(quintptr(window));
    }
    if (topMostFirst)
    {
        std::reverse(result.begin(), result.end());
    }
    return result;
}

QString windowTitle(quintptr window)
{
    SnapCoveDisplayGuard guard;
    if (!guard)
    {
        return {};
    }
    const Window w = Window(window);
    QString value = snapCoveGetUtf8Property(guard.display, w, snapCoveAtom("_NET_WM_NAME"));
    if (value.isEmpty())
    {
        value = snapCoveGetUtf8Property(guard.display, w, XA_WM_NAME);
    }
    if (value.isEmpty())
    {
        char* name = nullptr;
        if (XFetchName(guard.display, w, &name) && name)
        {
            value = QString::fromLocal8Bit(name);
            XFree(name);
        }
    }
    return value.trimmed();
}

QString windowClassName(quintptr window)
{
    SnapCoveDisplayGuard guard;
    if (!guard)
    {
        return {};
    }
    XClassHint hint{};
    if (XGetClassHint(guard.display, Window(window), &hint))
    {
        QString value;
        if (hint.res_class)
        {
            value = QString::fromLocal8Bit(hint.res_class);
        }
        else if (hint.res_name)
        {
            value = QString::fromLocal8Bit(hint.res_name);
        }
        if (hint.res_name)
        {
            XFree(hint.res_name);
        }
        if (hint.res_class)
        {
            XFree(hint.res_class);
        }
        return value;
    }
    return snapCoveGetUtf8Property(guard.display, Window(window), snapCoveAtom("WM_CLASS"));
}

quint32 windowProcessId(quintptr window)
{
    SnapCoveDisplayGuard guard;
    if (!guard)
    {
        return 0;
    }
    return snapCovePidLocked(guard.display, Window(window));
}

QString processName(quint32 processId)
{
    static QMutex cacheMutex;
    static QHash<quint32, QString> cache;
    {
        QMutexLocker locker(&cacheMutex);
        const auto it = cache.constFind(processId);
        if (it != cache.constEnd())
        {
            return it.value();
        }
    }
    const QString name = snapCoveReadProcessName(processId);
    QMutexLocker locker(&cacheMutex);
    if (cache.size() > 256)
    {
        cache.clear();
    }
    cache.insert(processId, name);
    return name;
}

bool isMapped(quintptr window)
{
    SnapCoveDisplayGuard guard;
    if (!guard)
    {
        return false;
    }
    XWindowAttributes attributes{};
    if (!snapCoveSafeGetWindowAttributes(guard.display, Window(window), &attributes))
    {
        return false;
    }
    return attributes.map_state == IsViewable;
}

bool isHidden(quintptr window)
{
    SnapCoveDisplayGuard guard;
    if (!guard)
    {
        return false;
    }
    return snapCoveHasAtomState(guard.display, Window(window), "_NET_WM_STATE_HIDDEN");
}

bool isOwnWindow(quintptr window)
{
    return windowProcessId(window) == quint32(::getpid());
}

bool isOverrideRedirect(quintptr window)
{
    SnapCoveDisplayGuard guard;
    if (!guard)
    {
        return false;
    }
    XWindowAttributes attributes{};
    if (!snapCoveSafeGetWindowAttributes(guard.display, Window(window), &attributes))
    {
        return false;
    }
    return attributes.override_redirect != 0;
}

bool isShellLikeWindow(quintptr window)
{
    SnapCoveDisplayGuard guard;
    if (!guard)
    {
        return false;
    }
    bool dockLike = false;
    return snapCoveIsDesktopType(guard.display, Window(window), &dockLike);
}

QRect clientRect(quintptr window)
{
    SnapCoveDisplayGuard guard;
    if (!guard)
    {
        return {};
    }
    XWindowAttributes attributes{};
    if (!snapCoveSafeGetWindowAttributes(guard.display, Window(window), &attributes))
    {
        return {};
    }
    int absoluteX = 0;
    int absoluteY = 0;
    Window child = None;
    if (!XTranslateCoordinates(guard.display, Window(window), DefaultRootWindow(guard.display), 0,
                               0, &absoluteX, &absoluteY, &child))
    {
        return {};
    }
    return QRect(absoluteX, absoluteY, attributes.width, attributes.height);
}

QRect contentRect(quintptr window)
{
    SnapCoveDisplayGuard guard;
    if (!guard)
    {
        return {};
    }
    const QRect client = clientRect(window);
    if (client.isEmpty())
    {
        return {};
    }
    const QMargins shadow = snapCoveGtkShadowMargins(guard.display, Window(window));
    const QRect content =
        client.adjusted(shadow.left(), shadow.top(), -shadow.right(), -shadow.bottom());

    if (content.width() < 2 || content.height() < 2)
    {
        return client;
    }
    return content;
}

QRect frameRect(quintptr window)
{
    SnapCoveDisplayGuard guard;
    if (!guard)
    {
        return {};
    }
    const QRect content = contentRect(window);
    if (content.isEmpty())
    {
        return {};
    }
    QVector<quint32> extents;
    if (snapCoveGetCardinals(guard.display, Window(window), snapCoveAtom("_NET_FRAME_EXTENTS"),
                             &extents) &&
        extents.size() >= 4)
    {
        QRect frame = content;
        frame.adjust(-int(extents[0]), -int(extents[2]), int(extents[1]), int(extents[3]));
        return frame;
    }
    return content;
}

QPoint clientOrigin(quintptr window)
{
    return clientRect(window).topLeft();
}

quintptr topLevelAncestor(quintptr window)
{
    SnapCoveDisplayGuard guard;
    if (!guard || window == 0)
    {
        return 0;
    }
    Window current = Window(window);
    Window root = DefaultRootWindow(guard.display);
    for (int depth = 0; depth < 64; ++depth)
    {
        Window parent = None;
        Window* children = nullptr;
        unsigned int childCount = 0;
        if (!snapCoveSafeQueryTree(guard.display, current, &root, &parent, &children, &childCount))
        {
            return quintptr(current);
        }
        if (children)
        {
            XFree(children);
        }
        if (parent == None || parent == root)
        {
            return quintptr(current);
        }
        current = parent;
    }
    return quintptr(current);
}

quintptr parentWindow(quintptr window)
{
    SnapCoveDisplayGuard guard;
    if (!guard || window == 0)
    {
        return 0;
    }
    Window root = DefaultRootWindow(guard.display);
    Window parent = None;
    Window* children = nullptr;
    unsigned int childCount = 0;
    if (!snapCoveSafeQueryTree(guard.display, Window(window), &root, &parent, &children,
                               &childCount))
    {
        return 0;
    }
    if (children)
    {
        XFree(children);
    }
    if (parent == None || parent == root)
    {
        return 0;
    }
    return quintptr(parent);
}

quintptr childAt(quintptr window, const QPoint& point, int maxDepth)
{
    SnapCoveDisplayGuard guard;
    if (!guard || window == 0)
    {
        return 0;
    }
    const QRect frame = frameRect(window);
    if (frame.isEmpty() || !frame.contains(point))
    {
        return 0;
    }
    const Window child = snapCoveDeepestChildLocked(guard.display, Window(window), point, frame, 0,
                                                    std::max(1, maxDepth));
    return quintptr(child);
}

quintptr windowAt(const QPoint& point, bool includeOwn, bool deepest)
{
    SnapCoveDisplayGuard guard;
    if (!guard)
    {
        return 0;
    }
    const QVector<quint32> order = snapCoveStackingOrder(guard.display);
    for (auto it = order.crbegin(); it != order.crend(); ++it)
    {
        const Window window = Window(*it);
        XWindowAttributes attributes{};
        if (!snapCoveSafeGetWindowAttributes(guard.display, window, &attributes))
        {
            continue;
        }
        if (attributes.map_state != IsViewable || attributes.override_redirect != 0)
        {
            continue;
        }
        if (!includeOwn && snapCovePidLocked(guard.display, window) == quint32(::getpid()))
        {
            continue;
        }
        bool dockLike = false;
        if (snapCoveIsDesktopType(guard.display, window, &dockLike))
        {
            continue;
        }
        if (snapCoveHasAtomState(guard.display, window, "_NET_WM_STATE_HIDDEN"))
        {
            continue;
        }
        QRect frame;
        if (!snapCoveFrameContains(guard.display, window, point, &frame))
        {
            continue;
        }
        if (deepest)
        {
            const Window child =
                snapCoveDeepestChildLocked(guard.display, window, point, frame, 0, 8);
            if (child != None)
            {
                return quintptr(child);
            }
        }
        return quintptr(window);
    }
    return 0;
}

QVector<quintptr> windowsIntersecting(const QRect& rect, bool ownOnly)
{
    QVector<quintptr> result;
    SnapCoveDisplayGuard guard;
    if (!guard || rect.isEmpty())
    {
        return result;
    }
    const quint32 ownPid = quint32(::getpid());
    for (const quint32 value : snapCoveStackingOrder(guard.display))
    {
        const Window window = Window(value);
        XWindowAttributes attributes{};
        if (!snapCoveSafeGetWindowAttributes(guard.display, window, &attributes))
        {
            continue;
        }
        if (attributes.map_state != IsViewable || attributes.override_redirect != 0)
        {
            continue;
        }
        if (ownOnly && snapCovePidLocked(guard.display, window) != ownPid)
        {
            continue;
        }
        const QRect frame = frameRect(quintptr(window));
        if (frame.intersects(rect))
        {
            result.append(quintptr(window));
        }
    }
    return result;
}

quintptr activeWindow()
{
    SnapCoveDisplayGuard guard;
    if (!guard)
    {
        return 0;
    }

    QVector<quint32> values;
    if (snapCoveGetWindows(guard.display, DefaultRootWindow(guard.display),
                           snapCoveAtom("_NET_ACTIVE_WINDOW"), &values) &&
        !values.isEmpty())
    {
        return quintptr(values.first());
    }
    return 0;
}

quintptr selectionOwnerWindow(bool clipboard)
{
    SnapCoveDisplayGuard guard;
    if (!guard)
    {
        return 0;
    }
    const Atom selection = snapCoveAtom(clipboard ? "CLIPBOARD" : "PRIMARY");
    return quintptr(XGetSelectionOwner(guard.display, selection));
}

bool activateWindow(quintptr window)
{
    SnapCoveDisplayGuard guard;
    if (!guard || window == 0)
    {
        return false;
    }
    Display* display = guard.display;
    const Window w = Window(window);
    XWindowAttributes attributes{};
    if (!snapCoveSafeGetWindowAttributes(display, w, &attributes))
    {
        return false;
    }
    const Window root = DefaultRootWindow(display);
    if (attributes.map_state != IsViewable ||
        snapCoveHasAtomState(display, w, "_NET_WM_STATE_HIDDEN"))
    {
        XMapRaised(display, w);
        if (snapCoveHasAtomState(display, w, "_NET_WM_STATE_HIDDEN"))
        {
            XEvent event{};
            event.xclient.type = ClientMessage;
            event.xclient.window = w;
            event.xclient.message_type = snapCoveAtom("_NET_WM_STATE");
            event.xclient.format = 32;
            event.xclient.data.l[0] = 0;
            event.xclient.data.l[1] = long(snapCoveAtom("_NET_WM_STATE_HIDDEN"));
            event.xclient.data.l[2] = 0;
            event.xclient.data.l[3] = 2;
            XSendEvent(display, root, False, SubstructureRedirectMask | SubstructureNotifyMask,
                       &event);
        }
    }
    XRaiseWindow(display, w);
    XEvent activeEvent{};
    activeEvent.xclient.type = ClientMessage;
    activeEvent.xclient.window = w;
    activeEvent.xclient.message_type = snapCoveAtom("_NET_ACTIVE_WINDOW");
    activeEvent.xclient.format = 32;
    activeEvent.xclient.data.l[0] = 2;
    activeEvent.xclient.data.l[1] = CurrentTime;
    activeEvent.xclient.data.l[2] = 0;
    XSendEvent(display, root, False, SubstructureRedirectMask | SubstructureNotifyMask,
               &activeEvent);
    g_lastErrorCode = 0;
    XSetInputFocus(display, w, RevertToPointerRoot, CurrentTime);
    XSync(display, False);
    for (int attempt = 0; attempt < 20; ++attempt)
    {
        if (activeWindow() == window)
        {
            return true;
        }
        Window focused = None;
        int revertTo = RevertToNone;
        XGetInputFocus(display, &focused, &revertTo);
        if (focused == w)
        {
            return true;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    return activeWindow() == window;
}

bool closeWindow(quintptr window)
{
    SnapCoveDisplayGuard guard;
    if (!guard || window == 0)
    {
        return false;
    }
    Display* display = guard.display;
    const Window w = Window(window);
    XEvent event{};
    event.xclient.type = ClientMessage;
    event.xclient.window = w;
    event.xclient.message_type = snapCoveAtom("_NET_CLOSE_WINDOW");
    event.xclient.format = 32;
    event.xclient.data.l[0] = CurrentTime;
    event.xclient.data.l[1] = 2;
    XSendEvent(display, DefaultRootWindow(display), False,
               SubstructureRedirectMask | SubstructureNotifyMask, &event);
    XFlush(display);
    return true;
}

void raiseWindow(quintptr window)
{
    SnapCoveDisplayGuard guard;
    if (!guard || window == 0)
    {
        return;
    }
    XRaiseWindow(guard.display, Window(window));
    XFlush(guard.display);
}

bool setWindowAbove(quintptr window, bool above)
{
    SnapCoveDisplayGuard guard;
    if (!guard || window == 0)
    {
        return false;
    }
    Display* display = guard.display;
    const Window w = Window(window);
    XEvent event{};
    event.xclient.type = ClientMessage;
    event.xclient.window = w;
    event.xclient.message_type = snapCoveAtom("_NET_WM_STATE");
    event.xclient.format = 32;
    event.xclient.data.l[0] = above ? 1 : 0;
    event.xclient.data.l[1] = long(snapCoveAtom("_NET_WM_STATE_ABOVE"));
    event.xclient.data.l[2] = 0;
    event.xclient.data.l[3] = 2;
    XSendEvent(display, DefaultRootWindow(display), False,
               SubstructureRedirectMask | SubstructureNotifyMask, &event);
    if (above)
    {
        XRaiseWindow(display, w);
    }
    XFlush(display);
    return true;
}

bool setWindowInputPassthrough(quintptr window, bool passthrough)
{
    SnapCoveDisplayGuard guard;
    if (!guard || window == 0)
    {
        return false;
    }
    Display* display = guard.display;
    int eventBase = 0;
    int errorBase = 0;
    if (!XShapeQueryExtension(display, &eventBase, &errorBase))
    {
        return false;
    }
    const Window w = Window(window);
    installErrorHandler();
    g_lastErrorCode = 0;
    if (passthrough)
    {

        XShapeCombineRectangles(display, w, ShapeInput, 0, 0, nullptr, 0, ShapeSet, Unsorted);
    }
    else
    {

        XShapeCombineMask(display, w, ShapeInput, 0, 0, None, ShapeSet);
    }
    XSync(display, False);
    return g_lastErrorCode == 0;
}

bool windowInputPassthrough(quintptr window)
{
    SnapCoveDisplayGuard guard;
    if (!guard || window == 0)
    {
        return false;
    }
    Display* display = guard.display;
    int eventBase = 0;
    int errorBase = 0;
    if (!XShapeQueryExtension(display, &eventBase, &errorBase))
    {
        return false;
    }
    int count = 0;
    int ordering = 0;
    installErrorHandler();
    g_lastErrorCode = 0;
    XRectangle* rectangles =
        XShapeGetRectangles(display, Window(window), ShapeInput, &count, &ordering);
    if (rectangles)
    {
        XFree(rectangles);
    }
    return g_lastErrorCode == 0 && count == 0;
}

bool setWindowMapped(quintptr window, bool mapped)
{
    SnapCoveDisplayGuard guard;
    if (!guard || window == 0)
    {
        return false;
    }
    if (mapped)
    {
        XMapRaised(guard.display, Window(window));
    }
    else
    {
        XUnmapWindow(guard.display, Window(window));
    }
    XSync(guard.display, False);
    return true;
}

bool setWindowBackgroundImage(quintptr window, const QImage& image)
{
    SnapCoveDisplayGuard guard;
    if (!guard || window == 0 || image.isNull())
    {
        return false;
    }
    const Window win = Window(window);
    XWindowAttributes attr{};
    if (!XGetWindowAttributes(guard.display, win, &attr))
    {
        return false;
    }
    const int depth = attr.depth;
    const QImage argb = image.convertToFormat(QImage::Format_ARGB32);
    const int width = argb.width();
    const int height = argb.height();
    if (width <= 0 || height <= 0 || width != attr.width || height != attr.height)
    {
        return false;
    }

    installErrorHandler();
    g_lastErrorCode = 0;

    Pixmap pixmap = XCreatePixmap(guard.display, win, static_cast<unsigned int>(width),
                                  static_cast<unsigned int>(height), static_cast<unsigned int>(depth));
    if (pixmap == None)
    {
        return false;
    }

    XImage* ximage = XCreateImage(guard.display, attr.visual, static_cast<unsigned int>(depth),
                                  ZPixmap, 0, nullptr, static_cast<unsigned int>(width),
                                  static_cast<unsigned int>(height), 32, 0);
    if (!ximage)
    {
        XFreePixmap(guard.display, pixmap);
        return false;
    }
    const size_t bytes =
        static_cast<size_t>(ximage->bytes_per_line) * static_cast<size_t>(height);
    ximage->data = static_cast<char*>(std::calloc(bytes, 1));
    if (!ximage->data)
    {
        XDestroyImage(ximage);
        XFreePixmap(guard.display, pixmap);
        return false;
    }
    for (int y = 0; y < height; ++y)
    {
        const QRgb* line = reinterpret_cast<const QRgb*>(argb.constScanLine(y));
        for (int x = 0; x < width; ++x)
        {
            XPutPixel(ximage, x, y,
                      static_cast<unsigned long>((qRed(line[x]) << 16) | (qGreen(line[x]) << 8) |
                                                 qBlue(line[x])));
        }
    }

    GC gc = XCreateGC(guard.display, pixmap, 0, nullptr);
    if (!gc)
    {
        XDestroyImage(ximage);
        XFreePixmap(guard.display, pixmap);
        return false;
    }
    XPutImage(guard.display, pixmap, gc, ximage, 0, 0, 0, 0,
              static_cast<unsigned int>(width), static_cast<unsigned int>(height));
    XFreeGC(guard.display, gc);
    XDestroyImage(ximage);

    XSetWindowBackgroundPixmap(guard.display, win, pixmap);
    XClearWindow(guard.display, win);
    XSync(guard.display, False);
    XFreePixmap(guard.display, pixmap);
    return g_lastErrorCode == 0;
}

QPoint cursorPosition()
{
    SnapCoveDisplayGuard guard;
    if (!guard)
    {
        return {};
    }
    Window rootReturn = None;
    Window childReturn = None;
    int rootX = 0;
    int rootY = 0;
    int windowX = 0;
    int windowY = 0;
    unsigned int mask = 0;
    if (!XQueryPointer(guard.display, DefaultRootWindow(guard.display), &rootReturn, &childReturn,
                       &rootX, &rootY, &windowX, &windowY, &mask))
    {
        return {};
    }
    return QPoint(rootX, rootY);
}

bool warpCursor(const QPoint& point)
{
    SnapCoveDisplayGuard guard;
    if (!guard)
    {
        return false;
    }
    return XWarpPointer(guard.display, None, DefaultRootWindow(guard.display), 0, 0, 0, 0,
                        point.x(), point.y()) != 0;
}

bool sendPointerMove(const QPoint& point, QString* error)
{
    if (error)
    {
        error->clear();
    }
    SnapCoveDisplayGuard guard;
    if (!guard)
    {
        if (error)
        {
            *error = QStringLiteral("无法连接 X11 显示");
        }
        return false;
    }
    const bool ok = XTestFakeMotionEvent(guard.display, -1, point.x(), point.y(), CurrentTime) != 0;
    XSync(guard.display, False);
    if (!ok && error)
    {
        *error = QStringLiteral("XTest 移动指针失败");
    }
    return ok;
}

bool sendWheelAt(const QPoint& point, int notches, bool horizontal, QString* error)
{
    if (error)
    {
        error->clear();
    }
    if (notches == 0)
    {
        return true;
    }
    SnapCoveDisplayGuard guard;
    if (!guard)
    {
        if (error)
        {
            *error = QStringLiteral("无法连接 X11 显示");
        }
        return false;
    }
    Display* display = guard.display;
    const QPoint previous = cursorPosition();
    g_lastInjectionMs.store(snapCoveNowMs(), std::memory_order_release);
    if (XTestFakeMotionEvent(display, -1, point.x(), point.y(), CurrentTime) == 0)
    {
        if (error)
        {
            *error = QStringLiteral("XTest 移动指针失败");
        }
        return false;
    }
    XSync(display, False);
    const int positiveButton = horizontal ? 7 : 4;
    const int negativeButton = horizontal ? 6 : 5;
    const int button = notches > 0 ? positiveButton : negativeButton;
    const int count = std::abs(notches);
    bool ok = true;
    for (int i = 0; i < count; ++i)
    {
        const unsigned int xButton = static_cast<unsigned int>(button);
        if (XTestFakeButtonEvent(display, xButton, True, CurrentTime) == 0 ||
            XTestFakeButtonEvent(display, xButton, False, CurrentTime) == 0)
        {
            ok = false;
            break;
        }
        XFlush(display);
        if (i + 1 < count)
        {
            std::this_thread::sleep_for(std::chrono::milliseconds(2));
        }
    }
    g_lastInjectionMs.store(snapCoveNowMs(), std::memory_order_release);
    XSync(display, False);
    XTestFakeMotionEvent(display, -1, previous.x(), previous.y(), CurrentTime);
    XSync(display, False);
    if (!ok && error)
    {
        *error = QStringLiteral("XTest 注入滚轮事件失败");
    }
    return ok;
}

bool sendScrollKey(int direction, QString* error)
{
    if (error)
    {
        error->clear();
    }
    SnapCoveDisplayGuard guard;
    if (!guard)
    {
        if (error)
        {
            *error = QStringLiteral("无法连接 X11 显示");
        }
        return false;
    }
    Display* display = guard.display;
    const KeySym symbol = direction < 0 ? XK_Up : XK_Down;
    const KeyCode keyCode = XKeysymToKeycode(display, symbol);
    if (keyCode == 0)
    {
        if (error)
        {
            *error = QStringLiteral("无法解析方向按键");
        }
        return false;
    }
    g_lastInjectionMs.store(snapCoveNowMs(), std::memory_order_release);
    bool ok = true;
    constexpr int repeats = 3;
    for (int i = 0; i < repeats; ++i)
    {
        ok = XTestFakeKeyEvent(display, keyCode, True, CurrentTime) != 0 && ok;
        XFlush(display);
        std::this_thread::sleep_for(std::chrono::milliseconds(18));
        ok = XTestFakeKeyEvent(display, keyCode, False, CurrentTime) != 0 && ok;
        XFlush(display);
        std::this_thread::sleep_for(std::chrono::milliseconds(22));
    }
    XSync(display, False);
    std::this_thread::sleep_for(std::chrono::milliseconds(12));
    if (!ok && error)
    {
        *error = QStringLiteral("XTest 注入方向按键失败");
    }
    return ok;
}

bool sendLeftClick(QString* error)
{
    if (error)
    {
        error->clear();
    }
    SnapCoveDisplayGuard guard;
    if (!guard)
    {
        if (error)
        {
            *error = QStringLiteral("无法连接 X11 显示");
        }
        return false;
    }
    g_lastInjectionMs.store(snapCoveNowMs(), std::memory_order_release);
    const bool ok = XTestFakeButtonEvent(guard.display, Button1, True, CurrentTime) != 0 &&
                    XTestFakeButtonEvent(guard.display, Button1, False, CurrentTime) != 0;
    XSync(guard.display, False);
    std::this_thread::sleep_for(std::chrono::milliseconds(30));
    if (!ok && error)
    {
        *error = QStringLiteral("模拟鼠标点击失败");
    }
    return ok;
}

bool sendRightClick(QString* error)
{
    if (error)
    {
        error->clear();
    }
    SnapCoveDisplayGuard guard;
    if (!guard)
    {
        if (error)
        {
            *error = QStringLiteral("无法连接 X11 显示");
        }
        return false;
    }
    g_lastInjectionMs.store(snapCoveNowMs(), std::memory_order_release);
    const bool ok = XTestFakeButtonEvent(guard.display, Button3, True, CurrentTime) != 0 &&
                    XTestFakeButtonEvent(guard.display, Button3, False, CurrentTime) != 0;
    XSync(guard.display, False);
    std::this_thread::sleep_for(std::chrono::milliseconds(30));
    if (!ok && error)
    {
        *error = QStringLiteral("模拟鼠标右键点击失败");
    }
    return ok;
}

bool sendKeySequence(const QKeySequence& sequence, QString* error)
{
    if (error)
    {
        error->clear();
    }
    if (sequence.isEmpty())
    {
        if (error)
        {
            *error = QStringLiteral("快捷键为空");
        }
        return false;
    }
    SnapCoveDisplayGuard guard;
    if (!guard)
    {
        if (error)
        {
            *error = QStringLiteral("无法连接 X11 显示");
        }
        return false;
    }
    Display* display = guard.display;
    const QKeyCombination combination = sequence[0];
    const KeySym keySym = snapCoveKeySymForQtKey(combination.key());
    if (keySym == NoSymbol)
    {
        if (error)
        {
            *error = QStringLiteral("不支持的按键: %1")
                         .arg(sequence.toString(QKeySequence::PortableText));
        }
        return false;
    }
    const KeyCode keyCode = XKeysymToKeycode(display, keySym);
    if (keyCode == 0)
    {
        if (error)
        {
            *error = QStringLiteral("无法映射按键: %1")
                         .arg(sequence.toString(QKeySequence::PortableText));
        }
        return false;
    }
    QVector<KeySym> modifierSyms;
    snapCoveModifierSyms(combination.keyboardModifiers(), &modifierSyms);
    QVector<KeyCode> modifierCodes;
    for (const KeySym sym : modifierSyms)
    {
        const KeyCode code = XKeysymToKeycode(display, sym);
        if (code != 0)
        {
            modifierCodes.append(code);
        }
    }
    g_lastInjectionMs.store(snapCoveNowMs(), std::memory_order_release);
    for (const KeyCode code : modifierCodes)
    {
        XTestFakeKeyEvent(display, code, True, CurrentTime);
    }
    XTestFakeKeyEvent(display, keyCode, True, CurrentTime);
    XFlush(display);
    std::this_thread::sleep_for(std::chrono::milliseconds(8));
    XTestFakeKeyEvent(display, keyCode, False, CurrentTime);
    for (auto it = modifierCodes.crbegin(); it != modifierCodes.crend(); ++it)
    {
        XTestFakeKeyEvent(display, *it, False, CurrentTime);
    }
    g_lastInjectionMs.store(snapCoveNowMs(), std::memory_order_release);
    XSync(display, False);
    return true;
}

static unsigned int snapCovePointerStateFor(Display* display)
{
    if (!display)
    {
        return 0;
    }
    Window rootReturn = None;
    Window childReturn = None;
    int rootX = 0;
    int rootY = 0;
    int windowX = 0;
    int windowY = 0;
    unsigned int mask = 0;
    XQueryPointer(display, DefaultRootWindow(display), &rootReturn, &childReturn, &rootX, &rootY,
                  &windowX, &windowY, &mask);
    return mask;
}

class GlobalInputMonitor::Impl
{
  public:
    ~Impl()
    {
        stop();
    }

    bool start(WheelCallback wheel, KeyCallback key, QString* error)
    {
        return snapCoveStart(std::move(wheel), std::move(key), nullptr, error);
    }

    bool startRaw(RawCallback callback, QString* error)
    {
        return snapCoveStart(nullptr, nullptr, std::move(callback), error);
    }

    bool snapCoveStart(WheelCallback wheel, KeyCallback key, RawCallback raw, QString* error)
    {
        stop();
        if (!wheel && !key && !raw)
        {
            if (error)
            {
                *error = QStringLiteral("全局监听回调为空");
            }
            return false;
        }
        snapCoveWheel_ = std::move(wheel);
        snapCoveKey_ = std::move(key);
        snapCoveRaw_ = std::move(raw);
        snapCoveRunning_.store(true, std::memory_order_release);
        snapCoveThread_ = std::thread([this] { snapCoveRun(); });

        for (int attempt = 0; attempt < 200; ++attempt)
        {
            const int state = snapCoveInitState_.load(std::memory_order_acquire);
            if (state != 0)
            {
                if (state < 0)
                {
                    if (error)
                    {
                        std::lock_guard<std::mutex> lock(snapCoveErrorMutex_);
                        *error = snapCoveInitError_;
                    }
                    stop();
                    return false;
                }
                return true;
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
        }
        if (error)
        {
            *error = QStringLiteral("全局输入监听初始化超时");
        }
        stop();
        return false;
    }

    void stop()
    {
        snapCoveRunning_.store(false, std::memory_order_release);
        if (snapCoveThread_.joinable())
        {
            snapCoveThread_.join();
        }
        snapCoveInitState_.store(0, std::memory_order_release);
    }

    bool isRunning() const
    {
        return snapCoveRunning_.load(std::memory_order_acquire) && snapCoveInitState_.load() > 0;
    }

  private:
    void snapCoveSetInitError(const QString& message)
    {
        {
            std::lock_guard<std::mutex> lock(snapCoveErrorMutex_);
            snapCoveInitError_ = message;
        }
        snapCoveInitState_.store(-1, std::memory_order_release);
    }

    void snapCoveRun()
    {
        Display* display = XOpenDisplay(nullptr);
        if (!display)
        {
            snapCoveSetInitError(QStringLiteral("无法连接 X11 显示"));
            return;
        }
        installErrorHandler();

        int xiOpcode = 0;
        int xiEvent = 0;
        int xiError = 0;
        if (!XQueryExtension(display, "XInputExtension", &xiOpcode, &xiEvent, &xiError))
        {
            snapCoveSetInitError(QStringLiteral("XInput2 扩展不可用"));
            XCloseDisplay(display);
            return;
        }
        int major = 2;
        int minor = 0;
        if (XIQueryVersion(display, &major, &minor) != Success)
        {
            snapCoveSetInitError(QStringLiteral("XInput2 版本协商失败"));
            XCloseDisplay(display);
            return;
        }
        unsigned char mask[XIMaskLen(XI_LASTEVENT)]{};
        if (snapCoveWheel_ || snapCoveRaw_)
        {
            XISetMask(mask, XI_RawButtonPress);
        }
        if (snapCoveKey_ || snapCoveRaw_)
        {
            XISetMask(mask, XI_RawKeyPress);
        }
        if (snapCoveRaw_)
        {
            XISetMask(mask, XI_RawButtonRelease);
            XISetMask(mask, XI_RawMotion);
            XISetMask(mask, XI_RawKeyRelease);
        }
        XIEventMask eventMask{};
        eventMask.deviceid = XIAllMasterDevices;
        eventMask.mask_len = sizeof(mask);
        eventMask.mask = mask;
        const Window root = DefaultRootWindow(display);
        if (XISelectEvents(display, root, &eventMask, 1) != Success)
        {
            snapCoveSetInitError(QStringLiteral("无法监听全局输入事件"));
            XCloseDisplay(display);
            return;
        }
        XFlush(display);
        snapCoveDisplay_ = display;
        snapCoveInitState_.store(1, std::memory_order_release);

        const int fd = ConnectionNumber(display);
        while (snapCoveRunning_.load(std::memory_order_acquire))
        {
            while (XPending(display) > 0)
            {
                XEvent event{};
                XNextEvent(display, &event);
                snapCoveHandleEvent(display, event);
            }
            struct pollfd descriptor{};
            descriptor.fd = fd;
            descriptor.events = POLLIN;
            poll(&descriptor, 1, 20);
        }
        snapCoveDisplay_ = nullptr;
        XCloseDisplay(display);
    }

    void snapCoveHandleEvent(Display* display, XEvent& event)
    {
        XGenericEventCookie* cookie = &event.xcookie;
        if (cookie->type != GenericEvent || !XGetEventData(display, cookie))
        {
            return;
        }
        if (cookie->extension != 0)
        {
            const auto* raw = static_cast<const XIRawEvent*>(cookie->data);
            const int detail = raw->detail;
            const unsigned int state = snapCovePointerStateFor(display);
            switch (cookie->evtype)
            {
            case XI_RawButtonPress:
            {
                const qint64 now = snapCoveNowMs();
                const qint64 lastInjection = g_lastInjectionMs.load(std::memory_order_acquire);
                const bool injected = lastInjection != 0 && now - lastInjection < 150;
                QPoint pointer;
                if (detail >= 4 && detail <= 7 && snapCoveWheel_ && !injected)
                {
                    bool horizontal = detail >= 6;
                    int delta = 0;
                    if (detail == 4 || detail == 6)
                    {
                        delta = -120;
                    }
                    else
                    {
                        delta = 120;
                    }
                    if ((detail == 4 || detail == 5) && (state & ShiftMask) != 0)
                    {
                        horizontal = true;
                        delta = detail == 4 ? -120 : 120;
                    }
                    pointer = cursorPosition();
                    WheelCallback callback = snapCoveWheel_;
                    if (callback && delta != 0)
                    {
                        try
                        {
                            callback(delta, pointer, horizontal);
                        }
                        catch (...)
                        {
                        }
                    }
                }
                if (snapCoveRaw_)
                {
                    if (pointer.isNull())
                    {
                        pointer = cursorPosition();
                    }
                    RawCallback callback = snapCoveRaw_;
                    try
                    {
                        callback(RawEventKind::ButtonDown, detail, state, pointer);
                    }
                    catch (...)
                    {
                    }
                }
                break;
            }
            case XI_RawButtonRelease:
                if (snapCoveRaw_)
                {
                    RawCallback callback = snapCoveRaw_;
                    try
                    {
                        callback(RawEventKind::ButtonUp, detail, state, cursorPosition());
                    }
                    catch (...)
                    {
                    }
                }
                break;
            case XI_RawMotion:
                if (snapCoveRaw_)
                {
                    RawCallback callback = snapCoveRaw_;
                    try
                    {
                        callback(RawEventKind::MotionEvent, 0, state, cursorPosition());
                    }
                    catch (...)
                    {
                    }
                }
                break;
            case XI_RawKeyPress:
            case XI_RawKeyRelease:
            {
                const KeySym keySym = XkbKeycodeToKeysym(display, KeyCode(detail), 0, 0);
                if (keySym == NoSymbol)
                {
                    break;
                }
                if (cookie->evtype == XI_RawKeyPress && snapCoveKey_)
                {
                    KeyCallback callback = snapCoveKey_;
                    try
                    {
                        callback(unsigned(keySym), state);
                    }
                    catch (...)
                    {
                    }
                }
                if (snapCoveRaw_)
                {
                    RawCallback callback = snapCoveRaw_;
                    const RawEventKind kind = cookie->evtype == XI_RawKeyPress
                                                  ? RawEventKind::KeyDown
                                                  : RawEventKind::KeyUp;
                    try
                    {
                        callback(kind, int(keySym), state, QPoint());
                    }
                    catch (...)
                    {
                    }
                }
                break;
            }
            default:
                break;
            }
        }
        XFreeEventData(display, cookie);
    }

    WheelCallback snapCoveWheel_;
    KeyCallback snapCoveKey_;
    RawCallback snapCoveRaw_;
    std::thread snapCoveThread_;
    std::atomic_bool snapCoveRunning_{false};
    std::atomic<int> snapCoveInitState_{0};
    std::mutex snapCoveErrorMutex_;
    QString snapCoveInitError_;
    Display* snapCoveDisplay_ = nullptr;
};

GlobalInputMonitor::GlobalInputMonitor() : snapCoveImpl_(std::make_unique<Impl>()) {}

GlobalInputMonitor::~GlobalInputMonitor() = default;

bool GlobalInputMonitor::start(WheelCallback wheel, KeyCallback key, QString* error)
{
    return snapCoveImpl_->start(std::move(wheel), std::move(key), error);
}

bool GlobalInputMonitor::startRaw(RawCallback callback, QString* error)
{
    return snapCoveImpl_->startRaw(std::move(callback), error);
}

void GlobalInputMonitor::stop()
{
    snapCoveImpl_->stop();
}

bool GlobalInputMonitor::isRunning() const
{
    return snapCoveImpl_->isRunning();
}

}
