// @Author      ：幸运锦鲤
// @Time        : 2026-11-17
// @version     : C++
// @Update time : 2026-12-23
// @Description : 录屏导出进度对话框实现

#include <snapcove/SnapCoveRecordExportDialog.h>

#include <snapcove/SnapCoveRecordTypes.h>
#include <snapcove/SnapCoveUiTheme.h>

#include <snapcove/SnapCoveTranslationInterface.h>

#include <QCloseEvent>
#include <QDesktopServices>
#include <QDir>
#include <QEvent>
#include <QFileInfo>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QLabel>
#include <QPainter>
#include <QPainterPath>
#include <QProgressBar>
#include <QPushButton>
#include <QScreen>
#include <QStackedWidget>
#include <QUrl>
#include <QVBoxLayout>

namespace snapcove
{

namespace
{

QString snapCoveDialogText(SnapCoveTranslationInterface* translation, const QString& key,
                           const QString& fallback)
{
    if (!translation)
    {
        return fallback;
    }
    const QString translated = translation->text(key);
    return translated == key ? fallback : translated;
}

}

SnapCoveRecordExportDialog::SnapCoveRecordExportDialog(SnapCoveTranslationInterface* translation,
                                                       QWidget* parent)
    : QWidget(parent, Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint |
                          Qt::WindowDoesNotAcceptFocus | Qt::Tool),
      snapCoveTranslation_(translation)
{
    setObjectName(QStringLiteral("snapCoveRecordExportDialog"));
    setAttribute(Qt::WA_AlwaysShowToolTips, true);

    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(20, 18, 20, 18);
    layout->setSpacing(12);

    snapCovePages_ = new QStackedWidget(this);
    layout->addWidget(snapCovePages_);

    auto* exportingPage = new QWidget(snapCovePages_);
    auto* exportingLayout = new QVBoxLayout(exportingPage);
    exportingLayout->setSpacing(10);

    snapCoveStatusTitle_ =
        new QLabel(snapCoveDialogText(translation, QStringLiteral("record.export.exporting"),
                                      QStringLiteral("Exporting...")),
                   exportingPage);
    exportingLayout->addWidget(snapCoveStatusTitle_);

    snapCoveProgressBar_ = new QProgressBar(exportingPage);
    snapCoveProgressBar_->setRange(0, 100);
    snapCoveProgressBar_->setValue(0);
    snapCoveProgressBar_->setTextVisible(true);
    snapCoveProgressBar_->setFixedHeight(18);
    exportingLayout->addWidget(snapCoveProgressBar_);

    snapCoveStageLabel_ = new QLabel(exportingPage);
    exportingLayout->addWidget(snapCoveStageLabel_);

    auto* cancelRow = new QHBoxLayout();
    cancelRow->addStretch();
    snapCoveCancelButton_ =
        new QPushButton(snapCoveDialogText(translation, QStringLiteral("record.export.cancel"),
                                           QStringLiteral("Cancel")),
                        exportingPage);
    snapCoveCancelButton_->setCursor(Qt::PointingHandCursor);
    connect(snapCoveCancelButton_, &QPushButton::clicked, this,
            [this]
            {
                snapCoveCancelled_ = true;
                emit cancelRequested();
            });
    cancelRow->addWidget(snapCoveCancelButton_);
    exportingLayout->addLayout(cancelRow);

    snapCovePages_->addWidget(exportingPage);

    auto* completePage = new QWidget(snapCovePages_);
    auto* completeLayout = new QVBoxLayout(completePage);
    completeLayout->setSpacing(10);

    snapCoveCompleteTitle_ =
        new QLabel(snapCoveDialogText(translation, QStringLiteral("record.export.complete"),
                                      QStringLiteral("Export Complete")),
                   completePage);
    snapCoveCompleteTitle_->setAlignment(Qt::AlignCenter);
    completeLayout->addWidget(snapCoveCompleteTitle_);

    snapCoveCompletePathLabel_ = new QLabel(completePage);
    snapCoveCompletePathLabel_->setWordWrap(true);
    completeLayout->addWidget(snapCoveCompletePathLabel_);

    auto* completeRow = new QHBoxLayout();
    completeRow->setSpacing(8);
    snapCoveOpenFileButton_ =
        new QPushButton(snapCoveDialogText(translation, QStringLiteral("record.export.openFile"),
                                           QStringLiteral("Open File")),
                        completePage);
    snapCoveOpenFileButton_->setCursor(Qt::PointingHandCursor);
    connect(snapCoveOpenFileButton_, &QPushButton::clicked, this,
            [this] { snapCoveOpenExportedFile(); });
    completeRow->addWidget(snapCoveOpenFileButton_);

    snapCoveOpenFolderButton_ =
        new QPushButton(snapCoveDialogText(translation, QStringLiteral("record.export.openFolder"),
                                           QStringLiteral("Open Folder")),
                        completePage);
    snapCoveOpenFolderButton_->setCursor(Qt::PointingHandCursor);
    connect(snapCoveOpenFolderButton_, &QPushButton::clicked, this,
            [this] { snapCoveOpenExportedFolder(); });
    completeRow->addWidget(snapCoveOpenFolderButton_);

    completeRow->addStretch();
    snapCoveCompleteButton_ =
        new QPushButton(snapCoveDialogText(translation, QStringLiteral("record.export.ok"),
                                           QStringLiteral("Complete")),
                        completePage);
    snapCoveCompleteButton_->setCursor(Qt::PointingHandCursor);
    snapCoveCompleteButton_->setProperty("snapCoveDialogPrimary", true);
    connect(snapCoveCompleteButton_, &QPushButton::clicked, this,
            [this] { emit completeDismissed(); });
    completeRow->addWidget(snapCoveCompleteButton_);
    completeLayout->addLayout(completeRow);

    snapCovePages_->addWidget(completePage);

    snapCovePages_->setCurrentIndex(0);
    snapCoveApplyTheme();
}

void SnapCoveRecordExportDialog::setProgress(int percent, int stage)
{
    if (snapCoveProgressBar_)
    {
        snapCoveProgressBar_->setValue(percent);
    }
    if (snapCoveStageLabel_)
    {
        snapCoveStageLabel_->setText(
            stage == int(SnapCoveRecordExportStage::VideoTrack)
                ? snapCoveDialogText(snapCoveTranslation_,
                                     QStringLiteral("record.export.stageVideo"),
                                     QStringLiteral("生成视频轨..."))
                : snapCoveDialogText(snapCoveTranslation_,
                                     QStringLiteral("record.export.stageAudio"),
                                     QStringLiteral("混音并封装...")));
    }
}

void SnapCoveRecordExportDialog::showError(const QString& message)
{
    if (snapCoveStatusTitle_)
    {
        snapCoveStatusTitle_->setText(snapCoveDialogText(snapCoveTranslation_,
                                                         QStringLiteral("record.export.error"),
                                                         QStringLiteral("Export Error")));
    }
    snapCoveErrorMode_ = true;
    if (snapCoveStageLabel_)
    {
        snapCoveStageLabel_->setText(message);
    }
    if (snapCoveProgressBar_)
    {
        snapCoveProgressBar_->hide();
    }
    if (snapCoveCancelButton_)
    {
        snapCoveCancelButton_->setText(snapCoveDialogText(
            snapCoveTranslation_, QStringLiteral("record.export.close"), QStringLiteral("Close")));
    }
    snapCoveApplyTheme();
    adjustSize();
}

void SnapCoveRecordExportDialog::showComplete(const QString& filePath)
{
    snapCoveExportedPath_ = filePath;
    if (snapCoveCompletePathLabel_)
    {
        snapCoveCompletePathLabel_->setText(QStringLiteral("%1 (%2 KB)")
                                                .arg(QDir::toNativeSeparators(filePath))
                                                .arg(QFileInfo(filePath).size() / 1024));
        snapCoveCompletePathLabel_->setToolTip(QDir::toNativeSeparators(filePath));
    }
    if (snapCovePages_)
    {
        snapCovePages_->setCurrentIndex(1);
    }
    adjustSize();
}

bool SnapCoveRecordExportDialog::isCancelled() const
{
    return snapCoveCancelled_;
}

void SnapCoveRecordExportDialog::attachToScreen()
{
    adjustSize();
    const QScreen* screen = QGuiApplication::primaryScreen();
    if (!screen)
    {
        return;
    }
    const QRect available = screen->availableGeometry();
    move(available.center() - QPoint(width() / 2, height() / 2));
    show();
    raise();
}

void SnapCoveRecordExportDialog::snapCoveApplyTheme()
{
    const SnapCoveUiTheme theme = snapCoveUiThemeFor(palette());

    const QString primaryStyle =
        QStringLiteral("QPushButton { background: %1; color: #FFFFFF; border: none;"
                       " border-radius: 8px; padding: 7px 18px; font-weight: 600; }"
                       "QPushButton:hover { background: %2; }"
                       "QPushButton:pressed { background: %3; }")
            .arg(theme.accent.name(), theme.accent.lighter(115).name(),
                 theme.accent.darker(115).name());
    const QString neutralStyle =
        QStringLiteral("QPushButton { background: %1; color: %2; border: 1px solid %3;"
                       " border-radius: 8px; padding: 7px 16px; }"
                       "QPushButton:hover { background: %4; border-color: %5; }"
                       "QPushButton:pressed { background: %6; }")
            .arg(theme.surface.name(), theme.text.name(), theme.border.name(), theme.hover.name(),
                 theme.accent.name(), theme.pressed.name());
    for (QPushButton* button :
         {snapCoveCancelButton_, snapCoveOpenFileButton_, snapCoveOpenFolderButton_})
    {
        if (button)
        {
            button->setStyleSheet(neutralStyle);
        }
    }
    if (snapCoveCompleteButton_)
    {
        snapCoveCompleteButton_->setStyleSheet(primaryStyle);
    }

    if (snapCoveProgressBar_)
    {
        snapCoveProgressBar_->setStyleSheet(
            QStringLiteral("QProgressBar { background: %1; border: 1px solid %2;"
                           " border-radius: 7px; color: %3; text-align: center;"
                           " font-size: 11px; }"
                           "QProgressBar::chunk { background: %4; border-radius: 6px; }")
                .arg(theme.dark ? QColor(0x27, 0x2b, 0x32).name() : theme.hover.name(),
                     theme.border.name(), theme.text.name(), theme.accent.name()));
    }
    if (snapCoveStatusTitle_)
    {
        QFont titleFont = snapCoveStatusTitle_->font();
        titleFont.setPixelSize(14);
        titleFont.setBold(true);
        snapCoveStatusTitle_->setFont(titleFont);
        snapCoveStatusTitle_->setStyleSheet(
            QStringLiteral("background: transparent; color: %1;")
                .arg(snapCoveErrorMode_ ? (theme.dark ? QColor(0xf2, 0x6d, 0x6d).name()
                                                      : QColor(0xc7, 0x35, 0x35).name())
                                        : theme.text.name()));
    }
    if (snapCoveCompleteTitle_)
    {
        QFont titleFont = snapCoveCompleteTitle_->font();
        titleFont.setPixelSize(14);
        titleFont.setBold(true);
        snapCoveCompleteTitle_->setFont(titleFont);
        snapCoveCompleteTitle_->setStyleSheet(QStringLiteral("background: transparent; color: %1;")
                                                  .arg(theme.dark
                                                           ? QColor(0x6f, 0xdd, 0x8b).name()
                                                           : QColor(0x1f, 0x9d, 0x4d).name()));
    }
    if (snapCoveStageLabel_)
    {
        snapCoveStageLabel_->setStyleSheet(
            QStringLiteral("background: transparent; color: %1; font-size: 12px;")
                .arg(snapCoveErrorMode_ ? (theme.dark ? QColor(0xf0, 0xb8, 0xb8).name()
                                                      : QColor(0xa3, 0x3d, 0x3d).name())
                                        : theme.muted.name()));
    }
    if (snapCoveCompletePathLabel_)
    {
        snapCoveCompletePathLabel_->setStyleSheet(
            QStringLiteral("background: transparent; color: %1; font-size: 11px;")
                .arg(theme.muted.name()));
    }
    update();
}

void SnapCoveRecordExportDialog::snapCoveOpenExportedFile() const
{
    if (snapCoveExportedPath_.isEmpty())
    {
        return;
    }
    QDesktopServices::openUrl(QUrl::fromLocalFile(snapCoveExportedPath_));
}

void SnapCoveRecordExportDialog::snapCoveOpenExportedFolder() const
{
    if (snapCoveExportedPath_.isEmpty())
    {
        return;
    }
    const QString folder = QFileInfo(snapCoveExportedPath_).absolutePath();
    if (!folder.isEmpty())
    {
        QDesktopServices::openUrl(QUrl::fromLocalFile(folder));
    }
}

void SnapCoveRecordExportDialog::paintEvent(QPaintEvent* event)
{
    Q_UNUSED(event)
    const SnapCoveUiTheme theme = snapCoveUiThemeFor(palette());
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing, true);
    const QRectF card(0.5, 0.5, width() - 1.0, height() - 1.0);
    QPainterPath path;
    path.addRoundedRect(card, 10, 10);
    painter.fillPath(path, theme.background);
    painter.setPen(QPen(theme.border, 1.0));
    painter.drawPath(path);
}

void SnapCoveRecordExportDialog::changeEvent(QEvent* event)
{
    QWidget::changeEvent(event);
    if (event->type() == QEvent::PaletteChange || event->type() == QEvent::StyleChange)
    {
        snapCoveApplyTheme();
    }
}

void SnapCoveRecordExportDialog::closeEvent(QCloseEvent* event)
{
    QWidget::closeEvent(event);
    if (event->isAccepted())
    {
        emit completeDismissed();
    }
}

QString SnapCoveRecordExportDialog::text(const QString& key, const QString& fallback) const
{
    return snapCoveDialogText(snapCoveTranslation_, key, fallback);
}

}
