// @Author      ：幸运锦鲤
// @Time        : 2026-12-05
// @version     : C++
// @Update time : 2026-12-23
// @Description : 弹出式下拉框控件实现

#include <snapcove/SnapCovePopupComboBox.h>

#include <snapcove/SnapCoveAnnotationIcons.h>
#include <snapcove/SnapCoveFloatingBar.h>
#include <snapcove/SnapCoveUiTheme.h>
#include <snapcove/SnapCoveWindowLevel.h>

#include <QAbstractItemView>
#include <QApplication>
#include <QEnterEvent>
#include <QEvent>
#include <QPaintEvent>
#include <QCursor>
#include <QFont>
#include <QFontMetrics>
#include <QFrame>
#include <QGuiApplication>
#include <QHideEvent>
#include <QIcon>
#include <QKeyEvent>
#include <QListView>
#include <QMouseEvent>
#include <QPainter>
#include <QScreen>
#include <QScrollBar>
#include <QShowEvent>
#include <QSize>
#include <QStyleOptionViewItem>
#include <QStyledItemDelegate>
#include <QTimer>
#include <QVBoxLayout>
#include <QVariant>

#include <algorithm>

namespace snapcove
{

namespace
{

constexpr int snapCoveComboRowHeight = 30;
constexpr int snapCoveComboHorizontalInset = 0;
constexpr int snapCoveComboPanelPadding = 6;
constexpr qreal snapCoveComboPanelRadius = 12.0;
constexpr qreal snapCoveComboShadowBottom = 7.0;
constexpr qreal snapCoveComboShadowOffset = 2.0;
constexpr int snapCoveComboGap = 4;

int snapCoveComboVerticalMargins()
{
    return snapCoveComboPanelPadding * 2 + int(snapCoveComboShadowBottom);
}

int snapCoveComboHorizontalMargins()
{
    return snapCoveComboPanelPadding * 2;
}

QColor snapCoveComboMixColor(const QColor& base, const QColor& overlay, qreal ratio)
{
    const qreal keep = 1.0 - ratio;
    return QColor(qRound(base.red() * keep + overlay.red() * ratio),
                  qRound(base.green() * keep + overlay.green() * ratio),
                  qRound(base.blue() * keep + overlay.blue() * ratio));
}

QColor snapCoveComboDropdownAccent(const SnapCoveUiTheme& theme)
{
    return theme.dark ? QColor(0x60, 0xa5, 0xfa) : QColor(0x25, 0x63, 0xeb);
}

class SnapCoveComboDelegate final : public QStyledItemDelegate
{
  public:
    explicit SnapCoveComboDelegate(QAbstractItemView* view)
        : QStyledItemDelegate(view), snapCoveView_(view)
    {
    }

    void snapCoveSetPreviewFont(bool preview)
    {
        snapCovePreviewFont_ = preview;
    }

    void snapCoveSetTheme(const SnapCoveUiTheme& theme)
    {
        snapCoveAccent_ = snapCoveComboDropdownAccent(theme);
        snapCoveText_ = theme.text;
        snapCoveSelectedFill_ =
            snapCoveComboMixColor(theme.surface, snapCoveAccent_, theme.dark ? 0.18 : 0.08);
        snapCoveSelectedHoverFill_ =
            snapCoveComboMixColor(theme.surface, snapCoveAccent_, theme.dark ? 0.28 : 0.16);
        snapCoveHoverFill_ =
            theme.dark ? theme.hover : snapCoveComboMixColor(theme.surface, theme.text, 0.055);
    }

    void snapCoveSetSelectedRow(int row)
    {
        snapCoveSelectedRow_ = row;
    }

