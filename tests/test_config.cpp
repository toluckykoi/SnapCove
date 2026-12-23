// @Author      ：幸运锦鲤
// @Time        : 2026-11-12
// @version     : C++
// @Update time : 2026-12-23
// @Description : 配置服务测试

#include <snapcove/SnapCoveConfigService.h>

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTemporaryDir>
#include <QtTest>

using namespace snapcove;

namespace
{

SnapCoveConfigItemSchema snapCoveItem(const QString& key, SnapCoveConfigType type,
                                      const QVariant& defaultValue,
                                      const QString& page = QStringLiteral("testPage"),
                                      const QVariantMap& constraints = {})
{
    SnapCoveConfigItemSchema item;
    item.key = key;
    item.type = type;
    item.defaultValue = defaultValue;
    item.page = page;
    item.labelKey = key;
    item.constraints = constraints;
    return item;
}

QVector<SnapCoveConfigItemSchema> snapCoveTestSchema()
{
    QVariantMap enumConstraints;
    enumConstraints.insert(QStringLiteral("options"),
                           QStringList{QStringLiteral("a"), QStringLiteral("b")});
    QVariantMap intConstraints;
    intConstraints.insert(QStringLiteral("min"), 0);
    intConstraints.insert(QStringLiteral("max"), 10);

    return {
        snapCoveItem(QStringLiteral("snapcove.test.bool"), SnapCoveConfigType::Bool, false),
        snapCoveItem(QStringLiteral("snapcove.test.int"), SnapCoveConfigType::Int, 1,
                     QStringLiteral("testPage"), intConstraints),
        snapCoveItem(QStringLiteral("snapcove.test.enum"), SnapCoveConfigType::Enum,
                     QStringLiteral("a"), QStringLiteral("testPage"), enumConstraints),
        snapCoveItem(QStringLiteral("snapcove.test.key"), SnapCoveConfigType::KeySequence,
                     QStringLiteral("Ctrl+Alt+W")),
        snapCoveItem(QStringLiteral("snapcove.test.list"), SnapCoveConfigType::StringList,
                     QStringList{QStringLiteral("one")}),
    };
}

struct SnapCoveConfigFiles
{
    QString main;
    QString backup;
};

SnapCoveConfigFiles snapCoveFiles(const QTemporaryDir& directory)
{
    return {QDir(directory.path()).filePath(QStringLiteral("config.json")),
            QDir(directory.path()).filePath(QStringLiteral("config.backup.json"))};
}

}

class TestConfig : public QObject
{
    Q_OBJECT

  private slots:
    void defaultsComeFromSchema();
    void persistenceRoundTrip();
    void corruptMainRecoversBackup();
    void migratesVersionZeroFile();
    void importExportRoundTrip();
    void observersReceiveChanges();
    void invalidSchemaAndValuesAreRejected();
    void resetPageAndAll();
};

void TestConfig::defaultsComeFromSchema()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const SnapCoveConfigFiles files = snapCoveFiles(directory);

    SnapCoveConfigService service;
    QString error;
    QVERIFY2(service.initialize(files.main, files.backup, &error), qPrintable(error));
    QVERIFY2(service.registerSchema(snapCoveTestSchema(), &error), qPrintable(error));

    QCOMPARE(service.value(QStringLiteral("snapcove.test.bool")).toBool(), false);
    QCOMPARE(service.value(QStringLiteral("snapcove.test.int")).toInt(), 1);
    QCOMPARE(service.value(QStringLiteral("snapcove.test.enum")).toString(), QStringLiteral("a"));
    QCOMPARE(service.value(QStringLiteral("snapcove.test.key")).toString(),
             QStringLiteral("Ctrl+Alt+W"));
    QCOMPARE(service.value(QStringLiteral("snapcove.test.list")).toStringList(),
             QStringList{QStringLiteral("one")});
}

