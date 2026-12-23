// @Author      ：幸运锦鲤
// @Time        : 2026-11-12
// @version     : C++
// @Update time : 2026-12-23
// @Description : 配置服务实现

#include <snapcove/SnapCoveConfigService.h>

#include <snapcove/SnapCoveEventBusInterface.h>
#include <snapcove/SnapCoveLog.h>

#include <QColor>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QKeySequence>
#include <QRegularExpression>
#include <QSaveFile>
#include <QSet>

#include <algorithm>
#include <exception>
#include <limits>

namespace
{

bool snapCoveIsValidConfigKey(const QString& key)
{
    if (!key.startsWith(QStringLiteral("snapcove.")) || key.size() > 200)
    {
        return false;
    }
    static const QRegularExpression pattern(QStringLiteral("^[A-Za-z0-9._-]+$"));
    return pattern.match(key).hasMatch() && !key.contains(QStringLiteral("..")) &&
           !key.endsWith(QLatin1Char('.'));
}

QStringList snapCoveEnumOptions(const QVariantMap& constraints)
{
    const QVariant optionsValue = constraints.value(QStringLiteral("options"));
    if (optionsValue.typeId() == QMetaType::QStringList)
    {
        return optionsValue.toStringList();
    }
    QStringList options;
    for (const QVariant& value : optionsValue.toList())
    {
        options.append(value.toString());
    }
    return options;
}

bool snapCoveReadInt(const QVariant& raw, int* value)
{
    bool ok = false;
    int parsed = 0;
    if (raw.typeId() == QMetaType::Double || raw.typeId() == QMetaType::Float)
    {
        const double parsedDouble = raw.toDouble(&ok);
        if (ok)
        {
            if (parsedDouble >= double(std::numeric_limits<int>::max()))
            {
                parsed = std::numeric_limits<int>::max();
            }
            else if (parsedDouble <= double(std::numeric_limits<int>::min()))
            {
                parsed = std::numeric_limits<int>::min();
            }
            else
            {
                parsed = qRound(parsedDouble);
            }
        }
    }
    else
    {
        parsed = raw.toInt(&ok);
        if (!ok)
        {
            const double parsedDouble = raw.toDouble(&ok);
            if (ok)
            {
                if (parsedDouble >= double(std::numeric_limits<int>::max()))
                {
                    parsed = std::numeric_limits<int>::max();
                }
                else if (parsedDouble <= double(std::numeric_limits<int>::min()))
                {
                    parsed = std::numeric_limits<int>::min();
                }
                else
                {
                    parsed = qRound(parsedDouble);
                }
            }
        }
    }
    if (!ok)
    {
        return false;
    }
    *value = parsed;
    return true;
}

bool snapCoveReadDouble(const QVariant& raw, double* value)
{
    bool ok = false;
    const double parsed = raw.toDouble(&ok);
    if (!ok)
    {
        return false;
    }
    *value = parsed;
    return true;
}

QVariantMap snapCovePayload(const QString& key, const QVariant& value)
{
    QVariantMap payload;
    payload.insert(QStringLiteral("key"), key);
    payload.insert(QStringLiteral("value"), value);
    return payload;
}

bool snapCoveIsSecretSchema(const snapcove::SnapCoveConfigItemSchema& schema)
{
    return schema.widget == QStringLiteral("password") ||
           schema.constraints.value(QStringLiteral("secret")).toBool();
}

}

