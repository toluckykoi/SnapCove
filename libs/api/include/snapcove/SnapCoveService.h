// @Author      ：幸运锦鲤
// @Time        : 2026-11-12
// @version     : C++
// @Update time : 2026-12-23
// @Description : 服务基类与服务标识枚举

#pragma once

namespace snapcove
{

class SnapCoveService
{
  public:
    virtual ~SnapCoveService() = default;
};

enum class SnapCoveServiceId
{
    Logger = 1,
    Config,
    Actions,
    Events,
    Storage,
    Translation,
    Platform,
    Capture,
    Overlay,
    Output,
    Ui,
    Annotations,
    Exporters,
    Editor,
    History,
    LongShot,
    Record
};

}