void TestConfig::persistenceRoundTrip()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const SnapCoveConfigFiles files = snapCoveFiles(directory);

    {
        SnapCoveConfigService service;
        QString error;
        QVERIFY(service.initialize(files.main, files.backup, &error));
        QVERIFY(service.registerSchema(snapCoveTestSchema(), &error));
        QVERIFY(service.setValue(QStringLiteral("snapcove.test.bool"), true, &error));
        QVERIFY(service.setValue(QStringLiteral("snapcove.test.int"), 7, &error));
        QVERIFY(
            service.setValue(QStringLiteral("snapcove.test.enum"), QStringLiteral("b"), &error));
        QVERIFY2(service.flush(&error), qPrintable(error));
    }

    QVERIFY(QFileInfo::exists(files.main));

    SnapCoveConfigService reloaded;
    QString error;
    QVERIFY(reloaded.initialize(files.main, files.backup, &error));
    QVERIFY(reloaded.registerSchema(snapCoveTestSchema(), &error));
    QCOMPARE(reloaded.value(QStringLiteral("snapcove.test.bool")).toBool(), true);
    QCOMPARE(reloaded.value(QStringLiteral("snapcove.test.int")).toInt(), 7);
    QCOMPARE(reloaded.value(QStringLiteral("snapcove.test.enum")).toString(), QStringLiteral("b"));
}

void TestConfig::corruptMainRecoversBackup()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const SnapCoveConfigFiles files = snapCoveFiles(directory);

    {
        SnapCoveConfigService service;
        QString error;
        QVERIFY(service.initialize(files.main, files.backup, &error));
        QVERIFY(service.registerSchema(snapCoveTestSchema(), &error));
        QVERIFY(service.setValue(QStringLiteral("snapcove.test.int"), 7, &error));
        QVERIFY(service.flush(&error));

        QVERIFY(service.setValue(QStringLiteral("snapcove.test.int"), 8, &error));
        QVERIFY(service.flush(&error));
    }

    QVERIFY(QFileInfo::exists(files.backup));

    QFile corrupt(files.main);
    QVERIFY(corrupt.open(QIODevice::WriteOnly | QIODevice::Truncate));
    corrupt.write("{ this is not json");
    corrupt.close();

    SnapCoveConfigService recovered;
    QString error;
    QVERIFY2(recovered.initialize(files.main, files.backup, &error), qPrintable(error));
    QVERIFY(recovered.registerSchema(snapCoveTestSchema(), &error));
    QCOMPARE(recovered.value(QStringLiteral("snapcove.test.int")).toInt(), 8);

    const QStringList entries =
        QDir(directory.path()).entryList({QStringLiteral("config.json.corrupt-*")}, QDir::Files);
    QCOMPARE(entries.size(), 1);
}

void TestConfig::migratesVersionZeroFile()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const SnapCoveConfigFiles files = snapCoveFiles(directory);

    QJsonObject root;
    root.insert(QStringLiteral("version"), 0);
    root.insert(QStringLiteral("snapcove.test.int"), 33);
    QFile file(files.main);
    QVERIFY(file.open(QIODevice::WriteOnly));
    file.write(QJsonDocument(root).toJson());
    file.close();

    SnapCoveConfigService service;
    QString error;
    QVERIFY2(service.initialize(files.main, files.backup, &error), qPrintable(error));
    QVERIFY(service.registerSchema(snapCoveTestSchema(), &error));
    QCOMPARE(service.value(QStringLiteral("snapcove.test.int")).toInt(), 10);
}

void TestConfig::importExportRoundTrip()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const SnapCoveConfigFiles files = snapCoveFiles(directory);
    const QString exported = QDir(directory.path()).filePath(QStringLiteral("export.json"));

    SnapCoveConfigService service;
    QString error;
    QVERIFY(service.initialize(files.main, files.backup, &error));
    QVERIFY(service.registerSchema(snapCoveTestSchema(), &error));
    QVERIFY(service.setValue(QStringLiteral("snapcove.test.bool"), true, &error));
    QVERIFY(service.setValue(QStringLiteral("snapcove.test.int"), 6, &error));
    QVERIFY2(service.exportTo(exported, &error), qPrintable(error));

    QVERIFY(service.resetAll(&error));
    QCOMPARE(service.value(QStringLiteral("snapcove.test.int")).toInt(), 1);

    QVERIFY2(service.importFrom(exported, &error), qPrintable(error));
    QCOMPARE(service.value(QStringLiteral("snapcove.test.bool")).toBool(), true);
    QCOMPARE(service.value(QStringLiteral("snapcove.test.int")).toInt(), 6);
}

