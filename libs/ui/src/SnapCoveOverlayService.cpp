// @Author      ：幸运锦鲤
// @Time        : 2026-11-12
// @version     : C++
// @Update time : 2026-12-23
// @Description : 覆盖层服务实现

#include <snapcove/SnapCoveOverlayService.h>

#include <snapcove/SnapCoveOverlayManager.h>

#include <utility>

namespace snapcove
{

SnapCoveOverlayService::SnapCoveOverlayService(SnapCovePlatformServiceInterface* platform,
                                               SnapCoveCaptureServiceInterface* capture,
                                               SnapCoveTranslationInterface* translation)
    : snapCoveManager_(std::make_unique<SnapCoveOverlayManager>(platform, translation, nullptr))
{
    snapCoveManager_->setCaptureService(capture);
}

SnapCoveOverlayService::~SnapCoveOverlayService() = default;

bool SnapCoveOverlayService::isActive() const
{
    return snapCoveManager_->isActive();
}

bool SnapCoveOverlayService::beginSelection(const QVector<SnapCoveCaptureFrame>& frames,
                                            const SnapCoveOverlayOptions& options,
                                            SnapCoveOverlayCallback onFinished, QString* error)
{
    return snapCoveManager_->begin(frames, options, std::move(onFinished), error);
}

void SnapCoveOverlayService::cancelActive()
{
    snapCoveManager_->cancel();
}

void SnapCoveOverlayService::dismissKeptOverlay()
{
    snapCoveManager_->dismissKeptOverlay();
}

bool SnapCoveOverlayService::showShotHistoryFromKept(qint64 recordId, QString* error)
{
    return snapCoveManager_->showShotHistoryFromKept(recordId, error);
}

void SnapCoveOverlayService::setReselectionCallback(std::function<void()> callback)
{
    snapCoveManager_->setReselectionCallback(std::move(callback));
}

void SnapCoveOverlayService::setOverlaysSuspended(bool suspended)
{
    snapCoveManager_->setOverlaysSuspended(suspended);
}

bool SnapCoveOverlayService::navigateSelectionHistory(int delta, bool* applied)
{
    return snapCoveManager_->navigateSelectionHistory(delta, applied);
}

bool SnapCoveOverlayService::updateKeptSelectionDip(const QRect& selectionDip, QRect* appliedDip,
                                                    QRect* appliedPhysical, QString* error)
{
    return snapCoveManager_->updateKeptSelectionDip(selectionDip, appliedDip, appliedPhysical,
                                                    error);
}

bool SnapCoveOverlayService::updateKeptSelectionPhysical(const QRect& selectionPhysical,
                                                         QRect* appliedPhysical, QRect* appliedDip,
                                                         QString* error)
{
    return snapCoveManager_->updateKeptSelectionPhysical(selectionPhysical, appliedPhysical,
                                                         appliedDip, error);
}

}
