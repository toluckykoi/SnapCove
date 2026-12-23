// @Author      ：幸运锦鲤
// @Time        : 2026-11-12
// @version     : C++
// @Update time : 2026-12-23
// @Description : 覆盖层服务接口、选项与颜色格式工具

#pragma once

#include <snapcove/SnapCoveCaptureTypes.h>
#include <snapcove/SnapCoveService.h>

#include <QColor>
#include <QImage>
#include <QKeySequence>
#include <QRect>
#include <QString>
#include <QStringList>
#include <QVector>

#include <functional>

namespace snapcove
{

class SnapCoveHistoryServiceInterface;

enum class SnapCoveColorFormat
{
    Hex,
    Rgb
};

inline QString snapCoveColorFormatKey(SnapCoveColorFormat format)
{
    return format == SnapCoveColorFormat::Rgb ? QStringLiteral("rgb") : QStringLiteral("hex");
}

inline SnapCoveColorFormat snapCoveColorFormatFromKey(const QString& key)
{
    return key.trimmed().compare(QStringLiteral("rgb"), Qt::CaseInsensitive) == 0
               ? SnapCoveColorFormat::Rgb
               : SnapCoveColorFormat::Hex;
}

inline QString snapCoveColorValue(const QColor& color, SnapCoveColorFormat format)
{
    if (format == SnapCoveColorFormat::Rgb)
    {
        return QStringLiteral("%1, %2, %3").arg(color.red()).arg(color.green()).arg(color.blue());
    }
    return QStringLiteral("#%1").arg(color.name(QColor::HexRgb).mid(1).toUpper());
}

inline QString snapCoveColorLabel(const QColor& color, SnapCoveColorFormat format)
{
    return (format == SnapCoveColorFormat::Rgb ? QStringLiteral("RGB: %1")
                                               : QStringLiteral("HEX: %1"))
        .arg(snapCoveColorValue(color, format));
}

struct SnapCoveOverlayOptions
{
    bool showMagnifier = true;
    bool showCrosshair = true;
    bool showSizeInfo = true;
    int magnifierZoom = 10;
    bool showMagnifierGrid = true;
    SnapCoveColorFormat colorFormat = SnapCoveColorFormat::Rgb;

    SnapCoveUiDetectMode uiDetectMode = SnapCoveUiDetectMode::Element;
    bool uiAutomationEnabled = true;
    int elementDetectionPadding = 0;

    bool smartWindowSelection() const
    {
        return snapCoveUiDetectEnabled(uiDetectMode);
    }
    bool uiElementDetection() const
    {
        return uiDetectMode == SnapCoveUiDetectMode::Element;
    }

    bool includeCursor = false;

    bool saveOnConfirm = false;
    bool editOnConfirm = false;

    bool confirmOnSelectionRelease = false;

    bool keepSelectionVisible = false;

    bool hasInitialSelection = false;
    QRect initialSelectionPhysical;

    bool allowSelectionHistoryBrowse = true;
    int historyAreasCount = 100;
    QKeySequence historyPrevKey = QKeySequence(QStringLiteral(","));
    QKeySequence historyNextKey = QKeySequence(QStringLiteral("."));
    QString historyStorePath;

    bool allowShotHistoryBrowse = false;
    SnapCoveHistoryServiceInterface* historyService = nullptr;
    int shotHistoryCount = 100;
    QKeySequence shotHistoryPrevKey = QKeySequence(QStringLiteral("["));
    QKeySequence shotHistoryNextKey = QKeySequence(QStringLiteral("]"));
    qint64 initialShotHistoryRecordId = 0;
    bool editOnInitialShotHistory = false;
    bool captureHistorySnapshot = false;

    int autoConfirmCopyAfterMs = 0;
};

enum class SnapCoveOverlayOutcome
{
    Cancelled,
    CopyRequested,
    SaveRequested
};

struct SnapCoveOverlayResult
{
    SnapCoveOverlayOutcome outcome = SnapCoveOverlayOutcome::Cancelled;
    QImage image;
    QRect selectionPhysical;
    QRect selectionDip;
    qreal screenDpr = 1.0;
    QStringList backends;
    QString error;
    qint64 elapsedMs = 0;

    QImage desktopImage;
    QRect desktopGeometryPhysical;
    QRect selectionBoundsDip;
    QRect selectionBoundsPhysical;
    QVector<SnapCoveScreenInfo> screens;
    bool liveSelectionSupported = false;

    qint64 historyRecordId = 0;
    QString historyAnnotationJson;
};

using SnapCoveOverlayCallback = std::function<void(const SnapCoveOverlayResult&)>;

class SnapCoveOverlayServiceInterface : public SnapCoveService
{
  public:
    ~SnapCoveOverlayServiceInterface() override = default;

    virtual bool isActive() const = 0;

    virtual bool beginSelection(const QVector<SnapCoveCaptureFrame>& frames,
                                const SnapCoveOverlayOptions& options,
                                SnapCoveOverlayCallback onFinished, QString* error) = 0;

    virtual void cancelActive() = 0;

    virtual void dismissKeptOverlay() = 0;

    virtual bool showShotHistoryFromKept(qint64 recordId, QString* error) = 0;

    virtual bool updateKeptSelectionDip(const QRect& selectionDip, QRect* appliedDip,
                                        QRect* appliedPhysical, QString* error) = 0;

    virtual bool updateKeptSelectionPhysical(const QRect& selectionPhysical, QRect* appliedPhysical,
                                             QRect* appliedDip, QString* error) = 0;

    virtual void setReselectionCallback(std::function<void()> callback) = 0;

    virtual void setOverlaysSuspended(bool suspended) = 0;

    virtual bool navigateSelectionHistory(int delta, bool* applied = nullptr) = 0;
};

}
