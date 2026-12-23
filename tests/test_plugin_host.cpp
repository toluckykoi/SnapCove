// @Author      ：幸运锦鲤
// @Time        : 2026-11-12
// @version     : C++
// @Update time : 2026-12-23
// @Description : 插件宿主测试

#include <snapcove/SnapCovePluginHost.h>
#include <snapcove/SnapCoveStaticPluginRegistry.h>

#include <QStringList>
#include <QtTest>

#include <memory>
#include <stdexcept>

using namespace snapcove;

namespace
{

struct SnapCoveTestBehavior
{
    QString id;
    QStringList initializeOrder;
    QStringList startOrder;
    QStringList stopOrder;
    QStringList shutdownOrder;
    bool failInitialize = false;
    bool failStart = false;
    bool throwInitialize = false;
    bool throwStart = false;
    int initializeCalls = 0;
    int startCalls = 0;
};

class SnapCoveTestPlugin final : public SnapCovePluginInterface
{
  public:
    explicit SnapCoveTestPlugin(std::shared_ptr<SnapCoveTestBehavior> behavior)
        : snapCoveBehavior_(std::move(behavior))
    {
    }

    bool initialize(SnapCovePluginContext* context, QString* error) override
    {
        Q_UNUSED(context)
        ++snapCoveBehavior_->initializeCalls;
        snapCoveBehavior_->initializeOrder.append(snapCoveBehavior_->id);
        if (snapCoveBehavior_->throwInitialize)
        {
            throw std::runtime_error("intentional initialize exception");
        }
        if (snapCoveBehavior_->failInitialize)
        {
            if (error)
            {
                *error = QStringLiteral("intentional initialize failure");
            }
            return false;
        }
        return true;
    }

    bool start(QString* error) override
    {
        ++snapCoveBehavior_->startCalls;
        snapCoveBehavior_->startOrder.append(snapCoveBehavior_->id);
        if (snapCoveBehavior_->throwStart)
        {
            throw std::runtime_error("intentional start exception");
        }
        if (snapCoveBehavior_->failStart)
        {
            if (error)
            {
                *error = QStringLiteral("intentional start failure");
            }
            return false;
        }
        return true;
    }

    bool stop(QString* error) override
    {
        Q_UNUSED(error)
        snapCoveBehavior_->stopOrder.append(snapCoveBehavior_->id);
        return true;
    }

    void shutdown() noexcept override
    {
        snapCoveBehavior_->shutdownOrder.append(snapCoveBehavior_->id);
    }

  private:
    std::shared_ptr<SnapCoveTestBehavior> snapCoveBehavior_;
};

SnapCovePluginManifest snapCoveManifest(const QString& id, const QStringList& dependencies = {},
                                        int apiVersion = SNAPCOVE_PLUGIN_API_VERSION,
                                        const QString& minAppVersion = {},
                                        const QStringList& platforms = {})
{
    SnapCovePluginManifest manifest;
    manifest.id = id;
    manifest.name = id;
    manifest.version = QStringLiteral("1.0.0");
    manifest.apiVersion = apiVersion;
    manifest.minAppVersion = minAppVersion;
    manifest.dependencies = dependencies;
    manifest.platforms = platforms;
    return manifest;
}

SnapCoveStaticPluginEntry snapCoveEntry(const SnapCovePluginManifest& manifest,
                                        const std::shared_ptr<SnapCoveTestBehavior>& behavior)
{
    SnapCoveStaticPluginEntry entry;
    entry.manifest = manifest;
    entry.factory = [behavior] { return std::make_unique<SnapCoveTestPlugin>(behavior); };
    return entry;
}

class SnapCoveRegisteredPlugin final : public SnapCovePluginInterface
{
  public:
    static SnapCovePluginManifest staticManifest()
    {
        return snapCoveManifest(QStringLiteral("com.test.registered"));
    }

    bool initialize(SnapCovePluginContext*, QString*) override
    {
        return true;
    }
    bool start(QString*) override
    {
        return true;
    }
    bool stop(QString*) override
    {
        return true;
    }
    void shutdown() noexcept override {}
};

}

SNAPCOVE_REGISTER_STATIC_PLUGIN(TestRegistered, SnapCoveRegisteredPlugin)

class TestPluginHost : public QObject
{
    Q_OBJECT

  private slots:
    void init();
    void cleanup();

