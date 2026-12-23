// @Author      ：幸运锦鲤
// @Time        : 2026-11-12
// @version     : C++
// @Update time : 2026-12-23
// @Description : 配置项类型与配置项描述结构

#pragma once

#include <QString>
#include <QVariant>
#include <QVariantMap>

namespace snapcove
{

enum class SnapCoveConfigType
{
    Bool,
    Int,
    Double,
    String,
    Enum,
    Color,
    Font,
    KeySequence,
    Path,
    StringList
};

struct SnapCoveConfigItemSchema
{
    QString key;
    SnapCoveConfigType type = SnapCoveConfigType::String;
    QVariant defaultValue;
    QString page;
    QString group;
    QString labelKey;
    QString descriptionKey;
    QVariantMap constraints;
    QString widget;
    QString shortcutScope;
    bool restartRequired = false;
};

inline SnapCoveConfigItemSchema snapCoveConfigItem(const QString& key, SnapCoveConfigType type,
                                                   const QString& page, const QString& group,
                                                   const QString& labelKey,
                                                   const QVariant& defaultValue)
{
    SnapCoveConfigItemSchema item;
    item.key = key;
    item.type = type;
    item.defaultValue = defaultValue;
    item.page = page;
    item.group = group;
    item.labelKey = labelKey;
    return item;
}

inline SnapCoveConfigItemSchema snapCoveConfigEnumItem(const QString& key, const QString& page,
                                                       const QString& group,
                                                       const QString& labelKey,
                                                       const QStringList& options,
                                                       const QString& defaultValue)
{
    SnapCoveConfigItemSchema item =
        snapCoveConfigItem(key, SnapCoveConfigType::Enum, page, group, labelKey, defaultValue);
    item.constraints.insert(QStringLiteral("options"), options);
    return item;
}

inline SnapCoveConfigItemSchema snapCoveConfigIntItem(const QString& key, const QString& page,
                                                      const QString& group, const QString& labelKey,
                                                      int defaultValue, int minimum, int maximum)
{
    SnapCoveConfigItemSchema item =
        snapCoveConfigItem(key, SnapCoveConfigType::Int, page, group, labelKey, defaultValue);
    item.constraints.insert(QStringLiteral("min"), minimum);
    item.constraints.insert(QStringLiteral("max"), maximum);
    return item;
}

}
