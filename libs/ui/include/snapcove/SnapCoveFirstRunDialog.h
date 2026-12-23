// @Author      ：幸运锦鲤
// @Time        : 2026-11-12
// @version     : C++
// @Update time : 2026-12-23
// @Description : 首次运行引导对话框

#pragma once

#include <QDialog>

namespace snapcove
{

class SnapCoveConfigServiceInterface;
class SnapCoveTranslationInterface;

class SnapCoveFirstRunDialog final : public QDialog
{
    Q_OBJECT

  public:
    SnapCoveFirstRunDialog(SnapCoveConfigServiceInterface* config,
                           SnapCoveTranslationInterface* translation, QWidget* parent = nullptr);

  signals:
    void snapCoveOpenSettingsRequested();

  private:
    QString snapCoveText(const QString& key, const QString& fallback) const;
    QString snapCoveShortcut(const QString& actionId, const QString& defaultSequence) const;

    SnapCoveConfigServiceInterface* snapCoveConfig_ = nullptr;
    SnapCoveTranslationInterface* snapCoveTranslation_ = nullptr;
};

}
