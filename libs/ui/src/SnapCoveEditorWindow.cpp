// @Author      ：幸运锦鲤
// @Time        : 2026-11-12
// @version     : C++
// @Update time : 2026-12-23
// @Description : 截图编辑窗口实现

#include <snapcove/SnapCoveEditorWindow.h>

#include <snapcove/SnapCoveAnnotationDocument.h>
#include <snapcove/SnapCoveAnnotationIcons.h>
#include <snapcove/SnapCoveAnnotationItem.h>
#include <snapcove/SnapCoveAnnotationPropertyPanel.h>
#include <snapcove/SnapCoveAnnotationRegistryInterface.h>
#include <snapcove/SnapCoveAnnotationScene.h>
#include <snapcove/SnapCoveAnnotationToolBar.h>
#include <snapcove/SnapCoveAnnotationToolInterface.h>
#include <snapcove/SnapCoveAnnotationView.h>
#include <snapcove/SnapCoveAsyncCopy.h>
#include <snapcove/SnapCoveConfigServiceInterface.h>
#include <snapcove/SnapCoveCrashHandler.h>
#include <snapcove/SnapCoveEventBusInterface.h>
#include <snapcove/SnapCoveHistoryPreview.h>
#include <snapcove/SnapCoveHistoryServiceInterface.h>
#include <snapcove/SnapCoveInlineHost.h>
#include <snapcove/SnapCoveShotHistoryKeys.h>
#include <snapcove/SnapCoveLog.h>
#include <snapcove/SnapCoveLinuxSession.h>
#include <snapcove/SnapCoveMemory.h>
#include <snapcove/SnapCoveOutputServiceInterface.h>
#include <snapcove/SnapCoveOutputSettings.h>
#include <snapcove/SnapCovePlatformFont.h>
#include <snapcove/SnapCovePopupLayer.h>
#include <snapcove/SnapCoveSafeForeground.h>
#include <snapcove/SnapCoveTranslateTypes.h>
#include <snapcove/SnapCoveTranslationInterface.h>
#include <snapcove/SnapCoveWindowLevel.h>

#include <QAbstractButton>
#include <QAbstractSpinBox>
#include <QApplication>
#include <QCloseEvent>
#include <QComboBox>
#include <QCursor>
#include <QElapsedTimer>
#include <QEvent>
#include <QFile>
#include <QFontMetricsF>
#include <QFrame>
#include <QGraphicsPixmapItem>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QJsonArray>
#include <QJsonDocument>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QMouseEvent>
#include <QPaintEvent>
#include <QPointer>
#include <QPainter>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QResizeEvent>
#include <QScopeGuard>
#include <QScreen>
#include <QScrollBar>
#include <QShortcut>
#include <QTextEdit>
#include <QTimer>
#include <QToolButton>
#include <QTransform>
#include <QUndoStack>
#include <QUuid>
#include <QVBoxLayout>
#include <QVariantMap>
#include <QWheelEvent>
#include <QWindow>

#include <algorithm>
#include <cmath>
#include <utility>

#if defined(Q_OS_WIN)
#include <windows.h>
#endif

namespace snapcove
{

namespace
{

const QString snapCoveConstrainKey =
    QStringLiteral("snapcove.plugins.com.snapcove.annotation.constrainToCanvas");

class SnapCoveDialogDragFilter final : public QObject
{
  public:
    explicit SnapCoveDialogDragFilter(QWidget* dialog) : snapCoveDialog_(dialog) {}

  protected:
    bool eventFilter(QObject* watched, QEvent* event) override
    {
        switch (event->type())
        {
        case QEvent::MouseButtonPress:
        {
            auto* mouse = static_cast<QMouseEvent*>(event);
            if (mouse->button() != Qt::LeftButton || !snapCoveDialog_)
            {
                break;
            }
            if (qobject_cast<QAbstractButton*>(watched))
            {
                break;
            }
            snapCoveDragging_ = true;
            snapCoveOffset_ =
                mouse->globalPosition().toPoint() - snapCoveDialog_->frameGeometry().topLeft();
            break;
        }
        case QEvent::MouseMove:
            if (snapCoveDragging_ && snapCoveDialog_)
            {
                auto* mouse = static_cast<QMouseEvent*>(event);
                snapCoveDialog_->move(mouse->globalPosition().toPoint() - snapCoveOffset_);
                return true;
            }
            break;
        case QEvent::MouseButtonRelease:
            snapCoveDragging_ = false;
            break;
        default:
            break;
        }
        return false;
    }

  private:
    QWidget* snapCoveDialog_ = nullptr;
    bool snapCoveDragging_ = false;
    QPoint snapCoveOffset_;
};

struct SnapCoveShortcutHintEntry
{
    QString key;
    QString description;
};

class SnapCoveInlineFrameOverlay final : public QWidget
{
  public:
    SnapCoveInlineFrameOverlay(QWidget* parent, QVector<SnapCoveShortcutHintEntry> hintRows,
                               bool drawFrame)
        : QWidget(parent), snapCoveHintRows_(std::move(hintRows)), snapCoveDrawFrame_(drawFrame)
    {
        setObjectName(QStringLiteral("snapCoveInlineFrameOverlay"));
        setAttribute(Qt::WA_TransparentForMouseEvents, true);
        setAttribute(Qt::WA_NoSystemBackground, true);
        setFocusPolicy(Qt::NoFocus);
    }

    QSize snapCoveHintWidgetSize() const
    {
        if (snapCoveHintRows_.isEmpty())
        {
            return QSize();
        }
        QFont keyFont(snapCoveUiFontFamily(), 8);
        keyFont.setBold(true);
        QFont descriptionFont(snapCoveUiFontFamily(), 9);
        const QFontMetricsF keyMetrics(keyFont);
        const QFontMetricsF descriptionMetrics(descriptionFont);
        const qreal panelPaddingX = 14.0;
        const qreal panelPaddingY = 12.0;
        const qreal keyPaddingX = 9.0;
        const qreal keyPaddingY = 4.0;
        const qreal columnGap = 12.0;
        const qreal rowGap = 5.0;
        const qreal rowHeight =
            std::max(keyMetrics.height() + keyPaddingY * 2.0, descriptionMetrics.height() + 4.0);
        qreal keyColumnWidth = 0.0;
        qreal descriptionColumnWidth = 0.0;
        for (const SnapCoveShortcutHintEntry& row : snapCoveHintRows_)
        {
            keyColumnWidth =
                std::max(keyColumnWidth, keyMetrics.horizontalAdvance(row.key) + keyPaddingX * 2.0);
            descriptionColumnWidth = std::max(
                descriptionColumnWidth, descriptionMetrics.horizontalAdvance(row.description));
        }
        const int rowCount = snapCoveHintRows_.size();
        const qreal panelWidth =
            panelPaddingX * 2.0 + keyColumnWidth + columnGap + descriptionColumnWidth;
        const qreal panelHeight =
            panelPaddingY * 2.0 + rowHeight * rowCount + rowGap * (rowCount - 1);
        const qreal margin = 18.0;
        return QSize(static_cast<int>(std::ceil(panelWidth + margin * 2.0)),
                     static_cast<int>(std::ceil(panelHeight + margin * 2.0)));
    }

  protected:
    void paintEvent(QPaintEvent*) override
    {
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing, false);
        painter.setBrush(Qt::NoBrush);

        if (snapCoveDrawFrame_)
        {
            const QRectF bounds(1.5, 1.5, width() - 3.0, height() - 3.0);
            painter.setPen(QPen(QColor(255, 255, 255, 160), 3.0));
            painter.drawRect(bounds.adjusted(0.5, 0.5, -0.5, -0.5));
            painter.setPen(QPen(QColor(59, 130, 246), 1.5));
            painter.drawRect(bounds.adjusted(1.0, 1.0, -1.0, -1.0));

            const qreal handleSize = 9.0;
            const qreal inset = 7.0;
            const QPointF points[] = {QPointF(inset, inset),
                                      QPointF(width() / 2.0, inset),
                                      QPointF(width() - inset, inset),
                                      QPointF(width() - inset, height() / 2.0),
                                      QPointF(width() - inset, height() - inset),
                                      QPointF(width() / 2.0, height() - inset),
                                      QPointF(inset, height() - inset),
                                      QPointF(inset, height() / 2.0)};
            painter.setRenderHint(QPainter::Antialiasing, true);
            painter.setPen(QPen(QColor(59, 130, 246), 1.0));
            painter.setBrush(QColor(255, 255, 255));
            for (const QPointF& point : points)
            {
                painter.drawRect(QRectF(point.x() - handleSize / 2.0,
                                        point.y() - handleSize / 2.0, handleSize, handleSize));
            }
        }

        snapCoveDrawShortcutHint(painter);
    }

  private:
    void snapCoveDrawShortcutHint(QPainter& painter)
    {
        if (snapCoveHintRows_.isEmpty())
        {
            return;
        }

        QFont keyFont(snapCoveUiFontFamily(), 8);
        keyFont.setBold(true);
        QFont descriptionFont(snapCoveUiFontFamily(), 9);
        const QFontMetricsF keyMetrics(keyFont);
        const QFontMetricsF descriptionMetrics(descriptionFont);

        const qreal panelPaddingX = 14.0;
        const qreal panelPaddingY = 12.0;
        const qreal keyPaddingX = 9.0;
        const qreal keyPaddingY = 4.0;
        const qreal columnGap = 12.0;
        const qreal rowGap = 5.0;
        const qreal rowHeight =
            std::max(keyMetrics.height() + keyPaddingY * 2.0, descriptionMetrics.height() + 4.0);
        const qreal margin = 18.0;

        qreal keyColumnWidth = 0.0;
        qreal descriptionColumnWidth = 0.0;
        for (const SnapCoveShortcutHintEntry& row : snapCoveHintRows_)
        {
            keyColumnWidth =
                std::max(keyColumnWidth, keyMetrics.horizontalAdvance(row.key) + keyPaddingX * 2.0);
            descriptionColumnWidth =
                std::max(descriptionColumnWidth, descriptionMetrics.horizontalAdvance(row.description));
        }

        const int rowCount = snapCoveHintRows_.size();
        const qreal panelWidth =
            panelPaddingX * 2.0 + keyColumnWidth + columnGap + descriptionColumnWidth;
        const qreal panelHeight =
            panelPaddingY * 2.0 + rowHeight * rowCount + rowGap * (rowCount - 1);
        if (panelWidth + margin * 2.0 > width() || panelHeight + margin * 2.0 > height())
        {
            return;
        }

        const QRectF panel(margin, height() - panelHeight - margin, panelWidth, panelHeight);
        painter.save();
        painter.setRenderHint(QPainter::Antialiasing, true);
        painter.setPen(QPen(QColor(255, 255, 255, 30), 1.0));
        painter.setBrush(QColor(18, 18, 20, 214));
        painter.drawRoundedRect(panel.adjusted(0.5, 0.5, -0.5, -0.5), 10.0, 10.0);

        qreal rowTop = panel.top() + panelPaddingY;
        for (const SnapCoveShortcutHintEntry& row : snapCoveHintRows_)
        {
            const qreal keyHeight = keyMetrics.height() + keyPaddingY * 2.0;
            const QRectF keyRect(panel.left() + panelPaddingX,
                                 rowTop + (rowHeight - keyHeight) / 2.0, keyColumnWidth, keyHeight);
            painter.setPen(Qt::NoPen);
            painter.setBrush(QColor(255, 255, 255, 236));
            painter.drawRoundedRect(keyRect, 5.0, 5.0);

            painter.setFont(keyFont);
            painter.setPen(QColor(24, 24, 27));
            painter.drawText(keyRect, Qt::AlignCenter, row.key);

            painter.setFont(descriptionFont);
            painter.setPen(QColor(210, 214, 222));
            const QRectF descriptionRect(panel.left() + panelPaddingX + keyColumnWidth + columnGap,
                                         rowTop,
                                         panel.right() - panelPaddingX - keyColumnWidth -
                                             columnGap - panelPaddingX,
                                         rowHeight);
            painter.drawText(descriptionRect, Qt::AlignVCenter | Qt::AlignLeft, row.description);

            rowTop += rowHeight + rowGap;
        }
        painter.restore();
    }

    QVector<SnapCoveShortcutHintEntry> snapCoveHintRows_;
    bool snapCoveDrawFrame_ = true;
};

QPushButton* snapCoveCreateOutputButton(QWidget* parent, const QString& iconName,
                                        const QString& text)
{
    auto* button = new QPushButton(parent);
    QColor color = parent->palette().color(QPalette::ButtonText);
    button->setIcon(snapCoveAnnotationIcon(iconName, color, 18));
    button->setIconSize(QSize(18, 18));
    button->setText(text);
    button->setMinimumHeight(30);
    return button;
}

qreal snapCoveLiveScaleForRect(const QRect& dip, const QRect& physical)
{
    if (dip.isEmpty() || physical.isEmpty() || physical.width() <= 0)
    {
        return 1.0;
    }
    const qreal scale = qreal(dip.width()) / qreal(physical.width());
    if (!std::isfinite(scale) || scale <= 0.0)
    {
        return 1.0;
    }
    return scale;
}

}

