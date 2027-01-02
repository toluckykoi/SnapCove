// @Author      ：幸运锦鲤
// @Time        : 2026-12-20
// @version     : C++
// @Update time : 2026-12-23
// @Description : 翻译结果窗口实现

#include <snapcove/SnapCoveTranslateWindow.h>

#include <snapcove/SnapCoveAnnotationIcons.h>
#include <snapcove/SnapCoveConfigServiceInterface.h>
#include <snapcove/SnapCoveFloatingBar.h>
#include <snapcove/SnapCoveOcrService.h>
#include <snapcove/SnapCoveTranslateHost.h>
#include <snapcove/SnapCoveTranslateService.h>
#include <snapcove/SnapCoveTranslationInterface.h>
#include <snapcove/SnapCoveUiTheme.h>

#include <QApplication>
#include <QClipboard>
#include <QCloseEvent>
#include <QComboBox>
#include <QFileDialog>
#include <QFileInfo>
#include <QFrame>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QMessageBox>
#include <QMouseEvent>
#include <QPainter>
#include <QPlainTextEdit>
#include <QProgressBar>
#include <QPushButton>
#include <QPixmap>
#include <QResizeEvent>
#include <QScrollArea>
#include <QScrollBar>
#include <QShowEvent>
#include <QShortcut>
#include <QSignalBlocker>
#include <QSplitter>
#include <QStyle>
#include <QTextCursor>
#include <QTimer>
#include <QToolButton>
#include <QUuid>
#include <QVBoxLayout>
#include <QWindow>

#include <algorithm>

