// @Author      ：幸运锦鲤
// @Time        : 2026-11-12
// @version     : C++
// @Update time : 2026-12-23
// @Description : 全局热键注册与管理

#pragma once

#include <QKeySequence>
#include <QString>

#include <functional>
#include <memory>

namespace snapcove
{

class SnapCoveGlobalHotkeyManager final
{
  public:
    SnapCoveGlobalHotkeyManager();
    ~SnapCoveGlobalHotkeyManager();

    bool initialize(QString* error);
    void shutdown();

    bool registerShortcut(const QString& actionId, const QKeySequence& sequence, QString* error);
    void unregisterShortcut(const QString& actionId);
    void unregisterAll();

    void setHandler(std::function<void(const QString&)> handler);
    bool isRegistered(const QString& actionId) const;

  private:
    class Impl;
    std::unique_ptr<Impl> snapCoveImpl_;
};

}
