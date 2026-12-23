// @Author      ：幸运锦鲤
// @Time        : 2026-11-12
// @version     : C++
// @Update time : 2026-12-23
// @Description : 日志分类与日志输出封装实现

#include <snapcove/SnapCoveLog.h>

#include <snapcove/SnapCoveConsole.h>
#include <snapcove/SnapCoveVersion.h>

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QMutex>
#include <QMutexLocker>
#include <QScopedValueRollback>

#include <atomic>
#include <cstdio>
#include <cstdlib>

#ifdef Q_OS_WIN
#include <io.h>
#include <windows.h>
#endif

using snapcove::SnapCoveLogLevel;

namespace
{

QMutex snapCoveLogMutex;
QMutex snapCoveHandlerMutex;
QFile snapCoveLogFile;
QString snapCoveLogDirectory;
QString snapCoveLogPath;
SnapCoveLogLevel snapCoveMinimumLevel = SnapCoveLogLevel::Info;
bool snapCoveLogInitialized = false;
bool snapCoveLogConsoleEnabled = true;
QtMessageHandler snapCovePreviousMessageHandler = nullptr;
thread_local bool snapCoveInMessageHandler = false;

constexpr qint64 snapCoveMaxLogFileSize = 5 * 1024 * 1024;
constexpr int snapCoveMaxLogFiles = 5;

void snapCoveWriteBomIfEmptyLocked();

QString snapCoveSanitizeLogMessage(const QString& message)
{
    QString result = message;
    result.replace(QLatin1Char('\r'), QLatin1Char(' '));
    result.replace(QLatin1Char('\n'), QStringLiteral(" | "));
    if (result.size() > 8192)
    {
        result.truncate(8192);
        result += QStringLiteral("...");
    }
    return result;
}

void snapCoveRotateLocked()
{
    snapCoveLogFile.close();

    const QString oldest = snapCoveLogPath + QStringLiteral(".%1").arg(snapCoveMaxLogFiles);
    QFile::remove(oldest);

    for (int index = snapCoveMaxLogFiles - 1; index >= 1; --index)
    {
        const QString source = snapCoveLogPath + QStringLiteral(".%1").arg(index);
        const QString target = snapCoveLogPath + QStringLiteral(".%1").arg(index + 1);
        if (QFile::exists(source))
        {
            QFile::remove(target);
            QFile::rename(source, target);
        }
    }

    if (QFile::exists(snapCoveLogPath))
    {
        const QString first = snapCoveLogPath + QStringLiteral(".1");
        QFile::remove(first);
        QFile::rename(snapCoveLogPath, first);
    }

    snapCoveLogFile.setFileName(snapCoveLogPath);
    if (!snapCoveLogFile.open(QIODevice::WriteOnly | QIODevice::Append | QIODevice::Text))
    {
        snapCoveLogInitialized = false;
    }
    else
    {
        snapCoveWriteBomIfEmptyLocked();
    }
}

void snapCoveWriteToStderr(const QString& text)
{
    if (!snapCoveLogConsoleEnabled)
    {
        return;
    }
    snapcove::SnapCoveConsole::writeStderr(text);
}

void snapCoveWriteBomIfEmptyLocked()
{
    if (!snapCoveLogFile.isOpen() || snapCoveLogFile.size() != 0)
    {
        return;
    }
    snapCoveLogFile.write(QByteArrayLiteral("\xEF\xBB\xBF"));
    snapCoveLogFile.flush();
}

void snapCoveMessageHandler(QtMsgType type, const QMessageLogContext& context,
                            const QString& message)
{
    if (snapCoveInMessageHandler)
    {
        return;
    }
    QScopedValueRollback<bool> guard(snapCoveInMessageHandler, true);

    SnapCoveLogLevel level = SnapCoveLogLevel::Debug;
    switch (type)
    {
    case QtDebugMsg:
        level = SnapCoveLogLevel::Debug;
        break;
    case QtInfoMsg:
        level = SnapCoveLogLevel::Info;
        break;
    case QtWarningMsg:
        level = SnapCoveLogLevel::Warning;
        break;
    case QtCriticalMsg:
        level = SnapCoveLogLevel::Critical;
        break;
    case QtFatalMsg:
        level = SnapCoveLogLevel::Critical;
        break;
    }

    QString category = QStringLiteral("snapcove.qt");
    if (context.category && *context.category)
    {
        category = QString::fromUtf8(context.category);
    }

    QString detail = message;
    if (context.file && *context.file)
    {
        detail += QStringLiteral(" (%1:%2)").arg(QString::fromUtf8(context.file)).arg(context.line);
    }

    snapcove::SnapCoveLog::write(level, category, detail);

    if (type == QtFatalMsg)
    {
        std::abort();
    }
}

#ifdef Q_OS_WIN
HANDLE snapCoveConsoleHandle(FILE* stream)
{
    if (!stream)
    {
        return INVALID_HANDLE_VALUE;
    }
    const int fd = _fileno(stream);
    if (fd < 0)
    {
        return INVALID_HANDLE_VALUE;
    }
    const HANDLE handle = reinterpret_cast<HANDLE>(::_get_osfhandle(fd));
    return handle;
}

bool snapCoveIsRealConsole(FILE* stream)
{
    const HANDLE handle = snapCoveConsoleHandle(stream);
    if (handle == INVALID_HANDLE_VALUE)
    {
        return false;
    }
    DWORD mode = 0;
    return ::GetConsoleMode(handle, &mode) != 0;
}
#endif

}

