// @Author      ：幸运锦鲤
// @Time        : 2026-11-12
// @version     : C++
// @Update time : 2026-12-23
// @Description : 运行时诊断信息采集

#pragma once

#include <QJsonObject>
#include <QString>

namespace snapcove
{

class SnapCoveDiagnostics final
{
  public:
    static QJsonObject collect(const QString& appVersion, const QJsonObject& extra = {});

    static bool writeReport(const QString& directory, const QString& appVersion,
                            const QJsonObject& extra, QString* reportPath, QString* error);

  private:
    SnapCoveDiagnostics() = delete;
};

}
