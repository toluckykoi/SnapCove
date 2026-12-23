// @Author      ：幸运锦鲤
// @Time        : 2026-11-12
// @version     : C++
// @Update time : 2026-12-23
// @Description : 编辑器服务接口，处理编辑请求与编辑结果

#pragma once

#include <snapcove/SnapCoveHistoryTypes.h>
#include <snapcove/SnapCoveOverlayServiceInterface.h>
#include <snapcove/SnapCoveService.h>

#include <QImage>
#include <QKeySequence>
#include <QRect>
#include <QString>
#include <QStringList>

#include <functional>

namespace snapcove
{

struct SnapCoveEditorResult
{
    QImage image;
    QString annotationJson;
    QString savedPath;
    bool saved = false;
};

struct SnapCoveEditorRequest
{
    QImage image;
    QString sourceId;
    QString annotationJson;
    QString imagePath;
    SnapCoveHistorySnapshot historySnapshot;

    bool inlineMode = false;
    QRect inlineGeometryDip;
    bool pinEditMode = false;
    int pinEditMargin = 0;
    std::function<void(const QPoint& deltaDip)> pinMoveBy;
    qreal screenDpr = 1.0;
    std::function<void()> onClosed;

    bool liveSelection = false;
    QImage desktopImage;
    QRect desktopGeometryPhysical;
    QRect selectionPhysical;
    QRect selectionBoundsDip;
    QRect selectionBoundsPhysical;
    QVector<SnapCoveScreenInfo> screens;
    std::function<QPoint()> cursorPhysical;
    std::function<bool(const QRect& desiredDip, QRect* appliedDip, QRect* appliedPhysical)>
        inlineSelectionChanged;
    std::function<bool(const QRect& desiredPhysical, QRect* appliedPhysical, QRect* appliedDip)>
        inlineSelectionChangedPhysical;

    std::function<void(const SnapCoveEditorResult&)> onFinished;

    std::function<void()> suspendInteractiveOverlays;
    std::function<void()> resumeInteractiveOverlays;

    QStringList allowedTools;

    qint64 historyRecordId = 0;

    bool allowShotHistoryBrowse = true;
    int shotHistoryCount = 100;
    QKeySequence shotHistoryPrevKey = QKeySequence(QStringLiteral("["));
    QKeySequence shotHistoryNextKey = QKeySequence(QStringLiteral("]"));
    std::function<bool(qint64 targetRecordId)> shotHistorySwitchToOverlay;
};

inline void snapCoveApplyLiveSelection(SnapCoveEditorRequest& request,
                                       const SnapCoveOverlayResult& result,
                                       SnapCoveOverlayServiceInterface* overlay)
{
    if (!result.liveSelectionSupported)
    {
        return;
    }
    request.liveSelection = true;
    request.desktopImage = result.desktopImage;
    request.desktopGeometryPhysical = result.desktopGeometryPhysical;
    request.selectionPhysical = result.selectionPhysical;
    request.selectionBoundsDip = result.selectionBoundsDip;
    request.selectionBoundsPhysical = result.selectionBoundsPhysical;
    request.screens = result.screens;
    request.inlineSelectionChanged =
        [overlay](const QRect& desiredDip, QRect* appliedDip, QRect* appliedPhysical)
    {
        QString error;
        return overlay &&
               overlay->updateKeptSelectionDip(desiredDip, appliedDip, appliedPhysical, &error);
    };
    request.inlineSelectionChangedPhysical =
        [overlay](const QRect& desiredPhysical, QRect* appliedPhysical, QRect* appliedDip)
    {
        QString error;
        return overlay && overlay->updateKeptSelectionPhysical(desiredPhysical, appliedPhysical,
                                                               appliedDip, &error);
    };
}

class SnapCoveEditorServiceInterface : public SnapCoveService
{
  public:
    ~SnapCoveEditorServiceInterface() override = default;

    virtual bool openEditor(const SnapCoveEditorRequest& request, QString* error) = 0;

    virtual bool openEditorForFile(const QString& imagePath, QString* error) = 0;

    virtual int editorCount() const = 0;
    virtual void closeAll() = 0;
    virtual bool navigateShotHistory(int delta, QString* error = nullptr) = 0;
    virtual void closeForSource(const QString& sourceId)
    {
        (void)sourceId;
    }
};

}
