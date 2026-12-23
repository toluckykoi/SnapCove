// @Author      ：幸运锦鲤
// @Time        : 2026-11-12
// @version     : C++
// @Update time : 2026-12-23
// @Description : 配置服务接口与配置读取辅助函数

#pragma once

#include <snapcove/SnapCoveConfigTypes.h>
#include <snapcove/SnapCoveService.h>

#include <QString>
#include <QVector>

#include <functional>

namespace snapcove
{

class SnapCoveConfigServiceInterface : public SnapCoveService
{
  public:
    ~SnapCoveConfigServiceInterface() override = default;

    virtual bool registerSchema(const QVector<SnapCoveConfigItemSchema>& items, QString* error) = 0;
    virtual QVariant value(const QString& key) const = 0;
    virtual bool setValue(const QString& key, const QVariant& value, QString* error) = 0;
    virtual bool reset(const QString& key, QString* error) = 0;
    virtual bool resetPage(const QString& page, QString* error) = 0;
    virtual bool resetAll(QString* error) = 0;

    virtual bool exportTo(const QString& path, QString* error) = 0;
    virtual bool importFrom(const QString& path, QString* error) = 0;

    virtual int addObserver(std::function<void(const QString&, const QVariant&)> observer) = 0;
    virtual void removeObserver(int token) = 0;

    virtual QVector<SnapCoveConfigItemSchema> schemas() const = 0;
};

inline QVariant snapCoveConfigValue(const SnapCoveConfigServiceInterface* config,
                                    const QString& key, const QVariant& fallback = {})
{
    if (!config || key.isEmpty())
    {
        return fallback;
    }
    const QVariant value = config->value(key);
    return value.isValid() ? value : fallback;
}

}
