// @Author      ：幸运锦鲤
// @Time        : 2026-11-12
// @version     : C++
// @Update time : 2026-12-23
// @Description : 崩溃捕获与崩溃日志处理实现

#include <snapcove/SnapCoveCrashHandler.h>

#include <QDateTime>
#include <QDir>
#include <QStringList>

#include <atomic>
#include <cstddef>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <exception>
#include <iterator>
#include <string>

#if defined(Q_OS_WIN)
#include <windows.h>
#else
#include <csignal>
#include <execinfo.h>
#include <fcntl.h>
#include <unistd.h>
#endif

namespace snapcove
{

namespace
{

#if defined(Q_OS_WIN)
std::wstring snapCoveCrashDirectoryNative;
#else
std::string snapCoveCrashDirectoryNative;
#endif
std::string snapCoveCrashVersionUtf8;
#if defined(Q_OS_WIN)
std::wstring snapCoveLastCrashPathNative;
#else
std::string snapCoveLastCrashPathNative;
#endif
bool snapCoveCrashInstalled = false;
std::atomic<bool> snapCoveCrashWriting{false};

#if defined(Q_OS_WIN)
LPTOP_LEVEL_EXCEPTION_FILTER snapCovePreviousFilter = nullptr;
#else
struct sigaction snapCovePreviousSigSegv{};
struct sigaction snapCovePreviousSigAbrt{};
struct sigaction snapCovePreviousSigFpe{};
struct sigaction snapCovePreviousSigIll{};
struct sigaction snapCovePreviousSigBus{};
#endif

std::terminate_handler snapCovePreviousTerminate = nullptr;

void snapCoveAppend(char* buffer, size_t capacity, size_t* used, const char* text)
{
    if (!buffer || !text || !used || *used >= capacity)
    {
        return;
    }
    const size_t remaining = capacity - *used;
    const size_t length = std::strlen(text);
    const size_t copy = length < remaining ? length : remaining - 1;
    std::memcpy(buffer + *used, text, copy);
    *used += copy;
    buffer[*used] = '\0';
}

void snapCoveAppendHex(char* buffer, size_t capacity, size_t* used, const char* label,
                       unsigned long long value)
{
    char line[96];
    std::snprintf(line, sizeof(line), "%s0x%llx\n", label, value);
    snapCoveAppend(buffer, capacity, used, line);
}

void snapCoveAppendDec(char* buffer, size_t capacity, size_t* used, const char* label,
                       long long value)
{
    char line[96];
    std::snprintf(line, sizeof(line), "%s%lld\n", label, value);
    snapCoveAppend(buffer, capacity, used, line);
}

constexpr unsigned snapCoveTraceCapacity = 32;
constexpr size_t snapCoveTraceLineSize = 192;
char snapCoveTraceRing[snapCoveTraceCapacity][snapCoveTraceLineSize] = {};
std::atomic<unsigned> snapCoveTraceWrites{0};

void snapCoveAppendTrace(char* buffer, size_t capacity, size_t* used)
{
    const unsigned total = snapCoveTraceWrites.load(std::memory_order_acquire);
    const unsigned count = total < snapCoveTraceCapacity ? total : snapCoveTraceCapacity;
    if (count == 0)
    {
        return;
    }
    snapCoveAppend(buffer, capacity, used, "trace:\n");
    for (unsigned index = 0; index < count; ++index)
    {
        const unsigned slot = (total - count + index) % snapCoveTraceCapacity;
        snapCoveAppend(buffer, capacity, used, "  ");
        snapCoveAppend(buffer, capacity, used, snapCoveTraceRing[slot]);
        snapCoveAppend(buffer, capacity, used, "\n");
    }
}

#if !defined(Q_OS_WIN)
void snapCoveAppendBackTrace(char* buffer, size_t capacity, size_t* used)
{
    void* frames[64] = {};
    const int count = ::backtrace(frames, int(std::size(frames)));
    if (count <= 0)
    {
        return;
    }
    snapCoveAppend(buffer, capacity, used, "backtrace:\n");
    for (int index = 0; index < count; ++index)
    {
        char line[96];
        std::snprintf(line, sizeof(line), "  #%d 0x%llx\n", index,
                      reinterpret_cast<unsigned long long>(frames[index]));
        snapCoveAppend(buffer, capacity, used, line);
    }
}
#endif

#if defined(Q_OS_WIN)
void snapCoveBuildCrashPath(wchar_t* pathBuffer, size_t capacity)
{
    SYSTEMTIME time{};
    GetLocalTime(&time);
    pathBuffer[capacity - 1] = L'\0';
    _snwprintf(pathBuffer, capacity - 1, L"%s\\crash-%04u%02u%02u-%02u%02u%02u-%03u.log",
               snapCoveCrashDirectoryNative.c_str(), unsigned(time.wYear), unsigned(time.wMonth),
               unsigned(time.wDay), unsigned(time.wHour), unsigned(time.wMinute),
               unsigned(time.wSecond), unsigned(time.wMilliseconds));
}
#endif

struct SnapCoveCrashScratch
{
    char* text = nullptr;
    size_t textCapacity = 0;
    void* path = nullptr;
    size_t pathCapacity = 0;
};

#if defined(Q_OS_WIN)
constexpr size_t snapCoveCrashPathBufferBytes = sizeof(wchar_t) * MAX_PATH * 2;
#else
constexpr size_t snapCoveCrashPathBufferBytes = 1024;
#endif
constexpr size_t snapCoveCrashScratchSize = 16384 + snapCoveCrashPathBufferBytes + 64;
char* snapCoveCrashScratch = nullptr;

void snapCoveWriteCrashFileWith(const char* payload, const SnapCoveCrashScratch& scratch)
{
    char* const text = scratch.text;
    const size_t textCapacity = scratch.textCapacity;
    if (!text || textCapacity == 0)
    {
        return;
    }
    size_t used = 0;
    snapCoveAppend(text, textCapacity, &used, "SnapCove crash report\nversion: ");
    snapCoveAppend(text, textCapacity, &used, snapCoveCrashVersionUtf8.c_str());
    snapCoveAppend(text, textCapacity, &used, "\ntime: ");

#if defined(Q_OS_WIN)
    SYSTEMTIME time{};
    GetLocalTime(&time);
    char stamp[64];
    std::snprintf(stamp, sizeof(stamp), "%04u-%02u-%02uT%02u:%02u:%02u.%03u\n",
                  unsigned(time.wYear), unsigned(time.wMonth), unsigned(time.wDay),
                  unsigned(time.wHour), unsigned(time.wMinute), unsigned(time.wSecond),
                  unsigned(time.wMilliseconds));
    snapCoveAppend(text, textCapacity, &used, stamp);
    snapCoveAppend(text, textCapacity, &used, payload);
    snapCoveAppendTrace(text, textCapacity, &used);
    snapCoveAppend(text, textCapacity, &used, "\n");

    wchar_t* const pathBuffer = static_cast<wchar_t*>(scratch.path);
    const size_t pathCapacity = scratch.pathCapacity / sizeof(wchar_t);
    if (!pathBuffer || pathCapacity == 0)
    {
        return;
    }
    snapCoveBuildCrashPath(pathBuffer, pathCapacity);
    HANDLE handle = CreateFileW(pathBuffer, GENERIC_WRITE, FILE_SHARE_READ, nullptr, CREATE_ALWAYS,
                                FILE_ATTRIBUTE_NORMAL, nullptr);
    if (handle != INVALID_HANDLE_VALUE)
    {
        DWORD written = 0;
        WriteFile(handle, text, DWORD(used), &written, nullptr);
        CloseHandle(handle);
        const size_t pathLength = std::wcslen(pathBuffer);
        const size_t copy = pathLength < snapCoveLastCrashPathNative.capacity()
                                ? pathLength
                                : snapCoveLastCrashPathNative.capacity();
        snapCoveLastCrashPathNative.assign(pathBuffer, pathBuffer + copy);
    }
#else
    char stamp[64];
    std::time_t now = std::time(nullptr);
    std::tm local{};
    gmtime_r(&now, &local);
    std::strftime(stamp, sizeof(stamp), "%Y-%m-%dT%H:%M:%SZ\n", &local);
    snapCoveAppend(text, textCapacity, &used, stamp);
    snapCoveAppend(text, textCapacity, &used, payload);
    snapCoveAppendTrace(text, textCapacity, &used);
    snapCoveAppend(text, textCapacity, &used, "\n");

    char* const pathBuffer = static_cast<char*>(scratch.path);
    const size_t pathCapacity = scratch.pathCapacity;
    if (!pathBuffer || pathCapacity == 0)
    {
        return;
    }
    std::snprintf(pathBuffer, pathCapacity, "%s/crash-%ld.log",
                  snapCoveCrashDirectoryNative.c_str(), static_cast<long>(now));
    const int fd = ::open(pathBuffer, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (fd >= 0)
    {
        const ssize_t ignored = ::write(fd, text, used);
        Q_UNUSED(ignored)
        ::close(fd);
        const size_t pathLength = std::strlen(pathBuffer);
        const size_t copy = pathLength < snapCoveLastCrashPathNative.capacity()
                                ? pathLength
                                : snapCoveLastCrashPathNative.capacity();
        snapCoveLastCrashPathNative.assign(pathBuffer, pathBuffer + copy);
    }
#endif
}

void snapCoveWriteCrashFile(const char* payload)
{
    bool expected = false;
    if (snapCoveCrashDirectoryNative.empty() ||
        !snapCoveCrashWriting.compare_exchange_strong(expected, true, std::memory_order_acq_rel))
    {
        return;
    }

    char text[16384];
#if defined(Q_OS_WIN)
    wchar_t pathBuffer[MAX_PATH * 2];
    SnapCoveCrashScratch scratch{text, sizeof(text), pathBuffer, sizeof(pathBuffer)};
#else
    char pathBuffer[1024];
    SnapCoveCrashScratch scratch{text, sizeof(text), pathBuffer, sizeof(pathBuffer)};
#endif
    snapCoveWriteCrashFileWith(payload, scratch);
    snapCoveCrashWriting.store(false, std::memory_order_release);
}

#ifdef Q_OS_WIN
void snapCoveWriteCrashFileScratch(const char* payload)
{
    bool expected = false;
    if (!snapCoveCrashScratch ||
        !snapCoveCrashWriting.compare_exchange_strong(expected, true, std::memory_order_acq_rel))
    {
        return;
    }
    char* const base = snapCoveCrashScratch;
    char* const text = base;
    uintptr_t pathAddress = reinterpret_cast<uintptr_t>(base) + 16384;
    pathAddress = (pathAddress + 7u) & ~uintptr_t(7u);
    void* const path = reinterpret_cast<void*>(pathAddress);
    const size_t pathCapacity =
        snapCoveCrashScratchSize - size_t(pathAddress - reinterpret_cast<uintptr_t>(base));
    SnapCoveCrashScratch scratch{text, 16384, path, pathCapacity};
    snapCoveWriteCrashFileWith(payload, scratch);
    snapCoveCrashWriting.store(false, std::memory_order_release);
}
#endif

void snapCoveTerminateHandler()
{
    snapCoveWriteCrashFile("kind: std::terminate\n");
    if (snapCovePreviousTerminate)
    {
        snapCovePreviousTerminate();
    }
    else
    {
        std::abort();
    }
}

#if defined(Q_OS_WIN)
bool snapCoveResolveModule(void* address, char* nameOut, size_t nameCapacity,
                           unsigned long long* offsetOut)
{
    if (!address || !nameOut || nameCapacity == 0)
    {
        return false;
    }
    MEMORY_BASIC_INFORMATION info{};
    if (VirtualQuery(address, &info, sizeof(info)) != sizeof(info) || info.Type != MEM_IMAGE ||
        !info.AllocationBase)
    {
        return false;
    }
    wchar_t modulePath[MAX_PATH] = {};
    if (GetModuleFileNameW(static_cast<HMODULE>(info.AllocationBase), modulePath,
                           DWORD(std::size(modulePath))) == 0)
    {
        return false;
    }
    const wchar_t* baseName = modulePath;
    for (const wchar_t* cursor = modulePath; *cursor; ++cursor)
    {
        if (*cursor == L'\\' || *cursor == L'/')
        {
            baseName = cursor + 1;
        }
    }
    const int converted =
        WideCharToMultiByte(CP_UTF8, 0, baseName, -1, nameOut, int(nameCapacity), nullptr, nullptr);
    if (converted <= 0)
    {
        return false;
    }
    if (offsetOut)
    {
        *offsetOut = reinterpret_cast<unsigned long long>(address) -
                     reinterpret_cast<unsigned long long>(info.AllocationBase);
    }
    return true;
}

void snapCoveAppendBackTrace(char* payload, size_t capacity, size_t* used)
{
    void* frames[48] = {};
    const USHORT count = CaptureStackBackTrace(1, USHORT(std::size(frames)), frames, nullptr);
    if (count == 0)
    {
        return;
    }
    snapCoveAppend(payload, capacity, used, "backtrace:\n");
    for (USHORT index = 0; index < count; ++index)
    {
        char line[512];
        char moduleName[MAX_PATH] = {};
        unsigned long long moduleOffset = 0;
        if (snapCoveResolveModule(frames[index], moduleName, std::size(moduleName), &moduleOffset))
        {
            std::snprintf(line, sizeof(line), "  #%u 0x%llx %s+0x%llx\n", unsigned(index),
                          reinterpret_cast<unsigned long long>(frames[index]), moduleName,
                          moduleOffset);
        }
        else
        {
            std::snprintf(line, sizeof(line), "  #%u 0x%llx\n", unsigned(index),
                          reinterpret_cast<unsigned long long>(frames[index]));
        }
        snapCoveAppend(payload, capacity, used, line);
    }
}

LONG WINAPI snapCoveUnhandledExceptionFilter(EXCEPTION_POINTERS* info)
{
    const bool stackOverflow = info && info->ExceptionRecord &&
                               info->ExceptionRecord->ExceptionCode == EXCEPTION_STACK_OVERFLOW;
    if (stackOverflow)
    {
        snapCoveWriteCrashFileScratch("kind: unhandled_exception\nnote: stack "
                                      "overflow, backtrace omitted\n");
        if (snapCovePreviousFilter)
        {
            return snapCovePreviousFilter(info);
        }
        return EXCEPTION_CONTINUE_SEARCH;
    }

    char payload[16384];
    size_t used = 0;
    snapCoveAppend(payload, sizeof(payload), &used, "kind: unhandled_exception\n");
    if (info && info->ExceptionRecord)
    {
        snapCoveAppendHex(payload, sizeof(payload), &used, "exceptionCode: ",
                          static_cast<unsigned long long>(info->ExceptionRecord->ExceptionCode));
        snapCoveAppendHex(
            payload, sizeof(payload), &used, "address: ",
            reinterpret_cast<unsigned long long>(info->ExceptionRecord->ExceptionAddress));
    }
    snapCoveAppendBackTrace(payload, sizeof(payload), &used);
    snapCoveWriteCrashFile(payload);
    if (snapCovePreviousFilter)
    {
        return snapCovePreviousFilter(info);
    }
    return EXCEPTION_CONTINUE_SEARCH;
}
#else
void snapCoveSignalHandler(int signalNumber, siginfo_t* info, void* context)
{
    char payload[8192];
    size_t used = 0;
    snapCoveAppend(payload, sizeof(payload), &used, "kind: signal\nsignal: ");
    snapCoveAppendDec(payload, sizeof(payload), &used, "", signalNumber);
    const char* signalName = "unknown";
    switch (signalNumber)
    {
    case SIGSEGV:
        signalName = "SIGSEGV";
        break;
    case SIGABRT:
        signalName = "SIGABRT";
        break;
    case SIGFPE:
        signalName = "SIGFPE";
        break;
    case SIGILL:
        signalName = "SIGILL";
        break;
    case SIGBUS:
        signalName = "SIGBUS";
        break;
    default:
        break;
    }
    snapCoveAppend(payload, sizeof(payload), &used, "signalName: ");
    snapCoveAppend(payload, sizeof(payload), &used, signalName);
    snapCoveAppend(payload, sizeof(payload), &used, "\n");
    if (info)
    {
        snapCoveAppendHex(payload, sizeof(payload), &used,
                          "address: ", reinterpret_cast<unsigned long long>(info->si_addr));
    }
    Q_UNUSED(context)
    snapCoveAppendBackTrace(payload, sizeof(payload), &used);
    snapCoveWriteCrashFile(payload);

    if (signalNumber == SIGSEGV)
    {
        sigaction(SIGSEGV, &snapCovePreviousSigSegv, nullptr);
    }
    else if (signalNumber == SIGABRT)
    {
        sigaction(SIGABRT, &snapCovePreviousSigAbrt, nullptr);
    }
    else if (signalNumber == SIGFPE)
    {
        sigaction(SIGFPE, &snapCovePreviousSigFpe, nullptr);
    }
    else if (signalNumber == SIGILL)
    {
        sigaction(SIGILL, &snapCovePreviousSigIll, nullptr);
    }
    else if (signalNumber == SIGBUS)
    {
        sigaction(SIGBUS, &snapCovePreviousSigBus, nullptr);
    }
    ::raise(signalNumber);
}
#endif

}

bool SnapCoveCrashHandler::install(const QString& logDirectory, const QString& appVersion,
                                   QString* error)
{
    if (snapCoveCrashInstalled)
    {
        return true;
    }
    if (logDirectory.trimmed().isEmpty())
    {
        if (error)
        {
            *error = QStringLiteral("崩溃日志目录为空");
        }
        return false;
    }
    if (!QDir().mkpath(logDirectory))
    {
        if (error)
        {
            *error = QStringLiteral("无法创建崩溃日志目录: %1").arg(logDirectory);
        }
        return false;
    }

#if defined(Q_OS_WIN)
    snapCoveCrashDirectoryNative = QDir::cleanPath(logDirectory).toStdWString();
#else
    snapCoveCrashDirectoryNative = QDir::cleanPath(logDirectory).toStdString();
#endif
    snapCoveCrashVersionUtf8 = appVersion.toUtf8().toStdString();
    snapCoveLastCrashPathNative.clear();
#if defined(Q_OS_WIN)
    snapCoveLastCrashPathNative.reserve(MAX_PATH * 2);
#else
    snapCoveLastCrashPathNative.reserve(1024);
#endif

    if (!snapCoveCrashScratch)
    {
        snapCoveCrashScratch = static_cast<char*>(std::malloc(snapCoveCrashScratchSize));
        if (snapCoveCrashScratch)
        {
            snapCoveCrashScratch[0] = '\0';
        }
    }

#if defined(Q_OS_WIN)
    snapCovePreviousFilter = SetUnhandledExceptionFilter(snapCoveUnhandledExceptionFilter);
#else
    struct sigaction action{};
    action.sa_sigaction = snapCoveSignalHandler;
    action.sa_flags = SA_SIGINFO;
    sigemptyset(&action.sa_mask);
    sigaction(SIGSEGV, &action, &snapCovePreviousSigSegv);
    sigaction(SIGABRT, &action, &snapCovePreviousSigAbrt);
    sigaction(SIGFPE, &action, &snapCovePreviousSigFpe);
    sigaction(SIGILL, &action, &snapCovePreviousSigIll);
    sigaction(SIGBUS, &action, &snapCovePreviousSigBus);
#endif

    snapCovePreviousTerminate = std::set_terminate(snapCoveTerminateHandler);
    snapCoveCrashInstalled = true;
    return true;
}

void SnapCoveCrashHandler::recordTrace(const char* line)
{
    if (!line || !*line)
    {
        return;
    }
    const unsigned index = snapCoveTraceWrites.fetch_add(1, std::memory_order_acq_rel);
    char* slot = snapCoveTraceRing[index % snapCoveTraceCapacity];
    const size_t length = std::strlen(line);
    const size_t copy = length < snapCoveTraceLineSize - 1 ? length : snapCoveTraceLineSize - 1;
    std::memcpy(slot, line, copy);
    slot[copy] = '\0';
}

void SnapCoveCrashHandler::uninstall()
{
    if (!snapCoveCrashInstalled)
    {
        return;
    }
#if defined(Q_OS_WIN)
    SetUnhandledExceptionFilter(snapCovePreviousFilter);
    snapCovePreviousFilter = nullptr;
#else
    sigaction(SIGSEGV, &snapCovePreviousSigSegv, nullptr);
    sigaction(SIGABRT, &snapCovePreviousSigAbrt, nullptr);
    sigaction(SIGFPE, &snapCovePreviousSigFpe, nullptr);
    sigaction(SIGILL, &snapCovePreviousSigIll, nullptr);
    sigaction(SIGBUS, &snapCovePreviousSigBus, nullptr);
#endif
    std::set_terminate(snapCovePreviousTerminate);
    snapCovePreviousTerminate = nullptr;
    snapCoveCrashInstalled = false;
    snapCoveCrashWriting.store(false, std::memory_order_release);
}

QStringList SnapCoveCrashHandler::crashFiles()
{
    QStringList files;
    if (snapCoveCrashDirectoryNative.empty())
    {
        return files;
    }
#if defined(Q_OS_WIN)
    const QString directory = QString::fromStdWString(snapCoveCrashDirectoryNative);
#else
    const QString directory = QString::fromStdString(snapCoveCrashDirectoryNative);
#endif
    const QStringList entries =
        QDir(directory).entryList({QStringLiteral("crash-*.log")}, QDir::Files, QDir::Time);
    for (const QString& entry : entries)
    {
        files.append(QDir(directory).filePath(entry));
    }
    return files;
}

QString SnapCoveCrashHandler::lastCrashFile()
{
    if (!snapCoveLastCrashPathNative.empty())
    {
#if defined(Q_OS_WIN)
        return QString::fromStdWString(snapCoveLastCrashPathNative);
#else
        return QString::fromStdString(snapCoveLastCrashPathNative);
#endif
    }
    const QStringList files = crashFiles();
    return files.isEmpty() ? QString() : files.first();
}

}
