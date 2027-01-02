// @Author      ：幸运锦鲤
// @Time        : 2026-11-12
// @version     : C++
// @Update time : 2026-12-23
// @Description : 标注工具栏实现

#include <snapcove/SnapCoveAnnotationToolBar.h>

#include <snapcove/SnapCoveActionsBarGeometry.h>
#include <snapcove/SnapCoveAnnotationIcons.h>
#include <snapcove/SnapCoveAnnotationPropertyPanel.h>
#include <snapcove/SnapCoveAnnotationRegistryInterface.h>
#include <snapcove/SnapCoveAnnotationToolInterface.h>
#include <snapcove/SnapCoveFloatingBar.h>
#include <snapcove/SnapCoveLinuxSession.h>
#include <snapcove/SnapCoveLog.h>
#include <snapcove/SnapCovePopupLayer.h>
#include <snapcove/SnapCoveTranslationInterface.h>
#include <snapcove/SnapCoveWindowCapture.h>
#include <snapcove/SnapCoveWindowLevel.h>

#include <QActionGroup>
#include <QApplication>
#include <QButtonGroup>
#include <QEvent>
#include <QFrame>
#include <QGraphicsBlurEffect>
#include <QGraphicsPixmapItem>
#include <QGraphicsScene>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QMenu>
#include <QMouseEvent>
#include <QMoveEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPalette>
#include <QPixmap>
#include <QPointer>
#include <QScreen>
#include <QShowEvent>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>
#include <QWindow>

#include <algorithm>
#include <functional>

namespace snapcove
{

namespace
{

const QString snapCoveSelectToolId;
const QString snapCoveRectToolId = QStringLiteral("snapcove.annotation.rect");
const QString snapCoveEllipseToolId = QStringLiteral("snapcove.annotation.ellipse");
const QString snapCoveLineToolId = QStringLiteral("snapcove.annotation.line");
const QString snapCovePenToolId = QStringLiteral("snapcove.annotation.pen");
const QString snapCoveMarkerToolId = QStringLiteral("snapcove.annotation.marker");
const QString snapCoveHighlightToolId = QStringLiteral("snapcove.annotation.highlight");
const QString snapCoveEraserToolId = QStringLiteral("snapcove.annotation.eraser");
const QString snapCovePixelEraserToolId = QStringLiteral("snapcove.annotation.pixelEraser");
const QString snapCoveRectEraserToolId = QStringLiteral("snapcove.annotation.rectEraser");
const QString snapCoveArrowToolId = QStringLiteral("snapcove.annotation.arrow");
const QString snapCovePolylineToolId = QStringLiteral("snapcove.annotation.polyline");
const QString snapCoveTextToolId = QStringLiteral("snapcove.annotation.text");
const QString snapCoveWatermarkToolId = QStringLiteral("snapcove.annotation.watermark");
const QString snapCoveNumberToolId = QStringLiteral("snapcove.annotation.number");
const QString snapCoveMagnifierToolId = QStringLiteral("snapcove.annotation.magnifier");
const QString snapCoveMosaicToolId = QStringLiteral("snapcove.annotation.mosaic");
const QString snapCoveAutoMosaicToolId = QStringLiteral("snapcove.annotation.autoMosaic");
const QString snapCovePathMosaicToolId = QStringLiteral("snapcove.annotation.pathMosaic");
const QString snapCoveBlurToolId = QStringLiteral("snapcove.annotation.blur");
const QString snapCoveBrushBlurToolId = QStringLiteral("snapcove.annotation.brushBlur");
const QString snapCoveDefaultHideReason = QStringLiteral("__");

constexpr int snapCoveBarButtonWidth = 32;
constexpr int snapCoveBarButtonHeight = 32;
constexpr int snapCoveChevronButtonWidth = 13;
constexpr int snapCoveChevronIconSize = 12;
constexpr int snapCoveBarRadius = snapCoveFloatingBarRadius;
constexpr qreal snapCoveStyleCardRadius = qreal(snapCoveFloatingBarRadius);
constexpr int snapCoveBarPadding = snapCoveFloatingBarPadding;
constexpr int snapCoveStyleCardPadding = snapCoveBarPadding;
constexpr qreal snapCoveBarShadowBottom = snapCoveFloatingBarShadowBottom;

void snapCoveEnableToolTips(QWidget* root)
{
    if (!root)
    {
        return;
    }
    root->setAttribute(Qt::WA_AlwaysShowToolTips, true);
    for (QWidget* child : root->findChildren<QWidget*>())
    {
        child->setAttribute(Qt::WA_AlwaysShowToolTips, true);
    }
}

class SnapCoveMoveMarker final : public QWidget
{
  public:
    explicit SnapCoveMoveMarker(QWidget* parent) : QWidget(parent)
    {
        setCursor(Qt::SizeAllCursor);
        setFixedWidth(13);
        setAttribute(Qt::WA_TransparentForMouseEvents, false);
    }

    void setDotColor(const QColor& color)
    {
        if (snapCoveDotColor_ == color)
        {
            return;
        }
        snapCoveDotColor_ = color;
        update();
    }

    std::function<void(const QPoint&)> onPressed;
    std::function<void(const QPoint&)> onMoved;
    std::function<void()> onReleased;
    std::function<void()> onDoubleClicked;

  protected:
    void mousePressEvent(QMouseEvent* event) override
    {
        if (event->button() != Qt::LeftButton)
        {
            QWidget::mousePressEvent(event);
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
        QWidget::mouseMoveEvent(event);
    }

    void mouseReleaseEvent(QMouseEvent* event) override
    {
        if (event->button() == Qt::LeftButton && onReleased)
        {
            onReleased();
            event->accept();
            return;
        }
        QWidget::mouseReleaseEvent(event);
    }

    void mouseDoubleClickEvent(QMouseEvent* event) override
    {
        if (event->button() == Qt::LeftButton && onDoubleClicked)
        {
            onDoubleClicked();
            event->accept();
            return;
        }
        QWidget::mouseDoubleClickEvent(event);
    }

  protected:
    void paintEvent(QPaintEvent* event) override
    {
        QWidget::paintEvent(event);
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing, true);
        painter.setPen(Qt::NoPen);
        painter.setBrush(snapCoveDotColor_);
        const qreal centerX = width() / 2.0;
        const qreal centerY = height() / 2.0;
        constexpr qreal dotRadius = 1.3;
        constexpr qreal columnGap = 5.6;
        constexpr qreal rowGap = 5.4;
        for (int row = -1; row <= 1; ++row)
        {
            for (int column = 0; column < 2; ++column)
            {
                const qreal x = centerX + (column == 0 ? -columnGap : columnGap) / 2.0;
                const qreal y = centerY + row * rowGap;
                painter.drawEllipse(QPointF(x, y), dotRadius, dotRadius);
            }
        }
    }

  private:
    QColor snapCoveDotColor_ = QColor(0xb4, 0xba, 0xc4);
};

class SnapCoveFloatingCard : public QFrame
{
  public:
    explicit SnapCoveFloatingCard(QWidget* parent = nullptr) : QFrame(parent)
    {
        setFrameShape(QFrame::NoFrame);
    }

    void setCardTheme(const SnapCoveUiTheme& theme, qreal radius)
    {
        m_theme = theme;
        m_radius = radius;
        update();
    }

  protected:
    void paintEvent(QPaintEvent* event) override
    {
        Q_UNUSED(event)
        QPainter painter(this);
        snapCovePaintFloatingBar(painter, rect(), m_theme.background, m_theme.border,
                                 QColor(0, 0, 0, 0), m_radius);
    }

  private:
    SnapCoveUiTheme m_theme;
    qreal m_radius = snapCoveStyleCardRadius;
};

class SnapCoveMorePopup final : public QWidget
{
  public:
    static constexpr int arrowHeight = 5;
    static constexpr int arrowHalfWidth = 6;
    static constexpr int buttonSize = 30;
    static constexpr int buttonGap = 6;
    static constexpr int iconSize = 18;
    static constexpr int padX = 9;
    static constexpr int padY = 6;
    static constexpr int shadowBottom = 4;
    static constexpr qreal radius = 9.0;

    explicit SnapCoveMorePopup(QWidget* parent)
        : QWidget(parent, Qt::Popup | Qt::FramelessWindowHint | Qt::NoDropShadowWindowHint)
    {
        setObjectName(QStringLiteral("snapCoveMorePopup"));
        setAttribute(Qt::WA_TranslucentBackground, true);
        setAttribute(Qt::WA_AlwaysShowToolTips, true);
        setProperty("snapCovePromotePopup", true);
        setCursor(Qt::ArrowCursor);

        auto* layout = new QHBoxLayout(this);
        layout->setContentsMargins(padX, arrowHeight + padY, padX, padY + shadowBottom);
        layout->setSpacing(buttonGap);
    }

    QToolButton* addActionButton(QAction* action, const QString& iconName)
    {
        auto* button = new QToolButton(this);
        button->setAutoRaise(true);
        button->setToolButtonStyle(Qt::ToolButtonIconOnly);
        button->setIconSize(QSize(iconSize, iconSize));
        button->setFixedSize(buttonSize, buttonSize);
        button->setCursor(Qt::PointingHandCursor);
        button->setFocusPolicy(Qt::NoFocus);
        button->setToolTip(action->text());
        button->setAttribute(Qt::WA_AlwaysShowToolTips, true);
        connect(button, &QToolButton::clicked, this,
                [this, action]()
                {
                    hide();
                    action->trigger();
                });
        layout()->addWidget(button);
        snapCoveIconButtons_.append(qMakePair(button, iconName));
        if (!snapCoveThemeReady_)
        {
            snapCoveTheme_ = snapCoveUiThemeFor(qApp ? QApplication::palette() : palette());
            snapCoveThemeReady_ = true;
        }
        button->setIcon(
            snapCoveAnnotationIcon(iconName, snapCoveSoftIconColor(snapCoveTheme_), iconSize));
        return button;
    }

