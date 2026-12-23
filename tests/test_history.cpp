// @Author      ：幸运锦鲤
// @Time        : 2026-11-12
// @version     : C++
// @Update time : 2026-12-23
// @Description : 历史记录服务测试

#include <snapcove/SnapCoveHistoryPreview.h>
#include <snapcove/SnapCoveHistoryService.h>

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QImage>
#include <QSqlDatabase>
#include <QSqlError>
#include <QSqlQuery>
#include <QTemporaryDir>
#include <QtConcurrent/QtConcurrentRun>
#include <QtTest>

using namespace snapcove;

namespace
{

QImage snapCoveTestImage(int width, int height, const QColor& color)
{
    QImage image(width, height, QImage::Format_ARGB32_Premultiplied);
    image.fill(color);
    return image;
}

}

class TestHistory : public QObject
{
    Q_OBJECT

  private slots:
    void addListAndSearch();
    void annotationSidecarAndUpdate();
    void updateRecordRollsBackWhenDatabaseLocked();
    void removeClearAndPrune();
    void disabledHistoryIsNoop();
    void persistsAcrossReopen();
    void migratesLegacyDesktopOriginColumns();
    void desktopSnapshotRecord();
    void concurrentReadWriteIsStable();
};

void TestHistory::addListAndSearch()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());

    SnapCoveHistoryService history;
    QString error;
    QVERIFY2(history.initialize(directory.path(), &error), qPrintable(error));
    QVERIFY(history.isEnabled());
    QCOMPARE(history.count(), 0);

    const qint64 first = history.addRecord(snapCoveTestImage(320, 200, Qt::red),
                                           QStringLiteral("region"), QString(), &error);
    const qint64 second = history.addRecord(snapCoveTestImage(640, 480, Qt::green),
                                            QStringLiteral("fullscreen"), QString(), &error);
    const qint64 third = history.addRecord(snapCoveTestImage(1920, 1080, Qt::blue),
                                           QStringLiteral("current-screen"), QString(), &error);
    QVERIFY2(first > 0 && second > 0 && third > 0, qPrintable(error));
    QCOMPARE(history.count(), 3);

    const QVector<SnapCoveHistoryRecord> records = history.records({}, 10, 0, &error);
    QCOMPARE(records.size(), 3);
    QCOMPARE(records.at(0).id, third);
    QCOMPARE(records.at(2).id, first);
    QCOMPARE(records.at(2).imageSize, QSize(320, 200));
    QVERIFY(QFileInfo::exists(records.at(2).imagePath));
    QVERIFY(QFileInfo::exists(records.at(2).thumbnailPath));

    const QVector<SnapCoveHistoryRecord> regionOnly =
        history.records(QStringLiteral("region"), 10, 0, &error);
    QCOMPARE(regionOnly.size(), 1);
    QCOMPARE(regionOnly.first().id, first);

    const QVector<SnapCoveHistoryRecord> paged = history.records({}, 2, 1, &error);
    QCOMPARE(paged.size(), 2);
    QCOMPARE(paged.first().id, second);

    QVERIFY(history.records({}, 10, 99, &error).isEmpty());
}

void TestHistory::annotationSidecarAndUpdate()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());

    SnapCoveHistoryService history;
    QString error;
    QVERIFY2(history.initialize(directory.path(), &error), qPrintable(error));

    const QString annotation = QStringLiteral("{\"version\":1,\"items\":[]}");
    const qint64 id = history.addRecord(snapCoveTestImage(100, 80, Qt::yellow),
                                        QStringLiteral("region"), annotation, &error);
    QVERIFY2(id > 0, qPrintable(error));
    QCOMPARE(history.annotationJson(id), annotation);

    QVector<SnapCoveHistoryRecord> records = history.records({}, 1, 0, &error);
    QCOMPARE(records.size(), 1);
    QVERIFY(records.first().hasAnnotation);
    QVERIFY(QFileInfo::exists(records.first().imagePath + QStringLiteral(".snapcove.json")));

    const QString updatedAnnotation =
        QStringLiteral("{\"version\":1,\"items\":[{\"type\":\"rect\"}]}");
    QVERIFY2(history.updateRecord(id, snapCoveTestImage(200, 160, Qt::magenta), updatedAnnotation,
                                  &error),
             qPrintable(error));
    QCOMPARE(history.annotationJson(id), updatedAnnotation);

    records = history.records({}, 1, 0, &error);
    QCOMPARE(records.first().imageSize, QSize(200, 160));
    const QImage updated(records.first().imagePath);
    QCOMPARE(updated.size(), QSize(200, 160));

    QVERIFY(history.updateRecord(id, snapCoveTestImage(120, 90, Qt::cyan), QString(), &error));
    QVERIFY(history.annotationJson(id).isEmpty());
    QVERIFY(!QFileInfo::exists(records.first().imagePath + QStringLiteral(".snapcove.json")));
}

