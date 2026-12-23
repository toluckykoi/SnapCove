// @Author      ：幸运锦鲤
// @Time        : 2026-11-12
// @version     : C++
// @Update time : 2026-12-23
// @Description : 存储服务实现

#pragma once

#include <snapcove/SnapCoveStorageServiceInterface.h>

#include <QString>

namespace snapcove
{

class SnapCoveStorageService final : public SnapCoveStorageServiceInterface
{
  public:
    SnapCoveStorageService(QString appDataDir, QString appCacheDir);

    QString appDataDir() const override;
    QString appCacheDir() const override;
    QString pluginDataDir(const QString& pluginId) override;

    static QString sanitizedPluginId(const QString& pluginId);

  private:
    QString snapCoveAppDataDir_;
    QString snapCoveAppCacheDir_;
};

}