    void setTheme(const SnapCoveUiTheme& theme)
    {
        snapCoveTheme_ = theme;
        snapCoveThemeReady_ = true;
        setStyleSheet(QStringLiteral("QToolButton { border: none; border-radius: 7px; "
                                     "background: transparent; }"
                                     "QToolButton:hover { background: %1; }"
                                     "QToolButton:pressed { background: %2; }")
                          .arg(theme.hover.name(QColor::HexArgb),
                               theme.pressed.name(QColor::HexArgb)));
        for (const auto& entry : snapCoveIconButtons_)
        {
            entry.first->setIcon(
                snapCoveAnnotationIcon(entry.second, snapCoveSoftIconColor(theme), iconSize));
        }
        update();
    }

    void setArrowCenter(int x)
    {
        if (snapCoveArrowX_ == x)
        {
            return;
        }
        snapCoveArrowX_ = x;
        update();
    }

    int arrowCenter() const
    {
        return snapCoveArrowX_;
    }

  protected:
    void paintEvent(QPaintEvent* event) override
    {
        Q_UNUSED(event)
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing, true);

        const QRectF body(0.0, qreal(arrowHeight), qreal(width()),
                          qreal(height() - arrowHeight - shadowBottom));
        QPainterPath bodyPath;
        bodyPath.addRoundedRect(body, radius, radius);

        const qreal minX = radius + arrowHalfWidth + 2.0;
        const qreal maxX = qreal(width()) - radius - arrowHalfWidth - 2.0;
        const qreal arrowX =
            std::clamp(qreal(snapCoveArrowX_), std::min(minX, maxX), std::max(minX, maxX));
        QPainterPath arrowPath;
        QPolygonF triangle;
        triangle << QPointF(arrowX, 1.0)
                 << QPointF(arrowX + arrowHalfWidth, body.top() + 1.0)
                 << QPointF(arrowX - arrowHalfWidth, body.top() + 1.0);
        arrowPath.addPolygon(triangle);
        arrowPath.closeSubpath();

        const QPainterPath path = bodyPath.united(arrowPath);
        const QColor shadowColor = snapCoveFloatingBarShadowColor(snapCoveTheme_);
        if (shadowColor.alpha() > 0)
        {
            constexpr int layers = 6;
            for (int i = layers; i >= 1; --i)
            {
                const qreal t = qreal(i) / qreal(layers + 2);
                painter.setPen(Qt::NoPen);
                painter.setBrush(QColor(shadowColor.red(), shadowColor.green(), shadowColor.blue(),
                                        int(qRound(shadowColor.alpha() * (1.0 - t)))));
                painter.drawPath(path.translated(0.0, snapCoveFloatingBarShadowOffset * 2.0 * t));
            }
        }
        painter.setPen(QPen(snapCoveTheme_.border, 1.0));
        painter.setBrush(snapCoveTheme_.background);
        painter.drawPath(path);
    }

  private:
    SnapCoveUiTheme snapCoveTheme_;
    bool snapCoveThemeReady_ = false;
    QVector<QPair<QToolButton*, QString>> snapCoveIconButtons_;
    int snapCoveArrowX_ = 0;
};

}

