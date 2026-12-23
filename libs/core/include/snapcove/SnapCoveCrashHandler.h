// @Author      ：幸运锦鲤
// @Time        : 2026-11-12
// @version     : C++
// @Update time : 2026-12-23
// @Description : 崩溃捕获与崩溃日志处理

#pragma once

#include <QString>
#include <QStringList>

namespace snapcove
{

class SnapCoveCrashHandler final
{
  public:
    static bool install(const QString& logDirectory, const QString& appVersion, QString* error);
    static void uninstall();

    static QStringList crashFiles();
    static QString lastCrashFile();

    static void recordTrace(const char* line);

  private:
    SnapCoveCrashHandler() = delete;
};

}