namespace snapcove
{

SnapCoveConfigService::SnapCoveConfigService(QObject* parent) : QObject(parent)
{
    snapCoveSaveTimer_.setSingleShot(true);
    snapCoveSaveTimer_.setInterval(300);
    connect(&snapCoveSaveTimer_, &QTimer::timeout, this,
            [this]
            {
                QString error;
                if (!flush(&error))
                {
                    SNAPCOVE_LOG_ERROR(logcategory::Config,
                                       QStringLiteral("自动保存配置失败: %1").arg(error));
                }
            });
}

SnapCoveConfigService::~SnapCoveConfigService()
{
    snapCoveSaveTimer_.stop();
    if (snapCoveDirty_)
    {
        QString error;
        if (!flush(&error))
        {
            SNAPCOVE_LOG_ERROR(logcategory::Config,
                               QStringLiteral("退出时刷写配置失败: %1").arg(error));
        }
    }
}

bool SnapCoveConfigService::initialize(const QString& configFilePath, const QString& backupFilePath,
                                       QString* error)
{
    if (configFilePath.isEmpty() || backupFilePath.isEmpty())
    {
        if (error)
        {
            *error = QStringLiteral("配置文件路径为空");
        }
        return false;
    }

    snapCoveConfigPath_ = QDir::cleanPath(configFilePath);
    snapCoveBackupPath_ = QDir::cleanPath(backupFilePath);
    snapCoveInitialized_ = true;

    const bool loaded = load(error);
    if (!loaded)
    {
        snapCoveInitialized_ = false;
    }
    return loaded;
}

void SnapCoveConfigService::setEventBus(SnapCoveEventBusInterface* eventBus)
{
    snapCoveEventBus_ = eventBus;
}

void SnapCoveConfigService::setAutoSaveEnabled(bool enabled)
{
    snapCoveAutoSaveEnabled_ = enabled;
    if (!enabled)
    {
        snapCoveSaveTimer_.stop();
    }
}

bool SnapCoveConfigService::registerSchema(const QVector<SnapCoveConfigItemSchema>& items,
                                           QString* error)
{
    if (!snapCoveInitialized_)
    {
        if (error)
        {
            *error = QStringLiteral("配置服务未初始化");
        }
        return false;
    }

    QSet<QString> batchKeys;
    for (const SnapCoveConfigItemSchema& item : items)
    {
        if (!snapCoveIsValidConfigKey(item.key))
        {
            if (error)
            {
                *error = QStringLiteral("配置键非法: %1").arg(item.key);
            }
            return false;
        }
        if (batchKeys.contains(item.key) || snapCoveSchemas_.contains(item.key))
        {
            if (error)
            {
                *error = QStringLiteral("配置键重复: %1").arg(item.key);
            }
            return false;
        }
        if (item.page.isEmpty() || item.labelKey.isEmpty())
        {
            if (error)
            {
                *error = QStringLiteral("配置项缺少 page/labelKey: %1").arg(item.key);
            }
            return false;
        }
        if (!item.defaultValue.isValid())
        {
            if (error)
            {
                *error = QStringLiteral("配置项缺少默认值: %1").arg(item.key);
            }
            return false;
        }
        batchKeys.insert(item.key);
    }

    QMap<QString, SnapCoveConfigItemSchema> pendingSchemas;
    QHash<QString, QVariant> pendingValues;
    bool pendingDirty = false;
    for (const SnapCoveConfigItemSchema& item : items)
    {
        SnapCoveConfigItemSchema schema = item;
        QVariant normalizedDefault;
        QString coerceError;
        if (!coerceValue(schema, schema.defaultValue, &normalizedDefault, &coerceError))
        {
            if (error)
            {
                *error = QStringLiteral("配置项 %1 的默认值非法: %2").arg(schema.key, coerceError);
            }
            return false;
        }
        schema.defaultValue = normalizedDefault;

        QVariant normalizedValue = normalizedDefault;
        if (snapCoveRawValues_.contains(schema.key))
        {
            const QVariant raw = snapCoveRawValues_.value(schema.key).toVariant();
            if (!coerceValue(schema, raw, &normalizedValue, &coerceError))
            {
                SNAPCOVE_LOG_WARN(logcategory::Config,
                                  QStringLiteral("配置项 %1 的值非法，回退默认值: %2")
                                      .arg(schema.key, coerceError));
                normalizedValue = normalizedDefault;
                pendingDirty = true;
            }
        }

        pendingSchemas.insert(schema.key, schema);
        pendingValues.insert(schema.key, normalizedValue);
    }

    snapCoveSchemas_.insert(pendingSchemas);
    snapCoveValues_.insert(pendingValues);
    snapCoveDirty_ = snapCoveDirty_ || pendingDirty;

    if (snapCoveDirty_)
    {
        scheduleSave();
    }
    return true;
}

QVariant SnapCoveConfigService::value(const QString& key) const
{
    if (snapCoveSchemas_.contains(key))
    {
        return snapCoveValues_.value(key);
    }
    if (snapCoveRawValues_.contains(key))
    {
        return snapCoveRawValues_.value(key).toVariant();
    }
    return {};
}

bool SnapCoveConfigService::setValue(const QString& key, const QVariant& value, QString* error)
{
    const auto schemaIt = snapCoveSchemas_.constFind(key);
    if (schemaIt == snapCoveSchemas_.constEnd())
    {
        if (error)
        {
            *error = QStringLiteral("未注册的配置键: %1").arg(key);
        }
        return false;
    }

    QVariant normalized;
    QString coerceError;
    if (!coerceValue(schemaIt.value(), value, &normalized, &coerceError))
    {
        if (error)
        {
            *error = QStringLiteral("配置项 %1 的值非法: %2").arg(key, coerceError);
        }
        return false;
    }

    if (snapCoveValues_.value(key) == normalized)
    {
        return true;
    }

    snapCoveValues_.insert(key, normalized);
    snapCoveDirty_ = true;
    scheduleSave();
    notifyChanged(key, normalized);
    const QString loggedValue =
        snapCoveIsSecretSchema(schemaIt.value()) ? QStringLiteral("<redacted>")
                                                : normalized.toString();
    SNAPCOVE_LOG_DEBUG(logcategory::Config,
                       QStringLiteral("配置变更: %1 = %2").arg(key, loggedValue));
    return true;
}

bool SnapCoveConfigService::reset(const QString& key, QString* error)
{
    const auto schemaIt = snapCoveSchemas_.constFind(key);
    if (schemaIt == snapCoveSchemas_.constEnd())
    {
        if (error)
        {
            *error = QStringLiteral("未注册的配置键: %1").arg(key);
        }
        return false;
    }
    return setValue(key, schemaIt.value().defaultValue, error);
}

bool SnapCoveConfigService::resetPage(const QString& page, QString* error)
{
    QVector<QString> keys;
    for (auto it = snapCoveSchemas_.cbegin(); it != snapCoveSchemas_.cend(); ++it)
    {
        if (it.value().page == page)
        {
            keys.append(it.key());
        }
    }
    if (keys.isEmpty())
    {
        if (error)
        {
            *error = QStringLiteral("没有配置项属于页面: %1").arg(page);
        }
        return false;
    }

    bool changed = false;
    for (const QString& key : keys)
    {
        const QVariant defaultValue = snapCoveSchemas_.value(key).defaultValue;
        if (snapCoveValues_.value(key) != defaultValue)
        {
            snapCoveValues_.insert(key, defaultValue);
            changed = true;
        }
    }

    if (changed)
    {
        snapCoveDirty_ = true;
        scheduleSave();
        notifyMany(keys);
    }
    return true;
}

bool SnapCoveConfigService::resetAll(QString* error)
{
    QVector<QString> keys;
    keys.reserve(snapCoveSchemas_.size());
    bool changed = false;
    for (auto it = snapCoveSchemas_.cbegin(); it != snapCoveSchemas_.cend(); ++it)
    {
        keys.append(it.key());
        if (snapCoveValues_.value(it.key()) != it.value().defaultValue)
        {
            snapCoveValues_.insert(it.key(), it.value().defaultValue);
            changed = true;
        }
    }
    if (keys.isEmpty())
    {
        if (error)
        {
            *error = QStringLiteral("没有可恢复的配置项");
        }
        return false;
    }
    if (changed)
    {
        snapCoveDirty_ = true;
        scheduleSave();
        notifyMany(keys);
    }
    return true;
}

bool SnapCoveConfigService::exportTo(const QString& path, QString* error)
{
    if (path.isEmpty())
    {
        if (error)
        {
            *error = QStringLiteral("导出路径为空");
        }
        return false;
    }
    QJsonObject root;
    root.insert(QStringLiteral("version"), currentFileVersion);
    root.insert(QStringLiteral("values"), buildValuesObject(false));
    return writeJsonFile(path, root, error);
}

bool SnapCoveConfigService::importFrom(const QString& path, QString* error)
{
    QJsonObject root;
    if (!loadFile(path, &root, error))
    {
        return false;
    }
    if (!migrate(&root, error))
    {
        return false;
    }

    const QJsonObject importedValues = root.value(QStringLiteral("values")).toObject();
    QHash<QString, QVariant> imported;
    imported.reserve(snapCoveSchemas_.size());
    for (auto it = snapCoveSchemas_.cbegin(); it != snapCoveSchemas_.cend(); ++it)
    {
        const SnapCoveConfigItemSchema& schema = it.value();
        QVariant raw = schema.defaultValue;
        if (importedValues.contains(schema.key))
        {
            raw = importedValues.value(schema.key).toVariant();
        }
        else if (snapCoveIsSecretSchema(schema) &&
                 snapCoveValues_.contains(schema.key))
        {
            raw = snapCoveValues_.value(schema.key);
        }
        QVariant normalized;
        QString coerceError;
        if (!coerceValue(schema, raw, &normalized, &coerceError))
        {
            if (error)
            {
                *error = QStringLiteral("导入配置项 %1 非法: %2").arg(schema.key, coerceError);
            }
            return false;
        }
        imported.insert(schema.key, normalized);
    }

    QJsonObject filteredRawValues;
    for (auto it = importedValues.begin(); it != importedValues.end(); ++it)
    {
        if (snapCoveSchemas_.contains(it.key()))
        {
            filteredRawValues.insert(it.key(), it.value());
        }
    }

    snapCoveValues_ = imported;
    snapCoveRawValues_ = filteredRawValues;
    snapCoveDirty_ = true;
    scheduleSave();

    QVector<QString> keys;
    keys.reserve(snapCoveSchemas_.size());
    for (auto it = snapCoveSchemas_.cbegin(); it != snapCoveSchemas_.cend(); ++it)
    {
        keys.append(it.key());
    }
    notifyMany(keys);
    return true;
}

int SnapCoveConfigService::addObserver(
    std::function<void(const QString&, const QVariant&)> observer)
{
    const int token = snapCoveNextObserverToken_++;
    snapCoveObservers_.insert(token, std::move(observer));
    return token;
}

void SnapCoveConfigService::removeObserver(int token)
{
    snapCoveObservers_.remove(token);
}

QVector<SnapCoveConfigItemSchema> SnapCoveConfigService::schemas() const
{
    QVector<SnapCoveConfigItemSchema> result;
    result.reserve(snapCoveSchemas_.size());
    for (auto it = snapCoveSchemas_.cbegin(); it != snapCoveSchemas_.cend(); ++it)
    {
        result.append(it.value());
    }
    std::sort(result.begin(), result.end(),
              [](const auto& left, const auto& right)
              {
                  if (left.page != right.page)
                  {
                      return left.page < right.page;
                  }
                  if (left.group != right.group)
                  {
                      return left.group < right.group;
                  }
                  return left.key < right.key;
              });
    return result;
}

bool SnapCoveConfigService::load(QString* error)
{
    snapCoveRawValues_ = {};
    snapCoveValues_.clear();
    snapCoveDirty_ = false;
    snapCoveMainFileCorrupt_ = false;

    QJsonObject root;
    bool loaded = false;
    QStringList problems;

    const bool mainExists =
        !snapCoveConfigPath_.isEmpty() && QFileInfo::exists(snapCoveConfigPath_);
    if (mainExists)
    {
        QString mainError;
        if (loadFile(snapCoveConfigPath_, &root, &mainError) && migrate(&root, &mainError))
        {
            loaded = true;
        }
        else
        {
            snapCoveMainFileCorrupt_ = true;
            problems.append(QStringLiteral("主配置: %1").arg(mainError));
            SNAPCOVE_LOG_WARN(logcategory::Config,
                              QStringLiteral("主配置损坏，尝试备份: %1").arg(mainError));
            recoverCorruptMainFile();
        }
    }

    if (!loaded && !snapCoveBackupPath_.isEmpty() && QFileInfo::exists(snapCoveBackupPath_))
    {
        QJsonObject backupRoot;
        QString backupError;
        if (loadFile(snapCoveBackupPath_, &backupRoot, &backupError) &&
            migrate(&backupRoot, &backupError))
        {
            root = backupRoot;
            loaded = true;
            snapCoveDirty_ = true;
            SNAPCOVE_LOG_INFO(logcategory::Config, QStringLiteral("已从配置备份恢复"));
        }
        else
        {
            problems.append(QStringLiteral("备份配置: %1").arg(backupError));
            SNAPCOVE_LOG_ERROR(logcategory::Config,
                               QStringLiteral("配置备份也损坏: %1").arg(backupError));
        }
    }

    if (!loaded)
    {
        root = QJsonObject{};
        root.insert(QStringLiteral("version"), currentFileVersion);
        root.insert(QStringLiteral("values"), QJsonObject{});
        if (mainExists)
        {
            SNAPCOVE_LOG_ERROR(logcategory::Config, QStringLiteral("无法恢复配置，使用默认值"));
        }
    }

    snapCoveRawValues_ = root.value(QStringLiteral("values")).toObject();

    if (snapCoveDirty_)
    {
        scheduleSave();
    }
    if (!problems.isEmpty() && error)
    {
        *error = problems.join(QStringLiteral("; "));
    }
    return true;
}

bool SnapCoveConfigService::loadFile(const QString& path, QJsonObject* root, QString* error) const
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
    {
        if (error)
        {
            *error = QStringLiteral("无法打开配置文件: %1").arg(path);
        }
        return false;
    }

