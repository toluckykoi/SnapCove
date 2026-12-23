// @Author      ：幸运锦鲤
// @Time        : 2026-11-12
// @version     : C++
// @Update time : 2026-12-23
// @Description : 输出目录与保存过滤器等输出设置辅助函数实现

#include <snapcove/SnapCoveOutputSettings.h>

#include <snapcove/SnapCoveConfigServiceInterface.h>
#include <snapcove/SnapCoveFileNaming.h>
#include <snapcove/SnapCoveOutputServiceInterface.h>
#include <snapcove/SnapCoveTranslationInterface.h>

#include <QDateTime>
#include <QDesktopServices>
#include <QDir>
#include <QFileInfo>
#include <QStandardPaths>
#include <QUrl>

namespace snapcove
{

namespace
{

QString snapCovePicturesDirectory()
{
    QString directory = QStandardPaths::writableLocation(QStandardPaths::PicturesLocation);
    if (directory.isEmpty())
    {
        directory = QDir::homePath();
    }
    return directory;
}

}

QString snapCoveDefaultOutputDirectory()
{
    return snapCovePicturesDirectory();
}

bool snapCoveIsLegacyDefaultOutputDirectory(const QString& directory)
{
    const QString trimmed = directory.trimmed();
    if (trimmed.isEmpty())
    {
        return false;
    }
    const QString legacy =
        QDir::cleanPath(QDir(snapCovePicturesDirectory()).filePath(QStringLiteral("SnapCove")));
    const QString candidate = QDir::cleanPath(trimmed);
#if defined(Q_OS_WIN) || defined(Q_OS_MACOS)
    return candidate.compare(legacy, Qt::CaseInsensitive) == 0;
#else
    return candidate == legacy;
#endif
}

QString snapCoveSaveImageFilter(const SnapCoveTranslationInterface* translation)
{
    return QStringLiteral("%1 (*.png);;%2 (*.jpg *.jpeg);;%3 (*.webp)")
        .arg(snapCoveTranslate(translation, QStringLiteral("output.save.filterPng"),
                               QStringLiteral("PNG 图像")),
             snapCoveTranslate(translation, QStringLiteral("output.save.filterJpeg"),
                               QStringLiteral("JPEG 图像")),
             snapCoveTranslate(translation, QStringLiteral("output.save.filterWebp"),
                               QStringLiteral("WebP 图像")));
}

QString snapCoveSaveFilterSuffix(const QString& selectedFilter)
{
    if (selectedFilter.contains(QStringLiteral("JPEG")))
    {
        return QStringLiteral(".jpg");
    }
    if (selectedFilter.contains(QStringLiteral("WebP")))
    {
        return QStringLiteral(".webp");
    }
    return QStringLiteral(".png");
}

bool snapCoveQuickSaveImage(SnapCoveOutputServiceInterface* output,
                            SnapCoveConfigServiceInterface* config, const QImage& image,
                            const QString& sourceId, QString* savedPath, QString* error)
{
    if (savedPath)
    {
        savedPath->clear();
    }
    if (!output || !config)
    {
        if (error)
        {
            *error = QStringLiteral("输出或配置服务不可用");
        }
        return false;
    }
    if (image.isNull())
    {
        if (error)
        {
            *error = QStringLiteral("图像为空，无法保存");
        }
        return false;
    }

    const auto value = [config](const char* key)
    { return config->value(QString::fromLatin1(key)); };

    QString directory = value(outputconfig::Directory).toString().trimmed();
    if (directory.isEmpty())
    {
        directory = snapCoveDefaultOutputDirectory();
    }
    QString format = value(outputconfig::Format).toString().trimmed().toLower();
    if (format.isEmpty())
    {
        format = QStringLiteral("png");
    }
    const int quality = value(outputconfig::Quality).toInt();
    const QString templateText = value(outputconfig::FilenameTemplate).toString();
    const QString conflictPolicy = value(outputconfig::ConflictPolicy).toString();

    SnapCoveFileNameContext context;
    context.timestamp = QDateTime::currentDateTime();
    context.sourceId = sourceId;
    context.width = image.width();
    context.height = image.height();

    QString pathError;
    const QString path = snapCoveResolveOutputPath(directory, templateText, format, conflictPolicy,
                                                   context, &pathError);
    if (path.isEmpty())
    {
        if (error)
        {
            *error = pathError.isEmpty() ? QStringLiteral("无法生成保存路径") : pathError;
        }
        return false;
    }

    QString saveError;
    if (!output->saveImage(image, path, format, quality, &saveError))
    {
        if (error)
        {
            *error = saveError;
        }
        return false;
    }

    if (value(outputconfig::CopyAfterSave).toBool())
    {
        QString copyError;
        if (!output->copyImage(image, &copyError) && error && error->isEmpty())
        {
            *error = QStringLiteral("文件已保存，但复制到剪贴板失败: %1").arg(copyError);
        }
    }

    if (value(outputconfig::OpenFolderAfterSave).toBool())
    {
        QDesktopServices::openUrl(QUrl::fromLocalFile(QFileInfo(path).absolutePath()));
    }

    if (savedPath)
    {
        *savedPath = path;
    }
    return true;
}

}
