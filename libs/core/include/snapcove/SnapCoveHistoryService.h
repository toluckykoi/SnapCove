// @Author      ：幸运锦鲤
// @Time        : 2026-11-12
// @version     : C++
// @Update time : 2026-12-23
// @Description : 历史记录服务实现

#pragma once

#include <snapcove/SnapCoveHistoryServiceInterface.h>

#include <QString>

#include <atomic>
#include <mutex>

class QThread;
class QSqlQuery;
class QSqlDatabase;

namespace snapcove
{

class SnapCoveHistoryService final : public SnapCoveHistoryServiceInterface
{
  public:
    SnapCoveHistoryService();
    ~SnapCoveHistoryService() override;

    bool initialize(const QString& historyDirectory, QString* error);
    QString databasePath() const;
    QString historyDirectory() const override;

    bool isEnabled() const override;
    void setEnabled(bool enabled) override;

    qint64 addRecord(const QImage& image, const QString& sourceId, const QString& annotationJson,
                     QString* error) override;
    qint64 addRecord(const QImage& image, const QString& sourceId, const QString& annotationJson,
                     const SnapCoveHistorySnapshot& snapshot, QString* error) override;
    bool updateRecord(qint64 id, const QImage& image, const QString& annotationJson,
                      QString* error) override;

    QVector<SnapCoveHistoryRecord> records(const QString& search, int limit, int offset,
                                           QString* error) const override;
    int count() const override;

    bool removeRecord(qint64 id, QString* error) override;
    bool clear(QString* error) override;
    int prune(int keepCount, QString* error) override;

    QString annotationJson(qint64 id) const override;

    void setMaxEntries(int maxEntries);
    int maxEntries() const;

    void setThumbnailSize(int size);
    int thumbnailSize() const;

    void setAnnotationEnabled(bool enabled);
    bool isAnnotationEnabled() const;

  private:
    QSqlDatabase snapCoveDatabaseForCurrentThread() const;
    bool snapCoveOpenDatabase(QString* error);
    bool snapCoveCreateSchema(QString* error);
    void snapCoveRecoverOrphanFiles();
    bool snapCoveWriteImage(const QString& path, const QImage& image) const;
    bool snapCoveWriteThumbnail(const QString& path, const QImage& image) const;
    bool snapCoveWriteDesktopThumbnail(const QString& path, const QImage& desktopImage,
                                       const QRect& selectionRect) const;
    bool snapCoveWriteAnnotation(const QString& imagePath, const QString& annotationJson,
                                 QString* error) const;
    bool snapCoveRemoveRecordFiles(const QString& imagePath, const QString& thumbPath,
                                   const QString& desktopPath = QString()) const;
    QString snapCoveNewBaseName() const;
    SnapCoveHistoryRecord snapCoveReadRecord(const QSqlQuery& query) const;
    bool snapCoveQueryExists(qint64 id) const;
    QVector<SnapCoveHistoryRecord> snapCoveAllRecords(QString* error) const;

    QString snapCoveHistoryDirectory_;
    QString snapCoveImageDirectory_;
    QString snapCoveThumbDirectory_;
    QString snapCoveConnectionName_;
    QThread* snapCoveOwnerThread_ = nullptr;
    bool snapCoveInitialized_ = false;
    bool snapCoveEnabled_ = true;
    int snapCoveMaxEntries_ = 100;
    int snapCoveThumbnailSize_ = 240;
    bool snapCoveAnnotationEnabled_ = true;
    mutable std::atomic<quint64> snapCoveSequence_{0};
    mutable std::recursive_mutex snapCoveMutex_;
};

}
