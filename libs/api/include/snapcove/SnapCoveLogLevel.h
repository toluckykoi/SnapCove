// @Author      ：幸运锦鲤
// @Time        : 2026-11-12
// @version     : C++
// @Update time : 2026-12-23
// @Description : 日志级别枚举与名称转换

#pragma once

namespace snapcove
{

enum class SnapCoveLogLevel
{
    Trace = 0,
    Debug = 1,
    Info = 2,
    Warning = 3,
    Error = 4,
    Critical = 5
};

inline const char* snapCoveLogLevelName(SnapCoveLogLevel level)
{
    switch (level)
    {
    case SnapCoveLogLevel::Trace:
        return "TRACE";
    case SnapCoveLogLevel::Debug:
        return "DEBUG";
    case SnapCoveLogLevel::Info:
        return "INFO";
    case SnapCoveLogLevel::Warning:
        return "WARN";
    case SnapCoveLogLevel::Error:
        return "ERROR";
    case SnapCoveLogLevel::Critical:
        return "CRIT";
    }
    return "UNKNOWN";
}

}
