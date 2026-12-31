// @Author      ：幸运锦鲤
// @Time        : 2026-11-12
// @version     : C++
// @Update time : 2026-12-23
// @Description : 多语言翻译字典与语言加载测试

#include <snapcove/SnapCoveTranslationService.h>

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLibraryInfo>
#include <QRegularExpression>
#include <QSet>
#include <QSignalSpy>
#include <QStringList>
#include <QtTest>

using namespace snapcove;

namespace
{

const QStringList& snapCoveTestLanguageCodes()
{
    static const QStringList codes{
        QStringLiteral("de_DE"), QStringLiteral("en_US"), QStringLiteral("ja_JP"),
        QStringLiteral("ko_KR"), QStringLiteral("ru_RU"), QStringLiteral("zh_CN"),
        QStringLiteral("zh_TW")};
    return codes;
}

QJsonObject snapCoveLoadRawDictionary(const QString& languageCode)
{
    QFile file(QStringLiteral(":/snapcove/i18n/%1.json").arg(languageCode));
    if (!file.open(QIODevice::ReadOnly))
    {
        return {};
    }
    return QJsonDocument::fromJson(file.readAll()).object();
}

QSet<QString> snapCovePlaceholders(const QString& text)
{
    QSet<QString> placeholders;
    static const QRegularExpression pattern(QStringLiteral("%[0-9]+|\\{[^{}\\s]+\\}"));
    auto it = pattern.globalMatch(text);
    while (it.hasNext())
    {
        placeholders.insert(it.next().captured(0));
    }
    return placeholders;
}

}

class TestTranslation : public QObject
{
    Q_OBJECT

  private slots:
    void loadsAllSupportedLanguages();
    void resolvesLanguageAliases();
    void rejectsUnsupportedLanguage();
    void dictionariesShareKeysAndPlaceholders();
    void looksUpEveryKeyInEveryLanguage();
    void translatesQtStandardWidgetStrings();
};

void TestTranslation::loadsAllSupportedLanguages()
{
    SnapCoveTranslationService service;
    QString error;
    QVERIFY2(service.initialize(QStringLiteral("zh_CN"), &error), qPrintable(error));
    QCOMPARE(service.availableLanguages(), snapCoveTestLanguageCodes());
    QCOMPARE(service.language(), QStringLiteral("zh_CN"));

    const QHash<QString, QString> nativeNames{
        {QStringLiteral("zh_CN"), QStringLiteral("简体中文")},
        {QStringLiteral("zh_TW"), QStringLiteral("繁體中文")},
        {QStringLiteral("en_US"), QStringLiteral("English")},
        {QStringLiteral("ja_JP"), QStringLiteral("日本語")},
        {QStringLiteral("ko_KR"), QStringLiteral("한국어")},
        {QStringLiteral("ru_RU"), QStringLiteral("Русский")},
        {QStringLiteral("de_DE"), QStringLiteral("Deutsch")}};

    for (const QString& code : snapCoveTestLanguageCodes())
    {
        QSignalSpy spy(&service, &SnapCoveTranslationService::snapCoveLanguageChanged);
        QVERIFY2(service.setLanguage(code), qPrintable(code));
        QCOMPARE(service.language(), code);
        QCOMPARE(service.text(QStringLiteral("settings.option.%1").arg(code)),
                 nativeNames.value(code));
        if (code != QStringLiteral("zh_CN"))
        {
            QCOMPARE(spy.count(), 1);
            QCOMPARE(spy.takeFirst().at(0).toString(), code);
        }
    }
}

void TestTranslation::resolvesLanguageAliases()
{
    SnapCoveTranslationService service;
    QVERIFY(service.initialize(QStringLiteral("zh_CN"), nullptr));

    const QVector<QPair<QString, QString>> cases{
        {QStringLiteral("zh-TW"), QStringLiteral("zh_TW")},
        {QStringLiteral("zh-Hant"), QStringLiteral("zh_TW")},
        {QStringLiteral("zh_HK"), QStringLiteral("zh_TW")},
        {QStringLiteral("zh-Hant-TW"), QStringLiteral("zh_TW")},
        {QStringLiteral("zh-CN"), QStringLiteral("zh_CN")},
        {QStringLiteral("zh-Hans"), QStringLiteral("zh_CN")},
        {QStringLiteral("en-GB"), QStringLiteral("en_US")},
        {QStringLiteral("ja"), QStringLiteral("ja_JP")},
        {QStringLiteral("ja-JP"), QStringLiteral("ja_JP")},
        {QStringLiteral("ko"), QStringLiteral("ko_KR")},
        {QStringLiteral("ru"), QStringLiteral("ru_RU")},
        {QStringLiteral("de"), QStringLiteral("de_DE")},
    };
    for (const auto& item : cases)
    {
        QVERIFY2(service.setLanguage(item.first), qPrintable(item.first));
        QCOMPARE(service.language(), item.second);
    }
}

