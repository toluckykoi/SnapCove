// @Author      ：幸运锦鲤
// @Time        : 2026-11-16
// @version     : C++
// @Update time : 2026-12-23
// @Description : 长截图工具条与帧窗口

#pragma once

#include <QImage>
#include <QRect>
#include <QWidget>

class QLabel;
class QToolButton;

namespace snapcove
{

class SnapCoveTranslationInterface;

class SnapCoveLongShotBar final : public QWidget
{
    Q_OBJECT

  public:
    explicit SnapCoveLongShotBar(SnapCoveTranslationInterface* translation,
                                 QWidget* parent = nullptr);
    ~SnapCoveLongShotBar() override;

    bool isAutoScroll() const;
    void setAutoScroll(bool enabled);
    bool isHorizontal() const;
    void setHorizontal(bool horizontal);
    bool isRunning() const;
    void setRunning(bool running);
    bool snapCoveCaptureExclusionActive() const;
    void setProgress(int width, int height, int frameCount);
    void setStatusText(const QString& text);
    void snapCoveAttachTo(const QRect& selectionDip, const QRect& availableDip);

  signals:
    void startStopRequested();
    void autoScrollToggled(bool enabled);
    void horizontalToggled(bool horizontal);
    void simulateScrollRequested(int direction);
    void copyRequested();
    void saveRequested();
    void editRequested();
    void cancelRequested();

  protected:
    void paintEvent(QPaintEvent* event) override;
    void keyPressEvent(QKeyEvent* event) override;
    void changeEvent(QEvent* event) override;

  private:
    void snapCoveBuildUi();
    QToolButton* snapCoveCreateButton(const QString& iconName, const QString& tooltip,
                                      bool checkable);
    void snapCoveRefreshIcons();
    void snapCoveRefreshScrollButtons();
    QString snapCoveText(const QString& key, const QString& fallback) const;

    SnapCoveTranslationInterface* snapCoveTranslation_ = nullptr;
    QToolButton* snapCoveStartButton_ = nullptr;
    QToolButton* snapCoveAutoButton_ = nullptr;
    QToolButton* snapCoveHorizontalButton_ = nullptr;
    QToolButton* snapCoveScrollUpButton_ = nullptr;
    QToolButton* snapCoveScrollDownButton_ = nullptr;
    QToolButton* snapCoveCopyButton_ = nullptr;
    QToolButton* snapCoveSaveButton_ = nullptr;
    QToolButton* snapCoveEditButton_ = nullptr;
    QToolButton* snapCoveCancelButton_ = nullptr;
    QLabel* snapCoveStatusLabel_ = nullptr;
    bool snapCoveRunning_ = false;
    bool snapCoveCaptureExclusionActive_ = false;
};

class SnapCoveLongShotFrame final : public QWidget
{
    Q_OBJECT

  public:
    explicit SnapCoveLongShotFrame(const QRect& selectionDip, QWidget* parent = nullptr);
    ~SnapCoveLongShotFrame() override;

    void snapCoveSetSelectionDip(const QRect& selectionDip);

  signals:
    void cancelRequested();

  protected:
    void paintEvent(QPaintEvent* event) override;
    void keyPressEvent(QKeyEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void showEvent(QShowEvent* event) override;
    void resizeEvent(QResizeEvent* event) override;

  private:
    void snapCoveApplyHollowRegion();

    QRect snapCoveSelectionDip_;
};

}
