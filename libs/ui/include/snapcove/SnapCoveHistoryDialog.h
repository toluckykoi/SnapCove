// @Author      ：幸运锦鲤
// @Time        : 2026-11-12
// @version     : C++
// @Update time : 2026-12-23
// @Description : 历史记录浏览对话框

#pragma once

#include <QDialog>
#include <QSet>
#include <QVector>

#include <snapcove/SnapCoveHistoryTypes.h>

class QLabel;
class QLineEdit;
class QListWidget;
class QPushButton;
class QTimer;
class QShowEvent;

namespace snapcove
{

class SnapCoveConfigServiceInterface;
class SnapCoveEditorServiceInterface;
class SnapCoveHistoryServiceInterface;
class SnapCoveTranslationInterface;

class SnapCoveHistoryDialog final : public QDialog
{
    Q_OBJECT

  public:
    SnapCoveHistoryDialog(SnapCoveHistoryServiceInterface* history,
                          SnapCoveEditorServiceInterface* editor,
                          SnapCoveTranslationInterface* translation,
                          SnapCoveConfigServiceInterface* config = nullptr,
                          QWidget* parent = nullptr);
    ~SnapCoveHistoryDialog() override;

    void refresh();
    void setSelectionHistoryPath(const QString& path);

  protected:
    void showEvent(QShowEvent* event) override;
    bool event(QEvent* event) override;

  private:
    void snapCoveRebuildList();
    void snapCoveLoadNextPage(bool reset);
    void snapCoveAppendRecord(const SnapCoveHistoryRecord& record, bool showThumbnails);
    void snapCoveUpdateStatus();
    QPixmap snapCoveCachedThumbnail(const QString& thumbnailPath) const;
    void snapCoveGenerateMissingThumbnail(qint64 recordId, const QString& imagePath,
                                          const QString& thumbnailPath, const QString& desktopPath,
                                          const QRect& selectionRect);
    void snapCoveQueueMissingThumbnail(qint64 recordId, const QString& imagePath,
                                       const QString& thumbnailPath, const QString& desktopPath,
                                       const QRect& selectionRect);
    void snapCoveProcessNextThumbnail();
    void snapCoveOpenSelected();
    void snapCoveDeleteSelected();
    void snapCoveClearAll();
    void snapCoveClearAreaHistory();
    void snapCoveOpenFolder();
    void snapCoveUpdateButtons();
    SnapCoveHistoryRecord snapCoveSelectedRecord(bool* found) const;
    QString snapCoveText(const QString& key, const QString& fallback) const;
    QString snapCoveSourceLabel(const QString& sourceId) const;

    SnapCoveHistoryServiceInterface* snapCoveHistory_ = nullptr;
    SnapCoveEditorServiceInterface* snapCoveEditor_ = nullptr;
    SnapCoveTranslationInterface* snapCoveTranslation_ = nullptr;
    SnapCoveConfigServiceInterface* snapCoveConfig_ = nullptr;
    QLineEdit* snapCoveSearchEdit_ = nullptr;
    QListWidget* snapCoveList_ = nullptr;
    QLabel* snapCoveStatusLabel_ = nullptr;
    QPushButton* snapCoveOpenButton_ = nullptr;
    QPushButton* snapCoveDeleteButton_ = nullptr;
    QPushButton* snapCoveClearButton_ = nullptr;
    QPushButton* snapCoveClearAreasButton_ = nullptr;
    QPushButton* snapCoveFolderButton_ = nullptr;
    QTimer* snapCoveSearchTimer_ = nullptr;
    QVector<SnapCoveHistoryRecord> snapCoveRecords_;
    QTimer* snapCoveThumbnailTimer_ = nullptr;
    QVector<qint64> snapCoveThumbRecordIds_;
    QVector<QString> snapCoveThumbImagePaths_;
    QVector<QString> snapCoveThumbThumbnailPaths_;
    QVector<QString> snapCoveThumbDesktopPaths_;
    QVector<QRect> snapCoveThumbSelections_;
    QSet<QString> snapCoveThumbSaveFailed_;
    bool snapCoveOpening_ = false;
    bool snapCoveThumbnailInFlight_ = false;
    bool snapCoveHasMore_ = false;
    bool snapCoveLoadingPage_ = false;
    bool snapCoveFirstActivationHandled_ = false;
    int snapCoveLoadedOffset_ = 0;
    qint64 snapCovePendingSelectionId_ = 0;
    int snapCovePendingScrollValue_ = -1;
    QString snapCoveSelectionHistoryPath_;
};

}
