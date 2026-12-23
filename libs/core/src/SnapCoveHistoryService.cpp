// @Author      ：幸运锦鲤
// @Time        : 2026-11-12
// @version     : C++
// @Update time : 2026-12-23
// @Description : 历史记录服务实现

#include <snapcove/SnapCoveHistoryService.h>

#include <snapcove/SnapCoveHistoryPreview.h>
#include <snapcove/SnapCoveLog.h>

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QImage>
#include <QPair>
#include <QSaveFile>
#include <QSqlDatabase>
#include <QSqlError>
#include <QSqlQuery>
#include <QStringList>
#include <QTemporaryFile>
#include <QThread>
#include <QUuid>
#include <QVector>

#include <algorithm>
#include <utility>

namespace snapcove
{

namespace
{

constexpr int snapCoveHistorySchemaVersion = 3;

QString snapCoveSqlError(const QSqlQuery& query)
{
    return query.lastError().text();
}

QString snapCoveSidecarPath(const QString& imagePath)
{
    return imagePath + QStringLiteral(".snapcove.json");
}

bool snapCoveSaveImageAtomic(const QString& path, const QImage& image)
{
    if (image.isNull() || path.isEmpty())
    {
        return false;
    }
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly))
    {
        return false;
    }
    if (!image.save(&file, "PNG"))
    {
        file.cancelWriting();
        return false;
    }
    return file.commit();
}

}

SnapCoveHistoryService::SnapCoveHistoryService()
    : snapCoveConnectionName_(QStringLiteral("snapcove-history-%1").arg(quintptr(this), 0, 16)),
      snapCoveOwnerThread_(QThread::currentThread())
{
}

SnapCoveHistoryService::~SnapCoveHistoryService()
{
    if (!snapCoveConnectionName_.isEmpty())
    {
        {
            QSqlDatabase database = QSqlDatabase::database(snapCoveConnectionName_, false);
            if (database.isValid())
            {
                database.close();
            }
        }
        QSqlDatabase::removeDatabase(snapCoveConnectionName_);
    }
}

bool SnapCoveHistoryService::initialize(const QString& historyDirectory, QString* error)
{
    std::lock_guard<std::recursive_mutex> locker(snapCoveMutex_);
    if (snapCoveInitialized_)
    {
        return true;
    }
    if (historyDirectory.trimmed().isEmpty())
    {
        if (error)
        {
            *error = QStringLiteral("历史目录为空");
        }
        return false;
    }

    snapCoveHistoryDirectory_ = QDir::cleanPath(historyDirectory);
    snapCoveImageDirectory_ = QDir(snapCoveHistoryDirectory_).filePath(QStringLiteral("images"));
    snapCoveThumbDirectory_ = QDir(snapCoveHistoryDirectory_).filePath(QStringLiteral("thumbs"));

    QDir directory;
    if (!directory.mkpath(snapCoveImageDirectory_) || !directory.mkpath(snapCoveThumbDirectory_))
    {
        if (error)
        {
            *error = QStringLiteral("无法创建历史目录: %1").arg(snapCoveHistoryDirectory_);
        }
        return false;
    }

    if (!snapCoveOpenDatabase(error))
    {
        return false;
    }
    if (!snapCoveCreateSchema(error))
    {
        return false;
    }

    snapCoveRecoverOrphanFiles();

    snapCoveInitialized_ = true;
    SNAPCOVE_LOG_INFO(logcategory::Storage,
                      QStringLiteral("历史数据库已打开: %1").arg(databasePath()));
    return true;
}

void SnapCoveHistoryService::snapCoveRecoverOrphanFiles()
{
    const QStringList directories{snapCoveImageDirectory_, snapCoveThumbDirectory_};
    for (const QString& directoryPath : directories)
    {
        const QDir directory(directoryPath);
        const QFileInfoList backups =
            directory.entryInfoList({QStringLiteral("*.bak")}, QDir::Files);
        for (const QFileInfo& backup : backups)
        {
            const QString target = backup.absoluteFilePath().left(backup.absoluteFilePath().size() -
                                                                  QStringLiteral(".bak").size());
            if (QFileInfo::exists(target))
            {
                QFile::remove(backup.absoluteFilePath());
            }
            else if (QFile::rename(backup.absoluteFilePath(), target))
            {
                SNAPCOVE_LOG_WARN(logcategory::Storage,
                                  QStringLiteral("历史更新中断，已从备份恢复: %1").arg(target));
            }
        }
        const QFileInfoList temporaries =
            directory.entryInfoList({QStringLiteral("*.tmp")}, QDir::Files);
        for (const QFileInfo& temporary : temporaries)
        {
            QFile::remove(temporary.absoluteFilePath());
        }
    }
}

QString SnapCoveHistoryService::databasePath() const
{
    std::lock_guard<std::recursive_mutex> locker(snapCoveMutex_);
    return QDir(snapCoveHistoryDirectory_).filePath(QStringLiteral("history.db"));
}

QString SnapCoveHistoryService::historyDirectory() const
{
    std::lock_guard<std::recursive_mutex> locker(snapCoveMutex_);
    return snapCoveHistoryDirectory_;
}

