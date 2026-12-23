// @Author      ：幸运锦鲤
// @Time        : 2026-11-30
// @version     : C++
// @Update time : 2026-12-23
// @Description : 应用运行模式（交互 / 命令行）的全局访问接口

#pragma once

namespace snapcove
{

enum class SnapCoveApplicationMode
{
    Interactive,
    CommandLine
};

void setApplicationMode(SnapCoveApplicationMode mode);
SnapCoveApplicationMode applicationMode();

inline bool isInteractiveApplication()
{
    return applicationMode() == SnapCoveApplicationMode::Interactive;
}

}
