// @Author      ：幸运锦鲤
// @Time        : 2026-11-12
// @version     : C++
// @Update time : 2026-12-23
// @Description : 日志服务接口

#pragma once

#include <snapcove/SnapCoveLogLevel.h>
#include <snapcove/SnapCoveService.h>

#include <QString>

namespace snapcove
{

class SnapCoveLoggerInterface : public SnapCoveService
{
  public:
    ~SnapCoveLoggerInterface() override = default;

    virtual void log(SnapCoveLogLevel level, const QString& message) = 0;

    void trace(const QString& message)
    {
        log(SnapCoveLogLevel::Trace, message);
    }
    void debug(const QString& message)
    {
        log(SnapCoveLogLevel::Debug, message);
    }
    void info(const QString& message)
    {
        log(SnapCoveLogLevel::Info, message);
    }
    void warning(const QString& message)
    {
        log(SnapCoveLogLevel::Warning, message);
    }
    void error(const QString& message)
    {
        log(SnapCoveLogLevel::Error, message);
    }
    void critical(const QString& message)
    {
        log(SnapCoveLogLevel::Critical, message);
    }
};

}
