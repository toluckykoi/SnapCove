// @Author      ：幸运锦鲤
// @Time        : 2026-11-22
// @version     : C++
// @Update time : 2026-12-23
// @Description : 长截图预览窗口实现

#include <snapcove/SnapCoveLongShotPreview.h>

#include <snapcove/SnapCoveTranslationInterface.h>

#include <QGuiApplication>
#include <QMouseEvent>
#include <QPaintEvent>
#include <QPainter>
#include <QPainterPath>
#include <QScreen>

#include <algorithm>

namespace snapcove
{

namespace
{

constexpr int snapCovePreviewWidth = 180;
constexpr int snapCovePreviewMaxImageHeight = 420;
constexpr int snapCovePreviewMargin = 10;
constexpr int snapCovePreviewTitleHeight = 22;
constexpr int snapCovePreviewGap = 12;

struct SnapCovePreviewTheme
{
    QColor background;
    QColor border;
    QColor title;
    QColor text;
};

SnapCovePreviewTheme snapCovePreviewThemeFor(const QWidget* widget)
{
    SnapCovePreviewTheme theme;
    const QColor window = widget->palette().color(QPalette::Window);
    const bool dark = window.lightness() < 128;
    if (dark)
    {
        theme.background = QColor(30, 33, 39, 246);
        theme.border = QColor(47, 51, 59);
        theme.title = QColor(160, 174, 192);
        theme.text = QColor(148, 163, 184);
    }
    else
    {
        theme.background = QColor(255, 255, 255, 248);
        theme.border = QColor(229, 232, 238);
        theme.title = QColor(100, 116, 139);
        theme.text = QColor(100, 116, 139);
    }
    return theme;
}

}

SnapCoveLongShotPreview::SnapCoveLongShotPreview(SnapCoveTranslationInterface* translation,
                                                 QWidget* parent)
    : QWidget(parent), snapCoveTranslation_(translation)
{
    setWindowFlags(Qt::Tool | Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint);
    setAttribute(Qt::WA_TranslucentBackground, true);
    setAttribute(Qt::WA_ShowWithoutActivating, true);
    setFocusPolicy(Qt::NoFocus);
    setMouseTracking(true);
    setMinimumWidth(snapCovePreviewWidth + snapCovePreviewMargin * 2);

    snapCoveCaptureExclusionActive_ = false;

    snapCoveUpdateGeometry();
}

SnapCoveLongShotPreview::~SnapCoveLongShotPreview() = default;

void SnapCoveLongShotPreview::snapCoveSetImage(const QImage& image)
{
    if (image.isNull())
    {
        if (!snapCoveImage_.isNull())
        {
            snapCoveImage_ = QImage();
            snapCoveDisplayImage_ = QImage();
            snapCoveImageDisplaySize_ = QSize();
            snapCoveUpdateGeometry();
            update();
        }
        return;
    }
    if (image.cacheKey() == snapCoveImage_.cacheKey() && image.size() == snapCoveImage_.size())
    {
        return;
    }

    QImage scaled = image.scaled(snapCovePreviewWidth, snapCovePreviewMaxImageHeight,
                                 Qt::KeepAspectRatio, Qt::SmoothTransformation);
    snapCoveImage_ = image;
    snapCoveDisplayImage_ = scaled;
    snapCoveImageDisplaySize_ = snapCoveDisplayImage_.size();
    snapCoveUpdateGeometry();
    update();
}

void SnapCoveLongShotPreview::snapCoveAttachTo(const QRect& selectionDip, const QRect& availableDip)
{
    QRect available = availableDip;
    if (available.isEmpty())
    {
        QScreen* screen = QGuiApplication::screenAt(selectionDip.center());
        if (!screen)
        {
            screen = QGuiApplication::primaryScreen();
        }
        if (screen)
        {
            available = screen->availableGeometry();
        }
    }

    const QSize size = snapCoveUpdateGeometry();
    QVector<QPoint> candidates;
    candidates.append(QPoint(selectionDip.right() + 1 + snapCovePreviewGap, selectionDip.top()));
    candidates.append(
        QPoint(selectionDip.left() - snapCovePreviewGap - size.width(), selectionDip.top()));
    candidates.append(QPoint(selectionDip.right() - size.width(),
                             selectionDip.bottom() + 1 + snapCovePreviewGap));
    candidates.append(QPoint(selectionDip.right() - size.width(),
                             selectionDip.top() - snapCovePreviewGap - size.height()));

    QPoint chosen = candidates.first();
    bool placed = false;
    for (const QPoint& candidate : candidates)
    {
        const QRect rect(candidate, size);
        if (rect.intersects(selectionDip))
        {
            continue;
        }
        if (!available.isEmpty() && !available.contains(rect))
        {
            continue;
        }
        chosen = candidate;
        placed = true;
        break;
    }
    if (!placed)
    {
        chosen = QPoint(selectionDip.right() + snapCovePreviewGap, selectionDip.top());
    }
    if (!available.isEmpty())
    {
        chosen.setX(
            std::clamp(chosen.x(), available.left() + 4,
                       std::max(available.left() + 4, available.right() - size.width() - 4)));
        chosen.setY(
            std::clamp(chosen.y(), available.top() + 4,
                       std::max(available.top() + 4, available.bottom() - size.height() - 4)));
    }
    move(chosen);
}

bool SnapCoveLongShotPreview::snapCoveCaptureExclusionActive() const
{
    return snapCoveCaptureExclusionActive_;
}

QSize SnapCoveLongShotPreview::snapCoveUpdateGeometry()
{
    const int height = snapCovePreviewMargin * 2 + snapCovePreviewTitleHeight +
                       std::max(80, snapCoveImageDisplaySize_.height());
    const QSize size(snapCovePreviewWidth + snapCovePreviewMargin * 2, height);
    if (size != this->size())
    {
        resize(size);
    }
    return size;
}

void SnapCoveLongShotPreview::paintEvent(QPaintEvent*)
{
    const SnapCovePreviewTheme theme = snapCovePreviewThemeFor(this);
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing, true);
    painter.setRenderHint(QPainter::SmoothPixmapTransform, true);

