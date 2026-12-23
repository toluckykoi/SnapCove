// @Author      ：幸运锦鲤
// @Time        : 2026-12-02
// @version     : C++
// @Update time : 2026-12-23
// @Description : 异步复制与历史写入辅助实现

#include <snapcove/SnapCoveAsyncCopy.h>

#include <snapcove/SnapCoveCopyFile.h>
#include <snapcove/SnapCoveFileNaming.h>
#include <snapcove/SnapCoveHistoryServiceInterface.h>
#include <snapcove/SnapCoveLog.h>
#include <snapcove/SnapCoveOutputServiceInterface.h>
#include <snapcove/SnapCoveOutputSettings.h>

#include <QApplication>
#include <QBuffer>
#include <QClipboard>
#include <QCoreApplication>
#include <QDateTime>
#include <QDesktopServices>
#include <QDir>
#include <QElapsedTimer>
#include <QFileInfo>
#include <QMimeData>
#include <QMutex>
#include <QMutexLocker>
#include <QSaveFile>
#include <QThreadPool>
#include <QUrl>
#include <QWaitCondition>

#include <QtConcurrent/QtConcurrentRun>

#include <algorithm>
#include <atomic>
#include <memory>

namespace snapcove
{

namespace
{

struct SnapCoveAsyncCopyResult
{
    QByteArray png;
    QString copyFilePath;
    QString copyError;
    QString historyError;
    QString autoSavePath;
    QString autoSaveError;
    qint64 encodeMs = 0;
    qint64 historyMs = 0;
    qint64 autoSaveMs = 0;
    qint64 backgroundMs = 0;
};

QMutex snapCoveAsyncCopyMutex;
QWaitCondition snapCoveAsyncCopyIdle;
int snapCoveAsyncCopyActive = 0;
std::atomic_bool snapCoveAsyncCopyShuttingDown{false};

class SnapCoveAsyncCopyActiveGuard
{
  public:
    SnapCoveAsyncCopyActiveGuard()
    {
        QMutexLocker locker(&snapCoveAsyncCopyMutex);
        ++snapCoveAsyncCopyActive;
    }

    ~SnapCoveAsyncCopyActiveGuard()
    {
        QMutexLocker locker(&snapCoveAsyncCopyMutex);
        --snapCoveAsyncCopyActive;
        if (snapCoveAsyncCopyActive <= 0)
        {
            snapCoveAsyncCopyIdle.wakeAll();
        }
    }
};

QThreadPool& snapCoveAsyncCopyPool()
{
    static QThreadPool pool;
    pool.setMaxThreadCount(1);
    return pool;
}

QString snapCoveNormalizedImageFormat(QString format)
{
    format = format.trimmed().toLower();
    if (format.isEmpty())
    {
        return QStringLiteral("png");
    }
    if (format == QStringLiteral("jpg"))
    {
        return QStringLiteral("jpeg");
    }
    return format;
}

bool snapCoveWriteAutoSaveImage(const SnapCoveAsyncCopyRequest& request, const QString& path,
                                QString* error)
{
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly))
    {
        if (error)
        {
            *error = QStringLiteral("无法创建文件: %1").arg(path);
        }
        return false;
    }
    const QByteArray format = snapCoveNormalizedImageFormat(request.autoSaveFormat).toLatin1();
    if (!request.image.save(&file, format.constData(), request.autoSaveQuality))
    {
        file.cancelWriting();
        if (error)
        {
            *error = QStringLiteral("无法写入图像: %1").arg(path);
        }
        return false;
    }
    if (!file.commit())
    {
        if (error)
        {
            *error = QStringLiteral("无法提交文件: %1").arg(path);
        }
        return false;
    }
    return true;
}

