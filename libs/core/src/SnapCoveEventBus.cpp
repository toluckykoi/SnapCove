// @Author      ：幸运锦鲤
// @Time        : 2026-11-12
// @version     : C++
// @Update time : 2026-12-23
// @Description : 事件总线实现

#include <snapcove/SnapCoveEventBus.h>

#include <snapcove/SnapCoveLog.h>

#include <QVector>

#include <exception>

namespace snapcove
{

SnapCoveEventBus::SnapCoveEventBus(QObject* parent) : QObject(parent)
{
    connect(this, &SnapCoveEventBus::snapCoveEventQueued, this, &SnapCoveEventBus::dispatch);
}

SnapCoveEventBus::~SnapCoveEventBus() = default;

int SnapCoveEventBus::subscribe(const QString& topic, SnapCoveEventHandler handler)
{
    const int token = snapCoveNextToken_++;
    snapCoveSubscriptions_.insert(token, Subscription{topic, std::move(handler)});
    return token;
}

void SnapCoveEventBus::unsubscribe(int token)
{
    snapCoveSubscriptions_.remove(token);
}

void SnapCoveEventBus::publish(const QString& topic, const QVariantMap& payload)
{
    emit snapCoveEventQueued(topic, payload);
}

void SnapCoveEventBus::dispatch(const QString& topic, const QVariantMap& payload)
{
    QVector<QPair<int, SnapCoveEventHandler>> handlers;
    handlers.reserve(snapCoveSubscriptions_.size());
    for (auto it = snapCoveSubscriptions_.cbegin(); it != snapCoveSubscriptions_.cend(); ++it)
    {
        if (matches(it.value().topic, topic))
        {
            handlers.append({it.key(), it.value().handler});
        }
    }

    const SnapCoveEvent event{topic, payload};
    for (const auto& item : handlers)
    {
        if (!snapCoveSubscriptions_.contains(item.first))
        {
            continue;
        }
        try
        {
            item.second(event);
        }
        catch (const std::exception& exception)
        {
            SNAPCOVE_LOG_ERROR(logcategory::Event,
                               QStringLiteral("事件订阅者抛出异常 topic=%1 error=%2")
                                   .arg(topic, QString::fromUtf8(exception.what())));
        }
        catch (...)
        {
            SNAPCOVE_LOG_ERROR(logcategory::Event,
                               QStringLiteral("事件订阅者抛出未知异常 topic=%1").arg(topic));
        }
    }
}

bool SnapCoveEventBus::matches(const QString& pattern, const QString& topic)
{
    if (pattern == QStringLiteral("*"))
    {
        return true;
    }
    if (pattern.endsWith(QStringLiteral(".*")))
    {
        const QString prefix = pattern.left(pattern.size() - 1);
        return topic.startsWith(prefix);
    }
    return pattern == topic;
}

}
