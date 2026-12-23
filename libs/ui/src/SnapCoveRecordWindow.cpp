// @Author      ：幸运锦鲤
// @Time        : 2026-11-17
// @version     : C++
// @Update time : 2026-12-23
// @Description : 录屏控制窗口实现

#include <snapcove/SnapCoveRecordWindow.h>

#include <snapcove/SnapCoveAnnotationIcons.h>
#include <snapcove/SnapCoveFloatingBar.h>
#include <snapcove/SnapCoveTranslationInterface.h>
#include <snapcove/SnapCoveUiTheme.h>
#include <snapcove/SnapCoveWindowLevel.h>

#include <QAbstractItemView>
#include <QApplication>
#include <QComboBox>
#include <QCursor>
#include <QEvent>
#include <QFontMetrics>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QHideEvent>
#include <QKeyEvent>
#include <QLabel>
#include <QListView>
#include <QMouseEvent>
#include <QPainter>
#include <QScreen>
#include <QShowEvent>
#include <QStringList>
#include <QStyledItemDelegate>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>

#include <algorithm>
#include <functional>

namespace snapcove
{

namespace
{

constexpr int snapCoveBarGap = 10;
constexpr int snapCoveToolButtonSize = 32;
constexpr int snapCoveToolIconSize = 20;
constexpr int snapCoveComboHeight = 26;
constexpr int snapCoveComboFontSize = 11;
constexpr int snapCoveComboInnerHeight = snapCoveComboHeight - 8;
constexpr int snapCoveGripWidth = 16;

QRect snapCoveUsableArea()
{
    QRect area;
    const QList<QScreen*> screens = QGuiApplication::screens();
    for (const QScreen* screen : screens)
    {
        if (!screen)
        {
            continue;
        }
        const QRect available = screen->availableGeometry();
        if (available.isEmpty())
        {
            continue;
        }
        area = area.isNull() ? available : area.united(available);
    }
    if (area.isNull())
    {
        if (const QScreen* primary = QGuiApplication::primaryScreen())
        {
            area = primary->availableGeometry();
        }
    }
    return area;
}

QRect snapCoveAvailableForRect(const QRect& rect)
{
    const QList<QScreen*> screens = QGuiApplication::screens();
    for (const QScreen* screen : screens)
    {
        if (!screen)
        {
            continue;
        }
        const QRect available = screen->availableGeometry();
        if (!available.isEmpty() && available.contains(rect))
        {
            return available;
        }
    }

    QRect best;
    qint64 bestOverlap = -1;
    for (const QScreen* screen : screens)
    {
        if (!screen)
        {
            continue;
        }
        const QRect available = screen->availableGeometry();
        if (available.isEmpty())
        {
            continue;
        }
        const QRect overlap = available.intersected(rect);
        const qint64 area = qint64(overlap.width()) * qint64(overlap.height());
        if (area > bestOverlap)
        {
            bestOverlap = area;
            best = available;
        }
    }
    return best.isNull() ? snapCoveUsableArea() : best;
}

class SnapCoveRecordDragGrip final : public QToolButton
{
  public:
    explicit SnapCoveRecordDragGrip(QWidget* parent) : QToolButton(parent)
    {
        setAutoRaise(true);
        setCursor(Qt::SizeAllCursor);
        setFocusPolicy(Qt::NoFocus);
        setToolButtonStyle(Qt::ToolButtonIconOnly);
        setFixedSize(snapCoveGripWidth, snapCoveToolButtonSize);
        setIconSize(QSize(14, snapCoveToolIconSize));
    }

    std::function<void(const QPoint&)> onPressed;
    std::function<void(const QPoint&)> onMoved;
    std::function<void()> onReleased;

  protected:
    void mousePressEvent(QMouseEvent* event) override
    {
        if (event->button() != Qt::LeftButton)
        {
            QToolButton::mousePressEvent(event);
            return;
        }
        if (onPressed)
        {
            onPressed(event->globalPosition().toPoint());
        }
        event->accept();
    }

    void mouseMoveEvent(QMouseEvent* event) override
    {
        if ((event->buttons() & Qt::LeftButton) && onMoved)
        {
            onMoved(event->globalPosition().toPoint());
            event->accept();
            return;
        }
        QToolButton::mouseMoveEvent(event);
    }

    void mouseReleaseEvent(QMouseEvent* event) override
    {
        if (event->button() == Qt::LeftButton && onReleased)
        {
            onReleased();
            event->accept();
            return;
        }
        QToolButton::mouseReleaseEvent(event);
    }
};

SnapCoveUiTheme snapCoveRecordTheme(const QWidget* widget)
{
    if (QCoreApplication::instance())
    {
        return snapCoveUiThemeFor(QApplication::palette());
    }
    return snapCoveUiThemeFor(widget->palette());
}

QString snapCoveRecordText(SnapCoveTranslationInterface* translation, const QString& key,
                           const QString& fallback)
{
    if (!translation)
    {
        return fallback;
    }
    const QString translated = translation->text(key);
    return translated == key ? fallback : translated;
}

class SnapCoveComboDelegate final : public QStyledItemDelegate
{
  public:
    explicit SnapCoveComboDelegate(QAbstractItemView* view)
        : QStyledItemDelegate(view), snapCoveView_(view)
    {
    }

    void snapCoveSetColors(const QColor& accent, const QColor& accentText, const QColor& text,
                           const QColor& hover)
    {
        snapCoveAccent_ = accent;
        snapCoveAccentText_ = accentText;
        snapCoveText_ = text;
        snapCoveHover_ = hover;
    }

    void paint(QPainter* painter, const QStyleOptionViewItem& option,
               const QModelIndex& index) const override
    {
        painter->save();
        painter->setRenderHint(QPainter::Antialiasing, true);
        const int currentRow = snapCoveView_ ? snapCoveView_->currentIndex().row() : -1;
        const bool current = index.row() == currentRow;
        const bool hovered = (option.state & QStyle::State_MouseOver) != 0;
        const QRectF rect = QRectF(option.rect).adjusted(0.5, 1.0, -0.5, -1.0);
        if (current || hovered)
        {
            painter->setPen(Qt::NoPen);
            painter->setBrush(current ? snapCoveAccent_ : snapCoveHover_);
            painter->drawRoundedRect(rect, 7.0, 7.0);
        }
        painter->setPen(current ? snapCoveAccentText_ : snapCoveText_);
        const QRectF textRect = rect.adjusted(12.0, 0.0, -12.0, 0.0);
        const QString label = option.fontMetrics.elidedText(index.data(Qt::DisplayRole).toString(),
                                                            Qt::ElideRight, int(textRect.width()));
        painter->drawText(textRect, Qt::AlignVCenter | Qt::AlignLeft, label);
        painter->restore();
    }

    QSize sizeHint(const QStyleOptionViewItem& option, const QModelIndex& index) const override
    {
        QSize size = QStyledItemDelegate::sizeHint(option, index);
        size.setHeight(qMax(size.height(), 30));
        return size;
    }

