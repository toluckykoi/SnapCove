// @Author      ：幸运锦鲤
// @Time        : 2026-11-30
// @version     : C++
// @Update time : 2026-12-23
// @Description : 剪贴板存储测试

#include <snapcove/SnapCoveClipboardStorage.h>
#include <snapcove/SnapCoveClipboardTransforms.h>
#include <snapcove/SnapCoveClipboardTypes.h>

#include <QBuffer>
#include <QDir>
#include <QFileInfo>
#include <QTemporaryDir>
#include <QtTest>

using namespace snapcove;

namespace
{

SnapCoveClipboardFormat snapCoveUnicodeFormat(const QString& text)
{
    SnapCoveClipboardFormat format;
    format.name = QStringLiteral("CF_UNICODETEXT");
    format.data = QByteArray(reinterpret_cast<const char*>(text.utf16()), (text.size() + 1) * 2);
    return format;
}

SnapCoveClipboardFormat snapCoveTextFormat(const QString& name, const QString& text)
{
    SnapCoveClipboardFormat format;
    format.name = name;
    format.data = text.toUtf8();
    return format;
}

SnapCoveClipboardItem snapCoveClip(const QString& text)
{
    SnapCoveClipboardItem item;
    item.text = text;
    item.created = QDateTime::currentDateTime();
    item.formats.append(snapCoveUnicodeFormat(text));
    return item;
}

QVector<qint64> snapCoveOrderedIds(SnapCoveClipboardStorage& storage, qint64 parentId,
                                   QString* error)
{
    SnapCoveClipboardQuery query;
    query.includeGroups = false;
    query.parentId = parentId;
    query.limit = -1;
    const QVector<SnapCoveClipboardItem> items = storage.items(query, error);
    QVector<qint64> ids;
    ids.reserve(items.size());
    for (const SnapCoveClipboardItem& item : items)
    {
        ids.append(item.id);
    }
    return ids;
}

}

class TestClipboardStorage : public QObject
{
    Q_OBJECT

  private slots:
    void initializeAndAdd();
    void deduplicatesAndBumpsOrder();
    void deduplicatesAcrossVolatileFormats();
    void searchModesAndScopes();
    void groupsAndSticky();
    void moveClips();
    void clipDataPropertiesAndPurge();
    void stickyFixup();
    void copyBuffersAndPrune();
    void sessionStatistics();
    void exportImportBackupRestore();
    void imageReadsOnlyImageFormats();
    void formatConversionAndTransforms();
};

void TestClipboardStorage::initializeAndAdd()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());

    SnapCoveClipboardStorage storage;
    QString error;
    const QString path = QDir(directory.path()).filePath(QStringLiteral("snapcove_cut.db"));
    QVERIFY2(storage.initialize(path, &error), qPrintable(error));
    QVERIFY(storage.isOpen());
    QCOMPARE(QFileInfo(storage.databasePath()).fileName(), QStringLiteral("snapcove_cut.db"));
    QVERIFY(QFileInfo::exists(path));

    bool duplicate = false;
    const qint64 first =
        storage.addClip(snapCoveClip(QStringLiteral("alpha")), false, &duplicate, &error);
    QVERIFY2(first > 0, qPrintable(error));
    QVERIFY(!duplicate);

    const qint64 second =
        storage.addClip(snapCoveClip(QStringLiteral("beta")), false, &duplicate, &error);
    QVERIFY2(second > first, qPrintable(error));

    SnapCoveClipboardQuery query;
    const QVector<SnapCoveClipboardItem> items = storage.items(query, &error);
    QCOMPARE(items.size(), 2);
    QCOMPARE(items.first().id, second);
    QCOMPARE(items.last().id, first);

    const std::optional<SnapCoveClipboardItem> loaded = storage.item(first, true, &error);
    QVERIFY(loaded.has_value());
    QCOMPARE(snapCoveClipboardTextFromFormats(loaded->formats), QStringLiteral("alpha"));
    QCOMPARE(storage.count(query, &error), 2);
    QCOMPARE(storage.findByCrc(loaded->crc, &error), first);
}

