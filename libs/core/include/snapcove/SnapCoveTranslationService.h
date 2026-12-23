// @Author      ：幸运锦鲤
// @Time        : 2026-11-12
// @version     : C++
// @Update time : 2026-12-23
// @Description : 翻译服务实现，负责语言加载与切换

#pragma once

#include <snapcove/SnapCoveTranslationInterface.h>

#include <QHash>
#include <QObject>
#include <QSet>

#include <memory>

class QTranslator;

namespace snapcove
{

class SnapCoveTranslationService final : public QObject, public SnapCoveTranslationInterface
{
    Q_OBJECT

  public:
    explicit SnapCoveTranslationService(QObject* parent = nullptr);
    ~SnapCoveTranslationService() override;

    bool initialize(const QString& initialLanguage, QString* error);

    QString text(const QString& key) const override;
    QString language() const override;
    bool setLanguage(const QString& languageCode) override;
    QStringList availableLanguages() const override;

  signals:
    void snapCoveLanguageChanged(const QString& languageCode);

  private:
    bool loadDictionary(const QString& languageCode, QString* error);
    bool snapCoveInstallQtTranslator(const QString& languageCode);
    static QString resolveLanguage(const QString& languageCode);

    QHash<QString, QHash<QString, QString>> snapCoveDictionaries_;
    QString snapCoveLanguage_;
    mutable QSet<QString> snapCoveMissingKeys_;
    std::unique_ptr<QTranslator> snapCoveQtTranslator_;
};

}
