// @Author      ：幸运锦鲤
// @Time        : 2026-11-22
// @version     : C++
// @Update time : 2026-12-23
// @Description : 自定义工具提示

#pragma once

#include <QObject>

namespace snapcove
{

class SnapCoveToolTip final : public QObject
{
  public:
    static void install();

    static void applyTheme(bool dark);

    bool eventFilter(QObject* watched, QEvent* event) override;
};

}
