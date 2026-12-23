// @Author      ：幸运锦鲤
// @Time        : 2026-12-03
// @version     : C++
// @Update time : 2026-12-23
// @Description : 开机自启管理实现

#include <snapcove/SnapCoveAutostartService.h>

#include <snapcove/SnapCoveLog.h>

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QProcess>
#include <QStandardPaths>

#if defined(Q_OS_WIN)
#include <windows.h>
#elif defined(Q_OS_MACOS)
#include <unistd.h>
#elif defined(Q_OS_LINUX)
#endif

namespace snapcove
{

namespace
{

QString snapCoveAutostartExecutablePath()
{
    return QCoreApplication::applicationFilePath();
}

#if defined(Q_OS_WIN)
QString snapCoveQuotedExecutablePath()
{
    const QString path = snapCoveAutostartExecutablePath();
    if (path.isEmpty())
    {
        return path;
    }
    return QStringLiteral("\"%1\"").arg(path);
}
#endif

}

SnapCoveAutostartService::SnapCoveAutostartService() = default;

SnapCoveAutostartService::~SnapCoveAutostartService() = default;

bool SnapCoveAutostartService::setEnabled(bool enabled, QString* error)
{
    if (enabled)
    {
        return snapCoveEnable(error);
    }
    return snapCoveDisable(error);
}

bool SnapCoveAutostartService::isEnabled() const
{
    return snapCoveIsEnabled();
}

#if defined(Q_OS_WIN)

namespace
{

constexpr const wchar_t* snapCoveRunKeyPath = L"Software\\Microsoft\\Windows\\CurrentVersion\\Run";
constexpr const wchar_t* snapCoveRunValueName = L"SnapCove";

QString snapCoveRegistryString(const wchar_t* buffer, DWORD size)
{
    if (size == 0 || size > 16384)
    {
        return {};
    }
    int length = static_cast<int>(size / sizeof(wchar_t));
    if (length > 0 && buffer[length - 1] == L'\0')
    {
        --length;
    }
    return QString::fromWCharArray(buffer, length);
}

}

bool SnapCoveAutostartService::snapCoveEnable(QString* error)
{
    const QString command = snapCoveQuotedExecutablePath();
    if (command.isEmpty())
    {
        if (error)
        {
            *error = QStringLiteral("无法获取应用程序可执行文件路径");
        }
        return false;
    }

    HKEY runKey = nullptr;
    const LONG openResult =
        RegOpenKeyExW(HKEY_CURRENT_USER, snapCoveRunKeyPath, 0, KEY_SET_VALUE, &runKey);
    if (openResult != ERROR_SUCCESS)
    {
        if (error)
        {
            *error = QStringLiteral("无法打开开机启动注册表项，错误码: %1").arg(openResult);
        }
        return false;
    }

    const wchar_t* commandData = reinterpret_cast<const wchar_t*>(command.utf16());
    const LONG setResult = RegSetValueExW(
        runKey, snapCoveRunValueName, 0, REG_SZ, reinterpret_cast<const BYTE*>(commandData),
        static_cast<DWORD>((command.size() + 1) * sizeof(wchar_t)));
    RegCloseKey(runKey);

    if (setResult != ERROR_SUCCESS)
    {
        if (error)
        {
            *error = QStringLiteral("写入开机启动注册表项失败，错误码: %1").arg(setResult);
        }
        return false;
    }
    return true;
}

bool SnapCoveAutostartService::snapCoveDisable(QString* error)
{
    HKEY runKey = nullptr;
    const LONG openResult =
        RegOpenKeyExW(HKEY_CURRENT_USER, snapCoveRunKeyPath, 0, KEY_SET_VALUE, &runKey);
    if (openResult != ERROR_SUCCESS)
    {
        if (error)
        {
            *error = QStringLiteral("无法打开开机启动注册表项，错误码: %1").arg(openResult);
        }
        return false;
    }

    const LONG deleteResult = RegDeleteValueW(runKey, snapCoveRunValueName);
    RegCloseKey(runKey);

    if (deleteResult != ERROR_SUCCESS && deleteResult != ERROR_FILE_NOT_FOUND)
    {
        if (error)
        {
            *error = QStringLiteral("删除开机启动注册表项失败，错误码: %1").arg(deleteResult);
        }
        return false;
    }
    return true;
}

bool SnapCoveAutostartService::snapCoveIsEnabled() const
{
    const QString expected = snapCoveQuotedExecutablePath();
    if (expected.isEmpty())
    {
        return false;
    }

    HKEY runKey = nullptr;
    const LONG openResult =
        RegOpenKeyExW(HKEY_CURRENT_USER, snapCoveRunKeyPath, 0, KEY_QUERY_VALUE, &runKey);
    if (openResult != ERROR_SUCCESS)
    {
        return false;
    }

    wchar_t buffer[16384] = {0};
    DWORD size = 0;
    const LONG queryResult = RegQueryValueExW(runKey, snapCoveRunValueName, nullptr, nullptr,
                                              reinterpret_cast<BYTE*>(buffer), &size);
    RegCloseKey(runKey);

    if (queryResult != ERROR_SUCCESS)
    {
        return false;
    }
    return snapCoveRegistryString(buffer, size).compare(expected, Qt::CaseInsensitive) == 0;
}

#elif defined(Q_OS_MACOS)

namespace
{

const QString snapCoveLaunchAgentName = QStringLiteral("com.snapcove.app");

QString snapCoveLaunchAgentPath()
{
    return QDir::homePath() + QStringLiteral("/Library/LaunchAgents/") + snapCoveLaunchAgentName +
           QStringLiteral(".plist");
}

QString snapCoveLaunchAgentContent()
{
    const QString executable = snapCoveAutostartExecutablePath();
    return QStringLiteral("<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
                          "<!DOCTYPE plist PUBLIC \"-//Apple//DTD PLIST 1.0//EN\" "
                          "\"http://www.apple.com/DTDs/PropertyList-1.0.dtd\">\n"
                          "<plist version=\"1.0\">\n"
                          "<dict>\n"
                          "    <key>Label</key>\n"
                          "    <string>%1</string>\n"
                          "    <key>ProgramArguments</key>\n"
                          "    <array>\n"
                          "        <string>%2</string>\n"
                          "    </array>\n"
                          "    <key>RunAtLoad</key>\n"
                          "    <true/>\n"
                          "</dict>\n"
                          "</plist>\n")
        .arg(snapCoveLaunchAgentName, executable);
}

QString snapCoveLaunchctlDomain()
{
    return QStringLiteral("gui/%1").arg(geteuid());
}

bool snapCoveRunLaunchctl(const QStringList& arguments, bool* failed, QString* error)
{
    QProcess process;
    process.start(QStringLiteral("launchctl"), arguments);
    if (!process.waitForFinished(5000))
    {
        if (error)
        {
            *error = QStringLiteral("launchctl 执行超时: %1").arg(arguments.join(QLatin1Char(' ')));
        }
        if (failed)
        {
            *failed = true;
        }
        return false;
    }
    if (process.exitCode() != 0)
    {
        if (error)
        {
            *error = QStringLiteral("launchctl 执行失败: %1\n%2")
                         .arg(arguments.join(QLatin1Char(' ')),
                              QString::fromLocal8Bit(process.readAllStandardError()).trimmed());
        }
        if (failed)
        {
            *failed = true;
        }
        return false;
    }
    if (failed)
    {
        *failed = false;
    }
    return true;
}

}

bool SnapCoveAutostartService::snapCoveEnable(QString* error)
{
    const QString executable = snapCoveAutostartExecutablePath();
    if (executable.isEmpty())
    {
        if (error)
        {
            *error = QStringLiteral("无法获取应用程序可执行文件路径");
        }
        return false;
    }

    const QString plistPath = snapCoveLaunchAgentPath();
    const QDir launchAgentsDir(QFileInfo(plistPath).absolutePath());
    if (!launchAgentsDir.mkpath(QStringLiteral(".")))
    {
        if (error)
        {
            *error = QStringLiteral("无法创建 LaunchAgents 目录: %1").arg(plistPath);
        }
        return false;
    }

    QFile file(plistPath);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate))
    {
        if (error)
        {
            *error = QStringLiteral("无法写入 LaunchAgent 描述文件: %1").arg(plistPath);
        }
        return false;
    }
    file.write(snapCoveLaunchAgentContent().toUtf8());
    file.close();

    bool launchFailed = false;
    QString launchError;
    const QString domain = snapCoveLaunchctlDomain();
    if (!snapCoveRunLaunchctl({QStringLiteral("bootstrap"), domain, plistPath}, &launchFailed,
                              &launchError) &&
        launchFailed)
    {
        if (!snapCoveRunLaunchctl({QStringLiteral("load"), QStringLiteral("-w"), plistPath},
                                  &launchFailed, &launchError) &&
            launchFailed)
        {
            SNAPCOVE_LOG_WARN(logcategory::Platform,
                              QStringLiteral("launchctl 加载 LaunchAgent 失败（描述文件已写入，"
                                             "将在下次登录时生效）: %1")
                                  .arg(launchError));
        }
    }
    return true;
}

