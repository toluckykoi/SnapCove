// @Author      ：幸运锦鲤
// @Time        : 2026-11-30
// @version     : C++
// @Update time : 2026-12-23
// @Description : 剪贴板内容粘贴与定位实现

#include <snapcove/SnapCoveClipboardPaste.h>

#include <QFileInfo>
#include <QKeyCombination>
#include <QRegularExpression>
#include <QStringList>

#include <algorithm>
#include <iterator>
#include <string>
#include <vector>

#if defined(Q_OS_WIN)
#include <windows.h>
#elif defined(Q_OS_LINUX) || defined(Q_OS_MACOS)
#include <snapcove/SnapCoveLog.h>

#include <QClipboard>
#include <QCoreApplication>
#include <QGuiApplication>
#include <QImage>
#include <QMimeData>
#include <QThread>
#include <QUrl>

#include <atomic>
#include <chrono>
#endif

#if defined(Q_OS_LINUX)
#include <snapcove/SnapCoveLinuxSession.h>
#include <snapcove/SnapCoveX11Support.h>
#elif defined(Q_OS_MACOS)
#include <snapcove/SnapCoveMacSupport.h>
#endif

namespace snapcove
{

#if defined(Q_OS_LINUX) || defined(Q_OS_MACOS)

namespace
{

std::atomic<qint64> g_snapCoveIgnoreUntilMs{0};

qint64 snapCoveNowMs()
{
    using namespace std::chrono;
    return duration_cast<milliseconds>(steady_clock::now().time_since_epoch()).count();
}

bool snapCoveIsTextFormat(const QString& name)
{
    return name.compare(QStringLiteral("text/plain"), Qt::CaseInsensitive) == 0 ||
           name.compare(QStringLiteral("UTF8_STRING"), Qt::CaseInsensitive) == 0 ||
           name.compare(QStringLiteral("STRING"), Qt::CaseInsensitive) == 0 ||
           name.compare(QStringLiteral("TEXT"), Qt::CaseInsensitive) == 0 ||
           name.compare(QStringLiteral("CF_TEXT"), Qt::CaseInsensitive) == 0 ||
           name.compare(QStringLiteral("CF_OEMTEXT"), Qt::CaseInsensitive) == 0 ||
           name.compare(QStringLiteral("CF_UNICODETEXT"), Qt::CaseInsensitive) == 0;
}

QString snapCoveDecodeText(const QString& name, const QByteArray& data)
{
    if (name.compare(QStringLiteral("CF_UNICODETEXT"), Qt::CaseInsensitive) == 0)
    {
        QByteArray trimmed = data;
        while (trimmed.endsWith(QByteArray(2, '\0')))
        {
            trimmed.chop(2);
        }
        return QString::fromUtf16(reinterpret_cast<const char16_t*>(trimmed.constData()),
                                  trimmed.size() / 2);
    }
    QByteArray trimmed = data;
    while (trimmed.endsWith('\0'))
    {
        trimmed.chop(1);
    }
    return QString::fromUtf8(trimmed);
}

QString snapCovePatternToRegularExpression(const QString& pattern)
{
    QString escaped;
    escaped.reserve(pattern.size() * 2);
    for (const QChar character : pattern)
    {
        if (character == QLatin1Char('*'))
        {
            escaped += QStringLiteral(".*");
        }
        else if (character == QLatin1Char('?'))
        {
            escaped += QLatin1Char('.');
        }
        else
        {
            escaped += QRegularExpression::escape(QString(character));
        }
    }
    return QStringLiteral("^%1$").arg(escaped);
}

bool snapCovePatternMatches(const QString& pattern, const QString& value)
{
    const QString trimmed = pattern.trimmed();
    if (trimmed.isEmpty())
    {
        return false;
    }
    if (trimmed == QStringLiteral("*"))
    {
        return true;
    }
    const QRegularExpression expression(snapCovePatternToRegularExpression(trimmed),
                                        QRegularExpression::CaseInsensitiveOption);
    return expression.match(value).hasMatch();
}

QMimeData* snapCoveCloneMimeData(const QMimeData& source)
{
    auto* copy = new QMimeData;
    const QStringList formats = source.formats();
    for (const QString& format : formats)
    {
        copy->setData(format, source.data(format));
    }
    return copy;
}

}

#endif

#if defined(Q_OS_WIN)

namespace
{

constexpr wchar_t snapCoveIgnoreFormatName[] = L"SnapCoveIgnoreClipboard";

UINT snapCoveIgnoreClipboardFormat()
{
    static const UINT format = ::RegisterClipboardFormatW(snapCoveIgnoreFormatName);
    return format;
}

bool snapCoveOpenClipboardWithRetry(HWND owner)
{
    for (int attempt = 0; attempt < 10; ++attempt)
    {
        if (::OpenClipboard(owner))
        {
            return true;
        }
        ::Sleep(10);
    }
    return false;
}

UINT snapCoveClipboardFormatId(const QString& name)
{
    if (name.compare(QStringLiteral("CF_TEXT"), Qt::CaseInsensitive) == 0)
    {
        return CF_TEXT;
    }
    if (name.compare(QStringLiteral("CF_BITMAP"), Qt::CaseInsensitive) == 0)
    {
        return CF_BITMAP;
    }
    if (name.compare(QStringLiteral("CF_METAFILEPICT"), Qt::CaseInsensitive) == 0)
    {
        return CF_METAFILEPICT;
    }
    if (name.compare(QStringLiteral("CF_SYLK"), Qt::CaseInsensitive) == 0)
    {
        return CF_SYLK;
    }
    if (name.compare(QStringLiteral("CF_DIF"), Qt::CaseInsensitive) == 0)
    {
        return CF_DIF;
    }
    if (name.compare(QStringLiteral("CF_TIFF"), Qt::CaseInsensitive) == 0)
    {
        return CF_TIFF;
    }
    if (name.compare(QStringLiteral("CF_OEMTEXT"), Qt::CaseInsensitive) == 0)
    {
        return CF_OEMTEXT;
    }
    if (name.compare(QStringLiteral("CF_DIB"), Qt::CaseInsensitive) == 0)
    {
        return CF_DIB;
    }
    if (name.compare(QStringLiteral("CF_DIBV5"), Qt::CaseInsensitive) == 0)
    {
        return CF_DIBV5;
    }
    if (name.compare(QStringLiteral("CF_PALETTE"), Qt::CaseInsensitive) == 0)
    {
        return CF_PALETTE;
    }
    if (name.compare(QStringLiteral("CF_PENDATA"), Qt::CaseInsensitive) == 0)
    {
        return CF_PENDATA;
    }
    if (name.compare(QStringLiteral("CF_RIFF"), Qt::CaseInsensitive) == 0)
    {
        return CF_RIFF;
    }
    if (name.compare(QStringLiteral("CF_WAVE"), Qt::CaseInsensitive) == 0)
    {
        return CF_WAVE;
    }
    if (name.compare(QStringLiteral("CF_UNICODETEXT"), Qt::CaseInsensitive) == 0)
    {
        return CF_UNICODETEXT;
    }
    if (name.compare(QStringLiteral("CF_ENHMETAFILE"), Qt::CaseInsensitive) == 0)
    {
        return CF_ENHMETAFILE;
    }
    if (name.compare(QStringLiteral("CF_HDROP"), Qt::CaseInsensitive) == 0)
    {
        return CF_HDROP;
    }
    if (name.compare(QStringLiteral("CF_LOCALE"), Qt::CaseInsensitive) == 0)
    {
        return CF_LOCALE;
    }
    if (name.isEmpty())
    {
        return 0;
    }
    const std::wstring wide = name.toStdWString();
    return ::RegisterClipboardFormatW(wide.c_str());
}

bool snapCoveSetClipboardBytes(UINT format, const QByteArray& data)
{
    if (format == 0)
    {
        return false;
    }
    const SIZE_T size = static_cast<SIZE_T>(std::max<qsizetype>(1, data.size()));
    HGLOBAL memory = ::GlobalAlloc(GMEM_MOVEABLE, size);
    if (!memory)
    {
        return false;
    }
    void* target = ::GlobalLock(memory);
    if (!target)
    {
        ::GlobalFree(memory);
        return false;
    }
    if (!data.isEmpty())
    {
        CopyMemory(target, data.constData(), static_cast<SIZE_T>(data.size()));
    }
    else
    {
        *static_cast<char*>(target) = '\0';
    }
    ::GlobalUnlock(memory);
    if (!::SetClipboardData(format, memory))
    {
        ::GlobalFree(memory);
        return false;
    }
    return true;
}

bool snapCoveSetIgnoreMarker()
{
    const UINT format = snapCoveIgnoreClipboardFormat();
    if (!format)
    {
        return false;
    }
    HGLOBAL memory = ::GlobalAlloc(GMEM_MOVEABLE, sizeof(DWORD));
    if (!memory)
    {
        return false;
    }
    void* data = ::GlobalLock(memory);
    if (!data)
    {
        ::GlobalFree(memory);
        return false;
    }
    const DWORD value = 1;
    CopyMemory(data, &value, sizeof(value));
    ::GlobalUnlock(memory);
    if (!::SetClipboardData(format, memory))
    {
        ::GlobalFree(memory);
        return false;
    }
    return true;
}

QVector<SnapCoveClipboardFormat>
snapCovePlainTextFormats(const QVector<SnapCoveClipboardFormat>& formats)
{
    const QString text = snapCoveClipboardTextFromFormats(formats, true);
    QVector<SnapCoveClipboardFormat> plain;
    if (text.isEmpty())
    {
        return plain;
    }
    QByteArray utf16(reinterpret_cast<const char*>(text.utf16()),
                     (text.size() + 1) * static_cast<qsizetype>(sizeof(char16_t)));
    plain.append(SnapCoveClipboardFormat{QStringLiteral("CF_UNICODETEXT"), utf16});
    QByteArray local = text.toLocal8Bit();
    local.append('\0');
    plain.append(SnapCoveClipboardFormat{QStringLiteral("CF_TEXT"), local});
    return plain;
}

bool snapCoveIsModifierKey(int key)
{
    switch (key)
    {
    case Qt::Key_Control:
    case Qt::Key_Shift:
    case Qt::Key_Alt:
    case Qt::Key_Meta:
        return true;
    default:
        return false;
    }
}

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
    default:
        return 0;
    }
}

