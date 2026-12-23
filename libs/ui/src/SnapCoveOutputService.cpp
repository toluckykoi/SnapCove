// @Author      ：幸运锦鲤
// @Time        : 2026-11-12
// @version     : C++
// @Update time : 2026-12-23
// @Description : 输出服务实现

#include <snapcove/SnapCoveOutputService.h>
#include <snapcove/SnapCovePlatformFont.h>

#include <snapcove/SnapCoveConfigServiceInterface.h>
#include <snapcove/SnapCoveCopyFile.h>
#include <snapcove/SnapCoveExporterInterface.h>
#include <snapcove/SnapCoveLog.h>
#include <snapcove/SnapCoveOutputSettings.h>
#include <snapcove/SnapCoveSafeForeground.h>
#include <snapcove/SnapCoveTranslationInterface.h>

#include <QApplication>
#include <QBuffer>
#include <QClipboard>
#include <QCursor>
#include <QDateTime>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QGuiApplication>
#include <QImageWriter>
#include <QLabel>
#include <QMessageBox>
#include <QMimeData>
#include <QPainter>
#include <QScreen>
#include <QStandardPaths>
#include <QTimer>
#include <QUrl>
#include <QVBoxLayout>
#include <QWidget>

#include <algorithm>

namespace snapcove
{

class SnapCoveToast final : public QWidget
{
  public:
    SnapCoveToast()
    {
        setWindowFlags(Qt::ToolTip | Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint |
                       Qt::WindowDoesNotAcceptFocus);
        setAttribute(Qt::WA_TranslucentBackground, true);
        setAttribute(Qt::WA_ShowWithoutActivating, true);
        setAttribute(Qt::WA_TransparentForMouseEvents, true);

        snapCoveLabel_ = new QLabel(this);
        snapCoveLabel_->setAttribute(Qt::WA_TranslucentBackground, true);
        snapCoveLabel_->setStyleSheet(
            QStringLiteral("color: #F5F5F5; font-family: '%1';"
                           "font-size: 13px; padding: 10px 16px; background: transparent;")
                .arg(snapCoveUiFontFamily()));
        auto* layout = new QVBoxLayout(this);
        layout->setContentsMargins(0, 0, 0, 0);
        layout->addWidget(snapCoveLabel_);

        snapCoveHideTimer_.setSingleShot(true);
        connect(&snapCoveHideTimer_, &QTimer::timeout, this, &QWidget::hide);
    }

    void showMessage(const QString& message, int durationMs)
    {
        snapCoveLabel_->setText(message);
        adjustSize();
        const QPoint cursor = QCursor::pos();
        QScreen* screen = QGuiApplication::screenAt(cursor);
        if (!screen)
        {
            screen = QGuiApplication::primaryScreen();
        }
        if (screen)
        {
            const QRect available = screen->availableGeometry();
            move(available.right() - width() - 24, available.bottom() - height() - 24);
        }
        show();
        raise();
        snapCoveHideTimer_.start(std::max(500, durationMs));
    }

  protected:
    void paintEvent(QPaintEvent* event) override
    {
        Q_UNUSED(event)
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing, true);
        painter.setPen(Qt::NoPen);
        painter.setBrush(QColor(20, 20, 24, 225));
        painter.drawRoundedRect(rect().adjusted(0, 0, -1, -1), 8.0, 8.0);
    }

  private:
    QLabel* snapCoveLabel_ = nullptr;
    QTimer snapCoveHideTimer_;
};

SnapCoveOutputService::SnapCoveOutputService(SnapCoveExporterRegistryInterface* exporters,
                                             QWidget* dialogParent,
                                             SnapCoveTranslationInterface* translation,
                                             SnapCoveConfigServiceInterface* config)
    : snapCoveExporters_(exporters), snapCoveDialogParent_(dialogParent),
      snapCoveTranslation_(translation), snapCoveConfig_(config)
{
}

SnapCoveOutputService::~SnapCoveOutputService()
{
    if (snapCoveToast_)
    {
        snapCoveToast_->deleteLater();
    }
}

bool SnapCoveOutputService::copyImage(const QImage& image, QString* error)
{
    if (image.isNull())
    {
        if (error)
        {
            *error = QStringLiteral("图像为空，无法复制");
        }
        return false;
    }
    QClipboard* clipboard = QApplication::clipboard();
    if (!clipboard)
    {
        if (error)
        {
            *error = QStringLiteral("系统剪贴板不可用");
        }
        return false;
    }

    auto* mime = new QMimeData();
    mime->setImageData(image);

    QByteArray png;
    QBuffer buffer(&png);
    if (buffer.open(QIODevice::WriteOnly))
    {
        if (image.save(&buffer, "PNG"))
        {
            mime->setData(QStringLiteral("image/png"), png);
        }
    }

    QString format = QStringLiteral("auto");
    if (snapCoveConfig_)
    {
        format = snapCoveConfig_->value(QStringLiteral("snapcove.output.copyAsFile")).toString();
    }
    SnapCoveCopyFileResult copyFile;
    if (snapCoveWriteCopyImageFile(image, png, format, snapCoveConfiguredQuality(), &copyFile) &&
        !copyFile.filePath.isEmpty())
    {
        mime->setUrls({QUrl::fromLocalFile(copyFile.filePath)});
    }
    else if (!copyFile.error.isEmpty())
    {
        SNAPCOVE_LOG_WARN(logcategory::Output,
                          QStringLiteral("复制图像文件写入失败: %1").arg(copyFile.error));
    }

    clipboard->setMimeData(mime, QClipboard::Clipboard);
    const QMimeData* verification = clipboard->mimeData(QClipboard::Clipboard);
    const bool hasImage = verification && verification->hasImage();
    if (!hasImage)
    {
        if (error)
        {
            *error = QStringLiteral("剪贴板写入失败，请重试");
        }
        return false;
    }
    SNAPCOVE_LOG_INFO(logcategory::Output, QStringLiteral("图像已复制到剪贴板 %1x%2 png=%3 bytes")
                                               .arg(image.width())
                                               .arg(image.height())
                                               .arg(png.size()));
    return true;
}