  private:
    QAbstractItemView* snapCoveView_ = nullptr;
    QColor snapCoveAccent_;
    QColor snapCoveAccentText_;
    QColor snapCoveText_;
    QColor snapCoveHover_;
};

class SnapCoveComboPopup final : public QFrame
{
  public:
    explicit SnapCoveComboPopup(QComboBox* combo)
        : QFrame(combo, Qt::Popup | Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint |
                            Qt::NoDropShadowWindowHint),
          snapCoveCombo_(combo)
    {
        setObjectName(QStringLiteral("snapCoveComboPopup"));
        setAttribute(Qt::WA_TranslucentBackground, true);
        auto* layout = new QVBoxLayout(this);
        layout->setContentsMargins(
            snapCoveFloatingBarPadding, snapCoveFloatingBarPadding, snapCoveFloatingBarPadding,
            snapCoveFloatingBarPadding + int(snapCoveFloatingBarShadowBottom));
        layout->setSpacing(2);

        snapCoveTitle_ = new QLabel(this);
        snapCoveTitle_->setObjectName(QStringLiteral("snapCoveComboPopupTitle"));
        layout->addWidget(snapCoveTitle_);

        snapCoveList_ = new QListView(this);
        snapCoveList_->setFrameShape(QFrame::NoFrame);
        snapCoveList_->setEditTriggers(QAbstractItemView::NoEditTriggers);
        snapCoveList_->setSelectionMode(QAbstractItemView::SingleSelection);
        snapCoveList_->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        snapCoveList_->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        snapCoveList_->setUniformItemSizes(true);
        snapCoveList_->setMouseTracking(true);
        snapCoveList_->viewport()->setMouseTracking(true);
        snapCoveDelegate_ = new SnapCoveComboDelegate(snapCoveList_);
        snapCoveList_->setItemDelegate(snapCoveDelegate_);
        layout->addWidget(snapCoveList_);
        setFocusPolicy(Qt::StrongFocus);

        connect(snapCoveList_, &QListView::clicked, this,
                [this](const QModelIndex& index) { snapCoveActivate(index.row()); });
        connect(snapCoveList_, &QListView::entered, this,
                [this](const QModelIndex& index) { snapCoveList_->setCurrentIndex(index); });

        snapCoveDismissTimer_ = new QTimer(this);
        snapCoveDismissTimer_->setInterval(100);
        connect(snapCoveDismissTimer_, &QTimer::timeout, this,
                [this]()
                {
                    if (snapCoveContains(snapCoveList_) || snapCoveContains(snapCoveCombo_) ||
                        snapCoveContains(snapCoveTitle_))
                    {
                        snapCoveMissed_ = 0;
                        return;
                    }
                    if (++snapCoveMissed_ >= 2)
                    {
                        snapCoveMissed_ = 0;
                        hide();
                    }
                });
    }

    void snapCoveSetTheme(const SnapCoveUiTheme& theme)
    {
        setStyleSheet(
            QStringLiteral("QFrame#snapCoveComboPopup { background: transparent; }"
                           "QListView { background: transparent; border: 0px; padding: 0px;"
                           " margin: 0px; outline: none; font-size: %2px; }"
                           "QLabel#snapCoveComboPopupTitle { background: transparent;"
                           " color: %1; padding: 2px 10px 2px 10px; font-size: 11px; }")
                .arg(theme.muted.name())
                .arg(snapCoveComboFontSize));
        snapCoveTheme_ = theme;
        snapCoveAccent_ = theme.accent;
        snapCoveAccentText_ = QColor(0xff, 0xff, 0xff);
        snapCoveText_ = theme.text;
        snapCoveHover_ = theme.hover;
        update();
    }

    void snapCoveOpen(QComboBox* combo, const QString& title)
    {
        snapCoveTitle_->setText(title);
        snapCoveTitle_->setVisible(!title.isEmpty());
        snapCoveList_->setModel(combo->model());
        snapCoveList_->setModelColumn(combo->modelColumn());
        const int current = combo->currentIndex();
        const QModelIndex currentIndex = combo->model()->index(current, combo->modelColumn());
        snapCoveList_->setCurrentIndex(currentIndex);
        snapCoveDelegate_->snapCoveSetColors(snapCoveAccent_, snapCoveAccentText_, snapCoveText_,
                                             snapCoveHover_);

        const QRect comboRect(combo->mapToGlobal(QPoint(0, 0)), combo->size());
        constexpr int rowHeight = 30;
        constexpr int verticalMargins =
            snapCoveFloatingBarPadding * 2 + int(snapCoveFloatingBarShadowBottom) + 2;
        const int rows = qBound(1, combo->count(), 8);
        const int titleHeight =
            snapCoveTitle_->isVisible() ? snapCoveTitle_->sizeHint().height() + 2 : 0;
        const int width = qMax(combo->width(), 112) + 12;
        const int listHeight = rows * rowHeight;
        const int height = listHeight + titleHeight + verticalMargins;
        snapCoveList_->setFixedHeight(listHeight);
        resize(width, height);

        int x = comboRect.x();
        int y = comboRect.y() + comboRect.height();
        if (const QScreen* screen = QGuiApplication::screenAt(comboRect.center()))
        {
            const QRect available = screen->availableGeometry();
            if (y + height > available.bottom())
            {
                const int above = comboRect.y() - height;
                if (above >= available.top())
                {
                    y = above;
                }
            }
            x = std::clamp(x, available.left(), available.right() - width + 1);
            y = std::min(y, available.bottom() - height + 1);
            y = std::max(y, available.top());
        }
        move(x, y);
        show();
        raise();
        snapcove::setWindowTopmost(quintptr(winId()), true);
    }

  protected:
    void showEvent(QShowEvent* event) override
    {
        QFrame::showEvent(event);
        snapCoveMissed_ = 0;
        snapCoveDismissTimer_->start();
        if (qApp)
        {
            qApp->installEventFilter(this);
        }
        setFocus(Qt::PopupFocusReason);
    }

    void hideEvent(QHideEvent* event) override
    {
        snapCoveDismissTimer_->stop();
        if (qApp)
        {
            qApp->removeEventFilter(this);
        }
        QFrame::hideEvent(event);
    }

    bool eventFilter(QObject* watched, QEvent* event) override
    {
        if (!isVisible())
        {
            return QFrame::eventFilter(watched, event);
        }
        if (event->type() == QEvent::MouseButtonPress)
        {
            auto* mouse = static_cast<QMouseEvent*>(event);
            if (mouse->button() == Qt::LeftButton)
            {
                const QPoint global = mouse->globalPosition().toPoint();
                const QRect selfRect(mapToGlobal(QPoint(0, 0)), size());
                const QRect comboRect(snapCoveCombo_->mapToGlobal(QPoint(0, 0)),
                                      snapCoveCombo_->size());
                if (!selfRect.contains(global) && !comboRect.contains(global))
                {
                    hide();
                }
            }
        }
        return QFrame::eventFilter(watched, event);
    }

    void keyPressEvent(QKeyEvent* event) override
    {
        if (event->key() == Qt::Key_Escape)
        {
            hide();
            event->accept();
            return;
        }
        if (event->key() == Qt::Key_Down || event->key() == Qt::Key_Up)
        {
            int row = snapCoveList_->currentIndex().row();
            row += event->key() == Qt::Key_Down ? 1 : -1;
            row = std::clamp(row, 0, std::max(0, snapCoveCombo_->count() - 1));
            const QModelIndex index = snapCoveCombo_->model()->index(row, 0);
            snapCoveList_->setCurrentIndex(index);
            snapCoveList_->scrollTo(index);
            event->accept();
            return;
        }
        if (event->key() == Qt::Key_Return || event->key() == Qt::Key_Enter ||
            event->key() == Qt::Key_Space)
        {
            snapCoveActivate(snapCoveList_->currentIndex().row());
            event->accept();
            return;
        }
        QFrame::keyPressEvent(event);
    }