    void staticRegistryIsDiscovered();
    void lifecycleRunsInDependencyOrder();
    void duplicateIdsAreRejected();
    void missingDependencyIsSkipped();
    void dependencyCycleIsSkipped();
    void failedInitializeSkipsDependents();
    void failedStartSkipsDependents();
    void lifecycleExceptionsAreIsolated();
    void incompatiblePluginsAreRejected();
    void twentyPluginChainIsDeterministic();
    void shutdownIsReverseOrderAndIdempotent();

  private:
    SnapCovePluginHost makeHost()
    {
        SnapCovePluginContextServices services;
        return SnapCovePluginHost(services, QStringLiteral("1.0.0"));
    }
};

void TestPluginHost::init() {}

void TestPluginHost::cleanup()
{
    SnapCoveStaticPluginRegistry::clear();
}

void TestPluginHost::staticRegistryIsDiscovered()
{
    SnapCovePluginHost host = makeHost();
    QString discoverError;
    QVERIFY(host.discoverStaticPlugins(&discoverError) >= 1);
    QStringList errors;
    QVERIFY(host.loadAll(&errors));
    QVERIFY2(errors.isEmpty(), qPrintable(errors.join(QStringLiteral("; "))));
    QVERIFY(host.startAll(&errors));

    const SnapCovePluginInfo info = host.info(QStringLiteral("com.test.registered"));
    QCOMPARE(info.state, SnapCovePluginState::Started);
    QVERIFY(info.isStatic);
    QVERIFY(host.plugin(QStringLiteral("com.test.registered")) != nullptr);
}

void TestPluginHost::lifecycleRunsInDependencyOrder()
{
    auto a = std::make_shared<SnapCoveTestBehavior>();
    a->id = QStringLiteral("com.test.a");
    auto b = std::make_shared<SnapCoveTestBehavior>();
    b->id = QStringLiteral("com.test.b");
    auto c = std::make_shared<SnapCoveTestBehavior>();
    c->id = QStringLiteral("com.test.c");

    SnapCovePluginHost host = makeHost();
    QVERIFY(host.addStaticPlugin(snapCoveEntry(snapCoveManifest(a->id), a), nullptr));
    QVERIFY(host.addStaticPlugin(snapCoveEntry(snapCoveManifest(b->id, {a->id}), b), nullptr));
    QVERIFY(host.addStaticPlugin(snapCoveEntry(snapCoveManifest(c->id, {b->id}), c), nullptr));

    QVERIFY(host.loadAll());
    QVERIFY(host.startAll());

    QCOMPARE(a->initializeOrder, QStringList{a->id});
    QCOMPARE(b->initializeOrder, QStringList{b->id});
    QCOMPARE(c->initializeOrder, QStringList{c->id});
    QCOMPARE(a->startOrder, QStringList{a->id});
    QCOMPARE(c->startOrder, QStringList{c->id});

    const QVector<SnapCovePluginInfo> infos = host.plugins();
    QCOMPARE(infos.size(), 3);
    QCOMPARE(host.info(a->id).loadOrder, 0);
    QCOMPARE(host.info(b->id).loadOrder, 1);
    QCOMPARE(host.info(c->id).loadOrder, 2);

    host.stopAll();
    QCOMPARE(c->stopOrder, QStringList{c->id});
    QVERIFY(c->shutdownOrder.isEmpty());
    host.shutdownAll();
    QCOMPARE(c->shutdownOrder, QStringList{c->id});
    QCOMPARE(host.info(c->id).state, SnapCovePluginState::Shutdown);
}

void TestPluginHost::duplicateIdsAreRejected()
{
    auto first = std::make_shared<SnapCoveTestBehavior>();
    first->id = QStringLiteral("com.test.duplicate");
    auto second = std::make_shared<SnapCoveTestBehavior>();
    second->id = QStringLiteral("com.test.duplicate");

    SnapCovePluginHost host = makeHost();
    QVERIFY(host.addStaticPlugin(snapCoveEntry(snapCoveManifest(first->id), first), nullptr));
    QVERIFY(host.addStaticPlugin(snapCoveEntry(snapCoveManifest(second->id), second), nullptr));

    QStringList errors;
    QVERIFY(host.loadAll(&errors));
    QCOMPARE(errors.size(), 1);
    QCOMPARE(first->initializeCalls, 0);
    QCOMPARE(second->initializeCalls, 0);
    for (const SnapCovePluginInfo& info : host.plugins())
    {
        QCOMPARE(info.state, SnapCovePluginState::Rejected);
    }
}

