// @Author      ：幸运锦鲤
// @Time        : 2026-11-30
// @version     : C++
// @Update time : 2026-12-23
// @Description : 应用运行模式全局访问实现

#include <snapcove/SnapCoveApplicationMode.h>

#include <atomic>

namespace snapcove
{

namespace
{

std::atomic<int> snapCoveApplicationMode{static_cast<int>(SnapCoveApplicationMode::Interactive)};

}

void setApplicationMode(SnapCoveApplicationMode mode)
{
    snapCoveApplicationMode.store(static_cast<int>(mode), std::memory_order_release);
}

SnapCoveApplicationMode applicationMode()
{
    return static_cast<SnapCoveApplicationMode>(
        snapCoveApplicationMode.load(std::memory_order_acquire));
}

}
