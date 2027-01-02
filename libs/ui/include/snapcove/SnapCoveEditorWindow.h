// @Author      ：幸运锦鲤
// @Time        : 2026-11-12
// @version     : C++
// @Update time : 2026-12-23
// @Description : 截图编辑窗口

#pragma once

#include <snapcove/SnapCoveAnnotationTypes.h>
#include <snapcove/SnapCoveEditorServiceInterface.h>
#include <snapcove/SnapCoveHistoryTypes.h>
#include <snapcove/SnapCoveNavigationCursor.h>

#include <QImage>
#include <QPoint>
#include <QPointer>
#include <QRect>
#include <QRectF>
#include <QSize>
#include <QVector>
#include <QVariantMap>
#include <QWidget>

class QGraphicsPixmapItem;
class QLabel;
class QPushButton;
class QShortcut;
class QTimer;
class QUndoStack;

namespace snapcove
{

class SnapCoveAnnotationPropertyPanel;
class SnapCoveAnnotationRegistryInterface;
class SnapCoveAnnotationScene;
class SnapCoveAnnotationToolBar;
class SnapCoveAnnotationView;
class SnapCoveAnnotationItem;
class SnapCoveConfigServiceInterface;
class SnapCoveEventBusInterface;
class SnapCoveHistoryServiceInterface;
class SnapCoveInlineHost;
class SnapCoveOutputServiceInterface;
class SnapCoveTranslationInterface;

class SnapCoveEditorWindow final : public QWidget
{
    Q_OBJECT

  public:
    SnapCoveEditorWindow(SnapCoveAnnotationRegistryInterface* registry,
                         SnapCoveOutputServiceInterface* output,
                         SnapCoveConfigServiceInterface* config,
                         SnapCoveTranslationInterface* translation,
                         SnapCoveHistoryServiceInterface* history,
                         const SnapCoveEditorRequest& request, QWidget* parent = nullptr,
                         SnapCoveEventBusInterface* events = nullptr);
    ~SnapCoveEditorWindow() override;

    void closeWithoutPrompt();
    QString imagePath() const;
    QString sourceId() const;
    bool isClosing() const;
    bool navigateShotHistory(int delta, QString* error = nullptr);

  Q_SIGNALS:
    void closed();

  protected:
    void closeEvent(QCloseEvent* event) override;
    void resizeEvent(QResizeEvent* event) override;
    void paintEvent(QPaintEvent* event) override;
    bool eventFilter(QObject* watched, QEvent* event) override;

  private:
    struct SnapCoveInlineSegment
    {
        QWidget* window = nullptr;
        SnapCoveAnnotationView* view = nullptr;
        QWidget* frame = nullptr;
        QRect screenPx;
        QRect screenDip;
        QRect geometryDip;
        QRect visiblePhysical;
        qreal dpr = 1.0;
        int edgeMask = 0;
    };

