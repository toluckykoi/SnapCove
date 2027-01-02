// @Author      ：幸运锦鲤
// @Time        : 2026-11-30
// @version     : C++
// @Update time : 2026-12-23
// @Description : 剪贴板内容捕获实现

#include <snapcove/SnapCoveClipboardCapture.h>

#include <QDateTime>
#include <QDir>
#include <QFileInfo>
#include <QRegularExpression>
#include <QThread>
#include <QTimer>

#include <algorithm>
#include <atomic>
#include <iterator>
#include <mutex>
#include <string>

#if defined(Q_OS_WIN)
#include <windows.h>
#elif defined(Q_OS_LINUX) || defined(Q_OS_MACOS)
#include <snapcove/SnapCoveClipboardPaste.h>

#include <QBuffer>
#include <QClipboard>
#include <QCoreApplication>
#include <QGuiApplication>
#include <QImage>
#include <QMimeData>
#include <QUrl>
#endif

#if defined(Q_OS_LINUX)
#include <snapcove/SnapCoveLinuxSession.h>
#include <snapcove/SnapCoveX11Support.h>
#elif defined(Q_OS_MACOS)
#include <snapcove/SnapCoveMacSupport.h>
#endif

namespace snapcove
{

namespace
{

bool snapCoveIsMetaClipboardFormat(const QString& name)
{
    static const QStringList names = {
        QStringLiteral("TARGETS"),  QStringLiteral("TIMESTAMP"),
        QStringLiteral("MULTIPLE"), QStringLiteral("SAVE_TARGETS"),
        QStringLiteral("DELETE"),   QStringLiteral("INCR"),
        QStringLiteral("OWNER"),    QStringLiteral("LOST_SELECTION"),
    };
    return names.contains(name, Qt::CaseInsensitive);
}

#if defined(Q_OS_WIN)

constexpr wchar_t snapCoveCaptureWindowClass[] = L"SnapCoveClipboardCaptureWindow";
constexpr UINT_PTR snapCoveHeartbeatTimerId = 0x51C0;
constexpr UINT snapCoveHeartbeatIntervalMs = 5u * 60u * 1000u;

struct SnapCoveDropFiles
{
    DWORD pFiles = 0;
    POINT pt{};
    BOOL fNC = FALSE;
    BOOL fWide = FALSE;
};

UINT snapCoveIgnoreClipboardFormat()
{
    static const UINT format = ::RegisterClipboardFormatW(L"SnapCoveIgnoreClipboard");
    return format;
}

UINT snapCovePingClipboardFormat()
{
    static const UINT format = ::RegisterClipboardFormatW(L"SnapCoveClipboardPing");
    return format;
}

UINT snapCoveCloudExcludeFormat()
{
    static const UINT format = ::RegisterClipboardFormatW(L"CanIncludeInClipboardHistory");
    return format;
}

bool snapCoveClipboardIgnoreMarkerPresent()
{
    const UINT format = snapCoveIgnoreClipboardFormat();
    if (format == 0 || !::IsClipboardFormatAvailable(format))
    {
        return false;
    }
    HANDLE handle = ::GetClipboardData(format);
    if (!handle)
    {
        return true;
    }
    const SIZE_T size = ::GlobalSize(handle);
    if (size == 0)
    {
        return true;
    }
    if (size < sizeof(DWORD))
    {
        return true;
    }
    const void* data = ::GlobalLock(handle);
    if (!data)
    {
        return true;
    }
    DWORD value = 0;
    CopyMemory(&value, data, sizeof(value));
    ::GlobalUnlock(handle);
    return value != 0;
}

QString snapCoveProcessNameForPid(DWORD pid)
{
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

QString snapCoveWindowText(HWND window)
{
    if (!window)
    {
        return {};
    }
    const int length = ::GetWindowTextLengthW(window);
    if (length <= 0)
    {
        return {};
    }
    std::wstring buffer(static_cast<size_t>(length) + 1, L'\0');
    const int copied = ::GetWindowTextW(window, buffer.data(), static_cast<int>(buffer.size()));
    if (copied <= 0)
    {
        return {};
    }
    return QString::fromWCharArray(buffer.data(), copied);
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

bool snapCoveMatchesAnyPattern(const QString& value, const QStringList& patterns)
{
    for (const QString& pattern : patterns)
    {
        const QString trimmed = pattern.trimmed();
        if (trimmed.isEmpty())
        {
            continue;
        }
        if (trimmed == QStringLiteral("*"))
        {
            return true;
        }
        const QRegularExpression expression(snapCoveWildcardToRegularExpression(trimmed),
                                            QRegularExpression::CaseInsensitiveOption);
        if (expression.match(value).hasMatch())
        {
            return true;
        }
    }
    return false;
}

QString snapCoveStandardFormatName(UINT format)
{
    switch (format)
    {
    case CF_TEXT:
        return QStringLiteral("CF_TEXT");
    case CF_BITMAP:
        return QStringLiteral("CF_BITMAP");
    case CF_METAFILEPICT:
        return QStringLiteral("CF_METAFILEPICT");
    case CF_SYLK:
        return QStringLiteral("CF_SYLK");
    case CF_DIF:
        return QStringLiteral("CF_DIF");
    case CF_TIFF:
        return QStringLiteral("CF_TIFF");
    case CF_OEMTEXT:
        return QStringLiteral("CF_OEMTEXT");
    case CF_DIB:
        return QStringLiteral("CF_DIB");
    case CF_PALETTE:
        return QStringLiteral("CF_PALETTE");
    case CF_PENDATA:
        return QStringLiteral("CF_PENDATA");
    case CF_RIFF:
        return QStringLiteral("CF_RIFF");
    case CF_WAVE:
        return QStringLiteral("CF_WAVE");
    case CF_UNICODETEXT:
        return QStringLiteral("CF_UNICODETEXT");
    case CF_ENHMETAFILE:
        return QStringLiteral("CF_ENHMETAFILE");
    case CF_HDROP:
        return QStringLiteral("CF_HDROP");
    case CF_LOCALE:
        return QStringLiteral("CF_LOCALE");
    case CF_DIBV5:
        return QStringLiteral("CF_DIBV5");
    case CF_OWNERDISPLAY:
        return QStringLiteral("CF_OWNERDISPLAY");
    case CF_DSPTEXT:
        return QStringLiteral("CF_DSPTEXT");
    case CF_DSPBITMAP:
        return QStringLiteral("CF_DSPBITMAP");
    case CF_DSPMETAFILEPICT:
        return QStringLiteral("CF_DSPMETAFILEPICT");
    case CF_DSPENHMETAFILE:
        return QStringLiteral("CF_DSPENHMETAFILE");
    default:
        break;
    }
    return {};
}

QString snapCoveClipboardFormatName(UINT format)
{
    if (format == 0)
    {
        return {};
    }
    wchar_t name[512]{};
    const int length = ::GetClipboardFormatNameW(format, name, static_cast<int>(std::size(name)));
    if (length > 0)
    {
        return QString::fromWCharArray(name, length);
    }
    return snapCoveStandardFormatName(format);
}

bool snapCoveIsHandleOnlyFormat(UINT format)
{
    switch (format)
    {
    case CF_BITMAP:
    case CF_METAFILEPICT:
    case CF_PALETTE:
    case CF_ENHMETAFILE:
    case CF_OWNERDISPLAY:
    case CF_DSPBITMAP:
    case CF_DSPMETAFILEPICT:
    case CF_DSPENHMETAFILE:
        return true;
    default:
        return false;
    }
}

bool snapCoveIsTextFormat(UINT format)
{
    return format == CF_TEXT || format == CF_OEMTEXT || format == CF_UNICODETEXT;
}

bool snapCoveIsImageFormat(UINT format)
{
    return format == CF_DIB || format == CF_DIBV5;
}

bool snapCoveAllFormatsWanted(const QString& name)
{
    static const QStringList wanted{
        QStringLiteral("CF_UNICODETEXT"),
        QStringLiteral("CF_TEXT"),
        QStringLiteral("HTML Format"),
        QStringLiteral("Rich Text Format"),
        QStringLiteral("Rich Text Format Without Objects"),
        QStringLiteral("CF_DIB"),
        QStringLiteral("CF_DIBV5"),
        QStringLiteral("CF_HDROP"),
        QStringLiteral("image/png"),
        QStringLiteral("image/jpeg"),
        QStringLiteral("image/bmp"),
    };
    for (const QString& candidate : wanted)
    {
        if (name.compare(candidate, Qt::CaseInsensitive) == 0)
        {
            return true;
        }
    }
    return false;
}

QByteArray snapCoveTrimTextPayload(UINT format, const QByteArray& data)
{
    if (format == CF_UNICODETEXT)
    {
        const auto* characters = reinterpret_cast<const wchar_t*>(data.constData());
        const qsizetype count = data.size() / static_cast<qsizetype>(sizeof(wchar_t));
        qsizetype length = 0;
        while (length < count && characters[length] != L'\0')
        {
            ++length;
        }
        return data.left((length + 1) * static_cast<qsizetype>(sizeof(wchar_t)));
    }
    if (format == CF_TEXT || format == CF_OEMTEXT)
    {
        const qsizetype length = data.indexOf('\0');
        if (length >= 0)
        {
            return data.left(length + 1);
        }
        return data;
    }
    return data;
}

QString snapCoveDecodeTextPayload(UINT format, const QByteArray& data)
{
    if (format == CF_UNICODETEXT)
    {
        const auto* characters = reinterpret_cast<const char16_t*>(data.constData());
        qsizetype length = data.size() / static_cast<qsizetype>(sizeof(char16_t));
        while (length > 0 && characters[length - 1] == u'\0')
        {
            --length;
        }
        return QString::fromUtf16(characters, length);
    }
    const qsizetype length = data.indexOf('\0') >= 0 ? data.indexOf('\0') : data.size();
    return QString::fromLocal8Bit(data.constData(), length);
}

QString snapCoveFileListFromDrop(const QByteArray& data)
{
    if (static_cast<size_t>(data.size()) < sizeof(SnapCoveDropFiles))
    {
        return {};
    }
    const auto* drop = reinterpret_cast<const SnapCoveDropFiles*>(data.constData());
    if (drop->pFiles >= static_cast<DWORD>(data.size()))
    {
        return {};
    }
    const char* cursor = data.constData() + drop->pFiles;
    const char* end = data.constData() + data.size();
    QStringList files;
    if (drop->fWide)
    {
        const auto* wide = reinterpret_cast<const wchar_t*>(cursor);
        const auto* wideEnd = reinterpret_cast<const wchar_t*>(end);
        while (wide < wideEnd && *wide != L'\0' && files.size() < 64)
        {
            const wchar_t* start = wide;
            while (wide < wideEnd && *wide != L'\0')
            {
                ++wide;
            }
            if (wide > start)
            {
                files.append(QString::fromWCharArray(start, static_cast<int>(wide - start)));
            }
            if (wide < wideEnd)
            {
                ++wide;
            }
        }
    }
    else
    {
        while (cursor < end && *cursor != '\0' && files.size() < 64)
        {
            const char* start = cursor;
            while (cursor < end && *cursor != '\0')
            {
                ++cursor;
            }
            if (cursor > start)
            {
                files.append(QString::fromLocal8Bit(start, static_cast<int>(cursor - start)));
            }
            if (cursor < end)
            {
                ++cursor;
            }
        }
    }
    return files.join(QLatin1Char('\n'));
}

QString snapCoveNormalizeRtfForCrc(const QByteArray& data)
{
    QString text = QString::fromLatin1(data);
    int cursor = 0;
    const QString marker = QStringLiteral("{\\*\\datastore");
    while (true)
    {
        const int start = text.indexOf(marker, cursor, Qt::CaseInsensitive);
        if (start < 0)
        {
            break;
        }
        int depth = 0;
        int end = -1;
        for (int index = start; index < text.size(); ++index)
        {
            const QChar character = text.at(index);
            if (character == QLatin1Char('{'))
            {
                ++depth;
            }
            else if (character == QLatin1Char('}'))
            {
                --depth;
                if (depth == 0)
                {
                    end = index;
                    break;
                }
            }
        }
        if (end < 0)
        {
            break;
        }
        text.remove(start, end - start + 1);
        cursor = start;
    }
    text.remove(QRegularExpression(QStringLiteral("\\\\rsid\\d+")));
    text.remove(QRegularExpression(QStringLiteral("\\\\insrsid\\d+")));
    text.remove(QRegularExpression(QStringLiteral("\\\\mdispDef1")));
    return text;
}

quint32 snapCoveCrc32(const QByteArray& data, quint32 crc = 0xFFFFFFFFu)
{
    static quint32 table[256]{};
    static std::once_flag initialized;
    std::call_once(initialized,
                   []
                   {
                       for (quint32 index = 0; index < 256; ++index)
                       {
                           quint32 value = index;
                           for (int bit = 0; bit < 8; ++bit)
                           {
                               value = (value & 1u) ? (0xEDB88320u ^ (value >> 1)) : (value >> 1);
                           }
                           table[index] = value;
                       }
                   });
    for (const char character : data)
    {
        crc = table[(crc ^ static_cast<unsigned char>(character)) & 0xFFu] ^ (crc >> 8);
    }
    return crc;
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

#endif

}

struct SnapCoveClipboardCapture::Private
{
    explicit Private(SnapCoveClipboardCapture* ownerWindow) : owner(ownerWindow)
    {
        debounceTimer.setSingleShot(true);
        QObject::connect(&debounceTimer, &QTimer::timeout, owner,
                         [this] { owner->snapCoveCaptureAfterDebounce(); });
        pingTimer.setSingleShot(true);
        QObject::connect(&pingTimer, &QTimer::timeout, owner,
                         [this]
                         {
#if defined(Q_OS_WIN)
                             if (!pingPending || modernListener || !window)
                             {
                                 return;
                             }
                             if (nextViewer)
                             {
                                 ::ChangeClipboardChain(window, nextViewer);
                             }
                             nextViewer = ::SetClipboardViewer(window);
#endif
                             pingPending = false;
                         });
#if defined(Q_OS_MACOS)
        macClipboardPollTimer.setInterval(250);
        QObject::connect(&macClipboardPollTimer, &QTimer::timeout, owner,
                         [this]
                         {
                             if (!running || suppressed)
                             {
                                 return;
                             }
                             const quint64 changeCount = mac::clipboardChangeCount();
                             if (changeCount == lastClipboardChangeCount)
                             {
                                 return;
                             }
                             lastClipboardChangeCount = changeCount;
                             owner->snapCoveOnNativeClipboardUpdate();
                         });
#endif
    }

    SnapCoveClipboardCapture* owner = nullptr;
    QTimer debounceTimer;
    QTimer pingTimer;
    QStringList ignoreFormats;
    QStringList includeApplications;
    QStringList excludeApplications;
    QStringList ignoreDibApplications;
    std::atomic_bool skipNext{false};
    qint64 maxClipBytes = 0;
    int debounceMs = 150;
    int descriptionMaxChars = 8000;
    bool captureAllFormats = true;
    bool adjustRtfCrc = true;
    bool suppressed = false;
    bool running = false;
    bool pingPending = false;
#if defined(Q_OS_WIN)
    HWND window = nullptr;
    HWND nextViewer = nullptr;
    bool modernListener = false;
#elif defined(Q_OS_LINUX) || defined(Q_OS_MACOS)

    QMetaObject::Connection clipboardConnection;
#if defined(Q_OS_MACOS)
    QTimer macClipboardPollTimer;
    quint64 lastClipboardChangeCount = 0;
#endif
#endif
};

#if defined(Q_OS_WIN)

namespace
{

bool snapCoveEnsureCaptureWindowClass(WNDPROC windowProc)
{
    WNDCLASSEXW windowClass{};
    windowClass.cbSize = sizeof(windowClass);
    windowClass.lpfnWndProc = windowProc;
    windowClass.hInstance = ::GetModuleHandleW(nullptr);
    windowClass.lpszClassName = snapCoveCaptureWindowClass;
    if (::RegisterClassExW(&windowClass))
    {
        return true;
    }
    return ::GetLastError() == ERROR_CLASS_ALREADY_EXISTS;
}

}

#endif

#if defined(Q_OS_LINUX) || defined(Q_OS_MACOS)

namespace
{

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

bool snapCoveMatchesAnyPattern(const QString& value, const QStringList& patterns)
{
    for (const QString& pattern : patterns)
    {
        const QString trimmed = pattern.trimmed();
        if (trimmed.isEmpty())
        {
            continue;
        }
        if (trimmed == QStringLiteral("*"))
        {
            return true;
        }
        const QRegularExpression expression(snapCoveWildcardToRegularExpression(trimmed),
                                            QRegularExpression::CaseInsensitiveOption);
        if (expression.match(value).hasMatch())
        {
            return true;
        }
    }
    return false;
}

bool snapCoveAllFormatsWanted(const QString& name)
{
    static const QStringList wanted{
        QStringLiteral("text/plain"), QStringLiteral("UTF8_STRING"),   QStringLiteral("STRING"),
        QStringLiteral("text/html"),  QStringLiteral("text/uri-list"), QStringLiteral("image/png"),
        QStringLiteral("image/jpeg"), QStringLiteral("image/bmp"),     QStringLiteral("image/tiff"),
    };
    for (const QString& candidate : wanted)
    {
        if (name.compare(candidate, Qt::CaseInsensitive) == 0)
        {
            return true;
        }
    }
    return name.startsWith(QStringLiteral("image/"), Qt::CaseInsensitive);
}

quint32 snapCoveCrc32(const QByteArray& data, quint32 crc = 0xFFFFFFFFu)
{
    static quint32 table[256]{};
    static std::once_flag initialized;
    std::call_once(initialized,
                   []
                   {
                       for (quint32 index = 0; index < 256; ++index)
                       {
                           quint32 value = index;
                           for (int bit = 0; bit < 8; ++bit)
                           {
                               value = (value & 1u) ? (0xEDB88320u ^ (value >> 1)) : (value >> 1);
                           }
                           table[index] = value;
                       }
                   });
    for (const char character : data)
    {
        crc = table[(crc ^ static_cast<unsigned char>(character)) & 0xFFu] ^ (crc >> 8);
    }
    return crc;
}

QString snapCoveUriListDescription(const QByteArray& data)
{
    QStringList files;
    for (const QByteArray& line : data.split('\n'))
    {
        const QByteArray trimmed = line.trimmed();
        if (trimmed.isEmpty() || trimmed.startsWith('#'))
        {
            continue;
        }
        const QUrl url = QUrl::fromEncoded(trimmed);
        if (url.isLocalFile())
        {
            files.append(url.toLocalFile());
        }
        else if (url.isValid())
        {
            files.append(url.toString());
        }
    }
    return files.join(QLatin1Char('\n'));
}

}

#endif

SnapCoveClipboardCapture::SnapCoveClipboardCapture(QObject* parent)
    : QObject(parent), snapCovePrivate_(new Private(this))
{
}

SnapCoveClipboardCapture::~SnapCoveClipboardCapture()
{
    stop();
    delete snapCovePrivate_;
    snapCovePrivate_ = nullptr;
}

bool SnapCoveClipboardCapture::start(QString* error)
{
#if defined(Q_OS_WIN)
    if (snapCovePrivate_->running)
    {
        return true;
    }
    if (QThread::currentThread() != thread())
    {
        if (error)
        {
            *error = QStringLiteral("剪贴板监听必须在主线程启动");
        }
        return false;
    }
    if (error)
    {
        error->clear();
    }
    if (!snapCovePrivate_->window)
    {
        if (!snapCoveEnsureCaptureWindowClass(
                reinterpret_cast<WNDPROC>(&SnapCoveClipboardCapture::snapCoveWindowProc)))
        {
            if (error)
            {
                *error = QStringLiteral("无法注册剪贴板监听窗口类");
            }
            return false;
        }
        snapCovePrivate_->window = ::CreateWindowExW(
            0, snapCoveCaptureWindowClass, L"SnapCove Clipboard Capture", WS_POPUP, 0, 0, 0, 0,
            HWND_MESSAGE, nullptr, ::GetModuleHandleW(nullptr), snapCovePrivate_);
        if (!snapCovePrivate_->window)
        {
            if (error)
            {
                *error = QStringLiteral("无法创建剪贴板监听窗口");
            }
            return false;
        }
    }

    bool listening = false;
    const HMODULE user32 = ::GetModuleHandleW(L"user32.dll");
    if (user32)
    {
        using AddListener = BOOL(WINAPI*)(HWND);
        const auto addListener =
            reinterpret_cast<AddListener>(::GetProcAddress(user32, "AddClipboardFormatListener"));
        if (addListener && addListener(snapCovePrivate_->window))
        {
            snapCovePrivate_->modernListener = true;
            listening = true;
        }
    }
    if (!listening)
    {
        snapCovePrivate_->modernListener = false;
        snapCovePrivate_->nextViewer = ::SetClipboardViewer(snapCovePrivate_->window);
        ::SetTimer(snapCovePrivate_->window, snapCoveHeartbeatTimerId, snapCoveHeartbeatIntervalMs,
                   nullptr);
        listening = true;
    }
    snapCovePrivate_->running = listening;
    if (!listening && error)
    {
        *error = QStringLiteral("无法加入系统剪贴板监听链");
    }
    return listening;
#elif defined(Q_OS_LINUX) || defined(Q_OS_MACOS)
    if (!snapCovePrivate_)
    {
        return false;
    }
    if (snapCovePrivate_->running)
    {
        return true;
    }
    if (QThread::currentThread() != thread())
    {
        if (error)
        {
            *error = QStringLiteral("剪贴板监听必须在主线程启动");
        }
        return false;
    }
    QClipboard* clipboard = QGuiApplication::instance() ? QGuiApplication::clipboard() : nullptr;
    if (!clipboard)
    {
        if (error)
        {
            *error = QStringLiteral("剪贴板不可用");
        }
        return false;
    }
    if (error)
    {
        error->clear();
    }
    snapCovePrivate_->clipboardConnection = connect(clipboard, &QClipboard::dataChanged, this,
                                                    [this] { snapCoveOnNativeClipboardUpdate(); });
    snapCovePrivate_->running = true;
#if defined(Q_OS_MACOS)
    snapCovePrivate_->lastClipboardChangeCount = mac::clipboardChangeCount();
    snapCovePrivate_->macClipboardPollTimer.start();
#endif
    return true;
#else
    Q_UNUSED(error)
    return false;
#endif
}

qintptr SnapCoveClipboardCapture::snapCoveWindowProc(void* window, unsigned int message,
                                                     quintptr wParam, qintptr lParam)
{
#if defined(Q_OS_WIN)
    HWND hwnd = reinterpret_cast<HWND>(window);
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
    case WM_CLIPBOARDUPDATE:
        if (state && state->owner)
        {
            state->owner->snapCoveOnNativeClipboardUpdate();
        }
        return 0;
    case WM_DRAWCLIPBOARD:
        if (state)
        {
            if (state->nextViewer)
            {
                ::SendMessageW(state->nextViewer, message, wParam, lParam);
            }
            if (state->owner)
            {
                state->owner->snapCoveOnNativeClipboardUpdate();
            }
        }
        return 0;
    case WM_CHANGECBCHAIN:
        if (state)
        {
            if (reinterpret_cast<HWND>(wParam) == state->nextViewer)
            {
                state->nextViewer = reinterpret_cast<HWND>(lParam);
            }
            else if (state->nextViewer)
            {
                ::SendMessageW(state->nextViewer, message, wParam, lParam);
            }
        }
        return 0;
    case WM_TIMER:
        if (state && wParam == snapCoveHeartbeatTimerId && !state->modernListener)
        {
            if (!state->pingPending && ::OpenClipboard(state->window))
            {
                const auto setMarker = [](UINT format, DWORD value)
                {
                    HGLOBAL memory = ::GlobalAlloc(GMEM_MOVEABLE, sizeof(DWORD));
                    if (!memory)
                    {
                        return;
                    }
                    void* data = ::GlobalLock(memory);
                    if (!data)
                    {
                        ::GlobalFree(memory);
                        return;
                    }
                    CopyMemory(data, &value, sizeof(value));
                    ::GlobalUnlock(memory);
                    if (!::SetClipboardData(format, memory))
                    {
                        ::GlobalFree(memory);
                    }
                };
                setMarker(snapCoveIgnoreClipboardFormat(), 1);
                setMarker(snapCovePingClipboardFormat(), ::GetTickCount());
                ::CloseClipboard();
                state->pingPending = true;
                state->pingTimer.start(2000);
            }
            else if (state->pingPending)
            {
                if (state->nextViewer)
                {
                    ::ChangeClipboardChain(state->window, state->nextViewer);
                }
                state->nextViewer = ::SetClipboardViewer(state->window);
                state->pingPending = false;
            }
        }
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

void SnapCoveClipboardCapture::stop()
{
#if defined(Q_OS_WIN)
    if (!snapCovePrivate_)
    {
        return;
    }
    snapCovePrivate_->running = false;
    snapCovePrivate_->debounceTimer.stop();
    if (snapCovePrivate_->window)
    {
        if (snapCovePrivate_->modernListener)
        {
            using RemoveListener = BOOL(WINAPI*)(HWND);
            const HMODULE user32 = ::GetModuleHandleW(L"user32.dll");
            const auto removeListener = user32 ? reinterpret_cast<RemoveListener>(::GetProcAddress(
                                                     user32, "RemoveClipboardFormatListener"))
                                               : nullptr;
            if (removeListener)
            {
                removeListener(snapCovePrivate_->window);
            }
        }
        else
        {
            if (snapCovePrivate_->nextViewer)
            {
                ::ChangeClipboardChain(snapCovePrivate_->window, snapCovePrivate_->nextViewer);
            }
            snapCovePrivate_->nextViewer = nullptr;
        }
        ::KillTimer(snapCovePrivate_->window, snapCoveHeartbeatTimerId);
        ::DestroyWindow(snapCovePrivate_->window);
        snapCovePrivate_->window = nullptr;
    }
#elif defined(Q_OS_LINUX) || defined(Q_OS_MACOS)
    if (!snapCovePrivate_)
    {
        return;
    }
    snapCovePrivate_->running = false;
    snapCovePrivate_->debounceTimer.stop();
    snapCovePrivate_->pingTimer.stop();
#if defined(Q_OS_MACOS)
    snapCovePrivate_->macClipboardPollTimer.stop();
#endif
    if (snapCovePrivate_->clipboardConnection)
    {
        disconnect(snapCovePrivate_->clipboardConnection);
        snapCovePrivate_->clipboardConnection = QMetaObject::Connection();
    }
#endif
}

bool SnapCoveClipboardCapture::isRunning() const
{
#if defined(Q_OS_WIN) || defined(Q_OS_LINUX) || defined(Q_OS_MACOS)
    return snapCovePrivate_ && snapCovePrivate_->running;
#else
    return false;
#endif
}

void SnapCoveClipboardCapture::setDebounceMs(int milliseconds)
{
    if (snapCovePrivate_)
    {
        snapCovePrivate_->debounceMs = std::clamp(milliseconds, 0, 5000);
    }
}

void SnapCoveClipboardCapture::setMaxClipBytes(qint64 bytes)
{
    if (snapCovePrivate_)
    {
        snapCovePrivate_->maxClipBytes = std::max<qint64>(0, bytes);
    }
}

void SnapCoveClipboardCapture::setIgnoreFormats(const QStringList& formats)
{
    if (snapCovePrivate_)
    {
        snapCovePrivate_->ignoreFormats = formats;
    }
}

void SnapCoveClipboardCapture::setIncludeApplications(const QStringList& patterns)
{
    if (snapCovePrivate_)
    {
        snapCovePrivate_->includeApplications = patterns;
    }
}

void SnapCoveClipboardCapture::setExcludeApplications(const QStringList& patterns)
{
    if (snapCovePrivate_)
    {
        snapCovePrivate_->excludeApplications = patterns;
    }
}

void SnapCoveClipboardCapture::setCaptureAllFormats(bool allFormats)
{
    if (snapCovePrivate_)
    {
        snapCovePrivate_->captureAllFormats = allFormats;
    }
}

void SnapCoveClipboardCapture::setAdjustRtfCrc(bool adjust)
{
    if (snapCovePrivate_)
    {
        snapCovePrivate_->adjustRtfCrc = adjust;
    }
}

void SnapCoveClipboardCapture::setDescriptionMaxChars(int maxChars)
{
    if (snapCovePrivate_)
    {
        snapCovePrivate_->descriptionMaxChars = maxChars;
    }
}

void SnapCoveClipboardCapture::setIgnoreDibApplications(const QStringList& patterns)
{
    if (snapCovePrivate_)
    {
        snapCovePrivate_->ignoreDibApplications = patterns;
    }
}

void SnapCoveClipboardCapture::setSuppressed(bool suppressed)
{
    if (snapCovePrivate_)
    {
        snapCovePrivate_->suppressed = suppressed;
#if defined(Q_OS_MACOS)
        snapCovePrivate_->lastClipboardChangeCount = mac::clipboardChangeCount();
#endif
    }
    if (suppressed && snapCovePrivate_)
    {
        snapCovePrivate_->debounceTimer.stop();
    }
}

bool SnapCoveClipboardCapture::isSuppressed() const
{
    return snapCovePrivate_ && snapCovePrivate_->suppressed;
}

void SnapCoveClipboardCapture::markNextChangeAsSelfCopy()
{
    if (snapCovePrivate_)
    {
        snapCovePrivate_->skipNext.store(true);
    }
}

void SnapCoveClipboardCapture::requestCaptureNow()
{
    if (QThread::currentThread() != thread())
    {
        QMetaObject::invokeMethod(this, [this] { snapCoveCaptureNow(true); }, Qt::QueuedConnection);
        return;
    }
    snapCoveCaptureNow(true);
}

QStringList SnapCoveClipboardCapture::defaultIgnoredFormats()
{
    return {
        QStringLiteral("CanIncludeInClipboardHistory"),
        QStringLiteral("CanUploadToCloudClipboard"),
        QStringLiteral("SnapCoveIgnoreClipboard"),
        QStringLiteral("SnapCoveClipboardPing"),
        QStringLiteral("Ditto Delay Saving Data"),
        QStringLiteral("Ditto Ping"),
        QStringLiteral("Preferred DropEffect"),
        QStringLiteral("DataObjectAttributes"),
        QStringLiteral("Object Descriptor"),
        QStringLiteral("Ole Private Data"),
        QStringLiteral("Link Source"),
        QStringLiteral("Link Source Descriptor"),
    };
}

void SnapCoveClipboardCapture::snapCoveOnNativeClipboardUpdate()
{
    if (!snapCovePrivate_ || !snapCovePrivate_->running || snapCovePrivate_->suppressed)
    {
        return;
    }
#if defined(Q_OS_MACOS)
    snapCovePrivate_->lastClipboardChangeCount = mac::clipboardChangeCount();
#endif
    if (snapCovePrivate_->pingPending)
    {
        snapCovePrivate_->pingPending = false;
        snapCovePrivate_->pingTimer.stop();
    }
    if (snapCovePrivate_->debounceMs <= 0)
    {
        snapCoveCaptureAfterDebounce();
        return;
    }
    snapCovePrivate_->debounceTimer.start(snapCovePrivate_->debounceMs);
}

void SnapCoveClipboardCapture::snapCoveCaptureAfterDebounce()
{
    snapCoveCaptureNow(false);
}

void SnapCoveClipboardCapture::snapCoveCaptureNow(bool force)
{
#if defined(Q_OS_LINUX) || defined(Q_OS_MACOS)
    if (!snapCovePrivate_)
    {
        return;
    }
    if (!force && (snapCovePrivate_->suppressed || !snapCovePrivate_->running))
    {
        return;
    }
    const bool selfCopy = snapCovePrivate_->skipNext.exchange(false);
    if (selfCopy && !force)
    {
        emit snapCoveClipboardCaptureSkipped(QStringLiteral("跳过 SnapCove 自身写入"));
        return;
    }
    if (!force && SnapCoveClipboardPaste::clipboardHasSnapCoveIgnoreMarker())
    {
        emit snapCoveClipboardCaptureSkipped(QStringLiteral("跳过 SnapCove 标记的剪贴板内容"));
        return;
    }
    QClipboard* clipboard = QGuiApplication::instance() ? QGuiApplication::clipboard() : nullptr;
    if (!clipboard)
    {
        emit snapCoveClipboardCaptureFailed(QStringLiteral("剪贴板不可用"));
        return;
    }
    const QMimeData* mime = clipboard->mimeData(QClipboard::Clipboard);
    if (!mime)
    {
        emit snapCoveClipboardCaptureFailed(QStringLiteral("剪贴板被其他程序占用，无法读取"));
        return;
    }

#if defined(Q_OS_LINUX)
    quintptr ownerWindow = 0;
    quint32 ownerPid = 0;
    QString ownerApp;
    QString ownerTitle;
    if (!snapCoveIsWaylandSession())
    {
        const quintptr selectionOwner = x11::selectionOwnerWindow(true);
        ownerWindow = selectionOwner;
        ownerPid = ownerWindow ? x11::windowProcessId(ownerWindow) : 0;
        ownerApp = ownerPid != 0 ? x11::processName(ownerPid) : QString();
        if (ownerApp.isEmpty() && selectionOwner != 0)
        {
            const QString selectionTitle = x11::windowTitle(selectionOwner);
            const QString prefix = QStringLiteral("Qt Selection Owner for ");
            if (selectionTitle.startsWith(prefix))
            {
                ownerApp = selectionTitle.mid(prefix.size()).trimmed();
            }
        }
        if (selectionOwner == 0)
        {
            ownerWindow = x11::activeWindow();
            ownerPid = ownerWindow ? x11::windowProcessId(ownerWindow) : 0;
            ownerApp = ownerPid != 0 ? x11::processName(ownerPid) : QString();
        }
        ownerTitle = ownerWindow != 0 ? x11::windowTitle(ownerWindow) : QString();
    }
#else

    const quintptr ownerWindow = mac::activeWindow();
    const quint32 ownerPid = ownerWindow != 0 ? mac::processId(ownerWindow) : 0;
    const QString ownerApp = ownerPid != 0 ? mac::processName(ownerWindow) : QString();
    const QString ownerTitle = ownerWindow != 0 ? mac::windowTitle(ownerWindow) : QString();
#endif

    if (!force && !ownerApp.isEmpty() && !snapCovePrivate_->includeApplications.isEmpty() &&
        !snapCoveMatchesAnyPattern(ownerApp, snapCovePrivate_->includeApplications))
    {
        emit snapCoveClipboardCaptureSkipped(QStringLiteral("当前应用不在剪贴板捕获白名单中"));
        return;
    }
    if (!force && !ownerApp.isEmpty() && !snapCovePrivate_->excludeApplications.isEmpty() &&
        snapCoveMatchesAnyPattern(ownerApp, snapCovePrivate_->excludeApplications))
    {
        emit snapCoveClipboardCaptureSkipped(QStringLiteral("当前应用位于剪贴板捕获排除列表中"));
        return;
    }

    struct CapturedFormat
    {
        QString name;
        QByteArray data;
    };
    QVector<CapturedFormat> captured;
    qint64 totalBytes = 0;
    const QStringList formats = mime->formats();
    for (const QString& name : formats)
    {
        bool ignored = false;
        for (const QString& candidate : snapCovePrivate_->ignoreFormats)
        {
            if (candidate.compare(name, Qt::CaseInsensitive) == 0)
            {
                ignored = true;
                break;
            }
        }
        if (ignored)
        {
            continue;
        }
        if (!snapCovePrivate_->captureAllFormats && !snapCoveAllFormatsWanted(name))
        {
            continue;
        }
        QByteArray bytes;
        if (name.compare(QStringLiteral("text/plain"), Qt::CaseInsensitive) == 0)
        {
            bytes = mime->text().toUtf8();
        }
        else if (name.compare(QStringLiteral("text/html"), Qt::CaseInsensitive) == 0)
        {
            bytes = mime->html().toUtf8();
        }
        else
        {
            bytes = mime->data(name);
            if (bytes.isEmpty() && name.startsWith(QStringLiteral("image/"), Qt::CaseInsensitive))
            {
                const QImage image = qvariant_cast<QImage>(mime->imageData());
                if (!image.isNull())
                {
                    QBuffer buffer(&bytes);
                    buffer.open(QIODevice::WriteOnly);
                    image.save(&buffer, "PNG");
                }
            }
        }
        if (bytes.isEmpty())
        {
            continue;
        }
        if (snapCovePrivate_->maxClipBytes > 0 &&
            static_cast<qint64>(bytes.size()) > snapCovePrivate_->maxClipBytes)
        {
            continue;
        }
        if (snapCovePrivate_->maxClipBytes > 0 &&
            totalBytes + static_cast<qint64>(bytes.size()) > snapCovePrivate_->maxClipBytes)
        {
            continue;
        }
        totalBytes += bytes.size();
        captured.append(CapturedFormat{name, bytes});
    }

    if (captured.isEmpty())
    {
        emit snapCoveClipboardCaptureSkipped(QStringLiteral("剪贴板没有可保存的有效格式"));
        return;
    }

    QString description;
    for (const CapturedFormat& entry : captured)
    {
        if (entry.name.compare(QStringLiteral("text/plain"), Qt::CaseInsensitive) == 0)
        {
            description = QString::fromUtf8(entry.data);
            if (!description.isEmpty())
            {
                break;
            }
        }
    }
    if (description.isEmpty())
    {
        for (const CapturedFormat& entry : captured)
        {
            if (entry.name.compare(QStringLiteral("text/uri-list"), Qt::CaseInsensitive) == 0)
            {
                description = snapCoveUriListDescription(entry.data);
                if (!description.isEmpty())
                {
                    break;
                }
            }
        }
    }
    if (description.isEmpty())
    {
        for (const CapturedFormat& entry : captured)
        {
            if (entry.name.startsWith(QStringLiteral("image/"), Qt::CaseInsensitive))
            {
                description = QStringLiteral("<图片>");
                break;
            }
        }
    }
    if (description.isEmpty())
    {
        description = QStringLiteral("<%1 个格式>").arg(captured.size());
    }

    quint32 crc = 0xFFFFFFFFu;
    for (const CapturedFormat& entry : captured)
    {
        if (snapCoveIsMetaClipboardFormat(entry.name))
        {
            continue;
        }
        crc = snapCoveCrc32(entry.data, crc);
    }
    crc = ~crc;

    SnapCoveClipboardItem item;
    item.created = QDateTime::currentDateTime();
    item.text = snapCoveClipboardShortPreview(
        description,
        snapCovePrivate_->descriptionMaxChars > 0 ? snapCovePrivate_->descriptionMaxChars : 0);
    item.crc = crc;
    item.sourceApp = ownerApp;
    item.sourceTitle = ownerTitle;
    for (const CapturedFormat& entry : captured)
    {
        item.formats.append(SnapCoveClipboardFormat{entry.name, entry.data});
    }
    emit snapCoveClipboardCaptured(item);
#elif !defined(Q_OS_WIN)
    Q_UNUSED(force)
    return;
#else
    if (!snapCovePrivate_)
    {
        return;
    }
    if (!force && (snapCovePrivate_->suppressed || !snapCovePrivate_->running))
    {
        return;
    }

    const bool selfCopy = snapCovePrivate_->skipNext.exchange(false);
    if (selfCopy && !force)
    {
        emit snapCoveClipboardCaptureSkipped(QStringLiteral("跳过 SnapCove 自身写入"));
        return;
    }

    if (!snapCoveOpenClipboardWithRetry(snapCovePrivate_->window))
    {
        emit snapCoveClipboardCaptureFailed(QStringLiteral("剪贴板被其他程序占用，无法读取"));
        return;
    }

    struct ClipboardCloser
    {
        ~ClipboardCloser()
        {
            ::CloseClipboard();
        }
    } closer;

    if (!force && snapCoveClipboardIgnoreMarkerPresent())
    {
        emit snapCoveClipboardCaptureSkipped(QStringLiteral("跳过 SnapCove 标记的剪贴板内容"));
        return;
    }

    const UINT cloudFormat = snapCoveCloudExcludeFormat();
    if (!force && cloudFormat != 0 && ::IsClipboardFormatAvailable(cloudFormat))
    {
        HANDLE cloudHandle = ::GetClipboardData(cloudFormat);
        if (cloudHandle && ::GlobalSize(cloudHandle) >= sizeof(DWORD))
        {
            const void* cloudData = ::GlobalLock(cloudHandle);
            if (cloudData)
            {
                DWORD allowed = 1;
                CopyMemory(&allowed, cloudData, sizeof(allowed));
                ::GlobalUnlock(cloudHandle);
                if (allowed == 0)
                {
                    emit snapCoveClipboardCaptureSkipped(
                        QStringLiteral("内容被系统标记为不进入剪贴板历史"));
                    return;
                }
            }
        }
    }

    HWND ownerWindow = ::GetClipboardOwner();
    if (!ownerWindow)
    {
        ownerWindow = ::GetForegroundWindow();
    }
    DWORD ownerPid = 0;
    if (ownerWindow)
    {
        ::GetWindowThreadProcessId(ownerWindow, &ownerPid);
    }
    const QString ownerApp = snapCoveProcessNameForPid(ownerPid);
    const QString ownerTitle = snapCoveWindowText(ownerWindow);

    if (!force && !ownerApp.isEmpty() && !snapCovePrivate_->includeApplications.isEmpty() &&
        !snapCoveMatchesAnyPattern(ownerApp, snapCovePrivate_->includeApplications))
    {
        emit snapCoveClipboardCaptureSkipped(QStringLiteral("当前应用不在剪贴板捕获白名单中"));
        return;
    }
    if (!force && !ownerApp.isEmpty() && !snapCovePrivate_->excludeApplications.isEmpty() &&
        snapCoveMatchesAnyPattern(ownerApp, snapCovePrivate_->excludeApplications))
    {
        emit snapCoveClipboardCaptureSkipped(QStringLiteral("当前应用位于剪贴板捕获排除列表中"));
        return;
    }

    const UINT ignoreFormat = snapCoveIgnoreClipboardFormat();
    const UINT pingFormat = snapCovePingClipboardFormat();

    struct CapturedFormat
    {
        UINT id = 0;
        QString name;
        QByteArray data;
    };
    QVector<CapturedFormat> captured;
    qint64 totalBytes = 0;
    UINT format = 0;
    while ((format = ::EnumClipboardFormats(format)) != 0)
    {
        if (format == ignoreFormat || format == pingFormat)
        {
            continue;
        }
        if (format == cloudFormat)
        {
            continue;
        }
        if (snapCoveIsHandleOnlyFormat(format))
        {
            continue;
        }
        const QString name = snapCoveClipboardFormatName(format);
        if (name.isEmpty())
        {
            continue;
        }
        bool ignored = false;
        for (const QString& candidate : snapCovePrivate_->ignoreFormats)
        {
            if (candidate.compare(name, Qt::CaseInsensitive) == 0)
            {
                ignored = true;
                break;
            }
        }
        if (ignored)
        {
            continue;
        }
        if (!snapCovePrivate_->captureAllFormats && !snapCoveAllFormatsWanted(name))
        {
            continue;
        }
        if ((format == CF_DIB || format == CF_DIBV5) && !ownerApp.isEmpty() &&
            !snapCovePrivate_->ignoreDibApplications.isEmpty() &&
            snapCoveMatchesAnyPattern(ownerApp, snapCovePrivate_->ignoreDibApplications))
        {
            continue;
        }

        HANDLE handle = nullptr;
        for (int attempt = 0; attempt < 5 && !handle; ++attempt)
        {
            handle = ::GetClipboardData(format);
            if (!handle)
            {
                ::Sleep(5);
            }
        }
        if (!handle)
        {
            continue;
        }
        const SIZE_T size = ::GlobalSize(handle);
        if (size == 0)
        {
            continue;
        }
        if (snapCovePrivate_->maxClipBytes > 0 &&
            static_cast<qint64>(size) > snapCovePrivate_->maxClipBytes)
        {
            continue;
        }
        if (snapCovePrivate_->maxClipBytes > 0 &&
            totalBytes + static_cast<qint64>(size) > snapCovePrivate_->maxClipBytes)
        {
            continue;
        }
        void* data = ::GlobalLock(handle);
        if (!data)
        {
            continue;
        }
        QByteArray bytes(reinterpret_cast<const char*>(data), static_cast<qsizetype>(size));
        ::GlobalUnlock(handle);
        if (snapCoveIsTextFormat(format))
        {
            bytes = snapCoveTrimTextPayload(format, bytes);
        }
        totalBytes += bytes.size();
        captured.append(CapturedFormat{format, name, bytes});
    }

    if (captured.isEmpty())
    {
        emit snapCoveClipboardCaptureSkipped(QStringLiteral("剪贴板没有可保存的有效格式"));
        return;
    }

    QString description;
    for (const CapturedFormat& entry : captured)
    {
        if (entry.id == CF_UNICODETEXT)
        {
            description = snapCoveDecodeTextPayload(entry.id, entry.data);
            if (!description.isEmpty())
            {
                break;
            }
        }
    }
    if (description.isEmpty())
    {
        for (const CapturedFormat& entry : captured)
        {
            if (entry.id == CF_TEXT || entry.id == CF_OEMTEXT)
            {
                description = snapCoveDecodeTextPayload(entry.id, entry.data);
                if (!description.isEmpty())
                {
                    break;
                }
            }
        }
    }
    if (description.isEmpty())
    {
        for (const CapturedFormat& entry : captured)
        {
            if (entry.id == CF_HDROP)
            {
                description = snapCoveFileListFromDrop(entry.data);
                if (!description.isEmpty())
                {
                    break;
                }
            }
        }
    }
    if (description.isEmpty())
    {
        for (const CapturedFormat& entry : captured)
        {
            if (snapCoveIsImageFormat(entry.id) ||
                entry.name.contains(QStringLiteral("image/"), Qt::CaseInsensitive))
            {
                description = QStringLiteral("<图片>");
                break;
            }
        }
    }
    if (description.isEmpty())
    {
        description = QStringLiteral("<%1 个格式>").arg(captured.size());
    }

    quint32 crc = 0xFFFFFFFFu;
    for (const CapturedFormat& entry : captured)
    {
        if (snapCoveIsMetaClipboardFormat(entry.name))
        {
            continue;
        }
        QByteArray payload = entry.data;
        if (snapCovePrivate_->adjustRtfCrc &&
            entry.name.contains(QStringLiteral("Rich Text"), Qt::CaseInsensitive))
        {
            payload = snapCoveNormalizeRtfForCrc(payload).toLatin1();
        }
        crc = snapCoveCrc32(payload, crc);
    }
    crc = ~crc;

    SnapCoveClipboardItem item;
    item.created = QDateTime::currentDateTime();
    item.text = snapCoveClipboardShortPreview(
        description,
        snapCovePrivate_->descriptionMaxChars > 0 ? snapCovePrivate_->descriptionMaxChars : 0);
    item.crc = crc;
    item.sourceApp = ownerApp;
    item.sourceTitle = ownerTitle;
    for (const CapturedFormat& entry : captured)
    {
        item.formats.append(SnapCoveClipboardFormat{entry.name, entry.data});
    }
    emit snapCoveClipboardCaptured(item);
#endif
}

}