bool SnapCoveOutputService::saveImageWithDialog(const QImage& image, QWidget* parent,
                                                const QString& suggestedPath, QString* savedPath,
                                                QString* error)
{
    if (savedPath)
    {
        savedPath->clear();
    }
    if (image.isNull())
    {
        if (error)
        {
            *error = QStringLiteral("图像为空，无法保存");
        }
        return false;
    }

    QString initialPath = suggestedPath;
    if (initialPath.isEmpty())
    {
        QString directory = QStandardPaths::writableLocation(QStandardPaths::PicturesLocation);
        if (directory.isEmpty())
        {
            directory = QDir::homePath();
        }
        QDir().mkpath(directory);

        const QString timestamp =
            QDateTime::currentDateTime().toString(QStringLiteral("yyyyMMdd_HHmmss"));
        initialPath = QDir(directory).filePath(QStringLiteral("SnapCove_%1.png").arg(timestamp));
    }

    const QString filter = snapCoveSaveImageFilter(snapCoveTranslation_);
    QString selectedFilter;
    QString path = QFileDialog::getSaveFileName(
        parent ? parent : snapCoveDialogParent_,
        snapCoveText(QStringLiteral("output.save.title"), QStringLiteral("保存截图")), initialPath,
        filter, &selectedFilter);
    if (path.isEmpty())
    {
        return true;
    }

    if (QFileInfo(path).suffix().isEmpty())
    {
        path += snapCoveSaveFilterSuffix(selectedFilter);
    }

    const QString format = snapCoveResolveFormat(path, QString());
    if (!saveImage(image, path, format, snapCoveConfiguredQuality(), error))
    {
        return false;
    }
    if (savedPath)
    {
        *savedPath = path;
    }
    return true;
}

bool SnapCoveOutputService::saveImage(const QImage& image, const QString& path,
                                      const QString& format, int quality, QString* error)
{
    if (image.isNull())
    {
        if (error)
        {
            *error = QStringLiteral("图像为空，无法保存");
        }
        return false;
    }
    if (path.isEmpty())
    {
        if (error)
        {
            *error = QStringLiteral("保存路径为空");
        }
        return false;
    }

    const QString resolved = snapCoveResolveFormat(path, format);
    const QString directory = QFileInfo(path).absolutePath();
    if (!directory.isEmpty() && !QDir().mkpath(directory))
    {
        if (error)
        {
            *error = QStringLiteral("无法创建保存目录: %1").arg(directory);
        }
        return false;
    }

    if (snapCoveExporters_)
    {
        const QString exporterId = QStringLiteral("snapcove.export.%1").arg(resolved);
        QVariantMap options;
        options.insert(QStringLiteral("quality"), quality);
        QString exportError;
        if (snapCoveExporters_->exportImage(exporterId, image, path, options, &exportError))
        {
            return true;
        }
        if (!exportError.isEmpty())
        {
            SNAPCOVE_LOG_WARN(logcategory::Output,
                              QStringLiteral("导出器 %1 失败，回退 QImageWriter: %2")
                                  .arg(exporterId, exportError));
        }
    }

    QImageWriter writer(path, resolved.toLatin1());
    if (quality >= 0)
    {
        writer.setQuality(quality);
    }
    if (!writer.write(image))
    {
        if (error)
        {
            *error = QStringLiteral("保存图像失败: %1").arg(writer.errorString());
        }
        return false;
    }
    return true;
}

void SnapCoveOutputService::showToast(const QString& message, int durationMs)
{
    if (!qApp)
    {
        return;
    }
    if (!snapCoveToast_)
    {
        snapCoveToast_ = new SnapCoveToast();
    }
    static_cast<SnapCoveToast*>(snapCoveToast_.data())->showMessage(message, durationMs);
}

void SnapCoveOutputService::showError(const QString& title, const QString& message)
{
    SNAPCOVE_LOG_ERROR(logcategory::Output, QStringLiteral("%1: %2").arg(title, message));
    QMessageBox box(QMessageBox::Warning, title, message, QMessageBox::Ok, snapCoveDialogParent_);
    box.setWindowFlag(Qt::WindowStaysOnTopHint, true);
    box.setWindowModality(Qt::ApplicationModal);
    box.show();
    box.raise();
    box.activateWindow();
    QString detail;
    snapCoveBringToForeground(&box, &detail);
    box.exec();
}

int SnapCoveOutputService::snapCoveConfiguredQuality() const
{
    const int quality =
        snapCoveConfigValue(snapCoveConfig_, QStringLiteral("snapcove.output.quality"), 90).toInt();
    return std::clamp(quality, 1, 100);
}

QString SnapCoveOutputService::snapCoveText(const QString& key, const QString& fallback) const
{
    return snapCoveTranslate(snapCoveTranslation_, key, fallback);
}

QString SnapCoveOutputService::snapCoveResolveFormat(const QString& path,
                                                     const QString& requested) const
{
    QString format = requested.trimmed().toLower();
    if (format.isEmpty())
    {
        format = QFileInfo(path).suffix().toLower();
    }
    if (format == QStringLiteral("jpg"))
    {
        format = QStringLiteral("jpeg");
    }
    if (format.isEmpty())
    {
        format = QStringLiteral("png");
    }
    return format;
}

}
