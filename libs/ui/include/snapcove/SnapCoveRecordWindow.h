// @Author      ：幸运锦鲤
// @Time        : 2026-11-17
// @version     : C++
// @Update time : 2026-12-23
// @Description : 录屏控制窗口

#pragma once

#include <snapcove/SnapCoveRecordTypes.h>
#include <snapcove/SnapCoveUiTheme.h>

#include <QElapsedTimer>
#include <QLabel>
#include <QPair>
#include <QVector>
#include <QWidget>

class QEvent;
class QToolButton;
class QComboBox;

namespace snapcove
{

class SnapCoveTranslationInterface;

class SnapCoveRecordWindow final : public QWidget
{
    Q_OBJECT

  public:
    explicit SnapCoveRecordWindow(SnapCoveTranslationInterface* translation,
                                  QWidget* parent = nullptr);
    ~SnapCoveRecordWindow() override;

    SnapCoveRecordConfig config() const;
    void setConfig(const SnapCoveRecordConfig& config);

    bool isQuickMode() const;
    void setQuickMode(bool quick);

    void setCountdown(int seconds);
    void setRecording(bool recording);
    void setPaused(bool paused);
    void setRecordingTime(qint64 timelineMs);
    void setActualFps(double fps);
    void setTrackStatuses(const QVector<SnapCoveRecordTrackStatus>& statuses);

    void attachTo(const QRect& selectionDip, const QRect& availableDip);
    void snapCoveFollowSelection(const QRect& selectionDip);
    void snapCoveEnsureVisible();
    void snapCoveRaiseTopmost();

    QString text(const QString& key, const QString& fallback) const;

    QToolButton* recordStartButton() const
    {
        return snapCoveRecordButton_;
    }

  signals:
    void recordStartRequested();
    void pauseToggled(bool paused);
    void stopRequested();
    void cancelRequested();
    void configChanged(const SnapCoveRecordConfig& config);
    void toolbarMoved(const QPoint& deltaDip);

  protected:
    void paintEvent(QPaintEvent* event) override;
    void changeEvent(QEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;
    void showEvent(QShowEvent* event) override;

  private:
    QToolButton* snapCoveCreateButton(const QString& iconName, const QString& tooltip,
                                      bool checkable);
    QWidget* snapCoveBuildPreRecordBar();
    QWidget* snapCoveBuildRecordingBar();
    QComboBox* snapCoveMakeCombo(const QVector<QPair<QString, int>>& items, const QString& tooltip,
                                 const QString& popupTitle, QWidget* parent);
    QWidget* snapCoveMakeSeparator(QWidget* parent);
    QToolButton* snapCoveMakeDragGrip(QWidget* parent);
    void snapCoveShowBar(QWidget* bar);
    void snapCoveUpdateFormatControls();
    void snapCoveApplyTheme();
    void snapCoveUpdateLiveDot();
    void snapCoveRefreshIcons();
    void snapCoveBeginToolbarDrag(const QPoint& globalPos);
    void snapCoveContinueToolbarDrag(const QPoint& globalPos);
    void snapCoveEndToolbarDrag();
    void snapCoveClampToScreen(const QRect& selectionDip, const QRect& availableDip);

    SnapCoveTranslationInterface* snapCoveTranslation_ = nullptr;
    QWidget* snapCovePreRecordBar_ = nullptr;
    QWidget* snapCoveRecordingBar_ = nullptr;

    QComboBox* snapCoveModeCombo_ = nullptr;
    QComboBox* snapCoveFpsCombo_ = nullptr;
    QComboBox* snapCoveDelayCombo_ = nullptr;
    QComboBox* snapCoveFormatCombo_ = nullptr;
    QComboBox* snapCoveQualityCombo_ = nullptr;
    QToolButton* snapCoveMouseButton_ = nullptr;
    QToolButton* snapCoveKeyboardButton_ = nullptr;
    QToolButton* snapCoveSystemAudioButton_ = nullptr;
    QToolButton* snapCoveMicButton_ = nullptr;
    QToolButton* snapCoveCameraButton_ = nullptr;
    QToolButton* snapCoveRecordButton_ = nullptr;
    QLabel* snapCoveCountdownLabel_ = nullptr;

    QLabel* snapCoveLiveDot_ = nullptr;
    QToolButton* snapCovePauseButton_ = nullptr;
    QLabel* snapCoveTimeLabel_ = nullptr;
    QLabel* snapCoveFpsLabel_ = nullptr;
    QLabel* snapCoveTrackWarningLabel_ = nullptr;
    QToolButton* snapCoveStopButton_ = nullptr;

    QVector<QPair<QToolButton*, QString>> snapCoveIconButtons_;
    QVector<QToolButton*> snapCoveGripButtons_;
    QVector<QWidget*> snapCoveSeparators_;
    SnapCoveUiTheme snapCoveTheme_;

    SnapCoveRecordConfig snapCoveConfig_;
    bool snapCoveRecording_ = false;
    bool snapCovePaused_ = false;
    bool snapCoveDragging_ = false;
    bool snapCoveManualPlacement_ = false;
    QPoint snapCoveDragOffset_;
    QRect snapCoveSelectionDip_;
    QRect snapCoveAvailableDip_;
};

}