bool snapCoveSendKeyChord(const QKeySequence& sequence, QString* error)
{
    if (sequence.isEmpty())
    {
        if (error)
        {
            *error = QStringLiteral("粘贴快捷键为空");
        }
        return false;
    }
    const QKeyCombination combination = sequence[0];
    const Qt::KeyboardModifiers modifiers =
        combination.keyboardModifiers() &
        (Qt::ShiftModifier | Qt::ControlModifier | Qt::AltModifier | Qt::MetaModifier);
    const int key = combination.key();
    if (snapCoveIsModifierKey(key))
    {
        if (error)
        {
            *error = QStringLiteral("粘贴快捷键必须包含非修饰键");
        }
        return false;
    }
    const UINT virtualKey = snapCoveVirtualKeyFromQtKey(key);
    if (virtualKey == 0)
    {
        if (error)
        {
            *error = QStringLiteral("无法映射粘贴快捷键");
        }
        return false;
    }

    std::vector<INPUT> inputs;
    const auto appendKey = [&inputs](UINT vk, bool up)
    {
        INPUT input{};
        input.type = INPUT_KEYBOARD;
        input.ki.wVk = static_cast<WORD>(vk);
        input.ki.dwFlags = up ? KEYEVENTF_KEYUP : 0;
        inputs.push_back(input);
    };

    if (modifiers.testFlag(Qt::ControlModifier))
    {
        appendKey(VK_CONTROL, false);
    }
    if (modifiers.testFlag(Qt::AltModifier))
    {
        appendKey(VK_MENU, false);
    }
    if (modifiers.testFlag(Qt::ShiftModifier))
    {
        appendKey(VK_SHIFT, false);
    }
    if (modifiers.testFlag(Qt::MetaModifier))
    {
        appendKey(VK_LWIN, false);
    }
    appendKey(virtualKey, false);
    appendKey(virtualKey, true);
    if (modifiers.testFlag(Qt::MetaModifier))
    {
        appendKey(VK_LWIN, true);
    }
    if (modifiers.testFlag(Qt::ShiftModifier))
    {
        appendKey(VK_SHIFT, true);
    }
    if (modifiers.testFlag(Qt::AltModifier))
    {
        appendKey(VK_MENU, true);
    }
    if (modifiers.testFlag(Qt::ControlModifier))
    {
        appendKey(VK_CONTROL, true);
    }

    const UINT sent = ::SendInput(static_cast<UINT>(inputs.size()), inputs.data(), sizeof(INPUT));
    if (sent != inputs.size())
    {
        if (error)
        {
            *error = QStringLiteral("模拟按键失败");
        }
        return false;
    }
    return true;
}