    void paintEvent(QPaintEvent* event) override
    {
        Q_UNUSED(event);
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing, true);
        snapCovePaintFloatingBar(painter, QRectF(rect()), snapCoveTheme_.surface,
                                 snapCoveTheme_.border, QColor(0, 0, 0, 0),
                                 snapCoveFloatingBarRadius, snapCoveFloatingBarShadowBottom,
                                 snapCoveFloatingBarShadowOffset);
    }

  private:
    bool snapCoveContains(const QWidget* widget) const
    {
        if (!widget || !widget->isVisible())
        {
            return false;
        }
        const QRect rect(widget->mapToGlobal(QPoint(0, 0)), widget->size());
        return rect.contains(QCursor::pos());
    }

    void snapCoveActivate(int row)
    {
        if (snapCoveCombo_ && row >= 0)
        {
            snapCoveCombo_->setCurrentIndex(row);
        }
        hide();
    }

    QComboBox* snapCoveCombo_ = nullptr;
    QLabel* snapCoveTitle_ = nullptr;
    QListView* snapCoveList_ = nullptr;
    SnapCoveComboDelegate* snapCoveDelegate_ = nullptr;
    QTimer* snapCoveDismissTimer_ = nullptr;
    int snapCoveMissed_ = 0;
    SnapCoveUiTheme snapCoveTheme_;
    QColor snapCoveAccent_;
    QColor snapCoveAccentText_;
    QColor snapCoveText_;
    QColor snapCoveHover_;
};

class SnapCoveRecordComboBox final : public QComboBox
{
  public:
    using QComboBox::QComboBox;

    void snapCoveSetPopupTitle(const QString& title)
    {
        snapCovePopupTitle_ = title;
    }

    void snapCoveSetPopupTheme(const SnapCoveUiTheme& theme)
    {
        snapCovePopupTheme_ = theme;
    }

    void showPopup() override
    {
        if (!snapCovePopup_)
        {
            snapCovePopup_ = new SnapCoveComboPopup(this);
        }
        snapCovePopup_->snapCoveSetTheme(snapCovePopupTheme_);
        snapCovePopup_->snapCoveOpen(this, snapCovePopupTitle_);
    }

    void hidePopup() override
    {
        if (snapCovePopup_)
        {
            snapCovePopup_->hide();
        }
    }

    void hideEvent(QHideEvent* event) override
    {
        hidePopup();
        QComboBox::hideEvent(event);
    }

  protected:
    void mousePressEvent(QMouseEvent* event) override
    {
        if (event->button() == Qt::LeftButton)
        {
            if (snapCovePopup_ && snapCovePopup_->isVisible())
            {
                snapCovePopup_->hide();
            }
            else
            {
                showPopup();
            }
            event->accept();
            return;
        }
        QComboBox::mousePressEvent(event);
    }

    void mouseReleaseEvent(QMouseEvent* event) override
    {
        if (event->button() == Qt::LeftButton)
        {
            event->accept();
            return;
        }
        QComboBox::mouseReleaseEvent(event);
    }

  private:
    QString snapCovePopupTitle_;
    SnapCoveUiTheme snapCovePopupTheme_;
    SnapCoveComboPopup* snapCovePopup_ = nullptr;
};

int snapCoveComboFitWidth(const QComboBox* combo)
{
    if (!combo)
    {
        return 0;
    }
    QFont fitFont = combo->font();
    fitFont.setPixelSize(snapCoveComboFontSize);
    const QFontMetrics metrics(fitFont);
    int widest = 0;
    for (int index = 0; index < combo->count(); ++index)
    {
        widest = qMax(widest, metrics.horizontalAdvance(combo->itemText(index)));
    }
    return widest + 22;
}

}

SnapCoveRecordWindow::SnapCoveRecordWindow(SnapCoveTranslationInterface* translation,
                                           QWidget* parent)
    : QWidget(parent, Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint |
                          Qt::WindowDoesNotAcceptFocus | Qt::Tool | Qt::NoDropShadowWindowHint),
      snapCoveTranslation_(translation)
{
    setObjectName(QStringLiteral("snapCoveRecordWindow"));
    setAttribute(Qt::WA_TranslucentBackground, true);
    setAttribute(Qt::WA_StyledBackground, false);
    setAttribute(Qt::WA_AlwaysShowToolTips, true);
    setStyleSheet(
        QStringLiteral("QWidget#snapCoveRecordWindow { background: transparent; }"
                       "QWidget#snapCoveRecordPreRecordBar { background: transparent; }"
                       "QWidget#snapCoveRecordRecordingBar { background: transparent; }"));

    snapCovePreRecordBar_ = snapCoveBuildPreRecordBar();
    snapCoveRecordingBar_ = snapCoveBuildRecordingBar();
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(snapCoveFloatingBarPadding, snapCoveFloatingBarPadding,
                               snapCoveFloatingBarPadding,
                               snapCoveFloatingBarPadding + int(snapCoveFloatingBarShadowBottom));
    layout->setSpacing(4);
    layout->addWidget(snapCovePreRecordBar_);
    layout->addWidget(snapCoveRecordingBar_);
    snapCoveRecordingBar_->hide();

    snapCoveApplyTheme();
}

SnapCoveRecordWindow::~SnapCoveRecordWindow() = default;

QToolButton* SnapCoveRecordWindow::snapCoveCreateButton(const QString& iconName,
                                                        const QString& tooltip, bool checkable)
{
    auto* button = new QToolButton(this);
    button->setAutoRaise(true);
    button->setToolTip(tooltip);
    button->setCheckable(checkable);
    button->setToolButtonStyle(Qt::ToolButtonIconOnly);
    button->setIconSize(QSize(snapCoveToolIconSize, snapCoveToolIconSize));
    button->setFixedSize(snapCoveToolButtonSize, snapCoveToolButtonSize);
    button->setCursor(Qt::PointingHandCursor);
    if (!iconName.isEmpty())
    {
        button->setProperty("snapCoveIconName", iconName);
        button->setIcon(snapCoveAnnotationIcon(iconName, snapCoveSoftIconColor(snapCoveTheme_),
                                               snapCoveToolIconSize));
        snapCoveIconButtons_.append(qMakePair(button, iconName));
    }
    return button;
}