namespace snapcove
{

bool SnapCoveLog::initialize(const QString& directory, SnapCoveLogLevel minimumLevel,
                             QString* error)
{
    QMutexLocker locker(&snapCoveLogMutex);

    if (snapCoveLogFile.isOpen())
    {
        snapCoveLogFile.close();
    }

    snapCoveLogDirectory = QDir::cleanPath(directory);
    snapCoveMinimumLevel = minimumLevel;
    snapCoveLogPath = QDir(snapCoveLogDirectory).filePath(QStringLiteral("snapcove.log"));
    snapCoveLogInitialized = false;

    if (snapCoveLogDirectory.isEmpty())
    {
        if (error)
        {
            *error = QStringLiteral("日志目录为空");
        }
    }
    else
    {
        QDir dir;
        if (!dir.mkpath(snapCoveLogDirectory))
        {
            if (error)
            {
                *error = QStringLiteral("无法创建日志目录: %1").arg(snapCoveLogDirectory);
            }
        }
        else
        {
            snapCoveLogFile.setFileName(snapCoveLogPath);
            if (!snapCoveLogFile.open(QIODevice::WriteOnly | QIODevice::Append | QIODevice::Text))
            {
                if (error)
                {
                    *error = QStringLiteral("无法打开日志文件: %1").arg(snapCoveLogPath);
                }
            }
            else
            {
                snapCoveWriteBomIfEmptyLocked();
                snapCoveLogInitialized = true;
            }
        }
    }

    locker.unlock();

    {
        QMutexLocker handlerLock(&snapCoveHandlerMutex);
        snapCovePreviousMessageHandler = qInstallMessageHandler(snapCoveMessageHandler);
    }

    if (snapCoveLogInitialized)
    {
        write(SnapCoveLogLevel::Info, QString::fromLatin1(logcategory::App),
              QStringLiteral("日志初始化完成: %1").arg(snapCoveLogPath));
    }
    else
    {
        write(SnapCoveLogLevel::Warning, QString::fromLatin1(logcategory::App),
              QStringLiteral("日志文件不可用，仅输出到 stderr"));
    }

    return snapCoveLogInitialized;
}

void SnapCoveLog::shutdown()
{
    {
        QMutexLocker locker(&snapCoveLogMutex);

        if (snapCoveLogInitialized)
        {
            snapCoveLogFile.flush();
            snapCoveLogFile.close();
        }
        snapCoveLogInitialized = false;
        snapCoveLogPath.clear();
        snapCoveLogDirectory.clear();
    }
    QtMessageHandler previous = nullptr;
    {
        QMutexLocker handlerLock(&snapCoveHandlerMutex);
        previous = snapCovePreviousMessageHandler;
        snapCovePreviousMessageHandler = nullptr;
    }
    if (previous)
    {
        qInstallMessageHandler(previous);
    }
}

void SnapCoveLog::setMinimumLevel(SnapCoveLogLevel level)
{
    QMutexLocker locker(&snapCoveLogMutex);
    snapCoveMinimumLevel = level;
}

SnapCoveLogLevel SnapCoveLog::minimumLevel()
{
    QMutexLocker locker(&snapCoveLogMutex);
    return snapCoveMinimumLevel;
}

bool SnapCoveLog::isEnabled(SnapCoveLogLevel level)
{
    QMutexLocker locker(&snapCoveLogMutex);
    return static_cast<int>(level) >= static_cast<int>(snapCoveMinimumLevel);
}

void SnapCoveLog::write(SnapCoveLogLevel level, const QString& category, const QString& message)
{
    {
        QMutexLocker locker(&snapCoveLogMutex);
        if (static_cast<int>(level) < static_cast<int>(snapCoveMinimumLevel))
        {
            return;
        }
    }

    const QString timestamp =
        QDateTime::currentDateTime().toString(QStringLiteral("yyyy-MM-dd HH:mm:ss.zzz"));
    const QString lineText =
        QStringLiteral("%1 [%2] [%3] [%4] %5")
            .arg(timestamp, QStringLiteral(SNAPCOVE_VERSION_DISPLAY),
                 QString::fromLatin1(snapCoveLogLevelName(level)),
                 category.isEmpty() ? QStringLiteral("snapcove") : category,
                 snapCoveSanitizeLogMessage(message));
    const QByteArray fileLine = lineText.toUtf8() + '\n';

    {
        QMutexLocker locker(&snapCoveLogMutex);
        if (snapCoveLogInitialized && snapCoveLogFile.isOpen())
        {
            if (snapCoveLogFile.size() + fileLine.size() > snapCoveMaxLogFileSize)
            {
                snapCoveRotateLocked();
            }
            if (snapCoveLogInitialized && snapCoveLogFile.isOpen())
            {
                snapCoveLogFile.write(fileLine);
            }
        }
    }

    snapCoveWriteToStderr(lineText + QLatin1Char('\n'));
}

QString SnapCoveLog::logFilePath()
{
    QMutexLocker locker(&snapCoveLogMutex);
    return snapCoveLogPath;
}

SnapCoveConsoleEncodingChoice snapCoveChooseConsoleEncoding(bool isRealConsole,
                                                            const QByteArray& override)
{
    const QByteArray requested = override.trimmed().toLower();
    if (!requested.isEmpty())
    {
        if (requested == "utf-8" || requested == "utf8")
        {
            return {SnapCoveConsoleEncoding::CodePage, 65001u};
        }
        if (requested == "system" || requested == "ansi")
        {
#ifdef Q_OS_WIN
            const unsigned int ansi = unsigned(::GetACP());
            if (ansi != 0)
            {
                return {SnapCoveConsoleEncoding::CodePage, ansi};
            }
#else
            return {SnapCoveConsoleEncoding::CodePage, 0};
#endif
            return {SnapCoveConsoleEncoding::Utf8, 0};
        }
        bool ok = false;
        const unsigned int value = requested.toUInt(&ok);
        if (ok && value != 0)
        {
            return {SnapCoveConsoleEncoding::CodePage, value};
        }
    }

    if (isRealConsole)
    {
        return {SnapCoveConsoleEncoding::Utf16Console, 0};
    }
    return {SnapCoveConsoleEncoding::Utf8, 0};
}

namespace
{

#ifdef Q_OS_WIN
QByteArray snapCoveEncodeForCodePage(const QString& text, unsigned int codePage)
{
#ifdef Q_OS_WIN
    if (text.isEmpty() || codePage == 0)
    {
        return {};
    }
    const int length = text.size();
    const auto* wide = reinterpret_cast<LPCWCH>(text.utf16());
    const int size = ::WideCharToMultiByte(codePage, 0, wide, length, nullptr, 0, nullptr, nullptr);
    if (size <= 0)
    {
        return {};
    }
    QByteArray result;
    result.resize(size);
    const int written =
        ::WideCharToMultiByte(codePage, 0, wide, length, result.data(), size, nullptr, nullptr);
    if (written != size)
    {
        return {};
    }
    return result;
#else
    Q_UNUSED(codePage)
    Q_UNUSED(text)
    return {};
#endif
}

#endif

void snapCoveWriteToStream(FILE* stream, const QString& text)
{
    if (!stream || text.isEmpty())
    {
        return;
    }

#ifdef Q_OS_WIN
    struct SnapCoveStreamEncodingCache
    {
        std::atomic<bool> ready{false};
        SnapCoveConsoleEncodingChoice choice;
    };
    static SnapCoveStreamEncodingCache snapCoveStdoutEncodingCache;
    static SnapCoveStreamEncodingCache snapCoveStderrEncodingCache;
    SnapCoveStreamEncodingCache& cache =
        stream == stdout ? snapCoveStdoutEncodingCache : snapCoveStderrEncodingCache;

    SnapCoveConsoleEncodingChoice choice;
    if (!cache.ready.load(std::memory_order_acquire))
    {
        cache.choice = snapCoveChooseConsoleEncoding(snapCoveIsRealConsole(stream),
                                                     qgetenv("SNAPCOVE_CONSOLE_ENCODING"));
        cache.ready.store(true, std::memory_order_release);
    }
    choice = cache.choice;

    if (choice.encoding == SnapCoveConsoleEncoding::Utf16Console)
    {
        const HANDLE handle = snapCoveConsoleHandle(stream);
        if (handle != INVALID_HANDLE_VALUE)
        {
            std::fflush(stream);
            DWORD written = 0;
            const DWORD length = DWORD(text.size());
            if (::WriteConsoleW(handle, text.utf16(), length, &written, nullptr) &&
                written == length)
            {
                return;
            }
            if (written > 0)
            {
                return;
            }
        }
    }
    else if (choice.encoding == SnapCoveConsoleEncoding::CodePage)
    {
        const QByteArray encoded = snapCoveEncodeForCodePage(text, choice.codePage);
        if (!encoded.isEmpty())
        {
            std::fwrite(encoded.constData(), 1, size_t(encoded.size()), stream);
            std::fflush(stream);
            return;
        }
    }
#endif

    const QByteArray bytes = text.toUtf8();
    std::fwrite(bytes.constData(), 1, size_t(bytes.size()), stream);
    std::fflush(stream);
}

}

void SnapCoveConsole::writeStdout(const QString& text)
{
    snapCoveWriteToStream(stdout, text);
}

void SnapCoveConsole::writeStderr(const QString& text)
{
    snapCoveWriteToStream(stderr, text);
}

}