bool SnapCoveAutostartService::snapCoveDisable(QString* error)
{
    const QString plistPath = snapCoveLaunchAgentPath();
    if (!QFile::exists(plistPath))
    {
        return true;
    }

    const QString domain = snapCoveLaunchctlDomain();
    bool launchFailed = false;
    QString launchError;
    snapCoveRunLaunchctl(
        {QStringLiteral("bootout"), domain + QLatin1Char('/') + snapCoveLaunchAgentName},
        &launchFailed, &launchError);
    if (launchFailed)
    {
        snapCoveRunLaunchctl({QStringLiteral("unload"), QStringLiteral("-w"), plistPath},
                             &launchFailed, &launchError);
    }
    if (launchFailed)
    {
        SNAPCOVE_LOG_WARN(
            logcategory::Platform,
            QStringLiteral("卸载 LaunchAgent 失败，继续删除描述文件: %1").arg(launchError));
    }

    if (!QFile::remove(plistPath))
    {
        if (error)
        {
            *error = QStringLiteral("无法删除 LaunchAgent 描述文件: %1").arg(plistPath);
        }
        return false;
    }
    return true;
}

bool SnapCoveAutostartService::snapCoveIsEnabled() const
{
    return QFile::exists(snapCoveLaunchAgentPath());
}

