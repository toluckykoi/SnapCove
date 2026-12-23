// @Author      ：幸运锦鲤
// @Time        : 2026-11-19
// @version     : C++
// @Update time : 2026-12-23
// @Description : UI 自动化元素检测

#pragma once

#include <QPoint>
#include <QRect>
#include <QString>

namespace snapcove
{

struct SnapCoveUiAutomationElement
{
    QRect framePhysical;
    quintptr nativeHandle = 0;
    quintptr rootHandle = 0;
    QString name;
    quint32 processId = 0;
    int controlType = 0;
    bool valid = false;
};

class SnapCoveUiAutomationDetector final
{
  public:
    static bool initialize();

    static void setEnabled(bool enabled);
    static bool enabled();

    static bool isSupported();

    static bool elementAtPhysical(const QPoint& point, SnapCoveUiAutomationElement* element,
                                  int connectionTimeoutMs = 200);

    static bool elementInWindowAtPhysical(quintptr windowHandle, const QPoint& point,
                                          SnapCoveUiAutomationElement* element,
                                          int connectionTimeoutMs = 200);

    static void requestAsync(const QPoint& point);
    static void requestAsync(const QPoint& point, quintptr windowHandle);

    static bool takeAsyncResult(const QPoint& point, int maxDistancePhysical, qint64 maxAgeMs,
                                SnapCoveUiAutomationElement* element);

    static bool takeAsyncResult(const QPoint& point, quintptr windowHandle, int maxDistancePhysical,
                                qint64 maxAgeMs, SnapCoveUiAutomationElement* element);

    static bool asyncPending();

    static void requestFocusedTextInputProbe();
    static bool focusedTextInputProbePending();
    static bool takeFocusedTextInputRect(QRect* rectPhysical, qint64 maxAgeMs = 2000);

    static QString controlTypeName(int controlType);
};

}
