// @Author      ：幸运锦鲤
// @Time        : 2026-11-12
// @version     : C++
// @Update time : 2026-12-23
// @Description : 应用数据与配置路径管理

#pragma once

#include <QString>

namespace snapcove
{

class SnapCoveAppPaths final
{
  public:
    static bool initialize(QString* error);
    static bool isInitialized();

    static QString dataDir();
    static QString configDir();
    static QString historyDir();
    static QString logDir();
    static QString pluginDir();
    static QString cacheDir();

    static QString configFilePath();
    static QString configBackupFilePath();
    static QString pluginStateFilePath();
    static QString windowStateFilePath();

  private:
    SnapCoveAppPaths() = delete;
};

}