QWidget* SnapCoveRecordWindow::snapCoveBuildPreRecordBar()
{
    auto* bar = new QWidget(this);
    bar->setObjectName(QStringLiteral("snapCoveRecordPreRecordBar"));
    auto* layout = new QHBoxLayout(bar);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(4);

    layout->addWidget(snapCoveMakeDragGrip(bar));
    layout->addSpacing(2);

    snapCoveModeCombo_ = snapCoveMakeCombo(
        {{text(QStringLiteral("record.modeNormal"), QStringLiteral("普通")), 0},
         {text(QStringLiteral("record.modeQuick"), QStringLiteral("快速")), 1}},
        text(QStringLiteral("record.modeTooltip"),
             QStringLiteral("普通录制停止后显示导出进度与结果；快速录制静默保存到默认目录")),
        text(QStringLiteral("record.modeLabel"), QStringLiteral("录制模式")), bar);
    connect(snapCoveModeCombo_, &QComboBox::currentIndexChanged, this,
            [this](int) { emit configChanged(config()); });
    layout->addWidget(snapCoveModeCombo_);

    layout->addWidget(snapCoveMakeSeparator(bar));

    snapCoveFpsCombo_ =
        snapCoveMakeCombo({{QStringLiteral("15 FPS"), 15},
                           {QStringLiteral("20 FPS"), 20},
                           {QStringLiteral("24 FPS"), 24},
                           {QStringLiteral("30 FPS"), 30},
                           {QStringLiteral("60 FPS"), 60}},
                          text(QStringLiteral("record.fpsTooltip"), QStringLiteral("录制帧率")),
                          text(QStringLiteral("record.fpsLabel"), QStringLiteral("录制帧率")), bar);
    snapCoveFpsCombo_->setCurrentIndex(snapCoveFpsCombo_->findData(30));
    connect(snapCoveFpsCombo_, &QComboBox::currentIndexChanged, this,
            [this](int) { emit configChanged(config()); });
    layout->addWidget(snapCoveFpsCombo_);

    snapCoveDelayCombo_ = snapCoveMakeCombo(
        {{text(QStringLiteral("record.delayNone"), QStringLiteral("无")), 0},
         {QStringLiteral("-1s"), 1},
         {QStringLiteral("-2s"), 2},
         {QStringLiteral("-3s"), 3},
         {QStringLiteral("-5s"), 5},
         {QStringLiteral("-10s"), 10}},
        text(QStringLiteral("record.delayTooltip"), QStringLiteral("录制前倒计时（秒）")),
        text(QStringLiteral("record.delayTitle"), QStringLiteral("录制延迟")), bar);
    connect(snapCoveDelayCombo_, &QComboBox::currentIndexChanged, this,
            [this](int) { emit configChanged(config()); });
    layout->addWidget(snapCoveDelayCombo_);

    snapCoveFormatCombo_ = snapCoveMakeCombo(
        {{text(QStringLiteral("record.formatGif"), QStringLiteral("GIF")), 0},
         {text(QStringLiteral("record.formatMp4"), QStringLiteral("MP4")), 1}},
        text(QStringLiteral("record.formatTooltip"), QStringLiteral("导出格式")),
        text(QStringLiteral("record.formatLabel"), QStringLiteral("导出格式")), bar);
    snapCoveFormatCombo_->setObjectName(QStringLiteral("snapCoveRecordFormat"));
    snapCoveFormatCombo_->setCurrentIndex(1);
    connect(snapCoveFormatCombo_, &QComboBox::currentIndexChanged, this,
            [this](int)
            {
                snapCoveUpdateFormatControls();
                emit configChanged(config());
            });
    layout->addWidget(snapCoveFormatCombo_);

    snapCoveQualityCombo_ = snapCoveMakeCombo(
        {{text(QStringLiteral("record.quality1"), QStringLiteral("低")), 1},
         {text(QStringLiteral("record.quality2"), QStringLiteral("较低")), 2},
         {text(QStringLiteral("record.quality3"), QStringLiteral("中等")), 3},
         {text(QStringLiteral("record.quality4"), QStringLiteral("较高")), 4},
         {text(QStringLiteral("record.quality5"), QStringLiteral("高")), 5}},
        text(QStringLiteral("record.qualityTooltip"),
             QStringLiteral("导出画质：越高越清晰，文件越大")),
        text(QStringLiteral("record.qualityTitle"), QStringLiteral("录制画质")), bar);
    snapCoveQualityCombo_->setCurrentIndex(snapCoveQualityCombo_->findData(3));
    connect(snapCoveQualityCombo_, &QComboBox::currentIndexChanged, this,
            [this](int) { emit configChanged(config()); });
    layout->addWidget(snapCoveQualityCombo_);

    layout->addWidget(snapCoveMakeSeparator(bar));

    snapCoveMouseButton_ = snapCoveCreateButton(
        QStringLiteral("recordMouse"),
        text(QStringLiteral("record.mouse"), QStringLiteral("录制鼠标")), true);
    snapCoveMouseButton_->setChecked(true);
    connect(snapCoveMouseButton_, &QToolButton::clicked, this,
            [this](bool) { emit configChanged(config()); });
    layout->addWidget(snapCoveMouseButton_);

    snapCoveKeyboardButton_ = snapCoveCreateButton(
        QStringLiteral("recordKeyboard"),
        text(QStringLiteral("record.keyboard"), QStringLiteral("录制键盘")), true);
    connect(snapCoveKeyboardButton_, &QToolButton::clicked, this,
            [this](bool) { emit configChanged(config()); });
    layout->addWidget(snapCoveKeyboardButton_);

    snapCoveSystemAudioButton_ = snapCoveCreateButton(
        QStringLiteral("recordAudio"),
        text(QStringLiteral("record.systemAudio"), QStringLiteral("系统声音")), true);
    snapCoveSystemAudioButton_->setObjectName(QStringLiteral("snapCoveRecordSystemAudio"));
    connect(snapCoveSystemAudioButton_, &QToolButton::clicked, this,
            [this](bool) { emit configChanged(config()); });
    layout->addWidget(snapCoveSystemAudioButton_);

    snapCoveMicButton_ = snapCoveCreateButton(
        QStringLiteral("recordMic"),
        text(QStringLiteral("record.microphone"), QStringLiteral("麦克风")), true);
    snapCoveMicButton_->setObjectName(QStringLiteral("snapCoveRecordMicrophone"));
    connect(snapCoveMicButton_, &QToolButton::clicked, this,
            [this](bool) { emit configChanged(config()); });
    layout->addWidget(snapCoveMicButton_);

    snapCoveCameraButton_ =
        snapCoveCreateButton(QStringLiteral("recordCamera"),
                             text(QStringLiteral("record.camera"), QStringLiteral("摄像头")), true);
    snapCoveCameraButton_->setObjectName(QStringLiteral("snapCoveRecordCamera"));
    connect(snapCoveCameraButton_, &QToolButton::clicked, this,
            [this](bool) { emit configChanged(config()); });
    layout->addWidget(snapCoveCameraButton_);

    layout->addStretch(1);

    snapCoveCountdownLabel_ = new QLabel(bar);
    snapCoveCountdownLabel_->setAlignment(Qt::AlignCenter);
    snapCoveCountdownLabel_->hide();
    layout->addWidget(snapCoveCountdownLabel_);

    snapCoveRecordButton_ = snapCoveCreateButton(
        QStringLiteral("recordPlay"),
        text(QStringLiteral("record.start"), QStringLiteral("开始录制")), false);
    snapCoveRecordButton_->setProperty("snapCoveRecordPrimary", true);
    connect(snapCoveRecordButton_, &QToolButton::clicked, this,
            &SnapCoveRecordWindow::recordStartRequested);
    layout->addWidget(snapCoveRecordButton_);

    auto* cancelButton = snapCoveCreateButton(
        QStringLiteral("close"),
        text(QStringLiteral("record.cancel"), QStringLiteral("取消（Esc）")), false);
    connect(cancelButton, &QToolButton::clicked, this, &SnapCoveRecordWindow::cancelRequested);
    layout->addWidget(cancelButton);

    return bar;
}