bool SnapCoveHistoryService::snapCoveOpenDatabase(QString* error)
{
    if (!QSqlDatabase::isDriverAvailable(QStringLiteral("QSQLITE")))
    {
        if (error)
        {
            *error = QStringLiteral("Qt SQLite 驱动不可用（qsqlite 插件未部署）");
        }
        return false;
    }

    QSqlDatabase database =
        QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"), snapCoveConnectionName_);
    database.setDatabaseName(databasePath());
    database.setConnectOptions(QStringLiteral("QSQLITE_BUSY_TIMEOUT=5000"));
    if (!database.open())
    {
        if (error)
        {
            *error = QStringLiteral("无法打开历史数据库: %1").arg(database.lastError().text());
        }
        return false;
    }

    QSqlQuery query(database);
    if (!query.exec(QStringLiteral("PRAGMA journal_mode=WAL")))
    {
        SNAPCOVE_LOG_WARN(
            logcategory::Storage,
            QStringLiteral("PRAGMA journal_mode=WAL 失败: %1").arg(snapCoveSqlError(query)));
    }
    if (!query.exec(QStringLiteral("PRAGMA synchronous=NORMAL")))
    {
        SNAPCOVE_LOG_WARN(
            logcategory::Storage,
            QStringLiteral("PRAGMA synchronous=NORMAL 失败: %1").arg(snapCoveSqlError(query)));
    }
    if (!query.exec(QStringLiteral("PRAGMA busy_timeout=5000")))
    {
        SNAPCOVE_LOG_WARN(
            logcategory::Storage,
            QStringLiteral("PRAGMA busy_timeout 失败: %1").arg(snapCoveSqlError(query)));
    }
    if (!query.exec(QStringLiteral("PRAGMA foreign_keys=ON")))
    {
        SNAPCOVE_LOG_WARN(
            logcategory::Storage,
            QStringLiteral("PRAGMA foreign_keys=ON 失败: %1").arg(snapCoveSqlError(query)));
    }
    return true;
}

QSqlDatabase SnapCoveHistoryService::snapCoveDatabaseForCurrentThread() const
{
    if (!snapCoveOwnerThread_ || QThread::currentThread() == snapCoveOwnerThread_)
    {
        return QSqlDatabase::database(snapCoveConnectionName_, false);
    }

    const QString connectionName = QStringLiteral("%1-worker-%2")
                                       .arg(snapCoveConnectionName_)
                                       .arg(quintptr(QThread::currentThreadId()), 0, 16);
    QSqlDatabase database = QSqlDatabase::database(connectionName, false);
    if (database.isValid())
    {
        return database;
    }

    database = QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"), connectionName);
    database.setDatabaseName(databasePath());
    database.setConnectOptions(QStringLiteral("QSQLITE_BUSY_TIMEOUT=5000"));
    if (!database.open())
    {
        SNAPCOVE_LOG_WARN(
            logcategory::Storage,
            QStringLiteral("后台历史数据库连接失败: %1").arg(database.lastError().text()));
        return database;
    }

    QSqlQuery query(database);
    query.exec(QStringLiteral("PRAGMA journal_mode=WAL"));
    query.exec(QStringLiteral("PRAGMA synchronous=NORMAL"));
    query.exec(QStringLiteral("PRAGMA busy_timeout=5000"));
    query.exec(QStringLiteral("PRAGMA foreign_keys=ON"));
    return database;
}

