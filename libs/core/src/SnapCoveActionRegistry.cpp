// @Author      ：幸运锦鲤
// @Time        : 2026-11-12
// @version     : C++
// @Update time : 2026-12-23
// @Description : 动作注册表实现

#include <snapcove/SnapCoveActionRegistry.h>

#include <snapcove/SnapCoveLog.h>

#include <QRegularExpression>

#include <algorithm>
#include <exception>

namespace snapcove
{

SnapCoveActionRegistry::SnapCoveActionRegistry(QObject* parent) : QObject(parent) {}

SnapCoveActionRegistry::~SnapCoveActionRegistry() = default;

bool SnapCoveActionRegistry::registerAction(const SnapCoveActionDescriptor& action, QString* error)
{
    if (!isValidActionId(action.id))
    {
        if (error)
        {
            *error = QStringLiteral("动作 ID 非法（必须为 snapcove.<domain>.<verb>）: %1")
                         .arg(action.id);
        }
        return false;
    }
    if (action.titleKey.isEmpty())
    {
        if (error)
        {
            *error = QStringLiteral("动作缺少 titleKey: %1").arg(action.id);
        }
        return false;
    }
    if (!action.handler)
    {
        if (error)
        {
            *error = QStringLiteral("动作缺少处理函数: %1").arg(action.id);
        }
        return false;
    }
    if (snapCoveActions_.contains(action.id))
    {
        if (error)
        {
            *error = QStringLiteral("动作 ID 重复: %1").arg(action.id);
        }
        return false;
    }

    const int scope = static_cast<int>(action.scope);
    QHash<QString, QString>& owners = snapCoveShortcutOwners_[scope];

    for (const QKeySequence& sequence : action.defaultShortcuts)
    {
        if (sequence.isEmpty())
        {
            continue;
        }
        const QString text = sequence.toString(QKeySequence::PortableText);
        const auto ownerIt = owners.constFind(text);
        if (ownerIt != owners.constEnd() && ownerIt.value() != action.id)
        {
            const QString warning =
                QStringLiteral("快捷键冲突：%1 同时分配给 %2 与 %3（作用域 %4），后者不自动绑定")
                    .arg(text, ownerIt.value(), action.id, scopeKey(action.scope));
            snapCoveShortcutWarnings_.append(warning);
            SNAPCOVE_LOG_WARN(logcategory::Action, warning);
            continue;
        }
        owners.insert(text, action.id);
    }

    snapCoveActions_.insert(action.id, action);
    emit snapCoveActionRegistered(action.id);
    return true;
}

bool SnapCoveActionRegistry::unregisterAction(const QString& id)
{
    const auto it = snapCoveActions_.find(id);
    if (it == snapCoveActions_.end())
    {
        return false;
    }
    removeShortcutBindings(it.value());
    snapCoveActions_.erase(it);
    snapCoveShortcutWarnings_.erase(
        std::remove_if(snapCoveShortcutWarnings_.begin(), snapCoveShortcutWarnings_.end(),
                       [&id](const QString& warning) { return warning.contains(id); }),
        snapCoveShortcutWarnings_.end());
    SNAPCOVE_LOG_INFO(logcategory::Action, QStringLiteral("移除动作: %1").arg(id));
    return true;
}

bool SnapCoveActionRegistry::trigger(const QString& id, const SnapCoveActionContext& context)
{
    const auto it = snapCoveActions_.constFind(id);
    if (it == snapCoveActions_.constEnd())
    {
        SNAPCOVE_LOG_WARN(logcategory::Action, QStringLiteral("触发不存在的动作: %1").arg(id));
        emit snapCoveActionTriggered(id, false);
        return false;
    }

    bool success = false;
    const std::function<void(const SnapCoveActionContext&)> handler = it.value().handler;
    try
    {
        handler(context);
        success = true;
    }
    catch (const std::exception& exception)
    {
        SNAPCOVE_LOG_ERROR(
            logcategory::Action,
            QStringLiteral("动作 %1 抛出异常: %2").arg(id, QString::fromUtf8(exception.what())));
    }
    catch (...)
    {
        SNAPCOVE_LOG_ERROR(logcategory::Action, QStringLiteral("动作 %1 抛出未知异常").arg(id));
    }

    emit snapCoveActionTriggered(id, success);
    return success;
}

bool SnapCoveActionRegistry::hasAction(const QString& id) const
{
    return snapCoveActions_.contains(id);
}

QVector<SnapCoveActionDescriptor> SnapCoveActionRegistry::actions(SnapCoveActionScope scope) const
{
    QVector<SnapCoveActionDescriptor> result;
    for (auto it = snapCoveActions_.cbegin(); it != snapCoveActions_.cend(); ++it)
    {
        if (it.value().scope == scope)
        {
            result.append(it.value());
        }
    }
    std::sort(result.begin(), result.end(),
              [](const auto& left, const auto& right)
              {
                  if (left.order != right.order)
                  {
                      return left.order < right.order;
                  }
                  return left.id < right.id;
              });
    return result;
}

std::optional<SnapCoveActionDescriptor> SnapCoveActionRegistry::action(const QString& id) const
{
    const auto it = snapCoveActions_.constFind(id);
    if (it == snapCoveActions_.constEnd())
    {
        return std::nullopt;
    }
    return it.value();
}

QStringList SnapCoveActionRegistry::shortcutWarnings() const
{
    return snapCoveShortcutWarnings_;
}

QString SnapCoveActionRegistry::scopeKey(SnapCoveActionScope scope)
{
    switch (scope)
    {
    case SnapCoveActionScope::Global:
        return QStringLiteral("global");
    case SnapCoveActionScope::CaptureOverlay:
        return QStringLiteral("capture-overlay");
    case SnapCoveActionScope::Editor:
        return QStringLiteral("editor");
    case SnapCoveActionScope::Pin:
        return QStringLiteral("pin");
    case SnapCoveActionScope::Clipboard:
        return QStringLiteral("clipboard");
    }
    return QStringLiteral("unknown");
}

bool SnapCoveActionRegistry::isValidActionId(const QString& id)
{
    if (id.size() < 9 || id.size() > 160 || !id.startsWith(QStringLiteral("snapcove.")))
    {
        return false;
    }
    static const QRegularExpression pattern(QStringLiteral("^[A-Za-z0-9._-]+$"));
    return pattern.match(id).hasMatch() && !id.contains(QStringLiteral("..")) &&
           !id.endsWith(QLatin1Char('.'));
}

void SnapCoveActionRegistry::removeShortcutBindings(const SnapCoveActionDescriptor& action)
{
    const int scope = static_cast<int>(action.scope);
    auto scopeIt = snapCoveShortcutOwners_.find(scope);
    if (scopeIt == snapCoveShortcutOwners_.end())
    {
        return;
    }
    for (const QKeySequence& sequence : action.defaultShortcuts)
    {
        const QString text = sequence.toString(QKeySequence::PortableText);
        if (scopeIt.value().value(text) == action.id)
        {
            scopeIt.value().remove(text);
        }
    }
}

}