    void paint(QPainter* painter, const QStyleOptionViewItem& option,
               const QModelIndex& index) const override
    {
        painter->save();
        painter->setRenderHint(QPainter::Antialiasing, true);

        const int activeRow = snapCoveView_ ? snapCoveView_->currentIndex().row() : -1;
        const bool selected = index.row() == snapCoveSelectedRow_;
        const bool active = index.row() == activeRow;
        const bool hovered = (option.state & QStyle::State_MouseOver) != 0;
        const QRectF rowRect =
            QRectF(option.rect)
                .adjusted(snapCoveComboHorizontalInset, 2.0, -snapCoveComboHorizontalInset, -2.0);
        if (selected || active || hovered)
        {
            const QColor fill =
                selected ? ((active || hovered) ? snapCoveSelectedHoverFill_ : snapCoveSelectedFill_)
                         : snapCoveHoverFill_;
            painter->setPen(Qt::NoPen);
            painter->setBrush(fill);
            painter->drawRoundedRect(rowRect, 8.0, 8.0);
        }

        QRectF textRect = rowRect.adjusted(12.0, 0.0, -34.0, 0.0);
        const QVariant decoration = index.data(Qt::DecorationRole);
        QIcon icon;
        if (decoration.canConvert<QIcon>())
        {
            icon = qvariant_cast<QIcon>(decoration);
        }
        if (!icon.isNull())
        {
            QSize iconSize = option.decorationSize;
            if (!iconSize.isValid())
            {
                iconSize = QSize(18, 18);
            }
            iconSize =
                iconSize.boundedTo(QSize(snapCoveComboRowHeight - 8, snapCoveComboRowHeight - 8));
            const QRect iconRect(int(rowRect.left()) + 10,
                                 int(rowRect.center().y() - iconSize.height() / 2.0),
                                 iconSize.width(), iconSize.height());
            icon.paint(painter, iconRect, Qt::AlignCenter);
            textRect.setLeft(iconRect.right() + 8.0);
        }

        QFont font = option.font;
        const QVariant fontValue = index.data(Qt::FontRole);
        if (fontValue.canConvert<QFont>())
        {
            const QFont itemFont = qvariant_cast<QFont>(fontValue);
            if (!itemFont.family().isEmpty())
            {
                font = itemFont;
            }
        }
        else if (snapCovePreviewFont_)
        {
            QFont previewFont(index.data(Qt::DisplayRole).toString());
            if (option.font.pointSizeF() > 0.0)
            {
                previewFont.setPointSizeF(option.font.pointSizeF());
            }
            else if (option.font.pixelSize() > 0)
            {
                previewFont.setPixelSize(option.font.pixelSize());
            }
            font = previewFont;
        }
        if (selected)
        {
            font.setWeight(QFont::DemiBold);
        }
        painter->setFont(font);
        painter->setPen(selected ? snapCoveAccent_ : snapCoveText_);
        const QString label =
            QFontMetrics(font).elidedText(index.data(Qt::DisplayRole).toString(), Qt::ElideRight,
                                          std::max(0, int(textRect.width())));
        painter->drawText(textRect, Qt::AlignVCenter | Qt::AlignLeft, label);
        if (selected)
        {
            const QRect checkRect(qRound(rowRect.right()) - 10 - 14,
                                  qRound(rowRect.center().y()) - 7, 14, 14);
            snapCoveAnnotationIcon(QStringLiteral("check"), snapCoveAccent_, 14)
                .paint(painter, checkRect, Qt::AlignCenter);
        }
        painter->restore();
    }

    QSize sizeHint(const QStyleOptionViewItem& option, const QModelIndex& index) const override
    {
        QSize size = QStyledItemDelegate::sizeHint(option, index);
        size.setHeight(std::max(size.height(), snapCoveComboRowHeight));
        return size;
    }