void TestClipboardStorage::deduplicatesAndBumpsOrder()
{
    QTemporaryDir directory;
    SnapCoveClipboardStorage storage;
    QString error;
    QVERIFY2(storage.initialize(QDir(directory.path()).filePath(QStringLiteral("snapcove_cut.db")),
                                &error),
             qPrintable(error));

    bool duplicate = false;
    const qint64 first =
        storage.addClip(snapCoveClip(QStringLiteral("same")), false, &duplicate, &error);
    const qint64 other =
        storage.addClip(snapCoveClip(QStringLiteral("other")), false, &duplicate, &error);
    QVERIFY(first > 0 && other > 0);

    const qint64 repeated =
        storage.addClip(snapCoveClip(QStringLiteral("same")), false, &duplicate, &error);
    QCOMPARE(repeated, first);
    QVERIFY(duplicate);

    SnapCoveClipboardQuery query;
    const QVector<SnapCoveClipboardItem> items = storage.items(query, &error);
    QCOMPARE(items.size(), 2);
    QCOMPARE(items.first().id, first);
}

void TestClipboardStorage::deduplicatesAcrossVolatileFormats()
{
    QTemporaryDir directory;
    SnapCoveClipboardStorage storage;
    QString error;
    QVERIFY2(storage.initialize(QDir(directory.path()).filePath(QStringLiteral("snapcove_cut.db")),
                                &error),
             qPrintable(error));

    SnapCoveClipboardFormat targetsA;
    targetsA.name = QStringLiteral("TARGETS");
    targetsA.data = QByteArray::fromHex("ed01000024010000");
    SnapCoveClipboardItem firstCopy;
    firstCopy.text = QStringLiteral("POST /api/rsu/stats");
    firstCopy.formats.append(targetsA);
    firstCopy.formats.append(
        snapCoveTextFormat(QStringLiteral("text/plain"), QStringLiteral("POST /api/rsu/stats")));

    SnapCoveClipboardFormat targetsB;
    targetsB.name = QStringLiteral("TARGETS");
    targetsB.data = QByteArray::fromHex("85010000fb01000024010000");
    SnapCoveClipboardItem secondCopy;
    secondCopy.text = QStringLiteral("POST /api/rsu/stats");
    secondCopy.formats.append(targetsB);
    secondCopy.formats.append(snapCoveTextFormat(QStringLiteral("text/plain;charset=utf-8"),
                                                 QStringLiteral("POST /api/rsu/stats")));

    bool duplicate = false;
    const qint64 first = storage.addClip(firstCopy, false, &duplicate, &error);
    const qint64 other =
        storage.addClip(snapCoveClip(QStringLiteral("other")), false, &duplicate, &error);
    QVERIFY(first > 0 && other > 0);

    const qint64 repeated = storage.addClip(secondCopy, false, &duplicate, &error);
    QCOMPARE(repeated, first);
    QVERIFY(duplicate);

    SnapCoveClipboardQuery query;
    const QVector<SnapCoveClipboardItem> items = storage.items(query, &error);
    QCOMPARE(items.size(), 2);
    QCOMPARE(items.first().id, first);
}

void TestClipboardStorage::searchModesAndScopes()
{
    QTemporaryDir directory;
    SnapCoveClipboardStorage storage;
    QString error;
    QVERIFY2(storage.initialize(QDir(directory.path()).filePath(QStringLiteral("snapcove_cut.db")),
                                &error),
             qPrintable(error));

    bool duplicate = false;
    storage.addClip(snapCoveClip(QStringLiteral("Hello World")), false, &duplicate, &error);
    SnapCoveClipboardItem quick = snapCoveClip(QStringLiteral("Second item"));
    quick.quickPasteText = QStringLiteral("alias");
    storage.addClip(quick, false, &duplicate, &error);

    SnapCoveClipboardQuery simple;
    simple.search = QStringLiteral("world");
    simple.searchMode = QStringLiteral("simple");
    QCOMPARE(storage.items(simple, &error).size(), 1);

    SnapCoveClipboardQuery wildcard;
    wildcard.search = QStringLiteral("Hello*");
    wildcard.searchMode = QStringLiteral("wildcard");
    QCOMPARE(storage.items(wildcard, &error).size(), 1);

    SnapCoveClipboardQuery regex;
    regex.search = QStringLiteral("^second\\s+item$");
    regex.searchMode = QStringLiteral("regex");
    QCOMPARE(storage.items(regex, &error).size(), 1);

    SnapCoveClipboardQuery quickScope;
    quickScope.search = QStringLiteral("alias");
    quickScope.searchScope = QStringLiteral("quick");
    QCOMPARE(storage.items(quickScope, &error).size(), 1);

    SnapCoveClipboardQuery descriptionOnly;
    descriptionOnly.search = QStringLiteral("alias");
    descriptionOnly.searchScope = QStringLiteral("description");
    QCOMPARE(storage.items(descriptionOnly, &error).size(), 0);
}

