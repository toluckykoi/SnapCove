// @Author      ：幸运锦鲤
// @Time        : 2026-11-12
// @version     : C++
// @Update time : 2026-12-23
// @Description : 事件总线接口与事件结构

#pragma once

#include <snapcove/SnapCoveService.h>

#include <QString>
#include <QVariantMap>

#include <functional>

namespace snapcove
{

struct SnapCoveEvent
{
    QString topic;
    QVariantMap payload;
};

using SnapCoveEventHandler = std::function<void(const SnapCoveEvent&)>;

class SnapCoveEventBusInterface : public SnapCoveService
{
  public:
    ~SnapCoveEventBusInterface() override = default;

    virtual int subscribe(const QString& topic, SnapCoveEventHandler handler) = 0;
    virtual void unsubscribe(int token) = 0;
    virtual void publish(const QString& topic, const QVariantMap& payload = {}) = 0;
};

}