void TestHistory::updateRecordRollsBackWhenDatabaseLocked()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());

    SnapCoveHistoryService history;
    QString error;
    QVERIFY2(history.initialize(directory.path(), &error), qPrintable(error));

    const QString annotation = QStringLiteral("{\"version\":1,\"items\":[]}");
    const qint64 id = history.addRecord(snapCoveTestImage(100, 80, Qt::red),
                                        QStringLiteral("region"), annotation, &error);
    QVERIFY2(id > 0, qPrintable(error));
    const SnapCoveHistoryRecord before = history.records({}, 1, 0, &error).first();
    const QString sidecarPath = before.imagePath + QStringLiteral(".snapcove.json");
    const auto readBytes = [](const QString& path)
    {
        QFile file(path);
        return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
    };
    const QByteArray oldImage = readBytes(before.imagePath);
    const QByteArray oldThumb = readBytes(before.thumbnailPath);
    const QByteArray oldSidecar = readBytes(sidecarPath);
    QVERIFY(!oldImage.isEmpty());
    QVERIFY(!oldThumb.isEmpty());
    QVERIFY(!oldSidecar.isEmpty());

    for (const QString& connection : QSqlDatabase::connectionNames())
    {
        if (!connection.startsWith(QStringLiteral("snapcove-history-")))
        {
            continue;
        }
        QSqlDatabase database = QSqlDatabase::database(connection, false);
        QSqlQuery busy(database);
        busy.exec(QStringLiteral("PRAGMA busy_timeout=0"));
    }

    const QString blockerName = QStringLiteral("snapcove-history-lock-test");
    {
        QSqlDatabase blocker = QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"), blockerName);
        blocker.setDatabaseName(history.databasePath());
        QVERIFY2(blocker.open(), qPrintable(blocker.lastError().text()));
        QSqlQuery lockQuery(blocker);
        QVERIFY(lockQuery.exec(QStringLiteral("PRAGMA busy_timeout=0")));
        QVERIFY2(lockQuery.exec(QStringLiteral("BEGIN IMMEDIATE")),
                 qPrintable(lockQuery.lastError().text()));

        error.clear();
        QVERIFY(!history.updateRecord(
            id, snapCoveTestImage(200, 160, Qt::blue),
            QStringLiteral("{\"version\":1,\"items\":[{\"type\":\"rect\"}]}"), &error));
        QVERIFY(!error.isEmpty());

        QCOMPARE(readBytes(before.imagePath), oldImage);
        QCOMPARE(readBytes(before.thumbnailPath), oldThumb);
        QCOMPARE(readBytes(sidecarPath), oldSidecar);
        const SnapCoveHistoryRecord after = history.records({}, 1, 0, &error).first();
        QCOMPARE(after.imageSize, QSize(100, 80));
        QCOMPARE(history.annotationJson(id), annotation);

        QVERIFY(lockQuery.exec(QStringLiteral("ROLLBACK")));
    }
    QSqlDatabase::removeDatabase(blockerName);

    QVERIFY2(history.updateRecord(id, snapCoveTestImage(200, 160, Qt::green),
                                  QStringLiteral("{\"version\":1,\"items\":[]}"), &error),
             qPrintable(error));
    QCOMPARE(history.records({}, 1, 0, &error).first().imageSize, QSize(200, 160));
    QCOMPARE(QImage(before.imagePath).size(), QSize(200, 160));
}

void TestHistory::removeClearAndPrune()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());

    SnapCoveHistoryService history;
    QString error;
    QVERIFY2(history.initialize(directory.path(), &error), qPrintable(error));

    QVector<qint64> ids;
    for (int index = 0; index < 12; ++index)
    {
        ids.append(history.addRecord(snapCoveTestImage(64, 48, Qt::gray), QStringLiteral("soak"),
                                     QString(), &error));
    }
    QCOMPARE(history.count(), 12);

    const QString imagePath = history.records({}, 1, 0, &error).first().imagePath;
    QVERIFY(QFileInfo::exists(imagePath));
    QVERIFY(history.removeRecord(ids.first(), &error));
    QCOMPARE(history.count(), 11);
    QVERIFY(!history.removeRecord(999999, &error));

    const int removed = history.prune(4, &error);
    QCOMPARE(removed, 7);
    QCOMPARE(history.count(), 4);

    QVERIFY2(history.clear(&error), qPrintable(error));
    QCOMPARE(history.count(), 0);
    QCOMPARE(QDir(QDir(directory.path()).filePath(QStringLiteral("images")))
                 .entryList(QDir::Files)
                 .size(),
             0);
    QCOMPARE(QDir(QDir(directory.path()).filePath(QStringLiteral("thumbs")))
                 .entryList(QDir::Files)
                 .size(),
             0);
}

