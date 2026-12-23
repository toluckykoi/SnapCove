// @Author      ：幸运锦鲤
// @Time        : 2026-11-12
// @version     : C++
// @Update time : 2026-12-23
// @Description : 插件上下文实现

#include <snapcove/SnapCovePluginContextImpl.h>

#include <snapcove/SnapCoveLog.h>
#include <snapcove/SnapCovePluginApi.h>

#include <utility>

namespace snapcove
{

namespace
{

class SnapCoveScopedPluginLogger final : public SnapCoveLoggerInterface
{
  public:
    SnapCoveScopedPluginLogger(SnapCoveLoggerInterface* base, QString prefix)
        : snapCoveBase_(base), snapCovePrefix_(std::move(prefix))
    {
    }

    void log(SnapCoveLogLevel level, const QString& message) override
    {
        const QString text = snapCovePrefix_ + message;
        if (snapCoveBase_)
        {
            snapCoveBase_->log(level, text);
        }
        else
        {
            SnapCoveLog::write(level, QString::fromLatin1(logcategory::Plugin), text);
        }
    }

  private:
    SnapCoveLoggerInterface* snapCoveBase_ = nullptr;
    QString snapCovePrefix_;
};

}

SnapCovePluginContextImpl::SnapCovePluginContextImpl(QString pluginId,
                                                     SnapCovePluginContextServices services,
                                                     QString appVersion)
    : snapCovePluginId_(std::move(pluginId)), snapCoveAppVersion_(std::move(appVersion)),
      snapCoveDialogParent_(services.dialogParent)
{
    snapCoveScopedLogger_ = std::make_unique<SnapCoveScopedPluginLogger>(
        services.logger, QStringLiteral("[%1] ").arg(snapCovePluginId_));

    snapCoveServices_.insert(static_cast<int>(SnapCoveServiceId::Logger),
                             snapCoveScopedLogger_.get());
    snapCoveServices_.insert(static_cast<int>(SnapCoveServiceId::Config), services.config);
    snapCoveServices_.insert(static_cast<int>(SnapCoveServiceId::Actions), services.actions);
    snapCoveServices_.insert(static_cast<int>(SnapCoveServiceId::Events), services.events);
    snapCoveServices_.insert(static_cast<int>(SnapCoveServiceId::Storage), services.storage);
    snapCoveServices_.insert(static_cast<int>(SnapCoveServiceId::Translation),
                             services.translation);
    snapCoveServices_.insert(static_cast<int>(SnapCoveServiceId::Platform), services.platform);
    snapCoveServices_.insert(static_cast<int>(SnapCoveServiceId::Capture), services.capture);
    snapCoveServices_.insert(static_cast<int>(SnapCoveServiceId::Overlay), services.overlay);
    snapCoveServices_.insert(static_cast<int>(SnapCoveServiceId::Output), services.output);
    snapCoveServices_.insert(static_cast<int>(SnapCoveServiceId::Ui), services.ui);
    snapCoveServices_.insert(static_cast<int>(SnapCoveServiceId::Annotations),
                             services.annotations);
    snapCoveServices_.insert(static_cast<int>(SnapCoveServiceId::Exporters), services.exporters);
    snapCoveServices_.insert(static_cast<int>(SnapCoveServiceId::Editor), services.editor);
    snapCoveServices_.insert(static_cast<int>(SnapCoveServiceId::History), services.history);
    snapCoveServices_.insert(static_cast<int>(SnapCoveServiceId::LongShot), services.longShot);
    snapCoveServices_.insert(static_cast<int>(SnapCoveServiceId::Record), services.record);
}

SnapCovePluginContextImpl::~SnapCovePluginContextImpl() = default;

int SnapCovePluginContextImpl::apiVersion() const
{
    return SNAPCOVE_PLUGIN_API_VERSION;
}

QString SnapCovePluginContextImpl::appVersion() const
{
    return snapCoveAppVersion_;
}

QString SnapCovePluginContextImpl::pluginId() const
{
    return snapCovePluginId_;
}

SnapCoveService* SnapCovePluginContextImpl::service(SnapCoveServiceId id)
{
    const auto it = snapCoveServices_.constFind(static_cast<int>(id));
    if (it == snapCoveServices_.constEnd())
    {
        SNAPCOVE_LOG_WARN(logcategory::Plugin, QStringLiteral("插件 %1 请求了不可用的服务 id=%2")
                                                   .arg(snapCovePluginId_)
                                                   .arg(static_cast<int>(id)));
        return nullptr;
    }
    return it.value();
}

QWidget* SnapCovePluginContextImpl::dialogParent()
{
    return snapCoveDialogParent_;
}

}
