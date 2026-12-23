// @Author      ：幸运锦鲤
// @Time        : 2026-11-12
// @version     : C++
// @Update time : 2026-12-23
// @Description : 存储服务接口

#pragma once

#include <snapcove/SnapCoveService.h>

#include <QString>

namespace snapcove
{

class SnapCoveStorageServiceInterface : public SnapCoveService
{
  public:
    ~SnapCoveStorageServiceInterface() override = default;

    virtual QString appDataDir() const = 0;
    virtual QString appCacheDir() const = 0;

    virtual QString pluginDataDir(const QString& pluginId) = 0;
};

}