    QJsonParseError parseError{};
    const QJsonDocument document = QJsonDocument::fromJson(file.readAll(), &parseError);
    if (parseError.error != QJsonParseError::NoError)
    {
        if (error)
        {
            *error = QStringLiteral("配置文件 JSON 错误: %1").arg(parseError.errorString());
        }
        return false;
    }
    if (!document.isObject())
    {
        if (error)
        {
            *error = QStringLiteral("配置文件根节点不是对象");
        }
        return false;
    }

    *root = document.object();
    return true;
}

bool SnapCoveConfigService::migrate(QJsonObject* root, QString* error) const
{
    int version = root->value(QStringLiteral("version")).toInt(0);
    if (version < 0)
    {
        if (error)
        {
            *error = QStringLiteral("配置版本号非法: %1").arg(version);
        }
        return false;
    }
    if (version > currentFileVersion)
    {
        if (error)
        {
            *error = QStringLiteral("配置版本 %1 高于当前支持版本 %2")
                         .arg(version)
                         .arg(currentFileVersion);
        }
        return false;
    }

    for (int from = version; from < currentFileVersion; ++from)
    {
        if (from == 0)
        {
            QJsonObject values = root->value(QStringLiteral("values")).toObject();
            if (values.isEmpty())
            {
                for (auto it = root->begin(); it != root->end(); ++it)
                {
                    if (it.key() != QStringLiteral("version"))
                    {
                        values.insert(it.key(), it.value());
                    }
                }
            }
            root->insert(QStringLiteral("values"), values);
        }
    }

    if (!root->value(QStringLiteral("values")).isObject())
    {
        root->insert(QStringLiteral("values"), QJsonObject{});
    }
    root->insert(QStringLiteral("version"), currentFileVersion);
    return true;
}

