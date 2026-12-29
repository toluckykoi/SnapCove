// @Author      ：幸运锦鲤
// @Time        : 2026-11-30
// @version     : C++
// @Update time : 2026-12-23
// @Description : 快速粘贴窗口

#pragma once

#include <snapcove/SnapCoveClipboardTypes.h>
#include <snapcove/SnapCoveUiTheme.h>

#include <QHash>
#include <QPoint>
#include <QRect>
#include <QSize>
#include <QString>
#include <QVector>
#include <QWidget>

class QLabel;
class QHideEvent;
class QKeyEvent;
class QLineEdit;
class QListWidget;
class QListWidgetItem;
class QPaintEvent;
class QPushButton;
class QResizeEvent;
class QShowEvent;
class QSplitter;
class QStackedWidget;
class QTextBrowser;
class QTimer;
class QToolButton;

namespace snapcove
{

class SnapCoveClipboardService;
class SnapCoveTranslationInterface;

// 暴露供回归测试使用（tests/test_quick_paste_style.cpp）。
[[nodiscard]] QString snapCoveQuickPasteStyleSheet(const SnapCoveUiTheme& theme);

class SnapCoveQuickPasteWindow final : public QWidget
{
    Q_OBJECT

  public:
    explicit SnapCoveQuickPasteWindow(SnapCoveClipboardService* service,
                                      SnapCoveTranslationInterface* translation = nullptr,
                                      QWidget* parent = nullptr);
    ~SnapCoveQuickPasteWindow() override;

    void snapCoveShowNearCursor();

    void snapCoveShowNearAnchor(const QRect& anchorPhysical);

    void snapCoveHideQuickPaste(bool releaseFocus = true);
    void snapCoveRefresh();
    void snapCoveSetPreviewVisible(bool visible);
    bool snapCovePreviewVisible() const;
    void snapCoveShowGroups(bool visible);
    qint64 snapCoveSelectedClipId() const;

  signals:
    void snapCoveSettingsRequested();

  protected:
    void paintEvent(QPaintEvent* event) override;
    void keyPressEvent(QKeyEvent* event) override;
    void showEvent(QShowEvent* event) override;
    void hideEvent(QHideEvent* event) override;
    void resizeEvent(QResizeEvent* event) override;
    void changeEvent(QEvent* event) override;
    bool event(QEvent* event) override;
    bool eventFilter(QObject* watched, QEvent* event) override;

  private:
    void snapCoveBuildUi();
    void snapCoveApplyTheme();
    bool snapCoveHandleShortcutKey(QKeyEvent* event);
    void snapCoveBeginDrag(const QPoint& globalPosition);
    void snapCoveEndDrag();
    void snapCoveStopDragWatchdog();
    void snapCoveKeepDragSize();
    Qt::Edges snapCoveResizeEdgesAt(const QPoint& position) const;
    bool snapCoveBeginResize(Qt::Edges edges, const QPoint& globalPosition);
    void snapCoveUpdateResize(const QPoint& globalPosition);
    void snapCoveEndResize();
    void snapCoveStopResizeWatchdog();
    void snapCoveApplyResizeCursor(Qt::Edges edges);
    void snapCoveApplyPendingAlwaysOnTop();
    void snapCoveEnsureOnScreen();
    void snapCoveHandleScreenChange();
    void snapCoveSyncScreenScale();
    void snapCoveScheduleScreenSettle();
    void snapCoveApplyScreenSettle();
    void snapCoveReleaseFocusToTarget();
    void snapCoveReloadGroups();
    void snapCoveReloadClips(bool preserveSelection);
    void snapCoveUpdatePreview();
    void snapCoveUpdateStatus();
    void snapCoveUpdateListFade();
    void snapCovePasteSelected(SnapCoveClipboardPasteMode mode);
    void snapCoveCopySelected();
    void snapCoveDeleteSelected();
    void snapCoveEditSelected();
    void snapCoveCreateNewClip();
    void snapCoveCreateGroup();
    void snapCoveRenameGroup();
    void snapCoveDeleteGroup();
    void snapCoveMoveSelectedToGroup();
    void snapCoveReorderSelected(SnapCoveClipboardMove move);
    void snapCoveSetSticky(SnapCoveClipboardSticky sticky);
    void snapCoveToggleDontAutoDelete();
    void snapCoveShowClipProperties();
    void snapCoveDeleteClipData();
    void snapCoveCompareWithClipboard();
    void snapCoveExportSelected();
    void snapCoveImportFileContents();
    void snapCoveExportSelectedImage();
    void snapCoveFilterOnSelected();
    void snapCoveImportClips();
    void snapCoveBackupDatabase();
    void snapCoveRestoreDatabase();
    void snapCoveShowStatistics();
    void snapCoveShowCopyBuffers();
    void snapCoveApplyTextTransform(int transform);
    void snapCoveShowContextMenu(const QPoint& position);
    bool snapCoveRestoreGeometry();
    void snapCoveSaveGeometry();
    void snapCoveScheduleHideOnFocusLoss();
    QListWidgetItem* snapCoveCurrentItem() const;
    qint64 snapCoveCurrentClipId() const;
    QString snapCoveText(const QString& key, const QString& fallback) const;
    QString snapCoveSelectedText() const;
    void snapCoveSelectClip(qint64 id);

