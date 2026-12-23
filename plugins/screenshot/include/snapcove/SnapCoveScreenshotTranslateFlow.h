// @Author      ：幸运锦鲤
// @Time        : 2026-12-20
// @version     : C++
// @Update time : 2026-12-23
// @Description : 截图翻译流程与选区状态

#pragma once

#include <snapcove/SnapCoveOverlayServiceInterface.h>

#include <QImage>
#include <QString>
#include <QVariantMap>
#include <QtGlobal>

namespace snapcove
{

inline QString snapCoveTranslateImageRequestTopic()
{
    return QStringLiteral("snapcove.translate.image.requested");
}

inline SnapCoveOverlayOptions
snapCoveScreenshotTranslateOverlayOptions(SnapCoveOverlayOptions options)
{
    options.includeCursor = false;
    options.saveOnConfirm = false;
    options.editOnConfirm = false;
    options.confirmOnSelectionRelease = true;
    options.keepSelectionVisible = false;
    options.hasInitialSelection = false;
    options.initialSelectionPhysical = QRect();
    options.initialShotHistoryRecordId = 0;
    options.captureHistorySnapshot = false;
    options.autoConfirmCopyAfterMs = 0;
    return options;
}

inline QVariantMap snapCoveScreenshotTranslateImagePayload(const QImage& image)
{
    if (image.isNull())
    {
        return {};
    }
    QVariantMap payload;
    payload.insert(QStringLiteral("image"), image);
    payload.insert(QStringLiteral("source"), QStringLiteral("capture"));
    return payload;
}

class SnapCoveTranslateSelectionState final
{
  public:
    bool active() const noexcept
    {
        return snapCoveActive_;
    }

    quint64 begin() noexcept
    {
        if (snapCoveActive_)
        {
            return 0;
        }
        snapCoveActive_ = true;
        ++snapCoveGeneration_;
        return snapCoveGeneration_;
    }

    bool matches(quint64 generation) const noexcept
    {
        return snapCoveActive_ && snapCoveGeneration_ == generation;
    }

    bool finish(quint64 generation) noexcept
    {
        if (!matches(generation))
        {
            return false;
        }
        snapCoveActive_ = false;
        return true;
    }

    void cancel() noexcept
    {
        snapCoveActive_ = false;
        ++snapCoveGeneration_;
    }

  private:
    bool snapCoveActive_ = false;
    quint64 snapCoveGeneration_ = 0;
};

} // namespace snapcove