QWidget* SnapCoveRecordWindow::snapCoveBuildRecordingBar()
{
    auto* bar = new QWidget(this);
    bar->setObjectName(QStringLiteral("snapCoveRecordRecordingBar"));
    auto* layout = new QHBoxLayout(bar);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(6);

    layout->addWidget(snapCoveMakeDragGrip(bar));
    layout->addSpacing(2);

    snapCoveLiveDot_ = new QLabel(bar);
    snapCoveLiveDot_->setFixedSize(12, 12);
    snapCoveLiveDot_->setAlignment(Qt::AlignCenter);
    layout->addWidget(snapCoveLiveDot_);

    snapCovePauseButton_ =
        snapCoveCreateButton(QStringLiteral("recordPause"),
                             text(QStringLiteral("record.pause"), QStringLiteral("暂停")), false);
    connect(snapCovePauseButton_, &QToolButton::clicked, this,
            [this]
            {
                snapCovePaused_ = !snapCovePaused_;
                setPaused(snapCovePaused_);
                emit pauseToggled(snapCovePaused_);
            });
    layout->addWidget(snapCovePauseButton_);

    snapCoveTimeLabel_ = new QLabel(QStringLiteral("00:00"), bar);
    layout->addWidget(snapCoveTimeLabel_);

    snapCoveFpsLabel_ = new QLabel(QStringLiteral("30 FPS"), bar);
    layout->addWidget(snapCoveFpsLabel_);

    snapCoveTrackWarningLabel_ = new QLabel(bar);
    snapCoveTrackWarningLabel_->setObjectName(QStringLiteral("snapCoveRecordTrackWarning"));
    snapCoveTrackWarningLabel_->setMaximumWidth(260);
    snapCoveTrackWarningLabel_->setWordWrap(false);
    snapCoveTrackWarningLabel_->hide();
    layout->addWidget(snapCoveTrackWarningLabel_);

    layout->addStretch(1);

    snapCoveStopButton_ =
        snapCoveCreateButton(QStringLiteral("recordStop"),
                             text(QStringLiteral("record.stop"), QStringLiteral("停止")), false);
    snapCoveStopButton_->setProperty("snapCoveRecordPrimary", true);
    connect(snapCoveStopButton_, &QToolButton::clicked, this, &SnapCoveRecordWindow::stopRequested);
    layout->addWidget(snapCoveStopButton_);

    return bar;
}

QComboBox* SnapCoveRecordWindow::snapCoveMakeCombo(const QVector<QPair<QString, int>>& items,
                                                   const QString& tooltip,
                                                   const QString& popupTitle, QWidget* parent)
{
    auto* combo = new SnapCoveRecordComboBox(parent);
    for (const auto& item : items)
    {
        combo->addItem(item.first, item.second);
    }
    combo->setToolTip(tooltip);
    combo->setCursor(Qt::PointingHandCursor);
    combo->setSizeAdjustPolicy(QComboBox::AdjustToContents);
    combo->setFixedHeight(snapCoveComboHeight);
    combo->snapCoveSetPopupTitle(popupTitle);
    return combo;
}

QWidget* SnapCoveRecordWindow::snapCoveMakeSeparator(QWidget* parent)
{
    auto* separator = new QWidget(parent);
    separator->setFixedWidth(1);
    separator->setAttribute(Qt::WA_TransparentForMouseEvents, true);
    snapCoveSeparators_.append(separator);
    return separator;
}

QToolButton* SnapCoveRecordWindow::snapCoveMakeDragGrip(QWidget* parent)
{
    auto* grip = new SnapCoveRecordDragGrip(parent);
    grip->setToolTip(text(QStringLiteral("record.dragHandle"), QStringLiteral("拖动移动录制区域")));
    grip->setIcon(snapCoveAnnotationIcon(QStringLiteral("dragHandle"),
                                         snapCoveSoftIconColor(snapCoveTheme_), 16));
    grip->onPressed = [this](const QPoint& global) { snapCoveBeginToolbarDrag(global); };
    grip->onMoved = [this](const QPoint& global) { snapCoveContinueToolbarDrag(global); };
    grip->onReleased = [this] { snapCoveEndToolbarDrag(); };
    snapCoveGripButtons_.append(grip);
    return grip;
}

void SnapCoveRecordWindow::snapCoveShowBar(QWidget* bar)
{
    snapCovePreRecordBar_->setVisible(bar == snapCovePreRecordBar_);
    snapCoveRecordingBar_->setVisible(bar == snapCoveRecordingBar_);
    adjustSize();
    snapCoveClampToScreen(snapCoveSelectionDip_, snapCoveAvailableDip_);
    snapCoveRaiseTopmost();
}

void SnapCoveRecordWindow::snapCoveUpdateFormatControls()
{
    const bool gif = snapCoveFormatCombo_ && snapCoveFormatCombo_->currentIndex() == 0;
    const QString gifTip = text(QStringLiteral("record.gifUnsupportedControls"),
                                QStringLiteral("GIF 不支持音频与摄像头"));
    const auto update = [&](QToolButton* button, const QString& tooltip)
    {
        if (!button)
        {
            return;
        }
        button->setVisible(!gif);
        button->setEnabled(!gif);
        button->setToolTip(gif ? gifTip : tooltip);
    };
    update(snapCoveSystemAudioButton_,
           text(QStringLiteral("record.systemAudio"), QStringLiteral("系统声音")));
    update(snapCoveMicButton_, text(QStringLiteral("record.microphone"), QStringLiteral("麦克风")));
    update(snapCoveCameraButton_, text(QStringLiteral("record.camera"), QStringLiteral("摄像头")));
    updateGeometry();
    adjustSize();
    snapCoveClampToScreen(snapCoveSelectionDip_, snapCoveAvailableDip_);
    QTimer::singleShot(0, this, [this] { snapCoveRaiseTopmost(); });
}