void TestConfig::observersReceiveChanges()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const SnapCoveConfigFiles files = snapCoveFiles(directory);

    SnapCoveConfigService service;
    QString error;
    QVERIFY(service.initialize(files.main, files.backup, &error));
    QVERIFY(service.registerSchema(snapCoveTestSchema(), &error));

    int observed = 0;
    QString lastKey;
    QVariant lastValue;
    const int token = service.addObserver(
        [&observed, &lastKey, &lastValue](const QString& key, const QVariant& value)
        {
            ++observed;
            lastKey = key;
            lastValue = value;
        });

    QVERIFY(service.setValue(QStringLiteral("snapcove.test.int"), 4, &error));
    QCOMPARE(observed, 1);
    QCOMPARE(lastKey, QStringLiteral("snapcove.test.int"));
    QCOMPARE(lastValue.toInt(), 4);

    service.removeObserver(token);
    QVERIFY(service.setValue(QStringLiteral("snapcove.test.int"), 5, &error));
    QCOMPARE(observed, 1);
}

void TestConfig::invalidSchemaAndValuesAreRejected()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const SnapCoveConfigFiles files = snapCoveFiles(directory);

    SnapCoveConfigService service;
    QString error;
    QVERIFY(service.initialize(files.main, files.backup, &error));

    SnapCoveConfigItemSchema badKey;
    badKey.key = QStringLiteral("test.bad");
    badKey.type = SnapCoveConfigType::Bool;
    badKey.defaultValue = false;
    badKey.page = QStringLiteral("testPage");
    badKey.labelKey = QStringLiteral("test");
    QVERIFY(!service.registerSchema({badKey}, &error));

    QVERIFY(service.registerSchema(snapCoveTestSchema(), &error));
    QVERIFY(!service.registerSchema(snapCoveTestSchema(), &error));

    error.clear();
    QVERIFY(!service.setValue(QStringLiteral("snapcove.test.unknown"), 1, &error));
    QVERIFY(!error.isEmpty());

    QVERIFY(
        !service.setValue(QStringLiteral("snapcove.test.enum"), QStringLiteral("nope"), &error));

    QVERIFY(service.setValue(QStringLiteral("snapcove.test.int"), 999, &error));
    QCOMPARE(service.value(QStringLiteral("snapcove.test.int")).toInt(), 10);
}

void TestConfig::resetPageAndAll()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    const SnapCoveConfigFiles files = snapCoveFiles(directory);

    SnapCoveConfigService service;
    QString error;
    QVERIFY(service.initialize(files.main, files.backup, &error));
    QVERIFY(service.registerSchema(snapCoveTestSchema(), &error));

    QVERIFY(service.setValue(QStringLiteral("snapcove.test.bool"), true, &error));
    QVERIFY(service.setValue(QStringLiteral("snapcove.test.int"), 9, &error));
    QVERIFY(service.resetPage(QStringLiteral("testPage"), &error));
    QCOMPARE(service.value(QStringLiteral("snapcove.test.bool")).toBool(), false);
    QCOMPARE(service.value(QStringLiteral("snapcove.test.int")).toInt(), 1);

    QVERIFY(service.setValue(QStringLiteral("snapcove.test.bool"), true, &error));
    QVERIFY(service.resetAll(&error));
    QCOMPARE(service.value(QStringLiteral("snapcove.test.bool")).toBool(), false);
}

QTEST_GUILESS_MAIN(TestConfig)

#include "test_config.moc"
