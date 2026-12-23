// @Author      ：幸运锦鲤
// @Time        : 2026-11-12
// @version     : C++
// @Update time : 2026-12-23
// @Description : 插件上下文实现

#pragma once

#include <snapcove/SnapCovePluginContext.h>

#include <snapcove/SnapCoveLongShotServiceInterface.h>
#include <snapcove/SnapCoveRecordServiceInterface.h>

#include <QHash>
#include <QString>

#include <memory>

namespace snapcove
{

struct SnapCovePluginContextServices
{
    SnapCoveLoggerInterface* logger = nullptr;
    SnapCoveConfigServiceInterface* config = nullptr;
    SnapCoveActionRegistryInterface* actions = nullptr;
    SnapCoveEventBusInterface* events = nullptr;
    SnapCoveStorageServiceInterface* storage = nullptr;
    SnapCoveTranslationInterface* translation = nullptr;
    SnapCovePlatformServiceInterface* platform = nullptr;
    SnapCoveCaptureServiceInterface* capture = nullptr;
    SnapCoveOverlayServiceInterface* overlay = nullptr;
    SnapCoveOutputServiceInterface* output = nullptr;
    SnapCoveUiRegistryInterface* ui = nullptr;
    SnapCoveAnnotationRegistryInterface* annotations = nullptr;
    SnapCoveExporterRegistryInterface* exporters = nullptr;
    SnapCoveEditorServiceInterface* editor = nullptr;
    SnapCoveHistoryServiceInterface* history = nullptr;
    SnapCoveLongShotServiceInterface* longShot = nullptr;
    SnapCoveRecordServiceInterface* record = nullptr;
    QWidget* dialogParent = nullptr;
};

class SnapCovePluginContextImpl final : public SnapCovePluginContext
{
  public:
    SnapCovePluginContextImpl(QString pluginId, SnapCovePluginContextServices services,
                              QString appVersion);
    ~SnapCovePluginContextImpl() override;

    int apiVersion() const override;
    QString appVersion() const override;
    QString pluginId() const override;
    SnapCoveService* service(SnapCoveServiceId id) override;
    QWidget* dialogParent() override;

  private:
    QString snapCovePluginId_;
    QString snapCoveAppVersion_;
    QWidget* snapCoveDialogParent_ = nullptr;
    QHash<int, SnapCoveService*> snapCoveServices_;
    std::unique_ptr<SnapCoveLoggerInterface> snapCoveScopedLogger_;
};

}
