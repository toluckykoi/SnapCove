// @Author      ：幸运锦鲤
// @Time        : 2026-11-16
// @version     : C++
// @Update time : 2026-12-23
// @Description : 长截图工具条与帧窗口实现

#include <snapcove/SnapCoveLongShotWindow.h>

#include <snapcove/SnapCoveAnnotationIcons.h>
#include <snapcove/SnapCoveTranslationInterface.h>

#include <QEvent>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QResizeEvent>
#include <QScreen>
#include <QShortcut>
#include <QShowEvent>
#include <QToolButton>

#include <algorithm>
#include <cmath>

#if defined(Q_OS_WIN)
#include <windows.h>
#endif

namespace snapcove
{

namespace
{

constexpr int snapCoveBarGap = 10;

constexpr int snapCoveFrameBorder = 3;

struct SnapCoveLongShotTheme
{
    bool dark = true;
    QColor background;
    QColor border;
    QColor hover;
    QColor pressed;
    QColor checked;
    QColor icon;
    QColor text;
};

SnapCoveLongShotTheme snapCoveThemeFor(const QWidget* widget)
{
    SnapCoveLongShotTheme theme;
    const QColor window = widget->palette().color(QPalette::Window);
    theme.dark = window.lightness() < 128;
    if (theme.dark)
    {
        theme.background = QColor(30, 33, 39, 246);
        theme.border = QColor(47, 51, 59);
        theme.hover = QColor(54, 60, 70);
        theme.pressed = QColor(68, 75, 87);
        theme.checked = QColor(59, 130, 246);
        theme.icon = QColor(232, 234, 239);
        theme.text = QColor(232, 234, 239);
    }
    else
    {
        theme.background = QColor(255, 255, 255, 248);
        theme.border = QColor(229, 232, 238);
        theme.hover = QColor(226, 230, 239);
        theme.pressed = QColor(210, 217, 232);
        theme.checked = QColor(201, 220, 255);
        theme.icon = QColor(31, 41, 55);
        theme.text = QColor(23, 29, 40);
    }
    return theme;
}

}

SnapCoveLongShotBar::SnapCoveLongShotBar(SnapCoveTranslationInterface* translation, QWidget* parent)
    : QWidget(parent), snapCoveTranslation_(translation)
{
    setWindowFlags(Qt::Tool | Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint |
                   Qt::NoDropShadowWindowHint);
    setAttribute(Qt::WA_TranslucentBackground, true);
    setAttribute(Qt::WA_AlwaysShowToolTips, true);
    setAttribute(Qt::WA_ShowWithoutActivating, true);
    setFocusPolicy(Qt::StrongFocus);
    snapCoveBuildUi();
    snapCoveCaptureExclusionActive_ = false;
}

SnapCoveLongShotBar::~SnapCoveLongShotBar() = default;

void SnapCoveLongShotBar::snapCoveBuildUi()
{
    auto* layout = new QHBoxLayout(this);
    layout->setContentsMargins(9, 5, 9, 5);
    layout->setSpacing(2);

    const SnapCoveLongShotTheme theme = snapCoveThemeFor(this);

    snapCoveStartButton_ = snapCoveCreateButton(
        QStringLiteral("record"),
        snapCoveText(QStringLiteral("longshot.bar.start"), QStringLiteral("开始滚动（空格）")),
        false);
    connect(snapCoveStartButton_, &QToolButton::clicked, this,
            &SnapCoveLongShotBar::startStopRequested);
    layout->addWidget(snapCoveStartButton_);

    snapCoveAutoButton_ =
        snapCoveCreateButton(QStringLiteral("longCapture"),
                             snapCoveText(QStringLiteral("longshot.bar.auto"),
                                          QStringLiteral("自动滚动（关闭后请手动滚动页面）")),
                             true);
    snapCoveAutoButton_->setChecked(true);
    connect(snapCoveAutoButton_, &QToolButton::toggled, this,
            [this](bool checked)
            {
                snapCoveAutoButton_->setToolTip(
                    checked ? snapCoveText(QStringLiteral("longshot.bar.autoOn"),
                                           QStringLiteral("自动滚动已开启（点击改为手动）"))
                            : snapCoveText(QStringLiteral("longshot.bar.autoOff"),
                                           QStringLiteral("手动滚动（点击改为自动）")));
                emit autoScrollToggled(checked);
            });
    layout->addWidget(snapCoveAutoButton_);

    snapCoveHorizontalButton_ =
        snapCoveCreateButton(QStringLiteral("horizontal"),
                             snapCoveText(QStringLiteral("longshot.bar.horizontal"),
                                          QStringLiteral("横向长截图（左右滚动）")),
                             true);
    connect(snapCoveHorizontalButton_, &QToolButton::toggled, this,
            [this](bool checked)
            {
                snapCoveHorizontalButton_->setToolTip(
                    checked ? snapCoveText(QStringLiteral("longshot.bar.horizontalOn"),
                                           QStringLiteral("横向长截图已开启（点击改为纵向）"))
                            : snapCoveText(QStringLiteral("longshot.bar.horizontal"),
                                           QStringLiteral("横向长截图（左右滚动）")));
                snapCoveRefreshScrollButtons();
                emit horizontalToggled(checked);
            });
    layout->addWidget(snapCoveHorizontalButton_);

    snapCoveScrollUpButton_ =
        snapCoveCreateButton(QStringLiteral("chevronUp"),
                             snapCoveText(QStringLiteral("longshot.bar.scrollUp"),
                                          QStringLiteral("向上滚一格（补上方内容）")),
                             false);
    connect(snapCoveScrollUpButton_, &QToolButton::clicked, this,
            [this] { emit simulateScrollRequested(-1); });
    layout->addWidget(snapCoveScrollUpButton_);

    snapCoveScrollDownButton_ = snapCoveCreateButton(
        QStringLiteral("chevronDown"),
        snapCoveText(QStringLiteral("longshot.bar.scrollDown"), QStringLiteral("向下滚一格")),
        false);
    connect(snapCoveScrollDownButton_, &QToolButton::clicked, this,
            [this] { emit simulateScrollRequested(+1); });
    layout->addWidget(snapCoveScrollDownButton_);

    auto* separator = new QWidget(this);
    separator->setFixedWidth(7);
    separator->setAttribute(Qt::WA_TransparentForMouseEvents, true);
    layout->addWidget(separator);

    snapCoveStatusLabel_ = new QLabel(this);
    snapCoveStatusLabel_->setAttribute(Qt::WA_TransparentForMouseEvents, true);
    snapCoveStatusLabel_->setMinimumWidth(104);
    snapCoveStatusLabel_->setStyleSheet(
        QStringLiteral("color: %1; font-size: 12px;").arg(theme.text.name(QColor::HexRgb)));
    snapCoveStatusLabel_->setText(
        snapCoveText(QStringLiteral("longshot.bar.idle"), QStringLiteral("等待开始")));
    layout->addWidget(snapCoveStatusLabel_);

    auto* separator2 = new QWidget(this);
    separator2->setFixedWidth(7);
    separator2->setAttribute(Qt::WA_TransparentForMouseEvents, true);
    layout->addWidget(separator2);

    snapCoveCopyButton_ = snapCoveCreateButton(
        QStringLiteral("copy"),
        snapCoveText(QStringLiteral("longshot.bar.copy"), QStringLiteral("复制长图")), false);
    connect(snapCoveCopyButton_, &QToolButton::clicked, this, &SnapCoveLongShotBar::copyRequested);
    layout->addWidget(snapCoveCopyButton_);

    snapCoveSaveButton_ = snapCoveCreateButton(
        QStringLiteral("save"),
        snapCoveText(QStringLiteral("longshot.bar.save"), QStringLiteral("保存长图")), false);
    connect(snapCoveSaveButton_, &QToolButton::clicked, this, &SnapCoveLongShotBar::saveRequested);
    layout->addWidget(snapCoveSaveButton_);

    snapCoveEditButton_ = snapCoveCreateButton(
        QStringLiteral("style"),
        snapCoveText(QStringLiteral("longshot.bar.edit"), QStringLiteral("标注长图")), false);
    connect(snapCoveEditButton_, &QToolButton::clicked, this, &SnapCoveLongShotBar::editRequested);
    layout->addWidget(snapCoveEditButton_);

    snapCoveCancelButton_ = snapCoveCreateButton(
        QStringLiteral("close"),
        snapCoveText(QStringLiteral("longshot.bar.cancel"), QStringLiteral("取消（Esc）")), false);
    connect(snapCoveCancelButton_, &QToolButton::clicked, this,
            &SnapCoveLongShotBar::cancelRequested);
    layout->addWidget(snapCoveCancelButton_);

    auto* escShortcut = new QShortcut(QKeySequence(Qt::Key_Escape), this);
    escShortcut->setContext(Qt::WindowShortcut);
    connect(escShortcut, &QShortcut::activated, this, &SnapCoveLongShotBar::cancelRequested);

    auto* spaceShortcut = new QShortcut(QKeySequence(Qt::Key_Space), this);
    spaceShortcut->setContext(Qt::WindowShortcut);
    connect(spaceShortcut, &QShortcut::activated, this, &SnapCoveLongShotBar::startStopRequested);

    setProgress(0, 0, 0);
    snapCoveAutoButton_->setToolTip(snapCoveText(QStringLiteral("longshot.bar.autoOn"),
                                                 QStringLiteral("自动滚动已开启（点击改为手动）")));
}

QToolButton* SnapCoveLongShotBar::snapCoveCreateButton(const QString& iconName,
                                                       const QString& tooltip, bool checkable)
{
    const SnapCoveLongShotTheme theme = snapCoveThemeFor(this);
    auto* button = new QToolButton(this);
    button->setAutoRaise(true);
    button->setCheckable(checkable);
    button->setToolButtonStyle(Qt::ToolButtonIconOnly);
    button->setIconSize(QSize(20, 20));
    button->setIcon(snapCoveAnnotationIcon(iconName, theme.icon, 20));
    button->setToolTip(tooltip);
    button->setFixedSize(32, 30);
    button->setFocusPolicy(Qt::NoFocus);
    button->setProperty("snapCoveBarButton", true);
    return button;
}

void SnapCoveLongShotBar::snapCoveRefreshIcons()
{
    const SnapCoveLongShotTheme theme = snapCoveThemeFor(this);
    const auto apply = [&theme](QToolButton* button, const QString& iconName)
    {
        if (button)
        {
            button->setIcon(snapCoveAnnotationIcon(iconName, theme.icon, 20));
        }
    };
    apply(snapCoveStartButton_,
          snapCoveRunning_ ? QStringLiteral("recordStop") : QStringLiteral("record"));
    apply(snapCoveAutoButton_, QStringLiteral("longCapture"));
    apply(snapCoveHorizontalButton_, QStringLiteral("horizontal"));
    apply(snapCoveCopyButton_, QStringLiteral("copy"));
    apply(snapCoveSaveButton_, QStringLiteral("save"));
    apply(snapCoveEditButton_, QStringLiteral("style"));
    apply(snapCoveCancelButton_, QStringLiteral("close"));
    if (snapCoveStatusLabel_)
    {
        snapCoveStatusLabel_->setStyleSheet(
            QStringLiteral("color: %1; font-size: 12px;").arg(theme.text.name(QColor::HexRgb)));
    }
    update();
}

QString SnapCoveLongShotBar::snapCoveText(const QString& key, const QString& fallback) const
{
    return snapCoveTranslate(snapCoveTranslation_, key, fallback);
}

bool SnapCoveLongShotBar::isAutoScroll() const
{
    return snapCoveAutoButton_ && snapCoveAutoButton_->isChecked();
}

bool SnapCoveLongShotBar::snapCoveCaptureExclusionActive() const
{
    return snapCoveCaptureExclusionActive_;
}

void SnapCoveLongShotBar::setAutoScroll(bool enabled)
{
    if (snapCoveAutoButton_ && snapCoveAutoButton_->isChecked() != enabled)
    {
        QSignalBlocker blocker(snapCoveAutoButton_);
        snapCoveAutoButton_->setChecked(enabled);
        snapCoveAutoButton_->setToolTip(
            enabled ? snapCoveText(QStringLiteral("longshot.bar.autoOn"),
                                   QStringLiteral("自动滚动已开启（点击改为手动）"))
                    : snapCoveText(QStringLiteral("longshot.bar.autoOff"),
                                   QStringLiteral("手动滚动（点击改为自动）")));
        snapCoveRefreshScrollButtons();
    }
}

bool SnapCoveLongShotBar::isHorizontal() const
{
    return snapCoveHorizontalButton_ && snapCoveHorizontalButton_->isChecked();
}

void SnapCoveLongShotBar::setHorizontal(bool horizontal)
{
    if (snapCoveHorizontalButton_ && snapCoveHorizontalButton_->isChecked() != horizontal)
    {
        QSignalBlocker blocker(snapCoveHorizontalButton_);
        snapCoveHorizontalButton_->setChecked(horizontal);
        snapCoveHorizontalButton_->setToolTip(
            horizontal ? snapCoveText(QStringLiteral("longshot.bar.horizontalOn"),
                                      QStringLiteral("横向长截图已开启（点击改为纵向）"))
                       : snapCoveText(QStringLiteral("longshot.bar.horizontal"),
                                      QStringLiteral("横向长截图（左右滚动）")));
        snapCoveRefreshScrollButtons();
    }
}

void SnapCoveLongShotBar::snapCoveRefreshScrollButtons()
{
    if (!snapCoveScrollUpButton_ || !snapCoveScrollDownButton_)
    {
        return;
    }
    const bool horizontal = isHorizontal();
    const bool autoScroll = isAutoScroll();
    const QColor iconColor = snapCoveThemeFor(this).icon;
    snapCoveScrollUpButton_->setIcon(snapCoveAnnotationIcon(
        horizontal ? QStringLiteral("chevronLeft") : QStringLiteral("chevronUp"), iconColor, 20));
    snapCoveScrollDownButton_->setIcon(snapCoveAnnotationIcon(
        horizontal ? QStringLiteral("chevronRight") : QStringLiteral("chevronDown"), iconColor,
        20));
    if (autoScroll)
    {
        snapCoveScrollUpButton_->setToolTip(
            horizontal ? snapCoveText(QStringLiteral("longshot.bar.autoLeft"),
                                      QStringLiteral("向左自动滚动（点击切换方向）"))
                       : snapCoveText(QStringLiteral("longshot.bar.autoUp"),
                                      QStringLiteral("向上自动滚动（点击切换方向）")));
        snapCoveScrollDownButton_->setToolTip(
            horizontal ? snapCoveText(QStringLiteral("longshot.bar.autoRight"),
                                      QStringLiteral("向右自动滚动（点击切换方向）"))
                       : snapCoveText(QStringLiteral("longshot.bar.autoDown"),
                                      QStringLiteral("向下自动滚动（点击切换方向）")));
        return;
    }
    snapCoveScrollUpButton_->setToolTip(
        horizontal ? snapCoveText(QStringLiteral("longshot.bar.scrollLeft"),
                                  QStringLiteral("向左滚一格（补左侧内容）"))
                   : snapCoveText(QStringLiteral("longshot.bar.scrollUp"),
                                  QStringLiteral("向上滚一格（补上方内容）")));
    snapCoveScrollDownButton_->setToolTip(
        horizontal
            ? snapCoveText(QStringLiteral("longshot.bar.scrollRight"), QStringLiteral("向右滚一格"))
            : snapCoveText(QStringLiteral("longshot.bar.scrollDown"),
                           QStringLiteral("向下滚一格")));
}

bool SnapCoveLongShotBar::isRunning() const
{
    return snapCoveRunning_;
}

void SnapCoveLongShotBar::setRunning(bool running)
{
    snapCoveRunning_ = running;
    if (snapCoveStartButton_)
    {
        snapCoveStartButton_->setIcon(snapCoveAnnotationIcon(running ? QStringLiteral("recordStop")
                                                                     : QStringLiteral("record"),
                                                             snapCoveThemeFor(this).icon, 20));
        snapCoveStartButton_->setToolTip(running
                                             ? snapCoveText(QStringLiteral("longshot.bar.stop"),
                                                            QStringLiteral("停止滚动（空格）"))
                                             : snapCoveText(QStringLiteral("longshot.bar.start"),
                                                            QStringLiteral("开始滚动（空格）")));
    }
}

void SnapCoveLongShotBar::setProgress(int width, int height, int frameCount)
{
    if (snapCoveStatusLabel_)
    {
        if (height <= 0)
        {
            snapCoveStatusLabel_->setText(
                snapCoveText(QStringLiteral("longshot.bar.idle"), QStringLiteral("等待开始")));
        }
        else
        {
            snapCoveStatusLabel_->setText(
                QStringLiteral("%1 × %2 · %3")
                    .arg(width)
                    .arg(height)
                    .arg(
                        snapCoveText(QStringLiteral("longshot.bar.frames"), QStringLiteral("%1 帧"))
                            .arg(frameCount)));
        }
    }
    const bool hasContent = height > 0;
    for (QToolButton* button : {snapCoveCopyButton_, snapCoveSaveButton_, snapCoveEditButton_})
    {
        if (button)
        {
            button->setEnabled(hasContent);
        }
    }
    adjustSize();
}

void SnapCoveLongShotBar::setStatusText(const QString& text)
{
    if (snapCoveStatusLabel_ && !text.isEmpty())
    {
        snapCoveStatusLabel_->setText(text);
        adjustSize();
    }
}

void SnapCoveLongShotBar::snapCoveAttachTo(const QRect& selectionDip, const QRect& availableDip)
{
    adjustSize();
    const QSize barSize = size();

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

    const int gap = snapCoveBarGap + 4;
    const int centerX = selectionDip.center().x() - barSize.width() / 2;
    const int centerY = selectionDip.center().y() - barSize.height() / 2;
    QVector<QPoint> candidates;
    candidates.append(QPoint(centerX, selectionDip.bottom() + 1 + gap));
    candidates.append(QPoint(centerX, selectionDip.top() - gap - barSize.height()));
    candidates.append(QPoint(selectionDip.right() + 1 + gap, centerY));
    candidates.append(QPoint(selectionDip.left() - gap - barSize.width(), centerY));

    QPoint chosen = candidates.first();
    bool placed = false;
    for (const QPoint& candidate : candidates)
    {
        const QRect rect(candidate, barSize);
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
        chosen = QPoint(selectionDip.center().x() - barSize.width() / 2,
                        selectionDip.bottom() + 1 + gap);
    }
    if (!available.isEmpty())
    {
        chosen.setX(
            std::clamp(chosen.x(), available.left() + 4,
                       std::max(available.left() + 4, available.right() - barSize.width() - 4)));
        chosen.setY(
            std::clamp(chosen.y(), available.top() + 4,
                       std::max(available.top() + 4, available.bottom() - barSize.height() - 4)));
    }
    move(chosen);
}

void SnapCoveLongShotBar::paintEvent(QPaintEvent*)
{
    const SnapCoveLongShotTheme theme = snapCoveThemeFor(this);
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing, true);