SnapCoveAsyncCopyResult snapCoveRunAsyncCopy(const SnapCoveAsyncCopyRequest& request,
                                             SnapCoveHistoryServiceInterface* history)
{
    SnapCoveAsyncCopyResult result;
    QElapsedTimer totalTimer;
    totalTimer.start();

    QElapsedTimer timer;
    timer.start();
    QBuffer buffer(&result.png);
    if (!buffer.open(QIODevice::WriteOnly) || !request.image.save(&buffer, "PNG"))
    {
        result.png.clear();
        result.copyError = QStringLiteral("PNG 编码失败");
    }
    result.encodeMs = timer.elapsed();

    SnapCoveCopyFileResult copyFile;
    if (snapCoveWriteCopyImageFile(request.image, result.png, request.copyAsFileFormat,
                                   request.copyAsFileQuality, &copyFile))
    {
        result.copyFilePath = copyFile.filePath;
    }
    else if (!copyFile.error.isEmpty())
    {
        SNAPCOVE_LOG_WARN(logcategory::Output, copyFile.error);
    }

    if (request.addToHistory && history)
    {
        timer.restart();
        QString historyError;
        if (request.historyRecordId > 0)
        {
            if (!history->updateRecord(request.historyRecordId, request.historyImage,
                                       request.annotationJson, &historyError))
            {
                result.historyError = historyError;
            }
        }
        else
        {
            const qint64 id = history->addRecord(
                request.historyImage,
                request.sourceId.isEmpty() ? QStringLiteral("history") : request.sourceId,
                request.annotationJson, request.historySnapshot, &historyError);
            if (id == 0 && !historyError.isEmpty())
            {
                result.historyError = historyError;
            }
        }
        result.historyMs = timer.elapsed();
    }

    if (request.autoSave)
    {
        timer.restart();
        SnapCoveFileNameContext context;
        context.timestamp = QDateTime::currentDateTime();
        context.sourceId = request.sourceId;
        context.width = request.image.width();
        context.height = request.image.height();

        QString pathError;
        const QString path =
            snapCoveResolveOutputPath(request.autoSaveDirectory, request.autoSaveFilenameTemplate,
                                      snapCoveNormalizedImageFormat(request.autoSaveFormat),
                                      request.autoSaveConflictPolicy, context, &pathError);
        if (path.isEmpty())
        {
            result.autoSaveError =
                pathError.isEmpty() ? QStringLiteral("无法生成保存路径") : pathError;
        }
        else
        {
            QString saveError;
            if (snapCoveWriteAutoSaveImage(request, path, &saveError))
            {
                result.autoSavePath = path;
            }
            else
            {
                result.autoSaveError = saveError;
            }
        }
        result.autoSaveMs = timer.elapsed();
    }

    result.backgroundMs = totalTimer.elapsed();
    return result;
}

void snapCoveFinishAsyncCopy(const SnapCoveAsyncCopyRequest& request,
                             const SnapCoveAsyncCopyResult& result,
                             SnapCoveOutputServiceInterface* output)
{
    if (snapCoveAsyncCopyShuttingDown.load())
    {
        return;
    }
    QElapsedTimer clipboardTimer;
    clipboardTimer.start();
    QString clipboardError = result.copyError;
    bool copied = false;

    QClipboard* clipboard = QApplication::clipboard();
    if (!result.png.isEmpty() && clipboard)
    {
        auto* mime = new QMimeData();
        mime->setImageData(request.image);
        mime->setData(QStringLiteral("image/png"), result.png);
        if (!result.copyFilePath.isEmpty())
        {
            mime->setUrls({QUrl::fromLocalFile(result.copyFilePath)});
        }
        clipboard->setMimeData(mime, QClipboard::Clipboard);
        const QMimeData* verification = clipboard->mimeData(QClipboard::Clipboard);
        copied = verification && verification->hasImage();
        if (!copied)
        {
            clipboardError = QStringLiteral("剪贴板写入失败，请重试");
        }
    }
    else if (output)
    {
        copied = output->copyImage(request.image, &clipboardError);
    }
    const qint64 clipboardMs = clipboardTimer.elapsed();

    QString failure;
    if (!copied)
    {
        if (clipboardError.isEmpty())
        {
            clipboardError = QStringLiteral("剪贴板不可用");
        }
        SNAPCOVE_LOG_ERROR(logcategory::Output,
                           QStringLiteral("复制并关闭: 复制失败: %1").arg(clipboardError));
        failure = request.copyFailurePrefix + clipboardError;
    }
    if (!result.historyError.isEmpty())
    {
        SNAPCOVE_LOG_WARN(logcategory::Storage,
                          QStringLiteral("复制并关闭: 历史写入失败: %1").arg(result.historyError));
        if (failure.isEmpty())
        {
            failure = request.historyFailurePrefix + result.historyError;
        }
    }
    if (!result.autoSaveError.isEmpty())
    {
        SNAPCOVE_LOG_WARN(logcategory::Output,
                          QStringLiteral("复制并关闭: 自动保存失败: %1").arg(result.autoSaveError));
        if (failure.isEmpty())
        {
            failure = request.autoSaveFailurePrefix + result.autoSaveError;
        }
    }
    if (!result.autoSavePath.isEmpty())
    {
        SNAPCOVE_LOG_INFO(logcategory::Output,
                          QStringLiteral("复制并关闭: 自动保存完成: %1").arg(result.autoSavePath));
    }

    if (output)
    {
        if (!failure.isEmpty())
        {
            output->showToast(failure, 4000);
        }
        else if (copied && !request.successMessage.isEmpty())
        {
            output->showToast(request.successMessage);
        }
    }

    if (request.openFolderAfterSave && !result.autoSavePath.isEmpty())
    {
        QDesktopServices::openUrl(
            QUrl::fromLocalFile(QFileInfo(result.autoSavePath).absolutePath()));
    }

    SNAPCOVE_LOG_INFO(logcategory::Output,
                      QStringLiteral("复制并关闭计时: clickToHide=%1ms render=%2ms encode=%3ms "
                                     "clipboard=%4ms history=%5ms autosave=%6ms background=%7ms")
                          .arg(request.clickToHideMs)
                          .arg(request.renderMs)
                          .arg(result.encodeMs)
                          .arg(clipboardMs)
                          .arg(result.historyMs)
                          .arg(result.autoSaveMs)
                          .arg(result.backgroundMs));
}

}

