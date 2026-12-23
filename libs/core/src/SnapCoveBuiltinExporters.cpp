// @Author      ：幸运锦鲤
// @Time        : 2026-11-12
// @version     : C++
// @Update time : 2026-12-23
// @Description : 内置图片导出器注册实现

#include <snapcove/SnapCoveBuiltinExporters.h>

#include <snapcove/SnapCoveExporterInterface.h>
#include <snapcove/SnapCoveLog.h>

#include <QImageWriter>

namespace snapcove
{

namespace
{

SnapCoveExporterDescriptor snapCoveMakeExporter(const QString& id, const QString& nameKey,
                                                const QString& format,
                                                const QStringList& extensions, int order)
{
    SnapCoveExporterDescriptor descriptor;
    descriptor.id = id;
    descriptor.nameKey = nameKey;
    descriptor.formatName = format;
    descriptor.extensions = extensions;
    descriptor.order = order;
    descriptor.save = [format](const QImage& image, const QString& path, const QVariantMap& options,
                               QString* error)
    {
        QImageWriter writer(path, format.toLatin1());
        const int quality = options.value(QStringLiteral("quality"), -1).toInt();
        if (quality >= 0)
        {
            writer.setQuality(quality);
        }
        if (!writer.write(image))
        {
            if (error)
            {
                *error = QStringLiteral("写入 %1 失败: %2").arg(path, writer.errorString());
            }
            return false;
        }
        return true;
    };
    return descriptor;
}

}

bool snapCoveRegisterBuiltinImageExporters(SnapCoveExporterRegistryInterface* registry,
                                           QString* error)
{
    if (!registry)
    {
        if (error)
        {
            *error = QStringLiteral("导出器注册表为空");
        }
        return false;
    }

    const QList<QByteArray> supported = QImageWriter::supportedImageFormats();
    const QVector<SnapCoveExporterDescriptor> exporters = {
        snapCoveMakeExporter(QStringLiteral("snapcove.export.png"), QStringLiteral("exporter.png"),
                             QStringLiteral("png"), {QStringLiteral("png")}, 10),
        snapCoveMakeExporter(QStringLiteral("snapcove.export.jpeg"),
                             QStringLiteral("exporter.jpeg"), QStringLiteral("jpeg"),
                             {QStringLiteral("jpg"), QStringLiteral("jpeg")}, 20),
        snapCoveMakeExporter(QStringLiteral("snapcove.export.webp"),
                             QStringLiteral("exporter.webp"), QStringLiteral("webp"),
                             {QStringLiteral("webp")}, 30),
    };

    for (const SnapCoveExporterDescriptor& exporter : exporters)
    {
        QString registerError;
        if (!registry->registerExporter(exporter, &registerError))
        {
            if (error)
            {
                *error = registerError;
            }
            return false;
        }
        if (!supported.contains(exporter.formatName.toLatin1()))
        {
            SNAPCOVE_LOG_WARN(logcategory::Output,
                              QStringLiteral("Qt 未报告格式支持: %1").arg(exporter.formatName));
        }
    }
    return true;
}

}
