// @Author      ：幸运锦鲤
// @Time        : 2026-11-12
// @version     : C++
// @Update time : 2026-12-23
// @Description : 插件加载、生命周期与状态管理实现

#include <snapcove/SnapCovePluginHost.h>

#include <snapcove/SnapCoveLog.h>

#include <QDir>
#include <QFileInfo>
#include <QHash>
#include <QJsonArray>
#include <QJsonObject>
#include <QJsonValue>
#include <QLibrary>
#include <QMap>
#include <QPluginLoader>
#include <QQueue>
#include <QRegularExpression>
#include <QSet>
#include <QVersionNumber>

#include <algorithm>
#include <exception>
#include <utility>

namespace
{

QString snapCoveCurrentPlatform()
{
#if defined(Q_OS_WIN)
    return QStringLiteral("windows");
#elif defined(Q_OS_MACOS)
    return QStringLiteral("macos");
#else
    return QStringLiteral("linux");
#endif
}

QStringList snapCoveToStringList(const QJsonValue& value)
{
    QStringList result;
    for (const QJsonValue& item : value.toArray())
    {
        result.append(item.toString());
    }
    return result;
}

QStringList snapCovePluginFileFilters()
{
#if defined(Q_OS_WIN)
    return {QStringLiteral("*.dll")};
#elif defined(Q_OS_MACOS)
    return {QStringLiteral("*.dylib")};
#else
    return {QStringLiteral("*.so")};
#endif
}

bool snapCoveIsValidPluginId(const QString& id)
{
    if (id.isEmpty() || id.size() > 128)
    {
        return false;
    }
    static const QRegularExpression pattern(QStringLiteral("^[A-Za-z0-9][A-Za-z0-9._-]*$"));
    if (!pattern.match(id).hasMatch())
    {
        return false;
    }
    if (id.endsWith(QLatin1Char('.')) || id.contains(QStringLiteral("..")) ||
        id.contains(QLatin1Char('/')) || id.contains(QLatin1Char('\\')))
    {
        return false;
    }
    return true;
}

bool snapCoveParseManifest(const QJsonObject& object, snapcove::SnapCovePluginManifest* manifest,
                           QString* error)
{
    *manifest = snapcove::SnapCovePluginManifest{};
    manifest->id = object.value(QStringLiteral("id")).toString();
    manifest->name = object.value(QStringLiteral("name")).toString();
    manifest->version = object.value(QStringLiteral("version")).toString();
    if (!object.contains(QStringLiteral("apiVersion")))
    {
        if (error)
        {
            *error = QStringLiteral("清单缺少 apiVersion");
        }
        return false;
    }
    manifest->apiVersion = object.value(QStringLiteral("apiVersion")).toInt(-1);
    manifest->minAppVersion = object.value(QStringLiteral("minAppVersion")).toString();
    manifest->dependencies = snapCoveToStringList(object.value(QStringLiteral("dependencies")));
    manifest->capabilities = snapCoveToStringList(object.value(QStringLiteral("capabilities")));
    manifest->platforms = snapCoveToStringList(object.value(QStringLiteral("platforms")));
    return true;
}

QString snapCoveEntryLabel(const QString& id, const QString& path)
{
    return id.isEmpty() ? path : id;
}

}

