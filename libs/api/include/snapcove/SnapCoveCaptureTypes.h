// @Author      ：幸运锦鲤
// @Time        : 2026-11-12
// @version     : C++
// @Update time : 2026-12-23
// @Description : 屏幕信息、捕获选项与捕获帧等公共类型

#pragma once

#include <QColorSpace>
#include <QImage>
#include <QRect>
#include <QString>
#include <QVector>

namespace snapcove
{

struct SnapCoveScreenInfo
{
    QString id;
    QString name;
    QRect geometryDip;
    QRect geometryPx;
    qreal dpr = 1.0;
    int rotation = 0;
    bool isPrimary = false;
    int winDpi = 96;

    quintptr nativeHandle = 0;
};

inline qreal snapCoveSafeDpr(qreal dpr)
{
    return dpr > 0.0 ? dpr : 1.0;
}

struct SnapCoveCaptureOptions
{
    bool includeCursor = false;
    bool hdrToSdr = true;
    int timeoutMs = 1500;
    bool requireFreshFrame = false;
    bool keepLatest = false;
};

struct SnapCoveCaptureFrame
{
    QImage image;
    SnapCoveScreenInfo screen;
    QColorSpace colorSpace;
    qint64 timestampMs = 0;
    QString backendId;
};

enum class SnapCoveUiDetectMode
{
    None,
    Window,
    Element
};

inline QString snapCoveUiDetectModeKey(SnapCoveUiDetectMode mode)
{
    switch (mode)
    {
    case SnapCoveUiDetectMode::None:
        return QStringLiteral("none");
    case SnapCoveUiDetectMode::Window:
        return QStringLiteral("window");
    case SnapCoveUiDetectMode::Element:
        break;
    }
    return QStringLiteral("element");
}

inline SnapCoveUiDetectMode snapCoveUiDetectModeFromKey(const QString& key)
{
    const QString normalized = key.trimmed();
    if (normalized.compare(QStringLiteral("none"), Qt::CaseInsensitive) == 0)
    {
        return SnapCoveUiDetectMode::None;
    }
    if (normalized.compare(QStringLiteral("window"), Qt::CaseInsensitive) == 0)
    {
        return SnapCoveUiDetectMode::Window;
    }
    return SnapCoveUiDetectMode::Element;
}

inline bool snapCoveUiDetectEnabled(SnapCoveUiDetectMode mode)
{
    return mode != SnapCoveUiDetectMode::None;
}

struct SnapCoveWindowInfo
{
    quintptr nativeHandle = 0;
    quintptr topLevelHandle = 0;
    QRect framePhysical;
    QRect topLevelFramePhysical;
    QString title;
    QString topLevelTitle;
    QString className;
    QString topLevelClassName;
    QString processName;
    quint32 processId = 0;
    QString uiElementName;
    int uiControlType = 0;
    bool uiAutomationHit = false;
    bool shellHost = false;
    bool valid = false;
};

struct SnapCoveWindowCaptureResult
{
    QImage image;
    QRect framePhysical;
    QString backendId;
    QString error;
    qint64 elapsedMs = 0;

    bool isOk() const
    {
        return !image.isNull() && error.isEmpty();
    }
};

}