    void snapCoveBuildUi();
    void snapCoveBuildInlineUi();
    bool snapCoveInlineHosted() const;
    QPoint snapCoveInlineHostPoint(const QPoint& global) const;
    QPoint snapCoveInlineHostOrigin() const;
    QRect snapCoveInlineHostRect(const QRect& global) const;
    void snapCoveSyncHostGeometry();
    void snapCoveHideInlineChromeForDialog();
    void snapCoveRestoreInlineChromeAfterDialog();
    void snapCovePositionShortcutHintOverlay();
    bool snapCoveOverlaysSuspendedForDialog_ = false;
    void snapCovePositionInlineWindows();
    void snapCoveUpdateToolBarRefs(const QRect& selectionDip);
    void snapCoveApplyPinCanvasTransform();
    void snapCoveCommitPinEdit();
    void snapCoveFinishPinEdit();
    void snapCoveApplyPinMove(const QPoint& deltaDip);
    void snapCoveConfigureInlineCanvas();
    void snapCoveApplyFrameRect(const QRect& desiredDip);
    QRect snapCoveClampFrameDip(const QRect& rect) const;
    void snapCoveApplyFrameRectPhysical(const QRect& desiredPhysical);
    QRect snapCoveClampFramePhysical(const QRect& rect) const;
    void snapCoveBuildInlineSegments();
    void snapCoveSyncInlineSegments();
    void snapCoveCreateInlineSegmentWindow(SnapCoveInlineSegment* segment);
    void snapCoveConfigureInlineView(SnapCoveAnnotationView* view);
    QVector<SnapCoveInlineSegment>
    snapCoveComputeInlineSegments(const QRect& selectionPhysical) const;
    SnapCoveInlineSegment* snapCoveSegmentForViewport(const QObject* watched);
    void snapCoveApplyInlineViewport(const SnapCoveInlineSegment& segment);
    QRect snapCoveDipRectForScreen(const QRect& physical, const SnapCoveScreenInfo& screen) const;
    QPoint snapCoveCursorPhysical() const;
    void snapCoveSyncInlineViewsTool(const QString& toolId);
    void snapCoveCommitAllTextEdits();
    void snapCoveDestroyInlineSegments();
    int snapCoveFrameEdgeAt(const QPoint& viewportPos, SnapCoveAnnotationView* view) const;
    void snapCoveUpdateFrameCursor(const QPoint& viewportPos, SnapCoveAnnotationView* view);
    void snapCoveUpdateLiveViewport();
    void snapCoveRaiseAboveOverlays();
    QRectF snapCoveExportSceneRect() const;
    void snapCoveApplyTool(const QString& toolId);
    void snapCoveUpdateStyleContext(const SnapCoveAnnotationStyle& style, quint32 capabilities,
                                    bool hasSelection);
    void snapCoveUpdateContextForSelection();
    void snapCoveOnStyleEdited(const SnapCoveAnnotationStyle& style);
    void snapCoveOnToolStyleAdjusted(const SnapCoveAnnotationStyle& style);
    void snapCoveResetStyle();
    void snapCovePersistStyle(const SnapCoveAnnotationStyle& style);
    SnapCoveAnnotationStyle snapCoveRememberedStyle(const QString& toolId,
                                                    const SnapCoveAnnotationStyle& base) const;
    SnapCoveAnnotationStyle snapCoveToolDefaultStyle(const QString& toolId) const;
    static qreal snapCoveBaseStrokeWidth();
    static qreal snapCoveBaseFontSize();
    quint32 snapCoveCapabilitiesForTool(const QString& toolId) const;
    quint32 snapCoveCapabilitiesForItems(const QVector<SnapCoveAnnotationItem*>& items) const;
    bool snapCoveToolDescriptor(const QString& toolId,
                                SnapCoveAnnotationToolDescriptor* descriptor) const;

    QImage snapCoveRenderImage();
    void snapCoveCopy();
    void snapCoveCopyAndClose();
    void snapCoveSave();
    void snapCovePin();
    void snapCoveRequestTranslate();
    void snapCoveHideTranslateChrome();
    void snapCoveRestoreTranslateChrome();
    void snapCoveShowTranslateOverlay(const QImage& image);
    void snapCoveRemoveTranslateOverlay();
    void snapCoveResetTranslateState();
    void snapCoveHandleTranslateResult(const QVariantMap& payload);
    void snapCoveRequestLongCapture();
    void snapCoveRequestScreenRecord();
    void snapCoveClear();
    void snapCoveUpdateTitle();
    void snapCoveUpdateZoomLabel(qreal zoom);
    QString snapCoveText(const QString& key, const QString& fallback) const;
    QString snapCoveSourceLabel() const;
    bool snapCoveWriteSidecar(const QString& imagePath, QString* error);
    QString snapCoveCurrentAnnotationJson() const;
    QString snapCoveSceneAnnotationJson(bool exportRect) const;
    bool snapCoveApplyAnnotationJson(const QString& annotationJson, bool showWarning,
                                     const QPointF& offset = QPointF(),
                                     const QSize& canvasSize = QSize());
    bool snapCoveHasUnsavedChanges() const;
    void snapCoveMarkClean();
    void snapCoveRecordHistory(const QImage& image);
    void snapCoveInstallShotHistoryShortcuts(SnapCoveAnnotationView* view);
    void snapCoveNavigateShotHistoryFromUi(int delta);
    void snapCoveUpdateShotHistoryShortcutState();
    bool snapCoveLoadShotRecords(QString* error);
    void snapCoveBeginShotSnapshot();
    bool snapCoveApplyShotRecord(const QImage& image, const QString& annotationJson,
                                 qint64 recordId);
    void snapCoveRestoreCurrentShot();
    void snapCoveUpdateShotRecordView(bool navigating);
    bool snapCoveEnterDesktopRecordView(const QImage& desktopImage, const QRect& selectionRect,
                                        const QString& annotationJson, qint64 recordId);
    void snapCoveLeaveDesktopRecordView();
    void snapCoveResizeForDesktopRecord();
    QImage snapCoveHistoryBaseImage() const;
    SnapCoveHistorySnapshot snapCoveCurrentSnapshot() const;