SnapCoveAnnotationToolBar::SnapCoveAnnotationToolBar(SnapCoveAnnotationRegistryInterface* registry,
                                                     SnapCoveTranslationInterface* translation,
                                                     QWidget* parent, bool inlineMode,
                                                     const QStringList& allowedTools,
                                                     InlineActionProfile inlineProfile)
    : QWidget(parent), snapCoveRegistry_(registry), snapCoveTranslation_(translation),
      snapCoveShapeToolId_(snapCoveRectToolId), snapCoveInlineMode_(inlineMode),
      snapCoveInlineProfile_(inlineProfile), snapCoveAllowedTools_(allowedTools)
{
    snapCoveReadjustTimer_ = new QTimer(this);
    snapCoveReadjustTimer_->setSingleShot(true);
    snapCoveReadjustTimer_->setInterval(0);
    connect(snapCoveReadjustTimer_, &QTimer::timeout, this,
            &SnapCoveAnnotationToolBar::snapCoveReadjustPos);

    auto* layout = new QHBoxLayout(this);
    layout->setContentsMargins(8, 5, 8, 5);
    layout->setSpacing(2);
    if (snapCoveInlineMode_)
    {
        if (!parentWidget())
        {
            setWindowFlags(Qt::Tool | Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint |
                           Qt::WindowDoesNotAcceptFocus | Qt::NoDropShadowWindowHint);
        }
        setObjectName(QStringLiteral("snapCoveInlineToolBar"));
        setAttribute(Qt::WA_StyledBackground, true);
        setAttribute(Qt::WA_TranslucentBackground, true);
        setAutoFillBackground(false);
        setAttribute(Qt::WA_AlwaysShowToolTips, true);
        setFocusPolicy(Qt::NoFocus);
        layout->setContentsMargins(10, snapCoveBarPadding, 10,
                                   snapCoveBarPadding + int(snapCoveBarShadowBottom));
        snapCoveApplyInlineStyle(snapCoveCurrentTheme());
    }

    auto* group = new QButtonGroup(this);
    group->setExclusive(true);

    if (snapCoveInlineMode_)
    {
        snapCoveBuildMoveMarker(layout);
        snapCoveBuildInlineToolButtons(layout, group);

        // 截图工具栏不单独显示“样式”按钮：样式面板随工具自动弹出，按钮位置让给橡皮擦。
        if (snapCoveInlineProfile_ != InlineActionProfile::Screenshot)
        {
            snapCoveStyleButton_ = snapCoveCreateButton(
                QString(), QStringLiteral("style"),
                snapCoveTranslation_
                    ? snapCoveTranslation_->text(QStringLiteral("annotation.toolbar.style"))
                    : QStringLiteral("样式"),
                false);
            snapCoveStyleButton_->setCheckable(true);
            snapCoveStyleButton_->setEnabled(false);
            connect(snapCoveStyleButton_, &QToolButton::clicked, this,
                    &SnapCoveAnnotationToolBar::snapCoveToggleStylePanel);
            layout->addWidget(snapCoveStyleButton_);
        }
    }
    else
    {
        const QString selectText =
            snapCoveTranslation_
                ? snapCoveTranslation_->text(QStringLiteral("annotation.tool.select"))
                : QStringLiteral("选择");
        QToolButton* selectButton = snapCoveCreateButton(
            QString(), QStringLiteral("select"), QStringLiteral("%1 (V)").arg(selectText), true);
        group->addButton(selectButton);
        layout->addWidget(selectButton);
        snapCoveToolButtons_.append(selectButton);

        auto* separator = new QWidget(this);
        separator->setFixedWidth(8);
        layout->addWidget(separator);

        if (snapCoveRegistry_)
        {
            for (const SnapCoveAnnotationToolDescriptor& descriptor : snapCoveRegistry_->tools())
            {
                if (descriptor.hidden)
                {
                    continue;
                }
                if (descriptor.id == snapCoveLineToolId)
                {
                    if (snapCoveToolAllowed(snapCoveArrowToolId))
                    {
                        continue;
                    }
                    snapCoveAddToolButton(layout, group, snapCoveLineToolId);
                    continue;
                }
                if (descriptor.id == snapCovePolylineToolId)
                {
                    if (snapCoveToolAllowed(snapCoveArrowToolId))
                    {
                        continue;
                    }
                    snapCoveAddToolButton(layout, group, snapCovePolylineToolId);
                    continue;
                }
                if (descriptor.id == snapCoveArrowToolId)
                {
                    if (!snapCoveToolAllowed(snapCoveArrowToolId))
                    {
                        continue;
                    }
                    QStringList allowedIds{snapCoveArrowToolId};
                    if (snapCoveToolAllowed(snapCoveLineToolId))
                    {
                        allowedIds.append(snapCoveLineToolId);
                    }
                    if (snapCoveToolAllowed(snapCovePolylineToolId))
                    {
                        allowedIds.append(snapCovePolylineToolId);
                    }
                    snapCoveBuildToolGroup(layout, group, allowedIds);
                    continue;
                }
                if (!snapCoveAllowedTools_.isEmpty() &&
                    !snapCoveAllowedTools_.contains(descriptor.id))
                {
                    continue;
                }
                snapCoveAddToolButton(layout, group, descriptor.id);
            }
        }

        layout->addStretch(1);

        auto* separator2 = new QWidget(this);
        separator2->setFixedWidth(8);
        layout->addWidget(separator2);
    }

    const QString undoText = snapCoveTranslation_
                                 ? snapCoveTranslation_->text(QStringLiteral("editor.undo"))
                                 : QStringLiteral("撤销");
    snapCoveUndoButton_ = snapCoveCreateButton(QString(), QStringLiteral("undo"),
                                               QStringLiteral("%1 (Ctrl+Z)").arg(undoText), false);
    connect(snapCoveUndoButton_, &QToolButton::clicked, this,
            &SnapCoveAnnotationToolBar::undoRequested);
    layout->addWidget(snapCoveUndoButton_);

    if (snapCoveInlineMode_)
    {
        const QString redoText = snapCoveTranslation_
                                     ? snapCoveTranslation_->text(QStringLiteral("editor.redo"))
                                     : QStringLiteral("重做");
        snapCoveRedoButton_ = snapCoveCreateButton(
            QString(), QStringLiteral("redo"), QStringLiteral("%1 (Ctrl+Y)").arg(redoText), false);
        connect(snapCoveRedoButton_, &QToolButton::clicked, this,
                &SnapCoveAnnotationToolBar::redoRequested);
        layout->addWidget(snapCoveRedoButton_);

        if (snapCoveInlineProfile_ == InlineActionProfile::Screenshot)
        {
            const QString translateText =
                snapCoveTranslation_
                    ? snapCoveTranslation_->text(QStringLiteral("annotation.toolbar.translate"))
                    : QStringLiteral("翻译");
            QToolButton* translateButton = snapCoveCreateButton(
                QString(), QStringLiteral("translate"), translateText, false);
            translateButton->setObjectName(QStringLiteral("snapCoveTranslateButton"));
            connect(translateButton, &QToolButton::clicked, this,
                    &SnapCoveAnnotationToolBar::translateRequested);
            layout->addWidget(translateButton);

            QToolButton* longCaptureButton = snapCoveCreateButton(
                QString(), QStringLiteral("longCapture"),
                snapCoveTranslation_
                    ? snapCoveTranslation_->text(QStringLiteral("annotation.toolbar.longCapture"))
                    : QStringLiteral("长截图"),
                false);
            connect(longCaptureButton, &QToolButton::clicked, this,
                    &SnapCoveAnnotationToolBar::longCaptureRequested);
            layout->addWidget(longCaptureButton);

            QToolButton* recordButton = snapCoveCreateButton(
                QString(), QStringLiteral("record"),
                snapCoveTranslation_
                    ? snapCoveTranslation_->text(QStringLiteral("annotation.toolbar.screenRecord"))
                    : QStringLiteral("录制屏幕"),
                false);
            connect(recordButton, &QToolButton::clicked, this,
                    &SnapCoveAnnotationToolBar::screenRecordRequested);
            layout->addWidget(recordButton);
        }
    }
    else
    {
        const QString redoText = snapCoveTranslation_
                                     ? snapCoveTranslation_->text(QStringLiteral("editor.redo"))
                                     : QStringLiteral("重做");
        snapCoveRedoButton_ = snapCoveCreateButton(
            QString(), QStringLiteral("redo"), QStringLiteral("%1 (Ctrl+Y)").arg(redoText), false);
        connect(snapCoveRedoButton_, &QToolButton::clicked, this,
                &SnapCoveAnnotationToolBar::redoRequested);
        layout->addWidget(snapCoveRedoButton_);

        const QString translateText =
            snapCoveTranslation_
                ? snapCoveTranslation_->text(QStringLiteral("annotation.toolbar.translate"))
                : QStringLiteral("翻译");
        QToolButton* translateButton = snapCoveCreateButton(
            QString(), QStringLiteral("translate"), translateText, false);
        translateButton->setObjectName(QStringLiteral("snapCoveTranslateButton"));
        connect(translateButton, &QToolButton::clicked, this,
                &SnapCoveAnnotationToolBar::translateRequested);
        layout->addWidget(translateButton);

        const QString deleteText = snapCoveTranslation_
                                       ? snapCoveTranslation_->text(QStringLiteral("editor.delete"))
                                       : QStringLiteral("删除");
        QToolButton* deleteButton =
            snapCoveCreateButton(QString(), QStringLiteral("delete"),
                                 QStringLiteral("%1 (Delete)").arg(deleteText), false);
        connect(deleteButton, &QToolButton::clicked, this,
                &SnapCoveAnnotationToolBar::deleteRequested);
        layout->addWidget(deleteButton);

        const QString clearText = snapCoveTranslation_
                                      ? snapCoveTranslation_->text(QStringLiteral("editor.clear"))
                                      : QStringLiteral("清空");
        QToolButton* clearButton =
            snapCoveCreateButton(QString(), QStringLiteral("clear"), clearText, false);
        connect(clearButton, &QToolButton::clicked, this,
                &SnapCoveAnnotationToolBar::clearRequested);
        layout->addWidget(clearButton);
    }

    if (snapCoveInlineMode_)
    {
        layout->addSpacing(8);

        const QString selectText =
            snapCoveTranslation_
                ? snapCoveTranslation_->text(QStringLiteral("annotation.tool.select"))
                : QStringLiteral("选择");
        QToolButton* selectButton = snapCoveCreateButton(
            QString(), QStringLiteral("select"), QStringLiteral("%1 (V)").arg(selectText), true);
        group->addButton(selectButton);
        layout->addWidget(selectButton);
        snapCoveToolButtons_.append(selectButton);

        if (snapCoveInlineProfile_ == InlineActionProfile::PinEdit)
        {
            QToolButton* doneButton = snapCoveCreateButton(
                QString(), QStringLiteral("check"),
                snapCoveTranslation_
                    ? snapCoveTranslation_->text(QStringLiteral("annotation.toolbar.done"))
                    : QStringLiteral("完成 (Esc)"),
                false);
            connect(doneButton, &QToolButton::clicked, this,
                    &SnapCoveAnnotationToolBar::doneRequested);
            layout->addWidget(doneButton);
        }
        else
        {
            QToolButton* pinButton = snapCoveCreateButton(
                QString(), QStringLiteral("pin"),
                snapCoveTranslation_
                    ? snapCoveTranslation_->text(QStringLiteral("annotation.toolbar.pin"))
                    : QStringLiteral("贴图"),
                false);
            connect(pinButton, &QToolButton::clicked, this,
                    &SnapCoveAnnotationToolBar::pinRequested);
            layout->addWidget(pinButton);

            QToolButton* saveButton = snapCoveCreateButton(
                QString(), QStringLiteral("download"),
                snapCoveTranslation_
                    ? snapCoveTranslation_->text(QStringLiteral("editor.saveImage"))
                    : QStringLiteral("保存图像"),
                false);
            connect(saveButton, &QToolButton::clicked, this,
                    &SnapCoveAnnotationToolBar::saveRequested);
            layout->addWidget(saveButton);
            snapCoveIconButtons_.last().second = QStringLiteral("download");

            QToolButton* closeButton = snapCoveCreateButton(
                QString(), QStringLiteral("close"),
                snapCoveTranslation_ ? snapCoveTranslation_->text(QStringLiteral("editor.close"))
                                     : QStringLiteral("关闭"),
                false);
            connect(closeButton, &QToolButton::clicked, this,
                    &SnapCoveAnnotationToolBar::closeRequested);
            layout->addWidget(closeButton);

            QToolButton* copyCloseButton = snapCoveCreateButton(
                QString(), QStringLiteral("copyClose"),
                snapCoveTranslation_
                    ? snapCoveTranslation_->text(QStringLiteral("editor.copyAndClose"))
                    : QStringLiteral("复制并关闭"),
                false);
            connect(copyCloseButton, &QToolButton::clicked, this,
                    &SnapCoveAnnotationToolBar::copyAndCloseRequested);
            layout->addWidget(copyCloseButton);

            QToolButton* moreButton = snapCoveCreateButton(
                QString(), QStringLiteral("more"),
                snapCoveTranslation_
                    ? snapCoveTranslation_->text(QStringLiteral("annotation.toolbar.more"))
                    : QStringLiteral("更多"),
                false);
            moreButton->setObjectName(QStringLiteral("snapCoveMoreButton"));
            snapCoveMoreMenu_ = new QMenu(this);
            snapcove::snapCoveApplyRoundedMenu(snapCoveMoreMenu_);
            snapCoveMoreMenu_->setObjectName(QStringLiteral("snapCoveMoreMenu"));
            const SnapCoveTheme theme = snapCoveCurrentTheme();
            const QString translateText =
                snapCoveTranslation_
                    ? snapCoveTranslation_->text(QStringLiteral("annotation.toolbar.translate"))
                    : QStringLiteral("翻译");
            QAction* translateAction = snapCoveMoreMenu_->addAction(
                snapCoveThemedIcon(QStringLiteral("translate"), theme, snapCoveBarIconSize),
                translateText);
            translateAction->setObjectName(QStringLiteral("snapCoveTranslateAction"));
            connect(translateAction, &QAction::triggered, this,
                    &SnapCoveAnnotationToolBar::translateRequested);
            snapCoveMoreMenu_->addSeparator();
            const QString deleteText =
                snapCoveTranslation_ ? snapCoveTranslation_->text(QStringLiteral("editor.delete"))
                                     : QStringLiteral("删除");
            QAction* deleteAction = snapCoveMoreMenu_->addAction(
                snapCoveThemedIcon(QStringLiteral("delete"), theme, snapCoveBarIconSize),
                deleteText);
            deleteAction->setObjectName(QStringLiteral("snapCoveDeleteAction"));
            connect(deleteAction, &QAction::triggered, this,
                    &SnapCoveAnnotationToolBar::deleteRequested);
            snapCoveMoreMenu_->setAttribute(Qt::WA_AlwaysShowToolTips, true);
            snapCoveMoreMenu_->setWindowFlag(Qt::WindowStaysOnTopHint, true);
            snapCoveMoreMenu_->setProperty("snapCovePromotePopup", true);

            snapCoveMoreButton_ = moreButton;
            auto* morePopup = new SnapCoveMorePopup(this);
            snapCoveMorePopup_ = morePopup;
            morePopup->addActionButton(translateAction, QStringLiteral("translate"));
            morePopup->addActionButton(deleteAction, QStringLiteral("delete"));
            morePopup->setTheme(theme);
            morePopup->adjustSize();
            connect(moreButton, &QToolButton::clicked, this,
                    &SnapCoveAnnotationToolBar::snapCoveToggleMorePopup);
            layout->addWidget(moreButton);
        }
    }

    setCurrentTool(QString());
    snapCoveApplyTheme();

    if (snapCoveInlineMode_)
    {
        snapCoveBuildStylePanel();
        snapCoveHideReasons_.insert(snapCoveDefaultHideReason);
        snapCoveEnableToolTips(this);
        QWidget::setVisible(false);
    }
}