void TestHistory::disabledHistoryIsNoop()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());

    SnapCoveHistoryService history;
    QString error;
    QVERIFY2(history.initialize(directory.path(), &error), qPrintable(error));
    history.setEnabled(false);

    const qint64 id = history.addRecord(snapCoveTestImage(10, 10, Qt::black),
                                        QStringLiteral("region"), QString(), &error);
    QCOMPARE(id, qint64(0));
    QCOMPARE(history.count(), 0);

    history.setEnabled(true);
    QVERIFY(history.addRecord(snapCoveTestImage(10, 10, Qt::black), QStringLiteral("region"),
                              QString(), &error) > 0);
    QCOMPARE(history.count(), 1);
}

void TestHistory::persistsAcrossReopen()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());

    qint64 id = 0;
    {
        SnapCoveHistoryService history;
        QString error;
        QVERIFY2(history.initialize(directory.path(), &error), qPrintable(error));
        id = history.addRecord(snapCoveTestImage(50, 40, Qt::darkRed), QStringLiteral("region"),
                               QStringLiteral("{\"version\":1,\"items\":[]}"), &error);
        QVERIFY2(id > 0, qPrintable(error));
    }

    SnapCoveHistoryService reopened;
    QString error;
    QVERIFY2(reopened.initialize(directory.path(), &error), qPrintable(error));
    QCOMPARE(reopened.count(), 1);
    const QVector<SnapCoveHistoryRecord> records = reopened.records({}, 5, 0, &error);
    QCOMPARE(records.size(), 1);
    QCOMPARE(records.first().id, id);
    QVERIFY(!reopened.annotationJson(id).isEmpty());
}

void TestHistory::migratesLegacyDesktopOriginColumns()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());

    const QString connectionName = QStringLiteral("snapcove-history-legacy-test");
    {
        QSqlDatabase legacy = QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"), connectionName);
        legacy.setDatabaseName(QDir(directory.path()).filePath(QStringLiteral("history.db")));
        QVERIFY2(legacy.open(), qPrintable(legacy.lastError().text()));
        QSqlQuery query(legacy);
        QVERIFY2(query.exec(QStringLiteral("CREATE TABLE shots ("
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
                                           " selection_h INTEGER NOT NULL DEFAULT 0)")),
                 qPrintable(query.lastError().text()));
        QVERIFY(query.exec(QStringLiteral("PRAGMA user_version=2")));
        legacy.close();
    }
    QSqlDatabase::removeDatabase(connectionName);

    SnapCoveHistoryService history;
    QString error;
    QVERIFY2(history.initialize(directory.path(), &error), qPrintable(error));

    SnapCoveHistorySnapshot snapshot;
    snapshot.desktopImage = snapCoveTestImage(400, 300, Qt::darkBlue);
    snapshot.desktopOrigin = QPoint(2560, -120);
    snapshot.selectionRect = QRect(40, 50, 120, 90);
    const qint64 id = history.addRecord(snapCoveTestImage(120, 90, Qt::blue),
                                        QStringLiteral("region"), QString(), snapshot, &error);
    QVERIFY2(id > 0, qPrintable(error));

    const QVector<SnapCoveHistoryRecord> records = history.records({}, 5, 0, &error);
    QCOMPARE(records.size(), 1);
    QCOMPARE(records.first().desktopOrigin, QPoint(2560, -120));
}

