// @Author      ：幸运锦鲤
// @Time        : 2026-11-12
// @version     : C++
// @Update time : 2026-12-23
// @Description : 贴图窗口实现

#include <snapcove/SnapCovePinWindow.h>

#include <snapcove/SnapCoveLinuxSession.h>
#include <snapcove/SnapCoveLog.h>
#include <snapcove/SnapCovePinHost.h>

#include <QCloseEvent>
#include <QContextMenuEvent>
#include <QCursor>
#include <QDateTime>
#include <QDragEnterEvent>
#include <QDragMoveEvent>
#include <QDropEvent>
#include <QEasingCurve>
#include <QFont>
#include <QFontMetrics>
#include <QGuiApplication>
#include <QHash>
#include <QKeyEvent>
#include <QKeySequence>
#include <QLineF>
#include <QMimeData>
#include <QMouseEvent>
#include <QMovie>
#include <QPainter>
#include <QPainterPath>
#include <QPolygonF>
#include <QPropertyAnimation>
#include <QResizeEvent>
#include <QScreen>
#include <QShowEvent>
#include <QTimer>
#include <QTransform>
#include <QUrl>
#include <QWheelEvent>
#include <QWindow>

#include <algorithm>
#include <cmath>

namespace snapcove
{

namespace
{

constexpr int snapCovePinShadowMargin = 8;
constexpr int snapCovePinMinimumContent = 48;
constexpr int snapCovePinResizeGrip = 6;

int snapCoveNormalizeRotation(int degrees)
{
    int normalized = degrees % 360;
    if (normalized < 0)
    {
        normalized += 360;
    }
    return normalized;
}

}

bool SnapCovePinWindow::snapCoveCompositingAvailable_ = true;

void SnapCovePinWindow::snapCoveSetCompositingAvailable(bool available)
{
    snapCoveCompositingAvailable_ = available;
}

bool SnapCovePinWindow::snapCoveCompositingAvailable()
{
    return snapCoveCompositingAvailable_;
}

bool SnapCovePinWindow::snapCoveIsHosted() const
{
    return qobject_cast<SnapCovePinHost*>(parentWidget()) != nullptr;
}

QRect SnapCovePinWindow::snapCoveGlobalGeometry() const
{
    if (snapCoveIsHosted() && snapCoveGlobalRect_.isValid())
    {
        return snapCoveGlobalRect_;
    }
    if (snapCoveIsHosted())
    {
        if (auto* host = qobject_cast<SnapCovePinHost*>(parentWidget()))
        {
            return QRect(host->snapCoveMapToGlobal(pos()), size());
        }
        return QRect(mapToGlobal(QPoint(0, 0)), size());
    }
    return geometry();
}

void SnapCovePinWindow::snapCoveSetGlobalGeometry(const QRect& geometry)
{
    snapCoveGlobalRect_ = geometry;
    snapCoveApplyGlobalGeometry();
}

void SnapCovePinWindow::snapCoveMoveGlobal(const QPoint& topLeft)
{
    snapCoveGlobalRect_.moveTopLeft(topLeft);
    snapCoveApplyGlobalGeometry();
}

QPoint SnapCovePinWindow::snapCoveMapToGlobalPoint(const QPoint& localPos) const
{
    if (auto* host = qobject_cast<SnapCovePinHost*>(parentWidget()))
    {
        return host->snapCoveMapToGlobal(pos() + localPos);
    }
    return mapToGlobal(localPos);
}

void SnapCovePinWindow::snapCoveApplyGlobalGeometry()
{
    if (auto* host = qobject_cast<SnapCovePinHost*>(parentWidget()))
    {
        setGeometry(QRect(host->snapCoveMapFromGlobal(snapCoveGlobalRect_.topLeft()),
                          snapCoveGlobalRect_.size()));
        return;
    }
    if (snapCoveGlobalRect_.isValid())
    {
        setGeometry(snapCoveGlobalRect_);
    }
}


SnapCovePinWindow::SnapCovePinWindow(QWidget* parent) : QWidget(parent)
{
    snapCoveLastInteractionMs_ = QDateTime::currentMSecsSinceEpoch();
    setObjectName(QStringLiteral("snapCovePinWindow"));
    setAttribute(Qt::WA_TranslucentBackground, snapCoveCompositingAvailable());
    setMouseTracking(true);
    setFocusPolicy(Qt::StrongFocus);
    setAcceptDrops(true);
    snapCoveOcrClickTimer_ = new QTimer(this);
    snapCoveOcrClickTimer_->setSingleShot(true);
    snapCoveOcrClickTimer_->setInterval(240);
    connect(snapCoveOcrClickTimer_, &QTimer::timeout, this,
            [this]
            {
                if (snapCoveOcrPendingClickText_.isEmpty())
                {
                    return;
                }
                const QString text = snapCoveOcrPendingClickText_;
                snapCoveOcrPendingClickText_.clear();
                emit snapCoveOcrTextSelected(text);
            });
    snapCoveApplyWindowFlags();
}

SnapCovePinWindow::~SnapCovePinWindow()
{
    if (snapCoveMovie_)
    {
        snapCoveMovie_->stop();
        snapCoveMovie_ = nullptr;
    }
}

int SnapCovePinWindow::snapCoveFrameMargin()
{
    return snapCovePinShadowMargin;
}

void SnapCovePinWindow::snapCoveApplyWindowFlags()
{
    if (snapCoveIsHosted())
    {
        const bool wasVisible = isVisible();
        const bool compositing = snapCoveCompositingAvailable();
        setAttribute(Qt::WA_TranslucentBackground, compositing);
        setAttribute(Qt::WA_NoSystemBackground, !compositing);
        setAttribute(Qt::WA_TransparentForMouseEvents, snapCoveMouseThrough_);
        snapCoveApplyShapeMask();
        if (wasVisible)
        {
            show();
            raise();
        }
        return;
    }
    Qt::WindowFlags flags = Qt::FramelessWindowHint | Qt::NoDropShadowWindowHint;
    if (snapCoveAlwaysOnTop_)
    {
        flags |= Qt::Tool | Qt::WindowStaysOnTopHint;
    }
    else
    {
        flags |= Qt::Window;
    }
    if (snapCoveMouseThrough_)
    {
        flags |= Qt::WindowTransparentForInput;
    }
#if defined(Q_OS_LINUX)
    if (QGuiApplication::platformName().startsWith(QStringLiteral("xcb")))
    {
        flags |= Qt::X11BypassWindowManagerHint;
    }
#endif
    const bool wasVisible = isVisible();
    setWindowFlags(flags);
    const bool compositing = snapCoveCompositingAvailable();
    if (compositing)
    {
        setAttribute(Qt::WA_TranslucentBackground, true);
    }
    else
    {
        setAttribute(Qt::WA_TranslucentBackground, false);

        setAttribute(Qt::WA_NoSystemBackground, true);
    }
    setAttribute(Qt::WA_TransparentForMouseEvents, snapCoveMouseThrough_);

    snapCoveApplyShapeMask();

    if (wasVisible)
    {
        show();
        raise();
    }
}

void SnapCovePinWindow::snapCoveApplyShapeMask()
{
    if (snapCoveCompositingAvailable())
    {
        if (!mask().isEmpty())
        {
            clearMask();
        }
        return;
    }
    const QRect content = snapCoveContentRect();
    if (!content.isValid())
    {
        clearMask();
        return;
    }

    setMask(QRegion(content));
}

void SnapCovePinWindow::resizeEvent(QResizeEvent* event)
{
    QWidget::resizeEvent(event);
    snapCoveApplyShapeMask();
}

void SnapCovePinWindow::snapCoveSetContent(const QImage& displayImage, const QImage& baseImage,
                                           const QString& annotationJson)
{
    if (snapCoveOcrResult_.sourceSize.isValid() &&
        displayImage.size() != snapCoveOcrResult_.sourceSize)
    {
        snapCoveOcrResult_ = SnapCoveOcrResult{};
        snapCoveOcrSelection_.clear();
        snapCoveOcrSelecting_ = false;
    }
    snapCoveDisplayImage_ = displayImage;
    snapCoveBaseImage_ = baseImage;
    snapCoveAnnotationJson_ = annotationJson;
    snapCoveClearOcrSelection();
    snapCoveUpdatePixmap();
    snapCoveContentPhysicalSize_ = snapCovePixmap_.size();
    update();
}

QImage SnapCovePinWindow::snapCoveDisplayImage() const
{
    return snapCoveDisplayImage_;
}

QImage SnapCovePinWindow::snapCoveBaseImage() const
{
    return snapCoveBaseImage_;
}

QString SnapCovePinWindow::snapCoveAnnotationJson() const
{
    return snapCoveAnnotationJson_;
}

void SnapCovePinWindow::snapCoveSetKind(const QString& kind)
{
    snapCoveKind_ = kind.isEmpty() ? QStringLiteral("image") : kind;
}

QString SnapCovePinWindow::snapCoveKind() const
{
    return snapCoveKind_;
}

void SnapCovePinWindow::snapCoveSetTitle(const QString& title)
{
    snapCoveTitle_ = title;
}

QString SnapCovePinWindow::snapCoveTitle() const
{
    return snapCoveTitle_;
}

void SnapCovePinWindow::snapCoveSetSourceText(const QString& text)
{
    snapCoveSourceText_ = text;
}

QString SnapCovePinWindow::snapCoveSourceText() const
{
    return snapCoveSourceText_;
}

void SnapCovePinWindow::snapCoveSetFilePath(const QString& path)
{
    snapCoveFilePath_ = path;
}

QString SnapCovePinWindow::snapCoveFilePath() const
{
    return snapCoveFilePath_;
}

void SnapCovePinWindow::snapCoveSetGrayscale(bool on)
{
    if (snapCoveGrayscale_ == on)
    {
        return;
    }
    snapCoveGrayscale_ = on;
    snapCoveUpdatePixmap();
    update();
    emit snapCoveStateChanged();
}

bool SnapCovePinWindow::snapCoveGrayscale() const
{
    return snapCoveGrayscale_;
}

void SnapCovePinWindow::snapCoveSetInvert(bool on)
{
    if (snapCoveInvert_ == on)
    {
        return;
    }
    snapCoveInvert_ = on;
    snapCoveUpdatePixmap();
    update();
    emit snapCoveStateChanged();
}

bool SnapCovePinWindow::snapCoveInvert() const
{
    return snapCoveInvert_;
}

void SnapCovePinWindow::snapCoveSetBrightness(int value)
{
    const int clamped = std::clamp(value, -100, 100);
    if (snapCoveBrightness_ == clamped)
    {
        return;
    }
    snapCoveBrightness_ = clamped;
    snapCoveUpdatePixmap();
    update();
    emit snapCoveStateChanged();
}

int SnapCovePinWindow::snapCoveBrightness() const
{
    return snapCoveBrightness_;
}

int SnapCovePinWindow::snapCoveRotation() const
{
    return snapCoveRotation_;
}

bool SnapCovePinWindow::snapCoveFlipHorizontal() const
{
    return snapCoveFlipHorizontal_;
}

bool SnapCovePinWindow::snapCoveFlipVertical() const
{
    return snapCoveFlipVertical_;
}

qreal SnapCovePinWindow::snapCoveOpacity() const
{
    return windowOpacity();
}

bool SnapCovePinWindow::snapCoveLocked() const
{
    return snapCoveLocked_;
}

bool SnapCovePinWindow::snapCoveMouseThrough() const
{
    return snapCoveMouseThrough_;
}

bool SnapCovePinWindow::snapCoveAlwaysOnTop() const
{
    return snapCoveAlwaysOnTop_;
}

bool SnapCovePinWindow::snapCoveKeepRatio() const
{
    return snapCoveKeepRatio_;
}

void SnapCovePinWindow::snapCoveSetKeepRatio(bool keep)
{
    if (snapCoveKeepRatio_ == keep)
    {
        return;
    }
    snapCoveKeepRatio_ = keep;
    emit snapCoveStateChanged();
}

bool SnapCovePinWindow::snapCoveUserVisible() const
{
    return snapCoveUserVisible_;
}

bool SnapCovePinWindow::snapCoveGroupFilterVisible() const
{
    return snapCoveGroupFilterVisible_;
}

void SnapCovePinWindow::snapCoveSetRotation(int degrees)
{
    snapCoveRotation_ = snapCoveNormalizeRotation(degrees);
    snapCoveClearOcrSelection();
    snapCoveUpdatePixmap();
    update();
}

void SnapCovePinWindow::snapCoveSetFlipHorizontal(bool flip)
{
    if (snapCoveFlipHorizontal_ == flip)
    {
        return;
    }
    snapCoveFlipHorizontal_ = flip;
    snapCoveClearOcrSelection();
    snapCoveUpdatePixmap();
    update();
}

void SnapCovePinWindow::snapCoveSetFlipVertical(bool flip)
{
    if (snapCoveFlipVertical_ == flip)
    {
        return;
    }
    snapCoveFlipVertical_ = flip;
    snapCoveClearOcrSelection();
    snapCoveUpdatePixmap();
    update();
}

void SnapCovePinWindow::snapCoveSetOpacityValue(qreal opacity)
{
    const qreal clamped = std::clamp(opacity, 0.1, 1.0);
    setWindowOpacity(clamped);
}

void SnapCovePinWindow::snapCoveSetLocked(bool locked)
{
    snapCoveLocked_ = locked;
    if (locked)
    {
        snapCoveMoving_ = false;
        snapCoveResizing_ = false;
        unsetCursor();
    }
    emit snapCoveStateChanged();
}

void SnapCovePinWindow::snapCoveSetMouseThrough(bool through)
{
    if (snapCoveMouseThrough_ == through)
    {
        return;
    }
    const bool wasVisible = isVisible();
    snapCoveMouseThrough_ = through;
    snapCoveApplyWindowFlags();
    if (wasVisible && snapCoveUserVisible_ && snapCoveGroupFilterVisible_)
    {
        show();
        raise();
    }
    emit snapCoveStateChanged();
}

void SnapCovePinWindow::snapCoveSetAlwaysOnTop(bool onTop)
{
    if (snapCoveAlwaysOnTop_ == onTop)
    {
        return;
    }
    const bool wasVisible = isVisible();
    snapCoveAlwaysOnTop_ = onTop;
    snapCoveApplyWindowFlags();
    if (wasVisible && snapCoveUserVisible_ && snapCoveGroupFilterVisible_)
    {
        show();
        raise();
    }
    emit snapCoveStateChanged();
}

void SnapCovePinWindow::snapCoveSetUserVisible(bool visible)
{
    if (snapCoveUserVisible_ == visible)
    {
        return;
    }
    snapCoveUserVisible_ = visible;
    snapCoveUpdateVisibility();
    emit snapCoveStateChanged();
}

void SnapCovePinWindow::snapCoveSetGroupFilterVisible(bool visible)
{
    if (snapCoveGroupFilterVisible_ == visible)
    {
        return;
    }
    snapCoveGroupFilterVisible_ = visible;
    snapCoveUpdateVisibility();
}

void SnapCovePinWindow::snapCoveUpdateVisibility()
{
    const bool visible = snapCoveUserVisible_ && snapCoveGroupFilterVisible_;
    if (visible)
    {
        show();
        raise();
    }
    else
    {
        hide();
    }
}

void SnapCovePinWindow::snapCoveRotateBy90()
{
    snapCoveClearOcrSelection();
    const QRect geometry = snapCoveGlobalGeometry();
    const QSize oldSize = snapCoveContentRect().size();
    snapCoveRotation_ = snapCoveNormalizeRotation(snapCoveRotation_ + 90);
    snapCoveUpdatePixmap();

    const QSize newSize(oldSize.height(), oldSize.width());
    const int outerWidth = newSize.width() + 2 * snapCovePinShadowMargin;
    const int outerHeight = newSize.height() + 2 * snapCovePinShadowMargin;
    const QPoint center = geometry.center();
    snapCoveSetGlobalGeometry(
        QRect(center.x() - outerWidth / 2, center.y() - outerHeight / 2, outerWidth, outerHeight));
    snapCoveRememberPhysicalContentSize();
    emit snapCoveStateChanged();
}

void SnapCovePinWindow::snapCoveToggleFlipHorizontal()
{
    snapCoveFlipHorizontal_ = !snapCoveFlipHorizontal_;
    snapCoveClearOcrSelection();
    snapCoveUpdatePixmap();
    update();
    emit snapCoveStateChanged();
}

void SnapCovePinWindow::snapCoveToggleFlipVertical()
{
    snapCoveFlipVertical_ = !snapCoveFlipVertical_;
    snapCoveClearOcrSelection();
    snapCoveUpdatePixmap();
    update();
    emit snapCoveStateChanged();
}

void SnapCovePinWindow::snapCoveNotifyStateChanged()
{
    emit snapCoveStateChanged();
}

QImage SnapCovePinWindow::snapCoveApplyAdjustments(QImage image, bool grayscale, bool invert,
                                                   int brightness)
{
    if (image.isNull() || (!grayscale && !invert && brightness == 0))
    {
        return image;
    }
    if (image.format() != QImage::Format_ARGB32 && image.format() != QImage::Format_RGB32)
    {
        image = image.convertToFormat(QImage::Format_ARGB32);
    }
    const int offset = qRound(brightness * 2.55);
    for (int y = 0; y < image.height(); ++y)
    {
        auto* line = reinterpret_cast<QRgb*>(image.scanLine(y));
        for (int x = 0; x < image.width(); ++x)
        {
            const QRgb pixel = line[x];
            int r = qRed(pixel);
            int g = qGreen(pixel);
            int b = qBlue(pixel);
            if (grayscale)
            {
                const int gray = qGray(r, g, b);
                r = gray;
                g = gray;
                b = gray;
            }
            if (invert)
            {
                r = 255 - r;
                g = 255 - g;
                b = 255 - b;
            }
            if (offset != 0)
            {
                r = std::clamp(r + offset, 0, 255);
                g = std::clamp(g + offset, 0, 255);
                b = std::clamp(b + offset, 0, 255);
            }
            line[x] = qRgba(r, g, b, qAlpha(pixel));
        }
    }
    return image;
}

QImage SnapCovePinWindow::snapCoveRenderContent(const QImage& source, QTransform* transform) const
{
    QImage image =
        snapCoveApplyAdjustments(source, snapCoveGrayscale_, snapCoveInvert_, snapCoveBrightness_);
    QTransform renderTransform;
    if (snapCoveFlipHorizontal_ || snapCoveFlipVertical_)
    {
        renderTransform.scale(snapCoveFlipHorizontal_ ? -1.0 : 1.0,
                              snapCoveFlipVertical_ ? -1.0 : 1.0);
    }
    if (snapCoveRotation_ != 0)
    {
        renderTransform.rotate(snapCoveRotation_);
    }
    if (!renderTransform.isIdentity())
    {
        if (transform)
        {
            *transform = QImage::trueMatrix(renderTransform, image.width(), image.height());
        }
        image = image.transformed(renderTransform, Qt::SmoothTransformation);
    }
    else if (transform)
    {
        *transform = QTransform();
    }
    return image;
}

void SnapCovePinWindow::snapCoveUpdatePixmap()
{
    QImage source;
    int frame = -1;
    if (snapCoveMovie_ && snapCoveMovie_->isValid())
    {
        source = snapCoveMovie_->currentImage();
        frame = snapCoveMovie_->currentFrameNumber();
    }
    if (source.isNull())
    {
        source = snapCoveDisplayImage_;
        frame = -1;
    }
    if (source.isNull())
    {
        snapCovePixmap_ = QPixmap();
        snapCoveRenderedImage_ = QImage();
        snapCoveScaledPixmap_ = QPixmap();
        snapCoveScaledPixmapSize_ = QSize();
        snapCoveScaledPixmapDpr_ = 1.0;
        snapCoveRenderCache_ = QImage();
        snapCoveRenderCacheFrame_ = -1;
        snapCoveRenderCacheSourceKey_ = 0;
        return;
    }
    const qint64 sourceKey = frame >= 0 ? 0 : source.cacheKey();
    const bool sameSource =
        frame >= 0 ? snapCoveRenderCacheFrame_ == frame
                   : (snapCoveRenderCacheFrame_ < 0 && snapCoveRenderCacheSourceKey_ == sourceKey);
    if (!snapCoveRenderCache_.isNull() && sameSource &&
        snapCoveRenderCacheGrayscale_ == snapCoveGrayscale_ &&
        snapCoveRenderCacheInvert_ == snapCoveInvert_ &&
        snapCoveRenderCacheBrightness_ == snapCoveBrightness_ &&
        snapCoveRenderCacheRotation_ == snapCoveRotation_ &&
        snapCoveRenderCacheFlipH_ == snapCoveFlipHorizontal_ &&
        snapCoveRenderCacheFlipV_ == snapCoveFlipVertical_)
    {
        snapCoveRenderedImage_ = snapCoveRenderCache_;
        snapCovePixmap_ = QPixmap::fromImage(snapCoveRenderCache_);
        return;
    }
    const QImage rendered = snapCoveRenderContent(source, &snapCoveOcrRenderTransform_);
    snapCoveOcrRenderSize_ = rendered.size();
    snapCoveRenderedImage_ = rendered;
    snapCoveRenderCache_ = rendered;
    snapCoveRenderCacheFrame_ = frame;
    snapCoveRenderCacheSourceKey_ = sourceKey;
    snapCoveRenderCacheGrayscale_ = snapCoveGrayscale_;
    snapCoveRenderCacheInvert_ = snapCoveInvert_;
    snapCoveRenderCacheBrightness_ = snapCoveBrightness_;
    snapCoveRenderCacheRotation_ = snapCoveRotation_;
    snapCoveRenderCacheFlipH_ = snapCoveFlipHorizontal_;
    snapCoveRenderCacheFlipV_ = snapCoveFlipVertical_;
    snapCovePixmap_ = QPixmap::fromImage(rendered);
    snapCoveScaledPixmap_ = QPixmap();
    snapCoveScaledPixmapSize_ = QSize();
}

void SnapCovePinWindow::snapCoveUpdateScaledPixmap()
{
    const QRect content = snapCoveContentRect();
    if (snapCovePixmap_.isNull() || snapCoveRenderedImage_.isNull() || !content.isValid())
    {
        snapCoveScaledPixmap_ = QPixmap();
        snapCoveScaledPixmapSize_ = QSize();
        snapCoveScaledPixmapDpr_ = 1.0;
        return;
    }

    const qreal dpr = devicePixelRatioF() > 0.0 ? devicePixelRatioF() : 1.0;
    const QSize targetLogical = content.size();
    if (!snapCoveScaledPixmap_.isNull() && snapCoveScaledPixmapSize_ == targetLogical &&
        qFuzzyCompare(snapCoveScaledPixmapDpr_, dpr))
    {
        return;
    }

    snapCoveScaledPixmapSize_ = targetLogical;
    snapCoveScaledPixmapDpr_ = dpr;
    const QSize targetPhysical(qMax(1, qRound(targetLogical.width() * dpr)),
                               qMax(1, qRound(targetLogical.height() * dpr)));
    if (snapCovePixmap_.size() == targetPhysical &&
        qFuzzyCompare(snapCovePixmap_.devicePixelRatio(), dpr))
    {
        snapCoveScaledPixmap_ = snapCovePixmap_;
        return;
    }

    const QImage scaled = snapCoveRenderedImage_.size() == targetPhysical
                              ? snapCoveRenderedImage_
                              : snapCoveRenderedImage_.scaled(targetPhysical, Qt::IgnoreAspectRatio,
                                                              Qt::SmoothTransformation);
    snapCoveScaledPixmap_ = QPixmap::fromImage(scaled);
    snapCoveScaledPixmap_.setDevicePixelRatio(dpr);
}

QImage SnapCovePinWindow::snapCoveExportImage() const
{
    QImage source;
    if (snapCoveMovie_ && snapCoveMovie_->isValid())
    {
        source = snapCoveMovie_->currentImage();
    }
    if (source.isNull())
    {
        source = snapCoveDisplayImage_;
    }
    if (source.isNull())
    {
        return source;
    }
    return snapCoveRenderContent(source);
}

void SnapCovePinWindow::snapCoveSetOcrResult(const SnapCoveOcrResult& result)
{
    const bool needsRepaint =
        snapCoveOcrBoxesVisible_ || snapCoveOcrSelecting_ || !snapCoveOcrSelection_.isEmpty();
    snapCoveOcrResult_ = result;
    snapCoveOcrSelection_.clear();
    snapCoveOcrSelecting_ = false;
    if (needsRepaint)
    {
        update();
    }
    if (underMouse())
    {
        const QPoint pinOrigin = snapCoveMapToGlobalPoint(QPoint(0, 0));
        snapCoveUpdateCursor(QCursor::pos() - pinOrigin);
    }
}

const SnapCoveOcrResult& SnapCovePinWindow::snapCoveOcrResult() const
{
    return snapCoveOcrResult_;
}

QString SnapCovePinWindow::snapCoveOcrFullText() const
{
    return snapCoveOcrResult_.fullText();
}

QString SnapCovePinWindow::snapCoveOcrResultJson() const
{
    return snapCoveOcrResult_.isEmpty() ? QString() : snapCoveOcrResult_.toJsonString();
}

bool SnapCovePinWindow::snapCoveSetOcrResultJson(const QString& json)
{
    if (json.trimmed().isEmpty())
    {
        snapCoveSetOcrResult({});
        return true;
    }
    bool ok = false;
    const SnapCoveOcrResult result = SnapCoveOcrResult::fromJsonString(json, &ok);
    if (!ok)
    {
        return false;
    }
    snapCoveSetOcrResult(result);
    return true;
}

void SnapCovePinWindow::snapCoveSetOcrBusy(bool busy)
{
    snapCoveOcrBusy_ = busy;
}

bool SnapCovePinWindow::snapCoveOcrBusy() const
{
    return snapCoveOcrBusy_;
}

void SnapCovePinWindow::snapCoveSetOcrBoxesVisible(bool visible)
{
    if (snapCoveOcrBoxesVisible_ == visible)
    {
        return;
    }
    snapCoveOcrBoxesVisible_ = visible;
    update();
}

bool SnapCovePinWindow::snapCoveOcrBoxesVisible() const
{
    return snapCoveOcrBoxesVisible_;
}

bool SnapCovePinWindow::snapCoveOcrSelectable() const
{
    return !snapCoveOcrResult_.lines.isEmpty() && !snapCovePixmap_.isNull() &&
           !snapCoveHasAnimation();
}

QString SnapCovePinWindow::snapCoveOcrTextForWidgetRect(const QRectF& rect) const
{
    if (!snapCoveOcrSelectable() || rect.isEmpty())
    {
        return {};
    }
    const QRectF ocrRect = snapCoveWidgetRectToOcr(rect);
    const QVector<SnapCoveOcrCharRef> selected =
        snapCoveOcrCharsInRect(snapCoveOcrResult_, ocrRect);
    return snapCoveOcrTextForChars(snapCoveOcrResult_, selected);
}

QString SnapCovePinWindow::snapCoveOcrSelectedText() const
{
    return snapCoveOcrTextForChars(snapCoveOcrResult_, snapCoveOcrSelection_);
}

QPointF SnapCovePinWindow::snapCoveOcrToWidget(const QPointF& point) const
{
    const QRect content = snapCoveContentRect();
    if (snapCovePixmap_.isNull() || !content.isValid() || snapCoveOcrRenderSize_.isEmpty())
    {
        return {};
    }
    const QPointF rendered = snapCoveOcrRenderTransform_.map(point);
    const qreal scaleX = qreal(content.width()) / snapCoveOcrRenderSize_.width();
    const qreal scaleY = qreal(content.height()) / snapCoveOcrRenderSize_.height();
    return QPointF(content.left() + rendered.x() * scaleX, content.top() + rendered.y() * scaleY);
}

QPointF SnapCovePinWindow::snapCoveWidgetToOcr(const QPointF& point) const
{
    const QRect content = snapCoveContentRect();
    if (snapCovePixmap_.isNull() || !content.isValid() || snapCoveOcrRenderSize_.isEmpty())
    {
        return {};
    }
    const qreal scaleX = qreal(content.width()) / snapCoveOcrRenderSize_.width();
    const qreal scaleY = qreal(content.height()) / snapCoveOcrRenderSize_.height();
    const QPointF rendered((point.x() - content.left()) / scaleX,
                           (point.y() - content.top()) / scaleY);
    bool invertible = false;
    const QTransform inverse = snapCoveOcrRenderTransform_.inverted(&invertible);
    return invertible ? inverse.map(rendered) : QPointF();
}

QRectF SnapCovePinWindow::snapCoveOcrBoxToWidget(const QRectF& box) const
{
    if (box.isEmpty())
    {
        return {};
    }
    QPolygonF polygon;
    polygon << snapCoveOcrToWidget(box.topLeft()) << snapCoveOcrToWidget(box.topRight())
            << snapCoveOcrToWidget(box.bottomRight()) << snapCoveOcrToWidget(box.bottomLeft());
    return polygon.boundingRect();
}

QRectF SnapCovePinWindow::snapCoveWidgetRectToOcr(const QRectF& rect) const
{
    if (rect.isEmpty())
    {
        return {};
    }
    QPolygonF polygon;
    polygon << snapCoveWidgetToOcr(rect.topLeft()) << snapCoveWidgetToOcr(rect.topRight())
            << snapCoveWidgetToOcr(rect.bottomRight()) << snapCoveWidgetToOcr(rect.bottomLeft());
    return polygon.boundingRect();
}

void SnapCovePinWindow::snapCoveUpdateOcrSelection(const QPointF& widgetPoint, bool dragging)
{
    snapCoveOcrSelectionDragged_ = dragging;
    if (!dragging)
    {
        snapCoveOcrSelection_.clear();
        update();
        return;
    }
    snapCoveOcrSelectionCurrent_ = widgetPoint;
    snapCoveOcrSelection_ = snapCoveOcrCharsInRange(
        snapCoveOcrResult_, snapCoveWidgetToOcr(snapCoveOcrSelectionStart_),
        snapCoveWidgetToOcr(snapCoveOcrSelectionCurrent_));
    update();
}

void SnapCovePinWindow::snapCoveFinishOcrSelection()
{
    if (!snapCoveOcrSelecting_)
    {
        return;
    }
    snapCoveOcrSelecting_ = false;
    if (!snapCoveOcrSelectionDragged_)
    {
        snapCoveOcrSelection_ =
            snapCoveOcrWordAt(snapCoveOcrResult_, snapCoveWidgetToOcr(snapCoveOcrSelectionStart_));
    }
    const QString text = snapCoveOcrTextForChars(snapCoveOcrResult_, snapCoveOcrSelection_);
    if (!text.isEmpty())
    {
        if (snapCoveOcrSelectionDragged_)
        {
            emit snapCoveOcrTextSelected(text);
        }
        else
        {
            snapCoveOcrPendingClickText_ = text;
            snapCoveOcrClickTimer_->start();
        }
    }
    else
    {
        snapCoveOcrSelection_.clear();
    }
    snapCoveOcrSelectionDragged_ = false;
    update();
}

void SnapCovePinWindow::snapCoveClearOcrSelection()
{
    if (snapCoveOcrSelection_.isEmpty() && !snapCoveOcrSelecting_ &&
        snapCoveOcrPendingClickText_.isEmpty())
    {
        return;
    }
    snapCoveOcrSelection_.clear();
    snapCoveOcrSelecting_ = false;
    snapCoveOcrSelectionDragged_ = false;
    snapCoveOcrClickTimer_->stop();
    snapCoveOcrPendingClickText_.clear();
    update();
}

QVector<QRectF> SnapCovePinWindow::snapCoveOcrSelectionRects() const
{
    QHash<int, QRectF> perLine;
    QVector<int> lineOrder;
    for (const SnapCoveOcrCharRef& ref : snapCoveOcrSelection_)
    {
        const QRectF rect = snapCoveOcrBoxToWidget(ref.box);
        if (rect.isEmpty())
        {
            continue;
        }
        auto it = perLine.find(ref.line);
        if (it == perLine.end())
        {
            perLine.insert(ref.line, rect);
            lineOrder.append(ref.line);
        }
        else
        {
            it.value() = it.value().united(rect);
        }
    }
    QVector<QRectF> rects;
    rects.reserve(lineOrder.size());
    for (int line : lineOrder)
    {
        rects.append(perLine.value(line));
    }
    return rects;
}

void SnapCovePinWindow::snapCovePaintOcrOverlay(QPainter& painter) const
{
    if (!snapCoveOcrSelectable() && snapCoveOcrSelection_.isEmpty() && !snapCoveOcrBoxesVisible_)
    {
        return;
    }
    const QRect content = snapCoveContentRect();
    if (!content.isValid())
    {
        return;
    }

    painter.save();
    if (snapCoveCompositingAvailable())
    {
        QPainterPath clip;
        clip.addRoundedRect(QRectF(content), 3.0, 3.0);
        painter.setClipPath(clip);
    }
    painter.setRenderHint(QPainter::Antialiasing, true);

    if (snapCoveOcrBoxesVisible_)
    {
        painter.setBrush(Qt::NoBrush);
        painter.setPen(QPen(QColor(59, 130, 246, 95), 1.0));
        for (const SnapCoveOcrLine& line : snapCoveOcrResult_.lines)
        {
            const QRectF rect = snapCoveOcrBoxToWidget(line.box);
            if (rect.isValid())
            {
                painter.drawRoundedRect(rect.adjusted(0.5, 0.5, -0.5, -0.5), 2.0, 2.0);
            }
        }
    }

    const QVector<QRectF> rects = snapCoveOcrSelectionRects();
    if (!rects.isEmpty())
    {
        painter.setBrush(QColor(59, 130, 246, 78));
        painter.setPen(QPen(QColor(59, 130, 246, 185), 1.0));
        for (const QRectF& rect : rects)
        {
            painter.drawRoundedRect(rect.adjusted(0.5, 0.5, -0.5, -0.5), 2.0, 2.0);
        }
    }
    painter.restore();
}

bool SnapCovePinWindow::snapCovePlayAnimation(const QString& path, QString* error)
{
    if (path.isEmpty())
    {
        if (error)
        {
            *error = QStringLiteral("动图路径为空");
        }
        return false;
    }
    snapCoveStopAnimation();
    snapCoveRenderCache_ = QImage();
    snapCoveRenderCacheFrame_ = -1;
    snapCoveRenderCacheSourceKey_ = 0;
    auto* movie = new QMovie(path, QByteArray(), this);
    if (!movie->isValid())
    {
        delete movie;
        if (error)
        {
            *error = QStringLiteral("无法读取动图: %1").arg(path);
        }
        return false;
    }
    snapCoveMovie_ = movie;
    connect(movie, &QMovie::frameChanged, this,
            [this]
            {
                snapCoveUpdatePixmap();
                update();
            });
    movie->start();
    snapCoveUpdatePixmap();
    update();
    return true;
}

void SnapCovePinWindow::snapCoveStopAnimation()
{
    if (!snapCoveMovie_)
    {
        return;
    }
    snapCoveMovie_->stop();
    delete snapCoveMovie_;
    snapCoveMovie_ = nullptr;
    snapCoveRenderCache_ = QImage();
    snapCoveRenderCacheFrame_ = -1;
    snapCoveRenderCacheSourceKey_ = 0;
    snapCoveUpdatePixmap();
    update();
}

bool SnapCovePinWindow::snapCoveHasAnimation() const
{
    return snapCoveMovie_ != nullptr && snapCoveMovie_->isValid();
}

void SnapCovePinWindow::snapCoveStartFadeIn(int durationMs)
{
    if (durationMs <= 0)
    {
        return;
    }
    const qreal target = windowOpacity();
    setWindowOpacity(0.0);
    auto* animation = new QPropertyAnimation(this, "windowOpacity", this);
    animation->setDuration(durationMs);
    animation->setStartValue(0.0);
    animation->setEndValue(target);
    animation->setEasingCurve(QEasingCurve::OutCubic);
    animation->start(QAbstractAnimation::DeleteWhenStopped);
}

QRect SnapCovePinWindow::snapCoveContentRect() const
{
    return rect().adjusted(snapCovePinShadowMargin, snapCovePinShadowMargin,
                           -snapCovePinShadowMargin, -snapCovePinShadowMargin);
}

void SnapCovePinWindow::paintEvent(QPaintEvent*)
{
    const bool compositing = snapCoveCompositingAvailable();
    QPainter painter(this);
    painter.setCompositionMode(QPainter::CompositionMode_Source);

    if (compositing)
    {
        painter.fillRect(rect(), Qt::transparent);
    }
    else
    {
        painter.fillRect(rect(), palette().window().color());
    }
    painter.setCompositionMode(QPainter::CompositionMode_SourceOver);
    painter.setRenderHint(QPainter::Antialiasing, true);

    const QRect content = snapCoveContentRect();

    if (compositing && content.isValid())
    {
        const QColor glow(0x1a, 0x73, 0xe8);
        painter.setBrush(Qt::NoBrush);
        for (int i = snapCovePinShadowMargin; i >= 1; --i)
        {
            const qreal ratio = 1.0 - qreal(i - 1) / qreal(snapCovePinShadowMargin);
            QColor color = glow;
            color.setAlphaF(0.32 * ratio);
            painter.setPen(QPen(color, 2.0));
            const QRectF ring = QRectF(content).adjusted(-i + 1.0, -i + 1.0, i - 1.0, i - 1.0);
            painter.drawRoundedRect(ring, 5.0 + i, 5.0 + i);
        }
    }

    snapCoveUpdateScaledPixmap();
    const bool hasScaledPixmap = !snapCoveScaledPixmap_.isNull();
    if (!snapCovePixmap_.isNull() && content.isValid())
    {
        if (compositing)
        {
            QPainterPath clip;
            clip.addRoundedRect(QRectF(content), 3.0, 3.0);
            painter.save();
            painter.setClipPath(clip);
            if (hasScaledPixmap)
            {
                painter.drawPixmap(content.topLeft(), snapCoveScaledPixmap_);
            }
            else
            {
                painter.setRenderHint(QPainter::SmoothPixmapTransform, true);
                painter.drawPixmap(content, snapCovePixmap_);
            }
            painter.restore();

            painter.setPen(QPen(QColor(26, 115, 232, 170), 1.0));
            painter.setBrush(Qt::NoBrush);
            painter.drawRoundedRect(QRectF(content).adjusted(0.5, 0.5, -0.5, -0.5), 3.0, 3.0);
        }
        else
        {
            if (hasScaledPixmap)
            {
                painter.drawPixmap(content.topLeft(), snapCoveScaledPixmap_);
            }
            else
            {
                painter.setRenderHint(QPainter::SmoothPixmapTransform, true);
                painter.drawPixmap(content, snapCovePixmap_);
            }
            painter.setPen(QPen(QColor(26, 115, 232, 170), 1.0));
            painter.setBrush(Qt::NoBrush);
            painter.drawRect(QRectF(content).adjusted(0.5, 0.5, -0.5, -0.5));
        }
    }

    snapCovePaintOcrOverlay(painter);
}

Qt::Edges SnapCovePinWindow::snapCoveEdgesAt(const QPoint& position) const
{
    const QRect content = snapCoveContentRect();
    Qt::Edges edges;
    if (std::abs(position.x() - content.left()) <= snapCovePinResizeGrip)
    {
        edges |= Qt::LeftEdge;
    }
    if (std::abs(position.x() - content.right()) <= snapCovePinResizeGrip)
    {
        edges |= Qt::RightEdge;
    }
    if (std::abs(position.y() - content.top()) <= snapCovePinResizeGrip)
    {
        edges |= Qt::TopEdge;
    }
    if (std::abs(position.y() - content.bottom()) <= snapCovePinResizeGrip)
    {
        edges |= Qt::BottomEdge;
    }
    return edges;
}

void SnapCovePinWindow::snapCoveUpdateCursor(const QPoint& position)
{
    const Qt::Edges edges = snapCoveEdgesAt(position);
    if ((edges & Qt::LeftEdge) && (edges & Qt::TopEdge))
    {
        setCursor(Qt::SizeFDiagCursor);
    }
    else if ((edges & Qt::RightEdge) && (edges & Qt::BottomEdge))
    {
        setCursor(Qt::SizeFDiagCursor);
    }
    else if ((edges & Qt::RightEdge) && (edges & Qt::TopEdge))
    {
        setCursor(Qt::SizeBDiagCursor);
    }
    else if ((edges & Qt::LeftEdge) && (edges & Qt::BottomEdge))
    {
        setCursor(Qt::SizeBDiagCursor);
    }
    else if (edges & (Qt::LeftEdge | Qt::RightEdge))
    {
        setCursor(Qt::SizeHorCursor);
    }
    else if (edges & (Qt::TopEdge | Qt::BottomEdge))
    {
        setCursor(Qt::SizeVerCursor);
    }
    else
    {
        if (snapCoveOcrSelectable() &&
            snapCoveOcrContainsTextAt(snapCoveOcrResult_, snapCoveWidgetToOcr(QPointF(position))))
        {
            setCursor(Qt::IBeamCursor);
        }
        else
        {
            setCursor(Qt::ArrowCursor);
        }
    }
}

void SnapCovePinWindow::mousePressEvent(QMouseEvent* event)
{
    snapCoveNoteInteraction();
    if (snapCoveEditing_)
    {
        event->ignore();
        return;
    }
    if (event->button() == Qt::MiddleButton)
    {
        emit snapCoveCloseRequested();
        event->accept();
        return;
    }
    if (event->button() != Qt::LeftButton)
    {
        QWidget::mousePressEvent(event);
        return;
    }
    raise();
    activateWindow();
    snapCoveOcrClickTimer_->stop();
    snapCoveOcrPendingClickText_.clear();
    const Qt::Edges pressEdges = snapCoveEdgesAt(event->position().toPoint());
    if (pressEdges == Qt::Edges() && snapCoveOcrSelectable())
    {
        const QPointF ocrPoint = snapCoveWidgetToOcr(event->position());
        if (snapCoveOcrContainsTextAt(snapCoveOcrResult_, ocrPoint))
        {
            snapCoveOcrSelecting_ = true;
            snapCoveOcrSelectionDragged_ = false;
            snapCoveOcrSelectionStart_ = event->position();
            snapCoveOcrSelectionCurrent_ = snapCoveOcrSelectionStart_;
            snapCoveOcrSelection_.clear();
            update();
            event->accept();
            return;
        }
    }
    if (!snapCoveOcrSelection_.isEmpty())
    {
        snapCoveClearOcrSelection();
    }
    if (snapCoveLocked_)
    {
        return;
    }
    snapCovePressGlobal_ = event->globalPosition().toPoint();
    snapCoveSystemDragOrigin_ = event->position().toPoint();
    snapCoveSystemDragActive_ = false;
    snapCoveStartGeometry_ = snapCoveGlobalGeometry();
    snapCoveStartContentSize_ = snapCoveContentRect().size();
    snapCoveAspect_ = snapCovePixmap_.height() > 0
                          ? qreal(snapCovePixmap_.width()) / snapCovePixmap_.height()
                          : 1.0;

    const Qt::Edges edges = pressEdges;
    if (edges != Qt::Edges())
    {
        snapCoveResizing_ = true;
        snapCoveResizeEdges_ = edges;
    }
    else
    {
        snapCoveMoving_ = true;
        snapCoveMoveOffset_ = snapCovePressGlobal_ - snapCoveGlobalGeometry().topLeft();
        snapCoveResetShake();
    }
    event->accept();
}

void SnapCovePinWindow::mouseMoveEvent(QMouseEvent* event)
{
    if (snapCoveEditing_)
    {
        event->ignore();
        return;
    }
    if (!snapCoveMoving_ && !snapCoveResizing_ && !snapCoveOcrSelecting_)
    {
        if (!snapCoveLocked_)
        {
            snapCoveUpdateCursor(event->position().toPoint());
        }
        QWidget::mouseMoveEvent(event);
        return;
    }
    snapCoveNoteInteraction();
    if (snapCoveOcrSelecting_)
    {
        const QPointF position = event->position();
        const bool dragged = snapCoveOcrSelectionDragged_ ||
                             QLineF(snapCoveOcrSelectionStart_, position).length() > 3.0;
        snapCoveUpdateOcrSelection(position, dragged);
        event->accept();
        return;
    }
#if defined(Q_OS_LINUX) || defined(Q_OS_FREEBSD)
    if ((snapCoveMoving_ || snapCoveResizing_) && snapCoveIsWaylandSession() &&
        !snapCoveIsHosted())
    {
        if (!snapCoveSystemDragActive_)
        {
            const QPoint delta = event->position().toPoint() - snapCoveSystemDragOrigin_;
            if (delta.manhattanLength() > 4)
            {
                if (QWindow* handle = windowHandle())
                {
                    const bool started =
                        snapCoveResizing_ ? handle->startSystemResize(snapCoveResizeEdges_)
                                          : handle->startSystemMove();
                    snapCoveSystemDragActive_ = started;
                    SNAPCOVE_LOG_INFO(logcategory::Platform,
                                      QStringLiteral("贴图 Wayland 系统拖动: %1 (resize=%2 edges=%3)")
                                          .arg(started ? QStringLiteral("已接管")
                                                       : QStringLiteral("未接管"))
                                          .arg(snapCoveResizing_ ? 1 : 0)
                                          .arg(int(snapCoveResizeEdges_)));
                }
            }
        }
        event->accept();
        return;
    }
#endif
    const QPoint global = event->globalPosition().toPoint();
    if (snapCoveMoving_)
    {
        snapCoveTrackShake(global);
        snapCoveMoveGlobal(global - snapCoveMoveOffset_);
        event->accept();
        return;
    }

    const int dx = global.x() - snapCovePressGlobal_.x();
    const int dy = global.y() - snapCovePressGlobal_.y();
    QSize content = snapCoveStartContentSize_;
    const bool left = snapCoveResizeEdges_ & Qt::LeftEdge;
    const bool right = snapCoveResizeEdges_ & Qt::RightEdge;
    const bool top = snapCoveResizeEdges_ & Qt::TopEdge;
    const bool bottom = snapCoveResizeEdges_ & Qt::BottomEdge;

    if (left || right)
    {
        content.setWidth(snapCoveStartContentSize_.width() + (right ? dx : -dx));
    }
    if (top || bottom)
    {
        content.setHeight(snapCoveStartContentSize_.height() + (bottom ? dy : -dy));
    }
    if (snapCoveKeepRatio_ && snapCoveAspect_ > 0.0)
    {
        content.setWidth(std::max(snapCovePinMinimumContent, content.width()));
        content.setHeight(std::max(snapCovePinMinimumContent, content.height()));
        if ((left || right) && (top || bottom))
        {
            if (std::abs(dx) >= std::abs(dy))
            {
                content.setHeight(qRound(content.width() / snapCoveAspect_));
            }
            else
            {
                content.setWidth(qRound(content.height() * snapCoveAspect_));
            }
        }
        else if (left || right)
        {
            content.setHeight(qRound(content.width() / snapCoveAspect_));
        }
        else if (top || bottom)
        {
            content.setWidth(qRound(content.height() * snapCoveAspect_));
        }
        if (content.width() < snapCovePinMinimumContent ||
            content.height() < snapCovePinMinimumContent)
        {
            qreal width = std::max<qreal>(1.0, content.width());
            qreal height = std::max<qreal>(1.0, content.height());
            if (width < snapCovePinMinimumContent)
            {
                width = snapCovePinMinimumContent;
                height = width / snapCoveAspect_;
            }
            if (height < snapCovePinMinimumContent)
            {
                height = snapCovePinMinimumContent;
                width = height * snapCoveAspect_;
            }
            content.setWidth(std::max(snapCovePinMinimumContent, int(std::lround(width))));
            content.setHeight(std::max(snapCovePinMinimumContent, int(std::lround(height))));
        }
    }
    else
    {
        content = content.expandedTo(QSize(snapCovePinMinimumContent, snapCovePinMinimumContent));
    }

    const int outerWidth = content.width() + 2 * snapCovePinShadowMargin;
    const int outerHeight = content.height() + 2 * snapCovePinShadowMargin;
    int x = snapCoveStartGeometry_.x();
    int y = snapCoveStartGeometry_.y();
    if (left)
    {
        x = snapCoveStartGeometry_.x() + snapCoveStartGeometry_.width() - outerWidth;
    }
    if (top)
    {
        y = snapCoveStartGeometry_.y() + snapCoveStartGeometry_.height() - outerHeight;
    }
    snapCoveSetGlobalGeometry(QRect(x, y, outerWidth, outerHeight));
    event->accept();
}

void SnapCovePinWindow::mouseReleaseEvent(QMouseEvent* event)
{
    snapCoveNoteInteraction();
    if (snapCoveEditing_)
    {
        event->ignore();
        return;
    }
    if (event->button() == Qt::LeftButton && snapCoveOcrSelecting_)
    {
        snapCoveFinishOcrSelection();
        event->accept();
        return;
    }
    if (event->button() != Qt::LeftButton)
    {
        QWidget::mouseReleaseEvent(event);
        return;
    }
    const bool changed = snapCoveMoving_ || snapCoveResizing_;
    const bool resized = snapCoveResizing_;
    snapCoveMoving_ = false;
    snapCoveResizing_ = false;
    snapCoveSystemDragActive_ = false;
    snapCoveResizeEdges_ = Qt::Edges();
    snapCoveResetShake();
    if (changed)
    {
        snapCoveUpdateCursor(event->position().toPoint());
        if (resized)
        {
            snapCoveRememberPhysicalContentSize();
        }
        emit snapCoveStateChanged();
    }
    event->accept();
}

void SnapCovePinWindow::mouseDoubleClickEvent(QMouseEvent* event)
{
    snapCoveNoteInteraction();
    if (snapCoveEditing_)
    {
        event->ignore();
        return;
    }
    if (event->button() != Qt::LeftButton || snapCovePixmap_.isNull())
    {
        QWidget::mouseDoubleClickEvent(event);
        return;
    }
    const Qt::Edges edges = snapCoveEdgesAt(event->position().toPoint());
    if (edges != Qt::Edges())
    {
        QWidget::mouseDoubleClickEvent(event);
        return;
    }

    snapCoveOcrClickTimer_->stop();
    snapCoveOcrPendingClickText_.clear();
    snapCoveClearOcrSelection();
    emit snapCoveAnnotateRequested();
    event->accept();
}

void SnapCovePinWindow::snapCoveResetShake()
{
    snapCoveShakeLastMs_ = 0;
    snapCoveShakeWindowStartMs_ = 0;
    snapCoveShakeLastDx_ = 0;
    snapCoveShakeReversals_ = 0;
    snapCoveShakeTriggered_ = false;
}

void SnapCovePinWindow::snapCoveTrackShake(const QPoint& global)
{
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    if (snapCoveShakeLastMs_ == 0)
    {
        snapCoveShakeLastGlobal_ = global;
        snapCoveShakeLastMs_ = now;
        return;
    }

    const qint64 sinceLast = now - snapCoveShakeLastMs_;
    const int dx = global.x() - snapCoveShakeLastGlobal_.x();
    if (sinceLast > 200)
    {
        snapCoveShakeReversals_ = 0;
        snapCoveShakeWindowStartMs_ = now;
        snapCoveShakeLastDx_ = dx;
    }
    else if (std::abs(dx) >= 5)
    {
        if (snapCoveShakeLastDx_ != 0 && ((dx > 0) != (snapCoveShakeLastDx_ > 0)))
        {
            if (snapCoveShakeReversals_ == 0)
            {
                snapCoveShakeWindowStartMs_ = now;
            }
            ++snapCoveShakeReversals_;
        }
        snapCoveShakeLastDx_ = dx;
    }

    if (snapCoveShakeReversals_ > 0 && now - snapCoveShakeWindowStartMs_ > 800)
    {
        snapCoveShakeReversals_ = 0;
        snapCoveShakeWindowStartMs_ = now;
    }
    if (!snapCoveShakeTriggered_ && snapCoveShakeReversals_ >= 4)
    {
        snapCoveShakeTriggered_ = true;
        emit snapCoveHideOthersRequested();
    }

    snapCoveShakeLastGlobal_ = global;
    snapCoveShakeLastMs_ = now;
}

void SnapCovePinWindow::wheelEvent(QWheelEvent* event)
{
    snapCoveNoteInteraction();
    if (snapCoveEditing_)
    {
        event->ignore();
        return;
    }
    if (event->modifiers() & Qt::ControlModifier)
    {
        const int steps = event->angleDelta().y() > 0 ? 1 : -1;
        snapCoveSetOpacityValue(snapCoveOpacity() + steps * 0.05);
        emit snapCoveStateChanged();
        event->accept();
        return;
    }

    if (snapCoveLocked_)
    {
        event->ignore();
        return;
    }
    const qreal factor = event->angleDelta().y() > 0 ? 1.1 : 1.0 / 1.1;
    QSize content = snapCoveContentRect().size();
    content.setWidth(qMax(snapCovePinMinimumContent, qRound(content.width() * factor)));
    content.setHeight(qMax(snapCovePinMinimumContent, qRound(content.height() * factor)));
    const QPoint center = snapCoveGlobalGeometry().center();
    const int outerWidth = content.width() + 2 * snapCovePinShadowMargin;
    const int outerHeight = content.height() + 2 * snapCovePinShadowMargin;
    snapCoveSetGlobalGeometry(
        QRect(center.x() - outerWidth / 2, center.y() - outerHeight / 2, outerWidth, outerHeight));
    snapCoveRememberPhysicalContentSize();
    emit snapCoveStateChanged();
    event->accept();
}

void SnapCovePinWindow::contextMenuEvent(QContextMenuEvent* event)
{
    if (snapCoveEditing_)
    {
        event->ignore();
        return;
    }
    raise();
    emit snapCoveMenuRequested(event->globalPos());
    event->accept();
}

void SnapCovePinWindow::moveEvent(QMoveEvent* event)
{
    QWidget::moveEvent(event);
    if (snapCoveEditing_)
    {
        emit snapCoveStateChanged();
    }
}

void SnapCovePinWindow::showEvent(QShowEvent* event)
{
    QWidget::showEvent(event);
    snapCoveBindScreenSignals();
    snapCoveScreen_ = screen();
    if (snapCoveIsHosted())
    {
        if (QWidget* host = parentWidget())
        {
            host->raise();
        }
    }
}

void SnapCovePinWindow::snapCoveBindScreenSignals()
{
    QWindow* handle = windowHandle();
    if (handle)
    {
        connect(handle, &QWindow::screenChanged, this,
                &SnapCovePinWindow::snapCoveHandleScreenChanged, Qt::UniqueConnection);
    }
    QScreen* target = screen();
    if (target && target != snapCoveDpiScreen_)
    {
        snapCoveDpiScreen_ = target;
        connect(target, &QScreen::logicalDotsPerInchChanged, this,
                [this](qreal) { snapCoveSyncScreenGeometry(snapCoveScreen_); });
    }
}

void SnapCovePinWindow::snapCoveHandleScreenChanged(QScreen* newScreen)
{
    QScreen* target = newScreen ? newScreen : screen();
    if (target == snapCoveScreen_)
    {
        snapCoveBindScreenSignals();
        return;
    }
    snapCoveScreen_ = target;
    snapCoveBindScreenSignals();
    if (snapCoveScreenSyncPending_)
    {
        return;
    }
    snapCoveScreenSyncPending_ = true;
    QTimer::singleShot(0, this,
                       [this]
                       {
                           if (!snapCoveScreenSyncPending_)
                           {
                               return;
                           }
                           snapCoveScreenSyncPending_ = false;
                           snapCoveSyncScreenGeometry(snapCoveScreen_);
                       });
}

void SnapCovePinWindow::snapCoveSyncScreenGeometry(QScreen* targetScreen)
{
    if (!targetScreen || snapCoveContentPhysicalSize_.isEmpty() || !isVisible())
    {
        return;
    }
    const qreal dpr =
        targetScreen->devicePixelRatio() > 0.0 ? targetScreen->devicePixelRatio() : 1.0;
    QSize content(qRound(snapCoveContentPhysicalSize_.width() / dpr),
                  qRound(snapCoveContentPhysicalSize_.height() / dpr));
    content = content.expandedTo(QSize(snapCovePinMinimumContent, snapCovePinMinimumContent));
    const int outerWidth = content.width() + 2 * snapCovePinShadowMargin;
    const int outerHeight = content.height() + 2 * snapCovePinShadowMargin;
    const QRect current = snapCoveGlobalGeometry();
    if (current.width() == outerWidth && current.height() == outerHeight)
    {
        return;
    }
    snapCoveSetGlobalGeometry(QRect(current.x(), current.y(), outerWidth, outerHeight));
}

void SnapCovePinWindow::snapCoveRememberPhysicalContentSize()
{
    QScreen* targetScreen = screen();
    const qreal dpr = targetScreen && targetScreen->devicePixelRatio() > 0.0
                          ? targetScreen->devicePixelRatio()
                          : 1.0;
    const QSize content = snapCoveContentRect().size();
    if (content.isEmpty())
    {
        return;
    }
    snapCoveContentPhysicalSize_ =
        QSize(qRound(content.width() * dpr), qRound(content.height() * dpr));
}

void SnapCovePinWindow::snapCoveSetEditing(bool editing)
{
    if (snapCoveEditing_ == editing)
    {
        return;
    }
    snapCoveEditing_ = editing;
    snapCoveMoving_ = false;
    snapCoveResizing_ = false;
    snapCoveResizeEdges_ = Qt::Edges();
    snapCoveResetShake();
    snapCoveClearOcrSelection();
    if (editing)
    {
        unsetCursor();
    }
    else
    {
        update();
    }
}

bool SnapCovePinWindow::snapCoveEditing() const
{
    return snapCoveEditing_;
}

bool SnapCovePinWindow::snapCoveInteracting() const
{
    return snapCoveMoving_ || snapCoveResizing_ || snapCoveOcrSelecting_;
}

bool SnapCovePinWindow::snapCoveIdleFor(int ms) const
{
    return QDateTime::currentMSecsSinceEpoch() - snapCoveLastInteractionMs_ >= qMax(0, ms);
}

void SnapCovePinWindow::snapCoveNoteInteraction()
{
    snapCoveLastInteractionMs_ = QDateTime::currentMSecsSinceEpoch();
}

QRect SnapCovePinWindow::snapCoveContentViewport() const
{
    return snapCoveContentRect();
}

void SnapCovePinWindow::closeEvent(QCloseEvent* event)
{
    emit snapCoveCloseRequested();
    event->ignore();
}

void SnapCovePinWindow::keyPressEvent(QKeyEvent* event)
{
    if (snapCoveEditing_)
    {
        event->ignore();
        return;
    }
    const Qt::KeyboardModifiers modifiers = event->modifiers();
    const bool control = modifiers.testFlag(Qt::ControlModifier);
    const bool shift = modifiers.testFlag(Qt::ShiftModifier);

    if (event->key() == Qt::Key_Escape || (control && event->key() == Qt::Key_W))
    {
        emit snapCoveCloseRequested();
        event->accept();
        return;
    }
    if (event->key() == Qt::Key_Delete)
    {
        emit snapCoveDestroyRequested();
        event->accept();
        return;
    }
    if (control && event->key() == Qt::Key_P)
    {
        emit snapCovePrintRequested();
        event->accept();
        return;
    }
    if (control && event->key() == Qt::Key_S)
    {
        if (shift)
        {
            emit snapCoveSaveAsRequested();
        }
        else
        {
            emit snapCoveQuickSaveRequested();
        }
        event->accept();
        return;
    }
    if (control && event->key() == Qt::Key_C)
    {
        emit snapCoveCopyRequested();
        event->accept();
        return;
    }
    if (!control && shift && event->key() == Qt::Key_C)
    {
        emit snapCoveCopyTextRequested();
        event->accept();
        return;
    }
    if (event->key() == Qt::Key_Left || event->key() == Qt::Key_Right ||
        event->key() == Qt::Key_Up || event->key() == Qt::Key_Down)
    {
        if (snapCoveLocked_)
        {
            event->ignore();
            return;
        }
        const int step = shift ? 10 : 1;
        switch (event->key())
        {
        case Qt::Key_Left:
            move(x() - step, y());
            break;
        case Qt::Key_Right:
            move(x() + step, y());
            break;
        case Qt::Key_Up:
            move(x(), y() - step);
            break;
        case Qt::Key_Down:
            move(x(), y() + step);
            break;
        default:
            break;
        }
        emit snapCoveStateChanged();
        event->accept();
        return;
    }
    QWidget::keyPressEvent(event);
}

void SnapCovePinWindow::dragEnterEvent(QDragEnterEvent* event)
{
    if (snapCoveEditing_)
    {
        event->ignore();
        return;
    }
    const QMimeData* mime = event->mimeData();
    if (mime && (mime->hasImage() || mime->hasUrls() || mime->hasText()))
    {
        event->acceptProposedAction();
        return;
    }
    QWidget::dragEnterEvent(event);
}

void SnapCovePinWindow::dragMoveEvent(QDragMoveEvent* event)
{
    if (snapCoveEditing_)
    {
        event->ignore();
        return;
    }
    if (event->mimeData())
    {
        event->acceptProposedAction();
        return;
    }
    QWidget::dragMoveEvent(event);
}

void SnapCovePinWindow::dropEvent(QDropEvent* event)
{
    if (snapCoveEditing_)
    {
        event->ignore();
        return;
    }
    const QMimeData* mime = event->mimeData();
    if (!mime)
    {
        QWidget::dropEvent(event);
        return;
    }

    QImage image;
    QStringList files;
    QString text;
    bool hasImage = false;
    if (mime->hasUrls())
    {
        for (const QUrl& url : mime->urls())
        {
            if (url.isLocalFile())
            {
                files.append(url.toLocalFile());
            }
        }
    }
    if (files.isEmpty() && mime->hasImage())
    {
        image = qvariant_cast<QImage>(mime->imageData());
        hasImage = !image.isNull();
    }
    if (mime->hasText())
    {
        text = mime->text();
    }
    if (!hasImage && image.isNull() && files.isEmpty() && text.isEmpty())
    {
        QWidget::dropEvent(event);
        return;
    }

    const QPoint globalPos = snapCoveMapToGlobalPoint(event->position().toPoint());
    emit snapCoveDropRequested(image, files, text, globalPos, hasImage);
    event->acceptProposedAction();
}

void SnapCovePinWindow::snapCoveEnsureOnScreen()
{
    const QRect current = snapCoveGlobalGeometry();

    QScreen* best = nullptr;
    int bestArea = 0;
    for (QScreen* screen : QGuiApplication::screens())
    {
        const QRect intersection = screen->availableGeometry().intersected(current);
        const int area = intersection.width() * intersection.height();
        if (area > bestArea)
        {
            bestArea = area;
            best = screen;
        }
    }
    if (!best)
    {
        best = QGuiApplication::primaryScreen();
    }
    if (!best)
    {
        return;
    }

    const QRect available = best->availableGeometry();
    QSize size = current.size();
    if (size.width() > available.width() || size.height() > available.height())
    {
        size.scale(available.size(), Qt::KeepAspectRatio);
    }
    const int x = std::clamp(current.x(), available.left(),
                             qMax(available.left(), available.right() - size.width() + 1));
    const int y = std::clamp(current.y(), available.top(),
                             qMax(available.top(), available.bottom() - size.height() + 1));
    if (x != current.x() || y != current.y() || size != current.size())
    {
        snapCoveSetGlobalGeometry(QRect(x, y, size.width(), size.height()));
    }
}

}