void SnapCoveAnnotationToolBar::snapCoveBuildStylePanel()
{
    if (!snapCoveInlineMode_ || snapCoveStylePopup_)
    {
        return;
    }
    if (isHosted())
    {
        snapCoveStylePopup_ = new QWidget(parentWidget());
    }
    else
    {
        snapCoveStylePopup_ =
            new QWidget(this, Qt::Tool | Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint |
                                  Qt::NoDropShadowWindowHint);
    }
    snapCoveStylePopup_->setObjectName(QStringLiteral("snapCoveInlineStylePopup"));
    snapCoveStylePopup_->setAttribute(Qt::WA_StyledBackground, true);
    snapCoveStylePopup_->setAttribute(Qt::WA_TranslucentBackground, true);
    snapCoveStylePopup_->setAttribute(Qt::WA_AlwaysShowToolTips, true);
    snapCoveStylePopup_->installEventFilter(this);
    snapCoveStylePopup_->setCursor(Qt::ArrowCursor);
    snapCoveStylePopup_->setStyleSheet(
        QStringLiteral("QWidget#snapCoveInlineStylePopup { background: rgba(0,0,0,1); }"
                       "QFrame#snapCoveInlineStyleCard { background: transparent; }"));

    auto* layout = new QVBoxLayout(snapCoveStylePopup_);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);
    auto* card = new SnapCoveFloatingCard(snapCoveStylePopup_);
    card->setObjectName(QStringLiteral("snapCoveInlineStyleCard"));
    snapCoveStyleCard_ = card;
    card->installEventFilter(this);
    snapCoveApplyStyleCardTheme(snapCoveCurrentTheme());
    layout->addWidget(card);

    auto* cardLayout = new QVBoxLayout(card);
    cardLayout->setContentsMargins(7, snapCoveStyleCardPadding, 7,
                                   snapCoveStyleCardPadding + int(snapCoveBarShadowBottom));
    cardLayout->setSpacing(0);
    snapCoveStylePanel_ = new SnapCoveAnnotationPropertyPanel(snapCoveTranslation_, card, true);
    cardLayout->addWidget(snapCoveStylePanel_);
    snapCoveStylePanel_->installEventFilter(this);
    snapCoveStylePanel_->setShapeTools(snapCoveShapeToolId_, snapCoveShapeToolIds());
    connect(snapCoveStylePanel_, &SnapCoveAnnotationPropertyPanel::shapeToolRequested, this,
            [this](const QString& toolId)
            {
                snapCoveSelectShape(toolId);
                emit toolSelected(toolId);
            });
    connect(snapCoveStylePanel_, &SnapCoveAnnotationPropertyPanel::pixelateModeRequested, this,
            [this](bool mosaic)
            {
                const QString toolId = mosaic ? snapCovePathMosaicToolId : snapCoveBrushBlurToolId;
                setCurrentTool(toolId);
                emit toolSelected(toolId);
            });
    connect(
        snapCoveStylePanel_, &SnapCoveAnnotationPropertyPanel::compactLayoutChanged, this,
        [this]()
        {
            snapCovePositionStylePanel();
            QTimer::singleShot(0, this, [this]() { snapCovePositionStylePanel(); });
        },
        Qt::QueuedConnection);

    snapCoveEnableToolTips(snapCoveStylePopup_);
    snapCoveStylePopup_->adjustSize();
    snapCoveStylePopup_->hide();
}

SnapCoveAnnotationPropertyPanel* SnapCoveAnnotationToolBar::stylePanel() const
{
    return snapCoveStylePanel_;
}

bool SnapCoveAnnotationToolBar::isStylePanelVisible() const
{
    return snapCoveStylePopup_ && snapCoveStylePopup_->isVisible();
}

void SnapCoveAnnotationToolBar::setStyleAvailable(bool available)
{
    if (!snapCoveInlineMode_)
    {
        return;
    }
    if (snapCoveStyleButton_)
    {
        snapCoveStyleButton_->setEnabled(available);
    }
    if (!available)
    {
        setStylePanelVisible(false);
    }
}

void SnapCoveAnnotationToolBar::snapCoveToggleStylePanel(bool visible)
{
    setStylePanelVisible(visible);
}

void SnapCoveAnnotationToolBar::setStylePanelVisible(bool visible)
{
    if (!snapCoveInlineMode_ || !snapCoveStylePopup_)
    {
        return;
    }
    if (visible)
    {
        if (!QWidget::isVisible())
        {
            if (snapCoveStyleButton_)
            {
                snapCoveStyleButton_->setChecked(false);
            }
            return;
        }
        snapCoveStylePopup_->show();
        snapCovePositionStylePanel();
        snapCoveStylePopup_->raise();
        snapCoveRaiseStylePopupToTop();
        QTimer::singleShot(0, this,
                           [this]()
                           {
                               if (snapCoveStylePopup_ && snapCoveStylePopup_->isVisible())
                               {
                                   if (!isHosted())
                                   {
                                       snapcove::setWindowTopmost(
                                           quintptr(snapCoveStylePopup_->winId()), true);
                                   }
                                   snapCoveStylePopup_->raise();
                                   if (!isHosted())
                                   {
                                       snapcove::SnapCovePopupLayer::promoteVisiblePopups();
                                   }
                               }
                           });
        if (snapCoveStylePanel_)
        {
            for (const auto& group : snapCoveToolGroups_)
            {
                if (group.toolIds.contains(snapCoveMosaicToolId) ||
                    group.toolIds.contains(snapCoveAutoMosaicToolId) ||
                    group.toolIds.contains(snapCovePathMosaicToolId) ||
                    group.toolIds.contains(snapCoveBrushBlurToolId) ||
                    group.toolIds.contains(snapCoveBlurToolId))
                {
                    snapCoveStylePanel_->setPixelateTool(group.currentToolId);
                    break;
                }
            }
        }
    }
    else
    {
        snapCoveStylePopup_->hide();
        snapCoveStylePopupManual_ = false;
        snapCoveStylePopupDragging_ = false;
        snapCoveReleaseStylePopupMouse();
        if (qApp)
        {
            qApp->removeEventFilter(this);
        }
    }
    if (snapCoveStyleButton_)
    {
        snapCoveStyleButton_->setChecked(visible);
    }
}

void SnapCoveAnnotationToolBar::snapCoveToggleMorePopup()
{
    auto* popup = static_cast<SnapCoveMorePopup*>(snapCoveMorePopup_);
    if (!popup)
    {
        return;
    }
    if (popup->isVisible())
    {
        popup->hide();
        return;
    }
    snapCoveShowMorePopup();
}

void SnapCoveAnnotationToolBar::snapCoveShowMorePopup()
{
    auto* popup = static_cast<SnapCoveMorePopup*>(snapCoveMorePopup_);
    if (!popup || !QWidget::isVisible() || !snapCoveMoreButton_)
    {
        return;
    }
    popup->adjustSize();
    snapCovePositionMorePopup();
    popup->show();
    popup->raise();
    QTimer::singleShot(0, this,
                       [this]()
                       {
                           if (snapCoveMorePopup_ && snapCoveMorePopup_->isVisible())
                           {
                               snapcove::setWindowTopmost(
                                   quintptr(snapCoveMorePopup_->winId()), true);
                               snapCoveMorePopup_->raise();
                               snapcove::SnapCovePopupLayer::promoteVisiblePopups();
                           }
                       });
}

void SnapCoveAnnotationToolBar::snapCovePositionMorePopup()
{
    auto* popup = static_cast<SnapCoveMorePopup*>(snapCoveMorePopup_);
    if (!popup || !snapCoveMoreButton_)
    {
        return;
    }
    const QRect available = snapCoveAvailableRect();
    if (available.isEmpty())
    {
        return;
    }
    popup->adjustSize();
    const int width = popup->width();
    const int height = popup->height();
    const QPoint buttonCenter = snapCoveMoreButton_->mapToGlobal(
        QPoint(snapCoveMoreButton_->width() / 2, snapCoveMoreButton_->height()));
    const int barBottom = mapToGlobal(QPoint(0, QWidget::height())).y();
    constexpr int margin = 4;
    int left = buttonCenter.x() - width / 2;
    const int minLeft = available.left() + margin;
    const int maxLeft = available.right() - width - margin + 1;
    left = std::clamp(left, minLeft, std::max(minLeft, maxLeft));
    int top = barBottom + 2;
    top = std::clamp(top, available.top() + margin,
                     std::max(available.top() + margin, available.bottom() - height + 1));
    popup->setArrowCenter(buttonCenter.x() - left);
    popup->move(left, top);
}

