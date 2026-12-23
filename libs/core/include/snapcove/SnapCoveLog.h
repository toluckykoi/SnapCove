// @Author      ：幸运锦鲤
// @Time        : 2026-11-12
// @version     : C++
// @Update time : 2026-12-23
// @Description : 日志分类与日志输出封装

#pragma once

#include <snapcove/SnapCoveLogLevel.h>

#include <QString>

namespace snapcove
{

namespace logcategory
{
inline constexpr const char* App = "snapcove.app";
inline constexpr const char* Plugin = "snapcove.plugin";
inline constexpr const char* Config = "snapcove.config";
inline constexpr const char* Action = "snapcove.action";
inline constexpr const char* Event = "snapcove.event";
inline constexpr const char* Capture = "snapcove.capture";
inline constexpr const char* Overlay = "snapcove.overlay";
inline constexpr const char* Output = "snapcove.output";
inline constexpr const char* Ui = "snapcove.ui";
inline constexpr const char* Storage = "snapcove.storage";
inline constexpr const char* Translation = "snapcove.i18n";
inline constexpr const char* Platform = "snapcove.platform";
inline constexpr const char* Qt = "snapcove.qt";
}

class SnapCoveLog final
{
  public:
    static bool initialize(const QString& directory, SnapCoveLogLevel minimumLevel, QString* error);
    static void shutdown();

    static void setMinimumLevel(SnapCoveLogLevel level);
    static SnapCoveLogLevel minimumLevel();
    static bool isEnabled(SnapCoveLogLevel level);

    static void write(SnapCoveLogLevel level, const QString& category, const QString& message);
    static QString logFilePath();

  private:
    SnapCoveLog() = delete;
};

}

#define SNAPCOVE_LOG_WRITE(Level, Category, Message)                                               \
    do                                                                                             \
    {                                                                                              \
        if (::snapcove::SnapCoveLog::isEnabled(Level))                                             \
        {                                                                                          \
            ::snapcove::SnapCoveLog::write((Level), (Category), (Message));                        \
        }                                                                                          \
    } while (false)

#define SNAPCOVE_LOG_TRACE(Category, Message)                                                      \
    SNAPCOVE_LOG_WRITE(::snapcove::SnapCoveLogLevel::Trace, Category, Message)
#define SNAPCOVE_LOG_DEBUG(Category, Message)                                                      \
    SNAPCOVE_LOG_WRITE(::snapcove::SnapCoveLogLevel::Debug, Category, Message)
#define SNAPCOVE_LOG_INFO(Category, Message)                                                       \
    SNAPCOVE_LOG_WRITE(::snapcove::SnapCoveLogLevel::Info, Category, Message)
#define SNAPCOVE_LOG_WARN(Category, Message)                                                       \
    SNAPCOVE_LOG_WRITE(::snapcove::SnapCoveLogLevel::Warning, Category, Message)
#define SNAPCOVE_LOG_ERROR(Category, Message)                                                      \
    SNAPCOVE_LOG_WRITE(::snapcove::SnapCoveLogLevel::Error, Category, Message)
#define SNAPCOVE_LOG_CRITICAL(Category, Message)                                                   \
    SNAPCOVE_LOG_WRITE(::snapcove::SnapCoveLogLevel::Critical, Category, Message)