QString snapCoveWildcardToRegularExpression(const QString& pattern)
{
    QString escaped;
    escaped.reserve(pattern.size() * 2);
    for (const QChar character : pattern)
    {
        if (character == QLatin1Char('*'))
        {
            escaped += QStringLiteral(".*");
        }
        else if (character == QLatin1Char('?'))
        {
            escaped += QLatin1Char('.');
        }
        else
        {
            escaped += QRegularExpression::escape(QString(character));
        }
    }
    return QStringLiteral("^%1$").arg(escaped);
}

bool snapCovePatternMatches(const QString& pattern, const QString& value)
{
    const QString trimmed = pattern.trimmed();
    if (trimmed.isEmpty())
    {
        return false;
    }
    if (trimmed == QStringLiteral("*"))
    {
        return true;
    }
    const QRegularExpression expression(snapCoveWildcardToRegularExpression(trimmed),
                                        QRegularExpression::CaseInsensitiveOption);
    return expression.match(value).hasMatch();
}

QString snapCoveProcessNameFromWindow(HWND window)
{
    if (!window || !::IsWindow(window))
    {
        return {};
    }
    DWORD pid = 0;
    ::GetWindowThreadProcessId(window, &pid);
    if (pid == 0)
    {
        return {};
    }
    HANDLE process = ::OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    if (!process)
    {
        return {};
    }
    wchar_t path[32768]{};
    DWORD length = static_cast<DWORD>(std::size(path));
    QString name;
    if (::QueryFullProcessImageNameW(process, 0, path, &length))
    {
        name = QFileInfo(QString::fromWCharArray(path, static_cast<int>(length))).fileName();
    }
    ::CloseHandle(process);
    return name;
}

bool snapCoveTokenElevated(HANDLE process)
{
    if (!process)
    {
        return false;
    }
    HANDLE token = nullptr;
    if (!::OpenProcessToken(process, TOKEN_QUERY, &token))
    {
        return false;
    }
    TOKEN_ELEVATION elevation{};
    DWORD returned = 0;
    const bool elevated =
        ::GetTokenInformation(token, TokenElevation, &elevation, sizeof(elevation), &returned) &&
        elevation.TokenIsElevated != 0;
    ::CloseHandle(token);
    return elevated;
}

bool snapCoveSendLeftClick(QString* error)
{
    INPUT inputs[2]{};
    inputs[0].type = INPUT_MOUSE;
    inputs[0].mi.dwFlags = MOUSEEVENTF_LEFTDOWN;
    inputs[1].type = INPUT_MOUSE;
    inputs[1].mi.dwFlags = MOUSEEVENTF_LEFTUP;
    const UINT sent = ::SendInput(2, inputs, sizeof(INPUT));
    if (sent != 2)
    {
        if (error)
        {
            *error = QStringLiteral("模拟鼠标点击失败");
        }
        return false;
    }
    ::Sleep(30);
    return true;
}

}

#endif

SnapCoveClipboardPaste::SnapCoveClipboardPaste(QObject* parent) : QObject(parent) {}