SnapCoveEditorWindow::SnapCoveEditorWindow(SnapCoveAnnotationRegistryInterface* registry,
                                           SnapCoveOutputServiceInterface* output,
                                           SnapCoveConfigServiceInterface* config,
                                           SnapCoveTranslationInterface* translation,
                                           SnapCoveHistoryServiceInterface* history,
                                           const SnapCoveEditorRequest& request, QWidget* parent,
                                           SnapCoveEventBusInterface* events)
    : QWidget(parent), snapCoveRegistry_(registry), snapCoveOutput_(output),
      snapCoveConfig_(config), snapCoveTranslation_(translation), snapCoveHistory_(history),
      snapCoveEvents_(events), snapCoveRequest_(request), snapCoveImagePath_(request.imagePath),
      snapCoveInlineMode_(request.inlineMode && !request.inlineGeometryDip.isEmpty() &&
                          request.image.width() > 0 && request.image.height() > 0),
      snapCovePinEditMode_(snapCoveInlineMode_ && request.pinEditMode)
{
    snapCoveLiveSelection_ =
        snapCoveInlineMode_ && !snapCovePinEditMode_ && request.liveSelection &&
        !request.desktopImage.isNull() && !request.desktopGeometryPhysical.isEmpty() &&
        !request.selectionPhysical.isEmpty() &&
        (bool(request.inlineSelectionChanged) || bool(request.inlineSelectionChangedPhysical));
    if (snapCoveLiveSelection_)
    {
        snapCoveSelectionDip_ = request.inlineGeometryDip;
        snapCoveSelectionPhysical_ = request.selectionPhysical;
        snapCoveSelectionBoundsDip_ = request.selectionBoundsDip;
        snapCoveSelectionBoundsPhysical_ = request.selectionBoundsPhysical;
        if (snapCoveSelectionBoundsPhysical_.isEmpty())
        {
            for (const SnapCoveScreenInfo& screen : request.screens)
            {
                if (screen.geometryPx.isEmpty())
                {
                    continue;
                }
                snapCoveSelectionBoundsPhysical_ =
                    snapCoveSelectionBoundsPhysical_.isNull()
                        ? screen.geometryPx
                        : snapCoveSelectionBoundsPhysical_.united(screen.geometryPx);
            }
        }
        snapCoveDesktopGeometryPhysical_ = request.desktopGeometryPhysical;
        for (const SnapCoveScreenInfo& screen : request.screens)
        {
            if (screen.geometryPx.contains(snapCoveSelectionPhysical_.topLeft()))
            {
                snapCovePrimaryScreenPx_ = screen.geometryPx;
                break;
            }
        }
        if (snapCovePrimaryScreenPx_.isEmpty() && !request.screens.isEmpty())
        {
            snapCovePrimaryScreenPx_ = request.screens.first().geometryPx;
        }
        snapCoveLiveViewScale_ =
            snapCoveLiveScaleForRect(snapCoveSelectionDip_, snapCoveSelectionPhysical_);
    }

    if (!request.desktopImage.isNull())
    {
        snapCoveDesktopImage_ = request.desktopImage;
        const QRect selectionPhysical = request.selectionPhysical.isEmpty()
                                            ? snapCoveSelectionPhysical_
                                            : request.selectionPhysical;
        if (!selectionPhysical.isEmpty())
        {
            snapCoveDesktopSelectionPx_ =
                selectionPhysical.translated(-request.desktopGeometryPhysical.topLeft())
                    .normalized()
                    .intersected(QRect(QPoint(0, 0), snapCoveDesktopImage_.size()));
        }
    }

    setAttribute(Qt::WA_DeleteOnClose, true);
    snapCoveInlineHost_ = qobject_cast<SnapCoveInlineHost*>(parent);
    if (snapCoveInlineHost_)
    {
        qApp->installEventFilter(this);
        connect(snapCoveInlineHost_, &SnapCoveInlineHost::snapCoveHostGeometryChanged, this,
                &SnapCoveEditorWindow::snapCoveSyncHostGeometry);
    }
    if (snapCoveInlineMode_)
    {
        if (!snapCoveInlineHost_)
        {
            setWindowFlags(Qt::Tool | Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint);
        }

        setProperty("snapCoveCaptureChrome", true);
        setMinimumSize(1, 1);
    }
    else
    {
        setWindowFlag(Qt::WindowStaysOnTopHint, true);
        setWindowTitle(
            snapCoveText(QStringLiteral("editor.title"), QStringLiteral("SnapCove 标注")));
        setMinimumSize(720, 480);
    }

    snapCoveScene_ = new SnapCoveAnnotationScene();
    snapCoveScene_->setBackgroundImage(
        snapCoveLiveSelection_ ? request.desktopImage : request.image, !snapCoveInlineMode_);
    if (snapCoveInlineMode_)
    {
        snapCoveScene_->setBackgroundItemVisible(false);
    }

    snapCoveUndoStack_ = new QUndoStack(this);

    snapCoveBuildUi();

    snapCoveView_->setConstrainToCanvas(
        snapCoveConfigValue(snapCoveConfig_, snapCoveConstrainKey, true).toBool());

    snapCoveView_->setToolRegistry(snapCoveRegistry_);
    snapCoveView_->setScene(snapCoveScene_);

    connect(snapCoveToolBar_, &SnapCoveAnnotationToolBar::toolSelected, this,
            &SnapCoveEditorWindow::snapCoveApplyTool);
    connect(snapCoveToolBar_, &SnapCoveAnnotationToolBar::undoRequested, this,
            [this]
            {
                snapCoveCommitAllTextEdits();
                snapCoveUndoStack_->undo();
            });
    connect(snapCoveToolBar_, &SnapCoveAnnotationToolBar::redoRequested, this,
            [this]
            {
                snapCoveCommitAllTextEdits();
                snapCoveUndoStack_->redo();
            });
    connect(snapCoveToolBar_, &SnapCoveAnnotationToolBar::deleteRequested, this,
            [this] { snapCoveView_->deleteSelection(); });
    connect(snapCoveToolBar_, &SnapCoveAnnotationToolBar::clearRequested, this,
            &SnapCoveEditorWindow::snapCoveClear);
    connect(snapCoveToolBar_, &SnapCoveAnnotationToolBar::translateRequested, this,
            &SnapCoveEditorWindow::snapCoveRequestTranslate);
    if (snapCoveToolBar_->isInlineMode())
    {
        connect(snapCoveToolBar_, &SnapCoveAnnotationToolBar::copyRequested, this,
                &SnapCoveEditorWindow::snapCoveCopy);
        connect(snapCoveToolBar_, &SnapCoveAnnotationToolBar::copyAndCloseRequested, this,
                &SnapCoveEditorWindow::snapCoveCopyAndClose);
        connect(snapCoveToolBar_, &SnapCoveAnnotationToolBar::saveRequested, this,
                &SnapCoveEditorWindow::snapCoveSave);
        connect(snapCoveToolBar_, &SnapCoveAnnotationToolBar::closeRequested, this,
                &QWidget::close);
        connect(snapCoveToolBar_, &SnapCoveAnnotationToolBar::doneRequested, this,
                &SnapCoveEditorWindow::snapCoveFinishPinEdit);
        connect(snapCoveToolBar_, &SnapCoveAnnotationToolBar::pinRequested, this,
                &SnapCoveEditorWindow::snapCovePin);
        connect(snapCoveToolBar_, &SnapCoveAnnotationToolBar::longCaptureRequested, this,
                &SnapCoveEditorWindow::snapCoveRequestLongCapture);
        connect(snapCoveToolBar_, &SnapCoveAnnotationToolBar::screenRecordRequested, this,
                &SnapCoveEditorWindow::snapCoveRequestScreenRecord);
    }

    snapCoveTranslateTimeoutTimer_ = new QTimer(this);
    snapCoveTranslateTimeoutTimer_->setSingleShot(true);
    connect(snapCoveTranslateTimeoutTimer_, &QTimer::timeout, this,
            [this]
            {
                if (snapCoveTranslateRequestId_.isEmpty())
                {
                    return;
                }
                SNAPCOVE_LOG_WARN(logcategory::Ui, QStringLiteral("内联图片翻译超时"));
                snapCoveResetTranslateState();
                if (snapCoveOutput_)
                {
                    snapCoveOutput_->showToast(
                        snapCoveText(QStringLiteral("editor.error.translateTimeout"),
                                     QStringLiteral("翻译超时，请重试")));
                }
            });
    if (snapCoveEvents_)
    {
        snapCoveTranslateResultSubscription_ = snapCoveEvents_->subscribe(
            snapCoveTranslateImageResultTopic(),
            [this](const SnapCoveEvent& event) { snapCoveHandleTranslateResult(event.payload); });
    }

    connect(snapCoveView_, &SnapCoveAnnotationView::zoomChanged, this,
            &SnapCoveEditorWindow::snapCoveUpdateZoomLabel);
    connect(snapCoveView_, &SnapCoveAnnotationView::selectionStyleChanged, this,
            [this](const SnapCoveAnnotationStyle& style, bool hasSelection)
            {
                if (!hasSelection)
                {
                    snapCoveUpdateStyleContext(
                        style, snapCoveCapabilitiesForTool(snapCoveView_->toolId()), false);
                }
                else
                {
                    const QVector<SnapCoveAnnotationItem*> items =
                        snapCoveView_->selectedAnnotationItems();
                    snapCoveUpdateStyleContext(style, snapCoveCapabilitiesForItems(items), true);
                }
            });
    connect(snapCoveView_, &SnapCoveAnnotationView::toolRequested, this,
            &SnapCoveEditorWindow::snapCoveApplyTool);
    connect(snapCoveView_, &SnapCoveAnnotationView::requestClose, this, &QWidget::close);
    connect(snapCoveView_, &SnapCoveAnnotationView::cancelRequested, this,
            [this]
            {
                if (snapCoveView_)
                {
                    snapCoveView_->cancelTextEditing();
                }
                if (snapCovePinEditMode_)
                {
                    snapCoveFinishPinEdit();
                    return;
                }
                close();
            });
    connect(snapCoveView_, &SnapCoveAnnotationView::editingStateChanged, this,
            [this](bool editing)
            {
                if (snapCoveCopyButton_)
                {
                    snapCoveCopyButton_->setEnabled(!editing);
                }
                if (snapCoveSaveButton_)
                {
                    snapCoveSaveButton_->setEnabled(!editing);
                }
            });
    snapCoveView_->setProperty("snapCoveToolStyleHooked", true);
    connect(snapCoveView_, &SnapCoveAnnotationView::toolStyleAdjusted, this,
            &SnapCoveEditorWindow::snapCoveOnToolStyleAdjusted);

    if (snapCovePanel_)
    {
        connect(snapCovePanel_, &SnapCoveAnnotationPropertyPanel::styleEdited, this,
                &SnapCoveEditorWindow::snapCoveOnStyleEdited);
        connect(snapCovePanel_, &SnapCoveAnnotationPropertyPanel::resetRequested, this,
                &SnapCoveEditorWindow::snapCoveResetStyle);
    }

    connect(snapCoveUndoStack_, &QUndoStack::cleanChanged, this,
            &SnapCoveEditorWindow::snapCoveUpdateTitle);
    connect(snapCoveUndoStack_, &QUndoStack::canUndoChanged, this, [this](bool canUndo)
            { snapCoveToolBar_->setUndoState(canUndo, snapCoveUndoStack_->canRedo()); });
    connect(snapCoveUndoStack_, &QUndoStack::canRedoChanged, this, [this](bool canRedo)
            { snapCoveToolBar_->setUndoState(snapCoveUndoStack_->canUndo(), canRedo); });

    snapCoveToolBar_->setUndoState(false, false);
    if (snapCoveSizeLabel_)
    {
        snapCoveSizeLabel_->setText(
            QStringLiteral("%1 × %2").arg(request.image.width()).arg(request.image.height()));
    }
    snapCoveUpdateZoomLabel(1.0);
    snapCoveApplyTool(QString());

    snapCoveBaseHistoryRecordId_ = request.historyRecordId;

    const bool desktopRecord = !snapCoveLiveSelection_ && !snapCoveDesktopImage_.isNull() &&
                               !snapCoveDesktopSelectionPx_.isEmpty();
    if (!desktopRecord && !request.annotationJson.isEmpty())
    {
        const bool loaded =
            snapCoveLiveSelection_
                ? snapCoveApplyAnnotationJson(request.annotationJson, true,
                                              QPointF(snapCoveDesktopSelectionPx_.topLeft()),
                                              snapCoveDesktopImage_.size())
                : snapCoveApplyAnnotationJson(request.annotationJson, true);
        if (loaded)
        {
            snapCoveDocumentLoaded_ = true;
        }
    }
    if (desktopRecord)
    {
        if (snapCoveInlineMode_ && snapCoveShotSavedGeometry_.isEmpty())
        {
            snapCoveShotSavedGeometry_ = request.inlineGeometryDip;
        }
        snapCoveEnterDesktopRecordView(snapCoveDesktopImage_, snapCoveDesktopSelectionPx_,
                                       request.annotationJson, snapCoveBaseHistoryRecordId_);
        snapCoveDocumentLoaded_ = snapCoveDocumentLoaded_ || !request.annotationJson.isEmpty();
    }

    if (snapCoveInlineMode_)
    {
        if (snapCoveLiveSelection_ && !request.screens.isEmpty())
        {
            snapCoveBuildInlineSegments();
            snapCovePositionInlineWindows();
        }
        else if (!desktopRecord)
        {
            QRect geometry = request.inlineGeometryDip;
            if (geometry.width() < 1)
            {
                geometry.setWidth(1);
            }
            if (geometry.height() < 1)
            {
                geometry.setHeight(1);
            }
            setGeometry(snapCoveInlineHostRect(geometry));
            snapCovePositionInlineWindows();
            if (snapCoveLiveSelection_)
            {
                snapCoveUpdateLiveViewport();
            }
        }
        snapCoveToolBar_->showBar();
        snapCoveToolBar_->raiseBar();
    }
    else
    {
        const QScreen* screen = QGuiApplication::screenAt(QCursor::pos());
        if (!screen)
        {
            screen = QGuiApplication::primaryScreen();
        }
        if (screen)
        {
            const QRect available = screen->availableGeometry();
            const int desiredWidth =
                std::min(std::max(760, request.image.width() + 300), int(available.width() * 0.92));
            const int desiredHeight = std::min(std::max(520, request.image.height() + 110),
                                               int(available.height() * 0.92));
            resize(desiredWidth, desiredHeight);
            move(available.center().x() - width() / 2, available.center().y() - height() / 2);
        }
    }

    snapCoveInstallShotHistoryShortcuts(snapCoveView_);
    snapCoveUpdateTitle();

    QTimer::singleShot(
        0, this,
        [this]
        {
            if (snapCovePinEditMode_)
            {
                snapCoveApplyPinCanvasTransform();
            }
            else if (snapCoveLiveSelection_)
            {
                snapCoveUpdateLiveViewport();
            }
            else
            {
                snapCoveView_->fitToWindow();
            }
            if (snapCoveInlineMode_)
            {
                QString detail;
                QWidget* target = snapCoveInlineHost_ ? static_cast<QWidget*>(snapCoveInlineHost_) : this;
                if (!snapCoveBringToForeground(target, &detail))
                {
                    SNAPCOVE_LOG_WARN(logcategory::Ui,
                                      QStringLiteral("内联编辑器抢前台失败: %1").arg(detail));
                }
            }
            if (snapCoveView_)
            {
                snapCoveView_->setFocus(Qt::OtherFocusReason);
                if (snapCoveInlineHost_)
                {
                    snapCoveInlineHost_->setSnapCoveKeyTarget(snapCoveView_);
                }
            }
            if (snapCoveInlineMode_ && snapCoveToolBar_)
            {
                snapCoveToolBar_->showBar();
                snapCoveToolBar_->raiseBar();
                snapCoveRaiseAboveOverlays();
                QTimer::singleShot(120, this, [this] { snapCoveRaiseAboveOverlays(); });
            }
        });
}

bool SnapCoveEditorWindow::snapCoveInlineHosted() const
{
    return snapCoveInlineMode_ && snapCoveInlineHost_ != nullptr;
}

QPoint SnapCoveEditorWindow::snapCoveInlineHostPoint(const QPoint& global) const
{
    if (!snapCoveInlineHost_)
    {
        return global;
    }
    return snapCoveInlineHost_->snapCoveMapFromGlobal(global);
}

QRect SnapCoveEditorWindow::snapCoveInlineHostRect(const QRect& global) const
{
    if (!snapCoveInlineHost_)
    {
        return global;
    }
    return snapCoveInlineHost_->snapCoveMapFromGlobal(global);
}

QPoint SnapCoveEditorWindow::snapCoveInlineHostOrigin() const
{
    if (!snapCoveInlineHost_)
    {
        return QPoint(0, 0);
    }
    return snapCoveInlineHost_->snapCoveGlobalOrigin();
}

void SnapCoveEditorWindow::snapCoveSyncHostGeometry()
{
    if (!snapCoveInlineHosted() || !snapCoveScene_)
    {
        return;
    }
    if (snapCoveLiveSelection_ && !snapCoveRequest_.screens.isEmpty())
    {
        for (SnapCoveInlineSegment& segment : snapCoveSegments_)
        {
            if (segment.window != this)
            {
                continue;
            }
            segment.window->setGeometry(snapCoveInlineHostRect(segment.geometryDip));
            snapCoveApplyInlineViewport(segment);
        }
    }
    else if (!snapCoveDesktopRecordRect_.isEmpty())
    {
        snapCoveResizeForDesktopRecord();
    }
    else
    {
        QRect geometry = snapCoveRequest_.inlineGeometryDip;
        if (geometry.width() < 1)
        {
            geometry.setWidth(1);
        }
        if (geometry.height() < 1)
        {
            geometry.setHeight(1);
        }
        setGeometry(snapCoveInlineHostRect(geometry));
    }
    if (snapCoveToolBar_)
    {
        snapCoveToolBar_->setHostOrigin(snapCoveInlineHostOrigin());
    }
    if (snapCoveShortcutHintOverlay_)
    {
        snapCovePositionShortcutHintOverlay();
    }
    snapCovePositionInlineWindows();
    if (snapCovePinEditMode_)
    {
        snapCoveApplyPinCanvasTransform();
    }
    if (snapCoveInlineFrame_)
    {
        snapCoveInlineFrame_->setGeometry(rect());
        snapCoveInlineFrame_->raise();
    }
}

void SnapCoveEditorWindow::snapCoveUpdateToolBarRefs(const QRect& selectionDip)
{
    if (!snapCoveToolBar_)
    {
        return;
    }
    if (snapCoveInlineHosted())
    {
        snapCoveToolBar_->setSecondaryRefRect(
            QRect(snapCoveInlineHostOrigin(), snapCoveInlineHost_->size()));
        snapCoveToolBar_->setPrimaryRefRect(selectionDip);
        return;
    }
    const QScreen* screen = QGuiApplication::screenAt(selectionDip.center());
    if (!screen)
    {
        screen = QGuiApplication::primaryScreen();
    }
    if (screen)
    {
        snapCoveToolBar_->setSecondaryRefRect(screen->availableGeometry());
    }
    snapCoveToolBar_->setPrimaryRefRect(selectionDip);
}

void SnapCoveEditorWindow::snapCovePositionInlineWindows()
{
    if (!snapCoveToolBar_)
    {
        return;
    }
    QRect selection = snapCoveRequest_.inlineGeometryDip;
    if (snapCoveInlineMode_ && !snapCoveDesktopRecordRect_.isEmpty())
    {

        const qreal dpr = snapCoveSafeDpr(snapCoveRequest_.screenDpr);
        const QRect imageRect = snapCoveDesktopRecordRect_.toAlignedRect();
        selection = QRect(geometry().topLeft() + snapCoveInlineHostOrigin() +
                              QPoint(qRound(imageRect.x() / dpr), qRound(imageRect.y() / dpr)),
                          QSize(std::max(1, qRound(imageRect.width() / dpr)),
                                std::max(1, qRound(imageRect.height() / dpr))));
    }
    if (snapCovePinEditMode_)
    {
        const int margin = std::max(0, snapCoveRequest_.pinEditMargin);
        selection.adjust(margin, margin, -margin, -margin);
    }
    snapCoveUpdateToolBarRefs(selection);
    snapCoveToolBar_->readjust(true);
    if (snapCoveToolBar_->isVisible())
    {
        QRect available;
        if (snapCoveInlineHosted())
        {
            available = QRect(snapCoveInlineHostOrigin(), snapCoveInlineHost_->size());
        }
        else
        {
            const QScreen* targetScreen = snapCoveToolBar_->screen();
            if (!targetScreen)
            {
                targetScreen = QGuiApplication::primaryScreen();
            }
            if (targetScreen)
            {
                available = targetScreen->availableGeometry();
            }
        }
        if (!available.isEmpty())
        {
            QRect bar = snapCoveToolBar_->geometry();
            bar.translate(snapCoveInlineHostOrigin());
            if (!available.contains(bar))
            {
                int x = std::clamp(bar.x(), available.left(),
                                   std::max(available.left(), available.right() - bar.width()));
                int y = bar.y();
                if (bar.bottom() > available.bottom())
                {
                    y = selection.top() - bar.height() - 8;
                }
                if (y < available.top())
                {
                    y = available.bottom() - bar.height();
                }
                snapCoveToolBar_->move(
                    snapCoveInlineHostPoint(QPoint(x, std::max(available.top(), y))));
            }
        }
    }
}

QRect SnapCoveEditorWindow::snapCoveDipRectForScreen(const QRect& physical,
                                                     const SnapCoveScreenInfo& screen) const
{
    if (physical.isEmpty() || screen.geometryPx.isEmpty())
    {
        return {};
    }
    const qreal dpr = snapCoveSafeDpr(screen.dpr);
    const QPointF local = QPointF(physical.topLeft() - screen.geometryPx.topLeft()) / dpr;
    const QPointF topLeft = QPointF(screen.geometryDip.topLeft()) + local;
    return QRect(QPoint(qRound(topLeft.x()), qRound(topLeft.y())),
                 QSize(std::max(1, qRound(physical.width() / dpr)),
                       std::max(1, qRound(physical.height() / dpr))));
}

QVector<SnapCoveEditorWindow::SnapCoveInlineSegment>
SnapCoveEditorWindow::snapCoveComputeInlineSegments(const QRect& selectionPhysical) const
{
    QVector<SnapCoveInlineSegment> result;
    const QRect selection = selectionPhysical.normalized();
    if (selection.isEmpty())
    {
        return result;
    }

    if (snapCoveRequest_.screens.isEmpty())
    {
        SnapCoveInlineSegment fallback;
        fallback.geometryDip = snapCoveRequest_.inlineGeometryDip;
        fallback.screenPx = snapCoveDesktopGeometryPhysical_;
        fallback.visiblePhysical = selection;
        fallback.dpr = snapCoveSafeDpr(snapCoveRequest_.screenDpr);
        fallback.edgeMask = 15;
        result.append(fallback);
        return result;
    }

    int anchor = -1;
    for (int index = 0; index < snapCoveRequest_.screens.size(); ++index)
    {
        const SnapCoveScreenInfo& screen = snapCoveRequest_.screens[index];
        const QRect visible = selection.intersected(screen.geometryPx);
        if (visible.isEmpty())
        {
            continue;
        }
        SnapCoveInlineSegment segment;
        segment.screenPx = screen.geometryPx;
        segment.screenDip = screen.geometryDip;
        segment.visiblePhysical = visible;
        segment.geometryDip = snapCoveDipRectForScreen(visible, screen);
        segment.dpr = snapCoveSafeDpr(screen.dpr);
        if (visible.left() == selection.left())
        {
            segment.edgeMask |= 1;
        }
        if (visible.right() == selection.right())
        {
            segment.edgeMask |= 2;
        }
        if (visible.top() == selection.top())
        {
            segment.edgeMask |= 4;
        }
        if (visible.bottom() == selection.bottom())
        {
            segment.edgeMask |= 8;
        }
        if (anchor < 0 && screen.geometryPx.contains(selection.topLeft()))
        {
            anchor = result.size();
        }
        result.append(segment);
    }

    return result;
}

void SnapCoveEditorWindow::snapCoveConfigureInlineView(SnapCoveAnnotationView* view)
{
    if (!view)
    {
        return;
    }
    view->setToolRegistry(snapCoveRegistry_);
    view->setMinimumSize(0, 0);
    view->setConstrainToCanvas(true);
    view->setAlignment(Qt::AlignCenter);
    view->setWheelZoomEnabled(false);
    view->setFitOnResizeEnabled(false);
    view->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    view->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    view->setStyleSheet(QStringLiteral("QGraphicsView { border: none; }"));
    view->setAttribute(Qt::WA_TranslucentBackground, true);
    view->setAutoFillBackground(false);
    view->setBackgroundBrush(QColor(0, 0, 0, 1));
    if (!view->viewport())
    {
        return;
    }
    view->viewport()->setAttribute(Qt::WA_TranslucentBackground, true);
    view->viewport()->setAutoFillBackground(false);
    view->viewport()->setStyleSheet(QStringLiteral("background: rgba(0,0,0,1);"));
    view->viewport()->installEventFilter(this);
    if (!view->property("snapCoveToolStyleHooked").toBool())
    {
        view->setProperty("snapCoveToolStyleHooked", true);
        connect(view, &SnapCoveAnnotationView::toolStyleAdjusted, this,
                &SnapCoveEditorWindow::snapCoveOnToolStyleAdjusted);
    }
}

void SnapCoveEditorWindow::snapCoveCreateInlineSegmentWindow(SnapCoveInlineSegment* segment)
{
    if (!segment)
    {
        return;
    }
    auto* window =
        new QWidget(nullptr, Qt::Tool | Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint);
    window->setAttribute(Qt::WA_TranslucentBackground, true);
    window->setAttribute(Qt::WA_NoSystemBackground, true);
    window->setAttribute(Qt::WA_ShowWithoutActivating, true);
    window->setObjectName(QStringLiteral("snapCoveInlineSegment"));
    window->setWindowTitle(QStringLiteral("SnapCove Inline Segment"));
    auto* view = new SnapCoveAnnotationView(snapCoveScene_, snapCoveUndoStack_, window);
    view->setMinimumSize(0, 0);
    window->setMinimumSize(1, 1);
    auto* layout = new QVBoxLayout(window);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);
    layout->setSizeConstraint(QLayout::SetNoConstraint);
    layout->addWidget(view);
    segment->window = window;
    segment->view = view;
    snapCoveConfigureInlineView(view);
    snapCoveInstallShotHistoryShortcuts(view);
}

void SnapCoveEditorWindow::snapCoveBuildInlineSegments()
{
    snapCoveDestroyInlineSegments();
    const QVector<SnapCoveInlineSegment> wanted =
        snapCoveComputeInlineSegments(snapCoveSelectionPhysical_);
    for (const SnapCoveInlineSegment& wantedSegment : wanted)
    {
        SnapCoveInlineSegment segment = wantedSegment;
        const bool primary = snapCovePrimaryScreenPx_.isNull()
                                 ? snapCoveSegments_.isEmpty()
                                 : segment.screenPx == snapCovePrimaryScreenPx_;
        if (primary)
        {
            segment.window = this;
            segment.view = snapCoveView_;
            snapCoveConfigureInlineView(segment.view);
        }
        else
        {
            snapCoveCreateInlineSegmentWindow(&segment);
        }
        snapCoveSegments_.append(segment);
    }

    for (const SnapCoveInlineSegment& segment : snapCoveSegments_)
    {
        if (!segment.window)
        {
            continue;
        }
        if (segment.window != this)
        {
            segment.window->show();
        }
        segment.window->setGeometry(segment.window == this && snapCoveInlineHosted()
                                        ? snapCoveInlineHostRect(segment.geometryDip)
                                        : segment.geometryDip);
        snapCoveApplyInlineViewport(segment);
        segment.window->raise();
    }
    if (snapCoveView_)
    {
        snapCoveSyncInlineViewsTool(snapCoveView_->toolId());
    }
    snapCoveRaiseAboveOverlays();
}

