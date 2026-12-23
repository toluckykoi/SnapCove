// @Author      ：幸运锦鲤
// @Time        : 2026-12-03
// @version     : C++
// @Update time : 2026-12-23
// @Description : 开机自启管理

#pragma once

#include <QString>

namespace snapcove
{

class SnapCoveAutostartService
{
  public:
    SnapCoveAutostartService();
    ~SnapCoveAutostartService();

    bool setEnabled(bool enabled, QString* error);
    bool isEnabled() const;

  private:
    bool snapCoveEnable(QString* error);
    bool snapCoveDisable(QString* error);
    bool snapCoveIsEnabled() const;
};

}
