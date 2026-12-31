// @Author      ：幸运锦鲤
// @Time        : 2026-11-12
// @version     : C++
// @Update time : 2026-12-23
// @Description : 翻译服务实现，负责语言加载与切换

#include <snapcove/SnapCoveTranslationService.h>

#include <snapcove/SnapCoveLog.h>

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLibraryInfo>
#include <QLocale>
#include <QTranslator>

#include <algorithm>

namespace snapcove
{

namespace
{

const QStringList& snapCoveSupportedLanguages()
{
    static const QStringList languages{
        QStringLiteral("zh_CN"), QStringLiteral("zh_TW"), QStringLiteral("en_US"),
        QStringLiteral("ja_JP"), QStringLiteral("ko_KR"), QStringLiteral("ru_RU"),
        QStringLiteral("de_DE")};
    return languages;
}

}

SnapCoveTranslationService::SnapCoveTranslationService(QObject* parent) : QObject(parent) {}

SnapCoveTranslationService::~SnapCoveTranslationService()
{
    if (snapCoveQtTranslator_)
    {
        QCoreApplication::removeTranslator(snapCoveQtTranslator_.get());
    }
}

bool SnapCoveTranslationService::initialize(const QString& initialLanguage, QString* error)
{
    snapCoveDictionaries_.clear();
    snapCoveMissingKeys_.clear();

    QStringList errors;
    for (const QString& code : snapCoveSupportedLanguages())
    {
        QString loadError;
        if (!loadDictionary(code, &loadError))
        {
            errors.append(loadError);
        }
    }

    if (snapCoveDictionaries_.isEmpty())
    {
        if (error)
        {
            *error = errors.join(QStringLiteral("; "));
        }
        return false;
    }

    const QString resolved = resolveLanguage(initialLanguage);
    if (!snapCoveDictionaries_.contains(resolved))
    {
        snapCoveLanguage_ = snapCoveDictionaries_.contains(QStringLiteral("en_US"))
                                ? QStringLiteral("en_US")
                                : snapCoveDictionaries_.constBegin().key();
    }
    else
    {
        snapCoveLanguage_ = resolved;
    }

    snapCoveInstallQtTranslator(snapCoveLanguage_);
    SNAPCOVE_LOG_INFO(logcategory::Translation,
                      QStringLiteral("翻译初始化完成 language=%1 dictionaries=%2")
                          .arg(snapCoveLanguage_)
                          .arg(snapCoveDictionaries_.size()));
    return true;
}

QString SnapCoveTranslationService::text(const QString& key) const
{
    const auto dictIt = snapCoveDictionaries_.constFind(snapCoveLanguage_);
    if (dictIt != snapCoveDictionaries_.constEnd())
    {
        const auto textIt = dictIt.value().constFind(key);
        if (textIt != dictIt.value().constEnd())
        {
            return textIt.value();
        }
    }

    const auto englishIt = snapCoveDictionaries_.constFind(QStringLiteral("en_US"));
    if (englishIt != snapCoveDictionaries_.constEnd())
    {
        const auto textIt = englishIt.value().constFind(key);
        if (textIt != englishIt.value().constEnd())
        {
            return textIt.value();
        }
    }

    if (!snapCoveMissingKeys_.contains(key))
    {
        snapCoveMissingKeys_.insert(key);
        SNAPCOVE_LOG_WARN(logcategory::Translation, QStringLiteral("缺少翻译键: %1").arg(key));
    }
    return key;
}

QString SnapCoveTranslationService::language() const
{
    return snapCoveLanguage_;
}

bool SnapCoveTranslationService::setLanguage(const QString& languageCode)
{
    QString resolved;
    if (languageCode.isEmpty() || languageCode == QStringLiteral("system"))
    {
        resolved = resolveLanguage(QStringLiteral("system"));
    }
    else
    {
        resolved = resolveLanguage(languageCode);
    }

    if (!snapCoveDictionaries_.contains(resolved))
    {
        SNAPCOVE_LOG_WARN(logcategory::Translation,
                          QStringLiteral("不支持的语言: %1").arg(languageCode));
        return false;
    }
    if (snapCoveLanguage_ == resolved)
    {
        return true;
    }

    snapCoveLanguage_ = resolved;
    snapCoveInstallQtTranslator(snapCoveLanguage_);
    SNAPCOVE_LOG_INFO(logcategory::Translation,
                      QStringLiteral("切换语言: %1").arg(snapCoveLanguage_));
    emit snapCoveLanguageChanged(snapCoveLanguage_);
    return true;
}

QStringList SnapCoveTranslationService::availableLanguages() const
{
    QStringList codes = snapCoveDictionaries_.keys();
    std::sort(codes.begin(), codes.end());
    return codes;
}

bool SnapCoveTranslationService::loadDictionary(const QString& languageCode, QString* error)
{
    const QString path = QStringLiteral(":/snapcove/i18n/%1.json").arg(languageCode);
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
    {
        if (error)
        {
            *error = QStringLiteral("无法打开翻译文件: %1").arg(path);
        }
        return false;
    }

    QJsonParseError parseError{};
    const QJsonDocument document = QJsonDocument::fromJson(file.readAll(), &parseError);
    if (parseError.error != QJsonParseError::NoError || !document.isObject())
    {
        if (error)
        {
            *error =
                QStringLiteral("翻译文件格式错误: %1 (%2)").arg(path, parseError.errorString());
        }
        return false;
    }

    QHash<QString, QString> dictionary;
    const QJsonObject object = document.object();
    for (auto it = object.constBegin(); it != object.constEnd(); ++it)
    {
        dictionary.insert(it.key(), it.value().toString());
    }
    snapCoveDictionaries_.insert(languageCode, dictionary);
    return true;
}

bool SnapCoveTranslationService::snapCoveInstallQtTranslator(const QString& languageCode)
{
    if (snapCoveQtTranslator_)
    {
        QCoreApplication::removeTranslator(snapCoveQtTranslator_.get());
        snapCoveQtTranslator_.reset();
    }

    if (languageCode == QStringLiteral("en_US"))
    {
        return true;
    }

    QStringList candidates{QStringLiteral("qtbase_%1").arg(languageCode),
                           QStringLiteral("qt_%1").arg(languageCode)};
    const int separator = languageCode.indexOf(QLatin1Char('_'));
    if (separator > 0)
    {
        // Qt 内置翻译除 zh_CN / zh_TW 外按基础语言命名（如 qtbase_ja.qm）
        const QString baseLanguage = languageCode.left(separator);
        candidates.append(QStringLiteral("qtbase_%1").arg(baseLanguage));
        candidates.append(QStringLiteral("qt_%1").arg(baseLanguage));
    }

    QStringList directories;
    const QString translationsPath = QLibraryInfo::path(QLibraryInfo::TranslationsPath);
    if (!translationsPath.isEmpty())
    {
        directories.append(translationsPath);
    }
    const QString applicationDir = QCoreApplication::applicationDirPath();
    if (!applicationDir.isEmpty())
    {
        // 打包后 Qt 翻译可能位于可执行文件的相对目录（qt.conf 缺失或布局差异时兜底）
        directories.append(QDir(applicationDir).filePath(QStringLiteral("translations")));
        directories.append(
            QDir(applicationDir).filePath(QStringLiteral("../translations")));
        directories.append(
            QDir(applicationDir).filePath(QStringLiteral("../Resources/translations")));
    }
    directories.removeDuplicates();

    for (const QString& directory : directories)
    {
        for (const QString& candidate : candidates)
        {
            auto translator = std::make_unique<QTranslator>();
            if (translator->load(candidate, directory))
            {
                QCoreApplication::installTranslator(translator.get());
                snapCoveQtTranslator_ = std::move(translator);
                return true;
            }
        }
    }

    SNAPCOVE_LOG_DEBUG(logcategory::Translation,
                       QStringLiteral("未找到 Qt 内置翻译: %1").arg(languageCode));
    return false;
}

QString SnapCoveTranslationService::resolveLanguage(const QString& languageCode)
{
    if (languageCode.isEmpty() || languageCode == QStringLiteral("system"))
    {
        const QLocale locale = QLocale::system();
        switch (locale.language())
        {
        case QLocale::Chinese:
        {
            const QLocale::Script script = locale.script();
            const QLocale::Territory territory = locale.territory();
            if (script == QLocale::TraditionalHanScript || territory == QLocale::Taiwan ||
                territory == QLocale::HongKong || territory == QLocale::Macau)
            {
                return QStringLiteral("zh_TW");
            }
            return QStringLiteral("zh_CN");
        }
        case QLocale::Japanese:
            return QStringLiteral("ja_JP");
        case QLocale::Korean:
            return QStringLiteral("ko_KR");
        case QLocale::Russian:
            return QStringLiteral("ru_RU");
        case QLocale::German:
            return QStringLiteral("de_DE");
        default:
            return QStringLiteral("en_US");
        }
    }

    QString normalized = languageCode;
    normalized.replace(QLatin1Char('-'), QLatin1Char('_'));
    if (normalized.startsWith(QStringLiteral("zh"), Qt::CaseInsensitive))
    {
        if (normalized.contains(QStringLiteral("Hant"), Qt::CaseInsensitive) ||
            normalized.endsWith(QStringLiteral("_TW"), Qt::CaseInsensitive) ||
            normalized.endsWith(QStringLiteral("_HK"), Qt::CaseInsensitive) ||
            normalized.endsWith(QStringLiteral("_MO"), Qt::CaseInsensitive))
        {
            return QStringLiteral("zh_TW");
        }
        return QStringLiteral("zh_CN");
    }
    if (normalized.startsWith(QStringLiteral("en"), Qt::CaseInsensitive))
    {
        return QStringLiteral("en_US");
    }
    if (normalized.startsWith(QStringLiteral("ja"), Qt::CaseInsensitive))
    {
        return QStringLiteral("ja_JP");
    }
    if (normalized.startsWith(QStringLiteral("ko"), Qt::CaseInsensitive))
    {
        return QStringLiteral("ko_KR");
    }
    if (normalized.startsWith(QStringLiteral("ru"), Qt::CaseInsensitive))
    {
        return QStringLiteral("ru_RU");
    }
    if (normalized.startsWith(QStringLiteral("de"), Qt::CaseInsensitive))
    {
        return QStringLiteral("de_DE");
    }
    return languageCode;
}

}
