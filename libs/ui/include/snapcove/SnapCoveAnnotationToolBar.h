// @Author      ：幸运锦鲤
// @Time        : 2026-11-12
// @version     : C++
// @Update time : 2026-12-23
// @Description : 标注工具栏

#pragma once

#include <snapcove/SnapCoveUiTheme.h>

#include <QColor>
#include <QPair>
#include <QSet>
#include <QString>
#include <QStringList>
#include <QVector>
#include <QWidget>

class QAction;
class QButtonGroup;
class QEvent;
class QFrame;
class QHBoxLayout;
class QIcon;
class QMenu;
class QMouseEvent;
class QMoveEvent;
class QShowEvent;
class QTimer;
class QToolButton;

namespace snapcove
{

class SnapCoveAnnotationPropertyPanel;
class SnapCoveAnnotationRegistryInterface;
class SnapCoveTranslationInterface;

class SnapCoveAnnotationToolBar final : public QWidget
{
    Q_OBJECT

  public:
    enum class InlineActionProfile
    {
        Screenshot,
        PinEdit
    };

    SnapCoveAnnotationToolBar(SnapCoveAnnotationRegistryInterface* registry,
                              SnapCoveTranslationInterface* translation, QWidget* parent = nullptr,
                              bool inlineMode = false, const QStringList& allowedTools = {},
                              InlineActionProfile inlineProfile = InlineActionProfile::Screenshot);

    void setCurrentTool(const QString& toolId);
    void setUndoState(bool canUndo, bool canRedo);
    bool isInlineMode() const;
    QString currentShapeToolId() const;

    bool showBar(const QString& reason = QString());
    bool hideBar(const QString& reason = QString());
    bool isBarShown() const;
    QStringList hideReasons() const;

    void setPrimaryRefRect(const QRect& globalRect);
    QRect primaryRefRect() const;
    void setSecondaryRefRect(const QRect& globalRect);
    QRect secondaryRefRect() const;
    void setLimitRefRect(const QRect& globalRect);
    QRect limitRefRect() const;

    void readjust(bool immediately = true);
    bool isArrangeManual() const;
    void resetArrange();
    void raiseBar();
    void setHostOrigin(const QPoint& globalOrigin);
    bool isHosted() const;

    SnapCoveAnnotationPropertyPanel* stylePanel() const;
    void setStyleAvailable(bool available);
    void setStylePanelVisible(bool visible);
    bool isStylePanelVisible() const;

    QRect stylePanelGlobalRect() const;
    bool isStylePopupDragging() const;
    QWidget* stylePopupWindow() const;
    void beginStylePopupDrag(const QPoint& globalPress);
    void moveStylePopupDragTo(const QPoint& globalPos);
    void endStylePopupDrag();