SnapCoveClipboardPaste::~SnapCoveClipboardPaste() = default;

void SnapCoveClipboardPaste::setPasteShortcut(const QKeySequence& shortcut)
{
    snapCovePasteShortcut_ = shortcut.isEmpty() ? QKeySequence(QStringLiteral("Ctrl+V")) : shortcut;
}

QKeySequence SnapCoveClipboardPaste::pasteShortcut() const
{
    return snapCovePasteShortcut_;
}

void SnapCoveClipboardPaste::setPasteDelayMs(int milliseconds)
{
    snapCovePasteDelayMs_ = std::clamp(milliseconds, 0, 5000);
}

void SnapCoveClipboardPaste::setRestoreForegroundTimeout(bool restore)
{
    snapCoveRestoreForegroundTimeout_ = restore;
}

void SnapCoveClipboardPaste::setPasteAnchor(SnapCoveClipboardPasteAnchor anchor)
{
    snapCovePasteAnchor_ = anchor;
}

SnapCoveClipboardPasteAnchor SnapCoveClipboardPaste::pasteAnchor() const
{
    return snapCovePasteAnchor_;
}

void SnapCoveClipboardPaste::setCopyShortcut(const QKeySequence& shortcut)
{
    snapCoveCopyShortcut_ = shortcut.isEmpty() ? QKeySequence(QStringLiteral("Ctrl+C")) : shortcut;
}

void SnapCoveClipboardPaste::setCutShortcut(const QKeySequence& shortcut)
{
    snapCoveCutShortcut_ = shortcut.isEmpty() ? QKeySequence(QStringLiteral("Ctrl+X")) : shortcut;
}

void SnapCoveClipboardPaste::setApplicationPasteShortcuts(
    const QHash<QString, QKeySequence>& shortcuts)
{
    snapCoveApplicationPasteShortcuts_ = shortcuts;
}

bool SnapCoveClipboardPaste::writeToClipboard(const QVector<SnapCoveClipboardFormat>& formats,
                                              bool plainTextOnly, QString* error) const
{
    if (error)
    {
        error->clear();
    }
    if (formats.isEmpty())
    {
        if (error)
        {
            *error = QStringLiteral("没有可写入剪贴板的内容");
        }
        return false;
    }
    return snapCoveWriteNative(formats, plainTextOnly, error);
}

bool SnapCoveClipboardPaste::snapCoveWriteNative(const QVector<SnapCoveClipboardFormat>& formats,
                                                 bool plainTextOnly, QString* error) const
{
#if defined(Q_OS_LINUX) || defined(Q_OS_MACOS)
    QClipboard* clipboard = QGuiApplication::instance() ? QGuiApplication::clipboard() : nullptr;
    if (!clipboard)
    {
        if (error)
        {
            *error = QStringLiteral("剪贴板不可用");
        }
        return false;
    }
    QVector<SnapCoveClipboardFormat> payload;
    for (const SnapCoveClipboardFormat& format : formats)
    {
        if (!plainTextOnly || snapCoveIsTextFormat(format.name))
        {
            payload.append(format);
        }
    }
    if (payload.isEmpty())
    {
        if (error)
        {
            *error = QStringLiteral("剪贴板内容没有可用的文本");
        }
        return false;
    }

    auto* mime = new QMimeData;
    for (const SnapCoveClipboardFormat& format : payload)
    {
        if (snapCoveIsTextFormat(format.name))
        {
            if (!mime->hasText())
            {
                mime->setText(snapCoveDecodeText(format.name, format.data));
            }
            else
            {
                mime->setData(format.name, format.data);
            }
        }
        else if (format.name.compare(QStringLiteral("text/html"), Qt::CaseInsensitive) == 0 ||
                 format.name.compare(QStringLiteral("CF_HTML"), Qt::CaseInsensitive) == 0 ||
                 format.name.compare(QStringLiteral("HTML Format"), Qt::CaseInsensitive) == 0)
        {
            if (!mime->hasHtml())
            {
                mime->setHtml(QString::fromUtf8(format.data));
            }
            else
            {
                mime->setData(format.name, format.data);
            }
        }
        else if (format.name.compare(QStringLiteral("image/png"), Qt::CaseInsensitive) == 0 ||
                 format.name.compare(QStringLiteral("image/bmp"), Qt::CaseInsensitive) == 0)
        {
            QImage image;
            if (!mime->hasImage() && image.loadFromData(format.data) && !image.isNull())
            {
                mime->setImageData(image);
            }
            else
            {
                mime->setData(format.name, format.data);
            }
        }
        else
        {
            mime->setData(format.name, format.data);
        }
    }
    if (mime->formats().isEmpty())
    {
        delete mime;
        if (error)
        {
            *error = QStringLiteral("所有剪贴板格式写入失败");
        }
        return false;
    }
    g_snapCoveIgnoreUntilMs.store(snapCoveNowMs() + 1000, std::memory_order_release);
    QMimeData* selectionMime =
        clipboard->supportsSelection() ? snapCoveCloneMimeData(*mime) : nullptr;
    clipboard->setMimeData(mime, QClipboard::Clipboard);

    if (selectionMime)
    {
        clipboard->setMimeData(selectionMime, QClipboard::Selection);
    }
    return true;
#elif !defined(Q_OS_WIN)
    Q_UNUSED(plainTextOnly)
    if (error)
    {
        *error = QStringLiteral("当前平台不支持剪贴板写入");
    }
    return false;
#else
    const QVector<SnapCoveClipboardFormat> payload =
        plainTextOnly ? snapCovePlainTextFormats(formats) : formats;
    if (payload.isEmpty())
    {
        if (error)
        {
            *error = QStringLiteral("剪贴板内容没有可用的文本");
        }
        return false;
    }
    if (!snapCoveOpenClipboardWithRetry(nullptr))
    {
        if (error)
        {
            *error = QStringLiteral("剪贴板被其他程序占用，无法写入");
        }
        return false;
    }
    if (!::EmptyClipboard())
    {
        ::CloseClipboard();
        if (error)
        {
            *error = QStringLiteral("无法清空系统剪贴板");
        }
        return false;
    }
    snapCoveSetIgnoreMarker();

    int written = 0;
    for (const SnapCoveClipboardFormat& format : payload)
    {
        const UINT id = snapCoveClipboardFormatId(format.name);
        if (id == 0)
        {
            continue;
        }
        QByteArray data = format.data;
        if (format.name.compare(QStringLiteral("CF_UNICODETEXT"), Qt::CaseInsensitive) == 0)
        {
            if (!data.endsWith(QByteArray(2, '\0')))
            {
                data.append(QByteArray(2, '\0'));
            }
        }
        else if (format.name.compare(QStringLiteral("CF_TEXT"), Qt::CaseInsensitive) == 0 ||
                 format.name.compare(QStringLiteral("CF_OEMTEXT"), Qt::CaseInsensitive) == 0)
        {
            if (!data.endsWith('\0'))
            {
                data.append('\0');
            }
        }
        if (snapCoveSetClipboardBytes(id, data))
        {
            ++written;
        }
    }
    ::CloseClipboard();
    if (written == 0)
    {
        if (error)
        {
            *error = QStringLiteral("所有剪贴板格式写入失败");
        }
        return false;
    }
    return true;
#endif
}