bool SnapCoveConfigService::coerceValue(const SnapCoveConfigItemSchema& schema, const QVariant& raw,
                                        QVariant* normalized, QString* error) const
{
    if (!raw.isValid())
    {
        if (error)
        {
            *error = QStringLiteral("值为空");
        }
        return false;
    }

    switch (schema.type)
    {
    case SnapCoveConfigType::Bool:
    {
        if (raw.typeId() == QMetaType::Bool)
        {
            *normalized = raw.toBool();
            return true;
        }
        const QString text = raw.toString().trimmed().toLower();
        if (text == QStringLiteral("true") || text == QStringLiteral("1"))
        {
            *normalized = true;
            return true;
        }
        if (text == QStringLiteral("false") || text == QStringLiteral("0"))
        {
            *normalized = false;
            return true;
        }
        if (error)
        {
            *error = QStringLiteral("不是布尔值");
        }
        return false;
    }
    case SnapCoveConfigType::Int:
    {
        int value = 0;
        if (!snapCoveReadInt(raw, &value))
        {
            if (error)
            {
                *error = QStringLiteral("不是整数");
            }
            return false;
        }
        if (schema.constraints.contains(QStringLiteral("min")))
        {
            value = std::max(value, schema.constraints.value(QStringLiteral("min")).toInt());
        }
        if (schema.constraints.contains(QStringLiteral("max")))
        {
            value = std::min(value, schema.constraints.value(QStringLiteral("max")).toInt());
        }
        *normalized = value;
        return true;
    }
    case SnapCoveConfigType::Double:
    {
        double value = 0.0;
        if (!snapCoveReadDouble(raw, &value))
        {
            if (error)
            {
                *error = QStringLiteral("不是浮点数");
            }
            return false;
        }
        if (schema.constraints.contains(QStringLiteral("min")))
        {
            value = std::max(value, schema.constraints.value(QStringLiteral("min")).toDouble());
        }
        if (schema.constraints.contains(QStringLiteral("max")))
        {
            value = std::min(value, schema.constraints.value(QStringLiteral("max")).toDouble());
        }
        *normalized = value;
        return true;
    }
    case SnapCoveConfigType::String:
    {
        const QString text = raw.toString();
        if (text.size() > 65536)
        {
            if (error)
            {
                *error = QStringLiteral("字符串过长");
            }
            return false;
        }
        *normalized = text;
        return true;
    }
    case SnapCoveConfigType::Enum:
    {
        const QStringList options = snapCoveEnumOptions(schema.constraints);
        if (options.isEmpty())
        {
            if (error)
            {
                *error = QStringLiteral("枚举缺少 options");
            }
            return false;
        }
        const QString text = raw.toString().trimmed();
        if (!options.contains(text))
        {
            if (error)
            {
                *error = QStringLiteral("值 '%1' 不在枚举选项内").arg(text);
            }
            return false;
        }
        *normalized = text;
        return true;
    }
    case SnapCoveConfigType::Color:
    {
        const QColor color(raw.toString().trimmed());
        if (!color.isValid())
        {
            if (error)
            {
                *error = QStringLiteral("颜色值非法");
            }
            return false;
        }
        *normalized = color.name(QColor::HexArgb);
        return true;
    }
    case SnapCoveConfigType::Font:
    {
        *normalized = raw.toString().trimmed();
        return true;
    }
    case SnapCoveConfigType::KeySequence:
    {
        const QString text = raw.toString().trimmed();
        if (text.isEmpty())
        {
            *normalized = QString();
            return true;
        }
        const QKeySequence sequence = QKeySequence::fromString(text, QKeySequence::PortableText);
        if (sequence.isEmpty() || sequence.toString(QKeySequence::PortableText) != text)
        {
            if (error)
            {
                *error = QStringLiteral("快捷键格式非法");
            }
            return false;
        }
        *normalized = sequence.toString(QKeySequence::PortableText);
        return true;
    }
    case SnapCoveConfigType::Path:
    {
        *normalized = raw.toString().trimmed();
        return true;
    }
    case SnapCoveConfigType::StringList:
    {
        QStringList values;
        if (raw.typeId() == QMetaType::QStringList)
        {
            values = raw.toStringList();
        }
        else if (raw.typeId() == QMetaType::QVariantList)
        {
            for (const QVariant& item : raw.toList())
            {
                values.append(item.toString());
            }
        }
        else
        {
            if (error)
            {
                *error = QStringLiteral("不是字符串列表");
            }
            return false;
        }
        *normalized = values;
        return true;
    }
    }

    if (error)
    {
        *error = QStringLiteral("未知配置类型");
    }
    return false;
}

