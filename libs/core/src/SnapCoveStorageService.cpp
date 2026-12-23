// @Author      ：幸运锦鲤
// @Time        : 2026-11-12
// @version     : C++
// @Update time : 2026-12-23
// @Description : 存储服务实现

#include <snapcove/SnapCoveStorageService.h>

#include <snapcove/SnapCoveLog.h>

#include <QDir>
#include <QUuid>

#include <utility>

namespace snapcove
{

SnapCoveStorageService::SnapCoveStorageService(QString appDataDir, QString appCacheDir)
    : snapCoveAppDataDir_(std::move(appDataDir)), snapCoveAppCacheDir_(std::move(appCacheDir))
{
}

QString SnapCoveStorageService::appDataDir() const
{
    return snapCoveAppDataDir_;
}

QString SnapCoveStorageService::appCacheDir() const
{
    return snapCoveAppCacheDir_;
}

QString SnapCoveStorageService::pluginDataDir(const QString& pluginId)
{
    const QString safeId = sanitizedPluginId(pluginId);
    const QString path =
        QDir(snapCoveAppDataDir_).filePath(QStringLiteral("plugins/%1").arg(safeId));
    if (!QDir().mkpath(path))
    {
        SNAPCOVE_LOG_ERROR(logcategory::Storage,
                           QStringLiteral("无法创建插件数据目录: %1").arg(path));
        return {};
    }
    return path;
}

QString SnapCoveStorageService::sanitizedPluginId(const QString& pluginId)
{
    QString result;
    result.reserve(qMin(pluginId.size(), 128));
    for (const QChar ch : pluginId)
    {
        if (ch.isLetterOrNumber() || ch == QLatin1Char('.') || ch == QLatin1Char('_') ||
            ch == QLatin1Char('-'))
        {
            result.append(ch);
        }
        else
        {
            result.append(QLatin1Char('_'));
        }
        if (result.size() >= 128)
        {
            break;
        }
    }

    if (result.isEmpty())
    {
        result = QStringLiteral("unknown");
    }
    if (result == QStringLiteral(".") || result == QStringLiteral(".."))
    {
        result = QStringLiteral("unknown");
    }
    if (result.startsWith(QLatin1Char('.')))
    {
        result.prepend(QLatin1Char('_'));
    }
    while (result.endsWith(QLatin1Char('.')) || result.endsWith(QLatin1Char(' ')))
    {
        result.chop(1);
    }
    if (result.isEmpty())
    {
        result = QStringLiteral("unknown");
    }
    static const QStringList reservedNames = {QStringLiteral("CON"), QStringLiteral("PRN"),
                                              QStringLiteral("AUX"), QStringLiteral("NUL")};
    const QString upper = result.toUpper();
    for (const QString& reserved : reservedNames)
    {
        if (upper == reserved)
        {
            result = QStringLiteral("_") + result;
            break;
        }
    }
    if (result.size() > 3 && upper.startsWith(QStringLiteral("COM")) && upper.mid(3).toInt() >= 1)
    {
        result = QStringLiteral("_") + result;
    }
    else if (result.size() > 3 && upper.startsWith(QStringLiteral("LPT")) &&
             upper.mid(3).toInt() >= 1)
    {
        result = QStringLiteral("_") + result;
    }
    return result;
}

}
