// @Author      ：幸运锦鲤
// @Time        : 2026-11-17
// @version     : C++
// @Update time : 2026-12-23
// @Description : 全局输入事件钩子

#pragma once

#include <snapcove/SnapCoveRecordTypes.h>

#include <QString>

#include <functional>
#include <memory>

namespace snapcove
{

class SnapCoveInputEventHook final
{
  public:
    using MouseHandler = std::function<void(const SnapCoveTrackEvent& event)>;
    using KeyboardHandler = std::function<void(const SnapCoveTrackEvent& event)>;

    SnapCoveInputEventHook();
    ~SnapCoveInputEventHook();

    SnapCoveInputEventHook(const SnapCoveInputEventHook&) = delete;
    SnapCoveInputEventHook& operator=(const SnapCoveInputEventHook&) = delete;

    bool installMouse(MouseHandler handler, QString* error = nullptr);
    void uninstallMouse();
    bool mouseInstalled() const;

    bool installKeyboard(KeyboardHandler handler, QString* error = nullptr);
    void uninstallKeyboard();
    bool keyboardInstalled() const;

  private:
    class Impl;
    std::unique_ptr<Impl> snapCoveImpl_;
};

}