    SnapCoveAnnotationRegistryInterface* snapCoveRegistry_ = nullptr;
    SnapCoveOutputServiceInterface* snapCoveOutput_ = nullptr;
    SnapCoveConfigServiceInterface* snapCoveConfig_ = nullptr;
    SnapCoveTranslationInterface* snapCoveTranslation_ = nullptr;
    SnapCoveHistoryServiceInterface* snapCoveHistory_ = nullptr;
    SnapCoveEventBusInterface* snapCoveEvents_ = nullptr;
    SnapCoveEditorRequest snapCoveRequest_;

    SnapCoveAnnotationScene* snapCoveScene_ = nullptr;
    SnapCoveAnnotationView* snapCoveView_ = nullptr;
    SnapCoveAnnotationToolBar* snapCoveToolBar_ = nullptr;
    SnapCoveAnnotationPropertyPanel* snapCovePanel_ = nullptr;
    QWidget* snapCoveInlineFrame_ = nullptr;
    QWidget* snapCoveShortcutHintOverlay_ = nullptr;
    SnapCoveInlineHost* snapCoveInlineHost_ = nullptr;
    bool snapCoveForwardingKey_ = false;
    QUndoStack* snapCoveUndoStack_ = nullptr;

    QLabel* snapCoveSizeLabel_ = nullptr;
    QLabel* snapCoveZoomLabel_ = nullptr;
    QPushButton* snapCoveFitButton_ = nullptr;
    QPushButton* snapCoveActualButton_ = nullptr;
    QPushButton* snapCoveCopyButton_ = nullptr;
    QPushButton* snapCoveSaveButton_ = nullptr;
    QPushButton* snapCoveCloseButton_ = nullptr;

    QString snapCoveImagePath_;
    bool snapCoveInlineMode_ = false;
    bool snapCovePinEditMode_ = false;
    bool snapCovePinEditCommitted_ = false;
    bool snapCoveForceClose_ = false;
    bool snapCoveClosing_ = false;
    bool snapCoveCopyAndClosePending_ = false;
    bool snapCoveDocumentLoaded_ = false;

    bool snapCoveLiveSelection_ = false;
    bool snapCoveLiveSessionLost_ = false;
    bool snapCoveShotSnapshotActive_ = false;
    bool snapCoveRestoredDirty_ = false;
    bool snapCoveShotCurrentDirty_ = false;
    SnapCoveNavigationCursor snapCoveShotCursor_;
    QVector<SnapCoveHistoryRecord> snapCoveShotRecords_;
    QImage snapCoveShotCurrentImage_;
    QImage snapCoveShotCurrentDesktopImage_;
    QRectF snapCoveShotCurrentDesktopRect_;
    QString snapCoveShotCurrentAnnotationJson_;
    QString snapCoveShotCurrentImagePath_;
    QString snapCoveShotCurrentSourceId_;
    qint64 snapCoveShotCurrentHistoryId_ = 0;
    qint64 snapCoveBaseHistoryRecordId_ = 0;
    QVector<QPointer<QShortcut>> snapCoveShotShortcuts_;
    bool snapCoveShotShortcutFocusHooked_ = false;
    QRect snapCoveSelectionDip_;
    QRect snapCoveSelectionPhysical_;
    QRect snapCoveSelectionBoundsDip_;
    QRect snapCoveSelectionBoundsPhysical_;
    QRect snapCoveDesktopGeometryPhysical_;
    QImage snapCoveDesktopImage_;
    QRect snapCoveDesktopSelectionPx_;
    QImage snapCoveDesktopRecordImage_;
    QRectF snapCoveDesktopRecordRect_;
    QRect snapCoveShotSavedGeometry_;
    QRect snapCovePrimaryScreenPx_;
    qreal snapCoveLiveViewScale_ = 1.0;
    QVector<SnapCoveInlineSegment> snapCoveSegments_;
    bool snapCoveFrameDragging_ = false;
    bool snapCovePinDragging_ = false;
    bool snapCovePinDragMoved_ = false;
    bool snapCovePinTransformApplying_ = false;
    QPoint snapCovePinDragLastGlobal_;
    int snapCoveFrameDragEdge_ = 0;
    QPoint snapCoveFrameDragStartGlobal_;
    QPoint snapCoveFrameDragStartPhysical_;
    QRect snapCoveFrameDragStartPhysicalRect_;
    QGraphicsPixmapItem* snapCoveTranslateOverlay_ = nullptr;
    QImage snapCoveTranslatedImage_;
    QString snapCoveTranslateRequestId_;
    QTimer* snapCoveTranslateTimeoutTimer_ = nullptr;
    int snapCoveTranslateResultSubscription_ = -1;
};

}
