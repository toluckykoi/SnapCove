// @Author      ：幸运锦鲤
// @Time        : 2026-11-12
// @version     : C++
// @Update time : 2026-12-23
// @Description : 覆盖层窗口管理

#pragma once

#include <snapcove/SnapCoveHistoryTypes.h>
#include <snapcove/SnapCoveOverlayServiceInterface.h>
#include <snapcove/SnapCoveSelectionController.h>
#include <snapcove/SnapCoveSelectionHistory.h>

#include <QHash>
#include <QImage>
#include <QObject>
#include <QPoint>
#include <QPointer>
#include <QTimer>
#include <QVector>

#include <functional>

class QKeyEvent;
class QWidget;

namespace snapcove
{

class SnapCoveCaptureServiceInterface;
class SnapCoveOverlayWindow;
class SnapCovePlatformServiceInterface;
class SnapCoveTranslationInterface;

enum class SnapCoveChromeLayer
{
    Mask = 0,
    Content = 1,
    Toolbar = 2,
    StylePopup = 3,
    Popup = 4
};

QString snapCoveOverlayCancelActionId();
bool snapCoveChromeLayerFor(QWidget* widget, SnapCoveChromeLayer* layer);

class SnapCoveOverlayManager final : public QObject
{
    Q_OBJECT

  public:
    using Callback = std::function<void(const SnapCoveOverlayResult&)>;

    SnapCoveOverlayManager(SnapCovePlatformServiceInterface* platform,
                           SnapCoveTranslationInterface* translation, QObject* parent = nullptr);
    ~SnapCoveOverlayManager() override;

    bool isActive() const;
    bool isKeptVisible() const;
    bool isPointOverCaptureChrome(const QPoint& global) const;
    void ensureCaptureChromeOnTop();

    void setCaptureService(SnapCoveCaptureServiceInterface* capture);

    bool begin(const QVector<SnapCoveCaptureFrame>& frames, const SnapCoveOverlayOptions& options,
               Callback onFinished, QString* error);
    void cancel();
    void dismissKeptOverlay();
    bool showShotHistoryFromKept(qint64 recordId, QString* error);
    bool updateKeptSelectionDip(const QRect& selectionDip, QRect* appliedDip,
                                QRect* appliedPhysical, QString* error);
    bool updateKeptSelectionPhysical(const QRect& selectionPhysical, QRect* appliedPhysical,
                                     QRect* appliedDip, QString* error);

    SnapCoveSelectionController& controller();
    const SnapCoveSelectionController& controller() const;
    const QVector<SnapCoveCaptureFrame>& frames() const;
    const SnapCoveOverlayOptions& options() const;
    int activeIndex() const;
    QPoint cursorPhysical() const;

    QPoint lastCursorPhysical() const;
    QString text(const QString& key, const QString& fallback) const;

    const SnapCoveWindowInfo& hoverWindow() const;
    bool hasHoverWindow() const;

    bool canToggleHoverScope() const;
    bool canBrowseSelectionHistory() const;
    bool canBrowseShotHistory() const;

    void handlePress(int index);
    void handleMove(int index);
    void handleRelease(int index);
    void handleDoubleClick(int index);
    void handleKeyPress(int index, QKeyEvent* event);
    void beginReselection(int index);
    void setReselectionCallback(std::function<void()> callback);
    void setOverlaysSuspended(bool suspended);

    void requestRepaint();
    void snapCoveInvalidateInteractive(const QRect& oldSelection, const QRect& newSelection,
                                       const QPoint& oldCursor, const QPoint& newCursor,
                                       const QRect& oldHover, const QRect& newHover);
    void finishCopy();
    void finishSave();
    bool navigateSelectionHistory(int delta, bool* applied = nullptr);
    bool navigateShotHistory(int delta);
    bool isShowingShotHistory() const;

    SnapCoveColorFormat colorFormat() const;
    void setColorFormat(SnapCoveColorFormat format);
    QString copyColorAtCursor();
    QColor colorAt(const QPoint& physical) const;