void SnapCoveAnnotationToolBar::snapCovePositionStylePanel()
{
    if (!snapCoveStylePopup_ || !snapCoveStylePanel_)
    {
        return;
    }
    const QRect available = snapCoveAvailableRect();
    if (available.isEmpty())
    {
        return;
    }
    const QRect barRect(mapToGlobal(QPoint(0, 0)), size());
    if (snapCoveStylePanel_ && snapCoveStylePanel_->layout())
    {
        snapCoveStylePanel_->layout()->invalidate();
    }
    if (snapCoveStyleCard_ && snapCoveStyleCard_->layout())
    {
        snapCoveStyleCard_->layout()->invalidate();
    }
    if (snapCoveStylePopup_->layout())
    {
        snapCoveStylePopup_->layout()->activate();
    }
    if (snapCoveStyleCard_ && snapCoveStyleCard_->layout())
    {
        snapCoveStyleCard_->layout()->activate();
    }
    if (snapCoveStylePanel_ && snapCoveStylePanel_->layout())
    {
        snapCoveStylePanel_->layout()->activate();
    }
    const int desiredWidth = snapCoveStylePopup_->sizeHint().width();
    const int maxWidth = std::max(320, available.width() - 12);
    const int width = std::clamp(desiredWidth, 320, maxWidth);
    const int desiredHeight = snapCoveStylePopup_->sizeHint().height();
    const int maxHeight = std::max(160, available.height() - 24);
    const int height = std::min(desiredHeight, maxHeight);
    snapCoveStylePopup_->resize(width, height);

    if (snapCoveStylePopupManual_)
    {
        const QPoint manual = snapCoveStylePopup_->pos() + snapCoveHostOrigin_;
        const int clampedX =
            std::clamp(manual.x(), available.left() + 6,
                       std::max(available.left() + 6, available.right() - width - 6));
        const int clampedY =
            std::clamp(manual.y(), available.top() + 6,
                       std::max(available.top() + 6, available.bottom() - height - 6));
        if (clampedX != manual.x() || clampedY != manual.y())
        {
            snapCoveStylePopup_->move(clampedX - snapCoveHostOrigin_.x(),
                                      clampedY - snapCoveHostOrigin_.y());
        }
        return;
    }

    int x = barRect.left();
    int y = barRect.bottom() + 8;
    if (y + height > available.bottom() - 6)
    {
        y = barRect.top() - height - 8;
    }
    x = std::clamp(x, available.left() + 6,
                   std::max(available.left() + 6, available.right() - width - 6));
    y = std::clamp(y, available.top() + 6,
                   std::max(available.top() + 6, available.bottom() - height - 6));
    snapCoveStylePopup_->move(x - snapCoveHostOrigin_.x(), y - snapCoveHostOrigin_.y());
    if (!isHosted())
    {
        snapcove::SnapCovePopupLayer::promoteVisiblePopups();
    }
}

void SnapCoveAnnotationToolBar::snapCoveBuildMoveMarker(QHBoxLayout* layout)
{
    auto* marker = new SnapCoveMoveMarker(this);
    marker->setToolTip(snapCoveTranslation_ ? snapCoveTranslation_->text(
                                                  QStringLiteral("annotation.toolbar.moveMarker"))
                                            : QStringLiteral("按住拖动工具栏，双击恢复自动跟随"));
    marker->onPressed = [this](const QPoint& global)
    {
#if defined(Q_OS_LINUX) || defined(Q_OS_FREEBSD)
        if (snapCoveIsWaylandSession())
        {
            if (QWindow* handle = windowHandle())
            {
                if (handle->startSystemMove())
                {
                    snapCoveArrangeManual_ = true;
                    return;
                }
            }
        }
#endif
        snapCoveDragging_ = true;
        snapCoveDragOffset_ = global - pos();
    };
    marker->onMoved = [this](const QPoint& global)
    {
        if (!snapCoveDragging_)
        {
            return;
        }
        snapCoveArrangeManual_ = true;
        move(global - snapCoveDragOffset_);
    };
    marker->onReleased = [this] { snapCoveDragging_ = false; };
    marker->onDoubleClicked = [this] { resetArrange(); };

    snapCoveMoveMarker_ = marker;
    layout->addWidget(marker);
}

void SnapCoveAnnotationToolBar::snapCoveBuildInlineToolButtons(QHBoxLayout* layout,
                                                               QButtonGroup* group)
{
    QVector<QStringList> groups;
    if (snapCoveInlineProfile_ == InlineActionProfile::Screenshot)
    {
        groups = {{snapCoveRectToolId, snapCoveEllipseToolId},
                  {snapCoveArrowToolId, snapCoveLineToolId, snapCovePolylineToolId},
                  {snapCovePenToolId, snapCoveMarkerToolId, snapCoveHighlightToolId},
                  {snapCoveTextToolId, snapCoveWatermarkToolId},
                  {snapCoveNumberToolId},
                  {snapCovePathMosaicToolId, snapCoveAutoMosaicToolId, snapCoveBrushBlurToolId},
                  {snapCoveEraserToolId, snapCovePixelEraserToolId, snapCoveRectEraserToolId}};
    }
    else
    {
        groups = {{snapCoveRectToolId, snapCoveEllipseToolId},
                  {snapCoveArrowToolId, snapCoveLineToolId, snapCovePolylineToolId},
                  {snapCovePenToolId, snapCoveMarkerToolId, snapCoveHighlightToolId},
                  {snapCoveTextToolId, snapCoveWatermarkToolId},
                  {snapCoveNumberToolId},
                  {snapCoveMagnifierToolId},
                  {snapCovePathMosaicToolId, snapCoveAutoMosaicToolId, snapCoveBrushBlurToolId},
                  {snapCoveEraserToolId, snapCovePixelEraserToolId, snapCoveRectEraserToolId}};
    }
    for (const QStringList& candidates : groups)
    {
        QStringList allowedIds;
        for (const QString& toolId : candidates)
        {
            if (snapCoveToolAllowed(toolId))
            {
                allowedIds.append(toolId);
            }
        }
        if (allowedIds.isEmpty())
        {
            continue;
        }
        if (!snapCoveToolGroups_.isEmpty())
        {
            layout->addSpacing(2);
        }
        snapCoveBuildToolGroup(layout, group, allowedIds);
    }
}

void SnapCoveAnnotationToolBar::snapCoveBuildToolGroup(QHBoxLayout* layout, QButtonGroup* group,
                                                       const QStringList& toolIds)
{
    if (toolIds.isEmpty())
    {
        return;
    }

    SnapCoveToolGroupState state;
    state.toolIds = toolIds;
    state.currentToolId = toolIds.first();
    state.button =
        snapCoveCreateButton(state.currentToolId, snapCoveToolIconName(state.currentToolId),
                             snapCoveToolDisplay(state.currentToolId), true);
    group->addButton(state.button);
    snapCoveToolButtons_.append(state.button);

    QHBoxLayout* buttonLayout = layout;
    if (snapCoveInlineMode_ && toolIds.size() > 1)
    {
        auto* pair = new QWidget(this);
        auto* pairLayout = new QHBoxLayout(pair);
        pairLayout->setContentsMargins(0, 0, 0, 0);
        pairLayout->setSpacing(1);
        layout->addWidget(pair);
        buttonLayout = pairLayout;
    }
    buttonLayout->addWidget(state.button);

    if (toolIds.size() > 1)
    {
        state.menu = new QMenu(this);
        snapcove::snapCoveApplyRoundedMenu(state.menu);
        state.menu->setAttribute(Qt::WA_AlwaysShowToolTips, true);
        state.menu->setWindowFlag(Qt::WindowStaysOnTopHint, true);
        state.menu->setProperty("snapCovePromotePopup", true);
        state.menuButton = snapCoveCreateButton(
            QString(), QStringLiteral("chevronDown"),
            snapCoveTranslation_
                ? snapCoveTranslation_->text(QStringLiteral("annotation.toolbar.toolMenu"))
                : QStringLiteral("切换同类工具"),
            false);
        state.menuButton->setFixedSize(snapCoveChevronButtonWidth, snapCoveBarButtonHeight);
        state.menuButton->setIconSize(QSize(snapCoveChevronIconSize, snapCoveChevronIconSize));
        state.menuButton->setIcon(snapCoveAnnotationIcon(
            QStringLiteral("chevronDown"), snapCoveCurrentTheme().muted, snapCoveChevronIconSize));
        snapCoveChevronButtons_.append(state.menuButton);
        buttonLayout->addWidget(state.menuButton);

        auto* actionGroup = new QActionGroup(state.menu);
        actionGroup->setExclusive(true);
        for (const QString& toolId : toolIds)
        {
            const QString iconName = snapCoveToolIconName(toolId);
            QAction* action = state.menu->addAction(
                snapCoveThemedIcon(iconName, snapCoveCurrentTheme(), snapCoveBarIconSize),
                snapCoveToolDisplay(toolId));
            action->setCheckable(true);
            action->setProperty("snapCoveIconName", iconName);
            action->setProperty("snapCoveToolId", toolId);
            actionGroup->addAction(action);
            state.actions.append(action);
            connect(action, &QAction::triggered, this,
                    [this, toolId]
                    {
                        SnapCoveToolGroupState* groupState = snapCoveGroupForTool(toolId);
                        if (!groupState)
                        {
                            return;
                        }
                        snapCoveApplyGroupTool(*groupState, toolId);
                        if (groupState->button)
                        {
                            groupState->button->setChecked(true);
                        }
                        emit toolSelected(toolId);
                    });
        }
    }

    snapCoveToolGroups_.append(state);
    const int groupIndex = snapCoveToolGroups_.size() - 1;
    if (QToolButton* menuButton = snapCoveToolGroups_.at(groupIndex).menuButton)
    {
        connect(menuButton, &QToolButton::clicked, this,
                [this, groupIndex]
                {
                    if (groupIndex >= snapCoveToolGroups_.size())
                    {
                        return;
                    }
                    SnapCoveToolGroupState& current = snapCoveToolGroups_[groupIndex];
                    if (!current.menu || !current.menuButton)
                    {
                        return;
                    }
                    snapCoveSyncGroupMenu(current);
                    const int offset = current.button ? current.button->width() + 2 : 0;
                    QMenu* menu = current.menu;
                    menu->popup(current.menuButton->mapToGlobal(
                        QPoint(-offset, current.menuButton->height())));
                    snapcove::SnapCovePopupLayer::promoteVisiblePopups();
                });
    }
    snapCoveSyncGroupMenu(snapCoveToolGroups_[groupIndex]);
}

SnapCoveAnnotationToolBar::SnapCoveToolGroupState*
SnapCoveAnnotationToolBar::snapCoveGroupForTool(const QString& toolId)
{
    for (int index = 0; index < snapCoveToolGroups_.size(); ++index)
    {
        if (snapCoveToolGroups_.at(index).toolIds.contains(toolId))
        {
            return &snapCoveToolGroups_[index];
        }
    }
    return nullptr;
}