bool SnapCoveHistoryService::snapCoveCreateSchema(QString* error)
{
    QSqlDatabase database = snapCoveDatabaseForCurrentThread();
    if (!database.isValid())
    {
        if (error)
        {
            *error = QStringLiteral("历史数据库连接不可用");
        }
        return false;
    }

    QSqlQuery query(database);
    const QString createTable = QStringLiteral("CREATE TABLE IF NOT EXISTS shots ("
                                               " id INTEGER PRIMARY KEY AUTOINCREMENT,"
                                               " image_path TEXT NOT NULL,"
                                               " thumb_path TEXT NOT NULL,"
                                               " source_id TEXT NOT NULL DEFAULT '',"
                                               " width INTEGER NOT NULL DEFAULT 0,"
                                               " height INTEGER NOT NULL DEFAULT 0,"
                                               " created_at INTEGER NOT NULL,"
                                               " has_annotation INTEGER NOT NULL DEFAULT 0,"
                                               " desktop_path TEXT NOT NULL DEFAULT '',"
                                               " selection_x INTEGER NOT NULL DEFAULT 0,"
                                               " selection_y INTEGER NOT NULL DEFAULT 0,"
                                               " selection_w INTEGER NOT NULL DEFAULT 0,"
                                               " selection_h INTEGER NOT NULL DEFAULT 0,"
                                               " desktop_origin_x INTEGER NOT NULL DEFAULT 0,"
                                               " desktop_origin_y INTEGER NOT NULL DEFAULT 0)");
    if (!query.exec(createTable))
    {
        if (error)
        {
            *error = QStringLiteral("创建历史表失败: %1").arg(snapCoveSqlError(query));
        }
        return false;
    }
    if (!query.exec(QStringLiteral("CREATE INDEX IF NOT EXISTS idx_shots_created"
                                   " ON shots(created_at DESC, id DESC)")))
    {
        if (error)
        {
            *error = QStringLiteral("创建历史索引失败: %1").arg(snapCoveSqlError(query));
        }
        return false;
    }

    QStringList columns;
    QSqlQuery infoQuery(database);
    if (infoQuery.exec(QStringLiteral("PRAGMA table_info(shots)")))
    {
        while (infoQuery.next())
        {
            columns.append(infoQuery.value(1).toString());
        }
    }
    const QVector<QPair<QString, QString>> migrations{
        {QStringLiteral("desktop_path"),
         QStringLiteral("ALTER TABLE shots ADD COLUMN desktop_path TEXT NOT NULL"
                        " DEFAULT ''")},
        {QStringLiteral("selection_x"),
         QStringLiteral("ALTER TABLE shots ADD COLUMN selection_x INTEGER NOT NULL"
                        " DEFAULT 0")},
        {QStringLiteral("selection_y"),
         QStringLiteral("ALTER TABLE shots ADD COLUMN selection_y INTEGER NOT NULL"
                        " DEFAULT 0")},
        {QStringLiteral("selection_w"),
         QStringLiteral("ALTER TABLE shots ADD COLUMN selection_w INTEGER NOT NULL"
                        " DEFAULT 0")},
        {QStringLiteral("selection_h"),
         QStringLiteral("ALTER TABLE shots ADD COLUMN selection_h INTEGER NOT NULL"
                        " DEFAULT 0")},
        {QStringLiteral("desktop_origin_x"),
         QStringLiteral("ALTER TABLE shots ADD COLUMN desktop_origin_x INTEGER NOT NULL"
                        " DEFAULT 0")},
        {QStringLiteral("desktop_origin_y"),
         QStringLiteral("ALTER TABLE shots ADD COLUMN desktop_origin_y INTEGER NOT NULL"
                        " DEFAULT 0")}};
    for (const QPair<QString, QString>& migration : migrations)
    {
        if (columns.contains(migration.first))
        {
            continue;
        }
        QSqlQuery alter(database);
        if (!alter.exec(migration.second))
        {
            if (error)
            {
                *error = QStringLiteral("升级历史表结构失败(%1): %2")
                             .arg(migration.first, snapCoveSqlError(alter));
            }
            return false;
        }
        SNAPCOVE_LOG_INFO(logcategory::Storage,
                          QStringLiteral("历史表已补充列: %1").arg(migration.first));
    }

    QSqlQuery versionQuery(database);
    if (versionQuery.exec(QStringLiteral("PRAGMA user_version")) && versionQuery.next())
    {
        const int version = versionQuery.value(0).toInt();
        if (version < snapCoveHistorySchemaVersion)
        {
            QSqlQuery setVersion(database);
            setVersion.exec(
                QStringLiteral("PRAGMA user_version=%1").arg(snapCoveHistorySchemaVersion));
        }
        else if (version > snapCoveHistorySchemaVersion)
        {
            SNAPCOVE_LOG_WARN(logcategory::Storage,
                              QStringLiteral("历史数据库版本 %1 高于程序支持版本 %2")
                                  .arg(version)
                                  .arg(snapCoveHistorySchemaVersion));
        }
    }
    return true;
}

bool SnapCoveHistoryService::isEnabled() const
{
    std::lock_guard<std::recursive_mutex> locker(snapCoveMutex_);
    return snapCoveEnabled_;
}

void SnapCoveHistoryService::setEnabled(bool enabled)
{
    std::lock_guard<std::recursive_mutex> locker(snapCoveMutex_);
    snapCoveEnabled_ = enabled;
}

void SnapCoveHistoryService::setMaxEntries(int maxEntries)
{
    std::lock_guard<std::recursive_mutex> locker(snapCoveMutex_);
    snapCoveMaxEntries_ = std::max(0, maxEntries);
}

int SnapCoveHistoryService::maxEntries() const
{
    std::lock_guard<std::recursive_mutex> locker(snapCoveMutex_);
    return snapCoveMaxEntries_;
}

void SnapCoveHistoryService::setThumbnailSize(int size)
{
    std::lock_guard<std::recursive_mutex> locker(snapCoveMutex_);
    snapCoveThumbnailSize_ = std::clamp(size, 64, 1024);
}

int SnapCoveHistoryService::thumbnailSize() const
{
    std::lock_guard<std::recursive_mutex> locker(snapCoveMutex_);
    return snapCoveThumbnailSize_;
}

void SnapCoveHistoryService::setAnnotationEnabled(bool enabled)
{
    std::lock_guard<std::recursive_mutex> locker(snapCoveMutex_);
    snapCoveAnnotationEnabled_ = enabled;
}

bool SnapCoveHistoryService::isAnnotationEnabled() const
{
    std::lock_guard<std::recursive_mutex> locker(snapCoveMutex_);
    return snapCoveAnnotationEnabled_;
}

QString SnapCoveHistoryService::snapCoveNewBaseName() const
{
    const QString timestamp =
        QDateTime::currentDateTime().toString(QStringLiteral("yyyyMMdd_HHmmss_zzz"));
    const QString suffix = QUuid::createUuid().toString(QUuid::WithoutBraces).left(8);
    return QStringLiteral("%1_%2_%3")
        .arg(timestamp, suffix)
        .arg(snapCoveSequence_.fetch_add(1) + 1);
}

bool SnapCoveHistoryService::snapCoveWriteImage(const QString& path, const QImage& image) const
{
    return snapCoveSaveImageAtomic(path, image);
}

bool SnapCoveHistoryService::snapCoveWriteThumbnail(const QString& path, const QImage& image) const
{
    if (image.isNull())
    {
        return false;
    }
    const QImage thumbnail = image.scaled(QSize(snapCoveThumbnailSize_, snapCoveThumbnailSize_),
                                          Qt::KeepAspectRatio, Qt::SmoothTransformation);
    return snapCoveSaveImageAtomic(path, thumbnail);
}