void SnapCoveEditorWindow::snapCoveSyncInlineSegments()
{
    if (!snapCoveLiveSelection_ || snapCoveShotSnapshotActive_ ||
        snapCoveRequest_.screens.isEmpty())
    {
        return;
    }
    const QVector<SnapCoveInlineSegment> wanted =
        snapCoveComputeInlineSegments(snapCoveSelectionPhysical_);

    bool topologyChanged = false;
    const auto findByScreen = [this](const QRect& screenPx)
    {
        for (SnapCoveInlineSegment& segment : snapCoveSegments_)
        {
            if (segment.screenPx == screenPx)
            {
                return &segment;
            }
        }
        return static_cast<SnapCoveInlineSegment*>(nullptr);
    };

    for (const SnapCoveInlineSegment& wantedSegment : wanted)
    {
        SnapCoveInlineSegment* segment = findByScreen(wantedSegment.screenPx);
        if (!segment)
        {
            SnapCoveInlineSegment created = wantedSegment;
            const bool primary = snapCovePrimaryScreenPx_.isNull()
                                     ? snapCoveSegments_.isEmpty()
                                     : created.screenPx == snapCovePrimaryScreenPx_;
            if (primary)
            {
                created.window = this;
                created.view = snapCoveView_;
                snapCoveConfigureInlineView(created.view);
            }
            else
            {
                snapCoveCreateInlineSegmentWindow(&created);
            }
            snapCoveSegments_.append(created);
            segment = &snapCoveSegments_.last();
            topologyChanged = true;
        }

        segment->visiblePhysical = wantedSegment.visiblePhysical;
        segment->geometryDip = wantedSegment.geometryDip;
        segment->edgeMask = wantedSegment.edgeMask;
        if (!segment->window)
        {
            continue;
        }
        if (!segment->window->isVisible())
        {
            segment->window->show();
            topologyChanged = true;
        }
        segment->window->setGeometry(segment->window == this && snapCoveInlineHosted()
                                         ? snapCoveInlineHostRect(segment->geometryDip)
                                         : segment->geometryDip);
        snapCoveApplyInlineViewport(*segment);
    }

    for (SnapCoveInlineSegment& segment : snapCoveSegments_)
    {
        bool present = false;
        for (const SnapCoveInlineSegment& wantedSegment : wanted)
        {
            if (wantedSegment.screenPx == segment.screenPx)
            {
                present = true;
                break;
            }
        }
        if (present || !segment.window)
        {
            continue;
        }
        const QRect corner(segment.screenDip.topLeft(), QSize(1, 1));
        segment.visiblePhysical = QRect();
        segment.window->setGeometry(segment.window == this && snapCoveInlineHosted()
                                        ? snapCoveInlineHostRect(corner)
                                        : corner);
        if (!segment.window->isVisible())
        {
            segment.window->show();
        }
    }

    if (topologyChanged)
    {
        snapCoveRaiseAboveOverlays();
    }
}

void SnapCoveEditorWindow::snapCoveDestroyInlineSegments()
{
    for (const SnapCoveInlineSegment& segment : snapCoveSegments_)
    {
        if (segment.window && segment.window != this)
        {
            segment.window->hide();
            if (segment.view)
            {
                segment.view->cancelTransientInteraction();
                segment.view->setScene(nullptr);
            }
            delete segment.window;
        }
    }
    snapCoveSegments_.clear();
}

void SnapCoveEditorWindow::snapCoveHideInlineChromeForDialog()
{
    for (const SnapCoveInlineSegment& segment : snapCoveSegments_)
    {
        if (segment.window && segment.window != this)
        {
            segment.window->setVisible(false);
        }
    }
    if (snapCoveToolBar_ && snapCoveToolBar_->isInlineMode())
    {
        snapCoveToolBar_->setStylePanelVisible(false);
        snapCoveToolBar_->hide();
    }
    if (snapCoveInlineFrame_)
    {
        snapCoveInlineFrame_->hide();
    }
    if (snapCoveShortcutHintOverlay_)
    {
        snapCoveShortcutHintOverlay_->hide();
    }
}

void SnapCoveEditorWindow::snapCoveRestoreInlineChromeAfterDialog()
{
    for (const SnapCoveInlineSegment& segment : snapCoveSegments_)
    {
        if (segment.window && segment.window != this)
        {
            segment.window->setVisible(true);
            segment.window->raise();
        }
    }
    if (snapCoveInlineFrame_)
    {
        snapCoveInlineFrame_->show();
        snapCoveInlineFrame_->raise();
    }
    if (snapCoveShortcutHintOverlay_)
    {
        snapCovePositionShortcutHintOverlay();
        snapCoveShortcutHintOverlay_->show();
        snapCovePositionShortcutHintOverlay();
        snapCoveShortcutHintOverlay_->raise();
    }
    raise();
}

void SnapCoveEditorWindow::snapCoveHideTranslateChrome()
{
    if (snapCoveToolBar_)
    {
        if (snapCoveToolBar_->isInlineMode())
        {
            snapCoveToolBar_->hideBar(QStringLiteral("translate"));
        }
        else
        {
            snapCoveToolBar_->hide();
        }
    }
    if (snapCoveShortcutHintOverlay_)
    {
        snapCoveShortcutHintOverlay_->hide();
    }
}

void SnapCoveEditorWindow::snapCoveRestoreTranslateChrome()
{
    if (snapCoveToolBar_)
    {
        if (snapCoveToolBar_->isInlineMode())
        {
            snapCoveToolBar_->showBar(QStringLiteral("translate"));
            snapCoveToolBar_->raiseBar();
        }
        else
        {
            snapCoveToolBar_->show();
            snapCoveToolBar_->raise();
        }
    }
    if (snapCoveShortcutHintOverlay_)
    {
        snapCovePositionShortcutHintOverlay();
        snapCoveShortcutHintOverlay_->show();
        snapCovePositionShortcutHintOverlay();
        snapCoveShortcutHintOverlay_->raise();
    }
}

void SnapCoveEditorWindow::snapCoveRemoveTranslateOverlay()
{
    if (snapCoveTranslateOverlay_)
    {
        if (snapCoveScene_)
        {
            snapCoveScene_->removeItem(snapCoveTranslateOverlay_);
        }
        delete snapCoveTranslateOverlay_;
        snapCoveTranslateOverlay_ = nullptr;
    }
    snapCoveTranslatedImage_ = QImage();
}

void SnapCoveEditorWindow::snapCoveShowTranslateOverlay(const QImage& image)
{
    snapCoveRemoveTranslateOverlay();
    if (image.isNull() || !snapCoveScene_)
    {
        return;
    }
    auto* item = new QGraphicsPixmapItem();
    item->setAcceptedMouseButtons(Qt::NoButton);
    item->setZValue(1000000.0);
    item->setTransformationMode(Qt::SmoothTransformation);
    item->setPixmap(QPixmap::fromImage(image));
    const QRectF target = snapCoveExportSceneRect();
    if (!target.isEmpty() && image.width() > 0 && image.height() > 0)
    {
        const qreal scaleX = target.width() / qreal(image.width());
        const qreal scaleY = target.height() / qreal(image.height());
        if (!qFuzzyCompare(scaleX, 1.0) || !qFuzzyCompare(scaleY, 1.0))
        {
            item->setTransform(QTransform::fromScale(scaleX, scaleY));
        }
        item->setPos(target.topLeft());
    }
    snapCoveScene_->addItem(item);
    snapCoveTranslateOverlay_ = item;
    snapCoveTranslatedImage_ = image;
}

void SnapCoveEditorWindow::snapCoveResetTranslateState()
{
    const bool hadTranslation = !snapCoveTranslateRequestId_.isEmpty() ||
                                snapCoveTranslateOverlay_ != nullptr ||
                                !snapCoveTranslatedImage_.isNull();
    if (snapCoveTranslateTimeoutTimer_)
    {
        snapCoveTranslateTimeoutTimer_->stop();
    }
    snapCoveTranslateRequestId_.clear();
    snapCoveRemoveTranslateOverlay();
    if (hadTranslation)
    {
        snapCoveRestoreTranslateChrome();
    }
}

void SnapCoveEditorWindow::snapCoveHandleTranslateResult(const QVariantMap& payload)
{
    const QString requestId = payload.value(QStringLiteral("requestId")).toString().trimmed();
    if (requestId.isEmpty() || snapCoveTranslateRequestId_.isEmpty() ||
        requestId != snapCoveTranslateRequestId_)
    {
        return;
    }
    if (snapCoveTranslateTimeoutTimer_)
    {
        snapCoveTranslateTimeoutTimer_->stop();
    }
    const bool ok = payload.value(QStringLiteral("ok")).toBool();
    const QImage image = payload.value(QStringLiteral("image")).value<QImage>();
    if (ok && !image.isNull())
    {
        snapCoveTranslateRequestId_.clear();
        snapCoveShowTranslateOverlay(image);
        SNAPCOVE_LOG_INFO(logcategory::Ui,
                          QStringLiteral("内联图片翻译完成: %1x%2")
                              .arg(image.width())
                              .arg(image.height()));
        return;
    }
    QString error = payload.value(QStringLiteral("error")).toString().trimmed();
    if (error.isEmpty())
    {
        error = snapCoveText(QStringLiteral("editor.error.translateFailed"),
                             QStringLiteral("翻译失败"));
    }
    SNAPCOVE_LOG_WARN(logcategory::Ui, QStringLiteral("内联图片翻译失败: %1").arg(error));
    snapCoveResetTranslateState();
    if (snapCoveOutput_)
    {
        snapCoveOutput_->showToast(error);
    }
}

void SnapCoveEditorWindow::snapCovePositionShortcutHintOverlay()
{
    if (!snapCoveShortcutHintOverlay_)
    {
        return;
    }
    const QSize hintSize = snapCoveShortcutHintOverlay_->size();
    if (!hintSize.isValid())
    {
        return;
    }

    QScreen* screen = nullptr;
    const QRect geometry = snapCoveRequest_.inlineGeometryDip;
    if (!geometry.isEmpty())
    {
        screen = QGuiApplication::screenAt(geometry.center());
    }
    if (!screen)
    {
        if (QWindow* handle = windowHandle())
        {
            screen = handle->screen();
        }
    }
    if (!screen)
    {
        screen = QGuiApplication::screenAt(QCursor::pos());
    }
    if (!screen)
    {
        screen = QGuiApplication::primaryScreen();
    }
    if (!screen)
    {
        return;
    }

    QRect placement;
    if (snapCoveInlineHosted())
    {
        placement = QRect(snapCoveInlineHostOrigin(), snapCoveInlineHost_->size());
    }
    else
    {
        const QRect area = screen->geometry();
#if defined(Q_OS_MACOS)
        const QRect available = screen->availableGeometry();
        placement = available.isValid() && !available.isEmpty() ? available : area;
#else
        placement = area;
#endif
    }
    const QRect target(placement.left(), placement.bottom() - hintSize.height() + 1,
                       hintSize.width(), hintSize.height());
    snapCoveShortcutHintOverlay_->setGeometry(snapCoveInlineHostRect(target));
    if (snapCoveShortcutHintOverlay_->isVisible())
    {
        if (!snapCoveInlineHosted())
        {
            snapcove::setWindowTopmost(quintptr(snapCoveShortcutHintOverlay_->winId()), true);
        }
        snapCoveShortcutHintOverlay_->raise();
    }
}

SnapCoveEditorWindow::SnapCoveInlineSegment*
SnapCoveEditorWindow::snapCoveSegmentForViewport(const QObject* watched)
{
    for (SnapCoveInlineSegment& segment : snapCoveSegments_)
    {
        if (segment.view && segment.view->viewport() == watched)
        {
            return &segment;
        }
    }
    return nullptr;
}

void SnapCoveEditorWindow::snapCoveApplyInlineViewport(const SnapCoveInlineSegment& segment)
{
    if (!segment.view || segment.visiblePhysical.isEmpty())
    {
        return;
    }
    const qreal dpr = snapCoveSafeDpr(segment.dpr);
    if (QWidget* container = segment.view->parentWidget())
    {
        if (QLayout* layout = container->layout())
        {
            layout->activate();
        }
    }
    const QRectF sceneRect(QPointF(0, 0), QSizeF(snapCoveRequest_.desktopImage.size()));
    if (segment.view->sceneRect() != sceneRect)
    {
        segment.view->setSceneRect(sceneRect);
    }
    const qreal zoom = 1.0 / dpr;
    if (!qFuzzyCompare(segment.view->zoom(), zoom))
    {
        segment.view->setFixedZoom(zoom);
    }
    const QPoint screenOffset(
        qRound(qreal(segment.screenPx.left() - snapCoveDesktopGeometryPhysical_.left()) / dpr),
        qRound(qreal(segment.screenPx.top() - snapCoveDesktopGeometryPhysical_.top()) / dpr));
    const QPoint anchor(segment.geometryDip.left() - segment.screenDip.left() + screenOffset.x(),
                        segment.geometryDip.top() - segment.screenDip.top() + screenOffset.y());
    if (QScrollBar* horizontal = segment.view->horizontalScrollBar())
    {
        horizontal->setValue(anchor.x());
    }
    if (QScrollBar* vertical = segment.view->verticalScrollBar())
    {
        vertical->setValue(anchor.y());
    }
    if (segment.view->viewport())
    {
        segment.view->viewport()->update();
    }
}

QPoint SnapCoveEditorWindow::snapCoveCursorPhysical() const
{
    if (snapCoveRequest_.cursorPhysical)
    {
        return snapCoveRequest_.cursorPhysical();
    }
#if defined(Q_OS_WIN)
    POINT point{};
    if (GetCursorPos(&point))
    {
        return QPoint(point.x, point.y);
    }
#endif
    const QPoint dip = QCursor::pos();
    for (const SnapCoveScreenInfo& screen : snapCoveRequest_.screens)
    {
        if (!QRectF(screen.geometryDip).contains(QPointF(dip)))
        {
            continue;
        }
        const qreal dpr = snapCoveSafeDpr(screen.dpr);
        return screen.geometryPx.topLeft() +
               QPoint(qRound((dip.x() - screen.geometryDip.left()) * dpr),
                      qRound((dip.y() - screen.geometryDip.top()) * dpr));
    }
    return dip;
}

void SnapCoveEditorWindow::snapCoveSyncInlineViewsTool(const QString& toolId)
{
    for (const SnapCoveInlineSegment& segment : snapCoveSegments_)
    {
        if (!segment.view || segment.view == snapCoveView_)
        {
            continue;
        }
        segment.view->selectTool(toolId);
        if (snapCoveView_)
        {
            segment.view->setStyle(snapCoveView_->style());
        }
    }
}

void SnapCoveEditorWindow::snapCoveCommitAllTextEdits()
{
    if (snapCoveView_)
    {
        snapCoveView_->commitTextEditing();
    }
    for (const SnapCoveInlineSegment& segment : snapCoveSegments_)
    {
        if (segment.view && segment.view != snapCoveView_)
        {
            segment.view->commitTextEditing();
        }
    }
}

SnapCoveEditorWindow::~SnapCoveEditorWindow()
{
    SnapCoveCrashHandler::recordTrace("app: editor dtor");
    if (snapCoveInlineHost_)
    {
        qApp->removeEventFilter(this);
    }
    if (snapCoveTranslateTimeoutTimer_)
    {
        snapCoveTranslateTimeoutTimer_->stop();
        disconnect(snapCoveTranslateTimeoutTimer_, nullptr, this, nullptr);
        snapCoveTranslateTimeoutTimer_ = nullptr;
    }
    if (snapCoveEvents_ && snapCoveTranslateResultSubscription_ >= 0)
    {
        snapCoveEvents_->unsubscribe(snapCoveTranslateResultSubscription_);
    }
    snapCoveTranslateResultSubscription_ = -1;
    snapCoveTranslateOverlay_ = nullptr;
    snapCoveDestroyInlineSegments();
    if (snapCoveInlineHost_)
    {
        snapCoveInlineHost_->hide();
        snapCoveInlineHost_->deleteLater();
        snapCoveInlineHost_ = nullptr;
    }
    if (snapCoveView_)
    {
        disconnect(snapCoveView_, nullptr, this, nullptr);
        snapCoveView_->cancelTextEditing();
        snapCoveView_->setScene(nullptr);
    }
    if (snapCoveUndoStack_)
    {
        disconnect(snapCoveUndoStack_, nullptr, this, nullptr);
        snapCoveUndoStack_->clear();
    }

    if (snapCoveShortcutHintOverlay_)
    {
        snapCoveShortcutHintOverlay_->hide();
        delete snapCoveShortcutHintOverlay_;
        snapCoveShortcutHintOverlay_ = nullptr;
    }

    delete snapCoveToolBar_;
    snapCoveToolBar_ = nullptr;
    snapCovePanel_ = nullptr;

    if (snapCoveView_)
    {
        snapCoveView_->deleteTrackedItems();
    }
    delete snapCoveScene_;
    snapCoveScene_ = nullptr;
}

void SnapCoveEditorWindow::snapCoveBuildUi()
{
    if (snapCoveInlineMode_)
    {
        snapCoveBuildInlineUi();
        return;
    }

    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(0, 0, 0, 0);
    root->setSpacing(0);

    snapCoveToolBar_ = new SnapCoveAnnotationToolBar(snapCoveRegistry_, snapCoveTranslation_, this,
                                                     false, snapCoveRequest_.allowedTools);
    root->addWidget(snapCoveToolBar_);

    auto* body = new QHBoxLayout();
    body->setContentsMargins(0, 0, 0, 0);
    body->setSpacing(0);

    snapCoveView_ = new SnapCoveAnnotationView(snapCoveScene_, snapCoveUndoStack_, this);
    body->addWidget(snapCoveView_, 1);

    auto* separator = new QFrame(this);
    separator->setFrameShape(QFrame::VLine);
    separator->setFrameShadow(QFrame::Plain);
    body->addWidget(separator);

    snapCovePanel_ = new SnapCoveAnnotationPropertyPanel(snapCoveTranslation_, this);
    body->addWidget(snapCovePanel_);
    root->addLayout(body, 1);

    auto* bottom = new QHBoxLayout();
    bottom->setContentsMargins(10, 6, 10, 8);
    bottom->setSpacing(8);

    snapCoveSizeLabel_ = new QLabel(this);
    bottom->addWidget(snapCoveSizeLabel_);

    snapCoveZoomLabel_ = new QLabel(this);
    snapCoveZoomLabel_->setMinimumWidth(52);
    bottom->addWidget(snapCoveZoomLabel_);

    snapCoveFitButton_ = new QPushButton(this);
    snapCoveFitButton_->setIconSize(QSize(18, 18));
    snapCoveFitButton_->setIcon(
        snapCoveAnnotationIcon(QStringLiteral("fit"), palette().color(QPalette::ButtonText), 18));
    snapCoveFitButton_->setToolTip(
        snapCoveText(QStringLiteral("editor.fit"), QStringLiteral("适应窗口")));
    snapCoveFitButton_->setFixedSize(32, 30);
    snapCoveFitButton_->setFlat(true);
    bottom->addWidget(snapCoveFitButton_);
    connect(snapCoveFitButton_, &QPushButton::clicked, this,
            [this] { snapCoveView_->fitToWindow(); });

    snapCoveActualButton_ = new QPushButton(this);
    snapCoveActualButton_->setIconSize(QSize(18, 18));
    snapCoveActualButton_->setIcon(snapCoveAnnotationIcon(
        QStringLiteral("actual"), palette().color(QPalette::ButtonText), 18));
    snapCoveActualButton_->setToolTip(
        snapCoveText(QStringLiteral("editor.actualSize"), QStringLiteral("原始大小")));
    snapCoveActualButton_->setFixedSize(36, 30);
    snapCoveActualButton_->setFlat(true);
    bottom->addWidget(snapCoveActualButton_);
    connect(snapCoveActualButton_, &QPushButton::clicked, this,
            [this] { snapCoveView_->actualSize(); });

    bottom->addStretch(1);

    snapCoveCopyButton_ = snapCoveCreateOutputButton(
        this, QStringLiteral("copy"),
        snapCoveText(QStringLiteral("editor.copy"), QStringLiteral("复制")));
    snapCoveCopyButton_->setObjectName(QStringLiteral("snapCoveCopyButton"));
    bottom->addWidget(snapCoveCopyButton_);
    connect(snapCoveCopyButton_, &QPushButton::clicked, this, &SnapCoveEditorWindow::snapCoveCopy);

    snapCoveSaveButton_ = snapCoveCreateOutputButton(
        this, QStringLiteral("save"),
        snapCoveText(QStringLiteral("editor.save"), QStringLiteral("保存")));
    bottom->addWidget(snapCoveSaveButton_);
    connect(snapCoveSaveButton_, &QPushButton::clicked, this, &SnapCoveEditorWindow::snapCoveSave);

    snapCoveCloseButton_ = snapCoveCreateOutputButton(
        this, QStringLiteral("close"),
        snapCoveText(QStringLiteral("editor.close"), QStringLiteral("关闭")));
    bottom->addWidget(snapCoveCloseButton_);
    connect(snapCoveCloseButton_, &QPushButton::clicked, this, &QWidget::close);

    root->addLayout(bottom);
}

