// @Author      ：幸运锦鲤
// @Time        : 2026-11-17
// @version     : C++
// @Update time : 2026-12-23
// @Description : 录屏导出进度对话框

#pragma once

#include <QWidget>

class QEvent;
class QCloseEvent;
class QLabel;
class QProgressBar;
class QPushButton;
class QStackedWidget;

namespace snapcove
{

class SnapCoveTranslationInterface;

class SnapCoveRecordExportDialog final : public QWidget
{
    Q_OBJECT

  public:
    explicit SnapCoveRecordExportDialog(SnapCoveTranslationInterface* translation,
                                        QWidget* parent = nullptr);

    void setProgress(int percent, int stage);
    void showError(const QString& message);
    void showComplete(const QString& filePath);

    bool isCancelled() const;

    void attachToScreen();

    QString text(const QString& key, const QString& fallback) const;

  signals:
    void cancelRequested();
    void completeDismissed();

  protected:
    void paintEvent(QPaintEvent* event) override;
    void changeEvent(QEvent* event) override;
    void closeEvent(QCloseEvent* event) override;

  private:
    void snapCoveApplyTheme();
    void snapCoveOpenExportedFile() const;
    void snapCoveOpenExportedFolder() const;

    SnapCoveTranslationInterface* snapCoveTranslation_ = nullptr;
    QStackedWidget* snapCovePages_ = nullptr;
    QLabel* snapCoveStatusTitle_ = nullptr;
    QProgressBar* snapCoveProgressBar_ = nullptr;
    QLabel* snapCoveStageLabel_ = nullptr;
    QPushButton* snapCoveCancelButton_ = nullptr;
    QLabel* snapCoveCompleteTitle_ = nullptr;
    QLabel* snapCoveCompletePathLabel_ = nullptr;
    QPushButton* snapCoveCompleteButton_ = nullptr;
    QPushButton* snapCoveOpenFileButton_ = nullptr;
    QPushButton* snapCoveOpenFolderButton_ = nullptr;
    QString snapCoveExportedPath_;
    bool snapCoveCancelled_ = false;
    bool snapCoveErrorMode_ = false;
};

}