    const QRectF card(0.5, 0.5, width() - 1.0, height() - 1.0);
    QPainterPath path;
    path.addRoundedRect(card, 8.0, 8.0);
    painter.fillPath(path, theme.background);
    painter.setPen(QPen(theme.border, 1.0));
    painter.drawPath(path);
}

void SnapCoveLongShotBar::keyPressEvent(QKeyEvent* event)
{
    if (event->key() == Qt::Key_Space)
    {
        emit startStopRequested();
        event->accept();
        return;
    }
    if (event->key() == Qt::Key_Escape)
    {
        emit cancelRequested();
        event->accept();
        return;
    }
    QWidget::keyPressEvent(event);
}

void SnapCoveLongShotBar::changeEvent(QEvent* event)
{
    QWidget::changeEvent(event);
    if (event->type() == QEvent::PaletteChange || event->type() == QEvent::StyleChange)
    {
        snapCoveRefreshIcons();
    }
}

SnapCoveLongShotFrame::SnapCoveLongShotFrame(const QRect& selectionDip, QWidget* parent)
    : QWidget(parent), snapCoveSelectionDip_(selectionDip)
{
    setWindowFlags(Qt::Tool | Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint |
                   Qt::WindowDoesNotAcceptFocus | Qt::WindowTransparentForInput |
                   Qt::NoDropShadowWindowHint);
    setAttribute(Qt::WA_ShowWithoutActivating, true);
    setAttribute(Qt::WA_TransparentForMouseEvents, true);
    setAttribute(Qt::WA_NoSystemBackground, true);
    setFocusPolicy(Qt::NoFocus);
    if (!selectionDip.isEmpty())
    {
        setGeometry(selectionDip.adjusted(-snapCoveFrameBorder, -snapCoveFrameBorder,
                                          snapCoveFrameBorder, snapCoveFrameBorder));
    }
}

