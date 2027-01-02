// @Author      ：幸运锦鲤
// @Time        : 2026-11-12
// @version     : C++
// @Update time : 2026-12-23
// @Description : 贴图窗口

#pragma once

#include <snapcove/SnapCoveOcrSelection.h>
#include <snapcove/SnapCoveOcrTypes.h>

#include <QImage>
#include <QPixmap>
#include <QPoint>
#include <QPointer>
#include <QRect>
#include <QString>
#include <QStringList>
#include <QTransform>
#include <QWidget>

class QMovie;
class QPainter;
class QScreen;
class QShowEvent;
class QTimer;

namespace snapcove
{

class SnapCovePinWindow final : public QWidget
{
    Q_OBJECT

  public:
    explicit SnapCovePinWindow(QWidget* parent = nullptr);
    ~SnapCovePinWindow() override;

    bool snapCoveIsHosted() const;
    QRect snapCoveGlobalGeometry() const;
    void snapCoveSetGlobalGeometry(const QRect& geometry);
    void snapCoveMoveGlobal(const QPoint& topLeft);
    void snapCoveApplyGlobalGeometry();
    QPoint snapCoveMapToGlobalPoint(const QPoint& localPos) const;

    void snapCoveSetContent(const QImage& displayImage, const QImage& baseImage,
                            const QString& annotationJson);
    QImage snapCoveDisplayImage() const;
    QImage snapCoveBaseImage() const;
    QString snapCoveAnnotationJson() const;

    void snapCoveSetKind(const QString& kind);
    QString snapCoveKind() const;
    void snapCoveSetTitle(const QString& title);
    QString snapCoveTitle() const;
    void snapCoveSetSourceText(const QString& text);
    QString snapCoveSourceText() const;
    void snapCoveSetFilePath(const QString& path);
    QString snapCoveFilePath() const;

    void snapCoveSetGrayscale(bool on);
    bool snapCoveGrayscale() const;
    void snapCoveSetInvert(bool on);
    bool snapCoveInvert() const;
    void snapCoveSetBrightness(int value);
    int snapCoveBrightness() const;

    QImage snapCoveExportImage() const;

    void snapCoveSetOcrResult(const SnapCoveOcrResult& result);
    const SnapCoveOcrResult& snapCoveOcrResult() const;
    QString snapCoveOcrFullText() const;
    QString snapCoveOcrResultJson() const;
    bool snapCoveSetOcrResultJson(const QString& json);
    void snapCoveSetOcrBusy(bool busy);
    bool snapCoveOcrBusy() const;
    void snapCoveSetOcrBoxesVisible(bool visible);
    bool snapCoveOcrBoxesVisible() const;
    bool snapCoveOcrSelectable() const;
    QString snapCoveOcrTextForWidgetRect(const QRectF& rect) const;
    QString snapCoveOcrSelectedText() const;

    bool snapCovePlayAnimation(const QString& path, QString* error = nullptr);
    void snapCoveStopAnimation();
    bool snapCoveHasAnimation() const;

    void snapCoveStartFadeIn(int durationMs = 150);

    int snapCoveRotation() const;
    bool snapCoveFlipHorizontal() const;
    bool snapCoveFlipVertical() const;
    qreal snapCoveOpacity() const;
    bool snapCoveLocked() const;
    bool snapCoveMouseThrough() const;
    bool snapCoveAlwaysOnTop() const;
    bool snapCoveKeepRatio() const;
    bool snapCoveUserVisible() const;
    bool snapCoveGroupFilterVisible() const;

    void snapCoveSetRotation(int degrees);
    void snapCoveSetFlipHorizontal(bool flip);
    void snapCoveSetFlipVertical(bool flip);
    void snapCoveSetOpacityValue(qreal opacity);
    void snapCoveSetLocked(bool locked);
    void snapCoveSetMouseThrough(bool through);
    void snapCoveSetAlwaysOnTop(bool onTop);
    void snapCoveSetKeepRatio(bool keep);
    void snapCoveSetUserVisible(bool visible);
    void snapCoveSetGroupFilterVisible(bool visible);

    void snapCoveSetEditing(bool editing);
    bool snapCoveEditing() const;
    bool snapCoveInteracting() const;
    bool snapCoveIdleFor(int ms) const;
    QRect snapCoveContentViewport() const;

    void snapCoveRotateBy90();
    void snapCoveToggleFlipHorizontal();
    void snapCoveToggleFlipVertical();
    void snapCoveNotifyStateChanged();

    void snapCoveEnsureOnScreen();

    static int snapCoveFrameMargin();

    static void snapCoveSetCompositingAvailable(bool available);
    static bool snapCoveCompositingAvailable();

  signals:
    void snapCoveCloseRequested();
    void snapCoveDestroyRequested();
    void snapCoveCopyRequested();
    void snapCoveCopyTextRequested();
    void snapCoveSaveRequested();
    void snapCoveSaveAsRequested();
    void snapCoveQuickSaveRequested();
    void snapCovePrintRequested();
    void snapCoveAnnotateRequested();
    void snapCoveOpenFileRequested();
    void snapCoveHideOthersRequested();
    void snapCoveNextPinRequested();
    void snapCoveMenuRequested(const QPoint& globalPos);
    void snapCoveStateChanged();
    void snapCoveOcrTextSelected(const QString& text);
    void snapCoveDropRequested(const QImage& image, const QStringList& files, const QString& text,
                               const QPoint& globalPos, bool hasImage);

