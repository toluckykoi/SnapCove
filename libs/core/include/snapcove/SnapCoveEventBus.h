// @Author      ：幸运锦鲤
// @Time        : 2026-11-12
// @version     : C++
// @Update time : 2026-12-23
// @Description : 事件总线实现

#pragma once

#include <snapcove/SnapCoveEventBusInterface.h>

#include <QHash>
#include <QObject>

namespace snapcove
{

class SnapCoveEventBus final : public QObject, public SnapCoveEventBusInterface
{
    Q_OBJECT

  public:
    explicit SnapCoveEventBus(QObject* parent = nullptr);
    ~SnapCoveEventBus() override;

    int subscribe(const QString& topic, SnapCoveEventHandler handler) override;
    void unsubscribe(int token) override;
    void publish(const QString& topic, const QVariantMap& payload = {}) override;

  signals:
    void snapCoveEventQueued(const QString& topic, const QVariantMap& payload);

  private:
    struct Subscription
    {
        QString topic;
        SnapCoveEventHandler handler;
    };

    void dispatch(const QString& topic, const QVariantMap& payload);
    static bool matches(const QString& pattern, const QString& topic);

    QHash<int, Subscription> snapCoveSubscriptions_;
    int snapCoveNextToken_ = 1;
};

}
