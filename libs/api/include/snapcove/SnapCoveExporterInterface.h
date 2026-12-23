// @Author      ：幸运锦鲤
// @Time        : 2026-11-12
// @version     : C++
// @Update time : 2026-12-23
// @Description : 导出器描述与导出器注册表接口

#pragma once

#include <snapcove/SnapCoveService.h>

#include <QImage>
#include <QString>
#include <QStringList>
#include <QVariantMap>
#include <QVector>

#include <functional>

namespace snapcove
{

struct SnapCoveExporterDescriptor
{
    QString id;
    QString nameKey;
    QString formatName;
    QStringList extensions;
    int order = 100;
    std::function<bool(const QImage&, const QString&, const QVariantMap&, QString*)> save;
};

class SnapCoveExporterRegistryInterface : public SnapCoveService
{
  public:
    ~SnapCoveExporterRegistryInterface() override = default;

    virtual bool registerExporter(const SnapCoveExporterDescriptor& exporter, QString* error) = 0;
    virtual QVector<SnapCoveExporterDescriptor> exporters() const = 0;
    virtual bool exportImage(const QString& exporterId, const QImage& image, const QString& path,
                             const QVariantMap& options, QString* error) = 0;
};

}
