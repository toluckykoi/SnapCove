// @Author      ：幸运锦鲤
// @Time        : 2026-11-30
// @version     : C++
// @Update time : 2026-12-23
// @Description : 剪贴板文本编辑对话框

#pragma once

#include <QDialog>

class QLabel;
class QLineEdit;
class QPlainTextEdit;
class QImage;

namespace snapcove
{

class SnapCoveClipboardService;

class SnapCoveClipEditorDialog final : public QDialog
{
    Q_OBJECT

  public:
    explicit SnapCoveClipEditorDialog(QWidget* parent = nullptr);

    void snapCoveSetText(const QString& text);
    QString snapCoveText() const;
    void snapCoveSetQuickPasteText(const QString& text);
    QString snapCoveQuickPasteText() const;
    void snapCoveSetTitleText(const QString& text);
    QString snapCoveTitleText() const;
    void snapCoveSetFormatSummary(const QString& summary);
    void snapCoveSetImagePreview(const QImage& image);
    void snapCoveSetReadOnly(bool readOnly);

    static bool snapCoveEditClip(SnapCoveClipboardService* service, qint64 clipId, QWidget* parent,
                                 bool* changed = nullptr);
    static qint64 snapCoveCreateTextClip(SnapCoveClipboardService* service, QWidget* parent);

  private:
    QLineEdit* snapCoveTitleEdit_ = nullptr;
    QLineEdit* snapCoveQuickPasteEdit_ = nullptr;
    QPlainTextEdit* snapCoveTextEdit_ = nullptr;
    QLabel* snapCoveImageLabel_ = nullptr;
    QLabel* snapCoveFormatLabel_ = nullptr;
};

}
