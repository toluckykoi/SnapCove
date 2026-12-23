// @Author      ：幸运锦鲤
// @Time        : 2026-11-12
// @version     : C++
// @Update time : 2026-12-23
// @Description : 插件接口定义

#pragma once

#include <snapcove/SnapCovePluginApi.h>

#include <QString>
#include <QtPlugin>

namespace snapcove
{

class SnapCovePluginContext;

class SnapCovePluginInterface
{
  public:
    virtual ~SnapCovePluginInterface() = default;

    virtual bool initialize(SnapCovePluginContext* context, QString* error) = 0;
    virtual bool start(QString* error) = 0;
    virtual bool stop(QString* error) = 0;
    virtual void shutdown() noexcept = 0;
};

}

Q_DECLARE_INTERFACE(snapcove::SnapCovePluginInterface, SNAPCOVE_PLUGIN_INTERFACE_IID)