void SnapCoveRecordWindow::snapCoveApplyTheme()
{
    const SnapCoveUiTheme theme = snapCoveRecordTheme(this);
    snapCoveTheme_ = theme;

    for (const auto& entry : snapCoveIconButtons_)
    {
        if (entry.first)
        {
            entry.first->setIcon(snapCoveAnnotationIcon(entry.second, snapCoveSoftIconColor(theme),
                                                        snapCoveToolIconSize));
        }
    }
    const QString gripStyle = QStringLiteral("QToolButton { background: transparent; border: none;"
                                             " border-radius: 6px; }"
                                             "QToolButton:hover { background-color: %1; }")
                                  .arg(theme.hover.name());
    for (QToolButton* grip : snapCoveGripButtons_)
    {
        if (!grip)
        {
            continue;
        }
        grip->setStyleSheet(gripStyle);
        grip->setIcon(
            snapCoveAnnotationIcon(QStringLiteral("dragHandle"), snapCoveSoftIconColor(theme), 16));
    }

    const QString primaryStyle =
        QStringLiteral("QToolButton { background: #C0392B; border: none; border-radius: 7px; }"
                       "QToolButton:hover { background: #D64535; }"
                       "QToolButton:pressed { background: #A93226; }");
    for (QToolButton* button : {snapCoveRecordButton_, snapCoveStopButton_})
    {
        if (button)
        {
            button->setStyleSheet(primaryStyle);
            const QString iconName = button->property("snapCoveIconName").toString();
            if (!iconName.isEmpty())
            {
                button->setIcon(snapCoveAnnotationIcon(iconName, QColor(255, 255, 255, 235),
                                                       snapCoveToolIconSize));
            }
        }
    }

    const QString toolStyle =
        QStringLiteral("QToolButton { background-color: transparent;"
                       " border: none; border-radius: 7px; }"
                       "QToolButton:hover { background-color: %1; }"
                       "QToolButton:pressed { background-color: %2; }"
                       "QToolButton:checked { background-color: %3; }")
            .arg(theme.hover.name(), theme.pressed.name(), theme.checked.name());
    for (const auto& entry : snapCoveIconButtons_)
    {
        if (entry.first && !entry.first->property("snapCoveRecordPrimary").toBool())
        {
            entry.first->setStyleSheet(toolStyle);
        }
    }

    const QString comboStyle =
        QStringLiteral("QComboBox { background: %1; color: %2; border: 1px solid %3;"
                       " font-size: %8px; border-radius: 13px; padding: 3px 2px 3px 8px;"
                       " min-height: %9px; max-height: %9px;"
                       " selection-background-color: %4; selection-color: %5; }"
                       "QComboBox:hover { border-color: %6; }"
                       "QComboBox::drop-down { border: none; width: 14px; }"
                       "QComboBox::down-arrow { image: none; border-left: 4px solid transparent;"
                       " border-right: 4px solid transparent; border-top: 5px solid %7;"
                       " margin: 0 2px 0 0; }"
                       "QComboBox QAbstractItemView { background: %1; color: %2;"
                       " border: 1px solid %3; border-radius: 6px; padding: 3px;"
                       " selection-background-color: %4; selection-color: %5; outline: none; }")
            .arg(theme.surface.name(), theme.text.name(), theme.border.name(),
                 theme.dark ? QColor(59, 130, 246, 60).name(QColor::HexArgb) : theme.checked.name(),
                 theme.text.name(), theme.accent.name(), theme.muted.name())
            .arg(snapCoveComboFontSize)
            .arg(snapCoveComboInnerHeight);
    for (QComboBox* combo : {snapCoveModeCombo_, snapCoveFpsCombo_, snapCoveDelayCombo_,
                             snapCoveFormatCombo_, snapCoveQualityCombo_})
    {
        if (combo)
        {
            combo->setStyleSheet(comboStyle);
            combo->setFixedWidth(snapCoveComboFitWidth(combo));
            if (auto* recordCombo = dynamic_cast<SnapCoveRecordComboBox*>(combo))
            {
                recordCombo->snapCoveSetPopupTheme(theme);
            }
        }
    }

    const QFont monoFont =
        QFont(QStringLiteral("Consolas")).resolve(QFont(QStringLiteral("Cascadia Mono")));
    if (snapCoveTimeLabel_)
    {
        QFont timeFont = monoFont;
        timeFont.setPixelSize(17);
        timeFont.setBold(true);
        snapCoveTimeLabel_->setFont(timeFont);
        snapCoveTimeLabel_->setStyleSheet(
            QStringLiteral("color: %1; background: transparent;").arg(theme.text.name()));
    }
    if (snapCoveFpsLabel_)
    {
        snapCoveFpsLabel_->setStyleSheet(QStringLiteral("color: %1; background: transparent;"
                                                        " font-size: 11px; font-weight: 600;")
                                             .arg(theme.muted.name()));
    }
    if (snapCoveTrackWarningLabel_)
    {
        snapCoveTrackWarningLabel_->setStyleSheet(
            QStringLiteral("color: %1; background: transparent;"
                           " font-size: 11px; font-weight: 600;")
                .arg(theme.dark ? QColor(255, 196, 84).name() : QColor(180, 120, 10).name()));
    }
    if (snapCoveCountdownLabel_)
    {
        QFont countdownFont = monoFont;
        countdownFont.setPixelSize(18);
        countdownFont.setBold(true);
        snapCoveCountdownLabel_->setFont(countdownFont);
        snapCoveCountdownLabel_->setStyleSheet(
            QStringLiteral("color: %1; background: transparent;")
                .arg(theme.dark ? QColor(255, 196, 84).name() : QColor(180, 120, 10).name()));
    }
    if (snapCoveLiveDot_)
    {
        snapCoveUpdateLiveDot();
    }

    for (QWidget* separator : snapCoveSeparators_)
    {
        if (separator)
        {
            separator->setStyleSheet(QStringLiteral("background: %1;").arg(theme.separator.name()));
        }
    }

    update();
}

void SnapCoveRecordWindow::snapCoveUpdateLiveDot()
{
    if (!snapCoveLiveDot_)
    {
        return;
    }
    const QColor dotColor = snapCovePaused_ ? QColor(255, 193, 7) : QColor(235, 77, 61);
    snapCoveLiveDot_->setStyleSheet(QStringLiteral("background: transparent;"));
    QPixmap dot(12, 12);
    dot.fill(Qt::transparent);
    QPainter painter(&dot);
    painter.setRenderHint(QPainter::Antialiasing, true);
    painter.setPen(Qt::NoPen);
    painter.setBrush(dotColor);
    painter.drawEllipse(QPointF(6, 6), 4.4, 4.4);
    painter.setBrush(Qt::NoBrush);
    painter.setPen(QPen(dotColor, 1.2));
    painter.drawEllipse(QPointF(6, 6), 5.4, 5.4);
    snapCoveLiveDot_->setPixmap(dot);
}

void SnapCoveRecordWindow::snapCoveRefreshIcons()
{
    snapCoveApplyTheme();
}

void SnapCoveRecordWindow::paintEvent(QPaintEvent* event)
{
    Q_UNUSED(event)
    const SnapCoveUiTheme theme = snapCoveRecordTheme(this);
    QPainter painter(this);
    snapCovePaintFloatingBar(painter, QRectF(rect()), theme.background, theme.border,
                             QColor(0, 0, 0, 0), snapCoveFloatingBarRadius,
                             snapCoveFloatingBarShadowBottom, snapCoveFloatingBarShadowOffset);
}

void SnapCoveRecordWindow::changeEvent(QEvent* event)
{
    QWidget::changeEvent(event);
    if (event->type() == QEvent::PaletteChange ||
        event->type() == QEvent::ApplicationPaletteChange || event->type() == QEvent::StyleChange)
    {
        snapCoveApplyTheme();
    }
}

SnapCoveRecordConfig SnapCoveRecordWindow::config() const
{
    SnapCoveRecordConfig config = snapCoveConfig_;
    const int fps = snapCoveFpsCombo_ ? snapCoveFpsCombo_->currentData().toInt() : 0;
    config.fps = fps > 0 ? fps : 30;
    config.delaySeconds =
        snapCoveDelayCombo_ ? std::max(0, snapCoveDelayCombo_->currentData().toInt()) : 0;
    config.recordMouse = snapCoveMouseButton_ && snapCoveMouseButton_->isChecked();
    config.recordKeyboard = snapCoveKeyboardButton_ && snapCoveKeyboardButton_->isChecked();
    config.recordSystemAudio =
        snapCoveSystemAudioButton_ && snapCoveSystemAudioButton_->isChecked();
    config.recordMicrophone = snapCoveMicButton_ && snapCoveMicButton_->isChecked();
    config.cameraEnabled = snapCoveCameraButton_ && snapCoveCameraButton_->isChecked();
    config.qualityLevel = snapCoveQualityCombo_ ? snapCoveQualityCombo_->currentData().toInt() : 3;
    if (snapCoveFormatCombo_)
    {
        config.encodeFormat = snapCoveFormatCombo_->currentIndex() == 0
                                  ? SnapCoveRecordEncodeFormat::Gif
                                  : SnapCoveRecordEncodeFormat::Mp4;
    }
    if (config.encodeFormat == SnapCoveRecordEncodeFormat::Gif)
    {
        config.recordSystemAudio = false;
        config.recordMicrophone = false;
        config.cameraEnabled = false;
    }
    return config;
}