void TestClipboardStorage::groupsAndSticky()
{
    QTemporaryDir directory;
    SnapCoveClipboardStorage storage;
    QString error;
    QVERIFY2(storage.initialize(QDir(directory.path()).filePath(QStringLiteral("snapcove_cut.db")),
                                &error),
             qPrintable(error));

    const qint64 group = storage.createGroup(QStringLiteral("Work"), 0, &error);
    QVERIFY2(group > 0, qPrintable(error));
    QCOMPARE(storage.groupName(group), QStringLiteral("Work"));

    bool duplicate = false;
    const qint64 clip =
        storage.addClip(snapCoveClip(QStringLiteral("inside")), false, &duplicate, &error);
    QVERIFY(storage.moveToGroup(clip, group, &error));
    const std::optional<SnapCoveClipboardItem> moved = storage.item(clip, false, &error);
    QVERIFY(moved.has_value());
    QCOMPARE(moved->parentId, group);

    QCOMPARE(storage.groups(&error).size(), 1);

    const qint64 top =
        storage.addClip(snapCoveClip(QStringLiteral("top")), false, &duplicate, &error);
    QVERIFY(storage.setSticky(top, SnapCoveClipboardSticky::Top, &error));
    std::optional<SnapCoveClipboardItem> sticky = storage.item(top, false, &error);
    QVERIFY(sticky.has_value());
    QVERIFY(sticky->stickyClipOrder > SnapCoveClipboardInvalidSticky);

    SnapCoveClipboardQuery query;
    QCOMPARE(storage.items(query, &error).first().id, top);

    QVERIFY(storage.setSticky(top, SnapCoveClipboardSticky::None, &error));
    sticky = storage.item(top, false, &error);
    QCOMPARE(sticky->stickyClipOrder, SnapCoveClipboardInvalidSticky);

    QVERIFY(storage.removeGroup(group, &error));
    QCOMPARE(storage.groupName(group), QString());
    const std::optional<SnapCoveClipboardItem> detached = storage.item(clip, false, &error);
    QCOMPARE(detached->parentId, 0);
}