  private:
    QAbstractItemView* snapCoveView_ = nullptr;
    QColor snapCoveAccent_;
    QColor snapCoveText_;
    QColor snapCoveSelectedFill_;
    QColor snapCoveSelectedHoverFill_;
    QColor snapCoveHoverFill_;
    int snapCoveSelectedRow_ = -1;
    bool snapCovePreviewFont_ = false;
};

}

class SnapCoveComboPopup final : public QFrame
{
  public:
    explicit SnapCoveComboPopup(QComboBox* combo)
        : QFrame(combo, Qt::Tool | Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint |
                            Qt::NoDropShadowWindowHint),
          snapCoveCombo_(combo)
    {
        setObjectName(QStringLiteral("snapCoveComboPopup"));
        setProperty("snapCoveTransientPopup", true);
        setProperty("snapCovePromotePopup", true);
        setAttribute(Qt::WA_TranslucentBackground, true);

        auto* layout = new QVBoxLayout(this);
        layout->setContentsMargins(
            snapCoveComboPanelPadding, snapCoveComboPanelPadding, snapCoveComboPanelPadding,
            snapCoveComboPanelPadding + int(snapCoveComboShadowBottom));
        layout->setSpacing(0);

        snapCoveList_ = new QListView(this);
        snapCoveList_->setFrameShape(QFrame::NoFrame);
        snapCoveList_->setEditTriggers(QAbstractItemView::NoEditTriggers);
        snapCoveList_->setSelectionMode(QAbstractItemView::SingleSelection);
        snapCoveList_->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
        snapCoveList_->setVerticalScrollBarPolicy(Qt::ScrollBarAsNeeded);
        snapCoveList_->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
        snapCoveList_->setUniformItemSizes(true);
        snapCoveList_->setMouseTracking(true);
        snapCoveList_->viewport()->setMouseTracking(true);
        snapCoveList_->setFocusPolicy(Qt::NoFocus);
        snapCoveDelegate_ = new SnapCoveComboDelegate(snapCoveList_);
        snapCoveDelegate_->snapCoveSetPreviewFont(qobject_cast<QFontComboBox*>(combo) != nullptr);
        snapCoveList_->setItemDelegate(snapCoveDelegate_);
        layout->addWidget(snapCoveList_);

        connect(snapCoveList_, &QListView::clicked, this,
                [this](const QModelIndex& index) { snapCoveActivate(index.row()); });
        connect(snapCoveList_, &QListView::activated, this,
                [this](const QModelIndex& index) { snapCoveActivate(index.row()); });
        connect(snapCoveList_, &QListView::entered, this,
                [this](const QModelIndex& index) { snapCoveList_->setCurrentIndex(index); });

        snapCoveDismissTimer_ = new QTimer(this);
        snapCoveDismissTimer_->setInterval(100);
        connect(snapCoveDismissTimer_, &QTimer::timeout, this,
                [this]
                {
                    if (snapCoveContains(this) || snapCoveContains(snapCoveCombo_))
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
        snapCoveTheme_ = theme;
        setStyleSheet(
            QStringLiteral("QFrame#snapCoveComboPopup { background: transparent; }"
                           "QListView { background: transparent; border: 0px;"
                           "  padding: 0px; margin: 0px; outline: none; font-size: 13px; }"
                           "QScrollBar:vertical { background: transparent; width: 6px;"
                           "  margin: 2px; }"
                           "QScrollBar::handle:vertical { background: %1;"
                           "  border-radius: 3px; min-height: 20px; }"
                           "QScrollBar::handle:vertical:hover { background: %2; }"
                           "QScrollBar::add-line:vertical, QScrollBar::sub-line:vertical {"
                           "  height: 0px; }"
                           "QScrollBar::add-page:vertical, QScrollBar::sub-page:vertical {"
                           "  background: none; }")
                .arg(theme.border.name(), theme.muted.name()));
        snapCoveDelegate_->snapCoveSetTheme(theme);
        snapCoveAccent_ = snapCoveComboDropdownAccent(theme);
        update();
    }

    void snapCoveOpen(QComboBox* combo, int visibleRows)
    {
        if (!combo || combo->count() <= 0)
        {
            hide();
            return;
        }
        snapCoveCombo_ = combo;
        snapCoveList_->setModel(combo->model());
        snapCoveList_->setModelColumn(combo->modelColumn());
        const int current = combo->currentIndex();
        const QModelIndex currentIndex = combo->model()->index(current, combo->modelColumn());
        snapCoveList_->setCurrentIndex(currentIndex);
        snapCoveDelegate_->snapCoveSetSelectedRow(current);

        const QRect comboRect(combo->mapToGlobal(QPoint(0, 0)), combo->size());
        const int marginsV = snapCoveComboVerticalMargins();
        const int marginsH = snapCoveComboHorizontalMargins();
        const int maxRows = std::clamp(visibleRows, 1, 20);
        const int rows = std::clamp(combo->count(), 1, maxRows);
        int listHeight = rows * snapCoveComboRowHeight;
        int height = listHeight + marginsV;
        int width = std::max(comboRect.width(), 120) + marginsH;

        QRect available(0, 0, 1920, 1080);
        if (const QScreen* screen = QGuiApplication::screenAt(comboRect.center()))
        {
            available = screen->availableGeometry();
        }
        else if (const QScreen* primary = QGuiApplication::primaryScreen())
        {
            available = primary->availableGeometry();
        }
        width = std::min(width, std::max(120, available.width() - 8));

        const int bodyHeight = height - int(snapCoveComboShadowBottom);
        const int belowTop = comboRect.bottom() + 1 + snapCoveComboGap;
        int y = belowTop;
        if (belowTop + bodyHeight > available.bottom() + 1)
        {
            const int aboveTop = comboRect.top() - snapCoveComboGap - bodyHeight;
            if (aboveTop >= available.top())
            {
                y = aboveTop;
            }
            else
            {
                const int belowSpace = available.bottom() + 1 - belowTop;
                const int chrome = marginsV - int(snapCoveComboShadowBottom);
                if (belowSpace >= snapCoveComboRowHeight + chrome)
                {
                    const int fitRows =
                        std::max(1, (belowSpace - chrome) / snapCoveComboRowHeight);
                    if (fitRows < rows)
                    {
                        listHeight = fitRows * snapCoveComboRowHeight;
                        height = listHeight + marginsV;
                    }
                    y = belowTop;
                }
                else
                {
                    y = std::max(available.top(),
                                 comboRect.top() - snapCoveComboGap - bodyHeight);
                }
            }
        }
        int x = comboRect.center().x() - width / 2;
        x = std::clamp(x, available.left() + 4,
                       std::max(available.left() + 4, available.right() - width - 3));
        y = std::clamp(y, available.top(),
                       std::max(available.top(), available.bottom() - height + 1));

        snapCoveList_->setFixedHeight(listHeight);
        resize(width, height);
        move(x, y);
        show();
        raise();
        snapcove::setWindowTopmost(quintptr(winId()), true);
        snapCoveList_->scrollTo(currentIndex, QAbstractItemView::EnsureVisible);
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
        if (snapCoveCombo_)
        {
            snapCoveCombo_->setProperty("snapCovePopupOpen", true);
        }
        setFocus(Qt::OtherFocusReason);
    }

    void hideEvent(QHideEvent* event) override
    {
        snapCoveDismissTimer_->stop();
        if (qApp)
        {
            qApp->removeEventFilter(this);
        }
        if (snapCoveCombo_)
        {
            snapCoveCombo_->setProperty("snapCovePopupOpen", false);
        }
        QFrame::hideEvent(event);
    }

    bool eventFilter(QObject* watched, QEvent* event) override
    {
        if (!isVisible())
        {
            return QFrame::eventFilter(watched, event);
        }
        if (event->type() == QEvent::Hide || event->type() == QEvent::Close ||
            event->type() == QEvent::Move)
        {
            auto* widget = qobject_cast<QWidget*>(watched);
            if (widget && widget != this && snapCoveCombo_ &&
                (widget == snapCoveCombo_ || widget == snapCoveCombo_->window()))
            {
                hide();
            }
        }
        if (event->type() == QEvent::ApplicationDeactivate)
        {
            hide();
        }
        if (event->type() == QEvent::Leave && watched == snapCoveList_->viewport() &&
            snapCoveCombo_)
        {
            const QModelIndex selected = snapCoveCombo_->model()
                                             ? snapCoveCombo_->model()->index(
                                                   snapCoveCombo_->currentIndex(),
                                                   snapCoveCombo_->modelColumn())
                                             : QModelIndex();
            if (selected.isValid())
            {
                snapCoveList_->setCurrentIndex(selected);
            }
        }
        if (event->type() == QEvent::KeyPress)
        {
            auto* key = static_cast<QKeyEvent*>(event);
            const bool plain =
                key->modifiers() == Qt::NoModifier || key->modifiers() == Qt::KeypadModifier;
            if (plain && key->key() == Qt::Key_Escape)
            {
                hide();
                return true;
            }
            if (plain && (key->key() == Qt::Key_Down || key->key() == Qt::Key_Up))
            {
                int row = snapCoveList_->currentIndex().row();
                row += key->key() == Qt::Key_Down ? 1 : -1;
                row = std::clamp(row, 0, std::max(0, snapCoveCombo_->count() - 1));
                const QModelIndex index = snapCoveCombo_->model()->index(row, 0);
                snapCoveList_->setCurrentIndex(index);
                snapCoveList_->scrollTo(index);
                return true;
            }
            if (plain && (key->key() == Qt::Key_Return || key->key() == Qt::Key_Enter ||
                          key->key() == Qt::Key_Space))
            {
                snapCoveActivate(snapCoveList_->currentIndex().row());
                return true;
            }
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
        Q_UNUSED(event)
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing, true);
        snapCovePaintFloatingBar(painter, QRectF(rect()), snapCoveTheme_.surface,
                                 snapCoveTheme_.border, snapCoveFloatingBarShadowColor(snapCoveTheme_),
                                 snapCoveComboPanelRadius, snapCoveComboShadowBottom,
                                 snapCoveComboShadowOffset);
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
        if (!snapCoveCombo_ || row < 0)
        {
            hide();
            return;
        }
        hide();
        snapCoveCombo_->setCurrentIndex(row);
    }

    QComboBox* snapCoveCombo_ = nullptr;
    QListView* snapCoveList_ = nullptr;
    SnapCoveComboDelegate* snapCoveDelegate_ = nullptr;
    QTimer* snapCoveDismissTimer_ = nullptr;
    int snapCoveMissed_ = 0;
    SnapCoveUiTheme snapCoveTheme_;
    QColor snapCoveAccent_;
};

template <typename Base>
SnapCovePopupCombo<Base>::SnapCovePopupCombo(QWidget* parent) : Base(parent)
{
    Base::setMaxVisibleItems(snapCoveVisibleRows_);
}

template <typename Base> void SnapCovePopupCombo<Base>::setPopupTheme(const SnapCoveUiTheme& theme)
{
    snapCoveTheme_ = theme;
    snapCoveHasTheme_ = true;
    if (snapCovePopup_)
    {
        snapCovePopup_->snapCoveSetTheme(theme);
    }
}

template <typename Base> void SnapCovePopupCombo<Base>::setPopupVisibleRows(int rows)
{
    snapCoveVisibleRows_ = std::clamp(rows, 1, 20);
    Base::setMaxVisibleItems(snapCoveVisibleRows_);
}

template <typename Base> int SnapCovePopupCombo<Base>::popupVisibleRows() const
{
    return snapCoveVisibleRows_;
}

template <typename Base> void SnapCovePopupCombo<Base>::snapCoveEnsurePopup()
{
    if (!snapCovePopup_)
    {
        snapCovePopup_ = new SnapCoveComboPopup(this);
    }
}

template <typename Base> void SnapCovePopupCombo<Base>::showPopup()
{
    snapCoveEnsurePopup();
    if (snapCoveHasTheme_)
    {
        snapCovePopup_->snapCoveSetTheme(snapCoveTheme_);
    }
    else
    {
        snapCovePopup_->snapCoveSetTheme(snapCoveUiThemeFor(this->palette()));
    }
    snapCovePopup_->snapCoveOpen(this, snapCoveVisibleRows_);
    snapCoveSyncPopupOpen(true);
}

template <typename Base> void SnapCovePopupCombo<Base>::paintEvent(QPaintEvent* event)
{
    Base::paintEvent(event);
    if (!this->property("snapCoveDrawArrow").toBool())
    {
        return;
    }
    const SnapCoveUiTheme theme =
        snapCoveHasTheme_ ? snapCoveTheme_ : snapCoveUiThemeFor(this->palette());
    const bool open = this->property("snapCovePopupOpen").toBool();
    const QColor accent = snapCoveComboDropdownAccent(theme);
    QColor arrowColor = theme.muted;
    if (!this->isEnabled())
    {
        arrowColor = theme.muted;
    }
    else if (open)
    {
        arrowColor = accent;
    }
    else if (this->underMouse())
    {
        arrowColor = theme.text;
    }
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing, true);
    painter.setOpacity(this->isEnabled() ? 1.0 : 0.5);
    constexpr int arrowSize = 14;
    const QRect arrowRect(this->width() - 10 - arrowSize, (this->height() - arrowSize) / 2,
                          arrowSize, arrowSize);
    snapCoveAnnotationIcon(open ? QStringLiteral("chevronUp") : QStringLiteral("chevronDown"),
                           arrowColor, arrowSize)
        .paint(&painter, arrowRect, Qt::AlignCenter);
}

template <typename Base> void SnapCovePopupCombo<Base>::enterEvent(QEnterEvent* event)
{
    Base::enterEvent(event);
    this->update();
}

template <typename Base> void SnapCovePopupCombo<Base>::leaveEvent(QEvent* event)
{
    Base::leaveEvent(event);
    this->update();
}

template <typename Base> void SnapCovePopupCombo<Base>::hidePopup()
{
    if (snapCovePopup_)
    {
        snapCovePopup_->hide();
    }
    snapCoveSyncPopupOpen(false);
}

template <typename Base> void SnapCovePopupCombo<Base>::snapCoveSyncPopupOpen(bool open)
{
    this->setProperty("snapCovePopupOpen", open);
    this->style()->unpolish(this);
    this->style()->polish(this);
    this->update();
}

template <typename Base> void SnapCovePopupCombo<Base>::hideEvent(QHideEvent* event)
{
    hidePopup();
    Base::hideEvent(event);
}

template <typename Base> void SnapCovePopupCombo<Base>::mousePressEvent(QMouseEvent* event)
{
    if (event->button() == Qt::LeftButton && !this->isEditable())
    {
        if (snapCovePopup_ && snapCovePopup_->isVisible())
        {
            hidePopup();
        }
        else
        {
            showPopup();
        }
        snapCovePressHandled_ = true;
        event->accept();
        return;
    }
    Base::mousePressEvent(event);
}

template <typename Base> void SnapCovePopupCombo<Base>::mouseReleaseEvent(QMouseEvent* event)
{
    if (snapCovePressHandled_ && event->button() == Qt::LeftButton)
    {
        snapCovePressHandled_ = false;
        event->accept();
        return;
    }
    Base::mouseReleaseEvent(event);
}

template class SnapCovePopupCombo<QComboBox>;
template class SnapCovePopupCombo<QFontComboBox>;

}
