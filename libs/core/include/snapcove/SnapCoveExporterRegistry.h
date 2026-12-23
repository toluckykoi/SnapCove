// @Author      ：幸运锦鲤
// @Time        : 2026-11-12
// @version     : C++
// @Update time : 2026-12-23
// @Description : 导出器注册表实现

#pragma once

#include <snapcove/SnapCoveExporterInterface.h>

#include <QMap>
#include <QObject>

namespace snapcove
{

class SnapCoveExporterRegistry final : public QObject, public SnapCoveExporterRegistryInterface
{
    Q_OBJECT

  public:
    explicit SnapCoveExporterRegistry(QObject* parent = nullptr);
    ~SnapCoveExporterRegistry() override;

    bool registerExporter(const SnapCoveExporterDescriptor& exporter, QString* error) override;
    QVector<SnapCoveExporterDescriptor> exporters() const override;
    bool exportImage(const QString& exporterId, const QImage& image, const QString& path,
                     const QVariantMap& options, QString* error) override;

  private:
    QMap<QString, SnapCoveExporterDescriptor> snapCoveExporters_;
};

}