void SnapCoveRecordWindow::setConfig(const SnapCoveRecordConfig& config)
{
    snapCoveConfig_ = config;
    const auto selectByValue = [](QComboBox* combo, int value)
    {
        if (!combo)
        {
            return;
        }
        const int index = combo->findData(value);
        if (index >= 0)
        {
            combo->setCurrentIndex(index);
        }
    };
    selectByValue(snapCoveFpsCombo_, config.fps);
    selectByValue(snapCoveDelayCombo_, std::max(0, config.delaySeconds));
    if (snapCoveFormatCombo_)
    {
        snapCoveFormatCombo_->setCurrentIndex(
            config.encodeFormat == SnapCoveRecordEncodeFormat::Gif ? 0 : 1);
    }
    selectByValue(snapCoveQualityCombo_, std::clamp(config.qualityLevel, 1, 5));
    if (snapCoveMouseButton_)
    {
        snapCoveMouseButton_->setChecked(config.recordMouse);
    }
    if (snapCoveKeyboardButton_)
    {
        snapCoveKeyboardButton_->setChecked(config.recordKeyboard);
    }
    if (snapCoveSystemAudioButton_)
    {
        snapCoveSystemAudioButton_->setChecked(config.recordSystemAudio);
    }
    if (snapCoveMicButton_)
    {
        snapCoveMicButton_->setChecked(config.recordMicrophone);
    }
    if (snapCoveCameraButton_)
    {
        snapCoveCameraButton_->setChecked(config.cameraEnabled);
    }
    snapCoveUpdateFormatControls();
}

bool SnapCoveRecordWindow::isQuickMode() const
{
    return snapCoveModeCombo_ && snapCoveModeCombo_->currentData().toInt() == 1;
}

void SnapCoveRecordWindow::setQuickMode(bool quick)
{
    if (snapCoveModeCombo_)
    {
        const int index = snapCoveModeCombo_->findData(quick ? 1 : 0);
        if (index >= 0)
        {
            snapCoveModeCombo_->setCurrentIndex(index);
        }
    }
}

void SnapCoveRecordWindow::setCountdown(int seconds)
{
    if (!snapCoveCountdownLabel_)
    {
        return;
    }
    if (seconds > 0)
    {
        snapCoveCountdownLabel_->setText(QString::number(seconds));
        snapCoveCountdownLabel_->show();
        if (snapCoveRecordButton_)
        {
            snapCoveRecordButton_->hide();
        }
    }
    else
    {
        snapCoveCountdownLabel_->hide();
        if (snapCoveRecordButton_)
        {
            snapCoveRecordButton_->show();
        }
    }
    adjustSize();
}

void SnapCoveRecordWindow::setRecording(bool recording)
{
    snapCoveRecording_ = recording;
    if (!recording)
    {
        snapCovePaused_ = false;
    }
    setTrackStatuses({});
    snapCoveShowBar(recording ? snapCoveRecordingBar_ : snapCovePreRecordBar_);
    setPaused(snapCovePaused_);
}

void SnapCoveRecordWindow::setPaused(bool paused)
{
    snapCovePaused_ = paused;
    if (snapCovePauseButton_)
    {
        const QString iconName =
            paused ? QStringLiteral("recordResume") : QStringLiteral("recordPause");
        snapCovePauseButton_->setProperty("snapCoveIconName", iconName);
        for (auto& entry : snapCoveIconButtons_)
        {
            if (entry.first == snapCovePauseButton_)
            {
                entry.second = iconName;
            }
        }
        snapCovePauseButton_->setIcon(snapCoveAnnotationIcon(
            iconName, snapCoveSoftIconColor(snapCoveTheme_), snapCoveToolIconSize));
        snapCovePauseButton_->setToolTip(
            paused ? text(QStringLiteral("record.resume"), QStringLiteral("继续"))
                   : text(QStringLiteral("record.pause"), QStringLiteral("暂停")));
    }
    snapCoveUpdateLiveDot();
}

void SnapCoveRecordWindow::setRecordingTime(qint64 timelineMs)
{
    if (snapCoveTimeLabel_)
    {
        const qint64 seconds = timelineMs / 1000;
        snapCoveTimeLabel_->setText(QStringLiteral("%1:%2")
                                        .arg(seconds / 60, 2, 10, QLatin1Char('0'))
                                        .arg(seconds % 60, 2, 10, QLatin1Char('0')));
    }
}

void SnapCoveRecordWindow::setActualFps(double fps)
{
    if (snapCoveFpsLabel_)
    {
        snapCoveFpsLabel_->setText(QStringLiteral("%1 FPS").arg(int(fps + 0.5)));
    }
}

void SnapCoveRecordWindow::setTrackStatuses(const QVector<SnapCoveRecordTrackStatus>& statuses)
{
    if (!snapCoveTrackWarningLabel_)
    {
        return;
    }

    const auto trackName = [this](SnapCoveRecordTrack track)
    {
        switch (track)
        {
        case SnapCoveRecordTrack::Microphone:
            return text(QStringLiteral("record.track.microphone"), QStringLiteral("麦克风"));
        case SnapCoveRecordTrack::SystemAudio:
            return text(QStringLiteral("record.track.systemAudio"), QStringLiteral("系统声音"));
        case SnapCoveRecordTrack::Camera:
            return text(QStringLiteral("record.track.camera"), QStringLiteral("摄像头"));
        case SnapCoveRecordTrack::Mouse:
            return text(QStringLiteral("record.track.mouse"), QStringLiteral("鼠标"));
        case SnapCoveRecordTrack::Keyboard:
            return text(QStringLiteral("record.track.keyboard"), QStringLiteral("键盘"));
        }
        return QString();
    };

    QStringList failedNames;
    QStringList failedDetails;
    for (const SnapCoveRecordTrackStatus& status : statuses)
    {
        if (!status.requested || status.active)
        {
            continue;
        }
        const QString name = trackName(status.track);
        failedNames.append(name);
        failedDetails.append(QStringLiteral("%1: %2").arg(
            name, status.detail.isEmpty()
                      ? text(QStringLiteral("record.trackUnknownError"), QStringLiteral("未知错误"))
                      : status.detail));
    }

    if (failedNames.isEmpty())
    {
        snapCoveTrackWarningLabel_->clear();
        snapCoveTrackWarningLabel_->setToolTip(QString());
        snapCoveTrackWarningLabel_->hide();
    }
    else
    {
        const QString separator =
            text(QStringLiteral("record.trackListSeparator"), QStringLiteral("、"));
        snapCoveTrackWarningLabel_->setText(
            text(QStringLiteral("record.trackUnavailable"), QStringLiteral("%1不可用"))
                .arg(failedNames.join(separator)));
        snapCoveTrackWarningLabel_->setToolTip(
            text(QStringLiteral("record.trackWarningTooltip"),
                 QStringLiteral("以下轨道未能启动，录制将继续：\n%1"))
                .arg(failedDetails.join(QLatin1Char('\n'))));
        snapCoveTrackWarningLabel_->show();
    }
    adjustSize();
    snapCoveClampToScreen(snapCoveSelectionDip_, snapCoveAvailableDip_);
}

