// @Author      ：幸运锦鲤
// @Time        : 2026-11-12
// @version     : C++
// @Update time : 2026-12-23
// @Description : 插件加载、生命周期与状态管理

#pragma once

#include <snapcove/SnapCovePluginContextImpl.h>
#include <snapcove/SnapCovePluginInterface.h>
#include <snapcove/SnapCoveStaticPluginRegistry.h>

#include <QObject>
#include <QStringList>
#include <QVector>

#include <memory>
#include <vector>

class QPluginLoader;

namespace snapcove
{

enum class SnapCovePluginState
{
    Discovered,
    Initialized,
    Started,
    Stopped,
    Shutdown,
    Rejected,
    Failed,
    Skipped
};

struct SnapCovePluginInfo
{
    QString id;
    QString name;
    QString version;
    QString path;
    SnapCovePluginManifest manifest;
    SnapCovePluginState state = SnapCovePluginState::Discovered;
    QString error;
    bool isStatic = false;
    int loadOrder = -1;
};

class SnapCovePluginHost final : public QObject
{
    Q_OBJECT

  public:
    SnapCovePluginHost(SnapCovePluginContextServices services, QString appVersion,
                       QObject* parent = nullptr);
    ~SnapCovePluginHost() override;

    bool addStaticPlugin(const SnapCoveStaticPluginEntry& entry, QString* error);
    int discoverStaticPlugins(QString* error);
    int discoverDynamic(const QString& directory, QString* error);

    bool loadAll(QStringList* errors = nullptr);
    bool startAll(QStringList* errors = nullptr);
    void stopAll();
    void shutdownAll();

    QVector<SnapCovePluginInfo> plugins() const;
    SnapCovePluginInterface* plugin(const QString& id) const;
    SnapCovePluginInfo info(const QString& id) const;

    static QString stateName(SnapCovePluginState state);

  signals:
    void snapCovePluginStateChanged(const QString& id, SnapCovePluginState state);

  private:
    struct Entry
    {
        SnapCovePluginManifest manifest;
        QString path;
        bool isStatic = false;
        std::function<std::unique_ptr<SnapCovePluginInterface>()> factory;
        std::unique_ptr<QPluginLoader> loader;
        std::unique_ptr<SnapCovePluginInterface> staticInstance;
        SnapCovePluginInterface* instance = nullptr;
        std::unique_ptr<SnapCovePluginContextImpl> context;
        SnapCovePluginState state = SnapCovePluginState::Discovered;
        QString error;
        int loadOrder = -1;
        bool initializeAttempted = false;
        bool initializeSucceeded = false;
    };

    void setState(Entry& entry, SnapCovePluginState state, const QString& error = {});
    bool validateEntries(QStringList* errors);
    bool computeLoadOrder(QStringList* errors);
    QVector<int> snapCoveLoadOrder_;
    std::vector<Entry> snapCoveEntries_;
    SnapCovePluginContextServices snapCoveServices_;
    QString snapCoveAppVersion_;
    bool snapCoveLoadAllCalled_ = false;
};

}
