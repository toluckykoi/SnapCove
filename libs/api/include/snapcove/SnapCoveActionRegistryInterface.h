// @Author      ：幸运锦鲤
// @Time        : 2026-11-12
// @version     : C++
// @Update time : 2026-12-23
// @Description : 动作注册表接口，管理动作的注册、查询与触发

#pragma once

#include <snapcove/SnapCoveActionTypes.h>
#include <snapcove/SnapCoveService.h>

#include <QString>
#include <QVector>

#include <optional>

namespace snapcove
{

class SnapCoveActionRegistryInterface : public SnapCoveService
{
  public:
    ~SnapCoveActionRegistryInterface() override = default;

    virtual bool registerAction(const SnapCoveActionDescriptor& action, QString* error) = 0;
    virtual bool unregisterAction(const QString& id) = 0;
    virtual bool trigger(const QString& id, const SnapCoveActionContext& context = {}) = 0;
    virtual bool hasAction(const QString& id) const = 0;
    virtual QVector<SnapCoveActionDescriptor> actions(SnapCoveActionScope scope) const = 0;
    virtual std::optional<SnapCoveActionDescriptor> action(const QString& id) const = 0;
};

}
