// @Author      ：幸运锦鲤
// @Time        : 2026-11-12
// @version     : C++
// @Update time : 2026-12-23
// @Description : 应用数据与配置路径管理实现

#include <snapcove/SnapCoveAppPaths.h>

#include <QDir>
#include <QStandardPaths>

namespace
{

bool snapCovePathsInitialized = false;
QString snapCoveDataDir;
QString snapCoveConfigDir;
QString snapCoveHistoryDir;
QString snapCoveLogDir;
QString snapCovePluginDir;
QString snapCoveCacheDir;

QString snapCoveDefaultDataRoot()
{
#if defined(Q_OS_WIN)
    const QString roaming = qEnvironmentVariable("APPDATA");
    if (!roaming.isEmpty())
    {
        return QDir::cleanPath(roaming + QStringLiteral("/SnapCove"));
    }
    return QDir::cleanPath(QStandardPaths::writableLocation(QStandardPaths::AppDataLocation));
#elif defined(Q_OS_MACOS)
    return QDir::cleanPath(QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) +
                           QStringLiteral("/SnapCove"));
#else
    return QDir::cleanPath(QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) +
                           QStringLiteral("/SnapCove"));
#endif
}

}

namespace snapcove
{

bool SnapCoveAppPaths::initialize(QString* error)
{
    if (snapCovePathsInitialized)
    {
        return true;
    }

    const QString root = snapCoveDefaultDataRoot();
    if (root.isEmpty())
    {
        if (error)
        {
            *error = QStringLiteral("无法确定 SnapCove 数据目录");
        }
        return false;
    }

    QDir rootDir(root);
    const QStringList directories = {
        QStringLiteral("config"),         QStringLiteral("history"),
        QStringLiteral("history/images"), QStringLiteral("history/thumbs"),
        QStringLiteral("logs"),           QStringLiteral("plugins"),
        QStringLiteral("cache"),
    };

    for (const QString& subDirectory : directories)
    {
        if (!rootDir.mkpath(subDirectory))
        {
            if (error)
            {
                *error = QStringLiteral("无法创建数据目录: %1").arg(rootDir.filePath(subDirectory));
            }
            return false;
        }
    }

    snapCoveDataDir = root;
    snapCoveConfigDir = rootDir.filePath(QStringLiteral("config"));
    snapCoveHistoryDir = rootDir.filePath(QStringLiteral("history"));
    snapCoveLogDir = rootDir.filePath(QStringLiteral("logs"));
    snapCovePluginDir = rootDir.filePath(QStringLiteral("plugins"));
    snapCoveCacheDir = rootDir.filePath(QStringLiteral("cache"));
    snapCovePathsInitialized = true;
    return true;
}

bool SnapCoveAppPaths::isInitialized()
{
    return snapCovePathsInitialized;
}

QString SnapCoveAppPaths::dataDir()
{
    return snapCoveDataDir;
}

QString SnapCoveAppPaths::configDir()
{
    return snapCoveConfigDir;
}

QString SnapCoveAppPaths::historyDir()
{
    return snapCoveHistoryDir;
}

QString SnapCoveAppPaths::logDir()
{
    return snapCoveLogDir;
}

QString SnapCoveAppPaths::pluginDir()
{
    return snapCovePluginDir;
}

QString SnapCoveAppPaths::cacheDir()
{
    return snapCoveCacheDir;
}

QString SnapCoveAppPaths::configFilePath()
{
    return QDir(snapCoveConfigDir).filePath(QStringLiteral("config.json"));
}

QString SnapCoveAppPaths::configBackupFilePath()
{
    return QDir(snapCoveConfigDir).filePath(QStringLiteral("config.backup.json"));
}

QString SnapCoveAppPaths::pluginStateFilePath()
{
    return QDir(snapCoveConfigDir).filePath(QStringLiteral("plugins.json"));
}

QString SnapCoveAppPaths::windowStateFilePath()
{
    return QDir(snapCoveConfigDir).filePath(QStringLiteral("window-state.json"));
}

}