bool SnapCoveHistoryService::snapCoveWriteDesktopThumbnail(const QString& path,
                                                           const QImage& desktopImage,
                                                           const QRect& selectionRect) const
{
    if (desktopImage.isNull())
    {
        return false;
    }
    const QImage thumbnail = snapCoveComposeDesktopHistoryPreview(
        desktopImage, selectionRect, QSize(snapCoveThumbnailSize_, snapCoveThumbnailSize_));
    return snapCoveSaveImageAtomic(path, thumbnail);
}

bool SnapCoveHistoryService::snapCoveWriteAnnotation(const QString& imagePath,
                                                     const QString& annotationJson,
                                                     QString* error) const
{
    if (!snapCoveAnnotationEnabled_)
    {
        return true;
    }
    const QString sidecar = snapCoveSidecarPath(imagePath);
    if (annotationJson.trimmed().isEmpty())
    {
        if (QFile::exists(sidecar) && !QFile::remove(sidecar))
        {
            if (error)
            {
                *error = QStringLiteral("无法删除历史标注文件: %1").arg(sidecar);
            }
            return false;
        }
        return true;
    }

    QSaveFile file(sidecar);
    if (!file.open(QIODevice::WriteOnly))
    {
        if (error)
        {
            *error = QStringLiteral("无法写入历史标注文件: %1").arg(sidecar);
        }
        return false;
    }
    const QByteArray payload = annotationJson.toUtf8();
    if (file.write(payload) != payload.size() || !file.commit())
    {
        file.cancelWriting();
        if (error)
        {
            *error = QStringLiteral("写入历史标注失败: %1").arg(sidecar);
        }
        return false;
    }
    return true;
}

bool SnapCoveHistoryService::snapCoveRemoveRecordFiles(const QString& imagePath,
                                                       const QString& thumbPath,
                                                       const QString& desktopPath) const
{
    bool ok = true;
    const QStringList paths{imagePath, thumbPath, desktopPath, snapCoveSidecarPath(imagePath)};
    for (const QString& path : paths)
    {
        if (path.isEmpty() || !QFileInfo::exists(path))
        {
            continue;
        }
        if (!QFile::remove(path))
        {
            ok = false;
            SNAPCOVE_LOG_WARN(logcategory::Storage,
                              QStringLiteral("删除历史文件失败: %1").arg(path));
        }
    }
    return ok;
}

qint64 SnapCoveHistoryService::addRecord(const QImage& image, const QString& sourceId,
                                         const QString& annotationJson, QString* error)
{
    return addRecord(image, sourceId, annotationJson, SnapCoveHistorySnapshot(), error);
}

qint64 SnapCoveHistoryService::addRecord(const QImage& image, const QString& sourceId,
                                         const QString& annotationJson,
                                         const SnapCoveHistorySnapshot& snapshot, QString* error)
{
    std::lock_guard<std::recursive_mutex> locker(snapCoveMutex_);
    if (!snapCoveInitialized_)
    {
        if (error)
        {
            *error = QStringLiteral("历史服务未初始化");
        }
        return 0;
    }
    if (!snapCoveEnabled_)
    {
        return 0;
    }
    if (image.isNull())
    {
        if (error)
        {
            *error = QStringLiteral("图像为空，无法写入历史");
        }
        return 0;
    }

    const QString baseName = snapCoveNewBaseName();
    const QString imagePath =
        QDir(snapCoveImageDirectory_).filePath(baseName + QStringLiteral(".png"));
    const QString thumbPath =
        QDir(snapCoveThumbDirectory_).filePath(baseName + QStringLiteral(".png"));

    QRect desktopSelection;
    QPoint desktopOrigin;
    QString desktopPath;
    if (snapshot.isValid())
    {
        desktopOrigin = snapshot.desktopOrigin;
        desktopSelection = snapshot.selectionRect.normalized().intersected(
            QRect(QPoint(0, 0), snapshot.desktopImage.size()));
        if (desktopSelection.isEmpty())
        {
            desktopSelection = QRect();
        }
        else
        {
            const QString candidate =
                QDir(snapCoveImageDirectory_).filePath(baseName + QStringLiteral("_desktop.png"));
            if (snapCoveWriteImage(candidate, snapshot.desktopImage))
            {
                desktopPath = candidate;
            }
            else
            {
                desktopSelection = QRect();
                SNAPCOVE_LOG_WARN(
                    logcategory::Storage,
                    QStringLiteral("整屏底图写入失败，历史记录降级为裁剪图: %1").arg(candidate));
            }
        }
    }

    const bool hasDesktop = !desktopPath.isEmpty() && !desktopSelection.isEmpty();
    const bool thumbnailWritten =
        hasDesktop
            ? snapCoveWriteDesktopThumbnail(thumbPath, snapshot.desktopImage, desktopSelection)
            : snapCoveWriteThumbnail(thumbPath, image);
    if (!snapCoveWriteImage(imagePath, image) || !thumbnailWritten)
    {
        snapCoveRemoveRecordFiles(imagePath, thumbPath, desktopPath);
        if (error)
        {
            *error = QStringLiteral("无法保存历史图片: %1").arg(imagePath);
        }
        return 0;
    }
    if (!snapCoveWriteAnnotation(imagePath, annotationJson, error))
    {
        snapCoveRemoveRecordFiles(imagePath, thumbPath, desktopPath);
        return 0;
    }

    QSqlDatabase database = snapCoveDatabaseForCurrentThread();
    QSqlQuery query(database);
    query.prepare(
        QStringLiteral("INSERT INTO shots (image_path, thumb_path, source_id, width, height,"
                       " created_at, has_annotation, desktop_path, selection_x, selection_y,"
                       " selection_w, selection_h, desktop_origin_x, desktop_origin_y)"
                       " VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?)"));
    query.addBindValue(imagePath);
    query.addBindValue(thumbPath);
    query.addBindValue(sourceId.left(64));
    query.addBindValue(image.width());
    query.addBindValue(image.height());
    query.addBindValue(QDateTime::currentMSecsSinceEpoch());
    query.addBindValue(annotationJson.trimmed().isEmpty() ? 0 : 1);
    query.addBindValue(hasDesktop ? desktopPath : QStringLiteral(""));
    query.addBindValue(hasDesktop ? desktopSelection.x() : 0);
    query.addBindValue(hasDesktop ? desktopSelection.y() : 0);
    query.addBindValue(hasDesktop ? desktopSelection.width() : 0);
    query.addBindValue(hasDesktop ? desktopSelection.height() : 0);
    query.addBindValue(hasDesktop ? desktopOrigin.x() : 0);
    query.addBindValue(hasDesktop ? desktopOrigin.y() : 0);
    if (!query.exec())
    {
        snapCoveRemoveRecordFiles(imagePath, thumbPath, desktopPath);
        if (error)
        {
            *error = QStringLiteral("写入历史记录失败: %1").arg(snapCoveSqlError(query));
        }
        return 0;
    }

    const qint64 id = query.lastInsertId().toLongLong();
    SNAPCOVE_LOG_INFO(logcategory::Storage, QStringLiteral("历史记录已添加 id=%1 %2x%3 source=%4")
                                                .arg(id)
                                                .arg(image.width())
                                                .arg(image.height())
                                                .arg(sourceId));

    if (snapCoveMaxEntries_ > 0)
    {
        QString pruneError;
        const int removed = prune(snapCoveMaxEntries_, &pruneError);
        if (!pruneError.isEmpty())
        {
            SNAPCOVE_LOG_WARN(logcategory::Storage,
                              QStringLiteral("历史自动清理失败: %1").arg(pruneError));
        }
        else if (removed > 0)
        {
            SNAPCOVE_LOG_INFO(logcategory::Storage, QStringLiteral("历史自动清理 %1 条（上限 %2）")
                                                        .arg(removed)
                                                        .arg(snapCoveMaxEntries_));
        }
    }
    return id;
}