  Q_SIGNALS:
    void reselectionStarted();

  protected:
    bool eventFilter(QObject* watched, QEvent* event) override;

  private:
    void finish(SnapCoveOverlayOutcome outcome);
    void closeWindows();
    void focusWindow(int index);
    void updateActiveWindowForCursor();
    void snapCoveUpdateHoverWindow();
    bool snapCoveHandleHistoryKey(QKeyEvent* event);
    bool snapCoveApplyHistorySelection(const QRect& physical);
    bool snapCoveApplyHistoryCurrent();
    void snapCoveLoadRegionRecords();
    bool snapCoveApplyRegionHistoryRecord(const QRect& physical);
    void snapCoveStartRegionHistoryLoad(const QRect& target, const QVector<int>& candidates,
                                        int position);
    void snapCoveCancelRegionHistoryLoad();
    void snapCoveClearRegionHistoryFrame();
    void snapCovePaintHistoryDesktop(const QImage& desktop, const QPoint& origin);
    void snapCoveLoadShotRecords();
    bool snapCoveApplyShotRecord(int index, const QImage& desktop, const QString& annotationJson,
                                 QString* error);
    void snapCoveRequestShotRecord(int index);
    void snapCoveStartShotRecordLoad(int index);
    void snapCoveCancelShotLoad();
    void snapCoveCacheHistoryDesktop(qint64 recordId, const QImage& desktop,
                                     const QString& annotationJson);
    void snapCoveRestoreLiveShot();
    void snapCoveSyncPreparedWindow();
    void snapCoveFlushPreparedWindow();
    void snapCoveToggleHoverScope();
    QRect snapCovePadWindowFrame(const QRect& frame) const;
    QRect snapCoveClipToCursorScreen(const QRect& frame, const QPoint& physical) const;
    void snapCoveRepaintOverlaysNow();
    bool snapCoveSelectWindowAt(const QPoint& cursorPhysical);
    int snapCoveDragThreshold(int index) const;
    int indexAtPhysical(const QPoint& physical) const;
    void snapCoveBindCancelShortcut();
    void snapCoveReleaseCancelShortcut();
    bool snapCoveMaskLayerVisible() const;
    void snapCoveApplyMaskLayer();
    void snapCoveRestoreMaskLayer();
    void snapCoveRestackMaskWindows();
    void snapCoveEnsurePointerGrab();
    void snapCoveReleasePointerGrab();
    bool snapCoveCursorOverCaptureChrome() const;
    struct MaskBlockedWindow
    {
        QPointer<QWidget> widget;
        quintptr frameHandle = 0;
    };
    QPoint snapCoveDipToPhysical(const QPoint& dip) const;
    QPoint snapCovePhysicalToDip(const QPoint& physical) const;
    QRect snapCoveDipRectToPhysical(const QRect& dip) const;
    QRect snapCovePhysicalRectToDip(const QRect& physical) const;

