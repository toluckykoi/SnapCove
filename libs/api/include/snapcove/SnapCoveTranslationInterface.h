// @Author      ：幸运锦鲤
// @Time        : 2026-11-12
// @version     : C++
// @Update time : 2026-12-23
// @Description : 翻译服务接口与翻译辅助函数

#pragma once

#include <snapcove/SnapCoveService.h>

#include <QString>
#include <QStringList>

namespace snapcove
{

class SnapCoveTranslationInterface : public SnapCoveService
{
  public:
    ~SnapCoveTranslationInterface() override = default;

    virtual QString text(const QString& key) const = 0;
    virtual QString language() const = 0;
    virtual bool setLanguage(const QString& languageCode) = 0;
    virtual QStringList availableLanguages() const = 0;
};

inline QString snapCoveTranslate(const SnapCoveTranslationInterface* translation,
                                 const QString& key, const QString& fallback)
{
    if (!translation || key.isEmpty())
    {
        return fallback;
    }
    const QString translated = translation->text(key);
    return translated == key ? fallback : translated;
}

}
