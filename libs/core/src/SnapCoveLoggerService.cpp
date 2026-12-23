// @Author      ：幸运锦鲤
// @Time        : 2026-11-12
// @version     : C++
// @Update time : 2026-12-23
// @Description : 日志服务实现

#include <snapcove/SnapCoveLoggerService.h>

#include <snapcove/SnapCoveLog.h>

#include <utility>

namespace snapcove
{

SnapCoveLoggerService::SnapCoveLoggerService(QString category)
    : snapCoveCategory_(std::move(category))
{
}

void SnapCoveLoggerService::log(SnapCoveLogLevel level, const QString& message)
{
    SnapCoveLog::write(level, snapCoveCategory_, message);
}

}
