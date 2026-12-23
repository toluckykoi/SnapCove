// @Author      ：幸运锦鲤
// @Time        : 2026-11-12
// @version     : C++
// @Update time : 2026-12-23
// @Description : 静态插件注册表

#pragma once

#include <snapcove/SnapCovePluginApi.h>
#include <snapcove/SnapCovePluginInterface.h>

#include <QVector>

#include <functional>
#include <memory>

namespace snapcove
{

struct SnapCoveStaticPluginEntry
{
    SnapCovePluginManifest manifest;
    std::function<std::unique_ptr<SnapCovePluginInterface>()> factory;
};

class SnapCoveStaticPluginRegistry
{
  public:
    static void add(const SnapCovePluginManifest& manifest,
                    std::function<std::unique_ptr<SnapCovePluginInterface>()> factory);
    static QVector<SnapCoveStaticPluginEntry> all();
    static void clear();

  private:
    static QVector<SnapCoveStaticPluginEntry>& entries();
};

}

#define SNAPCOVE_REGISTER_STATIC_PLUGIN(RegistrarName, Class)                                      \
    namespace                                                                                      \
    {                                                                                              \
    const bool snapCoveStaticPluginRegistrar_##RegistrarName = []                                  \
    {                                                                                              \
        ::snapcove::SnapCoveStaticPluginRegistry::add(                                             \
            Class::staticManifest(), []() -> std::unique_ptr<::snapcove::SnapCovePluginInterface>  \
            { return std::make_unique<Class>(); });                                                \
        return true;                                                                               \
    }();                                                                                           \
    }