bool SnapCoveHistoryService::updateRecord(qint64 id, const QImage& image,
                                          const QString& annotationJson, QString* error)
{
    std::lock_guard<std::recursive_mutex> locker(snapCoveMutex_);
    if (!snapCoveInitialized_ || id <= 0 || image.isNull())
    {
        if (error)
        {
            *error = QStringLiteral("历史记录参数无效");
        }
        return false;
    }

    QSqlDatabase database = snapCoveDatabaseForCurrentThread();
    QSqlQuery select(database);
    select.prepare(
        QStringLiteral("SELECT image_path, thumb_path, desktop_path, selection_x, selection_y,"
                       " selection_w, selection_h FROM shots WHERE id = ?"));
    select.addBindValue(id);
    if (!select.exec() || !select.next())
    {
        if (error)
        {
            *error = QStringLiteral("历史记录不存在: %1").arg(id);
        }
        return false;
    }
    const QString imagePath = select.value(0).toString();
    const QString thumbPath = select.value(1).toString();
    const QString desktopPath = select.value(2).toString();
    const QRect desktopSelection(select.value(3).toInt(), select.value(4).toInt(),
                                 select.value(5).toInt(), select.value(6).toInt());

    const QString tempImagePath = imagePath + QStringLiteral(".tmp");
    if (!snapCoveWriteImage(tempImagePath, image))
    {
        if (error)
        {
            *error = QStringLiteral("无法写入历史图片: %1").arg(tempImagePath);
        }
        return false;
    }
    const bool hasDesktopThumb = !desktopPath.isEmpty() && !desktopSelection.isEmpty();
    const bool rewriteThumb = !hasDesktopThumb || !QFileInfo::exists(thumbPath);
    QImage desktopImage;
    const QString tempThumbPath = thumbPath + QStringLiteral(".tmp");
    if (rewriteThumb)
    {
        if (hasDesktopThumb)
        {
            desktopImage = QImage(desktopPath);
        }
        const bool thumbnailWritten =
            desktopImage.isNull()
                ? snapCoveWriteThumbnail(tempThumbPath, image)
                : snapCoveWriteDesktopThumbnail(tempThumbPath, desktopImage, desktopSelection);
        if (!thumbnailWritten)
        {
            QFile::remove(tempImagePath);
            if (error)
            {
                *error = QStringLiteral("无法写入历史缩略图: %1").arg(tempThumbPath);
            }
            return false;
        }
    }

    const QString backupImagePath = imagePath + QStringLiteral(".bak");
    const QString backupThumbPath = thumbPath + QStringLiteral(".bak");
    QFile::remove(backupImagePath);
    QFile::remove(backupThumbPath);
    bool renamedOld = true;
    if (QFileInfo::exists(imagePath))
    {
        renamedOld = QFile::rename(imagePath, backupImagePath);
    }
    bool renamedOldThumb = true;
    if (rewriteThumb && QFileInfo::exists(thumbPath))
    {
        renamedOldThumb = QFile::rename(thumbPath, backupThumbPath);
    }
    if (!renamedOld || !renamedOldThumb)
    {
        QFile::remove(tempImagePath);
        QFile::remove(tempThumbPath);
        if (renamedOld)
        {
            QFile::rename(backupImagePath, imagePath);
        }
        if (renamedOldThumb)
        {
            QFile::rename(backupThumbPath, thumbPath);
        }
        if (error)
        {
            *error = QStringLiteral("备份旧历史图片失败: %1").arg(imagePath);
        }
        return false;
    }
    const bool imageSwapOk = QFile::rename(tempImagePath, imagePath);
    const bool thumbSwapOk = !rewriteThumb || QFile::rename(tempThumbPath, thumbPath);
    if (!imageSwapOk || !thumbSwapOk)
    {
        QFile::remove(imagePath);
        if (QFileInfo::exists(backupImagePath))
        {
            QFile::rename(backupImagePath, imagePath);
        }
        if (rewriteThumb)
        {
            QFile::remove(thumbPath);
            if (QFileInfo::exists(backupThumbPath))
            {
                QFile::rename(backupThumbPath, thumbPath);
            }
        }
        QFile::remove(tempImagePath);
        QFile::remove(tempThumbPath);
        if (error)
        {
            *error = QStringLiteral("替换历史图片失败: %1").arg(imagePath);
        }
        return false;
    }

    const QString sidecarPath = snapCoveSidecarPath(imagePath);
    QByteArray previousSidecar;
    bool hadPreviousSidecar = false;
    if (snapCoveAnnotationEnabled_ && QFileInfo::exists(sidecarPath))
    {
        QFile sidecar(sidecarPath);
        if (!sidecar.open(QIODevice::ReadOnly))
        {
            QFile::remove(imagePath);
            QFile::rename(backupImagePath, imagePath);
            if (rewriteThumb)
            {
                QFile::remove(thumbPath);
                QFile::rename(backupThumbPath, thumbPath);
            }
            if (error)
            {
                *error = QStringLiteral("无法读取旧标注文件: %1").arg(sidecarPath);
            }
            return false;
        }
        previousSidecar = sidecar.readAll();
        hadPreviousSidecar = true;
    }

    const auto restoreSidecar = [&]
    {
        if (!snapCoveAnnotationEnabled_)
        {
            return;
        }
        if (!hadPreviousSidecar)
        {
            QFile::remove(sidecarPath);
            return;
        }
        QSaveFile sidecar(sidecarPath);
        if (sidecar.open(QIODevice::WriteOnly) &&
            sidecar.write(previousSidecar) == previousSidecar.size())
        {
            sidecar.commit();
        }
        else
        {
            sidecar.cancelWriting();
            SNAPCOVE_LOG_WARN(logcategory::Storage,
                              QStringLiteral("回滚历史标注文件失败: %1").arg(sidecarPath));
        }
    };
    const auto rollbackFiles = [&]
    {
        QFile::remove(imagePath);
        if (QFileInfo::exists(backupImagePath))
        {
            QFile::rename(backupImagePath, imagePath);
        }
        if (rewriteThumb)
        {
            QFile::remove(thumbPath);
            if (QFileInfo::exists(backupThumbPath))
            {
                QFile::rename(backupThumbPath, thumbPath);
            }
        }
    };

    if (!snapCoveWriteAnnotation(imagePath, annotationJson, error))
    {
        rollbackFiles();
        return false;
    }

    QSqlQuery update(database);
    update.prepare(
        QStringLiteral("UPDATE shots SET width = ?, height = ?, has_annotation = ? WHERE id = ?"));
    update.addBindValue(image.width());
    update.addBindValue(image.height());
    update.addBindValue(annotationJson.trimmed().isEmpty() ? 0 : 1);
    update.addBindValue(id);
    if (!update.exec())
    {
        rollbackFiles();
        restoreSidecar();
        if (error)
        {
            *error = QStringLiteral("更新历史记录失败: %1").arg(snapCoveSqlError(update));
        }
        return false;
    }

    QFile::remove(backupImagePath);
    if (rewriteThumb)
    {
        QFile::remove(backupThumbPath);
    }
    return true;
}