void TestClipboardStorage::moveClips()
{
    QTemporaryDir directory;
    SnapCoveClipboardStorage storage;
    QString error;
    QVERIFY2(storage.initialize(QDir(directory.path()).filePath(QStringLiteral("snapcove_cut.db")),
                                &error),
             qPrintable(error));

    bool duplicate = false;
    const qint64 a = storage.addClip(snapCoveClip(QStringLiteral("a")), false, &duplicate, &error);
    const qint64 b = storage.addClip(snapCoveClip(QStringLiteral("b")), false, &duplicate, &error);
    const qint64 c = storage.addClip(snapCoveClip(QStringLiteral("c")), false, &duplicate, &error);
    const qint64 d = storage.addClip(snapCoveClip(QStringLiteral("d")), false, &duplicate, &error);
    QVERIFY(a > 0 && b > 0 && c > 0 && d > 0);

    QVector<qint64> expected{d, c, b, a};
    QVERIFY(snapCoveOrderedIds(storage, -1, &error) == expected);

    QVERIFY2(storage.moveClip(a, SnapCoveClipboardMove::Up, &error), qPrintable(error));
    expected = {d, c, a, b};
    QVERIFY(snapCoveOrderedIds(storage, -1, &error) == expected);

    QVERIFY2(storage.moveClip(a, SnapCoveClipboardMove::Down, &error), qPrintable(error));
    expected = {d, c, b, a};
    QVERIFY(snapCoveOrderedIds(storage, -1, &error) == expected);

    QVERIFY2(storage.moveClip(a, SnapCoveClipboardMove::Top, &error), qPrintable(error));
    expected = {a, d, c, b};
    QVERIFY(snapCoveOrderedIds(storage, -1, &error) == expected);

    QVERIFY2(storage.moveClip(a, SnapCoveClipboardMove::Bottom, &error), qPrintable(error));
    expected = {d, c, b, a};
    QVERIFY(snapCoveOrderedIds(storage, -1, &error) == expected);

    QVERIFY(!storage.moveClip(0x7fffffff, SnapCoveClipboardMove::Up, &error));
    QVERIFY(!error.isEmpty());

    QVERIFY(storage.setSticky(b, SnapCoveClipboardSticky::Top, &error));
    QVERIFY(!storage.moveClip(b, SnapCoveClipboardMove::Up, &error));
    QVERIFY(error.contains(QStringLiteral("固定")));
    QVERIFY(storage.setSticky(b, SnapCoveClipboardSticky::None, &error));
    error.clear();

    const qint64 group = storage.createGroup(QStringLiteral("MoveGroup"), 0, &error);
    QVERIFY2(group > 0, qPrintable(error));
    QVERIFY(!storage.moveClip(group, SnapCoveClipboardMove::Up, &error));
    QVERIFY(error.contains(QStringLiteral("分组")));
    const qint64 g1 =
        storage.addClip(snapCoveClip(QStringLiteral("g1")), false, &duplicate, &error);
    const qint64 g2 =
        storage.addClip(snapCoveClip(QStringLiteral("g2")), false, &duplicate, &error);
    const qint64 g3 =
        storage.addClip(snapCoveClip(QStringLiteral("g3")), false, &duplicate, &error);
    QVERIFY(storage.moveToGroup(g1, group, &error));
    QVERIFY(storage.moveToGroup(g2, group, &error));
    QVERIFY(storage.moveToGroup(g3, group, &error));

    expected = {g3, g2, g1};
    QVERIFY(snapCoveOrderedIds(storage, group, &error) == expected);

    QVERIFY2(storage.moveClip(g3, SnapCoveClipboardMove::Down, &error), qPrintable(error));
    expected = {g2, g3, g1};
    QVERIFY(snapCoveOrderedIds(storage, group, &error) == expected);

    QVERIFY2(storage.moveClip(g3, SnapCoveClipboardMove::Up, &error), qPrintable(error));
    expected = {g3, g2, g1};
    QVERIFY(snapCoveOrderedIds(storage, group, &error) == expected);

    QVERIFY2(storage.moveClip(g1, SnapCoveClipboardMove::Up, &error), qPrintable(error));
    expected = {g3, g1, g2};
    QVERIFY(snapCoveOrderedIds(storage, group, &error) == expected);

    QVERIFY2(storage.moveClip(g1, SnapCoveClipboardMove::Top, &error), qPrintable(error));
    expected = {g1, g3, g2};
    QVERIFY(snapCoveOrderedIds(storage, group, &error) == expected);

    QVERIFY2(storage.moveClip(g1, SnapCoveClipboardMove::Bottom, &error), qPrintable(error));
    expected = {g3, g2, g1};
    QVERIFY(snapCoveOrderedIds(storage, group, &error) == expected);

    QVERIFY(storage.setSticky(g2, SnapCoveClipboardSticky::Top, &error));
    QVERIFY(!storage.moveClip(g2, SnapCoveClipboardMove::Up, &error));
    QVERIFY(!error.isEmpty());
}

