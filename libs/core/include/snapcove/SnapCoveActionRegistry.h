// @Author      ：幸运锦鲤
// @Time        : 2026-11-12
// @version     : C++
// @Update time : 2026-12-23
// @Description : 动作注册表实现

#pragma once

#include <snapcove/SnapCoveActionRegistryInterface.h>

#include <QHash>
#include <QMap>
#include <QObject>
#include <QStringList>

namespace snapcove
{

class SnapCoveActionRegistry final : public QObject, public SnapCoveActionRegistryInterface
{
    Q_OBJECT

  public:
    explicit SnapCoveActionRegistry(QObject* parent = nullptr);
    ~SnapCoveActionRegistry() override;

    bool registerAction(const SnapCoveActionDescriptor& action, QString* error) override;
    bool unregisterAction(const QString& id) override;
    bool trigger(const QString& id, const SnapCoveActionContext& context = {}) override;
    bool hasAction(const QString& id) const override;
    QVector<SnapCoveActionDescriptor> actions(SnapCoveActionScope scope) const override;
    std::optional<SnapCoveActionDescriptor> action(const QString& id) const override;

    QStringList shortcutWarnings() const;
    static QString scopeKey(SnapCoveActionScope scope);

  signals:
    void snapCoveActionRegistered(const QString& id);
    void snapCoveActionTriggered(const QString& id, bool success);

  private:
    static bool isValidActionId(const QString& id);
    void removeShortcutBindings(const SnapCoveActionDescriptor& action);

    QMap<QString, SnapCoveActionDescriptor> snapCoveActions_;
    QHash<int, QHash<QString, QString>> snapCoveShortcutOwners_;
    QStringList snapCoveShortcutWarnings_;
};

}