void SnapCoveEditorWindow::snapCoveBuildInlineUi()
{
    auto* root = new QVBoxLayout(this);
    const int margin = snapCovePinEditMode_ ? std::max(0, snapCoveRequest_.pinEditMargin) : 0;
    root->setContentsMargins(margin, margin, margin, margin);
    root->setSpacing(0);
    root->setSizeConstraint(QLayout::SetNoConstraint);

    snapCoveToolBar_ = new SnapCoveAnnotationToolBar(
        snapCoveRegistry_, snapCoveTranslation_,
        snapCoveInlineHosted() ? static_cast<QWidget*>(snapCoveInlineHost_) : nullptr, true,
        snapCoveRequest_.allowedTools,
        snapCovePinEditMode_ ? SnapCoveAnnotationToolBar::InlineActionProfile::PinEdit
                             : SnapCoveAnnotationToolBar::InlineActionProfile::Screenshot);
    snapCoveToolBar_->setAttribute(Qt::WA_ShowWithoutActivating, true);
    if (snapCoveInlineHosted())
    {
        snapCoveToolBar_->setHostOrigin(snapCoveInlineHostOrigin());
    }

    snapCoveView_ = new SnapCoveAnnotationView(snapCoveScene_, snapCoveUndoStack_, this);
    snapCoveView_->setAlignment(Qt::AlignCenter);
    snapCoveView_->setWheelZoomEnabled(false);
    snapCoveView_->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    snapCoveView_->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    snapCoveView_->viewport()->installEventFilter(this);
    if (snapCovePinEditMode_ || snapCoveLiveSelection_)
    {
        snapCoveView_->setFitOnResizeEnabled(false);
    }
    root->addWidget(snapCoveView_, 1);
    snapCoveConfigureInlineCanvas();

    if (!snapCovePinEditMode_)
    {
        const auto hintRow = [this](const char* keyKey, const char* keyFallback,
                                    const char* descriptionKey,
                                    const char* descriptionFallback)
        {
            return SnapCoveShortcutHintEntry{
                snapCoveText(QString::fromUtf8(keyKey), QString::fromUtf8(keyFallback)),
                snapCoveText(QString::fromUtf8(descriptionKey),
                             QString::fromUtf8(descriptionFallback))};
        };
        const QString shotHistoryKeys = snapCoveShotHistoryKeyHint(
            snapCoveRequest_.shotHistoryPrevKey, snapCoveRequest_.shotHistoryNextKey);
        QVector<SnapCoveShortcutHintEntry> hintRows{
            hintRow("editor.shortcuts.key.select", "V", "editor.shortcuts.select", "选择工具"),
            hintRow("editor.shortcuts.key.rect", "R", "editor.shortcuts.rect", "矩形标注"),
            hintRow("editor.shortcuts.key.ellipse", "E", "editor.shortcuts.ellipse", "椭圆标注"),
            hintRow("editor.shortcuts.key.arrow", "A", "editor.shortcuts.arrow", "箭头标注"),
            hintRow("editor.shortcuts.key.text", "T", "editor.shortcuts.text", "文字标注"),
            hintRow("editor.shortcuts.key.undo", "Ctrl + Z", "editor.shortcuts.undo", "撤销"),
            hintRow("editor.shortcuts.key.redo", "Ctrl + Y", "editor.shortcuts.redo", "重做"),
            hintRow("editor.shortcuts.key.delete", "Delete", "editor.shortcuts.delete", "删除选中"),
            hintRow("editor.shortcuts.key.nudge", "方向键", "editor.shortcuts.nudge", "微调标注"),
            SnapCoveShortcutHintEntry{
                shotHistoryKeys.isEmpty()
                    ? snapCoveText(QStringLiteral("editor.shortcuts.key.history"),
                                   QStringLiteral("[ / ]"))
                    : shotHistoryKeys,
                snapCoveText(QStringLiteral("editor.shortcuts.history"),
                             QStringLiteral("切换历史截图"))},
            hintRow("editor.shortcuts.key.close", "Esc", "editor.shortcuts.close", "退出编辑"),
        };
        if (!snapCoveLiveSelection_)
        {
            snapCoveInlineFrame_ =
                new SnapCoveInlineFrameOverlay(this, {}, true);
            snapCoveInlineFrame_->setGeometry(rect());
            snapCoveInlineFrame_->raise();
        }

        auto* hintOverlay = new SnapCoveInlineFrameOverlay(
            snapCoveInlineHosted() ? static_cast<QWidget*>(snapCoveInlineHost_) : nullptr,
            std::move(hintRows), false);
        if (!snapCoveInlineHosted())
        {
            hintOverlay->setWindowFlags(Qt::Tool | Qt::FramelessWindowHint |
                                        Qt::WindowStaysOnTopHint | Qt::WindowTransparentForInput);
            hintOverlay->setAttribute(Qt::WA_TranslucentBackground, true);
            hintOverlay->setAttribute(Qt::WA_ShowWithoutActivating, true);
        }
        else
        {
            hintOverlay->setAttribute(Qt::WA_TransparentForMouseEvents, true);
        }
        hintOverlay->resize(hintOverlay->snapCoveHintWidgetSize());
        snapCoveShortcutHintOverlay_ = hintOverlay;
        snapCovePositionShortcutHintOverlay();
        hintOverlay->show();
        snapCovePositionShortcutHintOverlay();
        hintOverlay->raise();
        QPointer<QWidget> guard(hintOverlay);
        QTimer::singleShot(0, this,
                           [this, guard]()
                           {
                               if (guard.data() && snapCoveShortcutHintOverlay_ == guard.data())
                               {
                                   snapCovePositionShortcutHintOverlay();
                               }
                           });
    }
    else
    {
        snapCoveInlineFrame_ = nullptr;
    }

    snapCovePanel_ = snapCoveToolBar_ ? snapCoveToolBar_->stylePanel() : nullptr;

    snapCoveSizeLabel_ = nullptr;
    snapCoveZoomLabel_ = nullptr;
    snapCoveFitButton_ = nullptr;
    snapCoveActualButton_ = nullptr;
    snapCoveCopyButton_ = nullptr;
    snapCoveSaveButton_ = nullptr;
    snapCoveCloseButton_ = nullptr;
}

void SnapCoveEditorWindow::snapCoveApplyPinMove(const QPoint& deltaDip)
{
    if (!snapCovePinEditMode_ || deltaDip.isNull())
    {
        return;
    }
    snapCoveRequest_.inlineGeometryDip.translate(deltaDip);
    move(pos() + deltaDip);
    if (snapCoveRequest_.pinMoveBy)
    {
        snapCoveRequest_.pinMoveBy(deltaDip);
    }
    if (!snapCoveToolBar_)
    {
        return;
    }
    QRect selection = snapCoveRequest_.inlineGeometryDip;
    const int margin = std::max(0, snapCoveRequest_.pinEditMargin);
    selection.adjust(margin, margin, -margin, -margin);
    snapCoveUpdateToolBarRefs(selection);
    snapCoveToolBar_->readjust(false);
}

void SnapCoveEditorWindow::snapCoveApplyPinCanvasTransform()
{
    if (!snapCovePinEditMode_ || !snapCoveView_ || !snapCoveScene_ || snapCovePinTransformApplying_)
    {
        return;
    }
    snapCovePinTransformApplying_ = true;
    const auto resetGuard = qScopeGuard([this] { snapCovePinTransformApplying_ = false; });
    const QImage& image = snapCoveScene_->backgroundImage();
    if (image.isNull() || image.width() <= 0 || image.height() <= 0)
    {
        return;
    }
    QWidget* viewport = snapCoveView_->viewport();
    const QSize size = viewport ? viewport->size() : snapCoveView_->size();
    if (size.width() <= 0 || size.height() <= 0)
    {
        return;
    }
    const qreal sx = qreal(size.width()) / image.width();
    const qreal sy = qreal(size.height()) / image.height();
    snapCoveView_->setAlignment(Qt::AlignLeft | Qt::AlignTop);
    snapCoveView_->setSceneRect(QRectF(image.rect()));
    snapCoveView_->setTransform(QTransform::fromScale(sx, sy));
}

void SnapCoveEditorWindow::snapCoveCommitPinEdit()
{
    if (!snapCovePinEditMode_ || snapCovePinEditCommitted_)
    {
        return;
    }
    snapCovePinEditCommitted_ = true;

    const QImage image = snapCoveRenderImage();
    if (!image.isNull() && snapCoveRequest_.onFinished)
    {
        SnapCoveEditorResult result;
        result.image = image;
        result.annotationJson = snapCoveCurrentAnnotationJson();
        snapCoveRequest_.onFinished(result);
    }
}

void SnapCoveEditorWindow::snapCoveFinishPinEdit()
{
    if (!snapCovePinEditMode_)
    {
        close();
        return;
    }
    snapCoveCommitPinEdit();
    closeWithoutPrompt();
}

void SnapCoveEditorWindow::snapCoveConfigureInlineCanvas()
{
    setAttribute(Qt::WA_TranslucentBackground, true);
    setAutoFillBackground(false);
    if (!snapCoveView_)
    {
        return;
    }
    const QColor hitTestFill(0, 0, 0, 1);
    snapCoveView_->setAttribute(Qt::WA_TranslucentBackground, true);
    snapCoveView_->setAutoFillBackground(false);
    snapCoveView_->setBackgroundBrush(hitTestFill);
    snapCoveView_->setStyleSheet(QStringLiteral("QGraphicsView { border: none; }"));
    if (snapCoveView_->viewport())
    {
        snapCoveView_->viewport()->setAutoFillBackground(false);
        snapCoveView_->viewport()->setAttribute(Qt::WA_TranslucentBackground, true);
        snapCoveView_->viewport()->setStyleSheet(QStringLiteral("background: rgba(0,0,0,1);"));
    }
}

QRectF SnapCoveEditorWindow::snapCoveExportSceneRect() const
{
    if (!snapCoveDesktopRecordRect_.isEmpty())
    {
        return snapCoveDesktopRecordRect_;
    }
    if (snapCoveLiveSelection_)
    {
        return QRectF(
            snapCoveSelectionPhysical_.translated(-snapCoveDesktopGeometryPhysical_.topLeft()));
    }
    if (snapCoveScene_)
    {
        return QRectF(snapCoveScene_->backgroundImage().rect());
    }
    return {};
}

QRect SnapCoveEditorWindow::snapCoveClampFrameDip(const QRect& rect) const
{
    QRect result = rect.normalized();
    if (result.isEmpty())
    {
        return result;
    }
    constexpr int minimumSize = 24;
    if (result.width() < minimumSize)
    {
        result.setWidth(minimumSize);
    }
    if (result.height() < minimumSize)
    {
        result.setHeight(minimumSize);
    }
    const QRect bounds = snapCoveSelectionBoundsDip_;
    if (bounds.isEmpty())
    {
        return result;
    }
    if (result.width() > bounds.width())
    {
        result.setWidth(bounds.width());
    }
    if (result.height() > bounds.height())
    {
        result.setHeight(bounds.height());
    }
    result.moveLeft(std::clamp(result.left(), bounds.left(),
                               std::max(bounds.left(), bounds.right() - result.width() + 1)));
    result.moveTop(std::clamp(result.top(), bounds.top(),
                              std::max(bounds.top(), bounds.bottom() - result.height() + 1)));
    return result;
}

QRect SnapCoveEditorWindow::snapCoveClampFramePhysical(const QRect& rect) const
{
    QRect result = rect.normalized();
    if (result.isEmpty())
    {
        return result;
    }

    qreal dpr = snapCoveSafeDpr(snapCoveRequest_.screenDpr);
    for (const SnapCoveScreenInfo& screen : snapCoveRequest_.screens)
    {
        if (screen.geometryPx.contains(result.center()))
        {
            dpr = snapCoveSafeDpr(screen.dpr);
            break;
        }
    }
    const int minimumSize = std::max(24, qRound(24.0 * dpr));
    if (result.width() < minimumSize)
    {
        result.setWidth(minimumSize);
    }
    if (result.height() < minimumSize)
    {
        result.setHeight(minimumSize);
    }

    const QRect bounds = snapCoveSelectionBoundsPhysical_.isEmpty()
                             ? snapCoveDesktopGeometryPhysical_
                             : snapCoveSelectionBoundsPhysical_;
    if (bounds.isEmpty())
    {
        return result;
    }
    if (result.width() > bounds.width())
    {
        result.setWidth(bounds.width());
    }
    if (result.height() > bounds.height())
    {
        result.setHeight(bounds.height());
    }
    result.moveLeft(std::clamp(result.left(), bounds.left(),
                               std::max(bounds.left(), bounds.right() - result.width() + 1)));
    result.moveTop(std::clamp(result.top(), bounds.top(),
                              std::max(bounds.top(), bounds.bottom() - result.height() + 1)));
    return result;
}

void SnapCoveEditorWindow::snapCoveApplyFrameRect(const QRect& desiredDip)
{
    if (!snapCoveLiveSelection_ || snapCoveShotSnapshotActive_)
    {
        return;
    }
    const QRect clampedDip = snapCoveClampFrameDip(desiredDip);
    const SnapCoveScreenInfo* screen = nullptr;
    for (const SnapCoveScreenInfo& candidate : snapCoveRequest_.screens)
    {
        if (QRectF(candidate.geometryDip).contains(QPointF(clampedDip.topLeft())))
        {
            screen = &candidate;
            break;
        }
    }
    if (!screen)
    {
        return;
    }
    const qreal dpr = snapCoveSafeDpr(screen->dpr);
    const QPointF topLeft =
        QPointF(screen->geometryPx.topLeft()) +
        (QPointF(clampedDip.topLeft()) - QPointF(screen->geometryDip.topLeft())) * dpr;
    const QRect desiredPhysical(
        QPoint(qRound(topLeft.x()), qRound(topLeft.y())),
        QSize(qRound(clampedDip.width() * dpr), qRound(clampedDip.height() * dpr)));
    snapCoveApplyFrameRectPhysical(desiredPhysical);
}

void SnapCoveEditorWindow::snapCoveApplyFrameRectPhysical(const QRect& desiredPhysical)
{
    if (!snapCoveLiveSelection_ || snapCoveShotSnapshotActive_)
    {
        return;
    }
    if (!snapCoveRequest_.inlineSelectionChangedPhysical)
    {
        return;
    }
    const QRect clamped = snapCoveClampFramePhysical(desiredPhysical);
    if (clamped == snapCoveSelectionPhysical_)
    {
        return;
    }

    QRect appliedPhysical;
    QRect appliedDip;
    if (!snapCoveRequest_.inlineSelectionChangedPhysical(clamped, &appliedPhysical, &appliedDip))
    {
        if (!snapCoveLiveSessionLost_)
        {
            snapCoveLiveSessionLost_ = true;
            SNAPCOVE_LOG_WARN(logcategory::Ui,
                              QStringLiteral("内联选区更新失败，关闭标注编辑器: %1,%2 %3x%4")
                                  .arg(clamped.x())
                                  .arg(clamped.y())
                                  .arg(clamped.width())
                                  .arg(clamped.height()));
            close();
        }
        return;
    }
    SNAPCOVE_LOG_DEBUG(logcategory::Ui, QStringLiteral("内联选区已更新: %1,%2 %3x%4")
                                            .arg(appliedPhysical.x())
                                            .arg(appliedPhysical.y())
                                            .arg(appliedPhysical.width())
                                            .arg(appliedPhysical.height()));
    if (appliedPhysical.isEmpty())
    {
        return;
    }

    if (appliedDip.isEmpty())
    {
        for (const SnapCoveScreenInfo& screen : snapCoveRequest_.screens)
        {
            if (screen.geometryPx.contains(appliedPhysical.topLeft()))
            {
                appliedDip = snapCoveDipRectForScreen(appliedPhysical, screen);
                break;
            }
        }
    }

    snapCoveSelectionPhysical_ = appliedPhysical;
    snapCoveSelectionDip_ = appliedDip;
    snapCoveRequest_.inlineGeometryDip = appliedDip;
    snapCoveLiveViewScale_ =
        snapCoveLiveScaleForRect(snapCoveSelectionDip_, snapCoveSelectionPhysical_);
    snapCoveSyncInlineSegments();
    if (snapCoveSegments_.isEmpty())
    {
        setGeometry(snapCoveInlineHostRect(snapCoveSelectionDip_));
    }
    snapCoveUpdateToolBarRefs(appliedDip);
    if (snapCoveSegments_.isEmpty())
    {
        snapCoveUpdateLiveViewport();
    }
}

void SnapCoveEditorWindow::snapCoveUpdateLiveViewport()
{
    if (!snapCoveLiveSelection_ || snapCoveShotSnapshotActive_)
    {
        return;
    }
    if (!snapCoveSegments_.isEmpty())
    {
        for (const SnapCoveInlineSegment& segment : snapCoveSegments_)
        {
            snapCoveApplyInlineViewport(segment);
        }
        return;
    }
    if (!snapCoveView_)
    {
        return;
    }
    if (std::abs(snapCoveView_->zoom() - snapCoveLiveViewScale_) > 1e-6)
    {
        snapCoveView_->setFixedZoom(snapCoveLiveViewScale_);
    }
    const QRectF sceneRect = snapCoveExportSceneRect();
    if (!sceneRect.isEmpty())
    {
        const qreal zoom = snapCoveLiveViewScale_;
        if (QScrollBar* horizontal = snapCoveView_->horizontalScrollBar())
        {
            horizontal->setValue(qRound(sceneRect.left() * zoom));
        }
        if (QScrollBar* vertical = snapCoveView_->verticalScrollBar())
        {
            vertical->setValue(qRound(sceneRect.top() * zoom));
        }
    }
    snapCoveView_->viewport()->update();
}

int SnapCoveEditorWindow::snapCoveFrameEdgeAt(const QPoint& viewportPos,
                                              SnapCoveAnnotationView* view) const
{
    if (!view || !view->viewport())
    {
        return 0;
    }
    const QRect area = view->viewport()->rect();
    constexpr int threshold = 10;
    int edge = 0;
    if (viewportPos.x() <= area.left() + threshold)
    {
        edge |= 1;
    }
    if (viewportPos.x() >= area.right() - threshold)
    {
        edge |= 2;
    }
    if (viewportPos.y() <= area.top() + threshold)
    {
        edge |= 4;
    }
    if (viewportPos.y() >= area.bottom() - threshold)
    {
        edge |= 8;
    }
    return edge;
}

void SnapCoveEditorWindow::snapCoveUpdateFrameCursor(const QPoint& viewportPos,
                                                     SnapCoveAnnotationView* view)
{
    if (!snapCoveLiveSelection_ || !view || !view->viewport())
    {
        return;
    }
    if (view->isEditingText())
    {
        return;
    }
    int edge = snapCoveFrameEdgeAt(viewportPos, view);
    if (SnapCoveInlineSegment* segment = snapCoveSegmentForViewport(view->viewport()))
    {
        edge &= segment->edgeMask;
    }
    if (!view->toolId().isEmpty() && edge == 0)
    {
        view->applyToolCursor();
        return;
    }
    const bool left = (edge & 1) != 0;
    const bool right = (edge & 2) != 0;
    const bool top = (edge & 4) != 0;
    const bool bottom = (edge & 8) != 0;
    Qt::CursorShape shape = Qt::SizeAllCursor;
    if ((left && top) || (right && bottom))
    {
        shape = Qt::SizeFDiagCursor;
    }
    else if ((right && top) || (left && bottom))
    {
        shape = Qt::SizeBDiagCursor;
    }
    else if (left || right)
    {
        shape = Qt::SizeHorCursor;
    }
    else if (top || bottom)
    {
        shape = Qt::SizeVerCursor;
    }
    else if (view->hasInteractiveItemAt(viewportPos))
    {
        shape = Qt::ArrowCursor;
    }
    view->viewport()->setCursor(shape);
}