void TestClipboardStorage::clipDataPropertiesAndPurge()
{
    QTemporaryDir directory;
    SnapCoveClipboardStorage storage;
    QString error;
    QVERIFY2(storage.initialize(QDir(directory.path()).filePath(QStringLiteral("snapcove_cut.db")),
                                &error),
             qPrintable(error));

    bool duplicate = false;
    const qint64 keep =
        storage.addClip(snapCoveClip(QStringLiteral("keep")), false, &duplicate, &error);
    const qint64 removed =
        storage.addClip(snapCoveClip(QStringLiteral("remove")), false, &duplicate, &error);
    QVERIFY(keep > 0 && removed > 0);

    std::optional<SnapCoveClipboardItem> item = storage.item(keep, true, &error);
    QVERIFY(item.has_value());
    QVERIFY(!item->formats.isEmpty());

    QVERIFY2(storage.deleteClipData(keep, &error), qPrintable(error));
    item = storage.item(keep, true, &error);
    QVERIFY(item.has_value());
    QVERIFY(item->formats.isEmpty());
    QCOMPARE(storage.count(SnapCoveClipboardQuery{}, &error), 2);

    QVERIFY(!storage.deleteClipData(0x7fffffff, &error));
    QVERIFY(!error.isEmpty());

    QVERIFY2(storage.setClipProperties(keep, QStringLiteral("quick"), true, 1234, true, &error),
             qPrintable(error));
    item = storage.item(keep, false, &error);
    QVERIFY(item.has_value());
    QCOMPARE(item->quickPasteText, QStringLiteral("quick"));
    QVERIFY(item->dontAutoDelete);
    QCOMPARE(item->shortcut, qint64(1234));
    QVERIFY(item->globalShortcut);

    QVERIFY(!storage.setClipProperties(0x7fffffff, QStringLiteral("x"), false, 0, false, &error));
    QVERIFY(!error.isEmpty());

    QVERIFY2(storage.removeClip(removed, &error), qPrintable(error));
    SnapCoveClipboardStats stats = storage.stats(&error);
    QCOMPARE(stats.deletedCount, 1);
    QCOMPARE(storage.purgeDeletedData(&error), 1);
    stats = storage.stats(&error);
    QCOMPARE(stats.deletedCount, 0);
    QCOMPARE(storage.count(SnapCoveClipboardQuery{}, &error), 1);
}

