// @Author      ：幸运锦鲤
// @Time        : 2027-01-01
// @version     : C++
// @Update time : 2027-01-01
// @Description : GNOME 自定义快捷键同步（Wayland 会话全局热键）

#pragma once

#include <QKeySequence>
#include <QString>

namespace snapcove
{

class SnapCoveGnomeShortcutSync
{
  public:
    static bool available(QString* reason = nullptr);
    static QString acceleratorForSequence(const QKeySequence& sequence, bool* ok = nullptr);
    static QString commandForAction(const QString& actionId);
    static bool registerShortcut(const QString& actionId, const QString& name,
                                 const QString& accelerator, QString* error);
    static bool unregisterShortcut(const QString& actionId, QString* error);
    static void unregisterAll();
    static bool isRegistered(const QString& actionId);
};

}