SnapCoveLongShotFrame::~SnapCoveLongShotFrame() = default;

void SnapCoveLongShotFrame::snapCoveApplyHollowRegion()
{
#if defined(Q_OS_WIN)
    const HWND hwnd = reinterpret_cast<HWND>(winId());
    if (!hwnd)
    {
        return;
    }
    RECT client{};
    if (!GetClientRect(hwnd, &client))
    {
        return;
    }
    const int outerWidth = int(client.right - client.left);
    const int outerHeight = int(client.bottom - client.top);
    if (outerWidth <= 0 || outerHeight <= 0)
    {
        return;
    }
    const qreal dpr = devicePixelRatioF() > 0.0 ? devicePixelRatioF() : 1.0;
    const int holeInset =
        std::max(1, int(std::lround(double(snapCoveFrameBorder) * double(dpr))));
    const int innerWidth = outerWidth - holeInset * 2;
    const int innerHeight = outerHeight - holeInset * 2;
    if (innerWidth <= 0 || innerHeight <= 0)
    {
        SetWindowRgn(hwnd, nullptr, TRUE);
        return;
    }
    HRGN outer = CreateRectRgn(0, 0, outerWidth, outerHeight);
    HRGN inner =
        CreateRectRgn(holeInset, holeInset, holeInset + innerWidth, holeInset + innerHeight);
    if (!outer || !inner)
    {
        if (outer)
        {
            DeleteObject(outer);
        }
        if (inner)
        {
            DeleteObject(inner);
        }
        return;
    }
    CombineRgn(outer, outer, inner, RGN_DIFF);
    DeleteObject(inner);
    if (!SetWindowRgn(hwnd, outer, TRUE))
    {
        DeleteObject(outer);
    }
#else
    const int outerWidth = width();
    const int outerHeight = height();
    if (outerWidth <= 0 || outerHeight <= 0)
    {
        return;
    }
    const int holeInset = snapCoveFrameBorder;
    const int innerWidth = outerWidth - holeInset * 2;
    const int innerHeight = outerHeight - holeInset * 2;
    if (innerWidth <= 0 || innerHeight <= 0)
    {
        clearMask();
        return;
    }
    QRegion region(0, 0, outerWidth, outerHeight);
    region -= QRegion(holeInset, holeInset, innerWidth, innerHeight);
    setMask(region);
#endif
}

