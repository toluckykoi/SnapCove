// @Author      ：幸运锦鲤
// @Time        : 2026-11-12
// @version     : C++
// @Update time : 2026-12-23
// @Description : 导出器注册表实现

#include <snapcove/SnapCoveExporterRegistry.h>

#include <snapcove/SnapCoveLog.h>

#include <algorithm>
#include <exception>

namespace snapcove
{

SnapCoveExporterRegistry::SnapCoveExporterRegistry(QObject* parent) : QObject(parent) {}

SnapCoveExporterRegistry::~SnapCoveExporterRegistry() = default;

bool SnapCoveExporterRegistry::registerExporter(const SnapCoveExporterDescriptor& exporter,
                                                QString* error)
{
    if (exporter.id.isEmpty() || exporter.formatName.isEmpty() || exporter.extensions.isEmpty() ||
        !exporter.save)
    {
        if (error)
        {
            *error = QStringLiteral("导出器描述符不完整: %1").arg(exporter.id);
        }
        return false;
    }
    if (snapCoveExporters_.contains(exporter.id))
    {
        if (error)
        {
            *error = QStringLiteral("导出器 ID 重复: %1").arg(exporter.id);
        }
        return false;
    }
    snapCoveExporters_.insert(exporter.id, exporter);
    SNAPCOVE_LOG_INFO(logcategory::Output,
                      QStringLiteral("注册导出器: %1 (%2)").arg(exporter.id, exporter.formatName));
    return true;
}

QVector<SnapCoveExporterDescriptor> SnapCoveExporterRegistry::exporters() const
{
    QVector<SnapCoveExporterDescriptor> exporters;
    exporters.reserve(snapCoveExporters_.size());
    for (auto it = snapCoveExporters_.cbegin(); it != snapCoveExporters_.cend(); ++it)
    {
        exporters.append(it.value());
    }
    std::sort(exporters.begin(), exporters.end(),
              [](const auto& left, const auto& right)
              {
                  if (left.order != right.order)
                  {
                      return left.order < right.order;
                  }
                  return left.id < right.id;
              });
    return exporters;
}

bool SnapCoveExporterRegistry::exportImage(const QString& exporterId, const QImage& image,
                                           const QString& path, const QVariantMap& options,
                                           QString* error)
{
    const auto it = snapCoveExporters_.constFind(exporterId);
    if (it == snapCoveExporters_.constEnd())
    {
        if (error)
        {
            *error = QStringLiteral("未知导出器: %1").arg(exporterId);
        }
        return false;
    }
    if (image.isNull())
    {
        if (error)
        {
            *error = QStringLiteral("导出图像为空");
        }
        return false;
    }
    if (path.isEmpty())
    {
        if (error)
        {
            *error = QStringLiteral("导出路径为空");
        }
        return false;
    }

    try
    {
        if (!it.value().save(image, path, options, error))
        {
            return false;
        }
    }
    catch (const std::exception& exception)
    {
        if (error)
        {
            *error = QString::fromUtf8(exception.what());
        }
        return false;
    }
    catch (...)
    {
        if (error)
        {
            *error = QStringLiteral("导出器抛出未知异常");
        }
        return false;
    }
    return true;
}

}