    SnapCovePlatformServiceInterface* snapCovePlatform_ = nullptr;
    SnapCoveCaptureServiceInterface* snapCoveCapture_ = nullptr;
    SnapCoveTranslationInterface* snapCoveTranslation_ = nullptr;
    QVector<SnapCoveCaptureFrame> snapCoveFrames_;
    QVector<SnapCoveScreenInfo> snapCoveScreens_;
    QVector<SnapCoveOverlayWindow*> snapCoveWindows_;
    SnapCoveSelectionController snapCoveController_;
    SnapCoveSelectionHistory snapCoveSelectionHistory_;
    QRect snapCoveHistoryCurrentSelection_;
    QVector<SnapCoveHistoryRecord> snapCoveRegionRecords_;
    bool snapCoveRegionRecordsLoaded_ = false;
    QImage snapCoveRegionHistoryDesktop_;
    QPoint snapCoveRegionHistoryOrigin_;
    QRect snapCoveRegionHistorySelection_;
    QString snapCoveRegionHistoryAnnotationJson_;
    qint64 snapCoveRegionHistoryRecordId_ = 0;
    bool snapCoveRegionHistoryFrameActive_ = false;
    quint64 snapCoveRegionLoadToken_ = 0;
    bool snapCoveRegionLoadInFlight_ = false;
    QRect snapCoveRegionLoadTarget_;
    QVector<SnapCoveHistoryRecord> snapCoveShotRecords_;
    QImage snapCoveShotDesktop_;
    QString snapCoveShotDesktopPath_;
    qint64 snapCoveShotDesktopRecordId_ = 0;
    QPoint snapCoveShotDesktopOrigin_;
    QRect snapCoveShotSelection_;
    QRect snapCoveShotSavedSelection_;
    QString snapCoveShotAnnotationJson_;
    qint64 snapCoveShotRecordId_ = 0;
    int snapCoveShotIndex_ = 0;
    bool snapCoveShotLoaded_ = false;
    quint64 snapCoveShotLoadToken_ = 0;
    bool snapCoveShotLoadInFlight_ = false;
    int snapCoveShotLoadingIndex_ = 0;
    int snapCoveShotPendingIndex_ = 0;
    struct SnapCoveHistoryDesktopCacheEntry
    {
        QImage desktop;
        QString annotationJson;
    };
    QHash<qint64, SnapCoveHistoryDesktopCacheEntry> snapCoveHistoryDesktopCache_;
    QVector<qint64> snapCoveHistoryDesktopCacheOrder_;
    SnapCoveOverlayOptions snapCoveOptions_;
    SnapCoveColorFormat snapCoveColorFormat_ = SnapCoveColorFormat::Rgb;
    Callback snapCoveCallback_;
    std::function<void()> snapCoveReselectionCallback_;
    QTimer snapCoveAutoConfirmTimer_;
    QTimer snapCoveHoverRefreshTimer_;
    QTimer snapCoveHoverDeferTimer_;
    QTimer snapCovePrepareWindowTimer_;
    mutable QPoint snapCoveLastCursorPhysical_;
    bool snapCoveOverlaysSuspended_ = false;
    qint64 snapCoveStartedMs_ = 0;
    SnapCoveWindowInfo snapCoveHoverWindow_;
    SnapCoveWindowInfo snapCoveHoverElementInfo_;
    SnapCoveWindowInfo snapCoveSelectedWindow_;
    QPoint snapCoveHoverPoint_;
    QPoint snapCoveHoverScopePoint_;
    qint64 snapCoveHoverCheckedMs_ = 0;
    qint64 snapCoveLastElementProbeMs_ = 0;
    quintptr snapCovePreparedWindowHandle_ = 0;
    quintptr snapCovePendingPrepareHandle_ = 0;
    bool snapCovePendingPrepareCursor_ = false;
    QPoint snapCovePressPoint_;
    int snapCoveActiveIndex_ = -1;
    int snapCoveLastActiveIndex_ = -1;
    QRect snapCoveLastInteractiveSelection_;
    QPoint snapCoveLastInteractiveCursor_;
    QRect snapCoveLastInteractiveHover_;
    bool snapCovePressPending_ = false;
    bool snapCovePressActive_ = false;
    qint64 snapCoveAutoEditShotRecordId_ = 0;
    bool snapCovePressHadSelection_ = false;
    bool snapCoveHoverScopeCollapsed_ = false;
    bool snapCoveHoverUiaChecked_ = false;
    bool snapCoveActive_ = false;
    bool snapCoveFinishing_ = false;
    bool snapCoveKeptVisible_ = false;
    bool snapCoveCancelShortcutBound_ = false;
    qint64 snapCoveLastChromeRestackMs_ = 0;

    QVector<MaskBlockedWindow> snapCoveInputBlockedWindows_;

    QPointer<SnapCoveOverlayWindow> snapCoveMouseGrabWindow_;
};

}
