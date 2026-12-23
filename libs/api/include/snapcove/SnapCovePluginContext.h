// @Author      ：幸运锦鲤
// @Time        : 2026-11-12
// @version     : C++
// @Update time : 2026-12-23
// @Description : 插件上下文，向插件提供服务与注册能力

#pragma once

#include <snapcove/SnapCoveActionRegistryInterface.h>
#include <snapcove/SnapCoveAnnotationRegistryInterface.h>
#include <snapcove/SnapCoveCaptureServiceInterface.h>
#include <snapcove/SnapCoveConfigServiceInterface.h>
#include <snapcove/SnapCoveEditorServiceInterface.h>
#include <snapcove/SnapCoveEventBusInterface.h>
#include <snapcove/SnapCoveExporterInterface.h>
#include <snapcove/SnapCoveHistoryServiceInterface.h>
#include <snapcove/SnapCoveLoggerInterface.h>
#include <snapcove/SnapCoveLongShotServiceInterface.h>
#include <snapcove/SnapCoveOutputServiceInterface.h>
#include <snapcove/SnapCoveOverlayServiceInterface.h>
#include <snapcove/SnapCovePlatformServiceInterface.h>
#include <snapcove/SnapCoveRecordServiceInterface.h>
#include <snapcove/SnapCoveService.h>
#include <snapcove/SnapCoveStorageServiceInterface.h>
#include <snapcove/SnapCoveTranslationInterface.h>
#include <snapcove/SnapCoveUiRegistryInterface.h>

#include <QString>

class QWidget;

namespace snapcove
{

class SnapCovePluginContext
{
  public:
    virtual ~SnapCovePluginContext() = default;

    virtual int apiVersion() const = 0;
    virtual QString appVersion() const = 0;
    virtual QString pluginId() const = 0;
    virtual SnapCoveService* service(SnapCoveServiceId id) = 0;
    virtual QWidget* dialogParent() = 0;

    template <typename T> T* serviceAs(SnapCoveServiceId id)
    {
        return dynamic_cast<T*>(service(id));
    }

    SnapCoveLoggerInterface* logger()
    {
        return serviceAs<SnapCoveLoggerInterface>(SnapCoveServiceId::Logger);
    }
    SnapCoveConfigServiceInterface* config()
    {
        return serviceAs<SnapCoveConfigServiceInterface>(SnapCoveServiceId::Config);
    }
    SnapCoveActionRegistryInterface* actions()
    {
        return serviceAs<SnapCoveActionRegistryInterface>(SnapCoveServiceId::Actions);
    }
    SnapCoveEventBusInterface* events()
    {
        return serviceAs<SnapCoveEventBusInterface>(SnapCoveServiceId::Events);
    }
    SnapCoveStorageServiceInterface* storage()
    {
        return serviceAs<SnapCoveStorageServiceInterface>(SnapCoveServiceId::Storage);
    }
    SnapCoveTranslationInterface* translation()
    {
        return serviceAs<SnapCoveTranslationInterface>(SnapCoveServiceId::Translation);
    }
    SnapCovePlatformServiceInterface* platform()
    {
        return serviceAs<SnapCovePlatformServiceInterface>(SnapCoveServiceId::Platform);
    }
    SnapCoveCaptureServiceInterface* capture()
    {
        return serviceAs<SnapCoveCaptureServiceInterface>(SnapCoveServiceId::Capture);
    }
    SnapCoveOverlayServiceInterface* overlay()
    {
        return serviceAs<SnapCoveOverlayServiceInterface>(SnapCoveServiceId::Overlay);
    }
    SnapCoveOutputServiceInterface* output()
    {
        return serviceAs<SnapCoveOutputServiceInterface>(SnapCoveServiceId::Output);
    }
    SnapCoveUiRegistryInterface* ui()
    {
        return serviceAs<SnapCoveUiRegistryInterface>(SnapCoveServiceId::Ui);
    }
    SnapCoveAnnotationRegistryInterface* annotations()
    {
        return serviceAs<SnapCoveAnnotationRegistryInterface>(SnapCoveServiceId::Annotations);
    }
    SnapCoveExporterRegistryInterface* exporters()
    {
        return serviceAs<SnapCoveExporterRegistryInterface>(SnapCoveServiceId::Exporters);
    }
    SnapCoveEditorServiceInterface* editor()
    {
        return serviceAs<SnapCoveEditorServiceInterface>(SnapCoveServiceId::Editor);
    }
    SnapCoveHistoryServiceInterface* history()
    {
        return serviceAs<SnapCoveHistoryServiceInterface>(SnapCoveServiceId::History);
    }
    SnapCoveLongShotServiceInterface* longShot()
    {
        return serviceAs<SnapCoveLongShotServiceInterface>(SnapCoveServiceId::LongShot);
    }
    SnapCoveRecordServiceInterface* record()
    {
        return serviceAs<SnapCoveRecordServiceInterface>(SnapCoveServiceId::Record);
    }

    QString configKey(const QString& key) const
    {
        return QStringLiteral("snapcove.plugins.%1.%2").arg(pluginId(), key);
    }
};

}