  protected:
    void paintEvent(QPaintEvent* event) override;
    void changeEvent(QEvent* event) override;
    void showEvent(QShowEvent* event) override;
    void moveEvent(QMoveEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;
    void mouseDoubleClickEvent(QMouseEvent* event) override;
    bool eventFilter(QObject* watched, QEvent* event) override;

  signals:
    void toolSelected(const QString& toolId);
    void undoRequested();
    void redoRequested();
    void deleteRequested();
    void clearRequested();
    void copyRequested();
    void saveRequested();
    void closeRequested();
    void copyAndCloseRequested();
    void longCaptureRequested();
    void screenRecordRequested();
    void pinRequested();
    void translateRequested();
    void doneRequested();

  private:
    using SnapCoveTheme = SnapCoveUiTheme;

    static constexpr int snapCoveBarIconSize = 20;

    SnapCoveTheme snapCoveCurrentTheme() const;
    void snapCoveApplyTheme();
    void snapCoveApplyInlineStyle(const SnapCoveTheme& theme);
    void snapCoveApplyStyleCardTheme(const SnapCoveTheme& theme);
    QIcon snapCoveThemedIcon(const QString& name, const SnapCoveTheme& theme,
                             int targetSize = snapCoveBarIconSize) const;
    void snapCoveRefreshIcons();

    QToolButton* snapCoveCreateButton(const QString& toolId, const QString& iconName,
                                      const QString& tooltip, bool checkable);
    QToolButton* snapCoveAddToolButton(QHBoxLayout* layout, QButtonGroup* group,
                                       const QString& toolId);
    struct SnapCoveToolGroupState
    {
        QStringList toolIds;
        QString currentToolId;
        QToolButton* button = nullptr;
        QToolButton* menuButton = nullptr;
        QMenu* menu = nullptr;
        QVector<QAction*> actions;
    };

    void snapCoveBuildInlineToolButtons(QHBoxLayout* layout, QButtonGroup* group);
    void snapCoveBuildToolGroup(QHBoxLayout* layout, QButtonGroup* group,
                                const QStringList& toolIds);
    SnapCoveToolGroupState* snapCoveGroupForTool(const QString& toolId);
    void snapCoveApplyGroupTool(SnapCoveToolGroupState& groupState, const QString& toolId);
    void snapCoveSyncGroupMenu(SnapCoveToolGroupState& groupState);
    void snapCoveBuildMoveMarker(QHBoxLayout* layout);
    void snapCoveApplyVisibility();
    void snapCoveReadjustPos();
    void snapCoveSyncScreenScale();
    QRect snapCoveAvailableRect() const;
    void snapCoveSelectShape(const QString& toolId);
    QStringList snapCoveShapeToolIds() const;
    QString snapCoveToolDisplay(const QString& toolId) const;
    QString snapCoveToolIconName(const QString& toolId) const;
    bool snapCoveToolAllowed(const QString& toolId) const;

    void snapCoveBuildStylePanel();
    void snapCovePositionStylePanel();
    void snapCoveToggleStylePanel(bool visible);
    void snapCoveGrabStylePopupMouse();
    void snapCoveReleaseStylePopupMouse();
    void snapCoveRaiseStylePopupToTop();

    void snapCoveToggleMorePopup();
    void snapCoveShowMorePopup();
    void snapCovePositionMorePopup();

    SnapCoveAnnotationRegistryInterface* snapCoveRegistry_ = nullptr;
    SnapCoveTranslationInterface* snapCoveTranslation_ = nullptr;
    QVector<QToolButton*> snapCoveToolButtons_;
    QVector<QPair<QToolButton*, QString>> snapCoveIconButtons_;
    QToolButton* snapCoveUndoButton_ = nullptr;
    QToolButton* snapCoveRedoButton_ = nullptr;
    QToolButton* snapCoveStyleButton_ = nullptr;
    QWidget* snapCoveStylePopup_ = nullptr;
    QFrame* snapCoveStyleCard_ = nullptr;
    SnapCoveAnnotationPropertyPanel* snapCoveStylePanel_ = nullptr;
    QVector<SnapCoveToolGroupState> snapCoveToolGroups_;
    QVector<QToolButton*> snapCoveChevronButtons_;
    QMenu* snapCoveMoreMenu_ = nullptr;
    QToolButton* snapCoveMoreButton_ = nullptr;
    QWidget* snapCoveMorePopup_ = nullptr;
    QString snapCoveShapeToolId_;
    bool snapCoveInlineMode_ = false;
    InlineActionProfile snapCoveInlineProfile_ = InlineActionProfile::Screenshot;
    QStringList snapCoveAllowedTools_;

    QSet<QString> snapCoveHideReasons_;
    QRect snapCovePrimaryRefRect_;
    QRect snapCoveSecondaryRefRect_;
    QRect snapCoveLimitRefRect_;
    bool snapCoveArrangeManual_ = false;
    bool snapCoveScaleSyncing_ = false;
    qreal snapCoveLastDpr_ = 0.0;
    bool snapCoveDragging_ = false;
    bool snapCoveStylePopupDragging_ = false;
    bool snapCoveStylePopupManual_ = false;
    bool snapCoveStylePopupGrabbed_ = false;
    bool snapCoveStylePopupNativeCaptured_ = false;
    QPoint snapCoveStylePopupDragOffset_;
    QTimer* snapCoveReadjustTimer_ = nullptr;
    bool snapCoveApplyingTheme_ = false;
    QPoint snapCoveDragOffset_;
    QPoint snapCoveHostOrigin_;
    QWidget* snapCoveMoveMarker_ = nullptr;
};

}