void TestClipboardStorage::stickyFixup()
{
    QTemporaryDir directory;
    SnapCoveClipboardStorage storage;
    QString error;
    QVERIFY2(storage.initialize(QDir(directory.path()).filePath(QStringLiteral("snapcove_cut.db")),
                                &error),
             qPrintable(error));

    bool duplicate = false;
    QVector<qint64> ids;
    for (int index = 0; index < 5; ++index)
    {
        ids.append(storage.addClip(snapCoveClip(QStringLiteral("sticky-%1").arg(index)), false,
                                   &duplicate, &error));
    }
    QVERIFY(storage.setSticky(ids.at(0), SnapCoveClipboardSticky::Top, &error));
    QVERIFY(storage.setSticky(ids.at(1), SnapCoveClipboardSticky::Top, &error));
    QVERIFY(storage.setSticky(ids.at(2), SnapCoveClipboardSticky::Top, &error));
    QVERIFY(storage.setSticky(ids.at(0), SnapCoveClipboardSticky::Last, &error));

    QVector<qint64> expected{ids.at(2), ids.at(1), ids.at(0), ids.at(4), ids.at(3)};
    QVERIFY(snapCoveOrderedIds(storage, -1, &error) == expected);
    QVERIFY2(storage.fixupStickyOrder(&error), qPrintable(error));
    QVERIFY(snapCoveOrderedIds(storage, -1, &error) == expected);
    std::optional<SnapCoveClipboardItem> stickyItem = storage.item(ids.at(2), false, &error);
    QVERIFY(stickyItem.has_value());
    QCOMPARE(stickyItem->stickyClipOrder, 3.0);
    stickyItem = storage.item(ids.at(1), false, &error);
    QVERIFY(stickyItem.has_value());
    QCOMPARE(stickyItem->stickyClipOrder, 2.0);
    stickyItem = storage.item(ids.at(0), false, &error);
    QVERIFY(stickyItem.has_value());
    QCOMPARE(stickyItem->stickyClipOrder, 1.0);

    QVERIFY2(storage.fixupStickyOrder(&error), qPrintable(error));
    stickyItem = storage.item(ids.at(2), false, &error);
    QVERIFY(stickyItem.has_value());
    QCOMPARE(stickyItem->stickyClipOrder, 3.0);
    stickyItem = storage.item(ids.at(1), false, &error);
    QVERIFY(stickyItem.has_value());
    QCOMPARE(stickyItem->stickyClipOrder, 2.0);
    stickyItem = storage.item(ids.at(0), false, &error);
    QVERIFY(stickyItem.has_value());
    QCOMPARE(stickyItem->stickyClipOrder, 1.0);

    const qint64 group = storage.createGroup(QStringLiteral("StickyGroup"), 0, &error);
    QVERIFY2(group > 0, qPrintable(error));
    const qint64 g1 =
        storage.addClip(snapCoveClip(QStringLiteral("g1")), false, &duplicate, &error);
    const qint64 g2 =
        storage.addClip(snapCoveClip(QStringLiteral("g2")), false, &duplicate, &error);
    const qint64 g3 =
        storage.addClip(snapCoveClip(QStringLiteral("g3")), false, &duplicate, &error);
    QVERIFY(storage.moveToGroup(g1, group, &error));
    QVERIFY(storage.moveToGroup(g2, group, &error));
    QVERIFY(storage.moveToGroup(g3, group, &error));
    QVERIFY(storage.setSticky(g1, SnapCoveClipboardSticky::Top, &error));
    QVERIFY(storage.setSticky(g2, SnapCoveClipboardSticky::Top, &error));
    QVERIFY(storage.setSticky(g3, SnapCoveClipboardSticky::Top, &error));
    QVERIFY(storage.setSticky(g1, SnapCoveClipboardSticky::Last, &error));

    expected = {g3, g2, g1};
    QVERIFY(snapCoveOrderedIds(storage, group, &error) == expected);
    QVERIFY2(storage.fixupStickyOrder(&error), qPrintable(error));
    QVERIFY(snapCoveOrderedIds(storage, group, &error) == expected);
    stickyItem = storage.item(g3, false, &error);
    QVERIFY(stickyItem.has_value());
    QCOMPARE(stickyItem->stickyClipGroupOrder, 3.0);
    stickyItem = storage.item(g2, false, &error);
    QVERIFY(stickyItem.has_value());
    QCOMPARE(stickyItem->stickyClipGroupOrder, 2.0);
    stickyItem = storage.item(g1, false, &error);
    QVERIFY(stickyItem.has_value());
    QCOMPARE(stickyItem->stickyClipGroupOrder, 1.0);
}

void TestClipboardStorage::copyBuffersAndPrune()
{
    QTemporaryDir directory;
    SnapCoveClipboardStorage storage;
    QString error;
    QVERIFY2(storage.initialize(QDir(directory.path()).filePath(QStringLiteral("snapcove_cut.db")),
                                &error),
             qPrintable(error));

    bool duplicate = false;
    QVector<qint64> ids;
    for (int index = 0; index < 5; ++index)
    {
        ids.append(storage.addClip(snapCoveClip(QStringLiteral("clip-%1").arg(index)), false,
                                   &duplicate, &error));
    }
    QCOMPARE(ids.size(), 5);
    QVERIFY(storage.assignCopyBuffer(1, ids.at(2), &error));
    QCOMPARE(storage.copyBufferClip(1, &error), ids.at(2));
    QCOMPARE(storage.copyBuffers(&error).size(), 1);

    QVERIFY(storage.setDontAutoDelete(ids.first(), true, &error));
    const int removed = storage.prune(2, 0, &error);
    QCOMPARE(removed, 2);
    QCOMPARE(storage.count(SnapCoveClipboardQuery{}, &error), 3);

    const SnapCoveClipboardStats stats = storage.stats(&error);
    QCOMPARE(stats.itemCount, 3);
    QVERIFY(stats.totalCopies >= 5);
}

