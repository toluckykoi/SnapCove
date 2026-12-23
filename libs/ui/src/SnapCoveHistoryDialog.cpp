// @Author      ：幸运锦鲤
// @Time        : 2026-11-12
// @version     : C++
// @Update time : 2026-12-23
// @Description : 历史记录浏览对话框实现

#include <snapcove/SnapCoveHistoryDialog.h>

#include <snapcove/SnapCoveConfigServiceInterface.h>
#include <snapcove/SnapCoveEditorServiceInterface.h>
#include <snapcove/SnapCoveHistoryPreview.h>
#include <snapcove/SnapCoveHistoryServiceInterface.h>
#include <snapcove/SnapCoveLog.h>
#include <snapcove/SnapCoveSelectionHistory.h>
#include <snapcove/SnapCoveTranslationInterface.h>

#include <QCoreApplication>
#include <QDateTime>
#include <QDesktopServices>
#include <QDir>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QIcon>
#include <QImage>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QPixmap>
#include <QPixmapCache>
#include <QPointer>
#include <QPushButton>
#include <QScrollBar>
#include <QShowEvent>
#include <QTimer>
#include <QUrl>
#include <QVBoxLayout>

#include <QtConcurrent/QtConcurrent>

#include <algorithm>

namespace snapcove
{

namespace
{

constexpr int snapCoveHistoryPageSize = 100;

}

SnapCoveHistoryDialog::SnapCoveHistoryDialog(SnapCoveHistoryServiceInterface* history,
                                             SnapCoveEditorServiceInterface* editor,
                                             SnapCoveTranslationInterface* translation,
                                             SnapCoveConfigServiceInterface* config,
                                             QWidget* parent)
    : QDialog(parent), snapCoveHistory_(history), snapCoveEditor_(editor),
      snapCoveTranslation_(translation), snapCoveConfig_(config)
{
    setWindowTitle(snapCoveText(QStringLiteral("history.title"), QStringLiteral("截图历史")));
    resize(760, 560);

    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(16, 14, 16, 12);
    root->setSpacing(10);

    auto* toolbar = new QHBoxLayout();
    snapCoveSearchEdit_ = new QLineEdit(this);
    snapCoveSearchEdit_->setObjectName(QStringLiteral("historySearch"));
    snapCoveSearchEdit_->setPlaceholderText(snapCoveText(
        QStringLiteral("history.searchPlaceholder"), QStringLiteral("搜索来源、尺寸或时间…")));
    snapCoveSearchEdit_->setClearButtonEnabled(true);
    toolbar->addWidget(snapCoveSearchEdit_, 1);

    snapCoveFolderButton_ = new QPushButton(
        snapCoveText(QStringLiteral("history.openFolder"), QStringLiteral("打开历史目录")), this);
    toolbar->addWidget(snapCoveFolderButton_);

    snapCoveDeleteButton_ = new QPushButton(
        snapCoveText(QStringLiteral("history.delete"), QStringLiteral("删除")), this);
    toolbar->addWidget(snapCoveDeleteButton_);

    snapCoveClearButton_ = new QPushButton(
        snapCoveText(QStringLiteral("history.clear"), QStringLiteral("清空")), this);
    toolbar->addWidget(snapCoveClearButton_);

    snapCoveClearAreasButton_ = new QPushButton(
        snapCoveText(QStringLiteral("history.clearAreas"), QStringLiteral("清空区域历史")), this);
    snapCoveClearAreasButton_->setObjectName(QStringLiteral("historyClearAreas"));
    toolbar->addWidget(snapCoveClearAreasButton_);
    root->addLayout(toolbar);

    snapCoveList_ = new QListWidget(this);
    snapCoveList_->setObjectName(QStringLiteral("historyList"));
    snapCoveList_->setIconSize(QSize(72, 54));
    snapCoveList_->setSpacing(2);
    snapCoveList_->setSelectionMode(QAbstractItemView::SingleSelection);
    root->addWidget(snapCoveList_, 1);

    auto* footer = new QHBoxLayout();
    snapCoveStatusLabel_ = new QLabel(this);
    footer->addWidget(snapCoveStatusLabel_, 1);

    snapCoveOpenButton_ = new QPushButton(
        snapCoveText(QStringLiteral("history.open"), QStringLiteral("重新编辑…")), this);
    snapCoveOpenButton_->setDefault(true);
    footer->addWidget(snapCoveOpenButton_);

    auto* closeButton = new QPushButton(
        snapCoveText(QStringLiteral("history.close"), QStringLiteral("关闭")), this);
    footer->addWidget(closeButton);
    root->addLayout(footer);

    snapCoveSearchTimer_ = new QTimer(this);
    snapCoveSearchTimer_->setSingleShot(true);
    snapCoveSearchTimer_->setInterval(120);
    connect(snapCoveSearchTimer_, &QTimer::timeout, this, [this] { snapCoveRebuildList(); });

    snapCoveThumbnailTimer_ = new QTimer(this);
    snapCoveThumbnailTimer_->setInterval(0);
    connect(snapCoveThumbnailTimer_, &QTimer::timeout, this,
            [this] { snapCoveProcessNextThumbnail(); });
    connect(snapCoveSearchEdit_, &QLineEdit::textChanged, this,
            [this] { snapCoveSearchTimer_->start(); });
    connect(snapCoveList_, &QListWidget::itemSelectionChanged, this,
            [this] { snapCoveUpdateButtons(); });
    connect(snapCoveList_, &QListWidget::itemDoubleClicked, this,
            [this] { snapCoveOpenSelected(); });
    connect(snapCoveOpenButton_, &QPushButton::clicked, this, [this] { snapCoveOpenSelected(); });
    connect(snapCoveDeleteButton_, &QPushButton::clicked, this,
            [this] { snapCoveDeleteSelected(); });
    connect(snapCoveClearButton_, &QPushButton::clicked, this, [this] { snapCoveClearAll(); });
    connect(snapCoveClearAreasButton_, &QPushButton::clicked, this,
            [this] { snapCoveClearAreaHistory(); });
    connect(snapCoveFolderButton_, &QPushButton::clicked, this, [this] { snapCoveOpenFolder(); });
    connect(snapCoveList_->verticalScrollBar(), &QScrollBar::valueChanged, this,
            [this](int value)
            {
                if (!snapCoveHasMore_ || snapCoveLoadingPage_ || !snapCoveList_)
                {
                    return;
                }
                if (value >= snapCoveList_->verticalScrollBar()->maximum())
                {
                    snapCoveLoadNextPage(false);
                }
            });
    connect(closeButton, &QPushButton::clicked, this, &QDialog::reject);

    refresh();
}

SnapCoveHistoryDialog::~SnapCoveHistoryDialog() = default;

void SnapCoveHistoryDialog::refresh()
{
    snapCoveRebuildList();
}

void SnapCoveHistoryDialog::setSelectionHistoryPath(const QString& path)
{
    snapCoveSelectionHistoryPath_ = path.trimmed().isEmpty() ? QString() : QDir::cleanPath(path);
    snapCoveUpdateButtons();
}

void SnapCoveHistoryDialog::showEvent(QShowEvent* event)
{
    QDialog::showEvent(event);
}

bool SnapCoveHistoryDialog::event(QEvent* event)
{
    if (event && event->type() == QEvent::WindowActivate)
    {
        if (snapCoveFirstActivationHandled_)
        {
            refresh();
        }
        else
        {
            snapCoveFirstActivationHandled_ = true;
        }
    }
    return QDialog::event(event);
}

void SnapCoveHistoryDialog::snapCoveRebuildList()
{
    const QListWidgetItem* selectedItem = snapCoveList_->currentItem();
    const qint64 selectedId = selectedItem ? selectedItem->data(Qt::UserRole).toLongLong() : 0;
    const int scrollValue = snapCoveList_->verticalScrollBar()->value();

    snapCoveRecords_.clear();
    snapCoveList_->clear();
    snapCoveThumbRecordIds_.clear();
    snapCoveThumbImagePaths_.clear();
    snapCoveThumbThumbnailPaths_.clear();
    snapCoveThumbDesktopPaths_.clear();
    snapCoveThumbSelections_.clear();
    snapCoveThumbnailTimer_->stop();
    snapCoveLoadedOffset_ = 0;
    snapCoveHasMore_ = false;
    snapCoveLoadingPage_ = false;
    snapCovePendingSelectionId_ = selectedId;
    snapCovePendingScrollValue_ = scrollValue;

    if (!snapCoveHistory_)
    {
        snapCoveStatusLabel_->setText(
            snapCoveText(QStringLiteral("history.unavailable"), QStringLiteral("历史服务不可用")));
        snapCoveUpdateButtons();
        return;
    }

    snapCoveLoadNextPage(true);
}

void SnapCoveHistoryDialog::snapCoveLoadNextPage(bool reset)
{
    if (!snapCoveHistory_ || snapCoveLoadingPage_)
    {
        return;
    }
    snapCoveLoadingPage_ = true;

    QString error;
    QVector<SnapCoveHistoryRecord> page = snapCoveHistory_->records(
        snapCoveSearchEdit_->text(), snapCoveHistoryPageSize + 1, snapCoveLoadedOffset_, &error);
    snapCoveHasMore_ = page.size() > snapCoveHistoryPageSize;
    while (page.size() > snapCoveHistoryPageSize)
    {
        page.removeLast();
    }

    const bool showThumbnails =
        snapCoveConfigValue(snapCoveConfig_, QStringLiteral("snapcove.history.showThumbnails"),
                            true)
            .toBool();
    if (reset)
    {
        snapCoveList_->setIconSize(showThumbnails ? QSize(104, 78) : QSize());
    }

    for (const SnapCoveHistoryRecord& record : page)
    {
        snapCoveRecords_.append(record);
        snapCoveAppendRecord(record, showThumbnails);
    }
    snapCoveLoadedOffset_ += page.size();
    snapCoveLoadingPage_ = false;

    if (snapCovePendingSelectionId_ > 0)
    {
        for (int index = 0; index < snapCoveList_->count(); ++index)
        {
            QListWidgetItem* item = snapCoveList_->item(index);
            if (item && item->data(Qt::UserRole).toLongLong() == snapCovePendingSelectionId_)
            {
                snapCoveList_->setCurrentItem(item);
                snapCovePendingSelectionId_ = 0;
                break;
            }
        }
    }
    if (reset && snapCovePendingScrollValue_ >= 0)
    {
        QScrollBar* scrollBar = snapCoveList_->verticalScrollBar();
        scrollBar->setValue(std::clamp(snapCovePendingScrollValue_, 0, scrollBar->maximum()));
        snapCovePendingScrollValue_ = -1;
    }
    if (reset && snapCovePendingSelectionId_ > 0 && !snapCoveHasMore_)
    {
        snapCovePendingSelectionId_ = 0;
    }

    if (!error.isEmpty() && reset)
    {
        snapCoveStatusLabel_->setText(error);
    }
    else
    {
        snapCoveUpdateStatus();
    }
    snapCoveUpdateButtons();

    if (snapCoveHasMore_ && isVisible() && snapCoveList_->verticalScrollBar()->maximum() <= 0)
    {
        QTimer::singleShot(0, this,
                           [this]
                           {
                               if (snapCoveHasMore_)
                               {
                                   snapCoveLoadNextPage(false);
                               }
                           });
    }
}

void SnapCoveHistoryDialog::snapCoveAppendRecord(const SnapCoveHistoryRecord& record,
                                                 bool showThumbnails)
{
    auto* item = new QListWidgetItem(snapCoveList_);
    if (showThumbnails)
    {
        const QPixmap cached = snapCoveCachedThumbnail(record.thumbnailPath);
        if (!cached.isNull())
        {
            item->setIcon(QIcon(cached));
        }
        else if (QFileInfo::exists(record.thumbnailPath))
        {
            snapCoveQueueMissingThumbnail(record.id, record.imagePath, record.thumbnailPath,
                                          record.desktopPath, record.selectionRect);
        }
        else if (QFileInfo::exists(record.imagePath) &&
                 !snapCoveThumbSaveFailed_.contains(record.thumbnailPath))
        {
            snapCoveQueueMissingThumbnail(record.id, record.imagePath, record.thumbnailPath,
                                          record.desktopPath, record.selectionRect);
        }
    }

    const QString timeText = record.createdAt.isValid()
                                 ? record.createdAt.toString(QStringLiteral("yyyy-MM-dd HH:mm:ss"))
                                 : QStringLiteral("-");
    QString text = QStringLiteral("%1    %2    %3 × %4")
                       .arg(timeText, snapCoveSourceLabel(record.sourceId),
                            QString::number(record.imageSize.width()),
                            QString::number(record.imageSize.height()));
    if (record.hasAnnotation)
    {
        text +=
            QStringLiteral("    [%1]")
                .arg(snapCoveText(QStringLiteral("history.annotated"), QStringLiteral("含标注")));
    }
    item->setText(text);
    item->setData(Qt::UserRole, record.id);
    item->setToolTip(record.imagePath);
}

void SnapCoveHistoryDialog::snapCoveUpdateStatus()
{
    if (!snapCoveHistory_)
    {
        return;
    }
    if (snapCoveRecords_.isEmpty())
    {
        snapCoveStatusLabel_->setText(
            snapCoveSearchEdit_->text().trimmed().isEmpty()
                ? snapCoveText(QStringLiteral("history.empty"), QStringLiteral("还没有截图记录"))
                : snapCoveText(QStringLiteral("history.noMatch"),
                               QStringLiteral("没有匹配的记录")));
        return;
    }
    snapCoveStatusLabel_->setText(
        snapCoveText(QStringLiteral("history.status"), QStringLiteral("显示 %1 条 · 共 %2 条"))
            .arg(snapCoveRecords_.size())
            .arg(snapCoveHistory_->count()));
}

SnapCoveHistoryRecord SnapCoveHistoryDialog::snapCoveSelectedRecord(bool* found) const
{
    if (found)
    {
        *found = false;
    }
    QListWidgetItem* item = snapCoveList_->currentItem();
    if (!item)
    {
        return {};
    }
    const qint64 id = item->data(Qt::UserRole).toLongLong();
    for (const SnapCoveHistoryRecord& record : snapCoveRecords_)
    {
        if (record.id == id)
        {
            if (found)
            {
                *found = true;
            }
            return record;
        }
    }
    return {};
}

void SnapCoveHistoryDialog::snapCoveOpenSelected()
{
    if (snapCoveOpening_)
    {
        return;
    }
    bool found = false;
    const SnapCoveHistoryRecord record = snapCoveSelectedRecord(&found);
    if (!found || !snapCoveEditor_)
    {
        return;
    }
    snapCoveOpening_ = true;
    snapCoveUpdateButtons();

    QPointer<SnapCoveHistoryDialog> receiver(this);
    const QString imagePath = record.imagePath;
    const QString desktopPath = record.desktopPath;
    const QPoint desktopOrigin = record.desktopOrigin;
    const QRect selectionRect = record.selectionRect;
    const qint64 recordId = record.id;
    (void)QtConcurrent::run(
        [receiver, imagePath, desktopPath, desktopOrigin, selectionRect, recordId]()
        {
            QImage desktopImage;
            if (!desktopPath.isEmpty() && !selectionRect.isEmpty())
            {
                desktopImage = QImage(desktopPath);
            }
            QImage image;
            if (!desktopImage.isNull() && !selectionRect.isEmpty())
            {
                const QRect selection = selectionRect.normalized().intersected(desktopImage.rect());
                if (!selection.isEmpty())
                {
                    image = desktopImage.copy(selection);
                }
            }
            if (image.isNull())
            {
                image = QImage(imagePath);
            }
            QMetaObject::invokeMethod(
                qApp,
                [receiver, image, desktopImage, imagePath, desktopOrigin, selectionRect, recordId]()
                {
                    if (receiver.isNull())
                    {
                        return;
                    }
                    receiver->snapCoveOpening_ = false;
                    receiver->snapCoveUpdateButtons();
                    if (image.isNull())
                    {
                        QMessageBox::warning(
                            receiver,
                            receiver->snapCoveText(QStringLiteral("history.openFailed"),
                                                   QStringLiteral("无法打开历史截图")),
                            imagePath);
                        return;
                    }

                    SnapCoveEditorRequest request;
                    request.image = image;
                    request.sourceId = QStringLiteral("history");
                    request.imagePath = imagePath;
                    request.annotationJson =
                        receiver->snapCoveHistory_
                            ? receiver->snapCoveHistory_->annotationJson(recordId)
                            : QString();
                    request.historyRecordId = recordId;
                    if (!desktopImage.isNull() && !selectionRect.isEmpty())
                    {
                        request.desktopImage = desktopImage;
                        request.desktopGeometryPhysical = QRect(desktopOrigin, desktopImage.size());
                        request.selectionPhysical = selectionRect.translated(desktopOrigin);
                        request.historySnapshot.desktopImage = desktopImage;
                        request.historySnapshot.desktopOrigin = desktopOrigin;
                        request.historySnapshot.selectionRect =
                            selectionRect.normalized().intersected(desktopImage.rect());
                    }
                    const QString configPrefix =
                        QStringLiteral("snapcove.plugins.com.snapcove.screenshot.");
                    request.allowShotHistoryBrowse =
                        snapCoveConfigValue(receiver->snapCoveConfig_,
                                            configPrefix + QStringLiteral("allowShotHistoryBrowse"),
                                            true)
                            .toBool();
                    request.shotHistoryCount = std::clamp(
                        snapCoveConfigValue(receiver->snapCoveConfig_,
                                            configPrefix + QStringLiteral("historyShotsCount"), 100)
                            .toInt(),
                        0, 1000);
                    const QKeySequence prevKey = QKeySequence::fromString(
                        snapCoveConfigValue(receiver->snapCoveConfig_,
                                            configPrefix + QStringLiteral("historyShotPrevKey"),
                                            QStringLiteral("["))
                            .toString(),
                        QKeySequence::PortableText);
                    if (!prevKey.isEmpty())
                    {
                        request.shotHistoryPrevKey = prevKey;
                    }
                    const QKeySequence nextKey = QKeySequence::fromString(
                        snapCoveConfigValue(receiver->snapCoveConfig_,
                                            configPrefix + QStringLiteral("historyShotNextKey"),
                                            QStringLiteral("]"))
                            .toString(),
                        QKeySequence::PortableText);
                    if (!nextKey.isEmpty())
                    {
                        request.shotHistoryNextKey = nextKey;
                    }

                    QString error;
                    if (!receiver->snapCoveEditor_->openEditor(request, &error))
                    {
                        QMessageBox::warning(
                            receiver,
                            receiver->snapCoveText(QStringLiteral("history.openFailed"),
                                                   QStringLiteral("无法打开历史截图")),
                            error.isEmpty() ? QStringLiteral("打开标注编辑器失败") : error);
                    }
                },
                Qt::QueuedConnection);
        });
}

void SnapCoveHistoryDialog::snapCoveDeleteSelected()
{
    bool found = false;
    const SnapCoveHistoryRecord record = snapCoveSelectedRecord(&found);
    if (!found || !snapCoveHistory_)
    {
        return;
    }

    const bool confirm =
        snapCoveConfigValue(snapCoveConfig_, QStringLiteral("snapcove.app.confirmDeleteHistory"),
                            true)
            .toBool();
    if (confirm)
    {
        const auto answer = QMessageBox::question(
            this,
            snapCoveText(QStringLiteral("history.deleteConfirmTitle"),
                         QStringLiteral("删除历史记录")),
            snapCoveText(QStringLiteral("history.deleteConfirmText"),
                         QStringLiteral("删除这条截图及其标注？此操作不可撤销。")),
            QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
        if (answer != QMessageBox::Yes)
        {
            return;
        }
    }

    QString error;
    if (!snapCoveHistory_->removeRecord(record.id, &error))
    {
        QMessageBox::warning(
            this, snapCoveText(QStringLiteral("history.deleteFailed"), QStringLiteral("删除失败")),
            error);
    }
    snapCoveRebuildList();
}

void SnapCoveHistoryDialog::snapCoveClearAll()
{
    if (!snapCoveHistory_ || snapCoveHistory_->count() == 0)
    {
        return;
    }
    const bool confirm =
        snapCoveConfigValue(snapCoveConfig_, QStringLiteral("snapcove.app.confirmClearHistory"),
                            true)
            .toBool();
    if (confirm)
    {
        const auto answer = QMessageBox::question(
            this,
            snapCoveText(QStringLiteral("history.clearConfirmTitle"),
                         QStringLiteral("清空历史记录")),
            snapCoveText(QStringLiteral("history.clearConfirmText"),
                         QStringLiteral("清空全部截图历史及标注？此操作不可撤销。")),
            QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
        if (answer != QMessageBox::Yes)
        {
            return;
        }
    }

    QString error;
    if (!snapCoveHistory_->clear(&error))
    {
        QMessageBox::warning(
            this, snapCoveText(QStringLiteral("history.clearFailed"), QStringLiteral("清空失败")),
            error);
    }
    snapCoveRebuildList();
}

void SnapCoveHistoryDialog::snapCoveClearAreaHistory()
{
    if (snapCoveSelectionHistoryPath_.isEmpty())
    {
        return;
    }

    SnapCoveSelectionHistory areaHistory;
    areaHistory.setStorePath(snapCoveSelectionHistoryPath_);
    if (areaHistory.isEmpty())
    {
        return;
    }

    const bool confirm =
        snapCoveConfigValue(snapCoveConfig_, QStringLiteral("snapcove.app.confirmClearHistory"),
                            true)
            .toBool();
    if (confirm)
    {
        const auto answer = QMessageBox::question(
            this,
            snapCoveText(QStringLiteral("history.clearAreasConfirmTitle"),
                         QStringLiteral("清空区域历史")),
            snapCoveText(QStringLiteral("history.clearAreasConfirmText"),
                         QStringLiteral("清空全部截图区域历史？此操作不可撤销。")),
            QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
        if (answer != QMessageBox::Yes)
        {
            return;
        }
    }

    QString error;
    areaHistory.clear(&error);
    if (!error.isEmpty())
    {
        QMessageBox::warning(this,
                             snapCoveText(QStringLiteral("history.clearAreasFailed"),
                                          QStringLiteral("清空区域历史失败")),
                             error);
    }
}

void SnapCoveHistoryDialog::snapCoveOpenFolder()
{
    bool found = false;
    const SnapCoveHistoryRecord record = snapCoveSelectedRecord(&found);
    QString directory = found ? QFileInfo(record.imagePath).absolutePath() : QString();
    if (directory.isEmpty() && snapCoveHistory_)
    {
        directory = snapCoveHistory_->historyDirectory();
    }
    if (!directory.isEmpty())
    {
        QDesktopServices::openUrl(QUrl::fromLocalFile(directory));
    }
}

void SnapCoveHistoryDialog::snapCoveUpdateButtons()
{
    const bool hasSelection = snapCoveList_->currentItem() != nullptr;
    snapCoveOpenButton_->setEnabled(hasSelection && !snapCoveOpening_);
    snapCoveDeleteButton_->setEnabled(hasSelection && !snapCoveOpening_);
    snapCoveClearButton_->setEnabled(snapCoveHistory_ && snapCoveHistory_->count() > 0);
    snapCoveClearAreasButton_->setEnabled(!snapCoveSelectionHistoryPath_.isEmpty() &&
                                          !snapCoveOpening_);
}

QString SnapCoveHistoryDialog::snapCoveText(const QString& key, const QString& fallback) const
{
    return snapCoveTranslate(snapCoveTranslation_, key, fallback);
}

QString SnapCoveHistoryDialog::snapCoveSourceLabel(const QString& sourceId) const
{
    if (sourceId == QStringLiteral("region"))
    {
        return snapCoveText(QStringLiteral("editor.source.region"), QStringLiteral("区域截图"));
    }
    if (sourceId == QStringLiteral("fullscreen"))
    {
        return snapCoveText(QStringLiteral("editor.source.fullscreen"), QStringLiteral("全部屏幕"));
    }
    if (sourceId == QStringLiteral("current-screen"))
    {
        return snapCoveText(QStringLiteral("editor.source.currentScreen"),
                            QStringLiteral("当前屏幕"));
    }
    if (sourceId == QStringLiteral("file"))
    {
        return snapCoveText(QStringLiteral("editor.source.file"), QStringLiteral("文件"));
    }
    return snapCoveText(QStringLiteral("editor.source.unknown"), QStringLiteral("截图"));
}

void SnapCoveHistoryDialog::snapCoveQueueMissingThumbnail(qint64 recordId, const QString& imagePath,
                                                          const QString& thumbnailPath,
                                                          const QString& desktopPath,
                                                          const QRect& selectionRect)
{
    snapCoveThumbRecordIds_.append(recordId);
    snapCoveThumbImagePaths_.append(imagePath);
    snapCoveThumbThumbnailPaths_.append(thumbnailPath);
    snapCoveThumbDesktopPaths_.append(desktopPath);
    snapCoveThumbSelections_.append(selectionRect);
    if (!snapCoveThumbnailInFlight_ && !snapCoveThumbnailTimer_->isActive())
    {
        snapCoveThumbnailTimer_->start();
    }
}

void SnapCoveHistoryDialog::snapCoveProcessNextThumbnail()
{
    if (snapCoveThumbnailInFlight_)
    {
        snapCoveThumbnailTimer_->stop();
        return;
    }
    if (snapCoveThumbRecordIds_.isEmpty())
    {
        snapCoveThumbnailTimer_->stop();
        return;
    }
    snapCoveThumbnailTimer_->stop();
    snapCoveThumbnailInFlight_ = true;
    const qint64 recordId = snapCoveThumbRecordIds_.takeFirst();
    const QString imagePath = snapCoveThumbImagePaths_.takeFirst();
    const QString thumbnailPath = snapCoveThumbThumbnailPaths_.takeFirst();
    const QString desktopPath = snapCoveThumbDesktopPaths_.takeFirst();
    const QRect selectionRect = snapCoveThumbSelections_.takeFirst();
    snapCoveGenerateMissingThumbnail(recordId, imagePath, thumbnailPath, desktopPath,
                                     selectionRect);
}

QPixmap SnapCoveHistoryDialog::snapCoveCachedThumbnail(const QString& thumbnailPath) const
{
    QPixmap cached;
    return QPixmapCache::find(thumbnailPath, &cached) ? cached : QPixmap();
}

void SnapCoveHistoryDialog::snapCoveGenerateMissingThumbnail(qint64 recordId,
                                                             const QString& imagePath,
                                                             const QString& thumbnailPath,
                                                             const QString& desktopPath,
                                                             const QRect& selectionRect)
{
    if (!snapCoveList_ || imagePath.isEmpty() || thumbnailPath.isEmpty())
    {
        snapCoveThumbnailInFlight_ = false;
        snapCoveProcessNextThumbnail();
        return;
    }
    const int configured =
        snapCoveConfigValue(snapCoveConfig_, QStringLiteral("snapcove.history.thumbnailSize"), 240)
            .toInt();
    const int thumbnailSize = std::clamp(configured > 0 ? configured : 240, 64, 1024);
    QPointer<SnapCoveHistoryDialog> receiver(this);
    (void)QtConcurrent::run(
        [receiver, recordId, imagePath, thumbnailPath, desktopPath, selectionRect, thumbnailSize]()
        {
            QImage thumbnail;
            if (QFileInfo::exists(thumbnailPath))
            {
                thumbnail = QImage(thumbnailPath);
            }
            bool writeAttempted = false;
            bool saved = false;
            if (thumbnail.isNull())
            {
                if (!desktopPath.isEmpty() && !selectionRect.isEmpty())
                {
                    const QImage desktopImage(desktopPath);
                    if (!desktopImage.isNull())
                    {
                        thumbnail = snapCoveComposeDesktopHistoryPreview(
                            desktopImage, selectionRect, QSize(thumbnailSize, thumbnailSize));
                    }
                }
                if (thumbnail.isNull())
                {
                    const QImage image(imagePath);
                    if (!image.isNull())
                    {
                        thumbnail = image.scaled(QSize(thumbnailSize, thumbnailSize),
                                                 Qt::KeepAspectRatio, Qt::SmoothTransformation);
                    }
                }
                if (!thumbnail.isNull())
                {
                    writeAttempted = true;
                    saved = thumbnail.save(thumbnailPath, "PNG");
                }
            }
            QMetaObject::invokeMethod(
                qApp,
                [receiver, recordId, thumbnailPath, thumbnail, saved, writeAttempted]()
                {
                    if (receiver.isNull())
                    {
                        return;
                    }
                    if (writeAttempted && !saved && !thumbnail.isNull())
                    {
                        SNAPCOVE_LOG_WARN(
                            logcategory::Ui,
                            QStringLiteral("历史缩略图写盘失败: %1").arg(thumbnailPath));
                        receiver->snapCoveThumbSaveFailed_.insert(thumbnailPath);
                    }
                    if (!thumbnail.isNull() && receiver->snapCoveList_ != nullptr)
                    {
                        const QPixmap pixmap = QPixmap::fromImage(thumbnail);
                        QPixmapCache::insert(thumbnailPath, pixmap);
                        for (int index = 0; index < receiver->snapCoveList_->count(); ++index)
                        {
                            QListWidgetItem* item = receiver->snapCoveList_->item(index);
                            if (item && item->data(Qt::UserRole).toLongLong() == recordId)
                            {
                                item->setIcon(QIcon(pixmap));
                                break;
                            }
                        }
                    }
                    if (receiver->snapCoveThumbnailTimer_ != nullptr)
                    {
                        receiver->snapCoveThumbnailInFlight_ = false;
                        receiver->snapCoveProcessNextThumbnail();
                    }
                },
                Qt::QueuedConnection);
        });
}

}
