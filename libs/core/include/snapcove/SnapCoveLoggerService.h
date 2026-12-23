// @Author      ：幸运锦鲤
// @Time        : 2026-11-12
// @version     : C++
// @Update time : 2026-12-23
// @Description : 日志服务实现

#pragma once

#include <snapcove/SnapCoveLoggerInterface.h>

#include <QString>

namespace snapcove
{

class SnapCoveLoggerService final : public SnapCoveLoggerInterface
{
  public:
    explicit SnapCoveLoggerService(QString category);

    void log(SnapCoveLogLevel level, const QString& message) override;

  private:
    QString snapCoveCategory_;
};

}
