// @Author      ：幸运锦鲤
// @Time        : 2026-11-12
// @version     : C++
// @Update time : 2026-12-23
// @Description : UI 注册表接口与设置页描述符

#pragma once

#include <snapcove/SnapCoveService.h>

#include <QString>
#include <QVector>

#include <functional>

class QWidget;

namespace snapcove
{

struct SnapCoveSettingsPageDescriptor
{
    QString id;
    QString titleKey;
    QString iconName;
    int order = 100;
    std::function<QWidget*(QWidget* parent)> factory;
};

class SnapCoveUiRegistryInterface : public SnapCoveService
{
  public:
    ~SnapCoveUiRegistryInterface() override = default;

    virtual bool registerSettingsPage(const SnapCoveSettingsPageDescriptor& page,
                                      QString* error) = 0;
    virtual QVector<SnapCoveSettingsPageDescriptor> settingsPages() const = 0;

    virtual bool registerTrayAction(const QString& actionId, int order, QString* error) = 0;
    virtual QVector<QString> trayActions() const = 0;
};

}
