// @Author      ：幸运锦鲤
// @Time        : 2026-12-05
// @version     : C++
// @Update time : 2026-12-23
// @Description : 弹出层管理与圆角菜单

#pragma once

#include <QObject>

class QMenu;

namespace snapcove
{

class SnapCovePopupLayer final : public QObject
{
  public:
    static void install();
    static void promoteVisiblePopups();

    bool eventFilter(QObject* watched, QEvent* event) override;
};

void snapCoveApplyRoundedMenu(QMenu* menu);

}