bool SnapCoveClipboardPaste::rememberForegroundWindow()
{
#if defined(Q_OS_LINUX)
    if (snapCoveIsWaylandSession())
    {
        SNAPCOVE_LOG_DEBUG(logcategory::Platform,
                           QStringLiteral("记录粘贴目标跳过: Wayland 会话不支持读取活动窗口"));
        return false;
    }
    const quintptr window = x11::activeWindow();
    if (!window)
    {
        SNAPCOVE_LOG_DEBUG(logcategory::Platform,
                           QStringLiteral("记录粘贴目标失败: 当前无活动窗口"));
        return false;
    }
    const quint32 pid = x11::windowProcessId(window);
    if (pid != 0 && pid == static_cast<quint32>(QCoreApplication::applicationPid()))
    {
        SNAPCOVE_LOG_DEBUG(logcategory::Platform,
                           QStringLiteral("记录粘贴目标跳过自身窗口: %1").arg(window));
        return false;
    }
    snapCoveTargetWindow_ = window;
    SNAPCOVE_LOG_DEBUG(logcategory::Platform,
                       QStringLiteral("记录粘贴目标窗口: %1 pid=%2").arg(window).arg(pid));
    return true;
#elif defined(Q_OS_MACOS)
    const quintptr window = mac::activeWindow();
    if (!window)
    {
        SNAPCOVE_LOG_DEBUG(logcategory::Platform,
                           QStringLiteral("记录粘贴目标失败: 当前无活动窗口"));
        return false;
    }
    const quint32 pid = mac::processId(window);
    if (pid != 0 && pid == static_cast<quint32>(QCoreApplication::applicationPid()))
    {
        SNAPCOVE_LOG_DEBUG(logcategory::Platform,
                           QStringLiteral("记录粘贴目标跳过自身窗口: %1").arg(window));
        return false;
    }
    snapCoveTargetWindow_ = window;
    SNAPCOVE_LOG_DEBUG(logcategory::Platform,
                       QStringLiteral("记录粘贴目标窗口: %1 pid=%2").arg(window).arg(pid));
    return true;
#elif !defined(Q_OS_WIN)
    return false;
#else
    HWND window = ::GetForegroundWindow();
    if (!window)
    {
        return false;
    }
    DWORD pid = 0;
    ::GetWindowThreadProcessId(window, &pid);
    if (pid == ::GetCurrentProcessId())
    {
        return false;
    }
    snapCoveTargetWindow_ = reinterpret_cast<quintptr>(window);
    return true;
#endif
}

quintptr SnapCoveClipboardPaste::targetWindow() const
{
    return snapCoveTargetWindow_;
}

void SnapCoveClipboardPaste::setTargetWindow(quintptr window)
{
    snapCoveTargetWindow_ = window;
}