void SnapCoveAnnotationToolBar::snapCoveApplyGroupTool(SnapCoveToolGroupState& groupState,
                                                       const QString& toolId)
{
    if (!groupState.button || !groupState.toolIds.contains(toolId))
    {
        return;
    }
    groupState.currentToolId = toolId;
    const QString iconName = snapCoveToolIconName(toolId);
    groupState.button->setIcon(
        snapCoveInlineMode_
            ? snapCoveThemedIcon(iconName, snapCoveCurrentTheme(), snapCoveBarIconSize)
            : snapCoveAnnotationIcon(iconName, snapCoveSoftIconColor(snapCoveUiThemeFor(palette())),
                                     snapCoveBarIconSize));
    for (auto& entry : snapCoveIconButtons_)
    {
        if (entry.first == groupState.button)
        {
            entry.second = iconName;
            break;
        }
    }
    groupState.button->setToolTip(snapCoveToolDisplay(toolId));
    groupState.button->setProperty("snapCoveToolId", toolId);
    if (toolId == snapCoveRectToolId || toolId == snapCoveEllipseToolId)
    {
        snapCoveShapeToolId_ = toolId;
        if (snapCoveStylePanel_)
        {
            snapCoveStylePanel_->setShapeTools(toolId, snapCoveShapeToolIds());
        }
    }
    else if (toolId == snapCoveMosaicToolId || toolId == snapCoveAutoMosaicToolId ||
             toolId == snapCovePathMosaicToolId || toolId == snapCoveBrushBlurToolId ||
             toolId == snapCoveBlurToolId)
    {
        if (snapCoveStylePanel_)
        {
            snapCoveStylePanel_->setShapeTools(QString(), {});
            snapCoveStylePanel_->setPixelateTool(toolId);
        }
    }
    else if (snapCoveStylePanel_)
    {
        snapCoveStylePanel_->setShapeTools(QString(), {});
    }
    snapCoveSyncGroupMenu(groupState);
}

void SnapCoveAnnotationToolBar::snapCoveSyncGroupMenu(SnapCoveToolGroupState& groupState)
{
    for (QAction* action : groupState.actions)
    {
        if (!action)
        {
            continue;
        }
        action->setChecked(action->property("snapCoveToolId").toString() ==
                           groupState.currentToolId);
    }
}

void SnapCoveAnnotationToolBar::snapCoveSelectShape(const QString& toolId)
{
    SnapCoveToolGroupState* groupState = snapCoveGroupForTool(toolId);
    if (!groupState)
    {
        return;
    }
    snapCoveApplyGroupTool(*groupState, toolId);
}

QString SnapCoveAnnotationToolBar::snapCoveToolIconName(const QString& toolId) const
{
    if (snapCoveRegistry_)
    {
        for (const SnapCoveAnnotationToolDescriptor& descriptor : snapCoveRegistry_->tools())
        {
            if (descriptor.id == toolId)
            {
                return descriptor.iconName;
            }
        }
    }
    return toolId.section(QLatin1Char('.'), -1);
}

QStringList SnapCoveAnnotationToolBar::snapCoveShapeToolIds() const
{
    QStringList ids;
    if (snapCoveToolAllowed(snapCoveRectToolId))
    {
        ids << snapCoveRectToolId;
    }
    if (snapCoveToolAllowed(snapCoveEllipseToolId))
    {
        ids << snapCoveEllipseToolId;
    }
    return ids;
}

QToolButton* SnapCoveAnnotationToolBar::snapCoveAddToolButton(QHBoxLayout* layout,
                                                              QButtonGroup* group,
                                                              const QString& toolId)
{
    if (!snapCoveToolAllowed(toolId))
    {
        return nullptr;
    }
    SnapCoveAnnotationToolDescriptor descriptor;
    QString iconName;
    if (snapCoveRegistry_)
    {
        for (const SnapCoveAnnotationToolDescriptor& candidate : snapCoveRegistry_->tools())
        {
            if (candidate.id == toolId)
            {
                descriptor = candidate;
                iconName = candidate.iconName;
                break;
            }
        }
    }
    if (iconName.isEmpty())
    {
        return nullptr;
    }
    QToolButton* button = snapCoveCreateButton(toolId, iconName, snapCoveToolDisplay(toolId), true);
    group->addButton(button);
    layout->addWidget(button);
    snapCoveToolButtons_.append(button);
    return button;
}

QString SnapCoveAnnotationToolBar::snapCoveToolDisplay(const QString& toolId) const
{
    QString display;
    QString shortcut;
    if (snapCoveRegistry_)
    {
        for (const SnapCoveAnnotationToolDescriptor& descriptor : snapCoveRegistry_->tools())
        {
            if (descriptor.id == toolId)
            {
                display = snapCoveTranslation_
                              ? snapCoveTranslation_->text(descriptor.displayNameKey)
                              : descriptor.displayNameKey;
                shortcut = descriptor.shortcut;
                break;
            }
        }
    }
    if (display.isEmpty())
    {
        display = toolId.section(QLatin1Char('.'), -1);
    }
    return shortcut.isEmpty() ? display : QStringLiteral("%1 (%2)").arg(display, shortcut);
}

bool SnapCoveAnnotationToolBar::snapCoveToolAllowed(const QString& toolId) const
{
    if (!snapCoveRegistry_)
    {
        return false;
    }
    bool registered = false;
    for (const SnapCoveAnnotationToolDescriptor& descriptor : snapCoveRegistry_->tools())
    {
        if (descriptor.id == toolId)
        {
            registered = true;
            if (descriptor.hidden)
            {
                return false;
            }
            break;
        }
    }
    if (!registered)
    {
        return false;
    }
    return snapCoveAllowedTools_.isEmpty() || snapCoveAllowedTools_.contains(toolId);
}

QString SnapCoveAnnotationToolBar::currentShapeToolId() const
{
    return snapCoveShapeToolId_;
}

bool SnapCoveAnnotationToolBar::isInlineMode() const
{
    return snapCoveInlineMode_;
}

void SnapCoveAnnotationToolBar::paintEvent(QPaintEvent* event)
{
    QWidget::paintEvent(event);
    if (!snapCoveInlineMode_)
    {
        return;
    }
    const SnapCoveTheme theme = snapCoveCurrentTheme();
    QPainter painter(this);
    snapCovePaintFloatingBar(painter, QRectF(rect()), theme.background, theme.border,
                             QColor(0, 0, 0, 0), snapCoveBarRadius);
}

SnapCoveAnnotationToolBar::SnapCoveTheme SnapCoveAnnotationToolBar::snapCoveCurrentTheme() const
{
    return snapCoveUiThemeFor(qApp ? QApplication::palette() : palette());
}

void SnapCoveAnnotationToolBar::snapCoveApplyTheme()
{
    if (!snapCoveInlineMode_)
    {
        return;
    }
    if (snapCoveApplyingTheme_)
    {
        return;
    }
    snapCoveApplyingTheme_ = true;

    const SnapCoveTheme theme = snapCoveCurrentTheme();
    snapCoveApplyInlineStyle(theme);
    snapCoveApplyStyleCardTheme(theme);
    if (snapCoveMorePopup_)
    {
        static_cast<SnapCoveMorePopup*>(snapCoveMorePopup_)->setTheme(theme);
    }
    if (snapCoveMoveMarker_)
    {
        static_cast<SnapCoveMoveMarker*>(snapCoveMoveMarker_)
            ->setDotColor(theme.dark ? theme.muted.darker(130) : theme.border);
    }
    snapCoveRefreshIcons();
    update();

    snapCoveApplyingTheme_ = false;
}

void SnapCoveAnnotationToolBar::snapCoveApplyInlineStyle(const SnapCoveTheme& theme)
{
    setStyleSheet(QStringLiteral("QWidget#snapCoveInlineToolBar { background: transparent; }"
                                 "QWidget#snapCoveInlineToolBar QToolButton {"
                                 "  background-color: transparent;"
                                 "  border: none;"
                                 "  border-radius: 7px;"
                                 "}"
                                 "QWidget#snapCoveInlineToolBar QToolButton:hover {"
                                 "  background-color: %1;"
                                 "}"
                                 "QWidget#snapCoveInlineToolBar QToolButton:pressed {"
                                 "  background-color: %2;"
                                 "}"
                                 "QWidget#snapCoveInlineToolBar QToolButton:checked {"
                                 "  background-color: %3;"
                                 "}"
                                 "QWidget#snapCoveInlineToolBar QToolButton:disabled {"
                                 "  background-color: transparent;"
                                 "}")
                      .arg(theme.hover.name(), theme.pressed.name(), theme.checked.name()));
}

void SnapCoveAnnotationToolBar::snapCoveApplyStyleCardTheme(const SnapCoveTheme& theme)
{
    if (!snapCoveStyleCard_)
    {
        return;
    }
    auto* card = static_cast<SnapCoveFloatingCard*>(snapCoveStyleCard_);
    card->setCardTheme(theme, snapCoveStyleCardRadius);
}

QIcon SnapCoveAnnotationToolBar::snapCoveThemedIcon(const QString& name, const SnapCoveTheme& theme,
                                                    int targetSize) const
{
    return snapCoveAnnotationIcon(name, snapCoveSoftIconColor(theme), targetSize);
}