void snapCoveStartAsyncHistoryWrite(SnapCoveHistoryServiceInterface* history, qint64 recordId,
                                    const QImage& image, const QString& sourceId,
                                    const QString& annotationJson,
                                    const SnapCoveHistorySnapshot& snapshot)
{
    if (snapCoveAsyncCopyShuttingDown.load() || !history || image.isNull())
    {
        return;
    }
    auto guard = std::make_shared<SnapCoveAsyncCopyActiveGuard>();
    QThreadPool* pool = &snapCoveAsyncCopyPool();
    (void)QtConcurrent::run(
        pool,
        [history, recordId, image, sourceId, annotationJson, snapshot, guard]
        {
            if (!snapCoveAsyncCopyShuttingDown.load() && history->isEnabled())
            {
                QString error;
                if (recordId > 0)
                {
                    if (!history->updateRecord(recordId, image, annotationJson, &error) &&
                        !error.isEmpty())
                    {
                        SNAPCOVE_LOG_WARN(logcategory::Storage,
                                          QStringLiteral("后台更新历史失败: %1").arg(error));
                    }
                }
                else
                {
                    const qint64 id = history->addRecord(
                        image, sourceId.isEmpty() ? QStringLiteral("history") : sourceId,
                        annotationJson, snapshot, &error);
                    if (id == 0 && !error.isEmpty())
                    {
                        SNAPCOVE_LOG_WARN(logcategory::Storage,
                                          QStringLiteral("后台写入历史失败: %1").arg(error));
                    }
                }
            }
            Q_UNUSED(guard)
        });
}

void snapCoveStartAsyncCopy(const SnapCoveAsyncCopyRequest& request,
                            SnapCoveHistoryServiceInterface* history,
                            SnapCoveOutputServiceInterface* output)
{
    auto guard = std::make_shared<SnapCoveAsyncCopyActiveGuard>();
    QThreadPool* pool = &snapCoveAsyncCopyPool();
    const auto future = QtConcurrent::run(
        pool,
        [request, history, output, guard]
        {
            const SnapCoveAsyncCopyResult result = snapCoveRunAsyncCopy(request, history);
            Q_UNUSED(guard);
            if (!QCoreApplication::instance())
            {
                return;
            }
            QMetaObject::invokeMethod(
                QCoreApplication::instance(), [request, result, output]
                { snapCoveFinishAsyncCopy(request, result, output); }, Qt::QueuedConnection);
        });
    Q_UNUSED(future)
}

void snapCoveWaitForAsyncCopies(int timeoutMs)
{
    snapCoveAsyncCopyShuttingDown.store(true);
    QMutexLocker locker(&snapCoveAsyncCopyMutex);
    if (snapCoveAsyncCopyActive <= 0)
    {
        return;
    }
    snapCoveAsyncCopyIdle.wait(&snapCoveAsyncCopyMutex,
                               static_cast<unsigned long>(std::max(0, timeoutMs)));
}

}