namespace snapcove
{

namespace
{

QString snapCoveWindowStyle(const SnapCoveUiTheme& theme, bool translucent)
{
    return QStringLiteral(
               "SnapCoveTranslateWindow { background: %1; color: %2; }"
               "QWidget#translateRoot { background: %1; color: %2; }"
               "QFrame#translateTopBar { background: %3; border: 1px solid %4;"
               " border-radius: 12px; }"
               "QFrame[snapCoveTranslateCard=\"true\"] { background: %3;"
               " border: 1px solid %4; border-radius: 12px; }"
               "QFrame#translateImageCard { background: %3; border: 1px solid %4;"
               " border-radius: 12px; }"
               "QLabel { color: %2; background: transparent; }"
               "QLabel#translateWindowTitle { font-size: 15px; font-weight: 700; }"
               "QLabel#translatePaneTitle { font-size: 13px; font-weight: 700; }"
               "QLabel#translateMuted { color: %5; font-size: 11px; }"
               "QLabel#translateStatus { color: %5; font-size: 11px; }"
               "QLabel#translateStatusError { color: #ef5b67; font-size: 11px; }"
               "QLabel#translateProviderHint { color: #d88a22; font-size: 11px; }"
               "QPlainTextEdit#translateSourceEdit, QPlainTextEdit#translateResultEdit {"
               " background: transparent; border: none; padding: 7px 3px; color: %2;"
               " font-size: 15px; font-weight: 500; selection-background-color: %6;"
               " selection-color: #ffffff; }"
               "QPlainTextEdit#translateSourceEdit QWidget, QPlainTextEdit#translateResultEdit QWidget {"
               " background: transparent; color: %2; }"
               "QComboBox { background: %7; border: 1px solid %4; border-radius: 8px;"
               " padding: 5px 10px; color: %2; min-height: 22px; }"
               "QComboBox:focus, QComboBox:hover { border-color: %6; }"
               "QComboBox::drop-down { border: none; width: 20px; }"
               "QPushButton, QToolButton { background: %7; border: 1px solid %4;"
               " border-radius: 8px; padding: 6px 12px; color: %2; }"
               "QPushButton:hover, QToolButton:hover { background: %8; }"
               "QPushButton:pressed, QToolButton:pressed { border-color: %6; }"
               "QPushButton:disabled, QToolButton:disabled { color: %5; }"
               "QPushButton#translatePrimaryButton { background: %6; border-color: %6;"
               " color: white; font-weight: 600; padding: 7px 18px; }"
               "QPushButton#translatePrimaryButton:hover { background: %9; }"
               "QToolButton#translateImageToggle { padding: 5px 11px; }"
               "QToolButton#translateImageToggle:checked { background: %8;"
               " border-color: %6; color: %6; font-weight: 600; }"
               "QProgressBar#translateProgress { border: none; background: transparent;"
               " max-height: 3px; min-height: 3px; }"
               "QProgressBar#translateProgress::chunk { background: %6; border-radius: 1px; }"
               "QScrollArea { background: transparent; border: none; }"
               "QScrollArea > QWidget > QWidget { background: transparent; }"
               "QLabel#translateImagePreview { color: %5; font-size: 12px;"
               " background: transparent; }"
               "QSplitter::handle { background: transparent; width: 10px; }")
        .arg(translucent ? QStringLiteral("transparent")
                         : theme.background.name(QColor::HexRgb),
             theme.text.name(QColor::HexRgb), theme.surface.name(QColor::HexRgb),
             theme.border.name(QColor::HexRgb), theme.muted.name(QColor::HexRgb),
             theme.accent.name(QColor::HexRgb), theme.surface.name(QColor::HexRgb),
             theme.hover.name(QColor::HexRgb), theme.accent.darker(112).name(QColor::HexRgb));
}

void snapCovePopulateLanguageCombo(QComboBox* combo, SnapCoveTranslationInterface* translation,
                                   bool includeAuto)
{
    const QSignalBlocker blocker(combo);
    combo->clear();
    for (const SnapCoveTranslateLanguage& language : snapCoveTranslateLanguages(includeAuto))
    {
        combo->addItem(snapCoveTranslate(translation, language.labelKey, language.code),
                       language.code);
    }
}

void snapCoveSelectComboData(QComboBox* combo, const QString& data)
{
    const QSignalBlocker blocker(combo);
    const int index = combo->findData(data);
    combo->setCurrentIndex(index >= 0 ? index : 0);
}

QString snapCoveEffectiveTargetLanguage(const QString& source, const QString& target)
{
    if (source == QStringLiteral("auto"))
    {
        return target;
    }
    if (target == QStringLiteral("auto") || target == source)
    {
        return snapCoveOppositeTranslateLanguage(source);
    }
    return target;
}

} // namespace

SnapCoveTranslateWindow::SnapCoveTranslateWindow(SnapCoveTranslateService* service,
                                                 SnapCoveOcrService* ocrService,
                                                 SnapCoveConfigServiceInterface* config,
                                                 SnapCoveTranslationInterface* translation,
                                                 Mode mode, QWidget* parent)
    : QWidget(parent, qobject_cast<SnapCoveTranslateHost*>(parent) ? Qt::Widget : Qt::Window),
      snapCoveService_(service), snapCoveOcrService_(ocrService), snapCoveConfig_(config),
      snapCoveTranslation_(translation), snapCoveMode_(mode)
{
    setObjectName(QStringLiteral("snapCoveTranslateWindow"));
    setAttribute(Qt::WA_DeleteOnClose, true);
    if (!snapCoveIsHosted())
    {
        setWindowFlags(Qt::Tool | Qt::FramelessWindowHint | Qt::NoDropShadowWindowHint);
    }
    setAttribute(Qt::WA_TranslucentBackground, true);
    setAttribute(Qt::WA_StyledBackground, false);
    if (mode == Mode::Text)
    {
        setMinimumSize(560, 360);
        resize(760, 480);
    }
    else
    {
        setMinimumSize(640, 420);
        resize(800, 560);
    }
    setWindowTitle(snapCoveText(mode == Mode::Image
                                    ? QStringLiteral("translate.window.screenshotTitle")
                                    : QStringLiteral("translate.window.title"),
                                mode == Mode::Image ? QStringLiteral("SnapCove 截图翻译")
                                                    : QStringLiteral("SnapCove 翻译")));
    if (mode == Mode::Image)
    {
        if (!snapCoveIsHosted())
        {
            setWindowFlag(Qt::WindowStaysOnTopHint, true);
        }
        setProperty("snapCoveCaptureChrome", true);
    }

    snapCoveAutoTimer_ = new QTimer(this);
    snapCoveAutoTimer_->setSingleShot(true);
    snapCoveAutoTimer_->setInterval(520);
    connect(snapCoveAutoTimer_, &QTimer::timeout, this,
            [this]
            {
                if (!snapCoveBusy_ && !snapCoveSourceEdit_->toPlainText().trimmed().isEmpty())
                {
                    snapCoveStartTextTranslation();
                }
                else if (snapCoveSourceEdit_->toPlainText().trimmed().isEmpty())
                {
                    snapCoveCancelCurrent();
                    snapCoveResetResultState();
                    snapCoveSetStatus(QString());
                }
                else if (!snapCoveSourceEdit_->toPlainText().trimmed().isEmpty())
                {
                    snapCoveAutoTimer_->start();
                }
            });

    snapCoveBuildUi();
    snapCoveReloadConfig();
    snapCoveApplyTheme();
    if (snapCoveService_)
    {
        connect(snapCoveService_, &SnapCoveTranslateService::snapCoveFinished, this,
                &SnapCoveTranslateWindow::snapCoveOnTranslationFinished);
    }
    if (snapCoveOcrService_)
    {
        connect(snapCoveOcrService_, &SnapCoveOcrService::snapCoveFinished, this,
                &SnapCoveTranslateWindow::snapCoveOnOcrFinished);
        connect(snapCoveOcrService_, &SnapCoveOcrService::snapCoveFailed, this,
                &SnapCoveTranslateWindow::snapCoveOnOcrFailed);
        connect(snapCoveOcrService_, &SnapCoveOcrService::snapCoveCanceled, this,
                &SnapCoveTranslateWindow::snapCoveOnOcrCanceled);
    }
    installEventFilter(this);
    if (snapCoveSourceEdit_)
    {
        snapCoveSourceEdit_->installEventFilter(this);
    }
    if (snapCoveResultEdit_)
    {
        snapCoveResultEdit_->installEventFilter(this);
    }
}

SnapCoveTranslateWindow::~SnapCoveTranslateWindow()
{
    snapCoveCancelCurrent();
}

void SnapCoveTranslateWindow::snapCoveBuildUi()
{
    auto* root = new QWidget(this);
    root->setObjectName(QStringLiteral("translateRoot"));
    auto* outer = new QVBoxLayout(this);
    outer->setContentsMargins(0, 0, 0, 0);
    outer->addWidget(root);

    outer->setContentsMargins(snapCoveFloatingBarPadding, snapCoveFloatingBarPadding,
                              snapCoveFloatingBarPadding,
                              snapCoveFloatingBarPadding +
                                  qRound(snapCoveFloatingBarShadowBottom));
    auto* layout = new QVBoxLayout(root);
    layout->setContentsMargins(12, 10, 12, 10);
    layout->setSpacing(10);

    auto* topBar = new QFrame(root);
    topBar->setObjectName(QStringLiteral("translateTopBar"));
    topBar->setProperty("snapCoveDragArea", true);
    topBar->installEventFilter(this);
    topBar->setCursor(Qt::SizeAllCursor);
    auto* topOuter = new QVBoxLayout(topBar);
    topOuter->setContentsMargins(12, 9, 10, 10);
    topOuter->setSpacing(8);

    auto* headerRow = new QHBoxLayout();
    headerRow->setSpacing(8);
    auto* titleIcon = new QLabel(topBar);
    titleIcon->setPixmap(snapCoveAnnotationIcon(QStringLiteral("translate"),
                                                snapCoveUiThemeFor(palette()).accent, 22)
                             .pixmap(22, 22));
    titleIcon->setFixedSize(24, 24);
    titleIcon->setProperty("snapCoveDragArea", true);
    titleIcon->installEventFilter(this);
    headerRow->addWidget(titleIcon);

    auto* title =
        new QLabel(snapCoveText(snapCoveMode_ == Mode::Image
                                    ? QStringLiteral("translate.window.screenshotTitle")
                                    : QStringLiteral("translate.window.title"),
                                snapCoveMode_ == Mode::Image ? QStringLiteral("SnapCove 截图翻译")
                                                             : QStringLiteral("SnapCove 翻译")),
                   topBar);
    title->setObjectName(QStringLiteral("translateWindowTitle"));
    title->setProperty("snapCoveDragArea", true);
    title->installEventFilter(this);
    headerRow->addWidget(title);
    headerRow->addStretch(1);

    snapCoveSettingsButton_ = new QPushButton(topBar);
    snapCoveSettingsButton_->setObjectName(QStringLiteral("translateSettingsButton"));
    snapCoveSettingsButton_->setIcon(snapCoveAnnotationIcon(
        QStringLiteral("settingsGeneral"), snapCoveUiThemeFor(palette()).icon, 17));
    snapCoveSettingsButton_->setIconSize(QSize(17, 17));
    snapCoveSettingsButton_->setToolTip(
        snapCoveText(QStringLiteral("translate.window.settings"), QStringLiteral("翻译设置")));
    snapCoveSettingsButton_->setFixedSize(32, 32);
    snapCoveSettingsButton_->setCursor(Qt::PointingHandCursor);
    headerRow->addWidget(snapCoveSettingsButton_);

    auto* closeButton = new QToolButton(topBar);
    closeButton->setObjectName(QStringLiteral("translateCloseButton"));
    closeButton->setText(QStringLiteral("×"));
    closeButton->setToolTip(
        snapCoveText(QStringLiteral("translate.window.close"), QStringLiteral("关闭")));
    closeButton->setFixedSize(32, 32);
    closeButton->setCursor(Qt::PointingHandCursor);
    connect(closeButton, &QToolButton::clicked, this, &QWidget::close);
    headerRow->addWidget(closeButton);
    topOuter->addLayout(headerRow);

    auto* controlsRow = new QHBoxLayout();
    controlsRow->setSpacing(8);
    snapCoveSourceCombo_ = new QComboBox(topBar);
    snapCoveSourceCombo_->setObjectName(QStringLiteral("translateSourceLanguage"));
    snapCoveSourceCombo_->setMinimumWidth(104);
    snapCoveSourceCombo_->setMaximumWidth(160);
    snapCovePopulateLanguageCombo(snapCoveSourceCombo_, snapCoveTranslation_, true);
    controlsRow->addWidget(snapCoveSourceCombo_);

    snapCoveSwapButton_ = new QPushButton(QStringLiteral("⇄"), topBar);
    snapCoveSwapButton_->setObjectName(QStringLiteral("translateSwapButton"));
    snapCoveSwapButton_->setToolTip(
        snapCoveText(QStringLiteral("translate.window.swap"), QStringLiteral("交换语言")));
    snapCoveSwapButton_->setFixedSize(36, 32);
    snapCoveSwapButton_->setCursor(Qt::PointingHandCursor);
    controlsRow->addWidget(snapCoveSwapButton_);

    snapCoveTargetCombo_ = new QComboBox(topBar);
    snapCoveTargetCombo_->setObjectName(QStringLiteral("translateTargetLanguage"));
    snapCoveTargetCombo_->setMinimumWidth(104);
    snapCoveTargetCombo_->setMaximumWidth(160);
    snapCovePopulateLanguageCombo(snapCoveTargetCombo_, snapCoveTranslation_, true);
    controlsRow->addWidget(snapCoveTargetCombo_);
    controlsRow->addStretch(1);

    auto* sceneLabel =
        new QLabel(snapCoveText(QStringLiteral("translate.window.scene"), QStringLiteral("场景")),
                   topBar);
    sceneLabel->setObjectName(QStringLiteral("translateMuted"));
    sceneLabel->setCursor(Qt::ArrowCursor);
    controlsRow->addWidget(sceneLabel);

    snapCoveSceneCombo_ = new QComboBox(topBar);
    snapCoveSceneCombo_->setObjectName(QStringLiteral("translateSceneCombo"));
    snapCoveSceneCombo_->setMinimumWidth(96);
    snapCoveSceneCombo_->setMaximumWidth(132);
    snapCoveSceneCombo_->addItem(
        snapCoveText(QStringLiteral("translate.scene.general"), QStringLiteral("通用")),
        QStringLiteral("general"));
    snapCoveSceneCombo_->addItem(
        snapCoveText(QStringLiteral("translate.scene.web"), QStringLiteral("网页")),
        QStringLiteral("web"));
    snapCoveSceneCombo_->addItem(
        snapCoveText(QStringLiteral("translate.scene.document"), QStringLiteral("文档")),
        QStringLiteral("document"));
    snapCoveSceneCombo_->addItem(
        snapCoveText(QStringLiteral("translate.scene.code"), QStringLiteral("代码")),
        QStringLiteral("code"));
    snapCoveSceneCombo_->addItem(
        snapCoveText(QStringLiteral("translate.scene.medical"), QStringLiteral("医学")),
        QStringLiteral("medical"));
    snapCoveSceneCombo_->setCursor(Qt::PointingHandCursor);
    controlsRow->addWidget(snapCoveSceneCombo_);

    auto* providerLabel = new QLabel(
        snapCoveText(QStringLiteral("translate.window.provider"), QStringLiteral("引擎")), topBar);
    providerLabel->setObjectName(QStringLiteral("translateMuted"));
    providerLabel->setCursor(Qt::ArrowCursor);
    controlsRow->addWidget(providerLabel);

    snapCoveProviderCombo_ = new QComboBox(topBar);
    snapCoveProviderCombo_->setObjectName(QStringLiteral("translateProviderCombo"));
    snapCoveProviderCombo_->setMinimumWidth(104);
    snapCoveProviderCombo_->setMaximumWidth(140);
    snapCoveProviderCombo_->addItem(
        snapCoveText(QStringLiteral("translate.provider.youdao"), QStringLiteral("有道翻译")),
        QStringLiteral("youdao"));
    snapCoveProviderCombo_->addItem(
        snapCoveText(QStringLiteral("translate.provider.baidu"), QStringLiteral("百度翻译")),
        QStringLiteral("baidu"));
    snapCoveProviderCombo_->addItem(
        snapCoveText(QStringLiteral("translate.provider.cloud"), QStringLiteral("自建云端")),
        QStringLiteral("selfHosted"));
    controlsRow->addWidget(snapCoveProviderCombo_);
    for (QComboBox* combo : {snapCoveSourceCombo_, snapCoveTargetCombo_, snapCoveProviderCombo_})
    {
        combo->setCursor(Qt::PointingHandCursor);
    }
    topOuter->addLayout(controlsRow);
    layout->addWidget(topBar);

    snapCoveImageCard_ = new QFrame(root);
    snapCoveImageCard_->setObjectName(QStringLiteral("translateImageCard"));
    auto* imageLayout = new QVBoxLayout(snapCoveImageCard_);
    imageLayout->setContentsMargins(12, 10, 12, 10);
    imageLayout->setSpacing(8);
    auto* imageHeader = new QHBoxLayout();
    imageHeader->setSpacing(6);
    auto* imageTitle = new QLabel(
        snapCoveText(QStringLiteral("translate.window.preview"), QStringLiteral("图片预览")),
        snapCoveImageCard_);
    imageTitle->setObjectName(QStringLiteral("translatePaneTitle"));
    imageHeader->addWidget(imageTitle);
    imageHeader->addSpacing(6);

    snapCoveOriginalImageButton_ = new QToolButton(snapCoveImageCard_);
    snapCoveOriginalImageButton_->setObjectName(QStringLiteral("translateImageToggle"));
    snapCoveOriginalImageButton_->setText(
        snapCoveText(QStringLiteral("translate.window.originalImage"), QStringLiteral("原图")));
    snapCoveOriginalImageButton_->setCheckable(true);
    snapCoveOriginalImageButton_->setChecked(true);
    imageHeader->addWidget(snapCoveOriginalImageButton_);

    snapCoveTranslatedImageButton_ = new QToolButton(snapCoveImageCard_);
    snapCoveTranslatedImageButton_->setObjectName(QStringLiteral("translateImageToggle"));
    snapCoveTranslatedImageButton_->setText(
        snapCoveText(QStringLiteral("translate.window.translatedImage"), QStringLiteral("译文图")));
    snapCoveTranslatedImageButton_->setCheckable(true);
    snapCoveTranslatedImageButton_->setEnabled(false);
    imageHeader->addWidget(snapCoveTranslatedImageButton_);
    imageHeader->addStretch(1);

    snapCoveRetakeButton_ = new QPushButton(snapCoveImageCard_);
    snapCoveRetakeButton_->setObjectName(QStringLiteral("translateRetakeButton"));
    snapCoveRetakeButton_->setText(
        snapCoveText(QStringLiteral("translate.window.retake"), QStringLiteral("重新截图")));
    imageHeader->addWidget(snapCoveRetakeButton_);

    snapCoveSaveImageButton_ = new QPushButton(snapCoveImageCard_);
    snapCoveSaveImageButton_->setObjectName(QStringLiteral("translateSaveImageButton"));
    snapCoveSaveImageButton_->setText(
        snapCoveText(QStringLiteral("translate.window.saveImage"), QStringLiteral("保存译文图")));
    snapCoveSaveImageButton_->setEnabled(false);
    imageHeader->addWidget(snapCoveSaveImageButton_);
    imageLayout->addLayout(imageHeader);

    snapCoveImageScroll_ = new QScrollArea(snapCoveImageCard_);
    snapCoveImageScroll_->setObjectName(QStringLiteral("translateImageScroll"));
    snapCoveImageScroll_->setWidgetResizable(false);
    snapCoveImageScroll_->setAlignment(Qt::AlignCenter);
    snapCoveImageScroll_->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    snapCoveImageScroll_->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    snapCoveImageScroll_->setMinimumHeight(96);
    snapCoveImageScroll_->setMaximumHeight(250);
    snapCoveImageLabel_ = new QLabel();
    snapCoveImageLabel_->setObjectName(QStringLiteral("translateImagePreview"));
    snapCoveImageLabel_->setAlignment(Qt::AlignCenter);
    snapCoveImageScroll_->setWidget(snapCoveImageLabel_);
    imageLayout->addWidget(snapCoveImageScroll_);
    layout->addWidget(snapCoveImageCard_);

    auto* splitter = new QSplitter(Qt::Horizontal, root);
    splitter->setObjectName(QStringLiteral("translateSplitter"));
    splitter->setChildrenCollapsible(false);
    splitter->setHandleWidth(10);

    auto* sourceCard = new QFrame(splitter);
    sourceCard->setProperty("snapCoveTranslateCard", true);
    auto* sourceLayout = new QVBoxLayout(sourceCard);
    sourceLayout->setContentsMargins(14, 12, 14, 12);
    sourceLayout->setSpacing(7);
    auto* sourceHeader = new QHBoxLayout();
    auto* sourceTitle =
        new QLabel(snapCoveText(QStringLiteral("translate.window.source"), QStringLiteral("原文")),
                   sourceCard);
    sourceTitle->setObjectName(QStringLiteral("translatePaneTitle"));
    sourceHeader->addWidget(sourceTitle);
    snapCoveSourceMeta_ = new QLabel(sourceCard);
    snapCoveSourceMeta_->setObjectName(QStringLiteral("translateMuted"));
    sourceHeader->addWidget(snapCoveSourceMeta_);
    sourceHeader->addStretch(1);
    snapCoveClearButton_ = new QPushButton(
        snapCoveText(QStringLiteral("translate.window.clear"), QStringLiteral("清空")), sourceCard);
    snapCoveClearButton_->setObjectName(QStringLiteral("translateClearButton"));
    sourceHeader->addWidget(snapCoveClearButton_);
    sourceLayout->addLayout(sourceHeader);

    snapCoveSourceEdit_ = new QPlainTextEdit(sourceCard);
    snapCoveSourceEdit_->setObjectName(QStringLiteral("translateSourceEdit"));
    snapCoveSourceEdit_->setPlaceholderText(
        snapCoveText(QStringLiteral("translate.window.sourcePlaceholder"),
                     QStringLiteral("输入或粘贴文本，译文会实时出现在右侧…")));
    snapCoveSourceEdit_->setTabChangesFocus(true);
    snapCoveSourceEdit_->setLineWrapMode(QPlainTextEdit::WidgetWidth);
    sourceLayout->addWidget(snapCoveSourceEdit_, 1);
    splitter->addWidget(sourceCard);

    auto* resultCard = new QFrame(splitter);
    resultCard->setProperty("snapCoveTranslateCard", true);
    auto* resultLayout = new QVBoxLayout(resultCard);
    resultLayout->setContentsMargins(14, 12, 14, 12);
    resultLayout->setSpacing(7);
    auto* resultHeader = new QHBoxLayout();
    auto* resultTitle =
        new QLabel(snapCoveText(QStringLiteral("translate.window.result"), QStringLiteral("译文")),
                   resultCard);
    resultTitle->setObjectName(QStringLiteral("translatePaneTitle"));
    resultHeader->addWidget(resultTitle);
    resultHeader->addStretch(1);
    resultLayout->addLayout(resultHeader);

    snapCoveResultEdit_ = new QPlainTextEdit(resultCard);
    snapCoveResultEdit_->setObjectName(QStringLiteral("translateResultEdit"));
    snapCoveResultEdit_->setReadOnly(true);
    snapCoveResultEdit_->setPlaceholderText(snapCoveText(
        QStringLiteral("translate.window.resultPlaceholder"), QStringLiteral("译文将在这里显示")));
    snapCoveResultEdit_->setLineWrapMode(QPlainTextEdit::WidgetWidth);
    resultLayout->addWidget(snapCoveResultEdit_, 1);
    splitter->addWidget(resultCard);
    splitter->setStretchFactor(0, 1);
    splitter->setStretchFactor(1, 1);
    layout->addWidget(splitter, 1);

    snapCoveProgress_ = new QProgressBar(root);
    snapCoveProgress_->setObjectName(QStringLiteral("translateProgress"));
    snapCoveProgress_->setRange(0, 0);
    snapCoveProgress_->setTextVisible(false);
    snapCoveProgress_->hide();
    layout->addWidget(snapCoveProgress_);

    auto* footer = new QHBoxLayout();
    footer->setContentsMargins(2, 0, 2, 0);
    footer->setSpacing(8);
    snapCoveStatusLabel_ = new QLabel(root);
    snapCoveStatusLabel_->setObjectName(QStringLiteral("translateStatus"));
    footer->addWidget(snapCoveStatusLabel_);
    snapCoveProviderHint_ = new QLabel(root);
    snapCoveProviderHint_->setObjectName(QStringLiteral("translateProviderHint"));
    snapCoveProviderHint_->setVisible(false);
    footer->addWidget(snapCoveProviderHint_);
    footer->addStretch(1);

    snapCoveRetryButton_ = new QPushButton(root);
    snapCoveRetryButton_->setObjectName(QStringLiteral("translateRetryButton"));
    snapCoveRetryButton_->setText(
        snapCoveText(QStringLiteral("translate.window.retry"), QStringLiteral("重新翻译")));
    footer->addWidget(snapCoveRetryButton_);

    snapCoveCopyButton_ = new QPushButton(root);
    snapCoveCopyButton_->setObjectName(QStringLiteral("translatePrimaryButton"));
    snapCoveCopyButton_->setText(
        snapCoveText(QStringLiteral("translate.window.copy"), QStringLiteral("复制译文")));
    snapCoveCopyButton_->setEnabled(false);
    footer->addWidget(snapCoveCopyButton_);
    layout->addLayout(footer);

    connect(
        snapCoveSourceEdit_, &QPlainTextEdit::textChanged, this,
        [this]
        {
            const int count = snapCoveSourceEdit_->toPlainText().trimmed().size();
            snapCoveSourceMeta_->setText(
                snapCoveText(QStringLiteral("translate.window.charCount"), QStringLiteral("%1 字"))
                    .arg(count));
            if (!snapCoveLoading_)
            {
                snapCoveSourceEdited_ = true;
                snapCoveCancelCurrent();
                snapCoveResetResultState();
                snapCoveSetError(QString());
                snapCoveScheduleAutoTranslate();
            }
        });
    connect(snapCoveSourceEdit_, &QPlainTextEdit::textChanged, this,
            [this] { snapCoveUpdateProviderHint(); });
    connect(snapCoveClearButton_, &QPushButton::clicked, this,
            [this]
            {
                snapCoveCancelCurrent();
                snapCoveLoading_ = true;
                snapCoveSourceEdit_->clear();
                snapCoveLoading_ = false;
                snapCoveSourceEdited_ = false;
                snapCoveResetResultState();
                snapCoveSetStatus(QString());
                snapCoveSourceEdit_->setFocus();
            });
    connect(snapCoveRetryButton_, &QPushButton::clicked, this,
            &SnapCoveTranslateWindow::snapCoveRetranslate);
    connect(snapCoveCopyButton_, &QPushButton::clicked, this,
            &SnapCoveTranslateWindow::snapCoveCopyResult);
    connect(snapCoveSwapButton_, &QPushButton::clicked, this,
            &SnapCoveTranslateWindow::snapCoveSwapLanguages);
    connect(snapCoveSettingsButton_, &QPushButton::clicked, this,
            &SnapCoveTranslateWindow::snapCoveOpenSettings);
    connect(snapCoveOriginalImageButton_, &QToolButton::clicked, this,
            [this]
            {
                snapCoveShowRenderedImage_ = false;
                snapCoveOriginalImageButton_->setChecked(true);
                snapCoveTranslatedImageButton_->setChecked(false);
                snapCoveUpdateImagePreview();
            });
    connect(snapCoveTranslatedImageButton_, &QToolButton::clicked, this,
            [this]
            {
                snapCoveShowRenderedImage_ = true;
                snapCoveTranslatedImageButton_->setChecked(true);
                snapCoveOriginalImageButton_->setChecked(false);
                snapCoveUpdateImagePreview();
            });
    connect(snapCoveSaveImageButton_, &QPushButton::clicked, this,
            &SnapCoveTranslateWindow::snapCoveSaveRenderedImage);
    connect(snapCoveRetakeButton_, &QPushButton::clicked, this,
            [this]
            {
                hide();
                const bool accepted = snapCoveRetakeCallback_ && snapCoveRetakeCallback_();
                if (accepted)
                {
                    close();
                }
                else
                {
                    show();
                    snapCoveSetError(
                        snapCoveText(QStringLiteral("translate.error.retakeUnavailable"),
                                     QStringLiteral("当前无法重新截图")));
                }
            });
    connect(snapCoveProviderCombo_, qOverload<int>(&QComboBox::currentIndexChanged), this,
            [this](int)
            {
                if (snapCoveLoading_)
                {
                    return;
                }
                snapCoveSetConfigValue(QString::fromLatin1(snapCoveProviderConfigKey()),
                                       snapCoveProviderKey());
                snapCoveUpdateProviderHint();
                snapCoveRetranslate();
            });
    connect(snapCoveSceneCombo_, qOverload<int>(&QComboBox::currentIndexChanged), this,
            [this](int)
            {
                if (snapCoveLoading_)
                {
                    return;
                }
                snapCoveSetConfigValue(QString::fromLatin1(translateconfig::Scene),
                                       snapCoveSceneKey());
                snapCoveRetranslate();
            });
    connect(snapCoveSourceCombo_, qOverload<int>(&QComboBox::currentIndexChanged), this,
            [this](int)
            {
                if (snapCoveLoading_)
                {
                    return;
                }
                const QString source = snapCoveSourceLanguage();
                const QString target = snapCoveTargetCombo_
                                           ? snapCoveTargetCombo_->currentData().toString()
                                           : QStringLiteral("auto");
                const QString effectiveTarget = snapCoveEffectiveTargetLanguage(source, target);
                if (effectiveTarget != target)
                {
                    snapCoveLoading_ = true;
                    snapCoveSelectComboData(snapCoveTargetCombo_, effectiveTarget);
                    snapCoveLoading_ = false;
                    snapCoveSetConfigValue(QString::fromLatin1(translateconfig::TargetLanguage),
                                           effectiveTarget);
                }
                snapCoveSetConfigValue(QString::fromLatin1(translateconfig::SourceLanguage),
                                       source);
                snapCoveRetranslate();
            });
    connect(snapCoveTargetCombo_, qOverload<int>(&QComboBox::currentIndexChanged), this,
            [this](int)
            {
                if (snapCoveLoading_)
                {
                    return;
                }
                const QString target = snapCoveTargetCombo_
                                           ? snapCoveTargetCombo_->currentData().toString()
                                           : QStringLiteral("auto");
                const QString source = snapCoveSourceLanguage();
                QString effectiveSource = source;
                if (target != QStringLiteral("auto") && source != QStringLiteral("auto") &&
                    source == target)
                {
                    effectiveSource = snapCoveOppositeTranslateLanguage(target);
                    snapCoveLoading_ = true;
                    snapCoveSelectComboData(snapCoveSourceCombo_, effectiveSource);
                    snapCoveLoading_ = false;
                    snapCoveSetConfigValue(
                        QString::fromLatin1(translateconfig::SourceLanguage), effectiveSource);
                }
                snapCoveSetConfigValue(QString::fromLatin1(translateconfig::TargetLanguage),
                                       target);
                snapCoveRetranslate();
            });

    if (snapCoveMode_ == Mode::Image)
    {
        snapCoveImageCard_->show();
        snapCoveSourceEdit_->setReadOnly(false);
    }
    else
    {
        snapCoveImageCard_->hide();
        snapCoveRetakeButton_->hide();
        snapCoveSaveImageButton_->hide();
    }
    for (QAbstractButton* button : findChildren<QAbstractButton*>())
    {
        button->setCursor(Qt::PointingHandCursor);
    }
    for (QComboBox* combo : findChildren<QComboBox*>())
    {
        combo->setCursor(Qt::PointingHandCursor);
    }
    snapCoveSetStatus(QString());
}

void SnapCoveTranslateWindow::snapCoveApplyTheme()
{
    const SnapCoveUiTheme theme = snapCoveUiThemeFor(palette());
    setStyleSheet(snapCoveWindowStyle(theme, true));
    const auto applyEditPalette = [&theme](QPlainTextEdit* edit)
    {
        if (!edit)
        {
            return;
        }
        QPalette pal = edit->palette();
        pal.setColor(QPalette::Base, Qt::transparent);
        pal.setColor(QPalette::Text, theme.text);
        pal.setColor(QPalette::PlaceholderText, theme.muted);
        pal.setColor(QPalette::Highlight, theme.accent);
        pal.setColor(QPalette::HighlightedText, QColor(0xff, 0xff, 0xff));
        edit->setPalette(pal);
        if (edit->viewport())
        {
            edit->viewport()->setAutoFillBackground(false);
        }
    };
    applyEditPalette(snapCoveSourceEdit_);
    applyEditPalette(snapCoveResultEdit_);
}

void SnapCoveTranslateWindow::snapCoveReloadConfig()
{
    snapCoveLoading_ = true;
    const QString providerFallback = QStringLiteral("youdao");
    snapCoveSelectComboData(
        snapCoveProviderCombo_,
        snapCoveConfigString(QString::fromLatin1(snapCoveProviderConfigKey()), providerFallback));
    snapCoveSelectComboData(
        snapCoveSceneCombo_,
        snapCoveNormalizeTranslateScene(
            snapCoveConfigString(QString::fromLatin1(translateconfig::Scene),
                                 QStringLiteral("general"))));
    const QString source =
        snapCoveConfigString(QString::fromLatin1(translateconfig::SourceLanguage),
                             QStringLiteral("auto"));
    snapCoveSelectComboData(snapCoveSourceCombo_, source);
    const QString target =
        snapCoveConfigString(QString::fromLatin1(translateconfig::TargetLanguage),
                             QStringLiteral("auto"));
    snapCoveSelectComboData(snapCoveTargetCombo_,
                            snapCoveEffectiveTargetLanguage(source, target));
    snapCoveLoading_ = false;
    snapCoveUpdateProviderHint();
}

void SnapCoveTranslateWindow::snapCoveUpdateImagePreview()
{
    if (!snapCoveImageLabel_ || !snapCoveImageScroll_)
    {
        return;
    }
    const QImage* image = snapCoveShowRenderedImage_ && !snapCoveRenderedImage_.isNull()
                              ? &snapCoveRenderedImage_
                              : &snapCoveSourceImage_;
    if (image->isNull())
    {
        snapCovePreviewSourceKey_ = 0;
        snapCovePreviewTargetSize_ = QSize();
        snapCovePreviewPixmap_ = QPixmap();
        snapCoveImageLabel_->clear();
        snapCoveImageLabel_->setText(
            snapCoveText(QStringLiteral("translate.window.noImage"), QStringLiteral("无图片")));
        snapCoveImageLabel_->setFixedSize(QSize(180, 72));
        snapCoveImageScroll_->setFixedHeight(96);
        return;
    }
    int availableWidth = snapCoveImageScroll_->viewport()->width();
    if (availableWidth < 120)
    {
        availableWidth = std::max(240, width() - 72);
    }
    availableWidth = std::max(120, availableWidth - 8);
    const int availableHeight = std::clamp(int(qRound(height() * 0.30)), 110, 230);
    const QSize target =
        image->size().scaled(QSize(availableWidth, availableHeight), Qt::KeepAspectRatio);
    const qint64 sourceKey = image->cacheKey();
    if (snapCovePreviewPixmap_.isNull() || snapCovePreviewSourceKey_ != sourceKey ||
        snapCovePreviewTargetSize_ != target)
    {
        QPixmap preview = QPixmap::fromImage(*image);
        if (preview.size() != target)
        {
            preview = preview.scaled(target, Qt::KeepAspectRatio, Qt::SmoothTransformation);
        }
        snapCovePreviewPixmap_ = preview;
        snapCovePreviewSourceKey_ = sourceKey;
        snapCovePreviewTargetSize_ = target;
    }
    snapCoveImageLabel_->setPixmap(snapCovePreviewPixmap_);
    snapCoveImageLabel_->setFixedSize(target);
    snapCoveImageScroll_->setFixedHeight(std::clamp(target.height() + 4, 96, 250));
}

void SnapCoveTranslateWindow::snapCoveSetImage(const QImage& image, const QString& sourceText)
{
    snapCoveCancelCurrent();
    snapCoveSourceImage_ = image;
    snapCoveOcrResult_ = {};
    snapCoveDetectedSourceLanguage_.clear();
    snapCoveSourceEdited_ = !sourceText.trimmed().isEmpty();
    snapCoveImageCard_->setVisible(snapCoveMode_ == Mode::Image);
    snapCoveLoading_ = true;
    snapCoveSourceEdit_->setPlainText(sourceText);
    snapCoveLoading_ = false;
    snapCoveResetResultState();
}

void SnapCoveTranslateWindow::snapCoveSetText(const QString& text, bool focus)
{
    snapCoveCancelCurrent();
    snapCoveSourceEdited_ = !text.trimmed().isEmpty();
    snapCoveResetResultState();
    snapCoveSetError(QString());
    snapCoveLoading_ = true;
    snapCoveSourceEdit_->setPlainText(text);
    snapCoveLoading_ = false;
    if (focus)
    {
        snapCoveActivateSource();
        if (!text.trimmed().isEmpty() &&
            snapCoveConfigBool(QString::fromLatin1(translateconfig::AutoTranslate), true))
        {
            QTimer::singleShot(0, this, &SnapCoveTranslateWindow::snapCoveStartTextTranslation);
        }
    }
}

void SnapCoveTranslateWindow::snapCoveStartImageTranslation()
{
    if (snapCoveMode_ != Mode::Image || snapCoveSourceImage_.isNull())
    {
        return;
    }
    snapCoveCancelCurrent();
    snapCoveOcrFinished_ = false;
    snapCoveImageRequestFinished_ = false;
    snapCoveImageRequestAttempted_ = snapCoveScreenshotMode() == QStringLiteral("layout");
    snapCoveImageSucceeded_ = false;
    snapCoveTextRequestInFlight_ = false;
    snapCoveFallbackAttempted_ = false;
    snapCoveResetResultState();
    snapCoveSetError(QString());
    snapCoveSetBusy(true, snapCoveText(QStringLiteral("translate.status.recognizing"),
                                       QStringLiteral("正在识别并翻译…")));
    snapCoveBeginOcr();
    if (snapCoveImageRequestAttempted_)
    {
        snapCoveBeginImageRequest();
    }
    else if (!snapCoveSourceEdit_->toPlainText().trimmed().isEmpty())
    {
        snapCoveBeginTextRequest(snapCoveSourceEdit_->toPlainText(), false);
    }
}

void SnapCoveTranslateWindow::snapCoveStartTextTranslation()
{
    const QString text = snapCoveSourceEdit_->toPlainText();
    if (text.trimmed().isEmpty())
    {
        snapCoveCancelCurrent();
        snapCoveResetResultState();
        snapCoveSetError(snapCoveText(QStringLiteral("translate.error.emptyInput"),
                                      QStringLiteral("请输入需要翻译的文本")));
        snapCoveSourceEdit_->setFocus();
        return;
    }
    snapCoveCancelCurrent();
    snapCoveImageSucceeded_ = false;
    snapCoveImageRequestAttempted_ = false;
    snapCoveFallbackAttempted_ = false;
    snapCoveResetResultState();
    snapCoveSetError(QString());
    snapCoveBeginTextRequest(text, false);
}

void SnapCoveTranslateWindow::snapCoveBeginOcr()
{
    if (!snapCoveSourceImage_.isNull() &&
        !snapCoveSourceEdit_->toPlainText().trimmed().isEmpty())
    {
        snapCoveOcrFinished_ = true;
        return;
    }
    if (!snapCoveOcrService_ || snapCoveSourceImage_.isNull())
    {
        snapCoveOcrFinished_ = true;
        snapCoveOcrResult_ = {};
        return;
    }
    const quint64 generation = ++snapCoveOcrGeneration_;
    snapCovePendingOcrJob_ =
        QStringLiteral("translate-ocr-%1").arg(QUuid::createUuid().toString(QUuid::WithoutBraces));
    snapCoveOcrFinished_ = false;
    snapCoveOcrService_->snapCoveRequest(snapCovePendingOcrJob_, generation, snapCoveSourceImage_);
}

void SnapCoveTranslateWindow::snapCoveBeginImageRequest()
{
    if (!snapCoveService_ || snapCoveSourceImage_.isNull())
    {
        snapCoveOnTranslationFinished({});
        return;
    }
    SnapCoveTranslateRequest request;
    request.requestId = QStringLiteral("translate-image-%1")
                            .arg(QUuid::createUuid().toString(QUuid::WithoutBraces));
    request.image = snapCoveSourceImage_;
    request.text = snapCoveSourceEdit_->toPlainText();
    request.sourceLanguage = snapCoveSourceLanguage();
    request.targetLanguage = snapCoveTargetLanguage();
    request.provider = snapCoveProviderKey();
    request.scene = snapCoveSceneKey();
    snapCovePendingTranslationRequest_ = request.requestId;
    snapCoveImageRequestFinished_ = false;
    snapCoveService_->snapCoveRequestImage(request);
}

void SnapCoveTranslateWindow::snapCoveBeginTextRequest(const QString& sourceText, bool fallback)
{
    if (!snapCoveService_)
    {
        snapCoveSetError(snapCoveText(QStringLiteral("translate.error.serviceUnavailable"),
                                      QStringLiteral("翻译服务不可用")));
        return;
    }
    if (sourceText.trimmed().isEmpty())
    {
        snapCoveSetBusy(false);
        snapCoveSetError(snapCoveText(QStringLiteral("translate.error.noRecognizedText"),
                                      QStringLiteral("未识别到可翻译的文字")));
        return;
    }
    SnapCoveTranslateRequest request;
    request.requestId =
        QStringLiteral("translate-text-%1").arg(QUuid::createUuid().toString(QUuid::WithoutBraces));
    request.text = sourceText;
    request.sourceLanguage = snapCoveSourceLanguage();
    request.targetLanguage = snapCoveTargetLanguage();
    request.provider = snapCoveProviderKey();
    request.scene = snapCoveSceneKey();
    snapCovePendingTranslationRequest_ = request.requestId;
    snapCoveTextRequestInFlight_ = true;
    snapCoveFallbackAttempted_ = snapCoveFallbackAttempted_ || fallback;
    snapCoveSetBusy(true, snapCoveText(QStringLiteral("translate.status.translating"),
                                       QStringLiteral("正在翻译…")));
    snapCoveService_->snapCoveRequestText(request);
    snapCoveCopyButton_->setEnabled(false);
}

void SnapCoveTranslateWindow::snapCoveOnOcrFinished(const QString& jobId, quint64 generation,
                                                    const SnapCoveOcrResult& result)
{
    if (jobId != snapCovePendingOcrJob_ || generation != snapCoveOcrGeneration_)
    {
        return;
    }
    snapCovePendingOcrJob_.clear();
    snapCoveOcrResult_ = result;
    snapCoveOcrFinished_ = true;
    const QString recognized = result.fullText().trimmed();
    if (!recognized.isEmpty() && snapCoveSourceEdit_->toPlainText().trimmed().isEmpty())
    {
        snapCoveLoading_ = true;
        snapCoveSourceEdit_->setPlainText(recognized);
        snapCoveLoading_ = false;
    }
    if (snapCoveMode_ != Mode::Image)
    {
        snapCoveBeginTextRequest(snapCoveSourceEdit_->toPlainText(), false);
        return;
    }
    if (snapCoveImageSucceeded_)
    {
        return;
    }
    if (snapCoveScreenshotMode() != QStringLiteral("layout"))
    {
        snapCoveBeginTextRequest(snapCoveSourceEdit_->toPlainText(), false);
        return;
    }
    if (snapCoveImageRequestFinished_)
    {
        snapCoveTryFallbackAfterOcr();
    }
}

void SnapCoveTranslateWindow::snapCoveOnOcrFailed(const QString& jobId, quint64 generation,
                                                  const QString& error)
{
    if (jobId != snapCovePendingOcrJob_ || generation != snapCoveOcrGeneration_)
    {
        return;
    }
    snapCovePendingOcrJob_.clear();
    snapCoveOcrFinished_ = true;
    if (snapCoveImageSucceeded_)
    {
        return;
    }
    if (snapCoveMode_ == Mode::Image && snapCoveImageRequestFinished_ && !snapCoveBusy_ &&
        !snapCoveResultEdit_->toPlainText().isEmpty())
    {
        return;
    }
    if (snapCoveMode_ == Mode::Image && snapCoveScreenshotMode() == QStringLiteral("layout") &&
        !snapCoveImageRequestFinished_)
    {
        snapCoveError_ = error;
        return;
    }
    snapCoveSetBusy(false);
    snapCoveSetError(error);
}

void SnapCoveTranslateWindow::snapCoveOnOcrCanceled(const QString& jobId, quint64 generation)
{
    snapCoveOnOcrFailed(
        jobId, generation,
        snapCoveText(QStringLiteral("translate.error.ocrCanceled"), QStringLiteral("文字识别已取消")));
}

void SnapCoveTranslateWindow::snapCoveOnTranslationFinished(const SnapCoveTranslateResult& result)
{
    if (result.requestId.isEmpty() || result.requestId != snapCovePendingTranslationRequest_)
    {
        return;
    }
    snapCovePendingTranslationRequest_.clear();
    snapCoveLastTranslatedRequest_ = result.requestId;
    if (snapCoveTextRequestInFlight_)
    {
        snapCoveTextRequestInFlight_ = false;
        if (result.ok)
        {
            snapCoveHandleTextSuccess(result);
            snapCoveSetBusy(false);
            snapCoveSetStatus(snapCoveText(QStringLiteral("translate.status.textDone"),
                                           QStringLiteral("翻译完成 · %1 ms"))
                                  .arg(result.elapsedMs));
            return;
        }
        snapCoveError_ = result.error;
        if (snapCoveMode_ == Mode::Image && snapCoveImageRequestAttempted_ &&
            !snapCoveFallbackAttempted_ &&
            !snapCoveSourceEdit_->toPlainText().trimmed().isEmpty() && snapCoveOcrFinished_)
        {
            snapCoveSetStatus(snapCoveText(QStringLiteral("translate.status.fallback"),
                                           QStringLiteral("版式翻译失败，正在改用文字翻译…")));
            snapCoveBeginTextRequest(snapCoveSourceEdit_->toPlainText(), true);
            return;
        }
        snapCoveSetBusy(false);
        snapCoveSetError(result.error);
        return;
    }

    snapCoveImageRequestFinished_ = true;
    if (result.ok)
    {
        snapCoveImageSucceeded_ = true;
        snapCoveHandleImageSuccess(result);
        if (!snapCoveSourceEdit_->toPlainText().trimmed().isEmpty())
        {
            snapCoveOcrFinished_ = true;
            if (!snapCovePendingOcrJob_.isEmpty() && snapCoveOcrService_)
            {
                snapCoveOcrService_->snapCoveCancel(snapCovePendingOcrJob_);
                snapCovePendingOcrJob_.clear();
            }
        }
        snapCoveSetBusy(false);
        snapCoveSetStatus(snapCoveText(QStringLiteral("translate.status.imageDone"),
                                       QStringLiteral("翻译完成 · %1 ms"))
                              .arg(result.elapsedMs));
        return;
    }

    snapCoveError_ = result.error;
    if (snapCoveOcrFinished_)
    {
        snapCoveTryFallbackAfterOcr();
    }
    else
    {
        snapCoveSetStatus(snapCoveText(QStringLiteral("translate.status.ocrThenFallback"),
                                       QStringLiteral("正在进行文字识别并准备备用翻译…")));
    }
}

void SnapCoveTranslateWindow::snapCoveTryFallbackAfterOcr()
{
    if (snapCoveMode_ != Mode::Image || snapCoveImageSucceeded_ ||
        !snapCoveImageRequestAttempted_ || snapCoveFallbackAttempted_ ||
        snapCoveTextRequestInFlight_)
    {
        return;
    }
    if (snapCoveScreenshotMode() != QStringLiteral("layout") ||
        snapCoveSourceEdit_->toPlainText().trimmed().isEmpty())
    {
        snapCoveSetBusy(false);
        snapCoveSetError(
            snapCoveError_.isEmpty()
                ? snapCoveText(QStringLiteral("translate.error.noRecognizedText"),
                               QStringLiteral("未识别到可翻译的文字"))
                : snapCoveError_);
        return;
    }
    snapCoveSetStatus(snapCoveText(QStringLiteral("translate.status.fallback"),
                                   QStringLiteral("版式翻译失败，正在改用文字翻译…")));
    snapCoveBeginTextRequest(snapCoveSourceEdit_->toPlainText(), true);
}

void SnapCoveTranslateWindow::snapCoveHandleImageSuccess(const SnapCoveTranslateResult& result)
{
    if (!result.sourceLanguage.isEmpty() && result.sourceLanguage != QStringLiteral("auto"))
    {
        snapCoveDetectedSourceLanguage_ = snapCoveCanonicalTranslateLanguage(result.sourceLanguage);
    }
    QString sourceText = snapCoveSourceEdit_->toPlainText();
    if (sourceText.trimmed().isEmpty())
    {
        sourceText = result.sourceText;
    }
    if (sourceText.trimmed().isEmpty())
    {
        QStringList parts;
        for (const SnapCoveTranslatedBlock& block : result.blocks)
        {
            if (!block.sourceText.isEmpty())
            {
                parts.append(block.sourceText);
            }
        }
        sourceText = parts.join(QLatin1Char('\n'));
    }
    if (!sourceText.isEmpty() && snapCoveSourceEdit_->toPlainText() != sourceText)
    {
        snapCoveLoading_ = true;
        snapCoveSourceEdit_->setPlainText(sourceText);
        snapCoveLoading_ = false;
    }
    snapCoveResultEdit_->setPlainText(result.translatedText);
    snapCoveRenderedImage_ = result.renderedImage;
    if (snapCoveRenderedImage_.isNull() && !result.blocks.isEmpty())
    {
        snapCoveRenderedImage_ = snapCoveRenderTranslatedImage(snapCoveSourceImage_, result.blocks);
    }
    if (!snapCoveRenderedImage_.isNull())
    {
        snapCoveTranslatedImageButton_->setEnabled(true);
        snapCoveSaveImageButton_->setEnabled(true);
        snapCoveShowRenderedImage_ = true;
        snapCoveTranslatedImageButton_->setChecked(true);
        snapCoveOriginalImageButton_->setChecked(false);
        snapCoveUpdateImagePreview();
    }
    snapCoveCopyButton_->setEnabled(!snapCoveResultEdit_->toPlainText().isEmpty());
}

void SnapCoveTranslateWindow::snapCoveHandleTextSuccess(const SnapCoveTranslateResult& result)
{
    if (!result.sourceLanguage.isEmpty() && result.sourceLanguage != QStringLiteral("auto"))
    {
        snapCoveDetectedSourceLanguage_ = snapCoveCanonicalTranslateLanguage(result.sourceLanguage);
    }
    if (!result.sourceText.isEmpty() && snapCoveSourceEdit_->toPlainText().trimmed().isEmpty())
    {
        snapCoveLoading_ = true;
        snapCoveSourceEdit_->setPlainText(result.sourceText);
        snapCoveLoading_ = false;
    }
    snapCoveResultEdit_->setPlainText(result.translatedText);
    if (snapCoveMode_ == Mode::Image && snapCoveSourceImage_.isNull() == false &&
        snapCoveRenderedImage_.isNull() && !snapCoveOcrResult_.lines.isEmpty())
    {
        const QStringList translatedLines =
            result.translatedText.split(QLatin1Char('\n'), Qt::KeepEmptyParts);
        if (translatedLines.size() == snapCoveOcrResult_.lines.size())
        {
            QVector<SnapCoveTranslatedBlock> blocks;
            blocks.reserve(snapCoveOcrResult_.lines.size());
            for (int index = 0; index < snapCoveOcrResult_.lines.size(); ++index)
            {
                SnapCoveTranslatedBlock block;
                block.box = snapCoveOcrResult_.lines.at(index).box;
                block.sourceText = snapCoveOcrResult_.lines.at(index).text;
                block.translatedText = translatedLines.at(index);
                blocks.append(block);
            }
            snapCoveRenderedImage_ = snapCoveRenderTranslatedImage(snapCoveSourceImage_, blocks);
        }
    }
    if (!snapCoveRenderedImage_.isNull())
    {
        snapCoveTranslatedImageButton_->setEnabled(true);
        snapCoveSaveImageButton_->setEnabled(true);
        snapCoveShowRenderedImage_ = true;
        snapCoveTranslatedImageButton_->setChecked(true);
        snapCoveOriginalImageButton_->setChecked(false);
        snapCoveUpdateImagePreview();
    }
    snapCoveCopyButton_->setEnabled(!snapCoveResultEdit_->toPlainText().isEmpty());
}

void SnapCoveTranslateWindow::snapCoveSetBusy(bool busy, const QString& status)
{
    snapCoveBusy_ = busy;
    snapCoveProgress_->setVisible(busy);
    snapCoveRetryButton_->setEnabled(!busy);
    snapCoveProviderCombo_->setEnabled(!busy);
    snapCoveSourceCombo_->setEnabled(!busy);
    snapCoveTargetCombo_->setEnabled(!busy);
    snapCoveSwapButton_->setEnabled(!busy);
    if (busy)
    {
        snapCoveError_.clear();
        snapCoveSetStatus(status.isEmpty()
                              ? snapCoveText(QStringLiteral("translate.status.translating"),
                                             QStringLiteral("正在翻译…"))
                              : status);
    }
    else
    {
        snapCoveProgress_->hide();
    }
}

void SnapCoveTranslateWindow::snapCoveSetError(const QString& error)
{
    snapCoveError_ = error;
    if (error.isEmpty())
    {
        snapCoveSetStatus(QString());
        return;
    }
    snapCoveSetStatus(error, true);
}

void SnapCoveTranslateWindow::snapCoveSetStatus(const QString& status, bool error)
{
    if (!snapCoveStatusLabel_)
    {
        return;
    }
    snapCoveStatusLabel_->setObjectName(error ? QStringLiteral("translateStatusError")
                                              : QStringLiteral("translateStatus"));
    snapCoveStatusLabel_->setText(status);
    snapCoveStatusLabel_->style()->unpolish(snapCoveStatusLabel_);
    snapCoveStatusLabel_->style()->polish(snapCoveStatusLabel_);
}

void SnapCoveTranslateWindow::snapCoveResetResultState()
{
    snapCoveResultEdit_->clear();
    snapCoveRenderedImage_ = {};
    snapCoveShowRenderedImage_ = false;
    snapCoveOriginalImageButton_->setChecked(true);
    snapCoveTranslatedImageButton_->setChecked(false);
    snapCoveTranslatedImageButton_->setEnabled(false);
    snapCoveSaveImageButton_->setEnabled(false);
    snapCoveCopyButton_->setEnabled(false);
    snapCoveUpdateImagePreview();
}

void SnapCoveTranslateWindow::snapCoveScheduleAutoTranslate()
{
    if (!snapCoveConfigBool(QString::fromLatin1(translateconfig::AutoTranslate), true))
    {
        return;
    }
    snapCoveAutoTimer_->start();
}

void SnapCoveTranslateWindow::snapCoveCancelCurrent()
{
    if (snapCoveAutoTimer_)
    {
        snapCoveAutoTimer_->stop();
    }
    const QString translationRequest = snapCovePendingTranslationRequest_;
    const QString ocrJob = snapCovePendingOcrJob_;
    snapCovePendingTranslationRequest_.clear();
    snapCovePendingOcrJob_.clear();
    if (snapCoveService_ && !translationRequest.isEmpty())
    {
        snapCoveService_->snapCoveCancel(translationRequest);
    }
    if (snapCoveOcrService_ && !ocrJob.isEmpty())
    {
        snapCoveOcrService_->snapCoveCancel(ocrJob);
    }
    snapCoveTextRequestInFlight_ = false;
    snapCoveSetBusy(false);
}

void SnapCoveTranslateWindow::snapCoveSwapLanguages()
{
    if (snapCoveBusy_)
    {
        return;
    }
    const QString oldSource = snapCoveSourceLanguage();
    const QString oldTarget = snapCoveTargetLanguage();
    const QString newSource = oldTarget;
    QString newTarget = oldSource;
    if (oldSource == QStringLiteral("auto"))
    {
        const QString detected = snapCoveCanonicalTranslateLanguage(
            snapCoveDetectedSourceLanguage_.isEmpty() ? QStringLiteral("en")
                                                      : snapCoveDetectedSourceLanguage_);
        newTarget = detected != oldTarget
                        ? detected
                        : (oldTarget == QStringLiteral("en") ? QStringLiteral("zh-CN")
                                                             : QStringLiteral("en"));
    }
    else if (oldTarget == QStringLiteral("auto") || oldSource == oldTarget)
    {
        newTarget = snapCoveOppositeTranslateLanguage(oldSource);
    }
    snapCoveLoading_ = true;
    snapCoveSelectComboData(snapCoveSourceCombo_, newSource);
    snapCoveSelectComboData(snapCoveTargetCombo_, newTarget);
    snapCoveLoading_ = false;
    snapCoveSetConfigValue(QString::fromLatin1(translateconfig::SourceLanguage),
                           snapCoveSourceLanguage());
    snapCoveSetConfigValue(QString::fromLatin1(translateconfig::TargetLanguage),
                           snapCoveTargetLanguage());
    const QString sourceText = snapCoveSourceEdit_->toPlainText();
    const QString translatedText = snapCoveResultEdit_->toPlainText();
    if (!translatedText.trimmed().isEmpty())
    {
        snapCoveLoading_ = true;
        snapCoveSourceEdit_->setPlainText(translatedText);
        snapCoveLoading_ = false;
    }
    snapCoveSourceEdited_ = !snapCoveSourceEdit_->toPlainText().trimmed().isEmpty();
    snapCoveResetResultState();
    if (!sourceText.trimmed().isEmpty())
    {
        snapCoveStartTextTranslation();
    }
}

void SnapCoveTranslateWindow::snapCoveCopyResult()
{
    const QString text = snapCoveResultEdit_->toPlainText();
    if (text.isEmpty())
    {
        return;
    }
    if (QClipboard* clipboard = QApplication::clipboard())
    {
        clipboard->setText(text);
    }
    snapCoveSetStatus(
        snapCoveText(QStringLiteral("translate.status.copied"), QStringLiteral("译文已复制")));
}

void SnapCoveTranslateWindow::snapCoveSaveRenderedImage()
{
    if (snapCoveRenderedImage_.isNull())
    {
        return;
    }
    QString selectedFilter;
    const QString path = QFileDialog::getSaveFileName(
        this,
        snapCoveText(QStringLiteral("translate.window.saveImage"), QStringLiteral("保存译文图")),
        QString(), QStringLiteral("PNG (*.png);;JPEG (*.jpg *.jpeg)"), &selectedFilter);
    if (path.isEmpty())
    {
        return;
    }
    QString targetPath = path;
    if (QFileInfo(targetPath).suffix().isEmpty())
    {
        targetPath += selectedFilter.contains(QStringLiteral("JPEG"))
                          ? QStringLiteral(".jpg")
                          : QStringLiteral(".png");
    }
    if (!snapCoveRenderedImage_.save(targetPath))
    {
        QMessageBox::warning(
            this,
            snapCoveText(QStringLiteral("translate.window.saveFailed"), QStringLiteral("保存失败")),
            snapCoveText(QStringLiteral("translate.window.saveFailedText"),
                         QStringLiteral("无法写入所选文件")));
        return;
    }
    snapCoveSetStatus(
        snapCoveText(QStringLiteral("translate.status.saved"), QStringLiteral("译文图已保存")));
}

void SnapCoveTranslateWindow::snapCoveOpenSettings()
{
    if (snapCoveOpenSettingsCallback_)
    {
        snapCoveOpenSettingsCallback_();
    }
}

void SnapCoveTranslateWindow::snapCoveUpdateProviderHint()
{
    if (!snapCoveService_ || !snapCoveProviderHint_)
    {
        return;
    }
    const bool configured = snapCoveService_->snapCoveProviderConfiguredFor(
        snapCoveTranslateProviderFromKey(snapCoveProviderKey()));
    snapCoveProviderHint_->setVisible(!configured);
    snapCoveProviderHint_->setText(
        configured ? QString()
                   : snapCoveText(QStringLiteral("translate.window.notConfigured"),
                                  QStringLiteral("当前翻译引擎尚未配置")));
}

void SnapCoveTranslateWindow::snapCoveRetranslate()
{
    if (snapCoveBusy_)
    {
        return;
    }
    if (snapCoveMode_ == Mode::Image && !snapCoveSourceImage_.isNull() &&
        !snapCoveSourceEdited_)
    {
        snapCoveStartImageTranslation();
        return;
    }
    snapCoveStartTextTranslation();
}

void SnapCoveTranslateWindow::snapCoveActivateSource()
{
    if (snapCoveSourceEdit_)
    {
        snapCoveSourceEdit_->setFocus();
        snapCoveSourceEdit_->moveCursor(QTextCursor::End);
    }
}

void SnapCoveTranslateWindow::snapCoveRefreshSettings()
{
    snapCoveReloadConfig();
    snapCoveApplyTheme();
}

QString SnapCoveTranslateWindow::snapCoveSourceText() const
{
    return snapCoveSourceEdit_ ? snapCoveSourceEdit_->toPlainText() : QString();
}

QString SnapCoveTranslateWindow::snapCoveTranslatedText() const
{
    return snapCoveResultEdit_ ? snapCoveResultEdit_->toPlainText() : QString();
}

QString SnapCoveTranslateWindow::snapCoveStatusText() const
{
    return snapCoveStatusLabel_ ? snapCoveStatusLabel_->text() : QString();
}

bool SnapCoveTranslateWindow::snapCoveBusy() const
{
    return snapCoveBusy_;
}

void SnapCoveTranslateWindow::snapCoveSetOpenSettingsCallback(std::function<void()> callback)
{
    snapCoveOpenSettingsCallback_ = std::move(callback);
}

void SnapCoveTranslateWindow::snapCoveSetRetakeCallback(std::function<bool()> callback)
{
    snapCoveRetakeCallback_ = std::move(callback);
}

void SnapCoveTranslateWindow::snapCoveSetStayOnTop(bool stayOnTop)
{
    if (snapCoveIsHosted())
    {
        return;
    }
    setWindowFlag(Qt::WindowStaysOnTopHint, stayOnTop);
}

bool SnapCoveTranslateWindow::snapCoveIsHosted() const
{
    return qobject_cast<SnapCoveTranslateHost*>(parentWidget()) != nullptr;
}

QRect SnapCoveTranslateWindow::snapCoveGlobalGeometry() const
{
    if (auto* host = qobject_cast<SnapCoveTranslateHost*>(parentWidget()))
    {
        if (snapCoveGlobalRect_.isValid())
        {
            return snapCoveGlobalRect_;
        }
        return QRect(host->snapCoveMapToGlobal(pos()), size());
    }
    return geometry();
}

void SnapCoveTranslateWindow::snapCoveSetGlobalGeometry(const QRect& geometry)
{
    if (!geometry.isValid())
    {
        return;
    }
    snapCoveGlobalRect_ = geometry;
    snapCoveApplyGlobalGeometry();
}

void SnapCoveTranslateWindow::snapCoveMoveGlobal(const QPoint& topLeft)
{
    QRect rect = snapCoveGlobalGeometry();
    rect.moveTopLeft(topLeft);
    snapCoveSetGlobalGeometry(rect);
}

void SnapCoveTranslateWindow::snapCoveApplyGlobalGeometry()
{
    if (auto* host = qobject_cast<SnapCoveTranslateHost*>(parentWidget()))
    {
        if (snapCoveGlobalRect_.isValid())
        {
            setGeometry(QRect(host->snapCoveMapFromGlobal(snapCoveGlobalRect_.topLeft()),
                              snapCoveGlobalRect_.size()));
        }
        return;
    }
    if (snapCoveGlobalRect_.isValid())
    {
        setGeometry(snapCoveGlobalRect_);
    }
}

QString SnapCoveTranslateWindow::snapCoveSourceLanguage() const
{
    return snapCoveSourceCombo_ ? snapCoveSourceCombo_->currentData().toString()
                                : QStringLiteral("auto");
}

QString SnapCoveTranslateWindow::snapCoveTargetLanguage() const
{
    const QString stored = snapCoveTargetCombo_ ? snapCoveTargetCombo_->currentData().toString()
                                                : QStringLiteral("auto");
    return snapCoveEffectiveTargetLanguage(snapCoveSourceLanguage(), stored);
}

QString SnapCoveTranslateWindow::snapCoveProviderKey() const
{
    if (snapCoveProviderCombo_)
    {
        return snapCoveProviderCombo_->currentData().toString();
    }
    return QStringLiteral("youdao");
}

QString SnapCoveTranslateWindow::snapCoveSceneKey() const
{
    if (snapCoveSceneCombo_)
    {
        return snapCoveNormalizeTranslateScene(snapCoveSceneCombo_->currentData().toString());
    }
    return QStringLiteral("general");
}

const char* SnapCoveTranslateWindow::snapCoveProviderConfigKey() const
{
    // 截图翻译与文本翻译统一使用设置中的翻译源（snapcove.translate.provider）。
    return translateconfig::Provider;
}

QString SnapCoveTranslateWindow::snapCoveScreenshotMode() const
{
    return snapCoveConfigString(QString::fromLatin1(translateconfig::ScreenshotMode),
                                QStringLiteral("text"));
}

QString SnapCoveTranslateWindow::snapCoveConfigString(const QString& key,
                                                      const QString& fallback) const
{
    return snapCoveConfigValue(snapCoveConfig_, key, fallback).toString();
}

bool SnapCoveTranslateWindow::snapCoveConfigBool(const QString& key, bool fallback) const
{
    return snapCoveConfigValue(snapCoveConfig_, key, fallback).toBool();
}

QString SnapCoveTranslateWindow::snapCoveText(const QString& key, const QString& fallback) const
{
    return snapCoveTranslate(snapCoveTranslation_, key, fallback);
}

void SnapCoveTranslateWindow::snapCoveSetConfigValue(const QString& key, const QVariant& value)
{
    if (!snapCoveConfig_)
    {
        return;
    }
    QString error;
    snapCoveConfig_->setValue(key, value, &error);
}

bool SnapCoveTranslateWindow::eventFilter(QObject* watched, QEvent* event)
{
    if (event->type() == QEvent::MouseButtonPress)
    {
        auto* mouseEvent = static_cast<QMouseEvent*>(event);
        if (mouseEvent->button() == Qt::LeftButton && watched &&
            watched->property("snapCoveDragArea").toBool())
        {
            if (snapCoveIsHosted())
            {
                snapCoveDragActive_ = true;
                snapCoveDragOffset_ = mouseEvent->globalPosition().toPoint() -
                    snapCoveGlobalGeometry().topLeft();
                return true;
            }
            if (QWindow* handle = windowHandle())
            {
                if (handle->startSystemMove())
                {
                    return true;
                }
            }
        }
    }
    if (snapCoveDragActive_ && event->type() == QEvent::MouseMove)
    {
        auto* mouseEvent = static_cast<QMouseEvent*>(event);
        if (mouseEvent->buttons() & Qt::LeftButton)
        {
            snapCoveMoveGlobal(mouseEvent->globalPosition().toPoint() - snapCoveDragOffset_);
            return true;
        }
    }
    if (snapCoveDragActive_ && event->type() == QEvent::MouseButtonRelease)
    {
        snapCoveDragActive_ = false;
        return true;
    }
    if (event->type() == QEvent::KeyPress)
    {
        auto* keyEvent = static_cast<QKeyEvent*>(event);
        if (keyEvent->key() == Qt::Key_Escape)
        {
            close();
            return true;
        }
        if (keyEvent->matches(QKeySequence::Copy) && (keyEvent->modifiers() & Qt::ShiftModifier))
        {
            snapCoveCopyResult();
            return true;
        }
        if (keyEvent->key() == Qt::Key_L && (keyEvent->modifiers() & Qt::ControlModifier))
        {
            snapCoveActivateSource();
            return true;
        }
        if (keyEvent->key() == Qt::Key_Return && (keyEvent->modifiers() & Qt::ControlModifier))
        {
            snapCoveRetranslate();
            return true;
        }
        if (keyEvent->key() == Qt::Key_R && (keyEvent->modifiers() & Qt::ControlModifier))
        {
            snapCoveRetranslate();
            return true;
        }
    }
    return QWidget::eventFilter(watched, event);
}

void SnapCoveTranslateWindow::closeEvent(QCloseEvent* event)
{
    snapCoveClosing_ = true;
    snapCoveCancelCurrent();
    QWidget::closeEvent(event);
}

void SnapCoveTranslateWindow::paintEvent(QPaintEvent* event)
{
    Q_UNUSED(event);
    QPainter painter(this);
    const SnapCoveUiTheme theme = snapCoveUiThemeFor(palette());
    snapCovePaintFloatingBar(painter, QRectF(rect()), theme.background, theme.border,
                             snapCoveFloatingBarShadowColor(theme), 12.0,
                             snapCoveFloatingBarShadowBottom, snapCoveFloatingBarShadowOffset);
}

void SnapCoveTranslateWindow::resizeEvent(QResizeEvent* event)
{
    QWidget::resizeEvent(event);
    snapCoveUpdateImagePreview();
}

void SnapCoveTranslateWindow::showEvent(QShowEvent* event)
{
    QWidget::showEvent(event);
    snapCoveRefreshSettings();
}

} // namespace snapcove