void TestClipboardStorage::sessionStatistics()
{
    QTemporaryDir directory;
    SnapCoveClipboardStorage storage;
    QString error;
    QVERIFY2(storage.initialize(QDir(directory.path()).filePath(QStringLiteral("snapcove_cut.db")),
                                &error),
             qPrintable(error));

    const QDateTime firstLaunch = QDateTime::fromSecsSinceEpoch(1700000000);
    QVERIFY2(storage.beginSession(firstLaunch, QStringLiteral("9.9.9"), &error), qPrintable(error));
    SnapCoveClipboardStats stats = storage.stats(&error);
    QCOMPARE(stats.lastLaunchAt, firstLaunch);
    QCOMPARE(stats.lastLaunchVersion, QStringLiteral("9.9.9"));
    QCOMPARE(stats.tripCopies, 0);
    const QDateTime totalSince = stats.totalSince;
    QVERIFY(totalSince.isValid());

    bool duplicate = false;
    const qint64 sessionClip =
        storage.addClip(snapCoveClip(QStringLiteral("session-a")), false, &duplicate, &error);
    storage.addClip(snapCoveClip(QStringLiteral("session-b")), false, &duplicate, &error);
    QVERIFY2(storage.markPasted(sessionClip, false, &error), qPrintable(error));
    stats = storage.stats(&error);
    QCOMPARE(stats.tripCopies, 2);
    QCOMPARE(stats.totalCopies, 2);
    QCOMPARE(stats.tripPastes, 1);
    QCOMPARE(stats.totalPastes, 1);

    QVERIFY2(storage.resetTripStats(&error), qPrintable(error));
    stats = storage.stats(&error);
    QCOMPARE(stats.tripCopies, 0);
    QCOMPARE(stats.totalCopies, 2);
    QCOMPARE(stats.tripPastes, 0);
    QCOMPARE(stats.totalPastes, 1);

    const QDateTime secondLaunch = firstLaunch.addSecs(120);
    QVERIFY2(storage.beginSession(secondLaunch, QStringLiteral("9.9.10"), &error),
             qPrintable(error));
    stats = storage.stats(&error);
    QCOMPARE(stats.lastLaunchAt, secondLaunch);
    QCOMPARE(stats.lastLaunchVersion, QStringLiteral("9.9.10"));
    QCOMPARE(stats.tripCopies, 0);
    QCOMPARE(stats.tripPastes, 0);
    QCOMPARE(stats.totalCopies, 2);
    QCOMPARE(stats.totalPastes, 1);
    QCOMPARE(stats.totalSince, totalSince);
}

void TestClipboardStorage::exportImportBackupRestore()
{
    QTemporaryDir directory;
    SnapCoveClipboardStorage storage;
    QString error;
    QVERIFY2(storage.initialize(QDir(directory.path()).filePath(QStringLiteral("snapcove_cut.db")),
                                &error),
             qPrintable(error));
    bool duplicate = false;
    storage.addClip(snapCoveClip(QStringLiteral("one")), false, &duplicate, &error);
    storage.addClip(snapCoveClip(QStringLiteral("two")), false, &duplicate, &error);

    const QString exported = QDir(directory.path()).filePath(QStringLiteral("export.db"));
    QVERIFY2(storage.exportToDatabase({}, exported, &error), qPrintable(error));
    QVERIFY(QFileInfo::exists(exported));

    QVERIFY2(storage.clearAll(&error), qPrintable(error));
    QCOMPARE(storage.count(SnapCoveClipboardQuery{}, &error), 0);
    QVERIFY2(storage.importFromDatabase(exported, false, &error), qPrintable(error));
    QCOMPARE(storage.count(SnapCoveClipboardQuery{}, &error), 2);

    const QString backup = QDir(directory.path()).filePath(QStringLiteral("backup.db"));
    QVERIFY2(storage.backupTo(backup, &error), qPrintable(error));
    QVERIFY(QFileInfo(backup).size() > 0);
    storage.addClip(snapCoveClip(QStringLiteral("three")), false, &duplicate, &error);
    QCOMPARE(storage.count(SnapCoveClipboardQuery{}, &error), 3);
    QVERIFY2(storage.restoreFrom(backup, &error), qPrintable(error));
    QCOMPARE(storage.count(SnapCoveClipboardQuery{}, &error), 2);
}