QJsonObject SnapCoveConfigService::buildValuesObject(bool includeSecrets) const
{
    QJsonObject values = includeSecrets ? snapCoveRawValues_ : QJsonObject{};
    for (auto it = snapCoveSchemas_.cbegin(); it != snapCoveSchemas_.cend(); ++it)
    {
        const bool secret = snapCoveIsSecretSchema(it.value());
        if (!includeSecrets && secret)
        {
            values.remove(it.key());
            continue;
        }
        const QVariant value = snapCoveValues_.value(it.key());
        if (value.isValid())
        {
            values.insert(it.key(), QJsonValue::fromVariant(value));
        }
    }
    return values;
}

void SnapCoveConfigService::scheduleSave()
{
    if (!snapCoveAutoSaveEnabled_ || !snapCoveDirty_)
    {
        return;
    }
    snapCoveSaveTimer_.start();
}

void SnapCoveConfigService::notifyChanged(const QString& key, const QVariant& value)
{
    QVector<std::function<void(const QString&, const QVariant&)>> observers;
    observers.reserve(snapCoveObservers_.size());
    for (const auto& observer : snapCoveObservers_)
    {
        observers.append(observer);
    }
    for (const auto& observer : observers)
    {
        try
        {
            observer(key, value);
        }
        catch (const std::exception& exception)
        {
            SNAPCOVE_LOG_ERROR(logcategory::Config,
                               QStringLiteral("配置观察者异常 key=%1 error=%2")
                                   .arg(key, QString::fromUtf8(exception.what())));
        }
        catch (...)
        {
            SNAPCOVE_LOG_ERROR(logcategory::Config,
                               QStringLiteral("配置观察者未知异常 key=%1").arg(key));
        }
    }

    if (snapCoveEventBus_)
    {
        snapCoveEventBus_->publish(QStringLiteral("snapcove.config.changed"),
                                   snapCovePayload(key, value));
    }
}