void TestHistory::desktopSnapshotRecord()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());

    SnapCoveHistoryService history;
    QString error;
    QVERIFY2(history.initialize(directory.path(), &error), qPrintable(error));

    SnapCoveHistorySnapshot snapshot;
    snapshot.desktopImage = snapCoveTestImage(800, 600, Qt::darkGray);
    snapshot.desktopOrigin = QPoint(-1920, 120);
    snapshot.selectionRect = QRect(100, 80, 320, 240);
    QVERIFY(snapshot.isValid());

    const qint64 id = history.addRecord(snapCoveTestImage(320, 240, Qt::red),
                                        QStringLiteral("region"), QString(), snapshot, &error);
    QVERIFY2(id > 0, qPrintable(error));

    const QVector<SnapCoveHistoryRecord> records = history.records({}, 5, 0, &error);
    QCOMPARE(records.size(), 1);
    const SnapCoveHistoryRecord record = records.first();
    QCOMPARE(record.desktopOrigin, QPoint(-1920, 120));
    QCOMPARE(record.selectionRect, QRect(100, 80, 320, 240));
    QVERIFY(!record.desktopPath.isEmpty());
    QCOMPARE(QFileInfo(record.desktopPath).absolutePath(),
             QFileInfo(record.imagePath).absolutePath());
    QVERIFY(QFileInfo::exists(record.desktopPath));
    QCOMPARE(QImage(record.desktopPath).size(), QSize(800, 600));

    const QVector<SnapCoveHistoryRecord> searched =
        history.records(QStringLiteral("region"), 5, 0, &error);
    QCOMPARE(searched.size(), 1);
    QCOMPARE(searched.first().desktopPath, record.desktopPath);
    QCOMPARE(searched.first().desktopOrigin, record.desktopOrigin);
    QCOMPARE(searched.first().selectionRect, record.selectionRect);

    const QImage thumbnailBefore(record.thumbnailPath);
    QVERIFY(!thumbnailBefore.isNull());
    QVERIFY2(history.updateRecord(id, snapCoveTestImage(100, 80, Qt::cyan), QString(), &error),
             qPrintable(error));
    QVERIFY(QImage(record.thumbnailPath) == thumbnailBefore);

    const QImage thumbnail(record.thumbnailPath);
    QVERIFY(!thumbnail.isNull());
    QCOMPARE(thumbnail.size(), QSize(240, 180));

    const QColor dimmed = thumbnail.pixelColor(4, 4);
    const QColor kept = thumbnail.pixelColor(30 + 96 / 2, 24 + 72 / 2);
    QVERIFY2(dimmed.red() < 100, qPrintable(QString::number(dimmed.red())));
    QVERIFY2(kept.red() >= 115 && kept.red() <= 140, qPrintable(QString::number(kept.red())));
    int borderBrightest = 0;
    for (int x = 34; x < 30 + 96 - 4; ++x)
    {
        for (int dy = -2; dy <= 2; ++dy)
        {
            borderBrightest = qMax(borderBrightest, thumbnail.pixelColor(x, 24 + dy).red());
        }
    }
    QVERIFY2(borderBrightest > 200, qPrintable(QString::number(borderBrightest)));

    const QString desktopPath = record.desktopPath;
    QVERIFY(history.removeRecord(id, &error));
    QVERIFY(!QFileInfo::exists(desktopPath));
}

void TestHistory::concurrentReadWriteIsStable()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());

    SnapCoveHistoryService history;
    QString error;
    QVERIFY2(history.initialize(directory.path(), &error), qPrintable(error));
    QCOMPARE(history.historyDirectory(), QDir::cleanPath(directory.path()));

    constexpr int writerCount = 4;
    constexpr int recordsPerWriter = 8;
    QVector<QFuture<qint64>> writers;
    writers.reserve(writerCount);
    for (int writer = 0; writer < writerCount; ++writer)
    {
        writers.append(QtConcurrent::run(
            [&history, writer]
            {
                qint64 lastId = 0;
                for (int index = 0; index < recordsPerWriter; ++index)
                {
                    QString writeError;
                    const qint64 id =
                        history.addRecord(snapCoveTestImage(32 + writer, 24 + index, Qt::darkGreen),
                                          QStringLiteral("concurrent"), QString(), &writeError);
                    if (id <= 0)
                    {
                        return qint64(0);
                    }
                    lastId = id;
                }
                return lastId;
            }));
    }

    QVector<QFuture<int>> readers;
    readers.reserve(4);
    for (int reader = 0; reader < 4; ++reader)
    {
        readers.append(QtConcurrent::run(
            [&history]
            {
                QString readError;
                int seen = 0;
                for (int attempt = 0; attempt < 6; ++attempt)
                {
                    seen = history.count();
                    const QVector<SnapCoveHistoryRecord> records =
                        history.records(QString(), 100, 0, &readError);
                    if (!readError.isEmpty())
                    {
                        return -1;
                    }
                    seen = qMax(seen, int(records.size()));
                }
                return seen;
            }));
    }

    for (QFuture<qint64>& writer : writers)
    {
        writer.waitForFinished();
        QVERIFY(writer.result() > 0);
    }
    for (QFuture<int>& reader : readers)
    {
        reader.waitForFinished();
        QVERIFY(reader.result() >= 0);
    }

    QCOMPARE(history.count(), writerCount * recordsPerWriter);
    const QVector<SnapCoveHistoryRecord> records = history.records(QString(), 100, 0, &error);
    QCOMPARE(records.size(), writerCount * recordsPerWriter);
    for (const SnapCoveHistoryRecord& record : records)
    {
        QCOMPARE(record.sourceId, QStringLiteral("concurrent"));
        QVERIFY(QFileInfo::exists(record.imagePath));
    }
}

QTEST_MAIN(TestHistory)
#include "test_history.moc"
