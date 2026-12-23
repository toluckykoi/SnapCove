// @Author      ：幸运锦鲤
// @Time        : 2026-11-12
// @version     : C++
// @Update time : 2026-12-23
// @Description : 标注插件入口

#pragma once

#include <snapcove/SnapCovePluginInterface.h>

#include <QString>

namespace snapcove
{

class SnapCoveAnnotationRegistryInterface;
class SnapCoveConfigServiceInterface;
class SnapCoveLoggerInterface;
class SnapCovePluginContext;

class SnapCoveAnnotationPlugin final : public SnapCovePluginInterface
{
  public:
    SnapCoveAnnotationPlugin();
    ~SnapCoveAnnotationPlugin() override;

    static SnapCovePluginManifest staticManifest();

    bool initialize(SnapCovePluginContext* context, QString* error) override;
    bool start(QString* error) override;
    bool stop(QString* error) override;
    void shutdown() noexcept override;

  private:
    bool snapCoveRegisterConfig(QString* error);

    SnapCovePluginContext* snapCoveContext_ = nullptr;
    SnapCoveLoggerInterface* snapCoveLogger_ = nullptr;
    SnapCoveConfigServiceInterface* snapCoveConfig_ = nullptr;
    SnapCoveAnnotationRegistryInterface* snapCoveAnnotations_ = nullptr;
    bool snapCoveStarted_ = false;
};

}