bool SnapCoveEditorWindow::eventFilter(QObject* watched, QEvent* event)
{
    if (!snapCoveInlineMode_ || !snapCoveView_ || !event)
    {
        return QWidget::eventFilter(watched, event);
    }
    auto* receiver = qobject_cast<QWidget*>(watched);
    const bool ownWidget =
        watched == this || (receiver && (receiver == this || isAncestorOf(receiver)));
    if (!ownWidget)
    {
        if (snapCoveInlineHosted() && !snapCoveForwardingKey_ &&
            (event->type() == QEvent::KeyPress || event->type() == QEvent::KeyRelease) &&
            receiver && receiver->window() != window())
        {
            auto* keyEvent = static_cast<QKeyEvent*>(event);
            QKeyEvent forwarded(keyEvent->type(), keyEvent->key(), keyEvent->modifiers(),
                                keyEvent->text(), keyEvent->isAutoRepeat());
            snapCoveForwardingKey_ = true;
            QApplication::sendEvent(snapCoveView_, &forwarded);
            snapCoveForwardingKey_ = false;
            return true;
        }
        return QWidget::eventFilter(watched, event);
    }
    if (snapCovePinEditMode_ && event->type() == QEvent::Resize &&
        watched == snapCoveView_->viewport())
    {
        snapCoveApplyPinCanvasTransform();
        return QWidget::eventFilter(watched, event);
    }
    switch (event->type())
    {
    case QEvent::MouseButtonPress:
    case QEvent::MouseButtonRelease:
    case QEvent::MouseButtonDblClick:
    case QEvent::MouseMove:
    case QEvent::Wheel:
    case QEvent::KeyPress:
        if (snapCoveOverlaysSuspendedForDialog_)
        {
            event->accept();
            return true;
        }
        break;
    default:
        break;
    }
    SnapCoveInlineSegment* segment = snapCoveSegmentForViewport(watched);
    SnapCoveAnnotationView* view = segment ? segment->view : nullptr;
    if (!view && snapCoveView_->viewport() == watched)
    {
        view = snapCoveView_;
    }
    if (!view)
    {
        return QWidget::eventFilter(watched, event);
    }

    if (snapCovePinEditMode_)
    {
        if (event->type() == QEvent::MouseButtonPress)
        {
            auto* mouse = static_cast<QMouseEvent*>(event);
            if (mouse->button() == Qt::LeftButton && view->toolId().isEmpty() &&
                !view->hasInteractiveItemAt(mouse->position().toPoint()))
            {
                view->commitTextEditing();
                snapCovePinDragging_ = true;
                snapCovePinDragMoved_ = false;
                snapCovePinDragLastGlobal_ = mouse->globalPosition().toPoint();
                if (view->viewport())
                {
                    view->viewport()->setCursor(Qt::SizeAllCursor);
                }
                mouse->accept();
                return true;
            }
        }
        else if (event->type() == QEvent::MouseMove && snapCovePinDragging_)
        {
            auto* mouse = static_cast<QMouseEvent*>(event);
            const QPoint global = mouse->globalPosition().toPoint();
            const QPoint delta = global - snapCovePinDragLastGlobal_;
            if (!delta.isNull())
            {
                snapCovePinDragLastGlobal_ = global;
                snapCovePinDragMoved_ = true;
                snapCoveApplyPinMove(delta);
            }
            mouse->accept();
            return true;
        }
        else if (event->type() == QEvent::MouseButtonRelease && snapCovePinDragging_)
        {
            auto* mouse = static_cast<QMouseEvent*>(event);
            if (mouse->button() == Qt::LeftButton)
            {
                snapCovePinDragging_ = false;
                if (!snapCovePinDragMoved_ && snapCoveScene_)
                {
                    snapCoveScene_->clearSelection();
                }
                if (view->viewport())
                {
                    view->viewport()->unsetCursor();
                }
                snapCovePositionInlineWindows();
                mouse->accept();
                return true;
            }
        }
    }

    if (snapCovePinEditMode_ && event->type() == QEvent::MouseButtonDblClick)
    {
        auto* mouse = static_cast<QMouseEvent*>(event);
        if (mouse->button() == Qt::LeftButton && view->toolId().isEmpty() &&
            !view->hasInteractiveItemAt(mouse->position().toPoint()))
        {
            snapCoveFinishPinEdit();
            return true;
        }
    }

    switch (event->type())
    {
    case QEvent::Wheel:
    {
        auto* wheel = static_cast<QWheelEvent*>(event);
        const int delta = wheel->angleDelta().y();
        SNAPCOVE_LOG_INFO(
            logcategory::Ui,
            QStringLiteral("滚轮事件: live=%1 delta=%2").arg(snapCoveLiveSelection_).arg(delta));
        if (snapCoveLiveSelection_ && !snapCoveShotSnapshotActive_ && delta != 0)
        {
            const int steps = delta / 120;
            if (steps != 0)
            {
                const qreal dpr =
                    snapCoveSafeDpr(segment ? segment->dpr : snapCoveRequest_.screenDpr);
                const int grow = qRound(steps * 8.0 * dpr);
                if (grow > 0)
                {
                    snapCoveApplyFrameRectPhysical(
                        snapCoveSelectionPhysical_.adjusted(-grow, -grow, grow, grow));
                }
                else if (grow < 0)
                {
                    snapCoveApplyFrameRectPhysical(snapCoveSelectionPhysical_.adjusted(
                        -grow / 2, -grow / 2, grow / 2, grow / 2));
                }
            }
        }
        wheel->accept();
        return true;
    }
    case QEvent::MouseButtonPress:
    {
        auto* mouse = static_cast<QMouseEvent*>(event);
        if (mouse->button() != Qt::LeftButton)
        {
            break;
        }
        const QPoint pressGlobal = mouse->globalPosition().toPoint();
        if (snapCoveToolBar_ && snapCoveToolBar_->isStylePopupDragging() &&
            !snapCoveToolBar_->stylePanelGlobalRect().contains(pressGlobal))
        {
            snapCoveToolBar_->endStylePopupDrag();
        }
        if (snapCoveToolBar_ && snapCoveToolBar_->stylePanelGlobalRect().contains(pressGlobal))
        {
            snapCoveToolBar_->beginStylePopupDrag(pressGlobal);
            mouse->accept();
            return true;
        }
        const QPoint pos = mouse->position().toPoint();
        int edge = snapCoveFrameEdgeAt(pos, view);
        if (segment)
        {
            edge &= segment->edgeMask;
        }
        if (!snapCoveLiveSelection_ || snapCoveShotSnapshotActive_ || view->isEditingText())
        {
            break;
        }
        if (edge == 0 && (!view->toolId().isEmpty() || view->hasInteractiveItemAt(pos)))
        {
            break;
        }
        snapCoveFrameDragging_ = true;
        snapCoveFrameDragEdge_ = edge;
        snapCoveFrameDragStartPhysical_ = snapCoveCursorPhysical();
        snapCoveFrameDragStartPhysicalRect_ = snapCoveSelectionPhysical_;
        if (snapCoveScene_)
        {
            snapCoveScene_->clearSelection();
        }
        snapCoveUpdateFrameCursor(pos, view);
        mouse->accept();
        return true;
    }
    case QEvent::MouseMove:
    {
        auto* mouse = static_cast<QMouseEvent*>(event);
        if (snapCoveToolBar_ && snapCoveToolBar_->isStylePopupDragging() &&
            (mouse->buttons() & Qt::LeftButton))
        {
            snapCoveToolBar_->moveStylePopupDragTo(mouse->globalPosition().toPoint());
            mouse->accept();
            return true;
        }
        if (snapCoveFrameDragging_ && (mouse->buttons() & Qt::LeftButton))
        {
            const QPoint delta = snapCoveCursorPhysical() - snapCoveFrameDragStartPhysical_;
            QRect desired = snapCoveFrameDragStartPhysicalRect_;
            const qreal dpr = snapCoveSafeDpr(segment ? segment->dpr : snapCoveRequest_.screenDpr);
            const int minimumSize = std::max(24, qRound(24.0 * dpr));
            if (snapCoveFrameDragEdge_ == 0)
            {
                desired.translate(delta);
            }
            else
            {
                if (snapCoveFrameDragEdge_ & 1)
                {
                    desired.setLeft(
                        std::min(desired.left() + delta.x(), desired.right() - minimumSize + 1));
                }
                if (snapCoveFrameDragEdge_ & 2)
                {
                    desired.setRight(
                        std::max(desired.right() + delta.x(), desired.left() + minimumSize - 1));
                }
                if (snapCoveFrameDragEdge_ & 4)
                {
                    desired.setTop(
                        std::min(desired.top() + delta.y(), desired.bottom() - minimumSize + 1));
                }
                if (snapCoveFrameDragEdge_ & 8)
                {
                    desired.setBottom(
                        std::max(desired.bottom() + delta.y(), desired.top() + minimumSize - 1));
                }
            }
            snapCoveApplyFrameRectPhysical(desired);
            mouse->accept();
            return true;
        }
        snapCoveUpdateFrameCursor(mouse->position().toPoint(), view);
        break;
    }
    case QEvent::MouseButtonRelease:
    {
        auto* mouse = static_cast<QMouseEvent*>(event);
        if (snapCoveToolBar_ && snapCoveToolBar_->isStylePopupDragging() &&
            mouse->button() == Qt::LeftButton)
        {
            snapCoveToolBar_->endStylePopupDrag();
            mouse->accept();
            return true;
        }
        if (snapCoveFrameDragging_ && mouse->button() == Qt::LeftButton)
        {
            snapCoveFrameDragging_ = false;
            snapCoveFrameDragEdge_ = 0;
            snapCoveSyncInlineSegments();
            snapCoveUpdateFrameCursor(mouse->position().toPoint(), view);
            snapCoveRaiseAboveOverlays();
            mouse->accept();
            return true;
        }
        break;
    }
    case QEvent::Leave:
        if (snapCoveLiveSelection_ && !snapCoveFrameDragging_)
        {
            view->applyToolCursor();
        }
        break;
    default:
        break;
    }
    return QWidget::eventFilter(watched, event);
}