    SnapCoveClipboardService* snapCoveService_ = nullptr;
    SnapCoveTranslationInterface* snapCoveTranslation_ = nullptr;
    QLineEdit* snapCoveSearch_ = nullptr;
    QListWidget* snapCoveGroups_ = nullptr;
    QListWidget* snapCoveClips_ = nullptr;
    QStackedWidget* snapCovePreviewStack_ = nullptr;
    QTextBrowser* snapCovePreviewText_ = nullptr;
    QLabel* snapCovePreviewImage_ = nullptr;
    QLabel* snapCovePreviewMeta_ = nullptr;
    QLabel* snapCoveStatus_ = nullptr;
    QWidget* snapCoveListFade_ = nullptr;
    QToolButton* snapCoveGroupsToggle_ = nullptr;
    QToolButton* snapCovePreviewToggle_ = nullptr;
    QWidget* snapCoveGroupPanel_ = nullptr;
    QSplitter* snapCoveSplitter_ = nullptr;
    QVector<SnapCoveClipboardItem> snapCoveItems_;
    struct SnapCoveClipThumbnailCacheEntry
    {
        quint32 crc = 0;
        QImage image;
    };
    QHash<qint64, SnapCoveClipThumbnailCacheEntry> snapCoveThumbnailCache_;
    qint64 snapCoveGroupId_ = 0;
    qint64 snapCovePendingSelectId_ = -1;
    bool snapCovePreviewVisible_ = true;
    bool snapCoveGroupsVisible_ = false;
    bool snapCoveReloading_ = false;
    bool snapCoveDragging_ = false;
    bool snapCoveDragUsesSystemMove_ = false;
    bool snapCoveDragOverrideCursor_ = false;
    bool snapCoveApplyingTheme_ = false;
    bool snapCovePendingAlwaysOnTop_ = false;
    bool snapCoveHasPendingAlwaysOnTop_ = false;
    int snapCoveDragIdleTicks_ = 0;

    bool snapCoveResizing_ = false;
    bool snapCoveResizeUsesSystem_ = false;
    bool snapCoveCursorOverridden_ = false;
    bool snapCoveScaleSyncing_ = false;
    bool snapCoveSettling_ = false;
    bool snapCovePendingDragSizeRestore_ = false;
    int snapCoveResizeIdleTicks_ = 0;
    int snapCoveAppliedOpacityPercent_ = -1;
    qreal snapCoveLastDpr_ = 0.0;
    Qt::CursorShape snapCoveHoverCursorShape_ = Qt::ArrowCursor;
    QSize snapCovePreferredSize_;
    Qt::Edges snapCoveResizeEdges_ = {};
    QRect snapCoveResizeStartGeometry_;
    QPoint snapCoveResizeStartGlobal_;

    bool snapCovePositionedBeforeShow_ = false;
    QPoint snapCoveDragOffset_;
    QPoint snapCoveDragStartGlobal_;
    QRect snapCoveDragStartGeometry_;
    qint64 snapCoveShownAtMs_ = 0;
    QTimer* snapCoveDragWatchdog_ = nullptr;
    QTimer* snapCoveResizeWatchdog_ = nullptr;
    QTimer* snapCoveScreenSettleTimer_ = nullptr;
    QTimer* snapCoveClipReloadTimer_ = nullptr;
    SnapCoveUiTheme snapCoveTheme_ = snapCoveUiThemeFor(QPalette());
    QString snapCoveStyleSheet_;
};

}