void SnapCoveRecordWindow::attachTo(const QRect& selectionDip, const QRect& availableDip)
{
    snapCoveSelectionDip_ = selectionDip;
    snapCoveManualPlacement_ = false;
    ensurePolished();
    adjustSize();
    QRect available = availableDip;
    if (available.isEmpty())
    {
        available = snapCoveUsableArea();
        if (available.isEmpty())
        {
            const QScreen* screen = QGuiApplication::screenAt(selectionDip.center());
            available = screen ? screen->availableGeometry() : QRect(0, 0, 1920, 1080);
        }
    }
    snapCoveAvailableDip_ = available;
    show();
    adjustSize();
    snapCoveClampToScreen(selectionDip, available);
    snapCoveRaiseTopmost();
}

void SnapCoveRecordWindow::snapCoveFollowSelection(const QRect& selectionDip)
{
    if (selectionDip.isEmpty())
    {
        return;
    }
    const QPoint delta = selectionDip.topLeft() - snapCoveSelectionDip_.topLeft();
    snapCoveSelectionDip_ = selectionDip;
    if (delta.isNull())
    {
        return;
    }
    snapCoveManualPlacement_ = true;
    move(pos() + delta);
    snapCoveEnsureVisible();
}

void SnapCoveRecordWindow::snapCoveEnsureVisible()
{
    const QRect available = snapCoveAvailableForRect(geometry());
    if (available.isEmpty())
    {
        return;
    }
    const QSize windowSize = size();
    QPoint target = pos();
    target.setX(std::clamp(target.x(), available.left(),
                           std::max(available.left(), available.right() - windowSize.width() + 1)));
    target.setY(
        std::clamp(target.y(), available.top(),
                   std::max(available.top(), available.bottom() - windowSize.height() + 1)));
    if (target != pos())
    {
        move(target);
    }
}

void SnapCoveRecordWindow::snapCoveRaiseTopmost()
{
    snapcove::setWindowTopmost(quintptr(winId()), true);
    raise();
    const QList<QWidget*> children = findChildren<QWidget*>();
    for (QWidget* child : children)
    {
        if (!child || !child->isWindow() || !child->isVisible() ||
            child->objectName() != QStringLiteral("snapCoveComboPopup"))
        {
            continue;
        }
        snapcove::setWindowTopmost(quintptr(child->winId()), true);
        child->raise();
    }
}

void SnapCoveRecordWindow::snapCoveClampToScreen(const QRect& selectionDip,
                                                 const QRect& availableDip)
{
    if (selectionDip.isEmpty())
    {
        return;
    }
    QRect available = availableDip;
    if (available.isEmpty())
    {
        available = snapCoveUsableArea();
    }
    if (available.isEmpty())
    {
        return;
    }
    if (snapCoveManualPlacement_)
    {
        snapCoveEnsureVisible();
        return;
    }
    const QSize size = this->size();
    const int gap = snapCoveBarGap + 4;
    QVector<QPoint> candidates;
    candidates.append(
        QPoint(selectionDip.center().x() - size.width() / 2, selectionDip.bottom() + 1 + gap));
    candidates.append(QPoint(selectionDip.center().x() - size.width() / 2,
                             selectionDip.top() - gap - size.height()));
    candidates.append(
        QPoint(selectionDip.right() + 1 + gap, selectionDip.center().y() - size.height() / 2));
    candidates.append(QPoint(selectionDip.left() - gap - size.width(),
                             selectionDip.center().y() - size.height() / 2));
    QPoint chosen = candidates.first();
    bool placed = false;
    for (const QPoint& candidate : candidates)
    {
        const QRect rect(candidate, size);
        if (!rect.intersects(selectionDip) && snapCoveAvailableForRect(rect).contains(rect))
        {
            chosen = candidate;
            placed = true;
            break;
        }
    }
    if (!placed)
    {
        chosen = QPoint(std::clamp(selectionDip.center().x() - size.width() / 2, available.left(),
                                   std::max(available.left(), available.right() - size.width())),
                        std::clamp(selectionDip.bottom() + 1 + gap, available.top(),
                                   std::max(available.top(), available.bottom() - size.height())));
    }
    available = snapCoveAvailableForRect(QRect(chosen, size));
    chosen.setX(std::clamp(chosen.x(), available.left(),
                           std::max(available.left(), available.right() - size.width() + 1)));
    chosen.setY(std::clamp(chosen.y(), available.top(),
                           std::max(available.top(), available.bottom() - size.height() + 1)));
    move(chosen);
}

void SnapCoveRecordWindow::showEvent(QShowEvent* event)
{
    QWidget::showEvent(event);
    snapCoveClampToScreen(snapCoveSelectionDip_, snapCoveAvailableDip_);
    QTimer::singleShot(0, this, [this] { snapCoveRaiseTopmost(); });
}

void SnapCoveRecordWindow::mousePressEvent(QMouseEvent* event)
{
    if (event->button() == Qt::LeftButton)
    {
        snapCoveBeginToolbarDrag(event->globalPosition().toPoint());
        event->accept();
        return;
    }
    QWidget::mousePressEvent(event);
}

void SnapCoveRecordWindow::mouseMoveEvent(QMouseEvent* event)
{
    if (snapCoveDragging_ && (event->buttons() & Qt::LeftButton))
    {
        snapCoveContinueToolbarDrag(event->globalPosition().toPoint());
        event->accept();
        return;
    }
    QWidget::mouseMoveEvent(event);
}

void SnapCoveRecordWindow::mouseReleaseEvent(QMouseEvent* event)
{
    if (event->button() == Qt::LeftButton && snapCoveDragging_)
    {
        snapCoveEndToolbarDrag();
        event->accept();
        return;
    }
    QWidget::mouseReleaseEvent(event);
}

void SnapCoveRecordWindow::snapCoveBeginToolbarDrag(const QPoint& globalPos)
{
    snapCoveDragging_ = true;
    snapCoveDragOffset_ = globalPos - pos();
    snapCoveManualPlacement_ = true;
    setCursor(Qt::ClosedHandCursor);
}

void SnapCoveRecordWindow::snapCoveContinueToolbarDrag(const QPoint& globalPos)
{
    if (!snapCoveDragging_)
    {
        return;
    }
    QPoint target = globalPos - snapCoveDragOffset_;
    const QRect available = snapCoveAvailableForRect(QRect(target, size()));
    if (!available.isEmpty())
    {
        target.setX(std::clamp(target.x(), available.left(),
                               std::max(available.left(), available.right() - width() + 1)));
        target.setY(std::clamp(target.y(), available.top(),
                               std::max(available.top(), available.bottom() - height() + 1)));
    }
    const QPoint delta = target - pos();
    if (delta.isNull())
    {
        return;
    }
    move(target);
    snapCoveSelectionDip_.translate(delta);
    emit toolbarMoved(delta);
}

void SnapCoveRecordWindow::snapCoveEndToolbarDrag()
{
    if (!snapCoveDragging_)
    {
        return;
    }
    snapCoveDragging_ = false;
    unsetCursor();
    snapCoveEnsureVisible();
}

QString SnapCoveRecordWindow::text(const QString& key, const QString& fallback) const
{
    return snapCoveRecordText(snapCoveTranslation_, key, fallback);
}

}