void SnapCoveEditorWindow::snapCoveRaiseAboveOverlays()
{
#if defined(Q_OS_WIN)
    if (!snapCoveInlineMode_)
    {
        return;
    }
    if (!isVisible() && snapCoveSegments_.isEmpty())
    {
        return;
    }
    QVector<QWidget*> segments;
    for (const SnapCoveInlineSegment& segment : snapCoveSegments_)
    {
        if (segment.window && segment.window->isVisible())
        {
            segments.append(segment.window);
        }
    }
    if (segments.isEmpty() && isVisible())
    {
        segments.append(this);
    }
    if (segments.isEmpty())
    {
        return;
    }

    const HWND bar = snapCoveToolBar_ && snapCoveToolBar_->isVisible()
                         ? reinterpret_cast<HWND>(snapCoveToolBar_->winId())
                         : nullptr;
    const HWND anchor = bar ? bar : reinterpret_cast<HWND>(segments.first()->winId());
    if (!anchor)
    {
        return;
    }

    int overlays = 0;
    int moved = 0;
    for (QWidget* widget : QApplication::topLevelWidgets())
    {
        if (!widget || !widget->isVisible())
        {
            continue;
        }
        if (widget->objectName() != QStringLiteral("snapCoveOverlayWindow"))
        {
            continue;
        }
        const HWND overlay = reinterpret_cast<HWND>(widget->winId());
        if (!overlay)
        {
            continue;
        }
        ++overlays;
        if (SetWindowPos(overlay, anchor, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE))
        {
            ++moved;
        }
    }
    for (QWidget* segment : segments)
    {
        const HWND hwnd = reinterpret_cast<HWND>(segment->winId());
        if (!hwnd || hwnd == anchor)
        {
            continue;
        }
        SetWindowPos(hwnd, anchor, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
    }
    if (bar)
    {
        SetWindowPos(bar, HWND_TOP, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
    }
    if (snapCoveToolBar_ && snapCoveToolBar_->isStylePanelVisible())
    {
        if (QWidget* popup = snapCoveToolBar_->stylePopupWindow())
        {
            if (popup->isVisible() && popup->testAttribute(Qt::WA_WState_Created))
            {
                SetWindowPos(reinterpret_cast<HWND>(popup->winId()), HWND_TOP, 0, 0, 0, 0,
                             SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
            }
        }
    }
    snapcove::SnapCovePopupLayer::promoteVisiblePopups();

    if (overlays > 0 && moved == 0)
    {
        SNAPCOVE_LOG_WARN(logcategory::Ui,
                          QStringLiteral("内联窗口置顶失败: 遮罩 %1 个").arg(overlays));
    }
#elif defined(Q_OS_LINUX) || defined(Q_OS_MACOS)

    if (!snapCoveInlineMode_)
    {
        return;
    }
    if (!isVisible() && snapCoveSegments_.isEmpty())
    {
        return;
    }
    QVector<QWidget*> segments;
    for (const SnapCoveInlineSegment& segment : snapCoveSegments_)
    {
        if (segment.window && segment.window->isVisible())
        {
            segments.append(segment.window);
        }
    }
    if (segments.isEmpty() && isVisible())
    {
        segments.append(this);
    }
    if (segments.isEmpty())
    {
        return;
    }
    for (QWidget* widget : QApplication::topLevelWidgets())
    {
        if (widget && widget->isVisible() &&
            widget->objectName() == QStringLiteral("snapCoveOverlayWindow"))
        {
            widget->lower();
        }
    }
    for (QWidget* segment : segments)
    {
        segment->raise();
    }
    if (snapCoveToolBar_ && snapCoveToolBar_->isVisible())
    {
        snapCoveToolBar_->raiseBar();
        if (snapCoveToolBar_->isStylePanelVisible())
        {
            if (QWidget* popup = snapCoveToolBar_->stylePopupWindow())
            {
                if (popup->isVisible())
                {
                    popup->raise();
                }
            }
        }
    }
    snapcove::SnapCovePopupLayer::promoteVisiblePopups();
#endif
}

void SnapCoveEditorWindow::snapCoveApplyTool(const QString& toolId)
{
    if (!snapCoveView_)
    {
        return;
    }
    if (!snapCoveView_->selectTool(toolId))
    {
        return;
    }
    snapCoveToolBar_->setCurrentTool(toolId);

    if (toolId.isEmpty())
    {
        snapCoveSyncInlineViewsTool(toolId);
        snapCoveUpdateStyleContext(snapCoveView_->style(), 0, false);
        snapCoveToolBar_->setStylePanelVisible(false);
        return;
    }

    const SnapCoveAnnotationStyle base = snapCoveToolDefaultStyle(toolId);
    SnapCoveAnnotationStyle remembered = snapCoveRememberedStyle(toolId, base);
    if (toolId.endsWith(QStringLiteral("number")) && remembered.strokeWidth < 8.0)
    {
        remembered.strokeWidth = base.strokeWidth;
    }
    snapCoveView_->setStyle(remembered);
    snapCoveSyncInlineViewsTool(toolId);
    snapCoveUpdateStyleContext(remembered, snapCoveCapabilitiesForTool(toolId), false);
    if (snapCoveInlineMode_)
    {
        snapCoveToolBar_->setStylePanelVisible(snapCoveCapabilitiesForTool(toolId) != 0);
    }
    snapCoveRaiseAboveOverlays();
}

void SnapCoveEditorWindow::snapCoveUpdateStyleContext(const SnapCoveAnnotationStyle& style,
                                                      quint32 capabilities, bool hasSelection)
{
    if (snapCovePanel_)
    {
        snapCovePanel_->setContext(style, capabilities, hasSelection);
    }
    if (snapCoveInlineMode_ && snapCoveToolBar_)
    {
        snapCoveToolBar_->setStyleAvailable(capabilities != 0);
    }
}

SnapCoveAnnotationStyle SnapCoveEditorWindow::snapCoveToolDefaultStyle(const QString& toolId) const
{
    if (snapCoveRegistry_ && !toolId.isEmpty())
    {
        std::unique_ptr<SnapCoveAnnotationToolInterface> tool =
            snapCoveRegistry_->createTool(toolId);
        if (tool)
        {
            return tool->defaultStyle();
        }
    }
    return {};
}

qreal SnapCoveEditorWindow::snapCoveBaseStrokeWidth()
{
    return 3.0;
}

qreal SnapCoveEditorWindow::snapCoveBaseFontSize()
{
    return 0.0;
}

SnapCoveAnnotationStyle
SnapCoveEditorWindow::snapCoveRememberedStyle(const QString& toolId,
                                              const SnapCoveAnnotationStyle& base) const
{
    SnapCoveAnnotationToolDescriptor descriptor;
    if (!snapCoveToolDescriptor(toolId, &descriptor) || descriptor.styleConfigKey.isEmpty() ||
        !snapCoveConfig_)
    {
        return base;
    }

    SnapCoveAnnotationStyle result = base;
    const int styleIndex = descriptor.styleConfigKey.lastIndexOf(QStringLiteral("style."));
    if (styleIndex > 0)
    {
        const QString prefix = descriptor.styleConfigKey.left(styleIndex);
        const QColor defaultColor(
            snapCoveConfig_->value(prefix + QStringLiteral("defaultColor")).toString());
        if (defaultColor.isValid() && base.strokeColor == QColor(255, 59, 48))
        {
            result.strokeColor = defaultColor;
            if (base.fillColor == QColor(255, 59, 48, 48))
            {
                QColor fill = defaultColor;
                fill.setAlpha(48);
                result.fillColor = fill;
            }
        }
        const int width =
            snapCoveConfig_->value(prefix + QStringLiteral("defaultLineWidth")).toInt();
        if (width > 0 && result.strokeWidth == snapCoveBaseStrokeWidth())
        {
            result.strokeWidth = width;
        }
        const int fontSize =
            snapCoveConfig_->value(prefix + QStringLiteral("defaultFontSize")).toInt();
        if (fontSize > 0 && result.fontSize == snapCoveBaseFontSize())
        {
            result.fontSize = fontSize;
        }
        const int mosaicBlock =
            snapCoveConfig_->value(prefix + QStringLiteral("mosaicBlockSize")).toInt();
        if (mosaicBlock > 0)
        {
            result.mosaicBlockSize = mosaicBlock;
        }
        const int blurRadius =
            snapCoveConfig_->value(prefix + QStringLiteral("blurRadius")).toInt();
        if (blurRadius > 0)
        {
            result.blurRadius = blurRadius;
        }
    }

    const QString raw = snapCoveConfig_->value(descriptor.styleConfigKey).toString();
    if (raw.trimmed().isEmpty())
    {
        return result;
    }
    QJsonParseError parseError;
    const QJsonDocument parsed = QJsonDocument::fromJson(raw.toUtf8(), &parseError);
    if (parseError.error != QJsonParseError::NoError || !parsed.isObject())
    {
        return result;
    }
    const QJsonObject object = parsed.object();
    if (object.isEmpty())
    {
        return result;
    }
    return SnapCoveAnnotationStyle::fromJson(object, result);
}

void SnapCoveEditorWindow::snapCovePersistStyle(const SnapCoveAnnotationStyle& style)
{
    if (!snapCoveConfig_ || !snapCoveView_)
    {
        return;
    }
    SnapCoveAnnotationToolDescriptor descriptor;
    const QString toolId = snapCoveView_->toolId();
    if (toolId.isEmpty() || !snapCoveToolDescriptor(toolId, &descriptor) ||
        descriptor.styleConfigKey.isEmpty())
    {
        return;
    }
    const QString payload =
        QString::fromUtf8(QJsonDocument(style.toJson()).toJson(QJsonDocument::Compact));
    QString error;
    if (!snapCoveConfig_->setValue(descriptor.styleConfigKey, payload, &error))
    {
        SNAPCOVE_LOG_WARN(logcategory::Ui, QStringLiteral("保存标注样式失败: %1").arg(error));
    }
}

void SnapCoveEditorWindow::snapCoveOnStyleEdited(const SnapCoveAnnotationStyle& style)
{
    if (!snapCoveView_)
    {
        return;
    }
    if (snapCoveView_->selectedAnnotationItems().isEmpty())
    {
        snapCoveView_->setStyle(style);
    }
    else
    {
        snapCoveView_->applyStyleToSelection(style);
    }
    for (const SnapCoveInlineSegment& segment : snapCoveSegments_)
    {
        if (!segment.view || segment.view == snapCoveView_)
        {
            continue;
        }
        if (segment.view->selectedAnnotationItems().isEmpty())
        {
            segment.view->setStyle(style);
        }
        else
        {
            segment.view->applyStyleToSelection(style);
        }
    }
    snapCovePersistStyle(style);
}

void SnapCoveEditorWindow::snapCoveOnToolStyleAdjusted(const SnapCoveAnnotationStyle& style)
{
    auto* source = qobject_cast<SnapCoveAnnotationView*>(sender());
    SnapCoveAnnotationView* target = source ? source : snapCoveView_;
    if (!target)
    {
        return;
    }
    for (const SnapCoveInlineSegment& segment : snapCoveSegments_)
    {
        if (!segment.view || segment.view == target)
        {
            continue;
        }
        if (segment.view->selectedAnnotationItems().isEmpty())
        {
            segment.view->setStyle(style);
        }
    }
    if (snapCoveView_ && snapCoveView_ != target &&
        snapCoveView_->selectedAnnotationItems().isEmpty())
    {
        snapCoveView_->setStyle(style);
    }

    const QVector<SnapCoveAnnotationItem*> items = target->selectedAnnotationItems();
    const quint32 capabilities = items.isEmpty() ? snapCoveCapabilitiesForTool(target->toolId())
                                                 : snapCoveCapabilitiesForItems(items);
    snapCoveUpdateStyleContext(style, capabilities, !items.isEmpty());
    snapCovePersistStyle(style);
}

void SnapCoveEditorWindow::snapCoveResetStyle()
{
    if (!snapCoveView_)
    {
        return;
    }
    const QString toolId = snapCoveView_->toolId();
    if (toolId.isEmpty())
    {
        return;
    }
    const SnapCoveAnnotationStyle style = snapCoveToolDefaultStyle(toolId);
    if (snapCoveView_->selectedAnnotationItems().isEmpty())
    {
        snapCoveView_->setStyle(style);
    }
    else
    {
        snapCoveView_->applyStyleToSelection(style);
    }
    snapCoveUpdateStyleContext(style, snapCoveCapabilitiesForTool(toolId),
                               !snapCoveView_->selectedAnnotationItems().isEmpty());
    snapCovePersistStyle(style);
}

bool SnapCoveEditorWindow::snapCoveToolDescriptor(
    const QString& toolId, SnapCoveAnnotationToolDescriptor* descriptor) const
{
    if (!snapCoveRegistry_ || !descriptor || toolId.isEmpty())
    {
        return false;
    }
    for (const SnapCoveAnnotationToolDescriptor& candidate : snapCoveRegistry_->tools())
    {
        if (candidate.id == toolId)
        {
            *descriptor = candidate;
            return true;
        }
    }
    return false;
}

quint32 SnapCoveEditorWindow::snapCoveCapabilitiesForTool(const QString& toolId) const
{
    SnapCoveAnnotationToolDescriptor descriptor;
    return snapCoveToolDescriptor(toolId, &descriptor) ? descriptor.capabilities : 0u;
}

quint32 SnapCoveEditorWindow::snapCoveCapabilitiesForItems(
    const QVector<SnapCoveAnnotationItem*>& items) const
{
    if (items.isEmpty())
    {
        return 0u;
    }
    quint32 capabilities = snapCoveCapabilitiesForTool(items.first()->typeId());
    for (int index = 1; index < items.size(); ++index)
    {
        capabilities &= snapCoveCapabilitiesForTool(items.at(index)->typeId());
    }
    return capabilities;
}

QImage SnapCoveEditorWindow::snapCoveRenderImage()
{
    if (!snapCoveScene_)
    {
        return {};
    }
    if (snapCoveView_)
    {
        snapCoveView_->commitTextEditing();
    }
    for (const SnapCoveInlineSegment& segment : snapCoveSegments_)
    {
        if (segment.view && segment.view != snapCoveView_)
        {
            segment.view->commitTextEditing();
        }
    }
    if (!snapCoveTranslatedImage_.isNull())
    {
        return snapCoveTranslatedImage_;
    }
    const bool hasVisibleAnnotations = [this]
    {
        for (SnapCoveAnnotationItem* item : snapCoveScene_->annotationItems())
        {
            if (item && item->isVisible())
            {
                return true;
            }
        }
        return false;
    }();
    if (!hasVisibleAnnotations)
    {
        if (!snapCoveDesktopRecordRect_.isEmpty() && !snapCoveDesktopRecordImage_.isNull())
        {
            const QRect selection = snapCoveDesktopRecordRect_.toAlignedRect().intersected(
                snapCoveDesktopRecordImage_.rect());
            if (!selection.isEmpty())
            {
                if (selection == snapCoveDesktopRecordImage_.rect())
                {
                    return snapCoveDesktopRecordImage_;
                }
                return snapCoveDesktopRecordImage_.copy(selection);
            }
        }
        const QImage& background = snapCoveScene_->backgroundImage();
        if (background.isNull())
        {
            return {};
        }
        if (snapCoveLiveSelection_)
        {
            const QRect selection =
                snapCoveExportSceneRect().toAlignedRect().intersected(background.rect());
            if (selection.isEmpty())
            {
                return {};
            }
            if (selection == background.rect())
            {
                return background;
            }
            return background.copy(selection);
        }
        return background;
    }
    if (snapCoveShotSnapshotActive_ && snapCoveShotCursor_.index() < 0 &&
        snapCoveDesktopRecordRect_.isEmpty())
    {
        return snapCoveScene_->renderImage();
    }
    if (snapCoveLiveSelection_ || !snapCoveDesktopRecordRect_.isEmpty())
    {
        return snapCoveScene_->renderImage(snapCoveExportSceneRect());
    }
    return snapCoveScene_->renderImage();
}

void SnapCoveEditorWindow::snapCoveCopy()
{
    const QImage image = snapCoveRenderImage();
    if (image.isNull())
    {
        QMessageBox::warning(
            this,
            snapCoveText(QStringLiteral("screenshot.error.title"), QStringLiteral("截图失败")),
            snapCoveText(QStringLiteral("editor.error.render"),
                         QStringLiteral("无法生成导出图像")));
        return;
    }
    QString error;
    if (!snapCoveOutput_->copyImage(image, &error))
    {
        QMessageBox::warning(
            this,
            snapCoveText(QStringLiteral("screenshot.error.copyTitle"), QStringLiteral("复制失败")),
            error);
        return;
    }
    snapCoveRecordHistory(image);

    const bool autoSave =
        snapCoveConfig_ &&
        snapCoveConfig_->value(QString::fromLatin1(outputconfig::AutoSave)).toBool();
    if (autoSave)
    {
        QString quickPath;
        QString quickError;
        if (snapCoveQuickSaveImage(snapCoveOutput_, snapCoveConfig_, image,
                                   snapCoveRequest_.sourceId, &quickPath, &quickError))
        {
            SNAPCOVE_LOG_INFO(logcategory::Output, QStringLiteral("自动保存: %1").arg(quickPath));
        }
        else
        {
            SNAPCOVE_LOG_WARN(logcategory::Output,
                              QStringLiteral("自动保存失败: %1").arg(quickError));
        }
    }

    snapCoveOutput_->showToast(QStringLiteral("%1 · %2 × %3")
                                   .arg(snapCoveText(QStringLiteral("screenshot.toast.copied"),
                                                     QStringLiteral("已复制到剪贴板")))
                                   .arg(image.width())
                                   .arg(image.height()));
    snapCoveMarkClean();
    if (snapCoveRequest_.onFinished)
    {
        SnapCoveEditorResult result;
        result.image = image;
        result.annotationJson = snapCoveCurrentAnnotationJson();
        auto finished = snapCoveRequest_.onFinished;
        snapCoveRequest_.onFinished = nullptr;
        finished(result);
    }
    close();
}

void SnapCoveEditorWindow::snapCoveCopyAndClose()
{
    if (snapCoveCopyAndClosePending_)
    {
        return;
    }
    snapCoveCopyAndClosePending_ = true;

    QElapsedTimer timer;
    timer.start();

    if (snapCoveView_)
    {
        snapCoveView_->commitTextEditing();
    }
    for (const SnapCoveInlineSegment& segment : snapCoveSegments_)
    {
        if (segment.view && segment.view != snapCoveView_)
        {
            segment.view->commitTextEditing();
        }
    }

    if (snapCoveToolBar_ && snapCoveToolBar_->isInlineMode())
    {
        snapCoveToolBar_->setStylePanelVisible(false);
        snapCoveToolBar_->hide();
    }
    for (const SnapCoveInlineSegment& segment : snapCoveSegments_)
    {
        if (segment.window)
        {
            segment.window->hide();
        }
        if (segment.frame)
        {
            segment.frame->hide();
        }
        if (segment.view && segment.view != snapCoveView_)
        {
            segment.view->hide();
        }
    }
    hide();
    const qint64 clickToHideMs = timer.elapsed();
    QCoreApplication::processEvents(QEventLoop::ExcludeUserInputEvents, 1);

    const qint64 renderStartMs = timer.elapsed();
    const QImage image = snapCoveRenderImage();
    const qint64 renderMs = timer.elapsed() - renderStartMs;
    const QString annotationJson = snapCoveCurrentAnnotationJson();

    if (image.isNull())
    {
        SNAPCOVE_LOG_WARN(
            logcategory::Output,
            QStringLiteral("复制并关闭: 渲染导出图像失败，clickToHide=%1ms").arg(clickToHideMs));
        if (snapCoveOutput_)
        {
            snapCoveOutput_->showToast(snapCoveText(QStringLiteral("editor.error.render"),
                                                    QStringLiteral("无法生成导出图像")),
                                       4000);
        }
        snapCoveMarkClean();
        closeWithoutPrompt();
        return;
    }

    const bool addToHistory =
        snapCoveHistory_ && snapCoveHistory_->isEnabled() &&
        (!snapCoveConfig_ ||
         snapCoveConfig_->value(QString::fromLatin1(outputconfig::AddToHistory)).toBool());

    const bool autoSave =
        snapCoveConfig_ &&
        snapCoveConfig_->value(QString::fromLatin1(outputconfig::AutoSave)).toBool();

    SnapCoveAsyncCopyRequest request;
    request.image = image;
    const QImage historyBase = snapCoveHistoryBaseImage();
    request.historyImage = historyBase.isNull() ? image : historyBase;
    request.annotationJson = annotationJson;
    request.historySnapshot = snapCoveCurrentSnapshot();
    request.historyRecordId = snapCoveRequest_.historyRecordId;
    request.sourceId = snapCoveRequest_.sourceId;
    request.addToHistory = addToHistory;
    request.autoSave = autoSave;
    request.clickToHideMs = clickToHideMs;
    request.renderMs = renderMs;
    request.copyAsFileFormat =
        snapCoveConfig_
            ? snapCoveConfig_->value(QStringLiteral("snapcove.output.copyAsFile")).toString()
            : QStringLiteral("auto");
    request.copyAsFileQuality =
        snapCoveConfig_
            ? std::clamp(snapCoveConfig_->value(QStringLiteral("snapcove.output.quality")).toInt(),
                         1, 100)
            : 90;

    if (autoSave)
    {
        const auto configValue = [this](const char* key)
        { return snapCoveConfig_ ? snapCoveConfig_->value(QString::fromLatin1(key)) : QVariant(); };
        request.autoSaveDirectory = configValue(outputconfig::Directory).toString().trimmed();
        if (request.autoSaveDirectory.isEmpty())
        {
            request.autoSaveDirectory = snapCoveDefaultOutputDirectory();
        }
        request.autoSaveFormat = configValue(outputconfig::Format).toString().trimmed();
        if (request.autoSaveFormat.isEmpty())
        {
            request.autoSaveFormat = QStringLiteral("png");
        }
        request.autoSaveFilenameTemplate = configValue(outputconfig::FilenameTemplate).toString();
        request.autoSaveConflictPolicy = configValue(outputconfig::ConflictPolicy).toString();
        const int configuredQuality = configValue(outputconfig::Quality).toInt();
        request.autoSaveQuality =
            std::clamp(configuredQuality > 0 ? configuredQuality : 90, 1, 100);
        request.openFolderAfterSave = configValue(outputconfig::OpenFolderAfterSave).toBool();
    }

    request.successMessage = QStringLiteral("%1 · %2 × %3")
                                 .arg(snapCoveText(QStringLiteral("screenshot.toast.copied"),
                                                   QStringLiteral("已复制到剪贴板")))
                                 .arg(image.width())
                                 .arg(image.height());
    request.copyFailurePrefix = QStringLiteral("%1: ").arg(
        snapCoveText(QStringLiteral("screenshot.error.copyTitle"), QStringLiteral("复制失败")));
    request.historyFailurePrefix = QStringLiteral("历史记录写入失败: ");
    request.autoSaveFailurePrefix = QStringLiteral("自动保存失败: ");

    SNAPCOVE_LOG_INFO(logcategory::Output,
                      QStringLiteral("复制并关闭: 点击→隐藏 %1ms，渲染 %2ms，开始后台复制")
                          .arg(clickToHideMs)
                          .arg(renderMs));

    snapCoveMarkClean();
    auto finished = snapCoveRequest_.onFinished;
    snapCoveRequest_.onFinished = nullptr;
    if (finished)
    {
        SnapCoveEditorResult result;
        result.image = image;
        result.annotationJson = annotationJson;
        finished(result);
    }

    snapCoveStartAsyncCopy(request, snapCoveHistory_, snapCoveOutput_);
    closeWithoutPrompt();
}

void SnapCoveEditorWindow::snapCoveSave()
{
    const QImage image = snapCoveRenderImage();
    if (image.isNull())
    {
        QMessageBox::warning(
            this,
            snapCoveText(QStringLiteral("screenshot.error.title"), QStringLiteral("截图失败")),
            snapCoveText(QStringLiteral("editor.error.render"),
                         QStringLiteral("无法生成导出图像")));
        return;
    }

    QString savedPath;
    QString error;
    const QString suggested = snapCoveImagePath_;
    if (!snapCoveOutput_->saveImageWithDialog(image, this, suggested, &savedPath, &error))
    {
        QMessageBox::warning(
            this,
            snapCoveText(QStringLiteral("screenshot.error.saveTitle"), QStringLiteral("保存失败")),
            error);
        return;
    }
    if (savedPath.isEmpty())
    {
        return;
    }

    snapCoveImagePath_ = savedPath;
    QString sidecarError;
    if (!snapCoveWriteSidecar(savedPath, &sidecarError) && !sidecarError.isEmpty())
    {
        SNAPCOVE_LOG_WARN(logcategory::Ui, sidecarError);
        snapCoveOutput_->showToast(sidecarError, 3500);
    }
    snapCoveRecordHistory(image);
    snapCoveOutput_->showToast(QStringLiteral("%1: %2").arg(
        snapCoveText(QStringLiteral("screenshot.toast.saved"), QStringLiteral("已保存")),
        savedPath));
    snapCoveMarkClean();
    if (snapCoveRequest_.onFinished)
    {
        SnapCoveEditorResult result;
        result.image = image;
        result.annotationJson = snapCoveCurrentAnnotationJson();
        result.savedPath = savedPath;
        result.saved = true;
        auto finished = snapCoveRequest_.onFinished;
        snapCoveRequest_.onFinished = nullptr;
        finished(result);
    }
    close();
}

void SnapCoveEditorWindow::snapCovePin()
{
    const QImage image = snapCoveRenderImage();
    if (image.isNull())
    {
        QMessageBox::warning(
            this,
            snapCoveText(QStringLiteral("screenshot.error.title"), QStringLiteral("截图失败")),
            snapCoveText(QStringLiteral("editor.error.render"),
                         QStringLiteral("无法生成导出图像")));
        return;
    }
    if (!snapCoveEvents_)
    {
        SNAPCOVE_LOG_WARN(logcategory::Ui, QStringLiteral("贴图失败：事件总线不可用"));
        snapCoveOutput_->showToast(
            snapCoveText(QStringLiteral("editor.error.pin"), QStringLiteral("贴图功能不可用")));
        return;
    }

    QVariantMap payload;
    payload.insert(QStringLiteral("image"), QVariant::fromValue(image));
    if (!snapCoveRequest_.inlineGeometryDip.isEmpty())
    {
        payload.insert(QStringLiteral("positionDip"), snapCoveRequest_.inlineGeometryDip.topLeft());
    }
    snapCoveEvents_->publish(QStringLiteral("snapcove.pin.request"), payload);

    const QString annotationJson = snapCoveCurrentAnnotationJson();
    const QImage historyBase = snapCoveHistoryBaseImage();
    const QImage historyImage = historyBase.isNull() ? image : historyBase;
    const SnapCoveHistorySnapshot snapshot = snapCoveCurrentSnapshot();
    const QString sourceId = snapCoveRequest_.sourceId;
    const qint64 recordId = snapCoveRequest_.historyRecordId;
    const bool addToHistory =
        snapCoveHistory_ && snapCoveHistory_->isEnabled() &&
        (!snapCoveConfig_ ||
         snapCoveConfig_->value(QString::fromLatin1(outputconfig::AddToHistory)).toBool());
    SnapCoveHistoryServiceInterface* history = snapCoveHistory_;

    snapCoveMarkClean();
    if (snapCoveRequest_.onFinished)
    {
        SnapCoveEditorResult result;
        result.image = image;
        result.annotationJson = annotationJson;
        auto finished = snapCoveRequest_.onFinished;
        snapCoveRequest_.onFinished = nullptr;
        finished(result);
    }
    bool deferClose = false;
#if defined(Q_OS_LINUX) || defined(Q_OS_FREEBSD)
    deferClose = snapCoveIsWaylandSession();
#endif
    if (deferClose)
    {
        QTimer::singleShot(450, this, [this] { close(); });
    }
    else
    {
        close();
    }

    if (!addToHistory || !history)
    {
        return;
    }
    snapCoveStartAsyncHistoryWrite(history, recordId, historyImage, sourceId, annotationJson,
                                   snapshot);
}

void SnapCoveEditorWindow::snapCoveRequestLongCapture()
{
    if (!snapCoveEvents_)
    {
        SNAPCOVE_LOG_WARN(logcategory::Ui, QStringLiteral("长截图失败：事件总线不可用"));
        snapCoveOutput_->showToast(snapCoveText(QStringLiteral("longshot.error.unavailable"),
                                                QStringLiteral("长截图功能不可用")));
        return;
    }

    QRect selectionDip = snapCoveRequest_.inlineGeometryDip;
    if (selectionDip.isEmpty())
    {
        selectionDip = QRect(QPoint(0, 0), snapCoveRequest_.image.size());
    }
    QRect selectionPhysical = snapCoveSelectionPhysical_;
    if (selectionPhysical.isEmpty())
    {
        const qreal dpr = snapCoveRequest_.screenDpr > 0.0 ? snapCoveRequest_.screenDpr : 1.0;
        selectionPhysical = QRect(selectionDip.topLeft() * dpr, selectionDip.size() * dpr);
    }

    QVariantMap payload;
    payload.insert(QStringLiteral("selectionPhysical"), selectionPhysical);
    payload.insert(QStringLiteral("selectionDip"), selectionDip);
    payload.insert(QStringLiteral("screenDpr"), snapCoveRequest_.screenDpr);
    snapCoveEvents_->publish(QStringLiteral("snapcove.longshot.request"), payload);

    SNAPCOVE_LOG_INFO(logcategory::Ui, QStringLiteral("请求长截图: 选区 %1x%2 DIP=%3,%4")
                                           .arg(selectionPhysical.width())
                                           .arg(selectionPhysical.height())
                                           .arg(selectionDip.x())
                                           .arg(selectionDip.y()));
    closeWithoutPrompt();
}

void SnapCoveEditorWindow::snapCoveRequestTranslate()
{
    if (!snapCoveTranslateRequestId_.isEmpty())
    {
        return;
    }
    snapCoveCommitAllTextEdits();
    const QImage image = snapCoveRenderImage();
    if (image.isNull())
    {
        if (snapCoveOutput_)
        {
            snapCoveOutput_->showToast(
                snapCoveText(QStringLiteral("editor.error.render"),
                             QStringLiteral("无法生成导出图像")));
        }
        return;
    }
    if (!snapCoveEvents_)
    {
        SNAPCOVE_LOG_WARN(logcategory::Ui, QStringLiteral("翻译失败：事件总线不可用"));
        if (snapCoveOutput_)
        {
            snapCoveOutput_->showToast(
                snapCoveText(QStringLiteral("editor.error.translate"),
                             QStringLiteral("翻译功能不可用")));
        }
        return;
    }

    const QString requestId =
        QStringLiteral("translate-inline-%1").arg(QUuid::createUuid().toString(QUuid::WithoutBraces));
    snapCoveTranslateRequestId_ = requestId;
    if (snapCoveTranslateTimeoutTimer_)
    {
        int timeoutSeconds =
            snapCoveConfigValue(snapCoveConfig_,
                                QString::fromLatin1(translateconfig::TimeoutSeconds), 60)
                .toInt();
        timeoutSeconds = std::clamp(timeoutSeconds, 5, 180);
        snapCoveTranslateTimeoutTimer_->start((timeoutSeconds + 30) * 1000);
    }
    snapCoveHideTranslateChrome();
    if (snapCoveOutput_)
    {
        snapCoveOutput_->showToast(snapCoveText(QStringLiteral("translate.status.recognizing"),
                                                QStringLiteral("正在识别并翻译…")));
    }
    QVariantMap payload;
    payload.insert(QStringLiteral("image"), QVariant::fromValue(image));
    payload.insert(QStringLiteral("source"), QStringLiteral("editor"));
    payload.insert(QStringLiteral("inline"), true);
    payload.insert(QStringLiteral("requestId"), requestId);
    snapCoveEvents_->publish(QStringLiteral("snapcove.translate.image.requested"), payload);
    SNAPCOVE_LOG_INFO(logcategory::Ui,
                      QStringLiteral("请求图片翻译: %1x%2").arg(image.width()).arg(image.height()));
}

void SnapCoveEditorWindow::snapCoveRequestScreenRecord()
{
    if (!snapCoveEvents_)
    {
        SNAPCOVE_LOG_WARN(logcategory::Ui, QStringLiteral("录屏失败：事件总线不可用"));
        snapCoveOutput_->showToast(snapCoveText(QStringLiteral("record.error.unavailable"),
                                                QStringLiteral("录屏功能不可用")));
        return;
    }
    QRect selectionDip = snapCoveRequest_.inlineGeometryDip;
    if (selectionDip.isEmpty())
    {
        selectionDip = QRect(QPoint(0, 0), snapCoveRequest_.image.size());
    }
    QRect selectionPhysical = snapCoveSelectionPhysical_;
    if (selectionPhysical.isEmpty())
    {
        const qreal dpr = snapCoveRequest_.screenDpr > 0.0 ? snapCoveRequest_.screenDpr : 1.0;
        selectionPhysical = QRect(selectionDip.topLeft() * dpr, selectionDip.size() * dpr);
    }

    QVariantMap payload;
    payload.insert(QStringLiteral("selectionPhysical"), selectionPhysical);
    payload.insert(QStringLiteral("selectionDip"), selectionDip);
    payload.insert(QStringLiteral("screenDpr"), snapCoveRequest_.screenDpr);
    snapCoveEvents_->publish(QStringLiteral("snapcove.record.request"), payload);
    SNAPCOVE_LOG_INFO(logcategory::Ui, QStringLiteral("请求录屏: 选区 %1x%2")
                                           .arg(selectionPhysical.width())
                                           .arg(selectionPhysical.height()));
    closeWithoutPrompt();
}

bool SnapCoveEditorWindow::snapCoveWriteSidecar(const QString& imagePath, QString* error)
{
    if (!snapCoveScene_)
    {
        return false;
    }
    const QVector<SnapCoveAnnotationItem*> items = snapCoveScene_->annotationItems();
    const QString sidecar = snapCoveAnnotationSidecarPath(imagePath);
    if (items.isEmpty())
    {
        if (QFile::exists(sidecar) && !QFile::remove(sidecar))
        {
            if (error)
            {
                *error = QStringLiteral("无法删除旧标注文件: %1").arg(sidecar);
            }
            return false;
        }
        return true;
    }

    QJsonObject document;
    QString serializeError;
    const bool serialized =
        ((snapCoveLiveSelection_ && !snapCoveShotSnapshotActive_) ||
         !snapCoveDesktopRecordRect_.isEmpty())
            ? snapCoveSerializeAnnotationScene(*snapCoveScene_, &document, &serializeError,
                                               snapCoveExportSceneRect())
            : snapCoveSerializeAnnotationScene(*snapCoveScene_, &document, &serializeError);
    if (!serialized)
    {
        if (error)
        {
            *error = QStringLiteral("序列化标注失败: %1").arg(serializeError);
        }
        return false;
    }
    if (!snapCoveWriteAnnotationSidecar(imagePath, document, error))
    {
        return false;
    }
    return true;
}

QString SnapCoveEditorWindow::snapCoveSceneAnnotationJson(bool exportRect) const
{
    if (!snapCoveScene_ || snapCoveScene_->annotationItems().isEmpty())
    {
        return {};
    }
    QJsonObject document;
    QString serializeError;
    const bool serialized =
        exportRect ? snapCoveSerializeAnnotationScene(*snapCoveScene_, &document, &serializeError,
                                                      snapCoveExportSceneRect())
                   : snapCoveSerializeAnnotationScene(*snapCoveScene_, &document, &serializeError);
    if (!serialized)
    {
        SNAPCOVE_LOG_WARN(logcategory::Ui,
                          QStringLiteral("历史记录序列化标注失败: %1").arg(serializeError));
        return {};
    }
    return QString::fromUtf8(QJsonDocument(document).toJson(QJsonDocument::Compact));
}

QString SnapCoveEditorWindow::snapCoveCurrentAnnotationJson() const
{
    const bool exportRect = (snapCoveLiveSelection_ && !snapCoveShotSnapshotActive_) ||
                            !snapCoveDesktopRecordRect_.isEmpty();
    return snapCoveSceneAnnotationJson(exportRect);
}

bool SnapCoveEditorWindow::snapCoveHasUnsavedChanges() const
{
    return snapCoveRestoredDirty_ || (snapCoveUndoStack_ && !snapCoveUndoStack_->isClean()) ||
           (snapCoveShotSnapshotActive_ && snapCoveShotCurrentDirty_);
}

void SnapCoveEditorWindow::snapCoveMarkClean()
{
    snapCoveRestoredDirty_ = false;
    if (snapCoveUndoStack_)
    {
        snapCoveUndoStack_->setClean();
    }
}

bool SnapCoveEditorWindow::snapCoveApplyAnnotationJson(const QString& annotationJson,
                                                       bool showWarning, const QPointF& offset,
                                                       const QSize& canvasSize)
{
    if (!snapCoveScene_ || !snapCoveRegistry_ || !snapCoveView_)
    {
        return false;
    }
    snapCoveCommitAllTextEdits();
    if (snapCoveView_)
    {
        snapCoveView_->cancelTransientInteraction();
    }
    for (const SnapCoveInlineSegment& segment : snapCoveSegments_)
    {
        if (segment.view && segment.view != snapCoveView_)
        {
            segment.view->cancelTransientInteraction();
        }
    }

    QJsonObject document;
    if (annotationJson.trimmed().isEmpty())
    {
        const QImage& background = snapCoveScene_->backgroundImage();
        if (background.isNull())
        {
            return false;
        }
        QJsonObject canvas;
        canvas.insert(QStringLiteral("width"), background.width());
        canvas.insert(QStringLiteral("height"), background.height());
        document.insert(QStringLiteral("version"), SNAPCOVE_ANNOTATION_DOCUMENT_VERSION);
        document.insert(QStringLiteral("canvas"), canvas);
        document.insert(QStringLiteral("items"), QJsonArray());
    }
    else
    {
        QJsonParseError parseError;
        const QJsonDocument parsed = QJsonDocument::fromJson(annotationJson.toUtf8(), &parseError);
        if (parseError.error != QJsonParseError::NoError || !parsed.isObject())
        {
            if (showWarning)
            {
                QMessageBox::warning(
                    this,
                    snapCoveText(QStringLiteral("editor.error.loadTitle"),
                                 QStringLiteral("无法载入标注")),
                    snapCoveText(QStringLiteral("editor.error.loadText"),
                                 QStringLiteral("标注 JSON 格式错误，已按无标注打开。")));
            }
            return false;
        }
        document = parsed.object();
    }

    snapCoveShiftAnnotationDocument(&document, offset, canvasSize);

    QString loadError;
    if (!snapCoveLoadAnnotationScene(*snapCoveScene_, document, snapCoveRegistry_, &loadError))
    {
        if (showWarning)
        {
            QMessageBox::warning(this,
                                 snapCoveText(QStringLiteral("editor.error.loadTitle"),
                                              QStringLiteral("无法载入标注")),
                                 loadError);
        }
        return false;
    }

    snapCoveView_->adoptSceneItems();
    for (const SnapCoveInlineSegment& segment : snapCoveSegments_)
    {
        if (segment.view && segment.view != snapCoveView_)
        {
            segment.view->adoptSceneItems();
        }
    }
    snapCoveUndoStack_->clear();
    snapCoveUndoStack_->setClean();
    return true;
}

bool SnapCoveEditorWindow::snapCoveLoadShotRecords(QString* error)
{
    snapCoveShotRecords_.clear();
    snapCoveShotCursor_.setCount(0);
    snapCoveShotCursor_.reset();

    if (!snapCoveHistory_ || !snapCoveRequest_.allowShotHistoryBrowse ||
        !snapCoveHistory_->isEnabled() || snapCoveRequest_.shotHistoryCount <= 0)
    {
        return false;
    }
    if (!snapCoveHistory_->isEnabled())
    {
        if (error)
        {
            *error = QStringLiteral("历史服务未启用");
        }
        return false;
    }

    const int limit = std::clamp(snapCoveRequest_.shotHistoryCount + 1, 1, 1001);
    const QVector<SnapCoveHistoryRecord> records =
        snapCoveHistory_->records(QString(), limit, 0, error);
    for (const SnapCoveHistoryRecord& record : records)
    {
        if (snapCoveBaseHistoryRecordId_ > 0 && record.id == snapCoveBaseHistoryRecordId_)
        {
            continue;
        }
        if (snapCoveShotRecords_.size() >= snapCoveRequest_.shotHistoryCount)
        {
            break;
        }
        snapCoveShotRecords_.append(record);
    }
    snapCoveShotCursor_.setCount(snapCoveShotRecords_.size());
    snapCoveShotCursor_.reset();
    if (snapCoveShotRecords_.isEmpty())
    {
        if (error && error->isEmpty())
        {
            *error = QStringLiteral("没有可用的截图记录");
        }
        return false;
    }
    return true;
}

void SnapCoveEditorWindow::snapCoveBeginShotSnapshot()
{
    if (snapCoveShotSnapshotActive_ || !snapCoveScene_)
    {
        return;
    }
    snapCoveCommitAllTextEdits();
    snapCoveShotCurrentDirty_ = snapCoveHasUnsavedChanges();
    snapCoveShotCurrentImage_ = snapCoveScene_->backgroundImage();
    snapCoveShotCurrentDesktopImage_ = snapCoveDesktopRecordImage_;
    snapCoveShotCurrentDesktopRect_ = snapCoveDesktopRecordRect_;
    snapCoveShotCurrentAnnotationJson_ = snapCoveSceneAnnotationJson(false);
    snapCoveShotCurrentHistoryId_ = snapCoveRequest_.historyRecordId;
    snapCoveShotCurrentImagePath_ = snapCoveImagePath_;
    snapCoveShotCurrentSourceId_ = snapCoveRequest_.sourceId;
    snapCoveShotSnapshotActive_ = true;
}

void SnapCoveEditorWindow::snapCoveUpdateShotRecordView(bool navigating)
{
    if (!snapCoveView_ || !snapCoveScene_)
    {
        return;
    }
    if (!snapCoveLiveSelection_)
    {
        snapCoveView_->fitToWindow();
        if (snapCoveInlineMode_ && snapCoveToolBar_)
        {
            snapCovePositionInlineWindows();
            snapCoveToolBar_->showBar();
            snapCoveToolBar_->raiseBar();
        }
        if (navigating)
        {
            snapCoveView_->setFocus(Qt::OtherFocusReason);
        }
        return;
    }

    if (navigating)
    {
        for (const SnapCoveInlineSegment& segment : snapCoveSegments_)
        {
            if (segment.window && segment.window != this)
            {
                segment.window->hide();
            }
        }
        snapCoveView_->setAlignment(Qt::AlignCenter);
        snapCoveView_->setSceneRect(QRectF(snapCoveScene_->backgroundImage().rect()));
        snapCoveView_->fitToWindow();
        if (snapCoveInlineMode_)
        {
            snapCovePositionInlineWindows();
            snapCoveToolBar_->showBar();
            snapCoveToolBar_->raiseBar();
        }
        snapCoveView_->setFocus(Qt::OtherFocusReason);
        return;
    }

    for (const SnapCoveInlineSegment& segment : snapCoveSegments_)
    {
        if (segment.window && segment.window != this)
        {
            segment.window->show();
            segment.window->setGeometry(segment.geometryDip);
            segment.window->raise();
        }
    }
    snapCoveSyncInlineSegments();
    snapCovePositionInlineWindows();
    snapCoveRaiseAboveOverlays();
}

bool SnapCoveEditorWindow::snapCoveApplyShotRecord(const QImage& image,
                                                   const QString& annotationJson, qint64 recordId)
{
    if (!snapCoveScene_ || image.isNull())
    {
        return false;
    }
    snapCoveResetTranslateState();
    snapCoveLeaveDesktopRecordView();
    snapCoveScene_->setBackgroundImage(image);
    snapCoveScene_->setBackgroundItemVisible(true);
    if (!snapCoveApplyAnnotationJson(annotationJson, false))
    {
        snapCoveApplyAnnotationJson(QString(), false);
    }
    snapCoveRestoredDirty_ = false;
    snapCoveRequest_.historyRecordId = recordId > 0 ? recordId : 0;
    snapCoveRequest_.sourceId = QStringLiteral("history");
    snapCoveImagePath_.clear();
    snapCoveUpdateShotRecordView(true);
    snapCoveUpdateTitle();
    return true;
}

QImage SnapCoveEditorWindow::snapCoveHistoryBaseImage() const
{
    if (!snapCoveScene_)
    {
        return {};
    }
    if (!snapCoveDesktopRecordRect_.isEmpty() && !snapCoveDesktopRecordImage_.isNull())
    {
        const QRect selection = snapCoveDesktopRecordRect_.toAlignedRect().intersected(
            snapCoveDesktopRecordImage_.rect());
        if (!selection.isEmpty())
        {
            if (selection == snapCoveDesktopRecordImage_.rect())
            {
                return snapCoveDesktopRecordImage_;
            }
            return snapCoveDesktopRecordImage_.copy(selection);
        }
    }
    if (snapCoveShotSnapshotActive_ && snapCoveShotCursor_.index() < 0)
    {
        return snapCoveScene_->backgroundImage();
    }
    if (snapCoveLiveSelection_ && !snapCoveDesktopImage_.isNull())
    {
        const QRect selection =
            snapCoveExportSceneRect().toAlignedRect().intersected(snapCoveDesktopImage_.rect());
        if (!selection.isEmpty())
        {
            if (selection == snapCoveDesktopImage_.rect())
            {
                return snapCoveDesktopImage_;
            }
            return snapCoveDesktopImage_.copy(selection);
        }
    }
    if (snapCoveRequest_.historySnapshot.isValid())
    {
        const QImage& desktop = snapCoveRequest_.historySnapshot.desktopImage;
        const QRect selection =
            snapCoveRequest_.historySnapshot.selectionRect.normalized().intersected(desktop.rect());
        if (!selection.isEmpty())
        {
            if (selection == desktop.rect())
            {
                return desktop;
            }
            return desktop.copy(selection);
        }
    }
    return snapCoveScene_->backgroundImage();
}

SnapCoveHistorySnapshot SnapCoveEditorWindow::snapCoveCurrentSnapshot() const
{
    SnapCoveHistorySnapshot snapshot;
    if (!snapCoveDesktopRecordRect_.isEmpty() && !snapCoveDesktopRecordImage_.isNull())
    {
        snapshot.desktopImage = snapCoveDesktopRecordImage_;
        snapshot.selectionRect = snapCoveDesktopRecordRect_.toAlignedRect();
        return snapshot;
    }
    if (snapCoveLiveSelection_ && !snapCoveDesktopImage_.isNull())
    {
        snapshot.desktopImage = snapCoveDesktopImage_;
        snapshot.selectionRect =
            snapCoveSelectionPhysical_.translated(-snapCoveDesktopGeometryPhysical_.topLeft())
                .normalized()
                .intersected(QRect(QPoint(0, 0), snapCoveDesktopImage_.size()));
    }
    if (!snapshot.isValid() && snapCoveRequest_.historySnapshot.isValid())
    {
        snapshot = snapCoveRequest_.historySnapshot;
    }
    return snapshot;
}

void SnapCoveEditorWindow::snapCoveResizeForDesktopRecord()
{
    if (snapCoveDesktopRecordImage_.isNull())
    {
        return;
    }
    QScreen* screen = nullptr;
    if (snapCoveInlineHosted() && snapCoveInlineHost_->snapCoveTargetScreen())
    {
        screen = snapCoveInlineHost_->snapCoveTargetScreen();
    }
    else
    {
        screen = QGuiApplication::screenAt(QCursor::pos());
        if (!screen)
        {
            screen = QGuiApplication::primaryScreen();
        }
    }
    if (!screen)
    {
        return;
    }
    const QRect available = screen->geometry();

    const QSize target = available.size();
    if (target.isEmpty())
    {
        return;
    }
    resize(target);
    move(snapCoveInlineHostRect(QRect(available.topLeft(), target)).topLeft());
}

bool SnapCoveEditorWindow::snapCoveEnterDesktopRecordView(const QImage& desktopImage,
                                                          const QRect& selectionRect,
                                                          const QString& annotationJson,
                                                          qint64 recordId)
{
    if (!snapCoveScene_ || desktopImage.isNull())
    {
        return false;
    }
    const QRect selection =
        selectionRect.normalized().intersected(QRect(QPoint(0, 0), desktopImage.size()));
    if (selection.isEmpty())
    {
        return false;
    }
    snapCoveResetTranslateState();
    if (snapCoveInlineMode_ && snapCoveShotSavedGeometry_.isEmpty())
    {
        snapCoveShotSavedGeometry_ = snapCoveInlineHosted()
                                        ? geometry().translated(snapCoveInlineHostOrigin())
                                        : geometry();
    }
    snapCoveDesktopRecordImage_ = desktopImage;
    snapCoveDesktopRecordRect_ = QRectF(selection);
    snapCoveScene_->setBackgroundImage(
        snapCoveComposeDesktopHistoryPreview(desktopImage, selection));
    snapCoveScene_->setBackgroundItemVisible(true);
    if (!snapCoveApplyAnnotationJson(annotationJson, false, QPointF(selection.topLeft()),
                                     desktopImage.size()))
    {
        snapCoveApplyAnnotationJson(QString(), false, QPointF(), desktopImage.size());
    }
    snapCoveRestoredDirty_ = false;
    snapCoveRequest_.historyRecordId = recordId > 0 ? recordId : 0;
    snapCoveRequest_.sourceId = QStringLiteral("history");
    snapCoveImagePath_.clear();
    if (snapCoveInlineMode_)
    {
        snapCoveResizeForDesktopRecord();
    }
    snapCoveUpdateShotRecordView(true);
    snapCoveUpdateTitle();
    return true;
}

void SnapCoveEditorWindow::snapCoveLeaveDesktopRecordView()
{
    snapCoveDesktopRecordRect_ = QRectF();
    snapCoveDesktopRecordImage_ = QImage();
    if (!snapCoveShotSavedGeometry_.isEmpty())
    {
        setGeometry(snapCoveInlineHosted() ? snapCoveInlineHostRect(snapCoveShotSavedGeometry_)
                                           : snapCoveShotSavedGeometry_);
        snapCoveShotSavedGeometry_ = QRect();
    }
}

void SnapCoveEditorWindow::snapCoveRestoreCurrentShot()
{
    if (!snapCoveShotSnapshotActive_ || !snapCoveScene_)
    {
        return;
    }
    snapCoveResetTranslateState();
    if (!snapCoveShotCurrentImage_.isNull())
    {
        snapCoveScene_->setBackgroundImage(snapCoveShotCurrentImage_);
        snapCoveScene_->setBackgroundItemVisible(!snapCoveLiveSelection_);
    }
    snapCoveApplyAnnotationJson(snapCoveShotCurrentAnnotationJson_, false);
    snapCoveRestoredDirty_ = snapCoveShotCurrentDirty_;
    snapCoveRequest_.historyRecordId = snapCoveShotCurrentHistoryId_;
    snapCoveRequest_.sourceId = snapCoveShotCurrentSourceId_;
    snapCoveImagePath_ = snapCoveShotCurrentImagePath_;
    if (snapCoveShotCurrentDesktopRect_.isEmpty())
    {
        snapCoveLeaveDesktopRecordView();
    }
    else
    {
        snapCoveDesktopRecordImage_ = snapCoveShotCurrentDesktopImage_;
        snapCoveDesktopRecordRect_ = snapCoveShotCurrentDesktopRect_;
    }
    snapCoveShotSnapshotActive_ = false;
    snapCoveShotCursor_.reset();
    snapCoveUpdateShotRecordView(false);
    snapCoveUpdateTitle();
}

bool SnapCoveEditorWindow::navigateShotHistory(int delta, QString* error)
{
    if (error)
    {
        error->clear();
    }
    if (delta == 0)
    {
        return false;
    }
    if (!snapCoveHistory_ || !snapCoveRequest_.allowShotHistoryBrowse ||
        snapCoveRequest_.shotHistoryCount <= 0)
    {
        if (error)
        {
            *error = QStringLiteral("截图记录历史导航未启用");
        }
        return false;
    }
    if (!snapCoveShotSnapshotActive_)
    {
        snapCoveBeginShotSnapshot();
        QString loadError;
        if (!snapCoveLoadShotRecords(&loadError))
        {
            snapCoveShotSnapshotActive_ = false;
            if (error)
            {
                *error = loadError;
            }
            return false;
        }
    }
    else if (snapCoveShotRecords_.isEmpty())
    {
        return false;
    }

    const int previousIndex = snapCoveShotCursor_.index();
    int historyIndex = previousIndex;
    if (!snapCoveShotCursor_.step(delta, &historyIndex))
    {
        if (error)
        {
            *error = delta < 0 ? QStringLiteral("已经是最旧的截图记录")
                               : QStringLiteral("已经回到当前截图");
        }
        return false;
    }
    if (historyIndex == 0)
    {
        snapCoveShotCursor_.reset();
        snapCoveRestoreCurrentShot();
        return true;
    }

    const int count = int(snapCoveShotRecords_.size());
    const int direction = delta < 0 ? -1 : 1;
    QString lastError;
    int candidate = historyIndex;
    while (candidate <= 0 && -candidate <= count)
    {
        if (candidate == 0)
        {
            snapCoveShotCursor_.reset();
            snapCoveRestoreCurrentShot();
            return true;
        }
        const int dataIndex = -candidate - 1;
        if (dataIndex < 0 || dataIndex >= count)
        {
            break;
        }
        const SnapCoveHistoryRecord record = snapCoveShotRecords_.at(dataIndex);
        const QString annotationJson =
            snapCoveHistory_ ? snapCoveHistory_->annotationJson(record.id) : QString();
        bool applied = false;
        if (!record.desktopPath.isEmpty() && !record.selectionRect.isEmpty())
        {
            const QImage desktopImage(record.desktopPath);
            if (!desktopImage.isNull())
            {
                applied = snapCoveEnterDesktopRecordView(desktopImage, record.selectionRect,
                                                         annotationJson, record.id);
            }
            else
            {
                lastError = QStringLiteral("无法读取整屏底图: %1").arg(record.desktopPath);
                SNAPCOVE_LOG_WARN(logcategory::Ui, lastError);
            }
        }
        if (!applied)
        {
            const QImage image(record.imagePath);
            if (!image.isNull())
            {
                applied = snapCoveApplyShotRecord(image, annotationJson, record.id);
            }
            else if (lastError.isEmpty())
            {
                lastError = QStringLiteral("无法读取历史截图: %1").arg(record.imagePath);
                SNAPCOVE_LOG_WARN(logcategory::Ui, lastError);
            }
        }
        if (applied)
        {
            snapCoveShotCursor_.setIndex(candidate);
            return true;
        }
        candidate += direction;
    }

    snapCoveShotCursor_.setIndex(previousIndex);
    if (error)
    {
        *error = lastError.isEmpty() ? QStringLiteral("没有可用的截图记录") : lastError;
    }
    return false;
}

void SnapCoveEditorWindow::snapCoveInstallShotHistoryShortcuts(SnapCoveAnnotationView* view)
{
    if (!view || !snapCoveHistory_ || !snapCoveRequest_.allowShotHistoryBrowse ||
        !snapCoveHistory_->isEnabled() || snapCoveRequest_.shotHistoryCount <= 0)
    {
        return;
    }
    view->setShotHistoryKeys(snapCoveRequest_.shotHistoryPrevKey,
                             snapCoveRequest_.shotHistoryNextKey);
    connect(view, &SnapCoveAnnotationView::shotHistoryNavigateRequested, this,
            [this](int delta) { snapCoveNavigateShotHistoryFromUi(delta); });

    QVector<QWidget*> hosts;
    if (QWidget* viewHost = view->window())
    {
        hosts.append(viewHost);
    }
    if (snapCoveInlineMode_ && snapCoveToolBar_ && !hosts.contains(snapCoveToolBar_))
    {
        hosts.append(snapCoveToolBar_);
    }
    if (hosts.isEmpty())
    {
        hosts.append(this);
    }
    const auto ensureShortcut = [this](QWidget* host, const QString& objectName,
                                       const QKeySequence& sequence, int delta) -> QShortcut*
    {
        QShortcut* shortcut = nullptr;
        for (QShortcut* existing : host->findChildren<QShortcut*>(objectName))
        {
            if (existing->parent() == host)
            {
                shortcut = existing;
                break;
            }
        }
        if (!shortcut)
        {
            shortcut = new QShortcut(host);
            shortcut->setObjectName(objectName);
            shortcut->setContext(Qt::WindowShortcut);
            shortcut->setAutoRepeat(false);
            connect(shortcut, &QShortcut::activated, this,
                    [this, delta] { snapCoveNavigateShotHistoryFromUi(delta); });
            snapCoveShotShortcuts_.append(QPointer<QShortcut>(shortcut));
        }
        shortcut->setKey(sequence);
        shortcut->setEnabled(!sequence.isEmpty());
        return shortcut;
    };
    for (QWidget* host : hosts)
    {
        ensureShortcut(host, QStringLiteral("snapCoveShotPrevShortcut"),
                       snapCoveRequest_.shotHistoryPrevKey, -1);
        ensureShortcut(host, QStringLiteral("snapCoveShotNextShortcut"),
                       snapCoveRequest_.shotHistoryNextKey, 1);
    }

    if (!snapCoveShotShortcutFocusHooked_)
    {
        snapCoveShotShortcutFocusHooked_ = true;
        connect(qApp, &QApplication::focusChanged, this,
                [this](QWidget*, QWidget*) { snapCoveUpdateShotHistoryShortcutState(); });
    }
    connect(view, &SnapCoveAnnotationView::editingStateChanged, this,
            [this](bool) { snapCoveUpdateShotHistoryShortcutState(); });
    snapCoveUpdateShotHistoryShortcutState();
}

void SnapCoveEditorWindow::snapCoveNavigateShotHistoryFromUi(int delta)
{
    if (delta == 0 || snapCovePinEditMode_)
    {
        return;
    }
    for (const SnapCoveInlineSegment& segment : snapCoveSegments_)
    {
        if (segment.view && segment.view->isEditingText())
        {
            return;
        }
    }
    if (snapCoveView_ && snapCoveView_->isEditingText())
    {
        return;
    }

    QString error;
    if (snapCoveRequest_.shotHistorySwitchToOverlay && snapCoveHistory_
        && snapCoveRequest_.allowShotHistoryBrowse && snapCoveRequest_.shotHistoryCount > 0
        && !snapCoveHasUnsavedChanges())
    {
        const int wanted = std::clamp(snapCoveRequest_.shotHistoryCount, 1, 1000);
        const QVector<SnapCoveHistoryRecord> records =
            snapCoveHistory_->records(QString(), 1001, 0, nullptr);
        const QVector<SnapCoveHistoryRecord> browseRecords =
            snapCoveShotHistoryBrowseRecords(records, wanted);
        QVector<qint64> recordIds;
        recordIds.reserve(browseRecords.size());
        for (const SnapCoveHistoryRecord& record : browseRecords)
        {
            recordIds.append(record.id);
        }
        const qint64 currentRecordId = snapCoveRequest_.historyRecordId;
        if (currentRecordId > 0 && !recordIds.contains(currentRecordId))
        {
            error = QStringLiteral("当前记录不在可浏览的历史截图范围内");
            SNAPCOVE_LOG_WARN(logcategory::Ui, error);
            if (snapCoveOutput_)
            {
                snapCoveOutput_->showToast(error, 1600);
            }
            return;
        }
        if (recordIds.isEmpty())
        {
            error = QStringLiteral("没有可用的历史截图记录");
            SNAPCOVE_LOG_WARN(logcategory::Ui, error);
            if (snapCoveOutput_)
            {
                snapCoveOutput_->showToast(error, 1600);
            }
            return;
        }
        if (currentRecordId > 0 && delta > 0 && recordIds.constFirst() == currentRecordId)
        {
            if (snapCoveRequest_.shotHistorySwitchToOverlay(0))
            {
                return;
            }
        }
        const qint64 targetRecordId =
            snapCoveShotHistoryTargetRecordId(recordIds, currentRecordId, delta);
        if (targetRecordId > 0)
        {
            if (snapCoveRequest_.shotHistorySwitchToOverlay(targetRecordId))
            {
                return;
            }
        }
        else
        {
            if (currentRecordId <= 0)
            {
                error = QStringLiteral("已经在当前截图");
            }
            else if (delta < 0)
            {
                error = QStringLiteral("已经是最旧的截图记录");
            }
            else
            {
                error = QStringLiteral("已经是最新的截图记录");
            }
            SNAPCOVE_LOG_WARN(logcategory::Ui, error);
            if (snapCoveOutput_)
            {
                snapCoveOutput_->showToast(error, 1600);
            }
            return;
        }
    }
    if (navigateShotHistory(delta, &error))
    {
        return;
    }
    if (error.isEmpty())
    {
        error = QStringLiteral("没有可用的截图记录");
    }
    SNAPCOVE_LOG_WARN(logcategory::Ui, error);
    if (snapCoveOutput_)
    {
        snapCoveOutput_->showToast(error, 1600);
    }
}

void SnapCoveEditorWindow::snapCoveUpdateShotHistoryShortcutState()
{
    if (snapCoveShotShortcuts_.isEmpty())
    {
        return;
    }
    QWidget* focus = QApplication::focusWidget();
    QWidget* focusWindow = focus ? focus->window() : nullptr;
    const auto isTextInput = [focus]
    {
        return focus && (qobject_cast<QLineEdit*>(focus) || qobject_cast<QTextEdit*>(focus) ||
                         qobject_cast<QPlainTextEdit*>(focus) ||
                         qobject_cast<QAbstractSpinBox*>(focus) || qobject_cast<QComboBox*>(focus));
    }();

    for (int index = snapCoveShotShortcuts_.size() - 1; index >= 0; --index)
    {
        QShortcut* shortcut = snapCoveShotShortcuts_.at(index).data();
        if (!shortcut)
        {
            snapCoveShotShortcuts_.removeAt(index);
            continue;
        }
        QWidget* host = qobject_cast<QWidget*>(shortcut->parent());
        bool blocked = shortcut->key().isEmpty();
        if (!blocked && focusWindow && host && focusWindow == host)
        {
            blocked = isTextInput;
        }
        if (!blocked)
        {
            for (const SnapCoveInlineSegment& segment : snapCoveSegments_)
            {
                if (segment.view && segment.view->isEditingText() && segment.view->window() == host)
                {
                    blocked = true;
                    break;
                }
            }
        }
        if (!blocked && snapCoveView_ && snapCoveView_->isEditingText() &&
            snapCoveView_->window() == host)
        {
            blocked = true;
        }
        shortcut->setEnabled(!blocked);
    }
}

void SnapCoveEditorWindow::snapCoveRecordHistory(const QImage& image)
{
    if (!snapCoveHistory_ || image.isNull() || !snapCoveHistory_->isEnabled())
    {
        return;
    }
    if (snapCoveConfig_ &&
        !snapCoveConfig_->value(QString::fromLatin1(outputconfig::AddToHistory)).toBool())
    {
        return;
    }
    const QString annotationJson = snapCoveCurrentAnnotationJson();
    const QImage historyBase = snapCoveHistoryBaseImage();
    const QImage& historyImage = historyBase.isNull() ? image : historyBase;
    QString error;
    if (snapCoveRequest_.historyRecordId > 0)
    {
        if (!snapCoveHistory_->updateRecord(snapCoveRequest_.historyRecordId, historyImage,
                                            annotationJson, &error) &&
            !error.isEmpty())
        {
            SNAPCOVE_LOG_WARN(logcategory::Storage, QStringLiteral("更新历史失败: %1").arg(error));
        }
        return;
    }

    const qint64 id = snapCoveHistory_->addRecord(
        historyImage,
        snapCoveRequest_.sourceId.isEmpty() ? QStringLiteral("history") : snapCoveRequest_.sourceId,
        annotationJson, snapCoveCurrentSnapshot(), &error);
    if (id == 0 && !error.isEmpty())
    {
        SNAPCOVE_LOG_WARN(logcategory::Storage, QStringLiteral("写入历史失败: %1").arg(error));
        return;
    }
    snapCoveRequest_.historyRecordId = id;
}

void SnapCoveEditorWindow::snapCoveClear()
{
    if (!snapCoveScene_ || snapCoveScene_->annotationItems().isEmpty())
    {
        return;
    }
    const auto answer = QMessageBox::question(
        snapCoveToolBar_ ? static_cast<QWidget*>(snapCoveToolBar_) : this,
        snapCoveText(QStringLiteral("editor.clearConfirmTitle"), QStringLiteral("清空标注")),
        snapCoveText(QStringLiteral("editor.clearConfirmText"),
                     QStringLiteral("确定清空全部标注吗？此操作可以撤销。")),
        QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
    if (answer == QMessageBox::Yes)
    {
        snapCoveView_->clearAnnotations();
    }
}

QString SnapCoveEditorWindow::snapCoveSourceLabel() const
{
    if (snapCoveRequest_.sourceId == QStringLiteral("region"))
    {
        return snapCoveText(QStringLiteral("editor.source.region"), QStringLiteral("区域截图"));
    }
    if (snapCoveRequest_.sourceId == QStringLiteral("fullscreen"))
    {
        return snapCoveText(QStringLiteral("editor.source.fullscreen"), QStringLiteral("全部屏幕"));
    }
    if (snapCoveRequest_.sourceId == QStringLiteral("current-screen"))
    {
        return snapCoveText(QStringLiteral("editor.source.currentScreen"),
                            QStringLiteral("当前屏幕"));
    }
    if (snapCoveRequest_.sourceId == QStringLiteral("file"))
    {
        return snapCoveText(QStringLiteral("editor.source.file"), QStringLiteral("文件"));
    }
    return snapCoveText(QStringLiteral("editor.source.unknown"), QStringLiteral("截图"));
}

void SnapCoveEditorWindow::snapCoveUpdateTitle()
{
    const QString title =
        snapCoveText(QStringLiteral("editor.title"), QStringLiteral("SnapCove 标注"));
    const QString dirty =
        snapCoveHasUnsavedChanges()
            ? snapCoveText(QStringLiteral("editor.unsavedMark"), QStringLiteral("* "))
            : QString();
    QString historyBadge;
    if (snapCoveShotSnapshotActive_ && snapCoveShotCursor_.index() < 0)
    {
        historyBadge = QStringLiteral(" - ") + snapCoveText(QStringLiteral("editor.historyBadge"),
                                                            QStringLiteral("历史 %1"))
                                                   .arg(-snapCoveShotCursor_.index());
    }
    setWindowTitle(
        QStringLiteral("%1%2 - %3%4").arg(dirty, title, snapCoveSourceLabel(), historyBadge));
}

void SnapCoveEditorWindow::snapCoveUpdateZoomLabel(qreal zoom)
{
    if (snapCoveZoomLabel_)
    {
        snapCoveZoomLabel_->setText(QStringLiteral("%1%").arg(int(std::lround(zoom * 100.0))));
    }
}

QString SnapCoveEditorWindow::snapCoveText(const QString& key, const QString& fallback) const
{
    return snapCoveTranslate(snapCoveTranslation_, key, fallback);
}

void SnapCoveEditorWindow::closeWithoutPrompt()
{
    snapCoveForceClose_ = true;
    close();
}

QString SnapCoveEditorWindow::imagePath() const
{
    return snapCoveImagePath_;
}

QString SnapCoveEditorWindow::sourceId() const
{
    return snapCoveRequest_.sourceId;
}

bool SnapCoveEditorWindow::isClosing() const
{
    return snapCoveClosing_;
}

void SnapCoveEditorWindow::paintEvent(QPaintEvent* event)
{
    if (!snapCovePinEditMode_)
    {
        QWidget::paintEvent(event);
        return;
    }
    QPainter painter(this);
    painter.setCompositionMode(QPainter::CompositionMode_Source);
    painter.fillRect(rect(), QColor(0, 0, 0, 1));
}

void SnapCoveEditorWindow::resizeEvent(QResizeEvent* event)
{
    QWidget::resizeEvent(event);
    if (snapCoveInlineFrame_)
    {
        snapCoveInlineFrame_->setGeometry(rect());
        snapCoveInlineFrame_->raise();
    }
    if (snapCoveShortcutHintOverlay_)
    {
        snapCovePositionShortcutHintOverlay();
        snapCoveShortcutHintOverlay_->raise();
    }
    if (snapCovePinEditMode_)
    {
        snapCoveApplyPinCanvasTransform();
    }
}

void SnapCoveEditorWindow::closeEvent(QCloseEvent* event)
{
    snapCoveClosing_ = true;
    SnapCoveCrashHandler::recordTrace("app: editor closeEvent");
    const auto hideInlineChrome = [this]
    {
        if (snapCoveToolBar_ && snapCoveToolBar_->isInlineMode())
        {
            snapCoveToolBar_->setStylePanelVisible(false);
            snapCoveToolBar_->hide();
        }
        if (snapCoveInlineHost_)
        {
            snapCoveInlineHost_->hide();
        }
    };

    const auto trimOnClose = [] { snapCoveTrimProcessMemory(); };
    if (snapCoveForceClose_)
    {
        hideInlineChrome();
        snapCoveDestroyInlineSegments();
        event->accept();
        Q_EMIT closed();
        trimOnClose();
        return;
    }
    if (snapCovePinEditMode_)
    {
        snapCoveCommitPinEdit();
        hideInlineChrome();
        snapCoveDestroyInlineSegments();
        event->accept();
        Q_EMIT closed();
        trimOnClose();
        return;
    }
    if (snapCoveView_)
    {
        snapCoveView_->commitTextEditing();
    }
    for (const SnapCoveInlineSegment& segment : snapCoveSegments_)
    {
        if (segment.view && segment.view != snapCoveView_)
        {
            segment.view->commitTextEditing();
        }
    }
    if (snapCoveHasUnsavedChanges())
    {
        snapCoveOverlaysSuspendedForDialog_ = true;
        if (snapCoveRequest_.suspendInteractiveOverlays)
        {
            snapCoveRequest_.suspendInteractiveOverlays();
        }
        QMessageBox box(QMessageBox::Question,
                        snapCoveText(QStringLiteral("editor.closeConfirmTitle"),
                                     QStringLiteral("关闭标注编辑器")),
                        snapCoveText(QStringLiteral("editor.closeConfirmText"),
                                     QStringLiteral("标注尚未复制或保存，是否保存本次标注？")),
                        QMessageBox::NoButton, nullptr);
        QPushButton* saveButton = box.addButton(
            snapCoveText(QStringLiteral("editor.closeConfirmSave"), QStringLiteral("保存")),
            QMessageBox::AcceptRole);
        QPushButton* discardButton = box.addButton(
            snapCoveText(QStringLiteral("editor.closeConfirmDiscard"), QStringLiteral("不保存")),
            QMessageBox::DestructiveRole);
        QPushButton* cancelButton = box.addButton(
            snapCoveText(QStringLiteral("editor.closeConfirmCancel"), QStringLiteral("取消")),
            QMessageBox::RejectRole);
        Q_UNUSED(discardButton);
        Q_UNUSED(cancelButton);
        box.setWindowFlag(Qt::WindowStaysOnTopHint, true);
        box.setWindowFlag(Qt::NoDropShadowWindowHint, true);
        SnapCoveDialogDragFilter dragFilter(&box);
        box.installEventFilter(&dragFilter);
        for (QWidget* child : box.findChildren<QWidget*>())
        {
            child->installEventFilter(&dragFilter);
        }
        const QScreen* cursorScreen = QGuiApplication::screenAt(QCursor::pos());
        if (!cursorScreen)
        {
            cursorScreen = QGuiApplication::primaryScreen();
        }
        QTimer::singleShot(0, &box,
                           [&box, cursorScreen]
                           {
                               if (cursorScreen)
                               {
                                   const QRect available = cursorScreen->availableGeometry();
                                   box.move(available.center() -
                                            QPoint(box.width() / 2, box.height() / 2));
                               }
                               box.raise();
                               box.activateWindow();
                               QString detail;
                               snapCoveBringToForeground(&box, &detail);
                           });
        box.exec();
        snapCoveOverlaysSuspendedForDialog_ = false;
        if (snapCoveRequest_.resumeInteractiveOverlays)
        {
            snapCoveRequest_.resumeInteractiveOverlays();
        }
        snapCoveRestoreInlineChromeAfterDialog();
        const QAbstractButton* clicked = box.clickedButton();
        if (clicked == saveButton)
        {
            snapCoveClosing_ = false;
            event->ignore();
            if (snapCoveShotSnapshotActive_ && snapCoveShotCursor_.index() < 0 &&
                snapCoveShotCurrentDirty_ && (!snapCoveUndoStack_ || snapCoveUndoStack_->isClean()))
            {
                snapCoveRestoreCurrentShot();
            }
            snapCoveSave();
            return;
        }
        if (clicked != discardButton)
        {
            snapCoveClosing_ = false;
            event->ignore();
            return;
        }
    }
    hideInlineChrome();
    snapCoveDestroyInlineSegments();
    event->accept();
    Q_EMIT closed();
    trimOnClose();
}

}
