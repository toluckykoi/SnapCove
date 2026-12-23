// @Author      ：幸运锦鲤
// @Time        : 2026-11-30
// @version     : C++
// @Update time : 2026-12-23
// @Description : 剪贴板历史持久化存储实现

#include <snapcove/SnapCoveClipboardStorage.h>

#include <snapcove/SnapCoveLog.h>

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QPair>
#include <QRegularExpression>
#include <QSet>
#include <QSqlDatabase>
#include <QSqlError>
#include <QSqlQuery>
#include <QSqlRecord>
#include <QVariant>

#include <algorithm>
#include <cstring>

namespace snapcove
{

namespace
{

constexpr int snapCoveStorageSchemaVersion = 3;

QString snapCoveSqlError(const QSqlQuery& query)
{
    return query.lastError().text();
}

qint64 snapCoveNowSeconds()
{
    return QDateTime::currentSecsSinceEpoch();
}

QString snapCoveNonNull(const QString& text)
{
    return text.isNull() ? QStringLiteral("") : text;
}

quint32 snapCoveCrc32Update(quint32 crc, const char* data, int size)
{
    static quint32 table[256]{};
    static bool initialized = false;
    if (!initialized)
    {
        for (quint32 index = 0; index < 256; ++index)
        {
            quint32 value = index;
            for (int bit = 0; bit < 8; ++bit)
            {
                value = (value & 1u) ? (0xEDB88320u ^ (value >> 1)) : (value >> 1);
            }
            table[index] = value;
        }
        initialized = true;
    }
    quint32 result = crc;
    for (int index = 0; index < size; ++index)
    {
        const auto byte = static_cast<unsigned char>(data[index]);
        result = table[(result ^ byte) & 0xFFu] ^ (result >> 8);
    }
    return result;
}

int snapCoveCrcDataLength(const SnapCoveClipboardFormat& format)
{
    if (format.name.compare(QStringLiteral("CF_TEXT"), Qt::CaseInsensitive) == 0)
    {
        const int nullIndex = format.data.indexOf('\0');
        return nullIndex >= 0 ? nullIndex + 1 : format.data.size();
    }
    if (format.name.compare(QStringLiteral("CF_UNICODETEXT"), Qt::CaseInsensitive) == 0)
    {
        const int characters = format.data.size() / 2;
        for (int index = 0; index < characters; ++index)
        {
            if (format.data.at(index * 2) == 0 && format.data.at(index * 2 + 1) == 0)
            {
                return (index + 1) * 2;
            }
        }
    }
    return format.data.size();
}

QByteArray snapCoveCrcPayload(const SnapCoveClipboardFormat& format, int length)
{
    QByteArray payload = format.data.left(length);
    if (format.name.compare(QStringLiteral("Rich Text Format"), Qt::CaseInsensitive) == 0 ||
        format.name.compare(QStringLiteral("Rich Text Format Without Objects"),
                            Qt::CaseInsensitive) == 0)
    {
        QString text = QString::fromLatin1(payload);
        text.remove(QRegularExpression(QString::fromLatin1(R"(\{\\\*\\datastore[^}]*\})")));
        text.remove(QRegularExpression(QString::fromLatin1(R"(\\rsid\d+)")));
        text.remove(QRegularExpression(QString::fromLatin1(R"(\\insrsid\d+)")));
        text.remove(QRegularExpression(QString::fromLatin1(R"(\\mdispDef1\s*\d*)")));
        payload = text.toLatin1();
    }
    return payload;
}

bool snapCoveIsMetaClipboardFormat(const QString& name)
{
    static const QStringList names = {
        QStringLiteral("TARGETS"),  QStringLiteral("TIMESTAMP"),
        QStringLiteral("MULTIPLE"), QStringLiteral("SAVE_TARGETS"),
        QStringLiteral("DELETE"),   QStringLiteral("INCR"),
        QStringLiteral("OWNER"),    QStringLiteral("LOST_SELECTION"),
    };
    return names.contains(name, Qt::CaseInsensitive);
}

QString snapCoveTextFromFormat(const QString& name, const QByteArray& data)
{
    const QString lower = name.toLower();
    if (lower == QStringLiteral("cf_unicodetext"))
    {
        qsizetype characters = data.size() / 2;
        const auto* values = reinterpret_cast<const char16_t*>(data.constData());
        for (qsizetype index = 0; index < characters; ++index)
        {
            if (values[index] == 0)
            {
                characters = index;
                break;
            }
        }
        return QString::fromUtf16(values, characters);
    }
    if (lower == QStringLiteral("cf_text") || lower == QStringLiteral("string") ||
        lower == QStringLiteral("text"))
    {
        const int nullIndex = data.indexOf('\0');
        const int length = nullIndex >= 0 ? nullIndex : data.size();
        return QString::fromLatin1(data.constData(), length);
    }
    if (lower == QStringLiteral("utf8_string") || lower.startsWith(QStringLiteral("text/plain")))
    {
        const int nullIndex = data.indexOf('\0');
        const int length = nullIndex >= 0 ? nullIndex : data.size();
        return QString::fromUtf8(data.constData(), length);
    }
    return QString();
}

QString snapCoveCanonicalText(const QVector<SnapCoveClipboardFormat>& formats)
{
    QString fallback;
    for (const SnapCoveClipboardFormat& format : formats)
    {
        const QString text = snapCoveTextFromFormat(format.name, format.data);
        if (text.isEmpty())
        {
            continue;
        }
        if (format.name.compare(QStringLiteral("CF_UNICODETEXT"), Qt::CaseInsensitive) == 0)
        {
            return text;
        }
        if (fallback.isEmpty())
        {
            fallback = text;
        }
    }
    return fallback;
}

qint64 snapCoveFindTextDuplicate(QSqlDatabase& database, const QString& text, QString* error)
{
    if (text.isEmpty())
    {
        return 0;
    }
    QSqlQuery query(database);
    query.prepare(QStringLiteral("SELECT d.lParentID, d.strClipBoardFormat, d.ooData FROM Data d "
                                 "JOIN Main m ON m.lID = d.lParentID WHERE m.bIsGroup = 0 AND "
                                 "(lower(d.strClipBoardFormat) LIKE 'text/plain%' OR "
                                 "lower(d.strClipBoardFormat) IN "
                                 "('cf_unicodetext','cf_text','utf8_string','string','text')) "
                                 "ORDER BY d.lParentID DESC LIMIT 5000"));
    if (!query.exec())
    {
        if (error)
        {
            *error = snapCoveSqlError(query);
        }
        return -1;
    }
    while (query.next())
    {
        const QString candidate =
            snapCoveTextFromFormat(query.value(1).toString(), query.value(2).toByteArray());
        if (!candidate.isEmpty() && candidate == text)
        {
            return query.value(0).toLongLong();
        }
    }
    return 0;
}

quint32 snapCoveCrcForFormats(const QVector<SnapCoveClipboardFormat>& formats)
{
    const QString text = snapCoveCanonicalText(formats);
    if (!text.isEmpty())
    {
        const QByteArray payload = text.toUtf8();
        return ~snapCoveCrc32Update(0xFFFFFFFFu, payload.constData(), payload.size());
    }
    quint32 crc = 0xFFFFFFFFu;
    for (const SnapCoveClipboardFormat& format : formats)
    {
        if (snapCoveIsMetaClipboardFormat(format.name))
        {
            continue;
        }
        const int length = snapCoveCrcDataLength(format);
        if (length > 0)
        {
            const QByteArray payload = snapCoveCrcPayload(format, length);
            crc = snapCoveCrc32Update(crc, payload.constData(), payload.size());
        }
    }
    return ~crc;
}

QString snapCoveEscapeLike(const QString& text, bool wildcard)
{
    QString escaped;
    escaped.reserve(text.size());
    for (const QChar character : text)
    {
        if (wildcard && character == QLatin1Char('*'))
        {
            escaped.append(QLatin1Char('%'));
        }
        else if (wildcard && character == QLatin1Char('?'))
        {
            escaped.append(QLatin1Char('_'));
        }
        else if (character == QLatin1Char('\\') || character == QLatin1Char('%') ||
                 character == QLatin1Char('_'))
        {
            escaped.append(QLatin1Char('\\'));
            escaped.append(character);
        }
        else
        {
            escaped.append(character);
        }
    }
    return escaped;
}

QString snapCoveQuoteLiteral(const QString& text)
{
    QString escaped = text;
    escaped.replace(QLatin1Char('\''), QStringLiteral("''"));
    return QStringLiteral("'%1'").arg(escaped);
}

qint64 snapCoveStatValue(QSqlDatabase& database, const QString& key)
{
    QSqlQuery query(database);
    query.prepare(QStringLiteral("SELECT value FROM Stats WHERE key = ?"));
    query.addBindValue(key);
    if (query.exec() && query.next())
    {
        return query.value(0).toLongLong();
    }
    return 0;
}

QString snapCoveStatText(QSqlDatabase& database, const QString& key)
{
    QSqlQuery query(database);
    query.prepare(QStringLiteral("SELECT value FROM Stats WHERE key = ?"));
    query.addBindValue(key);
    if (query.exec() && query.next())
    {
        return query.value(0).toString();
    }
    return {};
}

void snapCoveSetStatText(QSqlDatabase& database, const QString& key, const QString& value)
{
    QSqlQuery query(database);
    query.prepare(QStringLiteral("INSERT INTO Stats(key, value) VALUES(?, ?) "
                                 "ON CONFLICT(key) DO UPDATE SET value = excluded.value"));
    query.addBindValue(key);
    query.addBindValue(value);
    query.exec();
}

void snapCoveSetStatValue(QSqlDatabase& database, const QString& key, qint64 value)
{
    snapCoveSetStatText(database, key, QString::number(value));
}

void snapCoveAddStatValue(QSqlDatabase& database, const QString& key, qint64 delta)
{
    snapCoveSetStatValue(database, key, snapCoveStatValue(database, key) + delta);
}

QString snapCoveTableColumnsSql()
{
    return QStringLiteral(
        "lID, lDate, mText, lShortCut, lDontAutoDelete, CRC, bIsGroup, lParentID, "
        "QuickPasteText, clipOrder, clipGroupOrder, globalShortCut, lastPasteDate, "
        "stickyClipOrder, stickyClipGroupOrder, MoveToGroupShortCut, "
        "GlobalMoveToGroupShortCut, sourceApp, sourceTitle");
}

}

SnapCoveClipboardStorage::SnapCoveClipboardStorage()
    : snapCoveConnectionName_(QStringLiteral("snapcove_cut-%1").arg(quintptr(this), 0, 16))
{
}

SnapCoveClipboardStorage::~SnapCoveClipboardStorage()
{
    close();
}

bool SnapCoveClipboardStorage::initialize(const QString& databasePath, QString* error)
{
    if (snapCoveOpen_)
    {
        return true;
    }
    if (databasePath.trimmed().isEmpty())
    {
        if (error)
        {
            *error = QStringLiteral("剪切板数据库路径为空");
        }
        return false;
    }
    if (!QSqlDatabase::isDriverAvailable(QStringLiteral("QSQLITE")))
    {
        if (error)
        {
            *error = QStringLiteral("Qt SQLite 驱动不可用");
        }
        return false;
    }

    const QFileInfo info(databasePath);
    if (!QDir().mkpath(info.absolutePath()))
    {
        if (error)
        {
            *error = QStringLiteral("无法创建剪切板数据库目录: %1").arg(info.absolutePath());
        }
        return false;
    }

    snapCoveDatabasePath_ = QDir::cleanPath(info.absoluteFilePath());
    if (!snapCoveOpen(error))
    {
        return false;
    }
    if (!snapCoveCreateSchema(error) || !snapCoveMigrate(error))
    {
        close();
        return false;
    }
    SNAPCOVE_LOG_INFO(logcategory::Storage,
                      QStringLiteral("剪切板数据库已打开: %1").arg(snapCoveDatabasePath_));
    return true;
}

void SnapCoveClipboardStorage::close()
{
    if (!snapCoveConnectionName_.isEmpty())
    {
        {
            QSqlDatabase database = QSqlDatabase::database(snapCoveConnectionName_, false);
            if (database.isValid() && database.isOpen())
            {
                database.close();
            }
        }
        QSqlDatabase::removeDatabase(snapCoveConnectionName_);
    }
    snapCoveOpen_ = false;
}

bool SnapCoveClipboardStorage::isOpen() const
{
    return snapCoveOpen_;
}

QString SnapCoveClipboardStorage::databasePath() const
{
    return snapCoveDatabasePath_;
}

bool SnapCoveClipboardStorage::snapCoveOpen(QString* error)
{
    QString openError;
    {
        QSqlDatabase database =
            QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"), snapCoveConnectionName_);
        database.setDatabaseName(snapCoveDatabasePath_);
        if (!database.open())
        {
            openError = database.lastError().text();
        }
    }
    if (!openError.isEmpty())
    {
        if (error)
        {
            *error = QStringLiteral("无法打开剪切板数据库: %1").arg(openError);
        }
        QSqlDatabase::removeDatabase(snapCoveConnectionName_);
        return false;
    }
    QSqlDatabase database = QSqlDatabase::database(snapCoveConnectionName_, false);
    QSqlQuery pragma(database);
    pragma.exec(QStringLiteral("PRAGMA foreign_keys = ON"));
    pragma.exec(QStringLiteral("PRAGMA journal_mode = WAL"));
    pragma.exec(QStringLiteral("PRAGMA synchronous = NORMAL"));
    snapCoveOpen_ = true;
    return true;
}

bool SnapCoveClipboardStorage::snapCoveExec(const QString& sql, QString* error) const
{
    QSqlDatabase database = QSqlDatabase::database(snapCoveConnectionName_, false);
    QSqlQuery query(database);
    if (!query.exec(sql))
    {
        if (error)
        {
            *error = snapCoveSqlError(query);
        }
        return false;
    }
    return true;
}

bool SnapCoveClipboardStorage::snapCoveCreateSchema(QString* error)
{
    const QStringList statements = {
        QStringLiteral("CREATE TABLE IF NOT EXISTS Main("
                       " lID INTEGER PRIMARY KEY AUTOINCREMENT,"
                       " lDate INTEGER NOT NULL DEFAULT 0,"
                       " mText TEXT NOT NULL DEFAULT '',"
                       " lShortCut INTEGER NOT NULL DEFAULT 0,"
                       " lDontAutoDelete INTEGER NOT NULL DEFAULT 0,"
                       " CRC INTEGER NOT NULL DEFAULT 0,"
                       " bIsGroup INTEGER NOT NULL DEFAULT 0,"
                       " lParentID INTEGER NOT NULL DEFAULT 0,"
                       " QuickPasteText TEXT NOT NULL DEFAULT '',"
                       " clipOrder REAL NOT NULL DEFAULT 0,"
                       " clipGroupOrder REAL NOT NULL DEFAULT 0,"
                       " globalShortCut INTEGER NOT NULL DEFAULT 0,"
                       " lastPasteDate INTEGER NOT NULL DEFAULT 0,"
                       " stickyClipOrder REAL NOT NULL DEFAULT -2147483647,"
                       " stickyClipGroupOrder REAL NOT NULL DEFAULT -2147483647,"
                       " MoveToGroupShortCut INTEGER NOT NULL DEFAULT 0,"
                       " GlobalMoveToGroupShortCut INTEGER NOT NULL DEFAULT 0,"
                       " sourceApp TEXT NOT NULL DEFAULT '',"
                       " sourceTitle TEXT NOT NULL DEFAULT '')"),
        QStringLiteral("CREATE TABLE IF NOT EXISTS Data("
                       " lID INTEGER PRIMARY KEY AUTOINCREMENT,"
                       " lParentID INTEGER NOT NULL,"
                       " strClipBoardFormat TEXT NOT NULL DEFAULT '',"
                       " ooData BLOB,"
                       " FOREIGN KEY(lParentID) REFERENCES Main(lID) ON DELETE CASCADE)"),
        QStringLiteral("CREATE TABLE IF NOT EXISTS Types("
                       " lID INTEGER PRIMARY KEY AUTOINCREMENT,"
                       " TypeText TEXT NOT NULL DEFAULT '')"),
        QStringLiteral("CREATE TABLE IF NOT EXISTS CopyBuffers("
                       " lID INTEGER PRIMARY KEY AUTOINCREMENT,"
                       " lClipID INTEGER NOT NULL DEFAULT -1,"
                       " lCopyBuffer INTEGER NOT NULL DEFAULT 0)"),
        QStringLiteral("CREATE TABLE IF NOT EXISTS MainDeletes("
                       " clipID INTEGER NOT NULL,"
                       " modifiedDate INTEGER NOT NULL DEFAULT 0)"),
        QStringLiteral("CREATE TABLE IF NOT EXISTS Stats("
                       " key TEXT PRIMARY KEY,"
                       " value TEXT NOT NULL DEFAULT '0')"),
        QStringLiteral("CREATE UNIQUE INDEX IF NOT EXISTS Main_ID ON Main(lID ASC)"),
        QStringLiteral("CREATE UNIQUE INDEX IF NOT EXISTS Data_ID ON Data(lID ASC)"),
        QStringLiteral("CREATE INDEX IF NOT EXISTS Main_ClipOrder ON Main(clipOrder DESC)"),
        QStringLiteral(
            "CREATE INDEX IF NOT EXISTS Main_ClipGroupOrder ON Main(clipGroupOrder DESC)"),
        QStringLiteral("CREATE INDEX IF NOT EXISTS Main_ParentId ON Main(lParentID DESC)"),
        QStringLiteral("CREATE INDEX IF NOT EXISTS Main_IsGroup ON Main(bIsGroup DESC)"),
        QStringLiteral("CREATE INDEX IF NOT EXISTS Data_ParentId_Format ON Data("
                       "lParentID COLLATE BINARY ASC, strClipBoardFormat COLLATE NOCASE ASC)"),
        QStringLiteral("CREATE INDEX IF NOT EXISTS Main_TopLevelParentID ON Main("
                       "lParentId ASC, stickyClipOrder DESC, bIsGroup ASC, clipOrder DESC)"),
        QStringLiteral("CREATE INDEX IF NOT EXISTS Main_TopLevel ON Main("
                       "stickyClipOrder DESC, bIsGroup ASC, clipOrder DESC)"),
        QStringLiteral(
            "CREATE INDEX IF NOT EXISTS Main_InGroup2 ON Main("
            "lParentId ASC, stickyClipGroupOrder DESC, bIsGroup ASC, clipGroupOrder DESC)"),
        QStringLiteral("CREATE INDEX IF NOT EXISTS Main_ShortCut2 ON Main("
                       "lShortCut DESC, globalShortCut DESC)"),
        QStringLiteral("CREATE INDEX IF NOT EXISTS Main_MoveToGroup ON Main("
                       "MoveToGroupShortCut DESC, GlobalMoveToGroupShortCut DESC)"),
        QStringLiteral("CREATE INDEX IF NOT EXISTS Main_CRC ON Main(CRC ASC)"),
        QStringLiteral(
            "CREATE UNIQUE INDEX IF NOT EXISTS CopyBuffers_Buffer ON CopyBuffers(lCopyBuffer)"),
        QStringLiteral("CREATE TRIGGER IF NOT EXISTS archive_main_delete BEFORE DELETE ON Main "
                       "FOR EACH ROW BEGIN "
                       "DELETE FROM CopyBuffers WHERE lClipID = old.lID; "
                       "INSERT INTO MainDeletes(clipID, modifiedDate) VALUES(old.lID, "
                       "CAST(strftime('%s','now') AS INTEGER)); "
                       "END"),
        QStringLiteral(
            "CREATE TRIGGER IF NOT EXISTS purge_deleted_data BEFORE DELETE ON MainDeletes "
            "FOR EACH ROW BEGIN DELETE FROM Data WHERE lParentID = old.clipID; END"),
        QStringLiteral("INSERT OR IGNORE INTO Stats(key, value) VALUES('totalCopies','0')"),
        QStringLiteral("INSERT OR IGNORE INTO Stats(key, value) VALUES('totalPastes','0')"),
        QStringLiteral("INSERT OR IGNORE INTO Stats(key, value) VALUES('tripCopies','0')"),
        QStringLiteral("INSERT OR IGNORE INTO Stats(key, value) VALUES('tripPastes','0')"),
        QStringLiteral("INSERT OR IGNORE INTO Stats(key, value) VALUES('totalSince','0')"),
        QStringLiteral("INSERT OR IGNORE INTO Stats(key, value) VALUES('tripSince','0')"),
        QStringLiteral("INSERT OR IGNORE INTO Stats(key, value) VALUES('lastLaunchAt','0')"),
        QStringLiteral("INSERT OR IGNORE INTO Stats(key, value) VALUES('lastLaunchVersion','')"),
        QStringLiteral("INSERT OR IGNORE INTO Stats(key, value) VALUES('schemaVersion','3')"),
    };
    for (const QString& statement : statements)
    {
        if (!snapCoveExec(statement, error))
        {
            return false;
        }
    }

    QSqlDatabase database = QSqlDatabase::database(snapCoveConnectionName_, false);
    const qint64 now = snapCoveNowSeconds();
    if (snapCoveStatValue(database, QStringLiteral("totalSince")) == 0)
    {
        snapCoveSetStatValue(database, QStringLiteral("totalSince"), now);
    }
    if (snapCoveStatValue(database, QStringLiteral("tripSince")) == 0)
    {
        snapCoveSetStatValue(database, QStringLiteral("tripSince"), now);
    }
    return true;
}

bool SnapCoveClipboardStorage::snapCoveHasColumn(const QString& table, const QString& column,
                                                 QString* error) const
{
    if (table.isEmpty() ||
        !std::all_of(table.cbegin(), table.cend(), [](QChar character)
                     { return character.isLetterOrNumber() || character == QLatin1Char('_'); }))
    {
        if (error)
        {
            *error = QStringLiteral("非法表名: %1").arg(table);
        }
        return false;
    }
    QSqlDatabase database = QSqlDatabase::database(snapCoveConnectionName_, false);
    QSqlQuery query(database);
    if (!query.exec(QStringLiteral("PRAGMA table_info(\"%1\")").arg(table)))
    {
        if (error)
        {
            *error = snapCoveSqlError(query);
        }
        return false;
    }
    while (query.next())
    {
        if (query.value(1).toString().compare(column, Qt::CaseInsensitive) == 0)
        {
            return true;
        }
    }
    return false;
}

bool SnapCoveClipboardStorage::snapCoveMigrate(QString* error)
{
    const struct
    {
        const char* column;
        const char* definition;
    } missingColumns[] = {
        {"globalShortCut", "INTEGER NOT NULL DEFAULT 0"},
        {"lastPasteDate", "INTEGER NOT NULL DEFAULT 0"},
        {"stickyClipOrder", "REAL NOT NULL DEFAULT -2147483647"},
        {"stickyClipGroupOrder", "REAL NOT NULL DEFAULT -2147483647"},
        {"MoveToGroupShortCut", "INTEGER NOT NULL DEFAULT 0"},
        {"GlobalMoveToGroupShortCut", "INTEGER NOT NULL DEFAULT 0"},
        {"sourceApp", "TEXT NOT NULL DEFAULT ''"},
        {"sourceTitle", "TEXT NOT NULL DEFAULT ''"},
    };
    for (const auto& column : missingColumns)
    {
        const QString name = QString::fromLatin1(column.column);
        QString columnError;
        if (snapCoveHasColumn(QStringLiteral("Main"), name, &columnError))
        {
            continue;
        }
        if (!columnError.isEmpty())
        {
            if (error)
            {
                *error = columnError;
            }
            return false;
        }
        if (!snapCoveExec(QStringLiteral("ALTER TABLE Main ADD COLUMN %1 %2")
                              .arg(name, QString::fromLatin1(column.definition)),
                          error))
        {
            return false;
        }
    }
    return snapCoveExec(
        QStringLiteral("INSERT OR IGNORE INTO Stats(key, value) VALUES('schemaVersion','%1')")
            .arg(snapCoveStorageSchemaVersion),
        error);
}

qint64 SnapCoveClipboardStorage::addClip(const SnapCoveClipboardItem& item, bool allowDuplicates,
                                         bool* duplicate, QString* error)
{
    if (duplicate)
    {
        *duplicate = false;
    }
    if (!snapCoveOpen_)
    {
        if (error)
        {
            *error = QStringLiteral("剪切板数据库未打开");
        }
        return -1;
    }

    QSqlDatabase database = QSqlDatabase::database(snapCoveConnectionName_, false);
    if (!database.transaction())
    {
        if (error)
        {
            *error = database.lastError().text();
        }
        return -1;
    }

    const quint32 crc = item.crc != 0 ? item.crc : snapCoveCrcForFormats(item.formats);
    qint64 existingId = 0;
    if (!item.isGroup)
    {
        QSqlQuery duplicateQuery(database);
        if (!allowDuplicates)
        {
            const qint64 textDuplicate =
                snapCoveFindTextDuplicate(database, snapCoveCanonicalText(item.formats), error);
            if (textDuplicate < 0)
            {
                database.rollback();
                return -1;
            }
            existingId = textDuplicate;
        }
        if (existingId <= 0 && !allowDuplicates)
        {
            duplicateQuery.prepare(
                QStringLiteral("SELECT lID FROM Main WHERE bIsGroup = 0 AND CRC = ? "
                               "ORDER BY lID DESC LIMIT 1"));
            duplicateQuery.addBindValue(static_cast<qint64>(crc));
            if (!duplicateQuery.exec())
            {
                database.rollback();
                if (error)
                {
                    *error = snapCoveSqlError(duplicateQuery);
                }
                return -1;
            }
            if (duplicateQuery.next())
            {
                existingId = duplicateQuery.value(0).toLongLong();
            }
        }
        else if (existingId <= 0)
        {
            duplicateQuery.prepare(QStringLiteral("SELECT lID, CRC FROM Main WHERE bIsGroup = 0 "
                                                  "ORDER BY lID DESC LIMIT 1"));
            if (duplicateQuery.exec() && duplicateQuery.next() &&
                duplicateQuery.value(1).toLongLong() == static_cast<qint64>(crc))
            {
                existingId = duplicateQuery.value(0).toLongLong();
            }
        }
    }

    if (existingId > 0)
    {
        QString bumpError;
        if (!bumpOrder(existingId, &bumpError))
        {
            database.rollback();
            if (error)
            {
                *error = bumpError;
            }
            return -1;
        }
        snapCoveAddStatValue(database, QStringLiteral("totalCopies"), 1);
        snapCoveAddStatValue(database, QStringLiteral("tripCopies"), 1);
        if (!database.commit())
        {
            if (error)
            {
                *error = database.lastError().text();
            }
            return -1;
        }
        if (duplicate)
        {
            *duplicate = true;
        }
        return existingId;
    }

    const double globalOrder =
        item.clipOrder > 0.0 ? item.clipOrder : snapCoveNextClipOrder(0, nullptr);
    const double groupOrder =
        item.clipGroupOrder > 0.0
            ? item.clipGroupOrder
            : (item.parentId > 0 ? snapCoveNextClipOrder(item.parentId, nullptr) : globalOrder);
    const qint64 createdSeconds =
        item.created.isValid() ? item.created.toSecsSinceEpoch() : snapCoveNowSeconds();

    QSqlQuery insert(database);
    insert.prepare(
        QStringLiteral("INSERT INTO Main(lDate, mText, lShortCut, lDontAutoDelete, CRC, bIsGroup, "
                       "lParentID, QuickPasteText, clipOrder, clipGroupOrder, globalShortCut, "
                       "lastPasteDate, stickyClipOrder, stickyClipGroupOrder, MoveToGroupShortCut, "
                       "GlobalMoveToGroupShortCut, sourceApp, sourceTitle) "
                       "VALUES(?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?)"));
    insert.addBindValue(createdSeconds);
    insert.addBindValue(snapCoveNonNull(item.text));
    insert.addBindValue(item.shortcut);
    insert.addBindValue(item.dontAutoDelete ? 1 : 0);
    insert.addBindValue(static_cast<qint64>(crc));
    insert.addBindValue(item.isGroup ? 1 : 0);
    insert.addBindValue(item.parentId);
    insert.addBindValue(snapCoveNonNull(item.quickPasteText));
    insert.addBindValue(globalOrder);
    insert.addBindValue(groupOrder);
    insert.addBindValue(item.globalShortcut ? 1 : 0);
    insert.addBindValue(item.lastPasteDate);
    insert.addBindValue(item.stickyClipOrder);
    insert.addBindValue(item.stickyClipGroupOrder);
    insert.addBindValue(item.moveToGroupShortcut);
    insert.addBindValue(item.globalMoveToGroupShortcut ? 1 : 0);
    insert.addBindValue(snapCoveNonNull(item.sourceApp));
    insert.addBindValue(snapCoveNonNull(item.sourceTitle));
    if (!insert.exec())
    {
        database.rollback();
        if (error)
        {
            *error = snapCoveSqlError(insert);
        }
        return -1;
    }

    const qint64 id = insert.lastInsertId().toLongLong();
    QVector<SnapCoveClipboardFormat> formats = item.formats;
    if (!item.isGroup && formats.isEmpty() && !item.text.isEmpty())
    {
        SnapCoveClipboardFormat format;
        format.name = QStringLiteral("CF_UNICODETEXT");
        format.data = QByteArray(reinterpret_cast<const char*>(item.text.utf16()),
                                 (item.text.size() + 1) * 2);
        formats.append(format);
    }
    QSqlQuery formatInsert(database);
    formatInsert.prepare(
        QStringLiteral("INSERT INTO Data(lParentID, strClipBoardFormat, ooData) VALUES(?, ?, ?)"));
    for (const SnapCoveClipboardFormat& format : formats)
    {
        formatInsert.bindValue(0, id);
        formatInsert.bindValue(1, snapCoveNonNull(format.name));
        formatInsert.bindValue(2, format.data);
        if (!formatInsert.exec())
        {
            database.rollback();
            if (error)
            {
                *error = snapCoveSqlError(formatInsert);
            }
            return -1;
        }
        formatInsert.finish();
    }

    if (!item.isGroup)
    {
        snapCoveAddStatValue(database, QStringLiteral("totalCopies"), 1);
        snapCoveAddStatValue(database, QStringLiteral("tripCopies"), 1);
    }
    if (!database.commit())
    {
        if (error)
        {
            *error = database.lastError().text();
        }
        return -1;
    }
    return id;
}

bool SnapCoveClipboardStorage::updateClip(qint64 id, const QString& text,
                                          const QString& quickPasteText,
                                          const QVector<SnapCoveClipboardFormat>& formats,
                                          QString* error)
{
    if (!snapCoveOpen_)
    {
        if (error)
        {
            *error = QStringLiteral("剪切板数据库未打开");
        }
        return false;
    }
    QSqlDatabase database = QSqlDatabase::database(snapCoveConnectionName_, false);
    if (!database.transaction())
    {
        if (error)
        {
            *error = database.lastError().text();
        }
        return false;
    }
    QSqlQuery update(database);
    update.prepare(
        QStringLiteral("UPDATE Main SET mText = ?, QuickPasteText = ?, CRC = ? WHERE lID = ?"));
    update.addBindValue(snapCoveNonNull(text));
    update.addBindValue(snapCoveNonNull(quickPasteText));
    update.addBindValue(static_cast<qint64>(snapCoveCrcForFormats(formats)));
    update.addBindValue(id);
    if (!update.exec())
    {
        database.rollback();
        if (error)
        {
            *error = snapCoveSqlError(update);
        }
        return false;
    }
    QSqlQuery removeFormats(database);
    removeFormats.prepare(QStringLiteral("DELETE FROM Data WHERE lParentID = ?"));
    removeFormats.addBindValue(id);
    if (!removeFormats.exec())
    {
        database.rollback();
        if (error)
        {
            *error = snapCoveSqlError(removeFormats);
        }
        return false;
    }
    QVector<SnapCoveClipboardFormat> storedFormats = formats;
    if (storedFormats.isEmpty() && !text.isEmpty())
    {
        SnapCoveClipboardFormat format;
        format.name = QStringLiteral("CF_UNICODETEXT");
        format.data =
            QByteArray(reinterpret_cast<const char*>(text.utf16()), (text.size() + 1) * 2);
        storedFormats.append(format);
    }
    QSqlQuery insert(database);
    insert.prepare(
        QStringLiteral("INSERT INTO Data(lParentID, strClipBoardFormat, ooData) VALUES(?, ?, ?)"));
    for (const SnapCoveClipboardFormat& format : storedFormats)
    {
        insert.bindValue(0, id);
        insert.bindValue(1, snapCoveNonNull(format.name));
        insert.bindValue(2, format.data);
        if (!insert.exec())
        {
            database.rollback();
            if (error)
            {
                *error = snapCoveSqlError(insert);
            }
            return false;
        }
        insert.finish();
    }
    if (!database.commit())
    {
        if (error)
        {
            *error = database.lastError().text();
        }
        return false;
    }
    return true;
}

bool SnapCoveClipboardStorage::updateClipMetadata(qint64 id, const QString& text,
                                                  const QString& quickPasteText,
                                                  bool dontAutoDelete, QString* error)
{
    if (!snapCoveOpen_)
    {
        if (error)
        {
            *error = QStringLiteral("剪切板数据库未打开");
        }
        return false;
    }
    QSqlDatabase database = QSqlDatabase::database(snapCoveConnectionName_, false);
    QSqlQuery query(database);
    query.prepare(QStringLiteral("UPDATE Main SET mText = ?, QuickPasteText = ?, "
                                 "lDontAutoDelete = ? WHERE lID = ?"));
    query.addBindValue(snapCoveNonNull(text));
    query.addBindValue(snapCoveNonNull(quickPasteText));
    query.addBindValue(dontAutoDelete ? 1 : 0);
    query.addBindValue(id);
    if (!query.exec())
    {
        if (error)
        {
            *error = snapCoveSqlError(query);
        }
        return false;
    }
    return true;
}

bool SnapCoveClipboardStorage::removeClip(qint64 id, QString* error)
{
    if (!snapCoveOpen_)
    {
        if (error)
        {
            *error = QStringLiteral("剪切板数据库未打开");
        }
        return false;
    }
    QSqlDatabase database = QSqlDatabase::database(snapCoveConnectionName_, false);
    QSqlQuery query(database);
    query.prepare(QStringLiteral("DELETE FROM Main WHERE lID = ?"));
    query.addBindValue(id);
    if (!query.exec())
    {
        if (error)
        {
            *error = snapCoveSqlError(query);
        }
        return false;
    }
    return true;
}

bool SnapCoveClipboardStorage::clearAll(QString* error)
{
    if (!snapCoveOpen_)
    {
        if (error)
        {
            *error = QStringLiteral("剪切板数据库未打开");
        }
        return false;
    }
    QSqlDatabase database = QSqlDatabase::database(snapCoveConnectionName_, false);
    if (!database.transaction())
    {
        if (error)
        {
            *error = database.lastError().text();
        }
        return false;
    }
    const QStringList statements = {
        QStringLiteral("DELETE FROM Data"),        QStringLiteral("DELETE FROM Main"),
        QStringLiteral("DELETE FROM CopyBuffers"), QStringLiteral("DELETE FROM Types"),
        QStringLiteral("DELETE FROM MainDeletes"),
    };
    for (const QString& statement : statements)
    {
        QSqlQuery query(database);
        if (!query.exec(statement))
        {
            database.rollback();
            if (error)
            {
                *error = snapCoveSqlError(query);
            }
            return false;
        }
    }
    if (!database.commit())
    {
        if (error)
        {
            *error = database.lastError().text();
        }
        return false;
    }
    return true;
}

bool SnapCoveClipboardStorage::markPasted(qint64 id, bool updateOrder, QString* error)
{
    if (!snapCoveOpen_)
    {
        if (error)
        {
            *error = QStringLiteral("剪切板数据库未打开");
        }
        return false;
    }
    QSqlDatabase database = QSqlDatabase::database(snapCoveConnectionName_, false);
    if (!database.transaction())
    {
        if (error)
        {
            *error = database.lastError().text();
        }
        return false;
    }
    qint64 parentId = 0;
    QSqlQuery parentQuery(database);
    parentQuery.prepare(QStringLiteral("SELECT lParentID FROM Main WHERE lID = ?"));
    parentQuery.addBindValue(id);
    if (parentQuery.exec() && parentQuery.next())
    {
        parentId = parentQuery.value(0).toLongLong();
    }
    const double globalOrder = snapCoveNextClipOrder(0, nullptr);
    const double groupOrder = parentId > 0 ? snapCoveNextClipOrder(parentId, nullptr) : globalOrder;
    QSqlQuery update(database);
    if (updateOrder)
    {
        update.prepare(
            QStringLiteral("UPDATE Main SET lastPasteDate = ?, clipOrder = ?, clipGroupOrder = ? "
                           "WHERE lID = ?"));
        update.addBindValue(snapCoveNowSeconds());
        update.addBindValue(globalOrder);
        update.addBindValue(groupOrder);
        update.addBindValue(id);
    }
    else
    {
        update.prepare(QStringLiteral("UPDATE Main SET lastPasteDate = ? WHERE lID = ?"));
        update.addBindValue(snapCoveNowSeconds());
        update.addBindValue(id);
    }
    if (!update.exec())
    {
        database.rollback();
        if (error)
        {
            *error = snapCoveSqlError(update);
        }
        return false;
    }
    snapCoveAddStatValue(database, QStringLiteral("totalPastes"), 1);
    snapCoveAddStatValue(database, QStringLiteral("tripPastes"), 1);
    if (!database.commit())
    {
        if (error)
        {
            *error = database.lastError().text();
        }
        return false;
    }
    return true;
}

SnapCoveClipboardItem SnapCoveClipboardStorage::snapCoveReadItem(const QSqlQuery& query,
                                                                 bool loadFormats,
                                                                 QString* error) const
{
    SnapCoveClipboardItem item;
    item.id = query.value(0).toLongLong();
    const qint64 seconds = query.value(1).toLongLong();
    if (seconds > 0)
    {
        item.created = QDateTime::fromSecsSinceEpoch(seconds);
    }
    item.text = query.value(2).toString();
    item.shortcut = query.value(3).toLongLong();
    item.dontAutoDelete = query.value(4).toInt() != 0;
    item.crc = static_cast<quint32>(query.value(5).toLongLong());
    item.isGroup = query.value(6).toInt() != 0;
    item.parentId = query.value(7).toLongLong();
    item.quickPasteText = query.value(8).toString();
    item.clipOrder = query.value(9).toDouble();
    item.clipGroupOrder = query.value(10).toDouble();
    item.globalShortcut = query.value(11).toInt() != 0;
    item.lastPasteDate = query.value(12).toLongLong();
    item.stickyClipOrder = query.value(13).toDouble();
    item.stickyClipGroupOrder = query.value(14).toDouble();
    item.moveToGroupShortcut = query.value(15).toLongLong();
    item.globalMoveToGroupShortcut = query.value(16).toInt() != 0;
    item.sourceApp = query.value(17).toString();
    item.sourceTitle = query.value(18).toString();
    if (loadFormats)
    {
        item.formats = snapCoveReadFormats(item.id, error);
    }
    return item;
}

QVector<SnapCoveClipboardFormat> SnapCoveClipboardStorage::snapCoveReadFormats(qint64 id,
                                                                               QString* error) const
{
    QVector<SnapCoveClipboardFormat> formats;
    QSqlDatabase database = QSqlDatabase::database(snapCoveConnectionName_, false);
    QSqlQuery query(database);
    query.prepare(QStringLiteral(
        "SELECT strClipBoardFormat, ooData FROM Data WHERE lParentID = ? ORDER BY lID ASC"));
    query.addBindValue(id);
    if (!query.exec())
    {
        if (error)
        {
            *error = snapCoveSqlError(query);
        }
        return formats;
    }
    while (query.next())
    {
        SnapCoveClipboardFormat format;
        format.name = query.value(0).toString();
        format.data = query.value(1).toByteArray();
        formats.append(format);
    }
    return formats;
}

std::optional<SnapCoveClipboardItem> SnapCoveClipboardStorage::item(qint64 id, bool loadFormats,
                                                                    QString* error) const
{
    if (!snapCoveOpen_)
    {
        if (error)
        {
            *error = QStringLiteral("剪切板数据库未打开");
        }
        return std::nullopt;
    }
    QSqlDatabase database = QSqlDatabase::database(snapCoveConnectionName_, false);
    QSqlQuery query(database);
    query.prepare(
        QStringLiteral("SELECT %1 FROM Main WHERE lID = ?").arg(snapCoveTableColumnsSql()));
    query.addBindValue(id);
    if (!query.exec())
    {
        if (error)
        {
            *error = snapCoveSqlError(query);
        }
        return std::nullopt;
    }
    if (!query.next())
    {
        return std::nullopt;
    }
    return snapCoveReadItem(query, loadFormats, error);
}

QVector<SnapCoveClipboardFormat> SnapCoveClipboardStorage::formats(qint64 id, QString* error) const
{
    return snapCoveReadFormats(id, error);
}

QImage SnapCoveClipboardStorage::image(qint64 id, QString* error) const
{
    if (!snapCoveOpen_)
    {
        if (error)
        {
            *error = QStringLiteral("剪切板数据库未打开");
        }
        return {};
    }
    QSqlDatabase database = QSqlDatabase::database(snapCoveConnectionName_, false);
    QSqlQuery query(database);
    query.prepare(QStringLiteral(
        "SELECT strClipBoardFormat, ooData FROM Data WHERE lParentID = ? AND "
        "(strClipBoardFormat LIKE 'image/%' COLLATE NOCASE OR "
        "strClipBoardFormat COLLATE NOCASE IN "
        "('CF_DIB', 'CF_DIBV5', 'CF_BITMAP', 'CF_TIFF', 'PNG', 'JFIF', 'JPEG', 'GIF', 'TIFF')) "
        "ORDER BY lID ASC"));
    query.addBindValue(id);
    if (!query.exec())
    {
        if (error)
        {
            *error = snapCoveSqlError(query);
        }
        return {};
    }
    QVector<SnapCoveClipboardFormat> imageFormats;
    while (query.next())
    {
        SnapCoveClipboardFormat format;
        format.name = query.value(0).toString();
        format.data = query.value(1).toByteArray();
        imageFormats.append(format);
    }
    return snapCoveClipboardImageFromFormats(imageFormats);
}

QString SnapCoveClipboardStorage::snapCoveBuildWhere(const SnapCoveClipboardQuery& query,
                                                     QVariantList* values) const
{
    QString where = QStringLiteral(" WHERE 1 = 1");
    if (!query.includeGroups)
    {
        where += QStringLiteral(" AND bIsGroup = 0");
    }
    if (query.parentId > 0)
    {
        where += QStringLiteral(" AND lParentID = ?");
        values->append(query.parentId);
    }
    else if (query.topLevelOnly)
    {
        where += QStringLiteral(" AND lParentID <= 0");
    }

    const QString search = query.search.trimmed();
    if (search.isEmpty() ||
        query.searchMode.compare(QStringLiteral("regex"), Qt::CaseInsensitive) == 0)
    {
        return where;
    }

    const bool wildcard =
        query.searchMode.compare(QStringLiteral("wildcard"), Qt::CaseInsensitive) == 0;
    const QString pattern =
        QStringLiteral("%") + snapCoveEscapeLike(search, wildcard) + QStringLiteral("%");
    const QString scope = query.searchScope.toLower();
    const QString descriptionClause = QStringLiteral("mText LIKE ? ESCAPE '\\'");
    const QString quickClause = QStringLiteral("QuickPasteText LIKE ? ESCAPE '\\'");
    const QString fullTextClause = QStringLiteral(
        "EXISTS(SELECT 1 FROM Data d WHERE d.lParentID = Main.lID "
        "AND lower(d.strClipBoardFormat) IN ('cf_text','cf_unicodetext','html format',"
        "'rich text format') AND CAST(d.ooData AS TEXT) LIKE ? ESCAPE '\\')");

    if (scope == QStringLiteral("description"))
    {
        where += QStringLiteral(" AND ") + descriptionClause;
        values->append(pattern);
    }
    else if (scope == QStringLiteral("quick"))
    {
        where += QStringLiteral(" AND ") + quickClause;
        values->append(pattern);
    }
    else if (scope == QStringLiteral("fulltext"))
    {
        where += QStringLiteral(" AND ") + fullTextClause;
        values->append(pattern);
    }
    else
    {
        where += QStringLiteral(" AND (") + descriptionClause + QStringLiteral(" OR ") +
                 quickClause + QStringLiteral(" OR ") + fullTextClause + QLatin1Char(')');
        values->append(pattern);
        values->append(pattern);
        values->append(pattern);
    }
    return where;
}

QString SnapCoveClipboardStorage::snapCoveBuildOrder(const SnapCoveClipboardQuery& query) const
{
    const QString sort = query.sort.toLower();
    const bool grouped = query.parentId > 0;
    const QString stickyColumn =
        grouped ? QStringLiteral("stickyClipGroupOrder") : QStringLiteral("stickyClipOrder");
    const QString orderColumn =
        grouped ? QStringLiteral("clipGroupOrder") : QStringLiteral("clipOrder");
    const QString stickyPrefix =
        QStringLiteral("(%1 > %2) DESC, bIsGroup ASC, ")
            .arg(stickyColumn, QString::number(SnapCoveClipboardInvalidSticky, 'g', 12));
    if (sort == QStringLiteral("oldest"))
    {
        return QStringLiteral(" ORDER BY ") + stickyPrefix + orderColumn +
               QStringLiteral(" ASC, lID ASC");
    }
    if (sort == QStringLiteral("alpha"))
    {
        return QStringLiteral(" ORDER BY ") + stickyPrefix +
               QStringLiteral("mText COLLATE NOCASE ASC, lID ASC");
    }
    if (sort == QStringLiteral("pasted"))
    {
        return QStringLiteral(" ORDER BY ") + stickyPrefix +
               QStringLiteral("lastPasteDate DESC, ") + orderColumn +
               QStringLiteral(" DESC, lID DESC");
    }
    return QStringLiteral(" ORDER BY ") + stickyPrefix + orderColumn +
           QStringLiteral(" DESC, lID DESC");
}

QVector<SnapCoveClipboardItem> SnapCoveClipboardStorage::items(const SnapCoveClipboardQuery& query,
                                                               QString* error) const
{
    QVector<SnapCoveClipboardItem> result;
    if (!snapCoveOpen_)
    {
        if (error)
        {
            *error = QStringLiteral("剪切板数据库未打开");
        }
        return result;
    }
    QSqlDatabase database = QSqlDatabase::database(snapCoveConnectionName_, false);
    QVariantList values;
    const QString where = snapCoveBuildWhere(query, &values);
    const QString order = snapCoveBuildOrder(query);
    const bool regexMode =
        query.searchMode.compare(QStringLiteral("regex"), Qt::CaseInsensitive) == 0 &&
        !query.search.trimmed().isEmpty();

    QString sql =
        QStringLiteral("SELECT %1 FROM Main %2 %3").arg(snapCoveTableColumnsSql(), where, order);
    if (!regexMode && query.limit >= 0)
    {
        sql +=
            QStringLiteral(" LIMIT %1 OFFSET %2").arg(query.limit).arg(std::max(0, query.offset));
    }
    QSqlQuery sqlQuery(database);
    sqlQuery.prepare(sql);
    for (const QVariant& value : values)
    {
        sqlQuery.addBindValue(value);
    }
    if (!sqlQuery.exec())
    {
        if (error)
        {
            *error = snapCoveSqlError(sqlQuery);
        }
        return result;
    }
    while (sqlQuery.next())
    {
        result.append(snapCoveReadItem(sqlQuery, false, nullptr));
    }

    if (regexMode)
    {
        QRegularExpression expression(query.search, QRegularExpression::CaseInsensitiveOption);
        if (!expression.isValid())
        {
            expression.setPattern(QRegularExpression::escape(query.search));
        }
        const bool searchFormats =
            query.searchScope.compare(QStringLiteral("all"), Qt::CaseInsensitive) == 0 ||
            query.searchScope.compare(QStringLiteral("fulltext"), Qt::CaseInsensitive) == 0;
        QVector<SnapCoveClipboardItem> filtered;
        for (const SnapCoveClipboardItem& candidate : result)
        {
            bool matches = expression.match(candidate.text).hasMatch() ||
                           expression.match(candidate.quickPasteText).hasMatch() ||
                           expression.match(candidate.sourceApp).hasMatch();
            if (!matches && searchFormats)
            {
                const QVector<SnapCoveClipboardFormat> formatList =
                    snapCoveReadFormats(candidate.id, nullptr);
                matches = expression.match(snapCoveClipboardTextFromFormats(formatList)).hasMatch();
            }
            if (matches)
            {
                filtered.append(candidate);
            }
        }
        result = filtered;
        if (query.limit >= 0)
        {
            const int offset = std::max(0, query.offset);
            result = offset >= result.size() ? QVector<SnapCoveClipboardItem>()
                                             : result.mid(offset, query.limit);
        }
    }
    return result;
}

int SnapCoveClipboardStorage::count(const SnapCoveClipboardQuery& query, QString* error) const
{
    if (!snapCoveOpen_)
    {
        if (error)
        {
            *error = QStringLiteral("剪切板数据库未打开");
        }
        return 0;
    }
    if (query.searchMode.compare(QStringLiteral("regex"), Qt::CaseInsensitive) == 0 &&
        !query.search.trimmed().isEmpty())
    {
        SnapCoveClipboardQuery countQuery = query;
        countQuery.limit = -1;
        countQuery.offset = 0;
        return items(countQuery, error).size();
    }
    QSqlDatabase database = QSqlDatabase::database(snapCoveConnectionName_, false);
    QVariantList values;
    const QString where = snapCoveBuildWhere(query, &values);
    QSqlQuery sqlQuery(database);
    sqlQuery.prepare(QStringLiteral("SELECT COUNT(*) FROM Main %1").arg(where));
    for (const QVariant& value : values)
    {
        sqlQuery.addBindValue(value);
    }
    if (!sqlQuery.exec() || !sqlQuery.next())
    {
        if (error)
        {
            *error = snapCoveSqlError(sqlQuery);
        }
        return 0;
    }
    return sqlQuery.value(0).toInt();
}

qint64 SnapCoveClipboardStorage::findByCrc(quint32 crc, QString* error) const
{
    if (!snapCoveOpen_)
    {
        if (error)
        {
            *error = QStringLiteral("剪切板数据库未打开");
        }
        return 0;
    }
    QSqlDatabase database = QSqlDatabase::database(snapCoveConnectionName_, false);
    QSqlQuery query(database);
    query.prepare(QStringLiteral(
        "SELECT lID FROM Main WHERE bIsGroup = 0 AND CRC = ? ORDER BY lID DESC LIMIT 1"));
    query.addBindValue(static_cast<qint64>(crc));
    if (!query.exec())
    {
        if (error)
        {
            *error = snapCoveSqlError(query);
        }
        return 0;
    }
    return query.next() ? query.value(0).toLongLong() : 0;
}

double SnapCoveClipboardStorage::snapCoveNextClipOrder(qint64 parentId, QString* error) const
{
    QSqlDatabase database = QSqlDatabase::database(snapCoveConnectionName_, false);
    QSqlQuery query(database);
    if (parentId > 0)
    {
        query.prepare(QStringLiteral(
            "SELECT IFNULL(MAX(clipGroupOrder), 0) + 1 FROM Main WHERE lParentID = ?"));
        query.addBindValue(parentId);
    }
    else
    {
        query.prepare(QStringLiteral("SELECT IFNULL(MAX(clipOrder), 0) + 1 FROM Main"));
    }
    if (!query.exec() || !query.next())
    {
        if (error)
        {
            *error = snapCoveSqlError(query);
        }
        return 1.0;
    }
    return query.value(0).toDouble();
}

bool SnapCoveClipboardStorage::bumpOrder(qint64 id, QString* error)
{
    if (!snapCoveOpen_)
    {
        if (error)
        {
            *error = QStringLiteral("剪切板数据库未打开");
        }
        return false;
    }
    QSqlDatabase database = QSqlDatabase::database(snapCoveConnectionName_, false);
    qint64 parentId = 0;
    QSqlQuery parentQuery(database);
    parentQuery.prepare(QStringLiteral("SELECT lParentID FROM Main WHERE lID = ?"));
    parentQuery.addBindValue(id);
    if (parentQuery.exec() && parentQuery.next())
    {
        parentId = parentQuery.value(0).toLongLong();
    }
    const double globalOrder = snapCoveNextClipOrder(0, nullptr);
    const double groupOrder = parentId > 0 ? snapCoveNextClipOrder(parentId, nullptr) : globalOrder;
    QSqlQuery update(database);
    update.prepare(
        QStringLiteral("UPDATE Main SET clipOrder = ?, clipGroupOrder = ? WHERE lID = ?"));
    update.addBindValue(globalOrder);
    update.addBindValue(groupOrder);
    update.addBindValue(id);
    if (!update.exec())
    {
        if (error)
        {
            *error = snapCoveSqlError(update);
        }
        return false;
    }
    return true;
}

bool SnapCoveClipboardStorage::moveClip(qint64 id, SnapCoveClipboardMove move, QString* error)
{
    if (!snapCoveOpen_)
    {
        if (error)
        {
            *error = QStringLiteral("剪切板数据库未打开");
        }
        return false;
    }
    QSqlDatabase database = QSqlDatabase::database(snapCoveConnectionName_, false);
    QSqlQuery info(database);
    info.prepare(QStringLiteral("SELECT bIsGroup, lParentID, stickyClipOrder, stickyClipGroupOrder "
                                "FROM Main WHERE lID = ?"));
    info.addBindValue(id);
    if (!info.exec())
    {
        if (error)
        {
            *error = snapCoveSqlError(info);
        }
        return false;
    }
    if (!info.next())
    {
        if (error)
        {
            *error = QStringLiteral("剪切项不存在");
        }
        return false;
    }
    if (info.value(0).toInt() != 0)
    {
        if (error)
        {
            *error = QStringLiteral("分组节点不支持普通排序");
        }
        return false;
    }
    if (info.value(2).toDouble() > SnapCoveClipboardInvalidSticky ||
        info.value(3).toDouble() > SnapCoveClipboardInvalidSticky)
    {
        if (error)
        {
            *error = QStringLiteral("固定项不参与普通排序，请先取消固定");
        }
        return false;
    }

    const qint64 parentId = info.value(1).toLongLong();
    info.finish();
    const bool grouped = parentId > 0;
    const QString orderColumn =
        grouped ? QStringLiteral("clipGroupOrder") : QStringLiteral("clipOrder");
    const QString parentClause =
        grouped ? QStringLiteral("lParentID = ?") : QStringLiteral("lParentID <= 0");
    QSqlQuery rows(database);
    rows.prepare(QStringLiteral("SELECT lID, %1 FROM Main WHERE bIsGroup = 0 "
                                "AND stickyClipOrder = ? AND stickyClipGroupOrder = ? AND %2 "
                                "ORDER BY %1 DESC, lID DESC")
                     .arg(orderColumn, parentClause));
    rows.addBindValue(SnapCoveClipboardInvalidSticky);
    rows.addBindValue(SnapCoveClipboardInvalidSticky);
    if (grouped)
    {
        rows.addBindValue(parentId);
    }
    if (!rows.exec())
    {
        if (error)
        {
            *error = snapCoveSqlError(rows);
        }
        return false;
    }

    QVector<qint64> ids;
    while (rows.next())
    {
        ids.append(rows.value(0).toLongLong());
    }
    rows.finish();
    const int index = static_cast<int>(ids.indexOf(id));
    if (index < 0)
    {
        if (error)
        {
            *error = QStringLiteral("剪切项不在可排序列表中");
        }
        return false;
    }
    const int count = static_cast<int>(ids.size());

    int target = index;
    switch (move)
    {
    case SnapCoveClipboardMove::Up:
        target = std::max(0, index - 1);
        break;
    case SnapCoveClipboardMove::Down:
        target = std::min(count - 1, index + 1);
        break;
    case SnapCoveClipboardMove::Top:
        target = 0;
        break;
    case SnapCoveClipboardMove::Bottom:
        target = count - 1;
        break;
    }
    if (target == index)
    {
        if (error)
        {
            error->clear();
        }
        return true;
    }
    if (!database.transaction())
    {
        if (error)
        {
            *error = database.lastError().text();
        }
        return false;
    }

    ids.removeAt(index);
    ids.insert(target, id);
    QSqlQuery maxQuery(database);
    if (grouped)
    {
        maxQuery.prepare(
            QStringLiteral("SELECT IFNULL(MAX(clipGroupOrder), 0) FROM Main WHERE lParentID = ?"));
        maxQuery.addBindValue(parentId);
    }
    else
    {
        maxQuery.prepare(QStringLiteral("SELECT IFNULL(MAX(clipOrder), 0) FROM Main"));
    }
    if (!maxQuery.exec() || !maxQuery.next())
    {
        database.rollback();
        if (error)
        {
            *error = snapCoveSqlError(maxQuery);
        }
        return false;
    }
    const double base = maxQuery.value(0).toDouble() + ids.size();
    QSqlQuery update(database);
    update.prepare(QStringLiteral("UPDATE Main SET %1 = ? WHERE lID = ?").arg(orderColumn));
    for (int position = 0; position < ids.size(); ++position)
    {
        update.bindValue(0, base - position);
        update.bindValue(1, ids.at(position));
        if (!update.exec())
        {
            database.rollback();
            if (error)
            {
                *error = snapCoveSqlError(update);
            }
            return false;
        }
        update.finish();
    }
    if (!database.commit())
    {
        if (error)
        {
            *error = database.lastError().text();
        }
        return false;
    }
    if (error)
    {
        error->clear();
    }
    return true;
}

qint64 SnapCoveClipboardStorage::createGroup(const QString& name, qint64 parentId, QString* error)
{
    SnapCoveClipboardItem group;
    group.isGroup = true;
    group.text = name.trimmed();
    group.parentId = std::max<qint64>(0, parentId);
    group.created = QDateTime::currentDateTime();
    return addClip(group, true, nullptr, error);
}

bool SnapCoveClipboardStorage::moveToGroup(qint64 id, qint64 parentId, QString* error)
{
    if (!snapCoveOpen_)
    {
        if (error)
        {
            *error = QStringLiteral("剪切板数据库未打开");
        }
        return false;
    }
    QSqlDatabase database = QSqlDatabase::database(snapCoveConnectionName_, false);
    const qint64 target = std::max<qint64>(0, parentId);
    const double groupOrder = snapCoveNextClipOrder(target, nullptr);
    QSqlQuery query(database);
    query.prepare(
        QStringLiteral("UPDATE Main SET lParentID = ?, clipGroupOrder = ? WHERE lID = ?"));
    query.addBindValue(target);
    query.addBindValue(groupOrder);
    query.addBindValue(id);
    if (!query.exec())
    {
        if (error)
        {
            *error = snapCoveSqlError(query);
        }
        return false;
    }
    return true;
}

bool SnapCoveClipboardStorage::removeGroup(qint64 id, QString* error)
{
    if (!snapCoveOpen_)
    {
        if (error)
        {
            *error = QStringLiteral("剪切板数据库未打开");
        }
        return false;
    }
    QSqlDatabase database = QSqlDatabase::database(snapCoveConnectionName_, false);
    if (!database.transaction())
    {
        if (error)
        {
            *error = database.lastError().text();
        }
        return false;
    }
    qint64 parentId = 0;
    QSqlQuery parentQuery(database);
    parentQuery.prepare(
        QStringLiteral("SELECT lParentID FROM Main WHERE lID = ? AND bIsGroup = 1"));
    parentQuery.addBindValue(id);
    if (parentQuery.exec() && parentQuery.next())
    {
        parentId = parentQuery.value(0).toLongLong();
    }
    const QStringList statements = {
        QStringLiteral("UPDATE Main SET lParentID = %1 WHERE lParentID = %2 AND bIsGroup = 0")
            .arg(parentId)
            .arg(id),
        QStringLiteral("UPDATE Main SET lParentID = %1 WHERE lParentID = %2 AND bIsGroup = 1")
            .arg(parentId)
            .arg(id),
        QStringLiteral("DELETE FROM Main WHERE lID = %1 AND bIsGroup = 1").arg(id),
    };
    for (const QString& statement : statements)
    {
        QSqlQuery query(database);
        if (!query.exec(statement))
        {
            database.rollback();
            if (error)
            {
                *error = snapCoveSqlError(query);
            }
            return false;
        }
    }
    if (!database.commit())
    {
        if (error)
        {
            *error = database.lastError().text();
        }
        return false;
    }
    return true;
}

QVector<SnapCoveClipboardItem> SnapCoveClipboardStorage::groups(QString* error) const
{
    QVector<SnapCoveClipboardItem> result;
    if (!snapCoveOpen_)
    {
        if (error)
        {
            *error = QStringLiteral("剪切板数据库未打开");
        }
        return result;
    }
    QSqlDatabase database = QSqlDatabase::database(snapCoveConnectionName_, false);
    QSqlQuery query(database);
    if (!query.exec(QStringLiteral("SELECT %1 FROM Main WHERE bIsGroup = 1 "
                                   "ORDER BY mText COLLATE NOCASE ASC")
                        .arg(snapCoveTableColumnsSql())))
    {
        if (error)
        {
            *error = snapCoveSqlError(query);
        }
        return result;
    }
    while (query.next())
    {
        result.append(snapCoveReadItem(query, false, nullptr));
    }
    return result;
}

QString SnapCoveClipboardStorage::groupName(qint64 id) const
{
    if (!snapCoveOpen_ || id <= 0)
    {
        return {};
    }
    QSqlDatabase database = QSqlDatabase::database(snapCoveConnectionName_, false);
    QSqlQuery query(database);
    query.prepare(QStringLiteral("SELECT mText FROM Main WHERE lID = ? AND bIsGroup = 1"));
    query.addBindValue(id);
    if (query.exec() && query.next())
    {
        return query.value(0).toString();
    }
    return {};
}

bool SnapCoveClipboardStorage::setSticky(qint64 id, SnapCoveClipboardSticky sticky, QString* error)
{
    if (!snapCoveOpen_)
    {
        if (error)
        {
            *error = QStringLiteral("剪切板数据库未打开");
        }
        return false;
    }
    QSqlDatabase database = QSqlDatabase::database(snapCoveConnectionName_, false);
    qint64 parentId = 0;
    QSqlQuery parentQuery(database);
    parentQuery.prepare(QStringLiteral("SELECT lParentID FROM Main WHERE lID = ?"));
    parentQuery.addBindValue(id);
    if (parentQuery.exec() && parentQuery.next())
    {
        parentId = parentQuery.value(0).toLongLong();
    }

    double value = SnapCoveClipboardInvalidSticky;
    double groupValue = SnapCoveClipboardInvalidSticky;
    if (sticky != SnapCoveClipboardSticky::None)
    {
        const QString sentinel = QString::number(SnapCoveClipboardInvalidSticky, 'g', 12);
        QSqlQuery maxQuery(database);
        maxQuery.prepare(
            QStringLiteral("SELECT MAX(stickyClipOrder) FROM Main WHERE stickyClipOrder > %1")
                .arg(sentinel));
        maxQuery.exec();
        const double maximum = maxQuery.next() && !maxQuery.value(0).isNull()
                                   ? maxQuery.value(0).toDouble()
                                   : SnapCoveClipboardInvalidSticky;
        QSqlQuery minQuery(database);
        minQuery.prepare(
            QStringLiteral("SELECT MIN(stickyClipOrder) FROM Main WHERE stickyClipOrder > %1")
                .arg(sentinel));
        minQuery.exec();
        const double minimum = minQuery.next() && !minQuery.value(0).isNull()
                                   ? minQuery.value(0).toDouble()
                                   : SnapCoveClipboardInvalidSticky;
        if (sticky == SnapCoveClipboardSticky::Top || sticky == SnapCoveClipboardSticky::ReplaceTop)
        {
            value = maximum > SnapCoveClipboardInvalidSticky ? maximum + 1.0 : 1.0;
        }
        else if (sticky == SnapCoveClipboardSticky::Last)
        {
            value = minimum > SnapCoveClipboardInvalidSticky
                        ? std::max(minimum - 1.0, SnapCoveClipboardInvalidSticky + 1.0)
                        : 1.0;
        }

        if (parentId > 0)
        {
            QSqlQuery groupMaxQuery(database);
            groupMaxQuery.prepare(
                QStringLiteral("SELECT MAX(stickyClipGroupOrder) FROM Main WHERE lParentID = ? "
                               "AND stickyClipGroupOrder > %1")
                    .arg(sentinel));
            groupMaxQuery.addBindValue(parentId);
            groupMaxQuery.exec();
            const double groupMaximum = groupMaxQuery.next() && !groupMaxQuery.value(0).isNull()
                                            ? groupMaxQuery.value(0).toDouble()
                                            : SnapCoveClipboardInvalidSticky;
            if (sticky == SnapCoveClipboardSticky::Last)
            {
                QSqlQuery groupMinQuery(database);
                groupMinQuery.prepare(
                    QStringLiteral("SELECT MIN(stickyClipGroupOrder) FROM Main WHERE lParentID = ? "
                                   "AND stickyClipGroupOrder > %1")
                        .arg(sentinel));
                groupMinQuery.addBindValue(parentId);
                groupMinQuery.exec();
                const double groupMinimum = groupMinQuery.next() && !groupMinQuery.value(0).isNull()
                                                ? groupMinQuery.value(0).toDouble()
                                                : SnapCoveClipboardInvalidSticky;
                groupValue =
                    groupMinimum > SnapCoveClipboardInvalidSticky
                        ? std::max(groupMinimum - 1.0, SnapCoveClipboardInvalidSticky + 1.0)
                        : 1.0;
            }
            else
            {
                groupValue =
                    groupMaximum > SnapCoveClipboardInvalidSticky ? groupMaximum + 1.0 : 1.0;
            }
        }
        else
        {
            groupValue = value;
        }
    }

    if (sticky == SnapCoveClipboardSticky::ReplaceTop)
    {
        const QString sentinel = QString::number(SnapCoveClipboardInvalidSticky, 'g', 12);
        QSqlQuery topQuery(database);
        topQuery.prepare(
            QStringLiteral("SELECT lID FROM Main WHERE stickyClipOrder > %1 AND lID <> ? "
                           "ORDER BY stickyClipOrder DESC LIMIT 1")
                .arg(sentinel));
        topQuery.addBindValue(id);
        if (topQuery.exec() && topQuery.next())
        {
            QSqlQuery reset(database);
            reset.prepare(QStringLiteral("UPDATE Main SET stickyClipOrder = ? WHERE lID = ?"));
            reset.addBindValue(SnapCoveClipboardInvalidSticky);
            reset.addBindValue(topQuery.value(0).toLongLong());
            reset.exec();
        }
    }

    QSqlQuery update(database);
    update.prepare(QStringLiteral(
        "UPDATE Main SET stickyClipOrder = ?, stickyClipGroupOrder = ? WHERE lID = ?"));
    update.addBindValue(value);
    update.addBindValue(groupValue);
    update.addBindValue(id);
    if (!update.exec())
    {
        if (error)
        {
            *error = snapCoveSqlError(update);
        }
        return false;
    }
    return true;
}

bool SnapCoveClipboardStorage::setDontAutoDelete(qint64 id, bool dontAutoDelete, QString* error)
{
    if (!snapCoveOpen_)
    {
        if (error)
        {
            *error = QStringLiteral("剪切板数据库未打开");
        }
        return false;
    }
    QSqlDatabase database = QSqlDatabase::database(snapCoveConnectionName_, false);
    QSqlQuery query(database);
    query.prepare(QStringLiteral("UPDATE Main SET lDontAutoDelete = ? WHERE lID = ?"));
    query.addBindValue(dontAutoDelete ? 1 : 0);
    query.addBindValue(id);
    if (!query.exec())
    {
        if (error)
        {
            *error = snapCoveSqlError(query);
        }
        return false;
    }
    return true;
}

bool SnapCoveClipboardStorage::setQuickPasteText(qint64 id, const QString& text, QString* error)
{
    if (!snapCoveOpen_)
    {
        if (error)
        {
            *error = QStringLiteral("剪切板数据库未打开");
        }
        return false;
    }
    QSqlDatabase database = QSqlDatabase::database(snapCoveConnectionName_, false);
    QSqlQuery query(database);
    query.prepare(QStringLiteral("UPDATE Main SET QuickPasteText = ? WHERE lID = ?"));
    query.addBindValue(snapCoveNonNull(text));
    query.addBindValue(id);
    if (!query.exec())
    {
        if (error)
        {
            *error = snapCoveSqlError(query);
        }
        return false;
    }
    return true;
}

bool SnapCoveClipboardStorage::setClipShortcut(qint64 id, qint64 shortcut, bool global,
                                               QString* error)
{
    if (!snapCoveOpen_)
    {
        if (error)
        {
            *error = QStringLiteral("剪切板数据库未打开");
        }
        return false;
    }
    QSqlDatabase database = QSqlDatabase::database(snapCoveConnectionName_, false);
    QSqlQuery query(database);
    query.prepare(
        QStringLiteral("UPDATE Main SET lShortCut = ?, globalShortCut = ? WHERE lID = ?"));
    query.addBindValue(shortcut);
    query.addBindValue(global ? 1 : 0);
    query.addBindValue(id);
    if (!query.exec())
    {
        if (error)
        {
            *error = snapCoveSqlError(query);
        }
        return false;
    }
    return true;
}

bool SnapCoveClipboardStorage::setClipProperties(qint64 id, const QString& quickPasteText,
                                                 bool dontAutoDelete, qint64 shortcut,
                                                 bool globalShortcut, QString* error)
{
    if (!snapCoveOpen_)
    {
        if (error)
        {
            *error = QStringLiteral("剪切板数据库未打开");
        }
        return false;
    }
    QSqlDatabase database = QSqlDatabase::database(snapCoveConnectionName_, false);
    QSqlQuery exists(database);
    exists.prepare(QStringLiteral("SELECT lID FROM Main WHERE lID = ?"));
    exists.addBindValue(id);
    if (!exists.exec())
    {
        if (error)
        {
            *error = snapCoveSqlError(exists);
        }
        return false;
    }
    if (!exists.next())
    {
        if (error)
        {
            *error = QStringLiteral("剪切项不存在");
        }
        return false;
    }
    if (!database.transaction())
    {
        if (error)
        {
            *error = database.lastError().text();
        }
        return false;
    }
    QSqlQuery update(database);
    update.prepare(
        QStringLiteral("UPDATE Main SET QuickPasteText = ?, lDontAutoDelete = ?, lShortCut = ?, "
                       "globalShortCut = ? WHERE lID = ?"));
    update.addBindValue(snapCoveNonNull(quickPasteText));
    update.addBindValue(dontAutoDelete ? 1 : 0);
    update.addBindValue(shortcut);
    update.addBindValue(globalShortcut ? 1 : 0);
    update.addBindValue(id);
    if (!update.exec())
    {
        database.rollback();
        if (error)
        {
            *error = snapCoveSqlError(update);
        }
        return false;
    }
    if (!database.commit())
    {
        if (error)
        {
            *error = database.lastError().text();
        }
        return false;
    }
    if (error)
    {
        error->clear();
    }
    return true;
}

bool SnapCoveClipboardStorage::deleteClipData(qint64 id, QString* error)
{
    if (!snapCoveOpen_)
    {
        if (error)
        {
            *error = QStringLiteral("剪切板数据库未打开");
        }
        return false;
    }
    QSqlDatabase database = QSqlDatabase::database(snapCoveConnectionName_, false);
    QSqlQuery exists(database);
    exists.prepare(QStringLiteral("SELECT lID FROM Main WHERE lID = ?"));
    exists.addBindValue(id);
    if (!exists.exec())
    {
        if (error)
        {
            *error = snapCoveSqlError(exists);
        }
        return false;
    }
    if (!exists.next())
    {
        if (error)
        {
            *error = QStringLiteral("剪切项不存在");
        }
        return false;
    }
    QSqlQuery remove(database);
    remove.prepare(QStringLiteral("DELETE FROM Data WHERE lParentID = ?"));
    remove.addBindValue(id);
    if (!remove.exec())
    {
        if (error)
        {
            *error = snapCoveSqlError(remove);
        }
        return false;
    }
    if (error)
    {
        error->clear();
    }
    return true;
}

bool SnapCoveClipboardStorage::assignCopyBuffer(int slot, qint64 clipId, QString* error)
{
    if (!snapCoveOpen_)
    {
        if (error)
        {
            *error = QStringLiteral("剪切板数据库未打开");
        }
        return false;
    }
    QSqlDatabase database = QSqlDatabase::database(snapCoveConnectionName_, false);
    QSqlQuery query(database);
    if (clipId <= 0)
    {
        query.prepare(QStringLiteral("DELETE FROM CopyBuffers WHERE lCopyBuffer = ?"));
        query.addBindValue(slot);
    }
    else
    {
        query.prepare(
            QStringLiteral("INSERT OR REPLACE INTO CopyBuffers(lID, lClipID, lCopyBuffer) "
                           "VALUES((SELECT lID FROM CopyBuffers WHERE lCopyBuffer = ?), ?, ?)"));
        query.addBindValue(slot);
        query.addBindValue(clipId);
        query.addBindValue(slot);
    }
    if (!query.exec())
    {
        if (error)
        {
            *error = snapCoveSqlError(query);
        }
        return false;
    }
    return true;
}

qint64 SnapCoveClipboardStorage::copyBufferClip(int slot, QString* error) const
{
    if (!snapCoveOpen_)
    {
        if (error)
        {
            *error = QStringLiteral("剪切板数据库未打开");
        }
        return 0;
    }
    QSqlDatabase database = QSqlDatabase::database(snapCoveConnectionName_, false);
    QSqlQuery query(database);
    query.prepare(
        QStringLiteral("SELECT c.lClipID FROM CopyBuffers c INNER JOIN Main m ON m.lID = c.lClipID "
                       "WHERE c.lCopyBuffer = ?"));
    query.addBindValue(slot);
    if (!query.exec() || !query.next())
    {
        return 0;
    }
    return query.value(0).toLongLong();
}

QVector<QPair<int, qint64>> SnapCoveClipboardStorage::copyBuffers(QString* error) const
{
    QVector<QPair<int, qint64>> result;
    if (!snapCoveOpen_)
    {
        if (error)
        {
            *error = QStringLiteral("剪切板数据库未打开");
        }
        return result;
    }
    QSqlDatabase database = QSqlDatabase::database(snapCoveConnectionName_, false);
    QSqlQuery query(database);
    if (!query.exec(QStringLiteral(
            "SELECT lCopyBuffer, lClipID FROM CopyBuffers ORDER BY lCopyBuffer ASC")))
    {
        if (error)
        {
            *error = snapCoveSqlError(query);
        }
        return result;
    }
    while (query.next())
    {
        result.append(qMakePair(query.value(0).toInt(), query.value(1).toLongLong()));
    }
    return result;
}

int SnapCoveClipboardStorage::prune(int maxEntries, int maxAgeDays, QString* error)
{
    if (!snapCoveOpen_)
    {
        if (error)
        {
            *error = QStringLiteral("剪切板数据库未打开");
        }
        return 0;
    }
    QSqlDatabase database = QSqlDatabase::database(snapCoveConnectionName_, false);
    if (!database.transaction())
    {
        if (error)
        {
            *error = database.lastError().text();
        }
        return 0;
    }

    QSet<qint64> candidates;
    if (maxEntries > 0)
    {
        QSqlQuery query(database);
        query.prepare(
            QStringLiteral("SELECT lID FROM Main WHERE bIsGroup = 0 ORDER BY clipOrder DESC "
                           "LIMIT -1 OFFSET ?"));
        query.addBindValue(maxEntries);
        if (!query.exec())
        {
            database.rollback();
            if (error)
            {
                *error = snapCoveSqlError(query);
            }
            return 0;
        }
        while (query.next())
        {
            candidates.insert(query.value(0).toLongLong());
        }
    }
    if (maxAgeDays > 0)
    {
        const qint64 cutoff = snapCoveNowSeconds() - static_cast<qint64>(maxAgeDays) * 24 * 60 * 60;
        QSqlQuery query(database);
        query.prepare(QStringLiteral(
            "SELECT lID FROM Main WHERE bIsGroup = 0 AND lShortCut = 0 "
            "AND lDontAutoDelete = 0 AND stickyClipOrder = ? "
            "AND stickyClipGroupOrder = ? "
            "AND CASE WHEN lastPasteDate > 0 THEN lastPasteDate ELSE lDate END < ?"));
        query.addBindValue(SnapCoveClipboardInvalidSticky);
        query.addBindValue(SnapCoveClipboardInvalidSticky);
        query.addBindValue(cutoff);
        if (!query.exec())
        {
            database.rollback();
            if (error)
            {
                *error = snapCoveSqlError(query);
            }
            return 0;
        }
        while (query.next())
        {
            candidates.insert(query.value(0).toLongLong());
        }
    }

    int removed = 0;
    for (qint64 id : candidates)
    {
        QSqlQuery protectQuery(database);
        protectQuery.prepare(
            QStringLiteral("SELECT lShortCut, lDontAutoDelete, stickyClipOrder, "
                           "stickyClipGroupOrder FROM Main WHERE lID = ? AND bIsGroup = 0"));
        protectQuery.addBindValue(id);
        if (!protectQuery.exec() || !protectQuery.next())
        {
            continue;
        }
        const bool hasShortcut = protectQuery.value(0).toLongLong() != 0;
        const bool dontAutoDelete = protectQuery.value(1).toInt() != 0;
        const bool sticky = protectQuery.value(2).toDouble() > SnapCoveClipboardInvalidSticky ||
                            protectQuery.value(3).toDouble() > SnapCoveClipboardInvalidSticky;
        if (hasShortcut || dontAutoDelete || sticky)
        {
            continue;
        }
        QString removeError;
        if (removeClip(id, &removeError))
        {
            ++removed;
        }
        else if (error && error->isEmpty())
        {
            *error = removeError;
        }
    }
    if (!database.commit())
    {
        if (error)
        {
            *error = database.lastError().text();
        }
        return 0;
    }
    return removed;
}

qint64 SnapCoveClipboardStorage::removeUnused(QString* error)
{
    if (!snapCoveOpen_)
    {
        if (error)
        {
            *error = QStringLiteral("剪切板数据库未打开");
        }
        return 0;
    }
    QSqlDatabase database = QSqlDatabase::database(snapCoveConnectionName_, false);
    QSqlQuery query(database);
    if (!query.exec(QStringLiteral("SELECT m.lID FROM Main m WHERE m.bIsGroup = 0 AND NOT EXISTS("
                                   "SELECT 1 FROM Data d WHERE d.lParentID = m.lID)")))
    {
        if (error)
        {
            *error = snapCoveSqlError(query);
        }
        return 0;
    }
    QVector<qint64> ids;
    while (query.next())
    {
        ids.append(query.value(0).toLongLong());
    }
    qint64 removed = 0;
    for (qint64 id : ids)
    {
        if (removeClip(id, error))
        {
            ++removed;
        }
    }
    return removed;
}

qint64 SnapCoveClipboardStorage::purgeDeletedData(QString* error)
{
    if (!snapCoveOpen_)
    {
        if (error)
        {
            *error = QStringLiteral("剪切板数据库未打开");
        }
        return 0;
    }
    QSqlDatabase database = QSqlDatabase::database(snapCoveConnectionName_, false);
    if (!database.transaction())
    {
        if (error)
        {
            *error = database.lastError().text();
        }
        return 0;
    }
    QSqlQuery countQuery(database);
    qint64 count = 0;
    if (countQuery.exec(QStringLiteral("SELECT COUNT(*) FROM MainDeletes")) && countQuery.next())
    {
        count = countQuery.value(0).toLongLong();
        countQuery.finish();
    }
    else
    {
        database.rollback();
        if (error)
        {
            *error = snapCoveSqlError(countQuery);
        }
        return 0;
    }
    QSqlQuery purge(database);
    if (!purge.exec(QStringLiteral("DELETE FROM MainDeletes")))
    {
        database.rollback();
        if (error)
        {
            *error = snapCoveSqlError(purge);
        }
        return 0;
    }
    if (!database.commit())
    {
        if (error)
        {
            *error = database.lastError().text();
        }
        return 0;
    }
    if (error)
    {
        error->clear();
    }
    return count;
}

bool SnapCoveClipboardStorage::fixupStickyOrder(QString* error)
{
    if (!snapCoveOpen_)
    {
        if (error)
        {
            *error = QStringLiteral("剪切板数据库未打开");
        }
        return false;
    }
    QSqlDatabase database = QSqlDatabase::database(snapCoveConnectionName_, false);
    if (!database.transaction())
    {
        if (error)
        {
            *error = database.lastError().text();
        }
        return false;
    }

    QSqlQuery normalizeGroup(database);
    normalizeGroup.prepare(
        QStringLiteral("UPDATE Main SET stickyClipGroupOrder = stickyClipOrder "
                       "WHERE lParentID > 0 AND stickyClipGroupOrder = ? AND stickyClipOrder > ?"));
    normalizeGroup.addBindValue(SnapCoveClipboardInvalidSticky);
    normalizeGroup.addBindValue(SnapCoveClipboardInvalidSticky);
    if (!normalizeGroup.exec())
    {
        database.rollback();
        if (error)
        {
            *error = snapCoveSqlError(normalizeGroup);
        }
        return false;
    }
    QSqlQuery normalizeTop(database);
    normalizeTop.prepare(QStringLiteral(
        "UPDATE Main SET stickyClipOrder = stickyClipGroupOrder "
        "WHERE lParentID <= 0 AND stickyClipOrder = ? AND stickyClipGroupOrder > ?"));
    normalizeTop.addBindValue(SnapCoveClipboardInvalidSticky);
    normalizeTop.addBindValue(SnapCoveClipboardInvalidSticky);
    if (!normalizeTop.exec())
    {
        database.rollback();
        if (error)
        {
            *error = snapCoveSqlError(normalizeTop);
        }
        return false;
    }

    QSqlQuery globalRows(database);
    globalRows.prepare(QStringLiteral("SELECT lID FROM Main WHERE stickyClipOrder > ? "
                                      "ORDER BY stickyClipOrder DESC, lID DESC"));
    globalRows.addBindValue(SnapCoveClipboardInvalidSticky);
    if (!globalRows.exec())
    {
        database.rollback();
        if (error)
        {
            *error = snapCoveSqlError(globalRows);
        }
        return false;
    }
    QVector<qint64> globalIds;
    while (globalRows.next())
    {
        globalIds.append(globalRows.value(0).toLongLong());
    }
    globalRows.finish();
    QSqlQuery updateGlobal(database);
    updateGlobal.prepare(QStringLiteral("UPDATE Main SET stickyClipOrder = ? WHERE lID = ?"));
    for (int index = 0; index < globalIds.size(); ++index)
    {
        updateGlobal.bindValue(0, double(globalIds.size() - index));
        updateGlobal.bindValue(1, globalIds.at(index));
        if (!updateGlobal.exec())
        {
            database.rollback();
            if (error)
            {
                *error = snapCoveSqlError(updateGlobal);
            }
            return false;
        }
        updateGlobal.finish();
    }
    QSqlQuery syncTopLevel(database);
    syncTopLevel.prepare(QStringLiteral(
        "UPDATE Main SET stickyClipGroupOrder = stickyClipOrder "
        "WHERE lParentID <= 0 AND stickyClipGroupOrder > ? AND stickyClipOrder > ?"));
    syncTopLevel.addBindValue(SnapCoveClipboardInvalidSticky);
    syncTopLevel.addBindValue(SnapCoveClipboardInvalidSticky);
    if (!syncTopLevel.exec())
    {
        database.rollback();
        if (error)
        {
            *error = snapCoveSqlError(syncTopLevel);
        }
        return false;
    }

    QSqlQuery parents(database);
    parents.prepare(QStringLiteral("SELECT DISTINCT lParentID FROM Main WHERE lParentID > 0 "
                                   "AND stickyClipGroupOrder > ? ORDER BY lParentID ASC"));
    parents.addBindValue(SnapCoveClipboardInvalidSticky);
    if (!parents.exec())
    {
        database.rollback();
        if (error)
        {
            *error = snapCoveSqlError(parents);
        }
        return false;
    }
    QVector<qint64> parentIds;
    while (parents.next())
    {
        parentIds.append(parents.value(0).toLongLong());
    }
    parents.finish();
    for (qint64 parentId : parentIds)
    {
        QSqlQuery groupRows(database);
        groupRows.prepare(
            QStringLiteral("SELECT lID FROM Main WHERE lParentID = ? AND stickyClipGroupOrder > ? "
                           "ORDER BY stickyClipGroupOrder DESC, lID DESC"));
        groupRows.addBindValue(parentId);
        groupRows.addBindValue(SnapCoveClipboardInvalidSticky);
        if (!groupRows.exec())
        {
            database.rollback();
            if (error)
            {
                *error = snapCoveSqlError(groupRows);
            }
            return false;
        }
        QVector<qint64> groupIds;
        while (groupRows.next())
        {
            groupIds.append(groupRows.value(0).toLongLong());
        }
        groupRows.finish();
        QSqlQuery updateGroup(database);
        updateGroup.prepare(
            QStringLiteral("UPDATE Main SET stickyClipGroupOrder = ? WHERE lID = ?"));
        for (int index = 0; index < groupIds.size(); ++index)
        {
            updateGroup.bindValue(0, double(groupIds.size() - index));
            updateGroup.bindValue(1, groupIds.at(index));
            if (!updateGroup.exec())
            {
                database.rollback();
                if (error)
                {
                    *error = snapCoveSqlError(updateGroup);
                }
                return false;
            }
            updateGroup.finish();
        }
    }

    if (!database.commit())
    {
        if (error)
        {
            *error = database.lastError().text();
        }
        return false;
    }
    if (error)
    {
        error->clear();
    }
    return true;
}

SnapCoveClipboardStats SnapCoveClipboardStorage::stats(QString* error) const
{
    SnapCoveClipboardStats stats;
    if (!snapCoveOpen_)
    {
        if (error)
        {
            *error = QStringLiteral("剪切板数据库未打开");
        }
        return stats;
    }
    QSqlDatabase database = QSqlDatabase::database(snapCoveConnectionName_, false);
    QSqlQuery query(database);
    if (query.exec(QStringLiteral("SELECT COUNT(*) FROM Main WHERE bIsGroup = 0")) && query.next())
    {
        stats.itemCount = query.value(0).toLongLong();
    }
    if (query.exec(QStringLiteral("SELECT COUNT(*) FROM Main WHERE bIsGroup = 1")) && query.next())
    {
        stats.groupCount = query.value(0).toLongLong();
    }
    if (query.exec(QStringLiteral("SELECT COUNT(*), IFNULL(SUM(length(ooData)), 0) FROM Data")) &&
        query.next())
    {
        stats.formatCount = query.value(0).toLongLong();
        stats.dataBytes = query.value(1).toLongLong();
    }
    if (query.exec(QStringLiteral("SELECT COUNT(*) FROM MainDeletes")) && query.next())
    {
        stats.deletedCount = query.value(0).toLongLong();
    }
    stats.databaseBytes = QFileInfo(snapCoveDatabasePath_).size();
    stats.totalCopies = snapCoveStatValue(database, QStringLiteral("totalCopies"));
    stats.totalPastes = snapCoveStatValue(database, QStringLiteral("totalPastes"));
    stats.tripCopies = snapCoveStatValue(database, QStringLiteral("tripCopies"));
    stats.tripPastes = snapCoveStatValue(database, QStringLiteral("tripPastes"));
    const qint64 totalSince = snapCoveStatValue(database, QStringLiteral("totalSince"));
    const qint64 tripSince = snapCoveStatValue(database, QStringLiteral("tripSince"));
    if (totalSince > 0)
    {
        stats.totalSince = QDateTime::fromSecsSinceEpoch(totalSince);
    }
    if (tripSince > 0)
    {
        stats.tripSince = QDateTime::fromSecsSinceEpoch(tripSince);
    }
    const qint64 lastLaunchAt = snapCoveStatValue(database, QStringLiteral("lastLaunchAt"));
    if (lastLaunchAt > 0)
    {
        stats.lastLaunchAt = QDateTime::fromSecsSinceEpoch(lastLaunchAt);
    }
    stats.lastLaunchVersion = snapCoveStatText(database, QStringLiteral("lastLaunchVersion"));
    return stats;
}

bool SnapCoveClipboardStorage::beginSession(const QDateTime& launchedAt, const QString& version,
                                            QString* error)
{
    if (!snapCoveOpen_)
    {
        if (error)
        {
            *error = QStringLiteral("剪切板数据库未打开");
        }
        return false;
    }
    QSqlDatabase database = QSqlDatabase::database(snapCoveConnectionName_, false);
    if (!database.transaction())
    {
        if (error)
        {
            *error = database.lastError().text();
        }
        return false;
    }
    const QDateTime launchTime = launchedAt.isValid() ? launchedAt : QDateTime::currentDateTime();
    const qint64 now = launchTime.toSecsSinceEpoch();
    snapCoveSetStatValue(database, QStringLiteral("lastLaunchAt"), now);
    snapCoveSetStatText(database, QStringLiteral("lastLaunchVersion"), version);
    snapCoveSetStatValue(database, QStringLiteral("tripCopies"), 0);
    snapCoveSetStatValue(database, QStringLiteral("tripPastes"), 0);
    snapCoveSetStatValue(database, QStringLiteral("tripSince"), now);
    if (snapCoveStatValue(database, QStringLiteral("totalSince")) == 0)
    {
        snapCoveSetStatValue(database, QStringLiteral("totalSince"), now);
    }
    if (!database.commit())
    {
        if (error)
        {
            *error = database.lastError().text();
        }
        return false;
    }
    if (error)
    {
        error->clear();
    }
    return true;
}

bool SnapCoveClipboardStorage::resetTripStats(QString* error)
{
    if (!snapCoveOpen_)
    {
        if (error)
        {
            *error = QStringLiteral("剪切板数据库未打开");
        }
        return false;
    }
    QSqlDatabase database = QSqlDatabase::database(snapCoveConnectionName_, false);
    if (!database.transaction())
    {
        if (error)
        {
            *error = database.lastError().text();
        }
        return false;
    }
    snapCoveSetStatValue(database, QStringLiteral("tripCopies"), 0);
    snapCoveSetStatValue(database, QStringLiteral("tripPastes"), 0);
    snapCoveSetStatValue(database, QStringLiteral("tripSince"), snapCoveNowSeconds());
    if (!database.commit())
    {
        if (error)
        {
            *error = database.lastError().text();
        }
        return false;
    }
    if (error)
    {
        error->clear();
    }
    return true;
}

bool SnapCoveClipboardStorage::resetStats(QString* error)
{
    if (!snapCoveOpen_)
    {
        if (error)
        {
            *error = QStringLiteral("剪切板数据库未打开");
        }
        return false;
    }
    QSqlDatabase database = QSqlDatabase::database(snapCoveConnectionName_, false);
    const qint64 now = snapCoveNowSeconds();
    snapCoveSetStatValue(database, QStringLiteral("totalCopies"), 0);
    snapCoveSetStatValue(database, QStringLiteral("totalPastes"), 0);
    snapCoveSetStatValue(database, QStringLiteral("tripCopies"), 0);
    snapCoveSetStatValue(database, QStringLiteral("tripPastes"), 0);
    snapCoveSetStatValue(database, QStringLiteral("totalSince"), now);
    snapCoveSetStatValue(database, QStringLiteral("tripSince"), now);
    if (error)
    {
        error->clear();
    }
    return true;
}

bool SnapCoveClipboardStorage::vacuum(QString* error)
{
    if (!snapCoveOpen_)
    {
        if (error)
        {
            *error = QStringLiteral("剪切板数据库未打开");
        }
        return false;
    }
    return snapCoveExec(QStringLiteral("VACUUM"), error);
}

bool SnapCoveClipboardStorage::backupTo(const QString& destination, QString* error)
{
    if (!snapCoveOpen_)
    {
        if (error)
        {
            *error = QStringLiteral("剪切板数据库未打开");
        }
        return false;
    }
    const QString target = QDir::cleanPath(QFileInfo(destination).absoluteFilePath());
    if (target.isEmpty() || target == snapCoveDatabasePath_)
    {
        if (error)
        {
            *error = QStringLiteral("备份目标无效");
        }
        return false;
    }
    QDir().mkpath(QFileInfo(target).absolutePath());
    QFile::remove(target);
    QString vacuumError;
    if (!snapCoveExec(QStringLiteral("VACUUM INTO %1").arg(snapCoveQuoteLiteral(target)),
                      &vacuumError))
    {
        QFile::remove(target);
        QSqlDatabase database = QSqlDatabase::database(snapCoveConnectionName_, false);
        QSqlQuery checkpoint(database);
        checkpoint.exec(QStringLiteral("PRAGMA wal_checkpoint(FULL)"));
        if (!QFile::copy(snapCoveDatabasePath_, target))
        {
            if (error)
            {
                *error =
                    vacuumError.isEmpty() ? QStringLiteral("无法备份剪切板数据库") : vacuumError;
            }
            return false;
        }
    }
    if (error)
    {
        error->clear();
    }
    return true;
}

bool SnapCoveClipboardStorage::restoreFrom(const QString& source, QString* error)
{
    const QString sourcePath = QDir::cleanPath(QFileInfo(source).absoluteFilePath());
    if (sourcePath.isEmpty() || !QFileInfo::exists(sourcePath))
    {
        if (error)
        {
            *error = QStringLiteral("恢复源文件不存在");
        }
        return false;
    }
    if (sourcePath == snapCoveDatabasePath_)
    {
        return true;
    }
    QFile file(sourcePath);
    if (!file.open(QIODevice::ReadOnly))
    {
        if (error)
        {
            *error = QStringLiteral("无法读取恢复源文件");
        }
        return false;
    }
    const QByteArray header = file.read(16);
    file.close();
    if (header != QByteArrayLiteral("SQLite format 3\0"))
    {
        if (error)
        {
            *error = QStringLiteral("恢复源文件不是有效的 SQLite 数据库");
        }
        return false;
    }

    const QString temporary = snapCoveDatabasePath_ + QStringLiteral(".restore.tmp");
    QFile::remove(temporary);
    if (!QFile::copy(sourcePath, temporary))
    {
        if (error)
        {
            *error = QStringLiteral("无法复制恢复源文件");
        }
        return false;
    }
    close();
    QFile::remove(snapCoveDatabasePath_);
    QFile::remove(snapCoveDatabasePath_ + QStringLiteral("-wal"));
    QFile::remove(snapCoveDatabasePath_ + QStringLiteral("-shm"));
    if (!QFile::rename(temporary, snapCoveDatabasePath_))
    {
        QFile::remove(temporary);
        if (error)
        {
            *error = QStringLiteral("无法替换剪切板数据库");
        }
        return false;
    }
    if (!snapCoveOpen(error) || !snapCoveCreateSchema(error) || !snapCoveMigrate(error))
    {
        close();
        return false;
    }
    return true;
}

bool SnapCoveClipboardStorage::importFromDatabase(const QString& source, bool replaceExisting,
                                                  QString* error)
{
    if (!snapCoveOpen_)
    {
        if (error)
        {
            *error = QStringLiteral("剪切板数据库未打开");
        }
        return false;
    }
    const QString sourcePath = QDir::cleanPath(QFileInfo(source).absoluteFilePath());
    if (sourcePath.isEmpty() || !QFileInfo::exists(sourcePath))
    {
        if (error)
        {
            *error = QStringLiteral("导入源数据库不存在");
        }
        return false;
    }
    if (sourcePath == snapCoveDatabasePath_)
    {
        if (error)
        {
            *error = QStringLiteral("无法从当前数据库导入");
        }
        return false;
    }
    if (replaceExisting)
    {
        QString clearError;
        if (!clearAll(&clearError))
        {
            if (error)
            {
                *error = clearError;
            }
            return false;
        }
    }

    const QString connectionName =
        QStringLiteral("snapcove_cut_import_%1").arg(quintptr(this), 0, 16);
    bool success = false;
    {
        QSqlDatabase sourceDatabase =
            QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"), connectionName);
        sourceDatabase.setDatabaseName(sourcePath);
        if (!sourceDatabase.open())
        {
            if (error)
            {
                *error = QStringLiteral("无法打开导入源数据库: %1")
                             .arg(sourceDatabase.lastError().text());
            }
        }
        else
        {
            struct ImportedItem
            {
                qint64 oldId = 0;
                SnapCoveClipboardItem item;
            };
            QVector<ImportedItem> imported;
            QSqlQuery query(sourceDatabase);
            if (!query.exec(QStringLiteral("SELECT * FROM Main ORDER BY bIsGroup DESC, lID ASC")))
            {
                if (error)
                {
                    *error = snapCoveSqlError(query);
                }
            }
            else
            {
                bool readOk = true;
                while (query.next())
                {
                    const QSqlRecord record = query.record();
                    const auto field = [&record, &query](const QString& name)
                    {
                        const int index = record.indexOf(name);
                        return index >= 0 ? query.value(index) : QVariant();
                    };
                    ImportedItem entry;
                    entry.oldId = field(QStringLiteral("lID")).toLongLong();
                    entry.item.created =
                        QDateTime::fromSecsSinceEpoch(field(QStringLiteral("lDate")).toLongLong());
                    entry.item.text = field(QStringLiteral("mText")).toString();
                    entry.item.shortcut = field(QStringLiteral("lShortCut")).toLongLong();
                    entry.item.dontAutoDelete =
                        field(QStringLiteral("lDontAutoDelete")).toInt() != 0;
                    entry.item.crc =
                        static_cast<quint32>(field(QStringLiteral("CRC")).toLongLong());
                    entry.item.isGroup = field(QStringLiteral("bIsGroup")).toInt() != 0;
                    entry.item.parentId = field(QStringLiteral("lParentID")).toLongLong();
                    entry.item.quickPasteText = field(QStringLiteral("QuickPasteText")).toString();
                    entry.item.clipOrder = field(QStringLiteral("clipOrder")).toDouble();
                    entry.item.clipGroupOrder = field(QStringLiteral("clipGroupOrder")).toDouble();
                    entry.item.globalShortcut =
                        field(QStringLiteral("globalShortCut")).toInt() != 0;
                    entry.item.lastPasteDate = field(QStringLiteral("lastPasteDate")).toLongLong();
                    entry.item.stickyClipOrder =
                        field(QStringLiteral("stickyClipOrder")).toDouble();
                    entry.item.stickyClipGroupOrder =
                        field(QStringLiteral("stickyClipGroupOrder")).toDouble();
                    entry.item.moveToGroupShortcut =
                        field(QStringLiteral("MoveToGroupShortCut")).toLongLong();
                    entry.item.globalMoveToGroupShortcut =
                        field(QStringLiteral("GlobalMoveToGroupShortCut")).toInt() != 0;
                    entry.item.sourceApp = field(QStringLiteral("sourceApp")).toString();
                    entry.item.sourceTitle = field(QStringLiteral("sourceTitle")).toString();

                    QSqlQuery formatQuery(sourceDatabase);
                    formatQuery.prepare(QStringLiteral(
                        "SELECT strClipBoardFormat, ooData FROM Data WHERE lParentID = ? "
                        "ORDER BY lID ASC"));
                    formatQuery.addBindValue(entry.oldId);
                    if (formatQuery.exec())
                    {
                        while (formatQuery.next())
                        {
                            SnapCoveClipboardFormat format;
                            format.name = formatQuery.value(0).toString();
                            format.data = formatQuery.value(1).toByteArray();
                            entry.item.formats.append(format);
                        }
                    }
                    imported.append(entry);
                }

                QHash<qint64, qint64> idMap;
                QVector<ImportedItem> pendingGroups;
                for (const ImportedItem& entry : imported)
                {
                    if (entry.item.isGroup)
                    {
                        pendingGroups.append(entry);
                    }
                }
                while (!pendingGroups.isEmpty() && readOk)
                {
                    bool progressed = false;
                    for (int index = pendingGroups.size() - 1; index >= 0; --index)
                    {
                        ImportedItem entry = pendingGroups.at(index);
                        if (entry.item.parentId > 0 && !idMap.contains(entry.item.parentId))
                        {
                            continue;
                        }
                        entry.item.parentId =
                            entry.item.parentId > 0 ? idMap.value(entry.item.parentId) : 0;
                        QString createError;
                        const qint64 groupId =
                            createGroup(entry.item.text, entry.item.parentId, &createError);
                        if (groupId <= 0)
                        {
                            if (error)
                            {
                                *error = createError;
                            }
                            readOk = false;
                            break;
                        }
                        idMap.insert(entry.oldId, groupId);
                        pendingGroups.removeAt(index);
                        progressed = true;
                    }
                    if (!progressed && !pendingGroups.isEmpty())
                    {
                        for (ImportedItem& entry : pendingGroups)
                        {
                            QString createError;
                            const qint64 groupId = createGroup(entry.item.text, 0, &createError);
                            if (groupId <= 0)
                            {
                                if (error)
                                {
                                    *error = createError;
                                }
                                readOk = false;
                                break;
                            }
                            idMap.insert(entry.oldId, groupId);
                        }
                        pendingGroups.clear();
                    }
                }
                for (const ImportedItem& entry : imported)
                {
                    if (!readOk)
                    {
                        break;
                    }
                    if (entry.item.isGroup)
                    {
                        continue;
                    }
                    SnapCoveClipboardItem clip = entry.item;
                    clip.parentId = idMap.value(clip.parentId, 0);
                    bool duplicate = false;
                    QString addError;
                    const qint64 clipId = addClip(clip, true, &duplicate, &addError);
                    if (clipId <= 0)
                    {
                        if (error)
                        {
                            *error = addError;
                        }
                        readOk = false;
                        break;
                    }
                    Q_UNUSED(duplicate)
                }
                success = readOk;
            }
        }
        sourceDatabase.close();
    }
    QSqlDatabase::removeDatabase(connectionName);
    return success;
}

bool SnapCoveClipboardStorage::exportToDatabase(const QVector<qint64>& ids,
                                                const QString& destination, QString* error)
{
    if (!snapCoveOpen_)
    {
        if (error)
        {
            *error = QStringLiteral("剪切板数据库未打开");
        }
        return false;
    }
    const QString target = QDir::cleanPath(QFileInfo(destination).absoluteFilePath());
    if (target.isEmpty() || target == snapCoveDatabasePath_)
    {
        if (error)
        {
            *error = QStringLiteral("导出目标无效");
        }
        return false;
    }
    QDir().mkpath(QFileInfo(target).absolutePath());
    QFile::remove(target);
    QFile::remove(target + QStringLiteral("-wal"));
    QFile::remove(target + QStringLiteral("-shm"));

    QVector<qint64> exportIds = ids;
    if (exportIds.isEmpty())
    {
        QSqlDatabase database = QSqlDatabase::database(snapCoveConnectionName_, false);
        QSqlQuery query(database);
        if (!query.exec(
                QStringLiteral("SELECT lID FROM Main WHERE bIsGroup = 0 ORDER BY clipOrder ASC")))
        {
            if (error)
            {
                *error = snapCoveSqlError(query);
            }
            return false;
        }
        while (query.next())
        {
            exportIds.append(query.value(0).toLongLong());
        }
    }

    SnapCoveClipboardStorage exportStorage;
    QString openError;
    if (!exportStorage.initialize(target, &openError))
    {
        if (error)
        {
            *error = openError;
        }
        return false;
    }
    for (qint64 id : exportIds)
    {
        const std::optional<SnapCoveClipboardItem> clip = item(id, true, nullptr);
        if (!clip.has_value() || clip->isGroup)
        {
            continue;
        }
        SnapCoveClipboardItem copy = *clip;
        copy.id = -1;
        copy.parentId = 0;
        bool duplicate = false;
        QString addError;
        if (exportStorage.addClip(copy, true, &duplicate, &addError) <= 0)
        {
            if (error)
            {
                *error = addError;
            }
            exportStorage.close();
            QFile::remove(target);
            QFile::remove(target + QStringLiteral("-wal"));
            QFile::remove(target + QStringLiteral("-shm"));
            return false;
        }
        Q_UNUSED(duplicate)
    }
    exportStorage.close();
    return true;
}

}
