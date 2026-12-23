// @Author      ：幸运锦鲤
// @Time        : 2026-12-05
// @version     : C++
// @Update time : 2026-12-23
// @Description : 复制图片文件写入辅助实现

#include <snapcove/SnapCoveCopyFile.h>

#include <snapcove/SnapCoveLog.h>

#include <QDateTime>
#include <QDir>
#include <QImageWriter>
#include <QSaveFile>
#include <QStandardPaths>
#include <QUuid>

#include <algorithm>

namespace snapcove
{

namespace
{

bool snapCoveImageHasTransparency(const QImage& image)
{
    if (image.isNull() || !image.hasAlphaChannel())
    {
        return false;
    }
    const QImage argb = image.convertToFormat(QImage::Format_ARGB32);
    for (int y = 0; y < argb.height(); ++y)
    {
        const auto* line = reinterpret_cast<const QRgb*>(argb.constScanLine(y));
        for (int x = 0; x < argb.width(); ++x)
        {
            if (qAlpha(line[x]) < 255)
            {
                return true;
            }
        }
    }
    return false;
}

QString snapCoveNormalizedCopyFormat(const QString& requested)
{
    QString format = requested.trimmed().toLower();
    if (format.isEmpty() || format == QStringLiteral("auto"))
    {
        return QStringLiteral("auto");
    }
    if (format == QStringLiteral("jpeg"))
    {
        format = QStringLiteral("jpg");
    }
    static const QStringList supportedFormats = {QStringLiteral("png"), QStringLiteral("jpg"),
                                                 QStringLiteral("webp"), QStringLiteral("bmp"),
                                                 QStringLiteral("avif")};
    return supportedFormats.contains(format) ? format : QStringLiteral("auto");
}

QString snapCoveWriterFormat(const QString& format)
{
    return format == QStringLiteral("jpg") ? QStringLiteral("jpeg") : format;
}

bool snapCoveFormatSupported(const QString& format)
{
    return QImageWriter::supportedImageFormats().contains(snapCoveWriterFormat(format).toLatin1());
}

QString snapCoveCopyTempDirectory()
{
    QString directory = QStandardPaths::writableLocation(QStandardPaths::TempLocation);
    if (directory.isEmpty())
    {
        directory = QDir::tempPath();
    }
    return QDir(directory).filePath(QStringLiteral("SnapCove"));
}

}

bool snapCoveWriteCopyImageFile(const QImage& image, const QByteArray& pngBytes,
                                const QString& requestedFormat, int quality,
                                SnapCoveCopyFileResult* result)
{
    SnapCoveCopyFileResult local;
    if (result)
    {
        *result = local;
    }

    if (image.isNull())
    {
        local.error = QStringLiteral("图像为空，无法写入复制文件");
        if (result)
        {
            *result = local;
        }
        return false;
    }

    QString format = snapCoveNormalizedCopyFormat(requestedFormat);
    if (format == QStringLiteral("auto"))
    {
        format =
            snapCoveImageHasTransparency(image) ? QStringLiteral("png") : QStringLiteral("jpg");
        if (!snapCoveFormatSupported(format))
        {
            format = QStringLiteral("png");
        }
    }

    if (!snapCoveFormatSupported(format))
    {
        SNAPCOVE_LOG_WARN(logcategory::Output,
                          QStringLiteral("复制图像格式 %1 不受支持，回退为 PNG").arg(format));
        format = QStringLiteral("png");
    }
    local.format = format;

    const QString directory = snapCoveCopyTempDirectory();
    if (!QDir().mkpath(directory))
    {
        local.error = QStringLiteral("无法创建临时目录: %1").arg(directory);
        if (result)
        {
            *result = local;
        }
        return false;
    }

    const QString fileName =
        QStringLiteral("SnapCove_%1_%2.%3")
            .arg(QDateTime::currentDateTime().toString(QStringLiteral("yyyyMMdd_HHmmss_zzz")),
                 QUuid::createUuid().toString(QUuid::WithoutBraces).left(8), format);
    const QString path = QDir(directory).filePath(fileName);

    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly))
    {
        local.error = QStringLiteral("无法创建图像文件: %1").arg(path);
        if (result)
        {
            *result = local;
        }
        return false;
    }

    bool written = false;
    if (format == QStringLiteral("png") && !pngBytes.isEmpty())
    {
        written = file.write(pngBytes) == pngBytes.size();
    }
    else
    {
        QImageWriter writer(&file, snapCoveWriterFormat(format).toLatin1());
        if (quality >= 0)
        {
            writer.setQuality(std::clamp(quality, 1, 100));
        }
        written = writer.write(image);
        if (!written && !writer.errorString().isEmpty())
        {
            local.error = writer.errorString();
        }
    }

    if (!written)
    {
        file.cancelWriting();
        if (local.error.isEmpty())
        {
            local.error = QStringLiteral("无法写入图像文件: %1").arg(path);
        }
        if (result)
        {
            *result = local;
        }
        return false;
    }
    if (!file.commit())
    {
        local.error = QStringLiteral("无法提交图像文件: %1").arg(path);
        if (result)
        {
            *result = local;
        }
        return false;
    }

    local.filePath = path;
    if (result)
    {
        *result = local;
    }
    return true;
}

}