SnapCoveHistoryRecord SnapCoveHistoryService::snapCoveReadRecord(const QSqlQuery& query) const
{
    SnapCoveHistoryRecord record;
    record.id = query.value(0).toLongLong();
    record.imagePath = query.value(1).toString();
    record.thumbnailPath = query.value(2).toString();
    record.sourceId = query.value(3).toString();
    record.imageSize = QSize(query.value(4).toInt(), query.value(5).toInt());
    record.createdAt = QDateTime::fromMSecsSinceEpoch(query.value(6).toLongLong());
    record.hasAnnotation = query.value(7).toInt() != 0;
    record.desktopPath = query.value(8).toString();
    record.selectionRect = QRect(query.value(9).toInt(), query.value(10).toInt(),
                                 query.value(11).toInt(), query.value(12).toInt());
    record.desktopOrigin = QPoint(query.value(13).toInt(), query.value(14).toInt());
    return record;
}

QVector<SnapCoveHistoryRecord> SnapCoveHistoryService::snapCoveAllRecords(QString* error) const
{
    QVector<SnapCoveHistoryRecord> result;
    if (!snapCoveInitialized_)
    {
        if (error)
        {
            *error = QStringLiteral("历史服务未初始化");
        }
        return result;
    }

    QSqlDatabase database = snapCoveDatabaseForCurrentThread();
    QSqlQuery query(database);
    if (!query.exec(QStringLiteral("SELECT id, image_path, thumb_path, source_id, width, height,"
                                   " created_at, has_annotation, desktop_path, selection_x,"
                                   " selection_y, selection_w, selection_h, desktop_origin_x,"
                                   " desktop_origin_y FROM shots"
                                   " ORDER BY created_at DESC, id DESC")))
    {
        if (error)
        {
            *error = QStringLiteral("读取历史失败: %1").arg(snapCoveSqlError(query));
        }
        return result;
    }
    while (query.next())
    {
        result.append(snapCoveReadRecord(query));
    }
    return result;
}