void TestPluginHost::missingDependencyIsSkipped()
{
    auto plugin = std::make_shared<SnapCoveTestBehavior>();
    plugin->id = QStringLiteral("com.test.missing");

    SnapCovePluginHost host = makeHost();
    QVERIFY(host.addStaticPlugin(
        snapCoveEntry(snapCoveManifest(plugin->id, {QStringLiteral("com.test.ghost")}), plugin),
        nullptr));

    QStringList errors;
    QVERIFY(host.loadAll(&errors));
    QCOMPARE(host.info(plugin->id).state, SnapCovePluginState::Skipped);
    QCOMPARE(plugin->initializeCalls, 0);
    QVERIFY(!errors.isEmpty());
}

void TestPluginHost::dependencyCycleIsSkipped()
{
    auto a = std::make_shared<SnapCoveTestBehavior>();
    a->id = QStringLiteral("com.test.cycle.a");
    auto b = std::make_shared<SnapCoveTestBehavior>();
    b->id = QStringLiteral("com.test.cycle.b");

    SnapCovePluginHost host = makeHost();
    QVERIFY(host.addStaticPlugin(snapCoveEntry(snapCoveManifest(a->id, {b->id}), a), nullptr));
    QVERIFY(host.addStaticPlugin(snapCoveEntry(snapCoveManifest(b->id, {a->id}), b), nullptr));

    QStringList errors;
    QVERIFY(host.loadAll(&errors));
    QCOMPARE(host.info(a->id).state, SnapCovePluginState::Skipped);
    QCOMPARE(host.info(b->id).state, SnapCovePluginState::Skipped);
    QCOMPARE(a->initializeCalls, 0);
    QCOMPARE(b->initializeCalls, 0);
    QVERIFY(errors.size() >= 2);
}

void TestPluginHost::failedInitializeSkipsDependents()
{
    auto bad = std::make_shared<SnapCoveTestBehavior>();
    bad->id = QStringLiteral("com.test.badinit");
    bad->failInitialize = true;
    auto dependent = std::make_shared<SnapCoveTestBehavior>();
    dependent->id = QStringLiteral("com.test.dependent");
    auto independent = std::make_shared<SnapCoveTestBehavior>();
    independent->id = QStringLiteral("com.test.independent");

    SnapCovePluginHost host = makeHost();
    QVERIFY(host.addStaticPlugin(snapCoveEntry(snapCoveManifest(bad->id), bad), nullptr));
    QVERIFY(host.addStaticPlugin(
        snapCoveEntry(snapCoveManifest(dependent->id, {bad->id}), dependent), nullptr));
    QVERIFY(host.addStaticPlugin(snapCoveEntry(snapCoveManifest(independent->id), independent),
                                 nullptr));

    QVERIFY(host.loadAll());
    QCOMPARE(host.info(bad->id).state, SnapCovePluginState::Failed);
    QCOMPARE(host.info(dependent->id).state, SnapCovePluginState::Skipped);
    QCOMPARE(host.info(independent->id).state, SnapCovePluginState::Initialized);
    QCOMPARE(dependent->initializeCalls, 0);

    QVERIFY(host.startAll());
    QCOMPARE(host.info(independent->id).state, SnapCovePluginState::Started);
    QCOMPARE(host.info(dependent->id).state, SnapCovePluginState::Skipped);
}

void TestPluginHost::failedStartSkipsDependents()
{
    auto bad = std::make_shared<SnapCoveTestBehavior>();
    bad->id = QStringLiteral("com.test.badstart");
    bad->failStart = true;
    auto dependent = std::make_shared<SnapCoveTestBehavior>();
    dependent->id = QStringLiteral("com.test.startdependent");

    SnapCovePluginHost host = makeHost();
    QVERIFY(host.addStaticPlugin(snapCoveEntry(snapCoveManifest(bad->id), bad), nullptr));
    QVERIFY(host.addStaticPlugin(
        snapCoveEntry(snapCoveManifest(dependent->id, {bad->id}), dependent), nullptr));

    QVERIFY(host.loadAll());
    QVERIFY(host.startAll());
    QCOMPARE(host.info(bad->id).state, SnapCovePluginState::Failed);
    QCOMPARE(host.info(dependent->id).state, SnapCovePluginState::Skipped);
    QCOMPARE(dependent->startCalls, 0);
}