  protected:
    void paintEvent(QPaintEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;
    void mouseDoubleClickEvent(QMouseEvent* event) override;
    void wheelEvent(QWheelEvent* event) override;
    void contextMenuEvent(QContextMenuEvent* event) override;
    void moveEvent(QMoveEvent* event) override;
    void closeEvent(QCloseEvent* event) override;
    void resizeEvent(QResizeEvent* event) override;
    void showEvent(QShowEvent* event) override;
    void keyPressEvent(QKeyEvent* event) override;
    void dragEnterEvent(QDragEnterEvent* event) override;
    void dragMoveEvent(QDragMoveEvent* event) override;
    void dropEvent(QDropEvent* event) override;

  private:
    QRect snapCoveContentRect() const;
    void snapCoveUpdatePixmap();
    void snapCoveUpdateScaledPixmap();
    void snapCoveNoteInteraction();
    QImage snapCoveRenderContent(const QImage& source, QTransform* transform = nullptr) const;
    void snapCoveUpdateVisibility();
    void snapCoveBindScreenSignals();
    void snapCoveHandleScreenChanged(QScreen* screen);
    void snapCoveSyncScreenGeometry(QScreen* screen);
    void snapCoveRememberPhysicalContentSize();
    void snapCoveTrackShake(const QPoint& global);
    void snapCoveResetShake();
    Qt::Edges snapCoveEdgesAt(const QPoint& position) const;
    void snapCoveUpdateCursor(const QPoint& position);
    void snapCoveApplyWindowFlags();
    void snapCoveApplyShapeMask();
    QPointF snapCoveOcrToWidget(const QPointF& point) const;
    QPointF snapCoveWidgetToOcr(const QPointF& point) const;
    QRectF snapCoveOcrBoxToWidget(const QRectF& box) const;
    QRectF snapCoveWidgetRectToOcr(const QRectF& rect) const;
    void snapCoveUpdateOcrSelection(const QPointF& widgetPoint, bool dragging);
    void snapCoveFinishOcrSelection();
    void snapCoveClearOcrSelection();
    void snapCovePaintOcrOverlay(QPainter& painter) const;
    QVector<QRectF> snapCoveOcrSelectionRects() const;
    static QImage snapCoveApplyAdjustments(QImage image, bool grayscale, bool invert,
                                           int brightness);

    QMovie* snapCoveMovie_ = nullptr;

    QImage snapCoveDisplayImage_;
    QImage snapCoveBaseImage_;
    QPixmap snapCovePixmap_;
    QImage snapCoveRenderedImage_;
    QPixmap snapCoveScaledPixmap_;
    QSize snapCoveScaledPixmapSize_;
    qreal snapCoveScaledPixmapDpr_ = 1.0;
    QSize snapCoveContentPhysicalSize_;
    QPointer<QScreen> snapCoveScreen_;
    QPointer<QScreen> snapCoveDpiScreen_;
    bool snapCoveScreenSyncPending_ = false;
    QImage snapCoveRenderCache_;
    int snapCoveRenderCacheFrame_ = -1;
    qint64 snapCoveRenderCacheSourceKey_ = 0;
    bool snapCoveRenderCacheGrayscale_ = false;
    bool snapCoveRenderCacheInvert_ = false;
    int snapCoveRenderCacheBrightness_ = 0;
    int snapCoveRenderCacheRotation_ = 0;
    bool snapCoveRenderCacheFlipH_ = false;
    bool snapCoveRenderCacheFlipV_ = false;
    QString snapCoveAnnotationJson_;
    SnapCoveOcrResult snapCoveOcrResult_;
    QVector<SnapCoveOcrCharRef> snapCoveOcrSelection_;
    QTransform snapCoveOcrRenderTransform_;
    QSize snapCoveOcrRenderSize_;
    bool snapCoveOcrBusy_ = false;
    bool snapCoveOcrBoxesVisible_ = false;
    bool snapCoveOcrSelecting_ = false;
    bool snapCoveOcrSelectionDragged_ = false;
    QPointF snapCoveOcrSelectionStart_;
    QPointF snapCoveOcrSelectionCurrent_;
    QTimer* snapCoveOcrClickTimer_ = nullptr;
    QString snapCoveOcrPendingClickText_;
    QString snapCoveKind_ = QStringLiteral("image");
    QString snapCoveTitle_;
    QString snapCoveSourceText_;
    QString snapCoveFilePath_;
    bool snapCoveGrayscale_ = false;
    bool snapCoveInvert_ = false;
    int snapCoveBrightness_ = 0;

    int snapCoveRotation_ = 0;
    bool snapCoveFlipHorizontal_ = false;
    bool snapCoveFlipVertical_ = false;
    bool snapCoveLocked_ = false;
    bool snapCoveMouseThrough_ = false;
    bool snapCoveAlwaysOnTop_ = true;
    bool snapCoveKeepRatio_ = true;
    bool snapCoveUserVisible_ = true;
    bool snapCoveGroupFilterVisible_ = true;

    bool snapCoveMoving_ = false;
    bool snapCoveResizing_ = false;
    bool snapCoveSystemDragActive_ = false;
    QPoint snapCoveSystemDragOrigin_;
    bool snapCoveEditing_ = false;
    Qt::Edges snapCoveResizeEdges_;
    QPoint snapCovePressGlobal_;
    QRect snapCoveGlobalRect_;
    QPoint snapCoveMoveOffset_;
    QRect snapCoveStartGeometry_;
    QSize snapCoveStartContentSize_;
    qreal snapCoveAspect_ = 1.0;

    QPoint snapCoveShakeLastGlobal_;
    qint64 snapCoveShakeLastMs_ = 0;
    qint64 snapCoveLastInteractionMs_ = 0;
    qint64 snapCoveShakeWindowStartMs_ = 0;
    int snapCoveShakeLastDx_ = 0;
    int snapCoveShakeReversals_ = 0;
    bool snapCoveShakeTriggered_ = false;

    static bool snapCoveCompositingAvailable_;
};

}
