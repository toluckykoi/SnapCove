// @Author      ：幸运锦鲤
// @Time        : 2026-11-12
// @version     : C++
// @Update time : 2026-12-23
// @Description : 截图覆盖层窗口

#pragma once

#include <snapcove/SnapCoveCaptureTypes.h>

#include <QColor>
#include <QFont>
#include <QFontMetricsF>
#include <QPixmap>
#include <QPoint>
#include <QRectF>
#include <QString>
#include <QWidget>

#include <optional>

namespace snapcove
{

class SnapCoveOverlayManager;

class SnapCoveOverlayWindow final : public QWidget
{
    Q_OBJECT

  public:
    SnapCoveOverlayWindow(SnapCoveOverlayManager* manager, int screenIndex,
                          SnapCoveCaptureFrame frame, QWidget* parent = nullptr);
    ~SnapCoveOverlayWindow() override;

    int screenIndex() const;
    void forceForeground();
    void setKeptVisible(bool kept);
    void setSuspended(bool suspended);
    void snapCoveInvalidateTextCache();
    void snapCovePrepareFirstFrame();
    QImage snapCoveRenderMaskedFirstFrame() const;

    void snapCoveSetHistoryFrame(const QImage& part, const QRect& coveredPhysical);
    void snapCoveClearHistoryFrame();
    bool snapCoveHasHistoryFrame() const;

    QRect snapCoveChromeBounds() const;

    QRect snapCovePredictChrome(const QPoint& cursorPhysical, const QRect& hoverPhysical) const;

  protected:
    bool event(QEvent* event) override;
    void paintEvent(QPaintEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;
    void mouseDoubleClickEvent(QMouseEvent* event) override;
    void keyPressEvent(QKeyEvent* event) override;

  private:
    void snapCoveAdoptModalTransientParent();
    bool snapCoveForwardPressToStylePopup(QMouseEvent* event);

    struct SnapCoveMagnifierGeometry
    {
        QRectF box;
        QRectF panel;
        int columns = 0;
        int rows = 0;
        qreal cellDip = 0.0;
    };
    std::optional<SnapCoveMagnifierGeometry>
    snapCoveMagnifierGeometry(const QPoint& cursorPhysical) const;
    QPointF snapCoveLocalDip(const QPoint& physical) const;
    QRectF snapCoveLocalDipRect(const QRect& physical) const;
    const QImage& snapCoveVisibleImage() const;
    QRect snapCoveVisibleImagePhysical() const;
    void snapCoveDrawSelection(QPainter& painter);
    void snapCoveDrawWindowHighlight(QPainter& painter);
    bool snapCoveUsesCustomCrosshair() const;
    bool snapCoveCursorOnSelection() const;
    void snapCoveSyncCursor();
    void snapCoveDrawCrosshair(QPainter& painter);
    void snapCoveDrawMagnifier(QPainter& painter, const QPoint& cursorPhysical);
    void snapCoveDrawMagnifierPanel(QPainter& painter, const QRectF& panel,
                                    const QPoint& cursorPhysical, const QColor& color);
    void snapCoveDrawInfoBar(QPainter& painter, const QPoint& cursorPhysical);
    void snapCoveDrawHint(QPainter& painter);
    void snapCoveDrawShortcutHint(QPainter& painter);
    QColor snapCovePixelColor(const QPoint& physical) const;

    SnapCoveOverlayManager* snapCoveManager_ = nullptr;
    int snapCoveScreenIndex_ = 0;
    SnapCoveCaptureFrame snapCoveFrame_;
    QPixmap snapCoveFramePixmap_;
    QPixmap snapCoveHistoryPixmap_;
    QImage snapCoveHistoryImage_;
    QRect snapCoveHistoryCoveredPhysical_;
    QPoint snapCoveCursorPhysical_;
    QRect snapCoveChromeBounds_;
    QRectF snapCoveShortcutPanelRect_;
    bool snapCovePaintedHasSelection_ = false;
    Qt::CursorShape snapCoveAppliedCursorShape_ = Qt::ArrowCursor;
    bool snapCoveCursorInside_ = false;
    bool snapCoveCustomCrosshairActive_ = false;
    bool snapCoveCancelOnRelease_ = false;
    bool snapCoveCancelKeptOnRelease_ = false;
    bool snapCoveSuspended_ = false;
    mutable QFont snapCoveTextFont_;
    mutable std::optional<QFontMetricsF> snapCoveTextMetrics_;
    mutable QString snapCoveCopyColorText_;
    mutable QString snapCoveSwitchFormatText_;
    mutable bool snapCoveTextCacheDirty_ = true;
    void snapCoveEnsureTextCache() const;
};

}
