// @Author      ：幸运锦鲤
// @Time        : 2026-11-12
// @version     : C++
// @Update time : 2026-12-23
// @Description : 覆盖层服务实现

#pragma once

#include <snapcove/SnapCoveOverlayServiceInterface.h>

#include <memory>

namespace snapcove
{

class SnapCoveCaptureServiceInterface;
class SnapCoveOverlayManager;
class SnapCovePlatformServiceInterface;
class SnapCoveTranslationInterface;

class SnapCoveOverlayService final : public SnapCoveOverlayServiceInterface
{
  public:
    SnapCoveOverlayService(SnapCovePlatformServiceInterface* platform,
                           SnapCoveCaptureServiceInterface* capture,
                           SnapCoveTranslationInterface* translation);
    ~SnapCoveOverlayService() override;

    bool isActive() const override;
    bool beginSelection(const QVector<SnapCoveCaptureFrame>& frames,
                        const SnapCoveOverlayOptions& options, SnapCoveOverlayCallback onFinished,
                        QString* error) override;
    void cancelActive() override;
    void dismissKeptOverlay() override;
    bool showShotHistoryFromKept(qint64 recordId, QString* error) override;
    bool updateKeptSelectionDip(const QRect& selectionDip, QRect* appliedDip,
                                QRect* appliedPhysical, QString* error) override;
    bool updateKeptSelectionPhysical(const QRect& selectionPhysical, QRect* appliedPhysical,
                                     QRect* appliedDip, QString* error) override;
    void setReselectionCallback(std::function<void()> callback) override;
    void setOverlaysSuspended(bool suspended) override;
    bool navigateSelectionHistory(int delta, bool* applied = nullptr) override;

  private:
    std::unique_ptr<SnapCoveOverlayManager> snapCoveManager_;
};

}
