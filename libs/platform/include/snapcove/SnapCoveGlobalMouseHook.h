// @Author      ：幸运锦鲤
// @Time        : 2026-11-16
// @version     : C++
// @Update time : 2026-12-23
// @Description : 全局鼠标钩子

#pragma once

#include <snapcove/SnapCovePlatformServiceInterface.h>

#include <QPoint>
#include <QString>

#include <functional>
#include <memory>

namespace snapcove
{

class SnapCoveGlobalMouseHook final
{
  public:
    using WheelHandler =
        std::function<void(int delta, const QPoint& screenPoint, SnapCoveScrollAxis axis)>;

    SnapCoveGlobalMouseHook();
    ~SnapCoveGlobalMouseHook();

    bool install(WheelHandler handler, QString* error = nullptr);
    void uninstall();
    bool isInstalled() const;

  private:
    class Impl;
    std::unique_ptr<Impl> snapCoveImpl_;
};

}