bool SnapCoveClipboardPaste::activateTarget(QString* error) const
{
#if defined(Q_OS_LINUX)
    if (error)
    {
        error->clear();
    }
    if (snapCoveIsWaylandSession())
    {
        if (error)
        {
            *error = QStringLiteral("Wayland 会话不支持自动激活其他应用窗口");
        }
        return false;
    }
    if (!snapCoveTargetWindow_)
    {
        SNAPCOVE_LOG_DEBUG(logcategory::Platform, QStringLiteral("激活粘贴目标失败: 目标窗口为 0"));
        if (error)
        {
            *error = QStringLiteral("没有可激活的目标窗口");
        }
        return false;
    }
    SNAPCOVE_LOG_DEBUG(logcategory::Platform,
                       QStringLiteral("激活粘贴目标窗口: %1").arg(snapCoveTargetWindow_));
    if (!x11::activateWindow(snapCoveTargetWindow_))
    {
        SNAPCOVE_LOG_DEBUG(logcategory::Platform,
                           QStringLiteral("激活粘贴目标失败: %1").arg(snapCoveTargetWindow_));
        if (error)
        {
            *error = QStringLiteral("无法激活目标窗口");
        }
        return false;
    }
    return true;
#elif defined(Q_OS_MACOS)
    if (error)
    {
        error->clear();
    }
    if (!snapCoveTargetWindow_)
    {
        SNAPCOVE_LOG_DEBUG(logcategory::Platform, QStringLiteral("激活粘贴目标失败: 目标窗口为 0"));
        if (error)
        {
            *error = QStringLiteral("没有可激活的目标窗口");
        }
        return false;
    }
    SNAPCOVE_LOG_DEBUG(logcategory::Platform,
                       QStringLiteral("激活粘贴目标窗口: %1").arg(snapCoveTargetWindow_));
    if (!mac::activateWindow(snapCoveTargetWindow_))
    {
        SNAPCOVE_LOG_DEBUG(logcategory::Platform,
                           QStringLiteral("激活粘贴目标失败: %1").arg(snapCoveTargetWindow_));
        if (error)
        {
            *error = QStringLiteral("无法激活目标窗口");
        }
        return false;
    }
    return true;
#elif !defined(Q_OS_WIN)
    Q_UNUSED(error)
    return false;
#else
    if (error)
    {
        error->clear();
    }
    HWND target = reinterpret_cast<HWND>(snapCoveTargetWindow_);
    if (!target || !::IsWindow(target))
    {
        if (error)
        {
            *error = QStringLiteral("没有可激活的目标窗口");
        }
        return false;
    }
    if (::IsIconic(target))
    {
        ::ShowWindow(target, SW_RESTORE);
    }

    const HWND foreground = ::GetForegroundWindow();
    const DWORD foregroundThread = foreground ? ::GetWindowThreadProcessId(foreground, nullptr) : 0;
    const DWORD targetThread = ::GetWindowThreadProcessId(target, nullptr);
    const DWORD currentThread = ::GetCurrentThreadId();

    bool attachedForeground = false;
    bool attachedTarget = false;
    if (foregroundThread && foregroundThread != currentThread)
    {
        attachedForeground = ::AttachThreadInput(foregroundThread, currentThread, TRUE) != FALSE;
    }
    if (targetThread && targetThread != currentThread && targetThread != foregroundThread)
    {
        attachedTarget = ::AttachThreadInput(targetThread, currentThread, TRUE) != FALSE;
    }

    UINT oldTimeout = 0;
    const bool timeoutRead =
        ::SystemParametersInfoW(SPI_GETFOREGROUNDLOCKTIMEOUT, 0, &oldTimeout, 0) != FALSE;
    ::SystemParametersInfoW(SPI_SETFOREGROUNDLOCKTIMEOUT, 0, reinterpret_cast<PVOID>(0), 0);

    bool activated = false;
    for (int attempt = 0; attempt < 3 && !activated; ++attempt)
    {
        ::BringWindowToTop(target);
        activated = ::SetForegroundWindow(target) != FALSE;
        if (!activated)
        {
            ::Sleep(20);
        }
    }
    if (::GetForegroundWindow() == target)
    {
        activated = true;
    }

    if (targetThread)
    {
        GUITHREADINFO info{};
        info.cbSize = sizeof(info);
        if (::GetGUIThreadInfo(targetThread, &info) && info.hwndFocus)
        {
            ::SetFocus(info.hwndFocus);
        }
    }

    if (attachedTarget)
    {
        ::AttachThreadInput(targetThread, currentThread, FALSE);
    }
    if (attachedForeground)
    {
        ::AttachThreadInput(foregroundThread, currentThread, FALSE);
    }
    if (snapCoveRestoreForegroundTimeout_ && timeoutRead)
    {
        ::SystemParametersInfoW(SPI_SETFOREGROUNDLOCKTIMEOUT, 0,
                                reinterpret_cast<PVOID>(static_cast<UINT_PTR>(oldTimeout)), 0);
    }
    ::Sleep(30);
    if (!activated && error)
    {
        *error = QStringLiteral("无法激活目标窗口");
    }
    return activated;
#endif
}

