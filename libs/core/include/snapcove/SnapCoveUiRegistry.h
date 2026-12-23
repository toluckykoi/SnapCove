// @Author      ：幸运锦鲤
// @Time        : 2026-11-12
// @version     : C++
// @Update time : 2026-12-23
// @Description : UI 注册表实现

#pragma once

#include <snapcove/SnapCoveUiRegistryInterface.h>

#include <QMap>
#include <QObject>
#include <QVector>

namespace snapcove
{

class SnapCoveUiRegistry final : public QObject, public SnapCoveUiRegistryInterface
{
    Q_OBJECT

  public:
    explicit SnapCoveUiRegistry(QObject* parent = nullptr);
    ~SnapCoveUiRegistry() override;

    bool registerSettingsPage(const SnapCoveSettingsPageDescriptor& page, QString* error) override;
    QVector<SnapCoveSettingsPageDescriptor> settingsPages() const override;

    bool registerTrayAction(const QString& actionId, int order, QString* error) override;
    QVector<QString> trayActions() const override;

  private:
    struct TrayEntry
    {
        QString actionId;
        int order = 100;
    };

    QMap<QString, SnapCoveSettingsPageDescriptor> snapCoveSettingsPages_;
    QVector<TrayEntry> snapCoveTrayEntries_;
};

}
