// @Author      ：幸运锦鲤
// @Time        : 2026-11-12
// @version     : C++
// @Update time : 2026-12-23
// @Description : 静态插件注册表实现

#include <snapcove/SnapCoveStaticPluginRegistry.h>

#include <utility>

namespace snapcove
{

void SnapCoveStaticPluginRegistry::add(
    const SnapCovePluginManifest& manifest,
    std::function<std::unique_ptr<SnapCovePluginInterface>()> factory)
{
    if (!factory)
    {
        return;
    }
    entries().append(SnapCoveStaticPluginEntry{manifest, std::move(factory)});
}

QVector<SnapCoveStaticPluginEntry> SnapCoveStaticPluginRegistry::all()
{
    return entries();
}

void SnapCoveStaticPluginRegistry::clear()
{
    entries().clear();
}

QVector<SnapCoveStaticPluginEntry>& SnapCoveStaticPluginRegistry::entries()
{
    static QVector<SnapCoveStaticPluginEntry> snapCoveStaticEntries;
    return snapCoveStaticEntries;
}

}