bool SnapCoveClipboardPaste::sendPaste(QString* error) const
{
#if defined(Q_OS_LINUX)
    if (error)
    {
        error->clear();
    }
    if (snapCoveIsWaylandSession())
    {
        if (error)
        {
            *error = QStringLiteral("Wayland 会话不支持向其他应用自动注入键盘事件");
        }
        return false;
    }
    if (snapCovePasteDelayMs_ > 0)
    {
        QThread::msleep(static_cast<unsigned long>(snapCovePasteDelayMs_));
    }
    QKeySequence sequence = snapCovePasteShortcut_;
    const QString processName = targetProcessName();
    if (!processName.isEmpty() && !snapCoveApplicationPasteShortcuts_.isEmpty())
    {
        bool applied = false;
        for (auto it = snapCoveApplicationPasteShortcuts_.cbegin();
             it != snapCoveApplicationPasteShortcuts_.cend(); ++it)
        {
            if (!it.value().isEmpty() && it.key().compare(processName, Qt::CaseInsensitive) == 0)
            {
                sequence = it.value();
                applied = true;
                break;
            }
        }
        if (!applied)
        {
            QStringList patterns = snapCoveApplicationPasteShortcuts_.keys();
            std::sort(patterns.begin(), patterns.end(),
                      [](const QString& left, const QString& right)
                      { return left.compare(right, Qt::CaseInsensitive) < 0; });
            for (const QString& pattern : patterns)
            {
                const QKeySequence candidate = snapCoveApplicationPasteShortcuts_.value(pattern);
                if (!candidate.isEmpty() && snapCovePatternMatches(pattern, processName))
                {
                    sequence = candidate;
                    break;
                }
            }
        }
    }
    return x11::sendKeySequence(sequence, error);
#elif defined(Q_OS_MACOS)
    if (error)
    {
        error->clear();
    }
    if (snapCovePasteDelayMs_ > 0)
    {
        QThread::msleep(static_cast<unsigned long>(snapCovePasteDelayMs_));
    }
    QKeySequence sequence = snapCovePasteShortcut_;
    const QString processName = targetProcessName();
    if (!processName.isEmpty() && !snapCoveApplicationPasteShortcuts_.isEmpty())
    {
        bool applied = false;
        for (auto it = snapCoveApplicationPasteShortcuts_.cbegin();
             it != snapCoveApplicationPasteShortcuts_.cend(); ++it)
        {
            if (!it.value().isEmpty() && it.key().compare(processName, Qt::CaseInsensitive) == 0)
            {
                sequence = it.value();
                applied = true;
                break;
            }
        }
        if (!applied)
        {
            QStringList patterns = snapCoveApplicationPasteShortcuts_.keys();
            std::sort(patterns.begin(), patterns.end(),
                      [](const QString& left, const QString& right)
                      { return left.compare(right, Qt::CaseInsensitive) < 0; });
            for (const QString& pattern : patterns)
            {
                const QKeySequence candidate = snapCoveApplicationPasteShortcuts_.value(pattern);
                if (!candidate.isEmpty() && snapCovePatternMatches(pattern, processName))
                {
                    sequence = candidate;
                    break;
                }
            }
        }
    }
    return mac::sendKeySequence(sequence, error);
#elif !defined(Q_OS_WIN)
    Q_UNUSED(error)
    return false;
#else
    if (error)
    {
        error->clear();
    }
    if (snapCovePasteDelayMs_ > 0)
    {
        ::Sleep(static_cast<DWORD>(snapCovePasteDelayMs_));
    }
    QKeySequence sequence = snapCovePasteShortcut_;
    const QString processName = targetProcessName();
    if (!processName.isEmpty() && !snapCoveApplicationPasteShortcuts_.isEmpty())
    {
        bool applied = false;
        for (auto it = snapCoveApplicationPasteShortcuts_.cbegin();
             it != snapCoveApplicationPasteShortcuts_.cend(); ++it)
        {
            if (!it.value().isEmpty() && it.key().compare(processName, Qt::CaseInsensitive) == 0)
            {
                sequence = it.value();
                applied = true;
                break;
            }
        }
        if (!applied)
        {
            QStringList patterns = snapCoveApplicationPasteShortcuts_.keys();
            std::sort(patterns.begin(), patterns.end(),
                      [](const QString& left, const QString& right)
                      { return left.compare(right, Qt::CaseInsensitive) < 0; });
            for (const QString& pattern : patterns)
            {
                const QKeySequence candidate = snapCoveApplicationPasteShortcuts_.value(pattern);
                if (!candidate.isEmpty() && snapCovePatternMatches(pattern, processName))
                {
                    sequence = candidate;
                    break;
                }
            }
        }
    }
    return snapCoveSendKeyChord(sequence, error);
#endif
}

bool SnapCoveClipboardPaste::sendCopy(QString* error) const
{
#if defined(Q_OS_LINUX)
    if (error)
    {
        error->clear();
    }
    if (snapCoveIsWaylandSession())
    {
        if (error)
        {
            *error = QStringLiteral("Wayland 会话不支持向其他应用自动注入键盘事件");
        }
        return false;
    }
    return x11::sendKeySequence(snapCoveCopyShortcut_, error);
#elif defined(Q_OS_MACOS)
    if (error)
    {
        error->clear();
    }
    return mac::sendKeySequence(snapCoveCopyShortcut_, error);
#elif !defined(Q_OS_WIN)
    Q_UNUSED(error)
    return false;
#else
    if (error)
    {
        error->clear();
    }
    return snapCoveSendKeyChord(snapCoveCopyShortcut_, error);
#endif
}

bool SnapCoveClipboardPaste::sendCut(QString* error) const
{
#if defined(Q_OS_LINUX)
    if (error)
    {
        error->clear();
    }
    if (snapCoveIsWaylandSession())
    {
        if (error)
        {
            *error = QStringLiteral("Wayland 会话不支持向其他应用自动注入键盘事件");
        }
        return false;
    }
    return x11::sendKeySequence(snapCoveCutShortcut_, error);
#elif defined(Q_OS_MACOS)
    if (error)
    {
        error->clear();
    }
    return mac::sendKeySequence(snapCoveCutShortcut_, error);
#elif !defined(Q_OS_WIN)
    Q_UNUSED(error)
    return false;
#else
    if (error)
    {
        error->clear();
    }
    return snapCoveSendKeyChord(snapCoveCutShortcut_, error);
#endif
}