    const QRectF card(0.5, 0.5, width() - 1.0, height() - 1.0);
    QPainterPath path;
    path.addRoundedRect(card, 8.0, 8.0);
    painter.fillPath(path, theme.background);
    painter.setPen(QPen(theme.border, 1.0));
    painter.drawPath(path);

    const int contentLeft = snapCovePreviewMargin;
    const int contentWidth = width() - snapCovePreviewMargin * 2;
    const int contentTop = snapCovePreviewMargin + snapCovePreviewTitleHeight;
    const int contentHeight = height() - snapCovePreviewMargin - snapCovePreviewTitleHeight;

    painter.setPen(theme.title);
    painter.setFont(
        [&]
        {
            QFont font = this->font();
            font.setPixelSize(11);
            return font;
        }());
    painter.drawText(
        QRect(contentLeft, snapCovePreviewMargin, contentWidth, snapCovePreviewTitleHeight),
        Qt::AlignLeft | Qt::AlignVCenter,
        snapCoveTranslate(snapCoveTranslation_, QStringLiteral("longshot.preview.title"),
                          QStringLiteral("长图预览")));

    const QRect contentRect(contentLeft, contentTop, contentWidth, contentHeight);
    if (snapCoveImage_.isNull())
    {
        painter.setPen(theme.text);
        painter.drawText(contentRect, Qt::AlignCenter,
                         snapCoveTranslate(snapCoveTranslation_,
                                           QStringLiteral("longshot.preview.waiting"),
                                           QStringLiteral("等待拼接…")));
        return;
    }

    const QImage& display = snapCoveDisplayImage_;
    const QRect imageRect(contentLeft + (contentWidth - display.width()) / 2,
                          contentTop + (contentHeight - display.height()) / 2, display.width(),
                          display.height());
    painter.drawImage(imageRect, display);
}

void SnapCoveLongShotPreview::mousePressEvent(QMouseEvent* event)
{
    if (event->button() == Qt::LeftButton)
    {
        snapCoveDragging_ = true;
        snapCoveDragOffset_ = event->globalPosition().toPoint() - pos();
        event->accept();
        return;
    }
    QWidget::mousePressEvent(event);
}

void SnapCoveLongShotPreview::mouseMoveEvent(QMouseEvent* event)
{
    if (snapCoveDragging_)
    {
        move(event->globalPosition().toPoint() - snapCoveDragOffset_);
        event->accept();
        return;
    }
    QWidget::mouseMoveEvent(event);
}

void SnapCoveLongShotPreview::mouseReleaseEvent(QMouseEvent* event)
{
    snapCoveDragging_ = false;
    QWidget::mouseReleaseEvent(event);
}

}