void SnapCoveLongShotFrame::showEvent(QShowEvent* event)
{
    QWidget::showEvent(event);
    snapCoveApplyHollowRegion();
}

void SnapCoveLongShotFrame::resizeEvent(QResizeEvent* event)
{
    QWidget::resizeEvent(event);
    snapCoveApplyHollowRegion();
}

void SnapCoveLongShotFrame::snapCoveSetSelectionDip(const QRect& selectionDip)
{
    snapCoveSelectionDip_ = selectionDip;
    if (selectionDip.isEmpty())
    {
        return;
    }
    const QRect outer = selectionDip.adjusted(-snapCoveFrameBorder, -snapCoveFrameBorder,
                                              snapCoveFrameBorder, snapCoveFrameBorder);
    setGeometry(outer);
    snapCoveApplyHollowRegion();
    update();
}

void SnapCoveLongShotFrame::paintEvent(QPaintEvent*)
{
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing, false);
    painter.fillRect(rect(), QColor(59, 130, 246));
}

void SnapCoveLongShotFrame::keyPressEvent(QKeyEvent* event)
{
    if (event->key() == Qt::Key_Escape)
    {
        emit cancelRequested();
        event->accept();
        return;
    }
    QWidget::keyPressEvent(event);
}

void SnapCoveLongShotFrame::mousePressEvent(QMouseEvent* event)
{
    if (event->button() == Qt::RightButton)
    {
        emit cancelRequested();
        event->accept();
        return;
    }
    QWidget::mousePressEvent(event);
}

}