QVector<SnapCoveHistoryRecord> SnapCoveHistoryService::records(const QString& search, int limit,
                                                               int offset, QString* error) const
{
    std::lock_guard<std::recursive_mutex> locker(snapCoveMutex_);
    const QString needle = search.trimmed();
    if (needle.isEmpty())
    {
        QVector<SnapCoveHistoryRecord> result;
        if (!snapCoveInitialized_)
        {
            if (error)
            {
                *error = QStringLiteral("历史服务未初始化");
            }
            return result;
        }
        QSqlDatabase database = snapCoveDatabaseForCurrentThread();
        QSqlQuery query(database);
        query.prepare(QStringLiteral("SELECT id, image_path, thumb_path, source_id, width, height,"
                                     " created_at, has_annotation, desktop_path, selection_x,"
                                     " selection_y, selection_w, selection_h, desktop_origin_x,"
                                     " desktop_origin_y FROM shots"
                                     " ORDER BY created_at DESC, id DESC LIMIT ? OFFSET ?"));
        query.addBindValue(limit > 0 ? limit : -1);
        query.addBindValue(std::max(0, offset));
        if (!query.exec())
        {
            if (error)
            {
                *error = QStringLiteral("读取历史失败: %1").arg(snapCoveSqlError(query));
            }
            return result;
        }
        while (query.next())
        {
            result.append(snapCoveReadRecord(query));
        }
        return result;
    }

    if (!snapCoveInitialized_)
    {
        if (error)
        {
            *error = QStringLiteral("历史服务未初始化");
        }
        return {};
    }
    QSqlDatabase database = snapCoveDatabaseForCurrentThread();
    QSqlQuery query(database);
    query.prepare(
        QStringLiteral("SELECT id, image_path, thumb_path, source_id, width, height,"
                       " created_at, has_annotation, desktop_path, selection_x,"
                       " selection_y, selection_w, selection_h, desktop_origin_x,"
                       " desktop_origin_y FROM shots"
                       " WHERE instr(lower(source_id || ' ' ||"
                       " strftime('%Y-%m-%d %H:%M:%S', created_at / 1000, 'unixepoch', 'localtime')"
                       " || ' ' ||"
                       " CAST(width AS TEXT) || 'x' || CAST(height AS TEXT) || ' ' ||"
                       " CAST(id AS TEXT)), lower(?)) > 0"
                       " ORDER BY created_at DESC, id DESC LIMIT ? OFFSET ?"));
    query.addBindValue(needle.toLower());
    query.addBindValue(limit > 0 ? limit : -1);
    query.addBindValue(std::max(0, offset));
    QVector<SnapCoveHistoryRecord> result;
    if (!query.exec())
    {
        if (error)
        {
            *error = QStringLiteral("搜索历史失败: %1").arg(snapCoveSqlError(query));
        }
        return result;
    }
    while (query.next())
    {
        result.append(snapCoveReadRecord(query));
    }
    return result;
}

int SnapCoveHistoryService::count() const
{
    std::lock_guard<std::recursive_mutex> locker(snapCoveMutex_);
    if (!snapCoveInitialized_)
    {
        return 0;
    }
    QSqlDatabase database = snapCoveDatabaseForCurrentThread();
    QSqlQuery query(database);
    if (query.exec(QStringLiteral("SELECT COUNT(*) FROM shots")) && query.next())
    {
        return query.value(0).toInt();
    }
    return 0;
}

bool SnapCoveHistoryService::snapCoveQueryExists(qint64 id) const
{
    QSqlDatabase database = snapCoveDatabaseForCurrentThread();
    QSqlQuery query(database);
    query.prepare(QStringLiteral("SELECT 1 FROM shots WHERE id = ?"));
    query.addBindValue(id);
    return query.exec() && query.next();
}

bool SnapCoveHistoryService::removeRecord(qint64 id, QString* error)
{
    std::lock_guard<std::recursive_mutex> locker(snapCoveMutex_);
    if (!snapCoveInitialized_ || id <= 0)
    {
        if (error)
        {
            *error = QStringLiteral("历史记录参数无效");
        }
        return false;
    }

    QSqlDatabase database = snapCoveDatabaseForCurrentThread();
    QSqlQuery select(database);
    select.prepare(
        QStringLiteral("SELECT image_path, thumb_path, desktop_path FROM shots WHERE id = ?"));
    select.addBindValue(id);
    if (!select.exec() || !select.next())
    {
        if (error)
        {
            *error = QStringLiteral("历史记录不存在: %1").arg(id);
        }
        return false;
    }
    const QString imagePath = select.value(0).toString();
    const QString thumbPath = select.value(1).toString();
    const QString desktopPath = select.value(2).toString();

    QSqlQuery remove(database);
    remove.prepare(QStringLiteral("DELETE FROM shots WHERE id = ?"));
    remove.addBindValue(id);
    if (!remove.exec())
    {
        if (error)
        {
            *error = QStringLiteral("删除历史记录失败: %1").arg(snapCoveSqlError(remove));
        }
        return false;
    }
    return snapCoveRemoveRecordFiles(imagePath, thumbPath, desktopPath);
}

