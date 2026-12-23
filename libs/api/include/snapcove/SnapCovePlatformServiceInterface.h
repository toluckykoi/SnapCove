// @Author      ：幸运锦鲤
// @Time        : 2026-11-12
// @version     : C++
// @Update time : 2026-12-23
// @Description : 平台服务接口，提供热键、鼠标与系统能力

#pragma once

#include <snapcove/SnapCoveCaptureTypes.h>
#include <snapcove/SnapCoveService.h>

#include <QKeySequence>
#include <QPoint>
#include <QRect>
#include <QString>
#include <QVector>

#include <functional>

namespace snapcove
{

enum class SnapCoveScrollAxis
{
    Vertical,
    Horizontal
};

class SnapCovePlatformServiceInterface : public SnapCoveService
{
  public:
    ~SnapCovePlatformServiceInterface() override = default;

    virtual QString platformName() const = 0;
    virtual QVector<SnapCoveScreenInfo> screens() const = 0;
    virtual QRect virtualDesktopPhysical() const = 0;
    virtual QPoint cursorPositionPhysical() const = 0;
    virtual bool screenAtPhysical(const QPoint& point, SnapCoveScreenInfo* screen) const = 0;

    virtual bool windowAtPhysical(const QPoint&, SnapCoveWindowInfo*, bool detectElements = true,
                                  bool uiAutomation = true) const
    {
        Q_UNUSED(detectElements)
        Q_UNUSED(uiAutomation)
        return false;
    }

    virtual bool uiAutomationPending() const
    {
        return false;
    }

    virtual bool windowCompositingAvailable() const
    {
        return true;
    }

    virtual void requestFocusedTextInputProbe() const {}
    virtual bool focusedTextInputProbePending() const
    {
        return false;
    }
    virtual bool takeFocusedTextInputRect(QRect* rectPhysical, qint64 maxAgeMs = 2000) const
    {
        Q_UNUSED(rectPhysical)
        Q_UNUSED(maxAgeMs)
        return false;
    }

    virtual quintptr windowHandleAtPhysical(const QPoint&) const
    {
        return 0;
    }

    virtual QRect windowContentRectPhysical(quintptr) const
    {
        return {};
    }

    virtual QRect windowFrameRectPhysical(quintptr) const
    {
        return {};
    }

    virtual QVector<quintptr> ownTopLevelHandlesIntersecting(const QRect&) const
    {
        return {};
    }

    virtual bool sendScrollWheelToWindow(quintptr, const QPoint&, int, QString* error = nullptr,
                                         SnapCoveScrollAxis = SnapCoveScrollAxis::Vertical)
    {
        if (error)
        {
            *error = QStringLiteral("当前平台不支持模拟滚轮");
        }
        return false;
    }

    virtual bool sendScrollWheelInput(const QPoint&, int, QString* error = nullptr,
                                      SnapCoveScrollAxis = SnapCoveScrollAxis::Vertical)
    {
        if (error)
        {
            *error = QStringLiteral("当前平台不支持注入滚轮事件");
        }
        return false;
    }

    virtual bool ensureWindowForeground(quintptr windowHandle)
    {
        Q_UNUSED(windowHandle)
        return false;
    }

    virtual bool sendScrollLines(quintptr windowHandle, int lines, QString* error = nullptr,
                                 SnapCoveScrollAxis = SnapCoveScrollAxis::Vertical)
    {
        Q_UNUSED(windowHandle)
        Q_UNUSED(lines)
        if (error)
        {
            *error = QStringLiteral("当前平台不支持滚动消息");
        }
        return false;
    }

    virtual bool installWheelHook(
        std::function<void(int delta, const QPoint& point, SnapCoveScrollAxis axis)> handler,
        QString* error = nullptr)
    {
        Q_UNUSED(handler)
        if (error)
        {
            *error = QStringLiteral("当前平台不支持全局滚轮监听");
        }
        return false;
    }

    virtual void uninstallWheelHook() {}

    virtual bool registerGlobalShortcut(const QString& actionId, const QKeySequence& sequence,
                                        QString* error) = 0;
    virtual void unregisterGlobalShortcut(const QString& actionId) = 0;
    virtual void setGlobalShortcutHandler(std::function<void(const QString&)> handler) = 0;
};

}
