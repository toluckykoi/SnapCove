// @Author      ：幸运锦鲤
// @Time        : 2026-11-12
// @version     : C++
// @Update time : 2026-12-23
// @Description : 输出服务实现

#pragma once

#include <snapcove/SnapCoveOutputServiceInterface.h>

#include <QPointer>

class QWidget;

namespace snapcove
{

class SnapCoveConfigServiceInterface;
class SnapCoveExporterRegistryInterface;
class SnapCoveToast;
class SnapCoveTranslationInterface;

class SnapCoveOutputService final : public SnapCoveOutputServiceInterface
{
  public:
    explicit SnapCoveOutputService(SnapCoveExporterRegistryInterface* exporters,
                                   QWidget* dialogParent = nullptr,
                                   SnapCoveTranslationInterface* translation = nullptr,
                                   SnapCoveConfigServiceInterface* config = nullptr);
    ~SnapCoveOutputService() override;

    bool copyImage(const QImage& image, QString* error) override;
    bool saveImageWithDialog(const QImage& image, QWidget* parent, const QString& suggestedPath,
                             QString* savedPath, QString* error) override;
    bool saveImage(const QImage& image, const QString& path, const QString& format, int quality,
                   QString* error) override;

    void showToast(const QString& message, int durationMs = 2500) override;
    void showError(const QString& title, const QString& message) override;

  private:
    QString snapCoveResolveFormat(const QString& path, const QString& requested) const;
    QString snapCoveText(const QString& key, const QString& fallback) const;
    int snapCoveConfiguredQuality() const;

    SnapCoveExporterRegistryInterface* snapCoveExporters_ = nullptr;
    QWidget* snapCoveDialogParent_ = nullptr;
    SnapCoveTranslationInterface* snapCoveTranslation_ = nullptr;
    SnapCoveConfigServiceInterface* snapCoveConfig_ = nullptr;
    QPointer<QWidget> snapCoveToast_;
};

}