void SnapCoveAnnotationToolBar::snapCoveRefreshIcons()
{
    if (!snapCoveInlineMode_)
    {
        return;
    }
    const SnapCoveTheme theme = snapCoveCurrentTheme();
    for (const auto& entry : snapCoveIconButtons_)
    {
        if (snapCoveChevronButtons_.contains(entry.first))
        {
            continue;
        }
        if (entry.first && !entry.second.isEmpty())
        {
            entry.first->setIcon(snapCoveThemedIcon(entry.second, theme, snapCoveBarIconSize));
        }
    }
    for (QToolButton* chevron : snapCoveChevronButtons_)
    {
        if (chevron)
        {
            chevron->setIcon(snapCoveAnnotationIcon(QStringLiteral("chevronDown"), theme.muted,
                                                    snapCoveChevronIconSize));
        }
    }
    for (const SnapCoveToolGroupState& groupState : snapCoveToolGroups_)
    {
        for (QAction* action : groupState.actions)
        {
            if (!action)
            {
                continue;
            }
            const QString iconName = action->property("snapCoveIconName").toString();
            if (!iconName.isEmpty())
            {
                action->setIcon(snapCoveThemedIcon(iconName, theme, snapCoveBarIconSize));
            }
        }
    }
}

void SnapCoveAnnotationToolBar::changeEvent(QEvent* event)
{
    QWidget::changeEvent(event);
    if (event->type() == QEvent::PaletteChange || event->type() == QEvent::ApplicationPaletteChange)
    {
        snapCoveApplyTheme();
        return;
    }
    if (event->type() == QEvent::ScreenChangeInternal)
    {
        snapCoveSyncScreenScale();
    }
}

QToolButton* SnapCoveAnnotationToolBar::snapCoveCreateButton(const QString& toolId,
                                                             const QString& iconName,
                                                             const QString& tooltip, bool checkable)
{
    auto* button = new QToolButton(this);
    button->setAutoRaise(true);
    button->setCheckable(checkable);
    button->setToolButtonStyle(Qt::ToolButtonIconOnly);
    button->setIconSize(QSize(snapCoveBarIconSize, snapCoveBarIconSize));
    button->setIcon(
        snapCoveInlineMode_
            ? snapCoveThemedIcon(iconName, snapCoveCurrentTheme(), snapCoveBarIconSize)
            : snapCoveAnnotationIcon(iconName, snapCoveSoftIconColor(snapCoveUiThemeFor(palette())),
                                     snapCoveBarIconSize));
    if (snapCoveInlineMode_)
    {
        snapCoveIconButtons_.append(qMakePair(button, iconName));
    }
    button->setToolTip(tooltip);
    button->setAttribute(Qt::WA_AlwaysShowToolTips, true);
    button->setFixedSize(snapCoveBarButtonWidth, snapCoveBarButtonHeight);
    button->setCursor(Qt::PointingHandCursor);
    button->setProperty("snapCoveToolId", toolId);
    button->setProperty("snapCoveBarButton", true);
    if (snapCoveInlineMode_)
    {
        button->setFocusPolicy(Qt::NoFocus);
    }
    if (checkable)
    {
        connect(button, &QToolButton::clicked, this, [this, button]
                { emit toolSelected(button->property("snapCoveToolId").toString()); });
    }
    return button;
}

void SnapCoveAnnotationToolBar::setCurrentTool(const QString& toolId)
{
    if (SnapCoveToolGroupState* groupState = snapCoveGroupForTool(toolId))
    {
        snapCoveApplyGroupTool(*groupState, toolId);
        if (groupState->button)
        {
            groupState->button->setChecked(true);
        }
        return;
    }
    for (QToolButton* button : snapCoveToolButtons_)
    {
        if (!button)
        {
            continue;
        }
        const QString buttonId = button->property("snapCoveToolId").toString();
        if (buttonId == toolId)
        {
            button->setChecked(true);
        }
    }
}

void SnapCoveAnnotationToolBar::setUndoState(bool canUndo, bool canRedo)
{
    if (snapCoveUndoButton_)
    {
        snapCoveUndoButton_->setEnabled(canUndo);
    }
    if (snapCoveRedoButton_)
    {
        snapCoveRedoButton_->setEnabled(canRedo);
    }
}

bool SnapCoveAnnotationToolBar::showBar(const QString& reason)
{
    if (!snapCoveInlineMode_)
    {
        return isVisible();
    }
    snapCoveHideReasons_.remove(reason.isEmpty() ? snapCoveDefaultHideReason : reason);
    snapCoveApplyVisibility();
    return isVisible();
}

bool SnapCoveAnnotationToolBar::hideBar(const QString& reason)
{
    if (!snapCoveInlineMode_)
    {
        return isVisible();
    }
    snapCoveHideReasons_.insert(reason.isEmpty() ? snapCoveDefaultHideReason : reason);
    snapCoveApplyVisibility();
    return isVisible();
}

bool SnapCoveAnnotationToolBar::isBarShown() const
{
    return snapCoveHideReasons_.isEmpty();
}

QStringList SnapCoveAnnotationToolBar::hideReasons() const
{
    QStringList reasons = snapCoveHideReasons_.values();
    std::sort(reasons.begin(), reasons.end());
    return reasons;
}

void SnapCoveAnnotationToolBar::snapCoveApplyVisibility()
{
    if (!snapCoveInlineMode_)
    {
        return;
    }
    const bool shouldShow = snapCoveHideReasons_.isEmpty();
    if (shouldShow == QWidget::isVisible())
    {
        return;
    }
    if (shouldShow)
    {
        QWidget::setVisible(true);
        raiseBar();
    }
    else
    {
        if (snapCoveMorePopup_)
        {
            snapCoveMorePopup_->hide();
        }
        setStylePanelVisible(false);
        QWidget::setVisible(false);
    }
}

void SnapCoveAnnotationToolBar::setPrimaryRefRect(const QRect& globalRect)
{
    if (snapCovePrimaryRefRect_ == globalRect)
    {
        return;
    }
    snapCovePrimaryRefRect_ = globalRect;
    if (!snapCoveArrangeManual_)
    {
        readjust(false);
    }
}

QRect SnapCoveAnnotationToolBar::primaryRefRect() const
{
    return snapCovePrimaryRefRect_;
}

void SnapCoveAnnotationToolBar::setSecondaryRefRect(const QRect& globalRect)
{
    if (snapCoveSecondaryRefRect_ == globalRect)
    {
        return;
    }
    snapCoveSecondaryRefRect_ = globalRect;
    if (!snapCoveArrangeManual_)
    {
        readjust(false);
    }
}

QRect SnapCoveAnnotationToolBar::secondaryRefRect() const
{
    return snapCoveSecondaryRefRect_;
}

void SnapCoveAnnotationToolBar::setLimitRefRect(const QRect& globalRect)
{
    if (snapCoveLimitRefRect_ == globalRect)
    {
        return;
    }
    snapCoveLimitRefRect_ = globalRect;
    if (!snapCoveArrangeManual_)
    {
        readjust(false);
    }
}

QRect SnapCoveAnnotationToolBar::limitRefRect() const
{
    return snapCoveLimitRefRect_;
}

QRect SnapCoveAnnotationToolBar::snapCoveAvailableRect() const
{
    if (!snapCoveSecondaryRefRect_.isEmpty())
    {
        return snapCoveSecondaryRefRect_;
    }
    const QPoint anchor =
        snapCovePrimaryRefRect_.isEmpty() ? QCursor::pos() : snapCovePrimaryRefRect_.center();
    const QScreen* screen = QGuiApplication::screenAt(anchor);
    if (!screen)
    {
        screen = QGuiApplication::primaryScreen();
    }
    return screen ? screen->availableGeometry() : QRect(0, 0, 1920, 1080);
}

void SnapCoveAnnotationToolBar::snapCoveReadjustPos()
{
    if (!snapCoveInlineMode_)
    {
        return;
    }
    if (snapCoveArrangeManual_)
    {
        return;
    }
    if (!isVisible())
    {
        return;
    }
    const QSize barSize = size();
    if (barSize.isEmpty() || snapCovePrimaryRefRect_.isEmpty())
    {
        return;
    }
    const SnapCoveActionsBarPlacementResult placement = snapCovePlaceActionsBar(
        barSize, snapCovePrimaryRefRect_, snapCoveAvailableRect(), snapCoveLimitRefRect_);
    if (placement.rect.isValid())
    {
        move(placement.rect.topLeft() - snapCoveHostOrigin_);
        snapCoveSyncScreenScale();
        QTimer::singleShot(0, this, [this] { snapCoveSyncScreenScale(); });
    }
}

void SnapCoveAnnotationToolBar::snapCoveSyncScreenScale()
{
    if (!snapCoveInlineMode_ || snapCoveScaleSyncing_)
    {
        return;
    }
    const QScreen* target = screen();
    if (!target)
    {
        target = QGuiApplication::primaryScreen();
    }
    const qreal dpr = target ? target->devicePixelRatio() : 1.0;
    if (qFuzzyCompare(dpr, snapCoveLastDpr_))
    {
        return;
    }
    snapCoveLastDpr_ = dpr;
    snapCoveScaleSyncing_ = true;
    const QSize keep = size();
    resize(keep.width() + 1, keep.height());
    resize(keep);
    snapCoveScaleSyncing_ = false;
    update();
}

void SnapCoveAnnotationToolBar::readjust(bool immediately)
{
    if (immediately)
    {
        snapCoveReadjustPos();
        return;
    }
    if (!snapCoveInlineMode_ || !snapCoveReadjustTimer_)
    {
        return;
    }
    snapCoveReadjustTimer_->start();
}

bool SnapCoveAnnotationToolBar::isArrangeManual() const
{
    return snapCoveArrangeManual_;
}

void SnapCoveAnnotationToolBar::resetArrange()
{
    snapCoveArrangeManual_ = false;
    snapCoveReadjustPos();
}

void SnapCoveAnnotationToolBar::setHostOrigin(const QPoint& globalOrigin)
{
    snapCoveHostOrigin_ = globalOrigin;
}

bool SnapCoveAnnotationToolBar::isHosted() const
{
    return snapCoveInlineMode_ && parentWidget() != nullptr;
}

