// @Author      ：幸运锦鲤
// @Time        : 2026-11-30
// @version     : C++
// @Update time : 2026-12-23
// @Description : 剪贴板历史持久化存储

#pragma once

#include <snapcove/SnapCoveClipboardTypes.h>

#include <QString>
#include <QStringList>
#include <QVector>

#include <optional>

class QSqlQuery;

namespace snapcove
{

class SnapCoveClipboardStorage
{
  public:
    SnapCoveClipboardStorage();
    ~SnapCoveClipboardStorage();

    SnapCoveClipboardStorage(const SnapCoveClipboardStorage&) = delete;
    SnapCoveClipboardStorage& operator=(const SnapCoveClipboardStorage&) = delete;

    bool initialize(const QString& databasePath, QString* error);
    void close();
    bool isOpen() const;
    QString databasePath() const;

    qint64 addClip(const SnapCoveClipboardItem& item, bool allowDuplicates, bool* duplicate,
                   QString* error);
    bool updateClip(qint64 id, const QString& text, const QString& quickPasteText,
                    const QVector<SnapCoveClipboardFormat>& formats, QString* error);
    bool updateClipMetadata(qint64 id, const QString& text, const QString& quickPasteText,
                            bool dontAutoDelete, QString* error);
    bool removeClip(qint64 id, QString* error);
    bool clearAll(QString* error);
    bool markPasted(qint64 id, bool updateOrder, QString* error);

    std::optional<SnapCoveClipboardItem> item(qint64 id, bool loadFormats, QString* error) const;
    QVector<SnapCoveClipboardItem> items(const SnapCoveClipboardQuery& query, QString* error) const;
    QVector<SnapCoveClipboardFormat> formats(qint64 id, QString* error) const;
    QImage image(qint64 id, QString* error) const;
    int count(const SnapCoveClipboardQuery& query, QString* error) const;
    qint64 findByCrc(quint32 crc, QString* error) const;
    bool bumpOrder(qint64 id, QString* error);
    bool moveClip(qint64 id, SnapCoveClipboardMove move, QString* error);

    qint64 createGroup(const QString& name, qint64 parentId, QString* error);
    bool moveToGroup(qint64 id, qint64 parentId, QString* error);
    bool removeGroup(qint64 id, QString* error);
    QVector<SnapCoveClipboardItem> groups(QString* error) const;
    QString groupName(qint64 id) const;

    bool setSticky(qint64 id, SnapCoveClipboardSticky sticky, QString* error);
    bool setDontAutoDelete(qint64 id, bool dontAutoDelete, QString* error);
    bool setQuickPasteText(qint64 id, const QString& text, QString* error);
    bool setClipShortcut(qint64 id, qint64 shortcut, bool global, QString* error);
    bool setClipProperties(qint64 id, const QString& quickPasteText, bool dontAutoDelete,
                           qint64 shortcut, bool globalShortcut, QString* error);
    bool deleteClipData(qint64 id, QString* error);

    bool assignCopyBuffer(int slot, qint64 clipId, QString* error);
    qint64 copyBufferClip(int slot, QString* error) const;
    QVector<QPair<int, qint64>> copyBuffers(QString* error) const;

    int prune(int maxEntries, int maxAgeDays, QString* error);
    qint64 removeUnused(QString* error);
    qint64 purgeDeletedData(QString* error);
    bool fixupStickyOrder(QString* error);
    bool beginSession(const QDateTime& launchedAt, const QString& version, QString* error);
    bool resetTripStats(QString* error);
    SnapCoveClipboardStats stats(QString* error) const;
    bool resetStats(QString* error);
    bool vacuum(QString* error);

    bool backupTo(const QString& destination, QString* error);
    bool restoreFrom(const QString& source, QString* error);
    bool importFromDatabase(const QString& source, bool replaceExisting, QString* error);
    bool exportToDatabase(const QVector<qint64>& ids, const QString& destination, QString* error);

  private:
    bool snapCoveOpen(QString* error);
    bool snapCoveCreateSchema(QString* error);
    bool snapCoveMigrate(QString* error);
    bool snapCoveExec(const QString& sql, QString* error) const;
    QString snapCoveConnectionName() const;
    SnapCoveClipboardItem snapCoveReadItem(const QSqlQuery& query, bool loadFormats,
                                           QString* error) const;
    QVector<SnapCoveClipboardFormat> snapCoveReadFormats(qint64 id, QString* error) const;
    QString snapCoveBuildWhere(const SnapCoveClipboardQuery& query, QVariantList* values) const;
    QString snapCoveBuildOrder(const SnapCoveClipboardQuery& query) const;
    double snapCoveNextClipOrder(qint64 parentId, QString* error) const;
    bool snapCoveHasColumn(const QString& table, const QString& column, QString* error) const;

    QString snapCoveDatabasePath_;
    QString snapCoveConnectionName_;
    bool snapCoveOpen_ = false;
};

}