bool SnapCoveClipboardPaste::pasteToRememberedTarget(bool shouldSendPaste, QString* error) const
{
    if (error)
    {
        error->clear();
    }
    if (shouldSendPaste && isTargetElevated() && !isCurrentProcessElevated())
    {
        activateTarget(nullptr);
        if (error)
        {
            *error =
                QStringLiteral("目标程序以管理员权限运行，SnapCove 无法自动粘贴。内容已在剪贴板中，"
                               "请手动按 Ctrl+V 完成粘贴。");
        }
        return false;
    }
    if (!activateTarget(error))
    {
        return false;
    }
    if (!shouldSendPaste)
    {
        return true;
    }
    if (snapCovePasteAnchor_ == SnapCoveClipboardPasteAnchor::Cursor)
    {
#if defined(Q_OS_LINUX)
        if (!x11::sendLeftClick(error))
#elif defined(Q_OS_MACOS)

        if (!mac::sendLeftClick(mac::cursorPosition(), error))
#else
        if (!snapCoveSendLeftClick(error))
#endif
        {
            return false;
        }
    }
    return this->sendPaste(error);
}

QString SnapCoveClipboardPaste::targetProcessName() const
{
#if defined(Q_OS_LINUX)
    if (snapCoveIsWaylandSession())
    {
        return {};
    }
    quintptr target = snapCoveTargetWindow_;
    if (!target)
    {
        target = x11::activeWindow();
    }
    if (!target)
    {
        return {};
    }
    const quint32 pid = x11::windowProcessId(target);
    if (pid == 0)
    {
        return {};
    }
    return x11::processName(pid);
#elif defined(Q_OS_MACOS)
    quintptr target = snapCoveTargetWindow_;
    if (!target)
    {
        target = mac::activeWindow();
    }
    if (!target)
    {
        return {};
    }
    return mac::processName(target);
#elif !defined(Q_OS_WIN)
    return {};
#else
    HWND target = reinterpret_cast<HWND>(snapCoveTargetWindow_);
    if (!target || !::IsWindow(target))
    {
        target = ::GetForegroundWindow();
    }
    return snapCoveProcessNameFromWindow(target);
#endif
}

bool SnapCoveClipboardPaste::isTargetElevated() const
{
#if !defined(Q_OS_WIN)
    return false;
#else
    HWND target = reinterpret_cast<HWND>(snapCoveTargetWindow_);
    if (!target || !::IsWindow(target))
    {
        return false;
    }
    DWORD pid = 0;
    ::GetWindowThreadProcessId(target, &pid);
    if (pid == 0)
    {
        return false;
    }
    HANDLE process = ::OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    if (!process)
    {
        return false;
    }
    const bool elevated = snapCoveTokenElevated(process);
    ::CloseHandle(process);
    return elevated;
#endif
}

bool SnapCoveClipboardPaste::isCurrentProcessElevated() const
{
#if !defined(Q_OS_WIN)
    return false;
#else
    return snapCoveTokenElevated(::GetCurrentProcess());
#endif
}

bool SnapCoveClipboardPaste::clipboardHasSnapCoveIgnoreMarker()
{
#if defined(Q_OS_LINUX) || defined(Q_OS_MACOS)
    return g_snapCoveIgnoreUntilMs.load(std::memory_order_acquire) > snapCoveNowMs();
#elif !defined(Q_OS_WIN)
    return false;
#else
    if (!snapCoveOpenClipboardWithRetry(nullptr))
    {
        return false;
    }
    bool present = false;
    const UINT format = snapCoveIgnoreClipboardFormat();
    if (format && ::IsClipboardFormatAvailable(format))
    {
        HANDLE handle = ::GetClipboardData(format);
        if (!handle)
        {
            present = true;
        }
        else
        {
            const SIZE_T size = ::GlobalSize(handle);
            if (size < sizeof(DWORD))
            {
                present = true;
            }
            else
            {
                const void* data = ::GlobalLock(handle);
                if (!data)
                {
                    present = true;
                }
                else
                {
                    DWORD value = 0;
                    CopyMemory(&value, data, sizeof(value));
                    ::GlobalUnlock(handle);
                    present = value != 0;
                }
            }
        }
    }
    ::CloseClipboard();
    return present;
#endif
}

void SnapCoveClipboardPaste::clearSnapCoveIgnoreMarker()
{
#if defined(Q_OS_LINUX) || defined(Q_OS_MACOS)
    g_snapCoveIgnoreUntilMs.store(0, std::memory_order_release);
#elif defined(Q_OS_WIN)
    if (!snapCoveOpenClipboardWithRetry(nullptr))
    {
        return;
    }
    const UINT format = snapCoveIgnoreClipboardFormat();
    if (format && ::IsClipboardFormatAvailable(format))
    {
        HGLOBAL memory = ::GlobalAlloc(GMEM_MOVEABLE, sizeof(DWORD));
        if (memory)
        {
            void* data = ::GlobalLock(memory);
            if (data)
            {
                const DWORD value = 0;
                CopyMemory(data, &value, sizeof(value));
                ::GlobalUnlock(memory);
                if (!::SetClipboardData(format, memory))
                {
                    ::GlobalFree(memory);
                }
            }
            else
            {
                ::GlobalFree(memory);
            }
        }
    }
    ::CloseClipboard();
#endif
}

}
