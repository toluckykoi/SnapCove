// @Author      ：幸运锦鲤
// @Time        : 2026-11-12
// @version     : C++
// @Update time : 2026-12-23
// @Description : 插件清单等插件公共 API 定义

#pragma once

#include <QString>
#include <QStringList>

namespace snapcove
{

inline constexpr int SNAPCOVE_PLUGIN_API_VERSION = 1;

struct SnapCovePluginManifest
{
    QString id;
    QString name;
    QString version;
    int apiVersion = SNAPCOVE_PLUGIN_API_VERSION;
    QString minAppVersion;
    QStringList dependencies;
    QStringList capabilities;
    QStringList platforms;
};

}

#define SNAPCOVE_PLUGIN_INTERFACE_IID "com.snapcove.plugin.interface/1"
