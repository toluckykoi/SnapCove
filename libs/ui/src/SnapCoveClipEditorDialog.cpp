// @Author      ：幸运锦鲤
// @Time        : 2026-11-30
// @version     : C++
// @Update time : 2026-12-23
// @Description : 剪贴板文本编辑对话框实现

#include <snapcove/SnapCoveClipEditorDialog.h>

#include <snapcove/SnapCoveClipboardService.h>
#include <snapcove/SnapCoveClipboardStorage.h>
#include <snapcove/SnapCoveClipboardTypes.h>

#include <QDialogButtonBox>
#include <QFont>
#include <QFormLayout>
#include <QImage>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPixmap>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QVBoxLayout>

namespace snapcove
{

SnapCoveClipEditorDialog::SnapCoveClipEditorDialog(QWidget* parent) : QDialog(parent)
{
    setWindowTitle(QStringLiteral("剪贴项"));
    resize(560, 470);

    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(14, 12, 14, 12);
    layout->setSpacing(8);

    auto* form = new QFormLayout();
    form->setContentsMargins(0, 0, 0, 0);
    form->setSpacing(7);

    snapCoveTitleEdit_ = new QLineEdit(this);
    snapCoveTitleEdit_->setPlaceholderText(QStringLiteral("显示标题"));
    form->addRow(QStringLiteral("标题"), snapCoveTitleEdit_);

    snapCoveQuickPasteEdit_ = new QLineEdit(this);
    snapCoveQuickPasteEdit_->setPlaceholderText(QStringLiteral("快速粘贴时显示的短文本"));
    form->addRow(QStringLiteral("快速粘贴文本"), snapCoveQuickPasteEdit_);

    snapCoveFormatLabel_ = new QLabel(this);
    snapCoveFormatLabel_->setWordWrap(true);
    snapCoveFormatLabel_->setObjectName(QStringLiteral("clipFormatSummary"));
    form->addRow(QStringLiteral("格式"), snapCoveFormatLabel_);
    layout->addLayout(form);

    snapCoveTextEdit_ = new QPlainTextEdit(this);
    snapCoveTextEdit_->setObjectName(QStringLiteral("clipTextEditor"));
    snapCoveTextEdit_->setPlaceholderText(QStringLiteral("剪贴项文本内容"));
    layout->addWidget(snapCoveTextEdit_, 1);

    snapCoveImageLabel_ = new QLabel(this);
    snapCoveImageLabel_->setObjectName(QStringLiteral("clipImagePreview"));
    snapCoveImageLabel_->setAlignment(Qt::AlignCenter);
    snapCoveImageLabel_->setMinimumHeight(80);
    snapCoveImageLabel_->setMaximumHeight(180);
    snapCoveImageLabel_->hide();
    layout->addWidget(snapCoveImageLabel_);

    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    if (auto* ok = buttons->button(QDialogButtonBox::Ok))
    {
        ok->setText(QStringLiteral("确定"));
        ok->setDefault(true);
    }
    if (auto* cancel = buttons->button(QDialogButtonBox::Cancel))
    {
        cancel->setText(QStringLiteral("取消"));
    }
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    layout->addWidget(buttons);
}

void SnapCoveClipEditorDialog::snapCoveSetText(const QString& text)
{
    snapCoveTextEdit_->setPlainText(text);
}

QString SnapCoveClipEditorDialog::snapCoveText() const
{
    return snapCoveTextEdit_->toPlainText();
}

void SnapCoveClipEditorDialog::snapCoveSetQuickPasteText(const QString& text)
{
    snapCoveQuickPasteEdit_->setText(text);
}

QString SnapCoveClipEditorDialog::snapCoveQuickPasteText() const
{
    return snapCoveQuickPasteEdit_->text().trimmed();
}

void SnapCoveClipEditorDialog::snapCoveSetTitleText(const QString& text)
{
    snapCoveTitleEdit_->setText(text);
}

QString SnapCoveClipEditorDialog::snapCoveTitleText() const
{
    return snapCoveTitleEdit_->text().trimmed();
}

void SnapCoveClipEditorDialog::snapCoveSetFormatSummary(const QString& summary)
{
    snapCoveFormatLabel_->setText(summary);
}

void SnapCoveClipEditorDialog::snapCoveSetImagePreview(const QImage& image)
{
    if (image.isNull())
    {
        snapCoveImageLabel_->clear();
        snapCoveImageLabel_->hide();
        return;
    }
    snapCoveImageLabel_->setPixmap(
        QPixmap::fromImage(image).scaled(520, 170, Qt::KeepAspectRatio, Qt::SmoothTransformation));
    snapCoveImageLabel_->show();
}

void SnapCoveClipEditorDialog::snapCoveSetReadOnly(bool readOnly)
{
    snapCoveTitleEdit_->setReadOnly(readOnly);
    snapCoveQuickPasteEdit_->setReadOnly(readOnly);
    snapCoveTextEdit_->setReadOnly(readOnly);
}

bool SnapCoveClipEditorDialog::snapCoveEditClip(SnapCoveClipboardService* service, qint64 clipId,
                                                QWidget* parent, bool* changed)
{
    if (changed)
    {
        *changed = false;
    }
    if (!service || !service->storage() || clipId <= 0)
    {
        return false;
    }

    QString error;
    const auto item = service->storage()->item(clipId, true, &error);
    if (!item || item->isGroup)
    {
        if (!error.isEmpty())
        {
            QMessageBox::warning(parent, QStringLiteral("剪贴板"), error);
        }
        return false;
    }

    SnapCoveClipEditorDialog dialog(parent);
    dialog.setWindowTitle(QStringLiteral("编辑剪贴项"));
    dialog.snapCoveSetTitleText(item->text);
    dialog.snapCoveSetQuickPasteText(item->quickPasteText);
    dialog.snapCoveSetText(snapCoveClipboardTextFromFormats(item->formats));
    dialog.snapCoveSetFormatSummary(snapCoveClipboardFormatSummary(item->formats));
    dialog.snapCoveSetImagePreview(snapCoveClipboardImageFromFormats(item->formats));

    if (dialog.exec() != QDialog::Accepted)
    {
        return false;
    }

    const QString text = dialog.snapCoveText();
    const QString title = dialog.snapCoveTitleText();
    const QString quick = dialog.snapCoveQuickPasteText();
    const bool hasImage = !snapCoveClipboardImageFromFormats(item->formats).isNull();
    if (text.trimmed().isEmpty() && !hasImage)
    {
        QMessageBox::warning(parent, QStringLiteral("剪贴项"),
                             QStringLiteral("剪贴项内容不能为空。"));
        return false;
    }

    bool saved = false;
    if (!text.trimmed().isEmpty())
    {
        QString updateError;
        saved = service->updateClip(clipId, text, quick, &updateError);
        if (!saved && !updateError.isEmpty())
        {
            error = updateError;
        }
    }
    else
    {
        QString updateError;
        saved = service->storage()->updateClipMetadata(clipId, item->text, quick,
                                                       item->dontAutoDelete, &updateError);
        if (!saved && !updateError.isEmpty())
        {
            error = updateError;
        }
    }

    if (saved && !title.isEmpty() && title != item->text)
    {
        QString metadataError;
        if (!service->storage()->updateClipMetadata(clipId, title, quick, item->dontAutoDelete,
                                                    &metadataError) &&
            !metadataError.isEmpty())
        {
            error = metadataError;
        }
    }

    if (!saved)
    {
        if (!error.isEmpty())
        {
            QMessageBox::warning(parent, QStringLiteral("剪贴板"), error);
        }
        return false;
    }
    if (changed)
    {
        *changed = true;
    }
    return true;
}

qint64 SnapCoveClipEditorDialog::snapCoveCreateTextClip(SnapCoveClipboardService* service,
                                                        QWidget* parent)
{
    if (!service)
    {
        return -1;
    }
    SnapCoveClipEditorDialog dialog(parent);
    dialog.setWindowTitle(QStringLiteral("新建剪贴项"));
    if (dialog.exec() != QDialog::Accepted)
    {
        return -1;
    }
    const QString text = dialog.snapCoveText();
    if (text.trimmed().isEmpty())
    {
        QMessageBox::warning(parent, QStringLiteral("剪贴项"),
                             QStringLiteral("剪贴项内容不能为空。"));
        return -1;
    }
    QString error;
    const qint64 id = service->createTextClip(text, dialog.snapCoveQuickPasteText(), &error);
    if (id <= 0)
    {
        if (!error.isEmpty())
        {
            QMessageBox::warning(parent, QStringLiteral("剪贴板"), error);
        }
        return -1;
    }
    return id;
}

}