void SnapCoveConfigService::notifyMany(const QVector<QString>& keys)
{
    for (const QString& key : keys)
    {
        notifyChanged(key, snapCoveValues_.value(key));
    }
}

bool SnapCoveConfigService::writeJsonFile(const QString& path, const QJsonObject& root,
                                          QString* error) const
{
    const QString directory = QFileInfo(path).absolutePath();
    if (!directory.isEmpty() && !QDir().mkpath(directory))
    {
        if (error)
        {
            *error = QStringLiteral("无法创建配置目录: %1").arg(directory);
        }
        return false;
    }

    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly))
    {
        if (error)
        {
            *error = QStringLiteral("无法写入配置文件: %1").arg(path);
        }
        return false;
    }

#if !defined(Q_OS_WIN)
    if (!file.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner))
    {
        if (error)
        {
            *error = QStringLiteral("无法设置配置文件权限: %1").arg(path);
        }
        file.cancelWriting();
        return false;
    }
#endif
    const QByteArray json = QJsonDocument(root).toJson(QJsonDocument::Indented);
    if (file.write(json) != json.size())
    {
        if (error)
        {
            *error = QStringLiteral("写入配置文件失败: %1").arg(path);
        }
        file.cancelWriting();
        return false;
    }
    if (!file.commit())
    {
        if (error)
        {
            *error = QStringLiteral("提交配置文件失败: %1").arg(path);
        }
        return false;
    }
    return true;
}

