// @Author      ：幸运锦鲤
// @Time        : 2026-11-12
// @version     : C++
// @Update time : 2026-12-23
// @Description : 平台服务实现

#pragma once

#include <snapcove/SnapCovePlatformServiceInterface.h>

#include <QVector>

#include <functional>
#include <memory>

namespace snapcove
{

class SnapCoveGlobalHotkeyManager;
class SnapCoveGlobalMouseHook;

class SnapCovePlatformService final : public SnapCovePlatformServiceInterface
{
  public:
    SnapCovePlatformService();
    ~SnapCovePlatformService() override;

    bool initialize(QString* error);
    bool refreshScreens(QString* error);
    void shutdown();

    QString platformName() const override;
    QVector<SnapCoveScreenInfo> screens() const override;
    QRect virtualDesktopPhysical() const override;
    QPoint cursorPositionPhysical() const override;
    bool screenAtPhysical(const QPoint& point, SnapCoveScreenInfo* screen) const override;
    bool windowAtPhysical(const QPoint& point, SnapCoveWindowInfo* window,
                          bool detectElements = true, bool uiAutomation = true) const override;
    bool uiAutomationPending() const override;
    bool windowCompositingAvailable() const override;
    void requestFocusedTextInputProbe() const override;
    bool focusedTextInputProbePending() const override;
    bool takeFocusedTextInputRect(QRect* rectPhysical, qint64 maxAgeMs = 2000) const override;

    quintptr windowHandleAtPhysical(const QPoint& physicalPoint) const override;
    QRect windowContentRectPhysical(quintptr nativeHandle) const override;
    QRect windowFrameRectPhysical(quintptr nativeHandle) const override;
    QVector<quintptr> ownTopLevelHandlesIntersecting(const QRect& physicalRect) const override;
    bool ensureWindowForeground(quintptr windowHandle) override;
    bool sendScrollLines(quintptr windowHandle, int lines, QString* error = nullptr,
                         SnapCoveScrollAxis axis = SnapCoveScrollAxis::Vertical) override;
    bool sendScrollWheelToWindow(quintptr windowHandle, const QPoint& physicalPoint, int notches,
                                 QString* error = nullptr,
                                 SnapCoveScrollAxis axis = SnapCoveScrollAxis::Vertical) override;
    bool sendScrollWheelInput(const QPoint& physicalPoint, int notches, QString* error = nullptr,
                              SnapCoveScrollAxis axis = SnapCoveScrollAxis::Vertical) override;
    bool installWheelHook(
        std::function<void(int delta, const QPoint& point, SnapCoveScrollAxis axis)> handler,
        QString* error = nullptr) override;
    void uninstallWheelHook() override;

    bool registerGlobalShortcut(const QString& actionId, const QKeySequence& sequence,
                                QString* error) override;
    void unregisterGlobalShortcut(const QString& actionId) override;
    void setGlobalShortcutHandler(std::function<void(const QString&)> handler) override;

    void unregisterAllGlobalShortcuts();

  private:
    std::unique_ptr<SnapCoveGlobalHotkeyManager> snapCoveHotkeys_;
    std::unique_ptr<SnapCoveGlobalMouseHook> snapCoveMouseHook_;
    QVector<SnapCoveScreenInfo> snapCoveScreens_;
};

}
