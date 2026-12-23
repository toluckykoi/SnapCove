// @Author      ：幸运锦鲤
// @Time        : 2026-11-12
// @version     : C++
// @Update time : 2026-12-23
// @Description : 运行时诊断信息采集实现

#include <snapcove/SnapCoveDiagnostics.h>

#include <snapcove/SnapCoveAppPaths.h>
#include <snapcove/SnapCoveLog.h>

#include <QDateTime>
#include <QDir>
#include <QFileInfo>
#include <QJsonDocument>
#include <QLocale>
#include <QSaveFile>
#include <QSysInfo>

#include <cstdio>

namespace snapcove
{

namespace
{

QString snapCoveBoolText(bool value)
{
    return value ? QStringLiteral("true") : QStringLiteral("false");
}

}

QJsonObject SnapCoveDiagnostics::collect(const QString& appVersion, const QJsonObject& extra)
{
    QJsonObject root;
    root.insert(QStringLiteral("generatedAt"), QDateTime::currentDateTime().toString(Qt::ISODate));
    root.insert(QStringLiteral("appVersion"), appVersion);
    root.insert(QStringLiteral("qtVersion"), QString::fromLatin1(qVersion()));

    QJsonObject system;
    system.insert(QStringLiteral("product"), QSysInfo::prettyProductName());
    system.insert(QStringLiteral("kernel"), QSysInfo::kernelType());
    system.insert(QStringLiteral("kernelVersion"), QSysInfo::kernelVersion());
    system.insert(QStringLiteral("architecture"), QSysInfo::currentCpuArchitecture());
    system.insert(QStringLiteral("buildArchitecture"), QSysInfo::buildCpuArchitecture());
    system.insert(QStringLiteral("pointerBits"),
                  QString::number(static_cast<int>(sizeof(void*) * 8)));
    system.insert(QStringLiteral("locale"), QLocale::system().name());
    system.insert(QStringLiteral("timeZone"), QDateTime::currentDateTime().timeZoneAbbreviation());
    root.insert(QStringLiteral("system"), system);

    QJsonObject paths;
    paths.insert(QStringLiteral("initialized"),
                 snapCoveBoolText(SnapCoveAppPaths::isInitialized()));
    if (SnapCoveAppPaths::isInitialized())
    {
        paths.insert(QStringLiteral("data"), SnapCoveAppPaths::dataDir());
        paths.insert(QStringLiteral("config"), SnapCoveAppPaths::configDir());
        paths.insert(QStringLiteral("history"), SnapCoveAppPaths::historyDir());
        paths.insert(QStringLiteral("logs"), SnapCoveAppPaths::logDir());
        paths.insert(QStringLiteral("plugins"), SnapCoveAppPaths::pluginDir());
        paths.insert(QStringLiteral("cache"), SnapCoveAppPaths::cacheDir());
        paths.insert(QStringLiteral("configFile"), SnapCoveAppPaths::configFilePath());
        paths.insert(QStringLiteral("configFileExists"),
                     snapCoveBoolText(QFileInfo::exists(SnapCoveAppPaths::configFilePath())));
        paths.insert(QStringLiteral("logFile"), SnapCoveLog::logFilePath());
    }
    root.insert(QStringLiteral("paths"), paths);

    for (auto it = extra.constBegin(); it != extra.constEnd(); ++it)
    {
        root.insert(it.key(), it.value());
    }
    return root;
}

bool SnapCoveDiagnostics::writeReport(const QString& directory, const QString& appVersion,
                                      const QJsonObject& extra, QString* reportPath, QString* error)
{
    if (reportPath)
    {
        reportPath->clear();
    }
    if (directory.trimmed().isEmpty())
    {
        if (error)
        {
            *error = QStringLiteral("诊断报告目录为空");
        }
        return false;
    }
    if (!QDir().mkpath(directory))
    {
        if (error)
        {
            *error = QStringLiteral("无法创建诊断报告目录: %1").arg(directory);
        }
        return false;
    }

    const QString fileName =
        QStringLiteral("snapcove-diagnostics-%1.json")
            .arg(QDateTime::currentDateTime().toString(QStringLiteral("yyyyMMdd-HHmmss")));
    const QString path = QDir(directory).filePath(fileName);

    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly))
    {
        if (error)
        {
            *error = QStringLiteral("无法写入诊断报告: %1").arg(path);
        }
        return false;
    }
    const QByteArray payload =
        QJsonDocument(collect(appVersion, extra)).toJson(QJsonDocument::Indented);
    if (file.write(payload) != payload.size())
    {
        file.cancelWriting();
        if (error)
        {
            *error = QStringLiteral("诊断报告写入失败: %1").arg(path);
        }
        return false;
    }
    if (!file.commit())
    {
        if (error)
        {
            *error = QStringLiteral("诊断报告保存失败: %1").arg(path);
        }
        return false;
    }

    if (reportPath)
    {
        *reportPath = path;
    }
    return true;
}

}