bool SnapCoveHistoryService::clear(QString* error)
{
    std::lock_guard<std::recursive_mutex> locker(snapCoveMutex_);
    if (!snapCoveInitialized_)
    {
        if (error)
        {
            *error = QStringLiteral("历史服务未初始化");
        }
        return false;
    }

    const QVector<SnapCoveHistoryRecord> all = snapCoveAllRecords(nullptr);

    QSqlDatabase database = snapCoveDatabaseForCurrentThread();
    QSqlQuery query(database);
    if (!query.exec(QStringLiteral("DELETE FROM shots")))
    {
        if (error)
        {
            *error = QStringLiteral("清空历史失败: %1").arg(snapCoveSqlError(query));
        }
        return false;
    }

    bool filesRemoved = true;
    QString firstFileError;
    for (const SnapCoveHistoryRecord& record : all)
    {
        if (!snapCoveRemoveRecordFiles(record.imagePath, record.thumbnailPath,
                                       record.desktopPath) &&
            filesRemoved)
        {
            filesRemoved = false;
            firstFileError = record.imagePath;
        }
    }

    SNAPCOVE_LOG_INFO(logcategory::Storage, QStringLiteral("历史已清空: %1 条").arg(all.size()));
    if (!filesRemoved)
    {
        if (error)
        {
            *error = QStringLiteral("历史已清空，但部分文件未能删除（例如 %1），可手动清理历史目录")
                         .arg(firstFileError);
        }
        return false;
    }
    return true;
}

int SnapCoveHistoryService::prune(int keepCount, QString* error)
{
    std::lock_guard<std::recursive_mutex> locker(snapCoveMutex_);
    if (!snapCoveInitialized_)
    {
        if (error)
        {
            *error = QStringLiteral("历史服务未初始化");
        }
        return 0;
    }
    if (keepCount < 0)
    {
        keepCount = 0;
    }

    QSqlDatabase database = snapCoveDatabaseForCurrentThread();
    QSqlQuery select(database);
    select.prepare(QStringLiteral("SELECT id, image_path, thumb_path, desktop_path FROM shots "
                                  "ORDER BY created_at DESC, id DESC LIMIT -1 OFFSET ?"));
    select.addBindValue(keepCount);
    if (!select.exec())
    {
        if (error)
        {
            *error = QStringLiteral("查询待清理历史失败: %1").arg(snapCoveSqlError(select));
        }
        return 0;
    }

    QVector<qint64> staleIds;
    struct StaleFiles
    {
        QString imagePath;
        QString thumbPath;
        QString desktopPath;
    };
    QVector<StaleFiles> staleFiles;
    while (select.next())
    {
        staleIds.append(select.value(0).toLongLong());
        staleFiles.append(StaleFiles{select.value(1).toString(), select.value(2).toString(),
                                     select.value(3).toString()});
    }
    if (staleIds.isEmpty())
    {
        return 0;
    }

    int removed = 0;
    if (database.transaction())
    {
        QSqlQuery remove(database);
        remove.prepare(QStringLiteral(
            "DELETE FROM shots WHERE id IN "
            "(SELECT id FROM shots ORDER BY created_at DESC, id DESC LIMIT -1 OFFSET ?)"));
        remove.addBindValue(keepCount);
        if (remove.exec())
        {
            removed = static_cast<int>(staleIds.size());
            database.commit();
        }
        else
        {
            database.rollback();
            if (error)
            {
                *error = QStringLiteral("批量清理历史失败: %1").arg(snapCoveSqlError(remove));
            }
            return 0;
        }
    }
    else
    {
        for (qint64 id : staleIds)
        {
            QString removeError;
            if (removeRecord(id, &removeError))
            {
                ++removed;
            }
            else if (error && error->isEmpty())
            {
                *error = removeError;
            }
        }
    }
    int filesRemoved = 0;
    for (const StaleFiles& files : staleFiles)
    {
        if (snapCoveRemoveRecordFiles(files.imagePath, files.thumbPath, files.desktopPath))
        {
            ++filesRemoved;
        }
        else if (error && error->isEmpty())
        {
            *error = QStringLiteral("部分历史文件未能删除: %1").arg(files.imagePath);
        }
    }
    if (filesRemoved < staleFiles.size())
    {
        SNAPCOVE_LOG_WARN(logcategory::Storage,
                          QStringLiteral("历史清理: %1 条记录的文件未能全部删除")
                              .arg(staleFiles.size() - filesRemoved));
    }
    if (!staleIds.isEmpty())
    {
        SNAPCOVE_LOG_INFO(logcategory::Storage,
                          QStringLiteral("历史清理: 保留 %1，移除 %2").arg(keepCount).arg(removed));
    }
    return removed;
}

QString SnapCoveHistoryService::annotationJson(qint64 id) const
{
    std::lock_guard<std::recursive_mutex> locker(snapCoveMutex_);
    if (!snapCoveInitialized_ || id <= 0)
    {
        return {};
    }
    QSqlDatabase database = snapCoveDatabaseForCurrentThread();
    QSqlQuery query(database);
    query.prepare(QStringLiteral("SELECT image_path, has_annotation FROM shots WHERE id = ?"));
    query.addBindValue(id);
    if (!query.exec() || !query.next() || query.value(1).toInt() == 0)
    {
        return {};
    }
    QFile file(snapCoveSidecarPath(query.value(0).toString()));
    if (!file.open(QIODevice::ReadOnly))
    {
        return {};
    }
    return QString::fromUtf8(file.readAll());
}

}