void SnapCoveAnnotationToolBar::raiseBar()
{
    if (!snapCoveInlineMode_ || !isVisible())
    {
        return;
    }
    if (!isHosted())
    {
        snapcove::setWindowTopmost(quintptr(winId()), true);
    }
    raise();
    if (snapCoveStylePopup_ && snapCoveStylePopup_->isVisible())
    {
        snapCoveStylePopup_->raise();
        if (!isHosted())
        {
            snapcove::setWindowTopmost(quintptr(snapCoveStylePopup_->winId()), true);
        }
    }
    if (!isHosted())
    {
        snapcove::SnapCovePopupLayer::promoteVisiblePopups();
    }
}

void SnapCoveAnnotationToolBar::showEvent(QShowEvent* event)
{
    QWidget::showEvent(event);
    ensurePolished();
    adjustSize();
    snapCoveReadjustPos();
    if (isStylePanelVisible())
    {
        snapCovePositionStylePanel();
    }
    raiseBar();
}

void SnapCoveAnnotationToolBar::moveEvent(QMoveEvent* event)
{
    QWidget::moveEvent(event);
    if (isStylePanelVisible())
    {
        snapCovePositionStylePanel();
    }
    if (snapCoveMorePopup_ && snapCoveMorePopup_->isVisible())
    {
        snapCovePositionMorePopup();
    }
}

void SnapCoveAnnotationToolBar::mousePressEvent(QMouseEvent* event)
{
    if (snapCoveInlineMode_ && event->button() == Qt::LeftButton)
    {
#if defined(Q_OS_LINUX) || defined(Q_OS_FREEBSD)
        if (!isHosted() && snapCoveIsWaylandSession())
        {
            if (QWindow* handle = windowHandle())
            {
                if (handle->startSystemMove())
                {
                    snapCoveArrangeManual_ = true;
                    event->accept();
                    return;
                }
            }
        }
#endif
        snapCoveDragging_ = true;
        snapCoveDragOffset_ = event->globalPosition().toPoint() - pos() - snapCoveHostOrigin_;
        event->accept();
        return;
    }
    QWidget::mousePressEvent(event);
}

void SnapCoveAnnotationToolBar::mouseMoveEvent(QMouseEvent* event)
{
    if (snapCoveInlineMode_ && snapCoveDragging_ && (event->buttons() & Qt::LeftButton))
    {
        snapCoveArrangeManual_ = true;
        move(event->globalPosition().toPoint() - snapCoveDragOffset_ - snapCoveHostOrigin_);
        event->accept();
        return;
    }
    QWidget::mouseMoveEvent(event);
}

void SnapCoveAnnotationToolBar::mouseReleaseEvent(QMouseEvent* event)
{
    if (event->button() == Qt::LeftButton && snapCoveDragging_)
    {
        snapCoveDragging_ = false;
        event->accept();
        return;
    }
    QWidget::mouseReleaseEvent(event);
}

void SnapCoveAnnotationToolBar::mouseDoubleClickEvent(QMouseEvent* event)
{
    if (snapCoveInlineMode_ && event->button() == Qt::LeftButton)
    {
        resetArrange();
        event->accept();
        return;
    }
    QWidget::mouseDoubleClickEvent(event);
}

bool SnapCoveAnnotationToolBar::eventFilter(QObject* watched, QEvent* event)
{
    if (snapCoveStylePopup_ && snapCoveStylePopupDragging_ && !QApplication::activeModalWidget())
    {
        switch (event->type())
        {
        case QEvent::MouseMove:
        {
            auto* mouse = static_cast<QMouseEvent*>(event);
            if (!(mouse->buttons() & Qt::LeftButton))
            {
                endStylePopupDrag();
                break;
            }
            snapCoveStylePopup_->move(mouse->globalPosition().toPoint() -
                                      snapCoveStylePopupDragOffset_ - snapCoveHostOrigin_);
            mouse->accept();
            return true;
        }
        case QEvent::MouseButtonRelease:
        {
            auto* mouse = static_cast<QMouseEvent*>(event);
            if (mouse->button() == Qt::LeftButton)
            {
                endStylePopupDrag();
                mouse->accept();
                return true;
            }
            break;
        }
        default:
            break;
        }
    }

    if (snapCoveStylePopup_ && (watched == snapCoveStylePopup_ || watched == snapCoveStyleCard_ ||
                                watched == snapCoveStylePanel_))
    {
        switch (event->type())
        {
        case QEvent::MouseButtonPress:
        {
            auto* mouse = static_cast<QMouseEvent*>(event);
            if (mouse->button() == Qt::LeftButton)
            {
                beginStylePopupDrag(mouse->globalPosition().toPoint());
                mouse->accept();
                return true;
            }
            break;
        }
        case QEvent::MouseMove:
        {
            auto* mouse = static_cast<QMouseEvent*>(event);
            if (snapCoveStylePopupDragging_ && (mouse->buttons() & Qt::LeftButton))
            {
                snapCoveStylePopup_->move(mouse->globalPosition().toPoint() -
                                          snapCoveStylePopupDragOffset_);
                mouse->accept();
                return true;
            }
            break;
        }
        case QEvent::MouseButtonRelease:
        {
            auto* mouse = static_cast<QMouseEvent*>(event);
            if (snapCoveStylePopupDragging_ && mouse->button() == Qt::LeftButton)
            {
                endStylePopupDrag();
                mouse->accept();
                return true;
            }
            break;
        }
        case QEvent::MouseButtonDblClick:
        {
            auto* mouse = static_cast<QMouseEvent*>(event);
            if (mouse->button() == Qt::LeftButton)
            {
                snapCoveStylePopupManual_ = false;
                endStylePopupDrag();
                snapCovePositionStylePanel();
                mouse->accept();
                return true;
            }
            break;
        }
        default:
            break;
        }
    }
    return QWidget::eventFilter(watched, event);
}

QRect SnapCoveAnnotationToolBar::stylePanelGlobalRect() const
{
    if (!snapCoveStylePopup_ || !snapCoveStylePopup_->isVisible())
    {
        return {};
    }
    return QRect(snapCoveStylePopup_->mapToGlobal(QPoint(0, 0)), snapCoveStylePopup_->size());
}

bool SnapCoveAnnotationToolBar::isStylePopupDragging() const
{
    return snapCoveStylePopupDragging_;
}

QWidget* SnapCoveAnnotationToolBar::stylePopupWindow() const
{
    return snapCoveStylePopup_;
}

void SnapCoveAnnotationToolBar::beginStylePopupDrag(const QPoint& globalPress)
{
    if (!snapCoveStylePopup_ || !snapCoveStylePopup_->isVisible())
    {
        return;
    }
    snapCoveStylePopupDragging_ = true;
    snapCoveStylePopupManual_ = true;
    snapCoveStylePopupDragOffset_ = globalPress - snapCoveStylePopup_->pos() - snapCoveHostOrigin_;
    snapCoveRaiseStylePopupToTop();
    snapCoveGrabStylePopupMouse();
    if (qApp)
    {
        qApp->installEventFilter(this);
    }
    SNAPCOVE_LOG_INFO(logcategory::Ui, QStringLiteral("样式弹窗拖动开始 offset=(%1,%2)")
                                           .arg(snapCoveStylePopupDragOffset_.x())
                                           .arg(snapCoveStylePopupDragOffset_.y()));
}

void SnapCoveAnnotationToolBar::moveStylePopupDragTo(const QPoint& globalPos)
{
    if (!snapCoveStylePopup_ || !snapCoveStylePopupDragging_)
    {
        return;
    }
    snapCoveStylePopup_->move(globalPos - snapCoveStylePopupDragOffset_ - snapCoveHostOrigin_);
}

void SnapCoveAnnotationToolBar::endStylePopupDrag()
{
    if (snapCoveStylePopupDragging_)
    {
        SNAPCOVE_LOG_INFO(logcategory::Ui, QStringLiteral("样式弹窗拖动结束 pos=(%1,%2)")
                                               .arg(snapCoveStylePopup_->pos().x())
                                               .arg(snapCoveStylePopup_->pos().y()));
    }
    snapCoveStylePopupDragging_ = false;
    snapCoveReleaseStylePopupMouse();
    if (qApp)
    {
        qApp->removeEventFilter(this);
    }
}

void SnapCoveAnnotationToolBar::snapCoveGrabStylePopupMouse()
{
    if (!snapCoveStylePopup_ || snapCoveStylePopupGrabbed_)
    {
        return;
    }
    snapCoveStylePopup_->grabMouse();
    snapCoveStylePopupGrabbed_ = true;
    snapCoveStylePopupNativeCaptured_ =
        snapcove::setWindowMouseCapture(quintptr(snapCoveStylePopup_->winId()), true);
}

void SnapCoveAnnotationToolBar::snapCoveReleaseStylePopupMouse()
{
    if (!snapCoveStylePopup_ || !snapCoveStylePopupGrabbed_)
    {
        return;
    }
    snapCoveStylePopup_->releaseMouse();
    snapCoveStylePopupGrabbed_ = false;
    if (snapCoveStylePopupNativeCaptured_ &&
        snapCoveStylePopup_->testAttribute(Qt::WA_WState_Created))
    {
        snapcove::setWindowMouseCapture(quintptr(snapCoveStylePopup_->winId()), false);
    }
    snapCoveStylePopupNativeCaptured_ = false;
}

void SnapCoveAnnotationToolBar::snapCoveRaiseStylePopupToTop()
{
    if (!snapCoveStylePopup_ || !snapCoveStylePopup_->isVisible())
    {
        return;
    }
    snapCoveStylePopup_->raise();
    if (!isHosted())
    {
        snapcove::setWindowTopmost(quintptr(snapCoveStylePopup_->winId()), true);
        snapcove::SnapCovePopupLayer::promoteVisiblePopups();
    }
}

}