void TestClipboardStorage::formatConversionAndTransforms()
{
    QVector<SnapCoveClipboardFormat> formats;
    formats.append(snapCoveUnicodeFormat(QStringLiteral("你好 SnapCove")));
    QCOMPARE(snapCoveClipboardTextFromFormats(formats), QStringLiteral("你好 SnapCove"));
    QVERIFY(snapCoveClipboardFormatIsText(QStringLiteral("CF_UNICODETEXT")));
    QVERIFY(snapCoveClipboardFormatSummary(formats).contains(QStringLiteral("文本")));

    QCOMPARE(snapCoveClipboardTransforms::upper(QStringLiteral("abC")), QStringLiteral("ABC"));
    QCOMPARE(snapCoveClipboardTransforms::invertCase(QStringLiteral("AbC")), QStringLiteral("aBc"));
    QCOMPARE(snapCoveClipboardTransforms::slugify(QStringLiteral("Hello World")),
             QStringLiteral("hello-world"));
    QCOMPARE(snapCoveClipboardTransforms::removeLineFeeds(QStringLiteral("a\r\nb\nc")),
             QStringLiteral("a b c"));
    QCOMPARE(snapCoveClipboardTransforms::addLineFeeds(QStringLiteral("x"), 2),
             QStringLiteral("x\n\n"));
    QCOMPARE(snapCoveClipboardTransforms::camelCase(QStringLiteral("hello world")),
             QStringLiteral("helloWorld"));
}

void TestClipboardStorage::imageReadsOnlyImageFormats()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());

    SnapCoveClipboardStorage storage;
    QString error;
    QVERIFY2(storage.initialize(QDir(directory.path()).filePath(QStringLiteral("snapcove_cut.db")),
                                &error),
             qPrintable(error));

    QImage source(32, 24, QImage::Format_ARGB32_Premultiplied);
    source.fill(QColor(20, 140, 220));
    QByteArray png;
    QBuffer buffer(&png);
    QVERIFY(buffer.open(QIODevice::WriteOnly));
    QVERIFY(source.save(&buffer, "PNG"));
    buffer.close();

    SnapCoveClipboardItem imageClip = snapCoveClip(QStringLiteral("image"));
    SnapCoveClipboardFormat pngFormat;
    pngFormat.name = QStringLiteral("image/png");
    pngFormat.data = png;
    imageClip.formats.append(pngFormat);
    imageClip.formats.append(snapCoveTextFormat(QStringLiteral("HTML Format"),
                                                QStringLiteral("<p>large html payload</p>")));
    bool duplicate = false;
    const qint64 imageId = storage.addClip(imageClip, false, &duplicate, &error);
    QVERIFY2(imageId > 0, qPrintable(error));

    const QImage decoded = storage.image(imageId, &error);
    QVERIFY2(!decoded.isNull(), qPrintable(error));
    QCOMPARE(decoded.size(), source.size());
    QCOMPARE(decoded.pixelColor(16, 12), QColor(20, 140, 220));
    QCOMPARE(storage.formats(imageId, &error).size(), imageClip.formats.size());

    const qint64 textId =
        storage.addClip(snapCoveClip(QStringLiteral("no image")), false, &duplicate, &error);
    QVERIFY(textId > 0);
    error.clear();
    QVERIFY(storage.image(textId, &error).isNull());
    QVERIFY2(error.isEmpty(), qPrintable(error));

    QByteArray bmp;
    QBuffer bmpBuffer(&bmp);
    QVERIFY(bmpBuffer.open(QIODevice::WriteOnly));
    QVERIFY(source.save(&bmpBuffer, "BMP"));
    bmpBuffer.close();
    SnapCoveClipboardItem bmpClip = snapCoveClip(QStringLiteral("bmp image"));
    bmpClip.formats.append({QStringLiteral("image/bmp"), bmp});
    const qint64 bmpId = storage.addClip(bmpClip, false, &duplicate, &error);
    QVERIFY2(bmpId > 0, qPrintable(error));
    const QImage bmpDecoded = storage.image(bmpId, &error);
    QVERIFY2(!bmpDecoded.isNull(), qPrintable(error));
    QCOMPARE(bmpDecoded.size(), source.size());
}

QTEST_MAIN(TestClipboardStorage)
#include "test_clipboard_storage.moc"