#elif defined(Q_OS_LINUX)

namespace
{

QString snapCoveDesktopEntryPath()
{
    return QStandardPaths::writableLocation(QStandardPaths::ConfigLocation) +
           QStringLiteral("/autostart/snapcove.desktop");
}

QString snapCoveDesktopEntryContent()
{
    const QString executable = snapCoveAutostartExecutablePath();
    const QString quotedExecutable = executable.contains(QLatin1Char(' '))
                                         ? QStringLiteral("\"%1\"").arg(executable)
                                         : executable;
    return QStringLiteral("[Desktop Entry]\n"
                          "Type=Application\n"
                          "Name=SnapCove\n"
                          "Comment=SnapCove screenshot tool\n"
                          "Exec=%1\n"
                          "Terminal=false\n"
                          "X-GNOME-Autostart-enabled=true\n")
        .arg(quotedExecutable);
}

}

bool SnapCoveAutostartService::snapCoveEnable(QString* error)
{
    const QString executable = snapCoveAutostartExecutablePath();
    if (executable.isEmpty())
    {
        if (error)
        {
            *error = QStringLiteral("无法获取应用程序可执行文件路径");
        }
        return false;
    }

    const QString entryPath = snapCoveDesktopEntryPath();
    const QDir autostartDir(QFileInfo(entryPath).absolutePath());
    if (!autostartDir.mkpath(QStringLiteral(".")))
    {
        if (error)
        {
            *error = QStringLiteral("无法创建自动启动目录: %1").arg(entryPath);
        }
        return false;
    }

    QFile file(entryPath);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate))
    {
        if (error)
        {
            *error = QStringLiteral("无法写入自动启动描述文件: %1").arg(entryPath);
        }
        return false;
    }
    file.write(snapCoveDesktopEntryContent().toUtf8());
    return true;
}

bool SnapCoveAutostartService::snapCoveDisable(QString* error)
{
    const QString entryPath = snapCoveDesktopEntryPath();
    if (!QFile::exists(entryPath))
    {
        return true;
    }
    if (!QFile::remove(entryPath))
    {
        if (error)
        {
            *error = QStringLiteral("无法删除自动启动描述文件: %1").arg(entryPath);
        }
        return false;
    }
    return true;
}

bool SnapCoveAutostartService::snapCoveIsEnabled() const
{
    return QFile::exists(snapCoveDesktopEntryPath());
}

#else

bool SnapCoveAutostartService::snapCoveEnable(QString* error)
{
    Q_UNUSED(error)
    return false;
}

bool SnapCoveAutostartService::snapCoveDisable(QString* error)
{
    Q_UNUSED(error)
    return false;
}

bool SnapCoveAutostartService::snapCoveIsEnabled() const
{
    return false;
}

#endif

}