void SnapCoveConfigService::recoverCorruptMainFile()
{
    if (snapCoveConfigPath_.isEmpty() || !QFileInfo::exists(snapCoveConfigPath_))
    {
        return;
    }
    const QString suffix = QDateTime::currentDateTime().toString(QStringLiteral("yyyyMMdd-HHmmss"));
    QString target = QStringLiteral("%1.corrupt-%2").arg(snapCoveConfigPath_, suffix);
    int counter = 1;
    while (QFileInfo::exists(target))
    {
        target = QStringLiteral("%1.corrupt-%2-%3").arg(snapCoveConfigPath_, suffix).arg(counter++);
    }
    if (QFile::rename(snapCoveConfigPath_, target))
    {
        SNAPCOVE_LOG_WARN(logcategory::Config,
                          QStringLiteral("损坏的配置已备份为: %1").arg(target));
    }
}

bool SnapCoveConfigService::flush(QString* error)
{
    if (!snapCoveInitialized_)
    {
        if (error)
        {
            *error = QStringLiteral("配置服务未初始化");
        }
        return false;
    }
    if (!snapCoveDirty_ && QFileInfo::exists(snapCoveConfigPath_))
    {
        return true;
    }

    const QString directory = QFileInfo(snapCoveConfigPath_).absolutePath();
    if (!QDir().mkpath(directory))
    {
        if (error)
        {
            *error = QStringLiteral("无法创建配置目录: %1").arg(directory);
        }
        return false;
    }

    QJsonObject root;
    root.insert(QStringLiteral("version"), currentFileVersion);
    root.insert(QStringLiteral("values"), buildValuesObject());
    if (!writeJsonFile(snapCoveConfigPath_, root, error))
    {
        return false;
    }

    if (!snapCoveMainFileCorrupt_ && !snapCoveBackupPath_.isEmpty())
    {
        QFile source(snapCoveConfigPath_);
        QSaveFile backup(snapCoveBackupPath_);
        const bool sourceOpened = source.open(QIODevice::ReadOnly);
        const bool backupOpened = sourceOpened && backup.open(QIODevice::WriteOnly);
        bool copied = false;
        if (backupOpened)
        {
            const QByteArray payload = source.readAll();
            bool permissionsOk = true;
#if !defined(Q_OS_WIN)
            permissionsOk =
                backup.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner);
#endif
            if (permissionsOk && !payload.isEmpty() && backup.write(payload) == payload.size())
            {
                copied = backup.commit();
            }
            else
            {
                backup.cancelWriting();
            }
        }
        if (!copied)
        {
            SNAPCOVE_LOG_WARN(logcategory::Config,
                              QStringLiteral("备份配置失败: %1").arg(snapCoveBackupPath_));
        }
    }

    snapCoveDirty_ = false;
    snapCoveMainFileCorrupt_ = false;
    SNAPCOVE_LOG_INFO(logcategory::Config,
                      QStringLiteral("配置已保存: %1").arg(snapCoveConfigPath_));
    return true;
}

}