namespace snapcove
{

SnapCovePluginHost::SnapCovePluginHost(SnapCovePluginContextServices services, QString appVersion,
                                       QObject* parent)
    : QObject(parent), snapCoveServices_(services), snapCoveAppVersion_(std::move(appVersion))
{
}

SnapCovePluginHost::~SnapCovePluginHost()
{
    stopAll();
    shutdownAll();
}

bool SnapCovePluginHost::addStaticPlugin(const SnapCoveStaticPluginEntry& entry, QString* error)
{
    if (!entry.factory)
    {
        if (error)
        {
            *error = QStringLiteral("静态插件缺少工厂: %1").arg(entry.manifest.id);
        }
        return false;
    }

    Entry stored;
    stored.manifest = entry.manifest;
    stored.path = QStringLiteral("<builtin:%1>").arg(entry.manifest.id);
    stored.isStatic = true;
    stored.factory = entry.factory;
    snapCoveEntries_.push_back(std::move(stored));
    return true;
}

int SnapCovePluginHost::discoverStaticPlugins(QString* error)
{
    int added = 0;
    for (const SnapCoveStaticPluginEntry& entry : SnapCoveStaticPluginRegistry::all())
    {
        QString addError;
        if (!addStaticPlugin(entry, &addError))
        {
            if (error && error->isEmpty())
            {
                *error = addError;
            }
            continue;
        }
        ++added;
    }
    SNAPCOVE_LOG_INFO(logcategory::Plugin, QStringLiteral("发现静态内置插件: %1").arg(added));
    return added;
}

int SnapCovePluginHost::discoverDynamic(const QString& directory, QString* error)
{
    if (directory.isEmpty())
    {
        if (error)
        {
            *error = QStringLiteral("动态插件目录为空");
        }
        return 0;
    }

    QDir pluginDir(directory);
    if (!pluginDir.exists())
    {
        SNAPCOVE_LOG_INFO(logcategory::Plugin,
                          QStringLiteral("动态插件目录不存在，跳过: %1").arg(directory));
        return 0;
    }

    const QFileInfoList files = pluginDir.entryInfoList(snapCovePluginFileFilters(),
                                                        QDir::Files | QDir::Readable, QDir::Name);
    SNAPCOVE_LOG_INFO(
        logcategory::Plugin,
        QStringLiteral("扫描动态插件目录 %1，候选 %2 个").arg(directory).arg(files.size()));

    for (const QFileInfo& fileInfo : files)
    {
        Entry entry;
        entry.path = fileInfo.absoluteFilePath();
        entry.isStatic = false;
        entry.loader = std::make_unique<QPluginLoader>(entry.path);
        entry.loader->setLoadHints(QLibrary::PreventUnloadHint);

        const QJsonObject metadata = entry.loader->metaData();
        if (metadata.isEmpty())
        {
            const QString loaderError = entry.loader->errorString();
            setState(
                entry, SnapCovePluginState::Rejected,
                QStringLiteral("无法读取插件元数据%1")
                    .arg(loaderError.isEmpty() ? QString() : QStringLiteral(": ") + loaderError));
            snapCoveEntries_.push_back(std::move(entry));
            continue;
        }

        const QString iid = metadata.value(QStringLiteral("IID")).toString();
        if (iid != QString::fromLatin1(SNAPCOVE_PLUGIN_INTERFACE_IID))
        {
            setState(entry, SnapCovePluginState::Rejected,
                     QStringLiteral("插件 IID 不匹配: %1").arg(iid));
            snapCoveEntries_.push_back(std::move(entry));
            continue;
        }

        QString parseError;
        const QJsonObject manifestObject = metadata.value(QStringLiteral("MetaData")).toObject();
        if (!snapCoveParseManifest(manifestObject, &entry.manifest, &parseError))
        {
            setState(entry, SnapCovePluginState::Rejected,
                     QStringLiteral("清单解析失败: %1").arg(parseError));
            snapCoveEntries_.push_back(std::move(entry));
            continue;
        }

        snapCoveEntries_.push_back(std::move(entry));
    }

    return files.size();
}

bool SnapCovePluginHost::loadAll(QStringList* errors)
{
    if (snapCoveLoadAllCalled_)
    {
        if (errors)
        {
            errors->append(QStringLiteral("插件宿主已经执行过加载，不能重复加载"));
        }
        return false;
    }
    snapCoveLoadAllCalled_ = true;

    QStringList collected;
    validateEntries(&collected);
    computeLoadOrder(&collected);

    QHash<QString, int> indexById;
    for (int index = 0; index < int(snapCoveEntries_.size()); ++index)
    {
        const Entry& entry = snapCoveEntries_[index];
        if (!entry.manifest.id.isEmpty())
        {
            indexById.insert(entry.manifest.id, index);
        }
    }

    for (const int index : snapCoveLoadOrder_)
    {
        if (index < 0 || index >= int(snapCoveEntries_.size()))
        {
            continue;
        }
        Entry& entry = snapCoveEntries_[size_t(index)];
        if (entry.state != SnapCovePluginState::Discovered)
        {
            continue;
        }

        bool dependencyReady = true;
        for (const QString& dependency : entry.manifest.dependencies)
        {
            const auto depIt = indexById.constFind(dependency);
            if (depIt == indexById.constEnd() ||
                snapCoveEntries_[depIt.value()].state != SnapCovePluginState::Initialized)
            {
                setState(entry, SnapCovePluginState::Skipped,
                         QStringLiteral("依赖 '%1' 未成功初始化").arg(dependency));
                collected.append(QStringLiteral("%1: 依赖 '%2' 未成功初始化")
                                     .arg(entry.manifest.id, dependency));
                dependencyReady = false;
                break;
            }
        }
        if (!dependencyReady)
        {
            continue;
        }

        entry.context = std::make_unique<SnapCovePluginContextImpl>(
            entry.manifest.id, snapCoveServices_, snapCoveAppVersion_);

        QString instantiateError;
        if (entry.isStatic)
        {
            try
            {
                entry.staticInstance = entry.factory ? entry.factory() : nullptr;
            }
            catch (const std::exception& exception)
            {
                instantiateError = QString::fromUtf8(exception.what());
            }
            catch (...)
            {
                instantiateError = QStringLiteral("创建静态插件时抛出未知异常");
            }
            if (!entry.staticInstance)
            {
                setState(entry, SnapCovePluginState::Failed,
                         instantiateError.isEmpty() ? QStringLiteral("静态插件工厂返回空")
                                                    : instantiateError);
                collected.append(QStringLiteral("%1: %2").arg(entry.manifest.id, entry.error));
                continue;
            }
            entry.instance = entry.staticInstance.get();
        }
        else
        {
            QObject* pluginObject = nullptr;
            try
            {
                pluginObject = entry.loader ? entry.loader->instance() : nullptr;
            }
            catch (const std::exception& exception)
            {
                instantiateError = QString::fromUtf8(exception.what());
            }
            catch (...)
            {
                instantiateError = QStringLiteral("加载动态插件时抛出未知异常");
            }
            if (!pluginObject)
            {
                if (instantiateError.isEmpty() && entry.loader)
                {
                    instantiateError = entry.loader->errorString();
                }
                setState(entry, SnapCovePluginState::Failed,
                         instantiateError.isEmpty() ? QStringLiteral("插件加载失败")
                                                    : instantiateError);
                collected.append(QStringLiteral("%1: %2").arg(entry.path, entry.error));
                continue;
            }
            entry.instance = qobject_cast<SnapCovePluginInterface*>(pluginObject);
            if (!entry.instance)
            {
                setState(entry, SnapCovePluginState::Failed,
                         QStringLiteral("插件对象未实现 SnapCovePluginInterface"));
                collected.append(QStringLiteral("%1: %2").arg(entry.path, entry.error));
                continue;
            }
        }

        entry.initializeAttempted = true;
        QString initializeError;
        bool initialized = false;
        try
        {
            initialized = entry.instance->initialize(entry.context.get(), &initializeError);
        }
        catch (const std::exception& exception)
        {
            initializeError = QString::fromUtf8(exception.what());
        }
        catch (...)
        {
            initializeError = QStringLiteral("initialize() 抛出未知异常");
        }

        if (!initialized)
        {
            const QString message = initializeError.isEmpty()
                                        ? QStringLiteral("initialize() 返回 false")
                                        : initializeError;
            setState(entry, SnapCovePluginState::Failed, message);
            entry.instance = nullptr;
            collected.append(QStringLiteral("%1: %2").arg(entry.manifest.id, message));
            continue;
        }

        entry.initializeSucceeded = true;
        setState(entry, SnapCovePluginState::Initialized);
        SNAPCOVE_LOG_INFO(
            logcategory::Plugin,
            QStringLiteral("插件初始化完成: %1 v%2 (%3)")
                .arg(entry.manifest.id, entry.manifest.version,
                     entry.isStatic ? QStringLiteral("static") : QStringLiteral("dynamic")));
    }

    if (errors)
    {
        *errors = collected;
    }

    SNAPCOVE_LOG_INFO(logcategory::Plugin, QStringLiteral("插件加载结束，共 %1 个条目，%2 个错误")
                                               .arg(snapCoveEntries_.size())
                                               .arg(collected.size()));
    return true;
}

bool SnapCovePluginHost::startAll(QStringList* errors)
{
    QStringList collected;
    QHash<QString, int> indexById;
    for (int index = 0; index < int(snapCoveEntries_.size()); ++index)
    {
        const Entry& entry = snapCoveEntries_[index];
        if (!entry.manifest.id.isEmpty())
        {
            indexById.insert(entry.manifest.id, index);
        }
    }

    for (const int index : snapCoveLoadOrder_)
    {
        if (index < 0 || index >= int(snapCoveEntries_.size()))
        {
            continue;
        }
        Entry& entry = snapCoveEntries_[size_t(index)];
        if (entry.state != SnapCovePluginState::Initialized)
        {
            continue;
        }

        bool dependencyStarted = true;
        for (const QString& dependency : entry.manifest.dependencies)
        {
            const auto depIt = indexById.constFind(dependency);
            if (depIt == indexById.constEnd() ||
                snapCoveEntries_[depIt.value()].state != SnapCovePluginState::Started)
            {
                setState(entry, SnapCovePluginState::Skipped,
                         QStringLiteral("依赖 '%1' 未启动").arg(dependency));
                collected.append(
                    QStringLiteral("%1: 依赖 '%2' 未启动").arg(entry.manifest.id, dependency));
                dependencyStarted = false;
                break;
            }
        }
        if (!dependencyStarted)
        {
            continue;
        }

        QString startError;
        bool started = false;
        try
        {
            started = entry.instance && entry.instance->start(&startError);
        }
        catch (const std::exception& exception)
        {
            startError = QString::fromUtf8(exception.what());
        }
        catch (...)
        {
            startError = QStringLiteral("start() 抛出未知异常");
        }

        if (!started)
        {
            const QString message =
                startError.isEmpty() ? QStringLiteral("start() 返回 false") : startError;
            setState(entry, SnapCovePluginState::Failed, message);
            collected.append(QStringLiteral("%1: %2").arg(entry.manifest.id, message));
            continue;
        }

        setState(entry, SnapCovePluginState::Started);
    }

    if (errors)
    {
        *errors = collected;
    }
    return true;
}

void SnapCovePluginHost::stopAll()
{
    for (int orderIndex = snapCoveLoadOrder_.size() - 1; orderIndex >= 0; --orderIndex)
    {
        const int index = snapCoveLoadOrder_[size_t(orderIndex)];
        if (index < 0 || index >= int(snapCoveEntries_.size()))
        {
            continue;
        }
        Entry& entry = snapCoveEntries_[size_t(index)];
        if (entry.state != SnapCovePluginState::Started || !entry.instance)
        {
            continue;
        }

        QString stopError;
        bool stopped = false;
        try
        {
            stopped = entry.instance->stop(&stopError);
        }
        catch (const std::exception& exception)
        {
            stopError = QString::fromUtf8(exception.what());
        }
        catch (...)
        {
            stopError = QStringLiteral("stop() 抛出未知异常");
        }

        if (!stopped)
        {
            setState(entry, SnapCovePluginState::Failed,
                     stopError.isEmpty() ? QStringLiteral("stop() 返回 false") : stopError);
            continue;
        }
        setState(entry, SnapCovePluginState::Stopped);
        SNAPCOVE_LOG_INFO(logcategory::Plugin,
                          QStringLiteral("插件已停止: %1").arg(entry.manifest.id));
    }
}

void SnapCovePluginHost::shutdownAll()
{
    stopAll();

    for (int orderIndex = snapCoveLoadOrder_.size() - 1; orderIndex >= 0; --orderIndex)
    {
        const int index = snapCoveLoadOrder_[size_t(orderIndex)];
        if (index < 0 || index >= int(snapCoveEntries_.size()))
        {
            continue;
        }
        Entry& entry = snapCoveEntries_[size_t(index)];
        if (!entry.initializeSucceeded || entry.state == SnapCovePluginState::Shutdown)
        {
            continue;
        }
        if (entry.instance)
        {
            try
            {
                entry.instance->shutdown();
                entry.instance = nullptr;
            }
            catch (const std::exception& exception)
            {
                entry.instance = nullptr;
                setState(entry, SnapCovePluginState::Failed, QString::fromUtf8(exception.what()));
                SNAPCOVE_LOG_ERROR(
                    logcategory::Plugin,
                    QStringLiteral("插件 shutdown() 抛出异常: %1: %2")
                        .arg(entry.manifest.id, QString::fromUtf8(exception.what())));
            }
            catch (...)
            {
                entry.instance = nullptr;
                setState(entry, SnapCovePluginState::Failed,
                         QStringLiteral("shutdown() 抛出未知异常"));
                SNAPCOVE_LOG_ERROR(
                    logcategory::Plugin,
                    QStringLiteral("插件 shutdown() 抛出未知异常: %1").arg(entry.manifest.id));
            }
        }
        if (entry.state != SnapCovePluginState::Failed)
        {
            setState(entry, SnapCovePluginState::Shutdown);
            SNAPCOVE_LOG_INFO(logcategory::Plugin,
                              QStringLiteral("插件已关闭: %1").arg(entry.manifest.id));
        }
    }
}

QVector<SnapCovePluginInfo> SnapCovePluginHost::plugins() const
{
    QVector<SnapCovePluginInfo> result;
    result.reserve(snapCoveEntries_.size());
    for (const Entry& entry : snapCoveEntries_)
    {
        SnapCovePluginInfo info;
        info.id = entry.manifest.id;
        info.name = entry.manifest.name;
        info.version = entry.manifest.version;
        info.path = entry.path;
        info.manifest = entry.manifest;
        info.state = entry.state;
        info.error = entry.error;
        info.isStatic = entry.isStatic;
        info.loadOrder = entry.loadOrder;
        result.append(info);
    }
    return result;
}

SnapCovePluginInterface* SnapCovePluginHost::plugin(const QString& id) const
{
    for (const Entry& entry : snapCoveEntries_)
    {
        if (entry.manifest.id == id)
        {
            if (entry.state == SnapCovePluginState::Initialized ||
                entry.state == SnapCovePluginState::Started)
            {
                return entry.instance;
            }
            return nullptr;
        }
    }
    return nullptr;
}

SnapCovePluginInfo SnapCovePluginHost::info(const QString& id) const
{
    for (const Entry& entry : snapCoveEntries_)
    {
        if (entry.manifest.id == id)
        {
            SnapCovePluginInfo result;
            result.id = entry.manifest.id;
            result.name = entry.manifest.name;
            result.version = entry.manifest.version;
            result.path = entry.path;
            result.manifest = entry.manifest;
            result.state = entry.state;
            result.error = entry.error;
            result.isStatic = entry.isStatic;
            result.loadOrder = entry.loadOrder;
            return result;
        }
    }
    SnapCovePluginInfo result;
    result.id = id;
    return result;
}

QString SnapCovePluginHost::stateName(SnapCovePluginState state)
{
    switch (state)
    {
    case SnapCovePluginState::Discovered:
        return QStringLiteral("DISCOVERED");
    case SnapCovePluginState::Initialized:
        return QStringLiteral("INITIALIZED");
    case SnapCovePluginState::Started:
        return QStringLiteral("STARTED");
    case SnapCovePluginState::Stopped:
        return QStringLiteral("STOPPED");
    case SnapCovePluginState::Shutdown:
        return QStringLiteral("SHUTDOWN");
    case SnapCovePluginState::Rejected:
        return QStringLiteral("REJECTED");
    case SnapCovePluginState::Failed:
        return QStringLiteral("FAILED");
    case SnapCovePluginState::Skipped:
        return QStringLiteral("SKIPPED");
    }
    return QStringLiteral("UNKNOWN");
}

void SnapCovePluginHost::setState(Entry& entry, SnapCovePluginState state, const QString& error)
{
    entry.state = state;
    entry.error = error;
    const QString label = snapCoveEntryLabel(entry.manifest.id, entry.path);
    switch (state)
    {
    case SnapCovePluginState::Rejected:
    case SnapCovePluginState::Failed:
    case SnapCovePluginState::Skipped:
        SNAPCOVE_LOG_WARN(logcategory::Plugin,
                          QStringLiteral("插件 %1 -> %2: %3").arg(label, stateName(state), error));
        break;
    default:
        break;
    }
    QMetaObject::invokeMethod(
        this, [this, label, state] { emit snapCovePluginStateChanged(label, state); },
        Qt::QueuedConnection);
}

bool SnapCovePluginHost::validateEntries(QStringList* errors)
{
    QHash<QString, int> idCounts;
    for (const Entry& entry : snapCoveEntries_)
    {
        if (!entry.manifest.id.isEmpty())
        {
            idCounts[entry.manifest.id] += 1;
        }
    }

    const QString platform = snapCoveCurrentPlatform();
    const QVersionNumber appVersion = QVersionNumber::fromString(snapCoveAppVersion_);

    for (Entry& entry : snapCoveEntries_)
    {
        if (entry.state == SnapCovePluginState::Rejected)
        {
            if (errors)
            {
                errors->append(QStringLiteral("%1: %2").arg(
                    snapCoveEntryLabel(entry.manifest.id, entry.path), entry.error));
            }
            continue;
        }

        const QString label = snapCoveEntryLabel(entry.manifest.id, entry.path);
        if (entry.manifest.id.isEmpty())
        {
            setState(entry, SnapCovePluginState::Rejected, QStringLiteral("清单缺少 id"));
        }
        else if (!snapCoveIsValidPluginId(entry.manifest.id))
        {
            setState(entry, SnapCovePluginState::Rejected,
                     QStringLiteral("插件 id 非法: %1").arg(entry.manifest.id));
        }
        else if (entry.manifest.version.isEmpty() ||
                 QVersionNumber::fromString(entry.manifest.version).isNull())
        {
            setState(entry, SnapCovePluginState::Rejected,
                     QStringLiteral("插件版本非法: %1").arg(entry.manifest.version));
        }
        else if (entry.manifest.apiVersion != SNAPCOVE_PLUGIN_API_VERSION)
        {
            setState(entry, SnapCovePluginState::Rejected,
                     QStringLiteral("apiVersion 不兼容: 插件=%1 宿主=%2")
                         .arg(entry.manifest.apiVersion)
                         .arg(SNAPCOVE_PLUGIN_API_VERSION));
        }
        else if (!entry.manifest.minAppVersion.isEmpty())
        {
            const QVersionNumber minimum = QVersionNumber::fromString(entry.manifest.minAppVersion);
            if (minimum.isNull())
            {
                setState(
                    entry, SnapCovePluginState::Rejected,
                    QStringLiteral("minAppVersion 非法: %1").arg(entry.manifest.minAppVersion));
            }
            else if (appVersion < minimum)
            {
                setState(entry, SnapCovePluginState::Rejected,
                         QStringLiteral("需要应用版本 >= %1，当前为 %2")
                             .arg(entry.manifest.minAppVersion, snapCoveAppVersion_));
            }
        }

        if (entry.state == SnapCovePluginState::Rejected)
        {
            if (errors)
            {
                errors->append(QStringLiteral("%1: %2").arg(label, entry.error));
            }
            continue;
        }

        if (!entry.manifest.platforms.isEmpty() &&
            !entry.manifest.platforms.contains(platform, Qt::CaseInsensitive))
        {
            setState(entry, SnapCovePluginState::Rejected,
                     QStringLiteral("不支持当前平台 %1").arg(platform));
            if (errors)
            {
                errors->append(QStringLiteral("%1: %2").arg(label, entry.error));
            }
            continue;
        }

        QSet<QString> seenDependencies;
        bool dependenciesValid = true;
        for (const QString& dependency : entry.manifest.dependencies)
        {
            if (!snapCoveIsValidPluginId(dependency) || dependency == entry.manifest.id ||
                seenDependencies.contains(dependency))
            {
                setState(entry, SnapCovePluginState::Rejected,
                         QStringLiteral("依赖声明非法: %1").arg(dependency));
                if (errors)
                {
                    errors->append(QStringLiteral("%1: %2").arg(label, entry.error));
                }
                dependenciesValid = false;
                break;
            }
            seenDependencies.insert(dependency);
        }
        if (!dependenciesValid)
        {
            continue;
        }
    }

    for (auto it = idCounts.cbegin(); it != idCounts.cend(); ++it)
    {
        if (it.value() <= 1)
        {
            continue;
        }
        for (Entry& entry : snapCoveEntries_)
        {
            if (entry.manifest.id != it.key())
            {
                continue;
            }
            setState(
                entry, SnapCovePluginState::Rejected,
                QStringLiteral("重复插件 ID '%1'（发现 %2 个）").arg(it.key()).arg(it.value()));
        }
        if (errors)
        {
            errors->append(
                QStringLiteral("重复插件 ID '%1'（发现 %2 个）").arg(it.key()).arg(it.value()));
        }
    }

    return true;
}

bool SnapCovePluginHost::computeLoadOrder(QStringList* errors)
{
    snapCoveLoadOrder_.clear();

    QMap<QString, int> indexById;
    for (int index = 0; index < int(snapCoveEntries_.size()); ++index)
    {
        const Entry& entry = snapCoveEntries_[index];
        if (entry.state == SnapCovePluginState::Discovered && !entry.manifest.id.isEmpty())
        {
            indexById.insert(entry.manifest.id, index);
        }
    }

    QSet<QString> loadable;
    for (auto it = indexById.cbegin(); it != indexById.cend(); ++it)
    {
        loadable.insert(it.key());
    }

    bool changed = true;
    while (changed)
    {
        changed = false;
        const QList<QString> currentIds = loadable.values();
        for (const QString& id : currentIds)
        {
            const int index = indexById.value(id);
            const Entry& entry = snapCoveEntries_[index];
            for (const QString& dependency : entry.manifest.dependencies)
            {
                if (!loadable.contains(dependency))
                {
                    Entry& mutableEntry = snapCoveEntries_[index];
                    setState(mutableEntry, SnapCovePluginState::Skipped,
                             QStringLiteral("依赖 '%1' 不可用").arg(dependency));
                    if (errors)
                    {
                        errors->append(QStringLiteral("%1: 依赖 '%2' 不可用").arg(id, dependency));
                    }
                    loadable.remove(id);
                    changed = true;
                    break;
                }
            }
        }
    }

    QMap<QString, int> indegree;
    QMap<QString, QStringList> dependents;
    for (const QString& id : loadable)
    {
        indegree.insert(id, 0);
    }
    for (const QString& id : loadable)
    {
        const Entry& entry = snapCoveEntries_[indexById.value(id)];
        for (const QString& dependency : entry.manifest.dependencies)
        {
            indegree[id] += 1;
            dependents[dependency].append(id);
        }
    }
    for (auto it = dependents.begin(); it != dependents.end(); ++it)
    {
        std::sort(it.value().begin(), it.value().end());
    }

    QMap<QString, int> ready;
    for (auto it = indegree.cbegin(); it != indegree.cend(); ++it)
    {
        if (it.value() == 0)
        {
            ready.insert(it.key(), indexById.value(it.key()));
        }
    }

    while (!ready.isEmpty())
    {
        auto readyIt = ready.begin();
        const QString id = readyIt.key();
        const int index = readyIt.value();
        ready.erase(readyIt);
        snapCoveLoadOrder_.append(index);

        const QStringList dependentIds = dependents.value(id);
        for (const QString& dependentId : dependentIds)
        {
            auto degreeIt = indegree.find(dependentId);
            if (degreeIt == indegree.end())
            {
                continue;
            }
            degreeIt.value() -= 1;
            if (degreeIt.value() == 0)
            {
                ready.insert(dependentId, indexById.value(dependentId));
            }
        }
    }

    if (snapCoveLoadOrder_.size() != loadable.size())
    {
        for (const QString& id : loadable)
        {
            const auto degreeIt = indegree.constFind(id);
            if (degreeIt != indegree.constEnd() && degreeIt.value() > 0)
            {
                Entry& entry = snapCoveEntries_[indexById.value(id)];
                setState(entry, SnapCovePluginState::Skipped, QStringLiteral("检测到循环依赖"));
                if (errors)
                {
                    errors->append(QStringLiteral("%1: 检测到循环依赖").arg(id));
                }
            }
        }
    }

    for (int order = 0; order < snapCoveLoadOrder_.size(); ++order)
    {
        snapCoveEntries_[snapCoveLoadOrder_[order]].loadOrder = order;
    }
    return true;
}

}