void TestTranslation::rejectsUnsupportedLanguage()
{
    SnapCoveTranslationService service;
    QVERIFY(service.initialize(QStringLiteral("en_US"), nullptr));
    QVERIFY(!service.setLanguage(QStringLiteral("xx_XX")));
    QCOMPARE(service.language(), QStringLiteral("en_US"));
}

void TestTranslation::dictionariesShareKeysAndPlaceholders()
{
    const QJsonObject reference = snapCoveLoadRawDictionary(QStringLiteral("en_US"));
    QVERIFY(!reference.isEmpty());

    for (const QString& code : snapCoveTestLanguageCodes())
    {
        const QJsonObject dictionary = snapCoveLoadRawDictionary(code);
        QVERIFY2(!dictionary.isEmpty(), qPrintable(code));

        const QStringList keys = dictionary.keys();
        const QStringList referenceKeys = reference.keys();
        QList<QString> missing;
        for (const QString& key : referenceKeys)
        {
            if (!dictionary.contains(key))
            {
                missing.append(key);
            }
        }
        QList<QString> extra;
        for (const QString& key : keys)
        {
            if (!reference.contains(key))
            {
                extra.append(key);
            }
        }
        QVERIFY2(missing.isEmpty(),
                 qPrintable(QStringLiteral("%1 缺少键: %2（共 %3 个）")
                                .arg(code, missing.mid(0, 5).join(QStringLiteral(", ")))
                                .arg(missing.size())));
        QVERIFY2(extra.isEmpty(),
                 qPrintable(QStringLiteral("%1 多出键: %2")
                                .arg(code, extra.mid(0, 5).join(QStringLiteral(", ")))));

        for (const QString& key : referenceKeys)
        {
            const QString translated = dictionary.value(key).toString();
            QVERIFY2(!translated.trimmed().isEmpty(),
                     qPrintable(QStringLiteral("%1 空翻译: %2").arg(code, key)));
            const QSet<QString> expected = snapCovePlaceholders(reference.value(key).toString());
            const QSet<QString> actual = snapCovePlaceholders(translated);
            QVERIFY2(expected == actual,
                     qPrintable(QStringLiteral("%1 占位符不一致: %2").arg(code, key)));
        }
    }
}

void TestTranslation::looksUpEveryKeyInEveryLanguage()
{
    SnapCoveTranslationService service;
    QVERIFY(service.initialize(QStringLiteral("en_US"), nullptr));
    const QJsonObject reference = snapCoveLoadRawDictionary(QStringLiteral("en_US"));
    QVERIFY(!reference.isEmpty());

    for (const QString& code : snapCoveTestLanguageCodes())
    {
        QVERIFY(service.setLanguage(code));
        for (const QString& key : reference.keys())
        {
            const QString value = service.text(key);
            QVERIFY2(!value.isEmpty() && value != key,
                     qPrintable(QStringLiteral("%1 缺少可读翻译: %2").arg(code, key)));
        }
    }
}

void TestTranslation::translatesQtStandardWidgetStrings()
{
    const QString translationsDir = QLibraryInfo::path(QLibraryInfo::TranslationsPath);
    if (!QFileInfo::exists(
            QDir(translationsDir).filePath(QStringLiteral("qtbase_zh_CN.qm"))))
    {
        QSKIP("Qt 未安装 qtbase_zh_CN.qm，跳过标准控件翻译测试");
    }

    SnapCoveTranslationService service;
    QVERIFY(service.initialize(QStringLiteral("zh_CN"), nullptr));
    const QString undo = QCoreApplication::translate("QLineEdit", "&Undo");
    const QString selectAll = QCoreApplication::translate("QLineEdit", "Select All");
    QVERIFY2(undo.contains(QStringLiteral("撤消")), qPrintable(undo));
    QVERIFY2(selectAll.contains(QStringLiteral("全选")), qPrintable(selectAll));

    const QVector<QPair<QString, QString>> others{
        {QStringLiteral("zh_TW"), QStringLiteral("qtbase_zh_TW.qm")},
        {QStringLiteral("ja_JP"), QStringLiteral("qtbase_ja.qm")},
        {QStringLiteral("ko_KR"), QStringLiteral("qtbase_ko.qm")},
        {QStringLiteral("ru_RU"), QStringLiteral("qtbase_ru.qm")},
        {QStringLiteral("de_DE"), QStringLiteral("qtbase_de.qm")}};
    for (const auto& item : others)
    {
        if (!QFileInfo::exists(
                QDir(translationsDir).filePath(item.second)))
        {
            continue;
        }
        QVERIFY2(service.setLanguage(item.first), qPrintable(item.first));
        const QString translated = QCoreApplication::translate("QLineEdit", "&Undo");
        QVERIFY2(translated != QStringLiteral("&Undo"),
                 qPrintable(item.first + QStringLiteral(": ") + translated));
    }

    QVERIFY(service.setLanguage(QStringLiteral("en_US")));
    QCOMPARE(QCoreApplication::translate("QLineEdit", "&Undo"), QStringLiteral("&Undo"));
}

QTEST_GUILESS_MAIN(TestTranslation)

#include "test_translation.moc"