void TestPluginHost::lifecycleExceptionsAreIsolated()
{
    auto thrower = std::make_shared<SnapCoveTestBehavior>();
    thrower->id = QStringLiteral("com.test.throwinit");
    thrower->throwInitialize = true;
    auto healthy = std::make_shared<SnapCoveTestBehavior>();
    healthy->id = QStringLiteral("com.test.afterthrow");

    SnapCovePluginHost host = makeHost();
    QVERIFY(host.addStaticPlugin(snapCoveEntry(snapCoveManifest(thrower->id), thrower), nullptr));
    QVERIFY(host.addStaticPlugin(snapCoveEntry(snapCoveManifest(healthy->id), healthy), nullptr));

    QVERIFY(host.loadAll());
    QCOMPARE(host.info(thrower->id).state, SnapCovePluginState::Failed);
    QCOMPARE(host.info(healthy->id).state, SnapCovePluginState::Initialized);
    QCOMPARE(host.plugin(thrower->id), nullptr);

    QVERIFY(host.startAll());
    QCOMPARE(host.info(healthy->id).state, SnapCovePluginState::Started);
}

void TestPluginHost::incompatiblePluginsAreRejected()
{
    auto apiMismatch = std::make_shared<SnapCoveTestBehavior>();
    apiMismatch->id = QStringLiteral("com.test.api");
    auto futureApp = std::make_shared<SnapCoveTestBehavior>();
    futureApp->id = QStringLiteral("com.test.futureapp");
    auto wrongPlatform = std::make_shared<SnapCoveTestBehavior>();
    wrongPlatform->id = QStringLiteral("com.test.platform");

    SnapCovePluginHost host = makeHost();
    QVERIFY(host.addStaticPlugin(
        snapCoveEntry(snapCoveManifest(apiMismatch->id, {}, 999), apiMismatch), nullptr));
    QVERIFY(host.addStaticPlugin(
        snapCoveEntry(snapCoveManifest(futureApp->id, {}, 1, QStringLiteral("99.0.0")), futureApp),
        nullptr));
    QVERIFY(host.addStaticPlugin(
        snapCoveEntry(snapCoveManifest(wrongPlatform->id, {}, 1, {}, {QStringLiteral("plan9")}),
                      wrongPlatform),
        nullptr));

    QVERIFY(host.loadAll());
    QCOMPARE(host.info(apiMismatch->id).state, SnapCovePluginState::Rejected);
    QCOMPARE(host.info(futureApp->id).state, SnapCovePluginState::Rejected);
    QCOMPARE(host.info(wrongPlatform->id).state, SnapCovePluginState::Rejected);
    QCOMPARE(apiMismatch->initializeCalls, 0);
}

void TestPluginHost::twentyPluginChainIsDeterministic()
{
    QVector<std::shared_ptr<SnapCoveTestBehavior>> behaviors;
    SnapCovePluginHost host = makeHost();
    for (int index = 0; index < 20; ++index)
    {
        auto behavior = std::make_shared<SnapCoveTestBehavior>();
        behavior->id = QStringLiteral("com.test.chain.p%1").arg(index, 2, 10, QLatin1Char('0'));
        behaviors.append(behavior);
        const QStringList dependencies =
            index == 0 ? QStringList{} : QStringList{behaviors[index - 1]->id};
        QVERIFY(host.addStaticPlugin(
            snapCoveEntry(snapCoveManifest(behavior->id, dependencies), behavior), nullptr));
    }

    QVERIFY(host.loadAll());
    QVERIFY(host.startAll());
    for (int index = 0; index < 20; ++index)
    {
        QCOMPARE(host.info(behaviors[index]->id).loadOrder, index);
        QCOMPARE(host.info(behaviors[index]->id).state, SnapCovePluginState::Started);
    }

    host.shutdownAll();
    QCOMPARE(behaviors.last()->shutdownOrder, QStringList{behaviors.last()->id});
}

void TestPluginHost::shutdownIsReverseOrderAndIdempotent()
{
    auto first = std::make_shared<SnapCoveTestBehavior>();
    first->id = QStringLiteral("com.test.first");
    auto second = std::make_shared<SnapCoveTestBehavior>();
    second->id = QStringLiteral("com.test.second");

    auto* host = new SnapCovePluginHost(SnapCovePluginContextServices{}, QStringLiteral("1.0.0"));
    QVERIFY(host->addStaticPlugin(snapCoveEntry(snapCoveManifest(first->id), first), nullptr));
    QVERIFY(host->addStaticPlugin(snapCoveEntry(snapCoveManifest(second->id), second), nullptr));
    QVERIFY(host->loadAll());
    QVERIFY(host->startAll());
    host->stopAll();
    host->shutdownAll();
    host->shutdownAll();

    QCOMPARE(first->shutdownOrder, QStringList{first->id});
    QCOMPARE(second->shutdownOrder, QStringList{second->id});
    delete host;
}

QTEST_GUILESS_MAIN(TestPluginHost)

#include "test_plugin_host.moc"
