// @Author      ：幸运锦鲤
// @Time        : 2026-11-12
// @version     : C++
// @Update time : 2026-12-23
// @Description : 动作作用域、上下文与描述符等公共类型

#pragma once

#include <QKeySequence>
#include <QList>
#include <QString>
#include <QVariantMap>

#include <functional>

class QWidget;

namespace snapcove
{

enum class SnapCoveActionScope
{
    Global,
    CaptureOverlay,
    Editor,
    Pin,
    Clipboard
};

struct SnapCoveActionContext
{
    QVariantMap params;
    QWidget* sourceWidget = nullptr;
};

struct SnapCoveActionDescriptor
{
    QString id;
    QString titleKey;
    QString categoryKey;
    QString iconName;
    QList<QKeySequence> defaultShortcuts;
    SnapCoveActionScope scope = SnapCoveActionScope::Global;
    int order = 0;
    bool checkable = false;
    std::function<void(const SnapCoveActionContext&)> handler;
};

}
