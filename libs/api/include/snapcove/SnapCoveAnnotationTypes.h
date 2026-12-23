// @Author      ：幸运锦鲤
// @Time        : 2026-11-12
// @version     : C++
// @Update time : 2026-12-23
// @Description : 标注工具交互方式、样式与描述符等类型

#pragma once

#include <QColor>
#include <QJsonObject>
#include <QString>
#include <QtGlobal>

namespace snapcove
{

enum class SnapCoveAnnotationToolInteraction
{
    Drag,
    Click,
    Freehand,
    Erase,
    MultiPoint
};

enum SnapCoveAnnotationStyleCapability : quint32
{
    SnapCoveAnnotationStyleStrokeColor = 1u << 0,
    SnapCoveAnnotationStyleFillColor = 1u << 1,
    SnapCoveAnnotationStyleStrokeWidth = 1u << 2,
    SnapCoveAnnotationStyleOpacity = 1u << 3,
    SnapCoveAnnotationStyleFont = 1u << 4,
    SnapCoveAnnotationStyleTextOutline = 1u << 5,
    SnapCoveAnnotationStylePixelate = 1u << 6,
    SnapCoveAnnotationStyleArrowHeads = 1u << 7,
    SnapCoveAnnotationStyleNumberShape = 1u << 8,
    SnapCoveAnnotationStyleStrokeStyle = 1u << 9,
    SnapCoveAnnotationStyleCornerRadius = 1u << 10,
    SnapCoveAnnotationStyleMagnifier = 1u << 11,
    SnapCoveAnnotationStyleMosaicBlock = 1u << 12,
    SnapCoveAnnotationStyleBlurRadius = 1u << 13
};

enum SnapCoveAnnotationStrokeStyle : int
{
    SnapCoveAnnotationStrokeSolid = 0,
    SnapCoveAnnotationStrokeDashed = 1,
    SnapCoveAnnotationStrokeDotted = 2,
    SnapCoveAnnotationStrokeDashDot = 3,
    SnapCoveAnnotationStrokeWavy = 4
};

enum SnapCoveAnnotationArrowHeadStyle : int
{
    SnapCoveAnnotationArrowTriangle = 0,
    SnapCoveAnnotationArrowOpen = 1,
    SnapCoveAnnotationArrowCircle = 2,
    SnapCoveAnnotationArrowDiamond = 3,
    SnapCoveAnnotationArrowBar = 4,
    SnapCoveAnnotationArrowStealth = 5,
    SnapCoveAnnotationArrowHollow = 6,
    SnapCoveAnnotationArrowTapered = 7,
    SnapCoveAnnotationArrowRounded = 8,
    SnapCoveAnnotationArrowBarTriangle = 9,
    SnapCoveAnnotationArrowDimension = 10,
    SnapCoveAnnotationArrowNone = 255
};

struct SnapCoveAnnotationStyle
{
    QColor strokeColor = QColor(255, 59, 48);
    QColor fillColor = QColor(255, 59, 48, 48);
    bool fillEnabled = false;
    qreal strokeWidth = 3.0;
    qreal opacity = 1.0;
    int strokeStyle = SnapCoveAnnotationStrokeSolid;
    qreal cornerRadius = 0.0;

#if defined(Q_OS_WIN)
    QString fontFamily = QStringLiteral("Microsoft YaHei UI");
#elif defined(Q_OS_MACOS)
    QString fontFamily = QStringLiteral("PingFang SC");
#else
    QString fontFamily = QStringLiteral("Noto Sans CJK SC");
#endif
    int fontSize = 24;
    bool bold = false;
    bool italic = false;
    QColor textOutlineColor = QColor(0, 0, 0, 220);
    qreal textOutlineWidth = 0.0;

    int mosaicBlockSize = 14;
    int blurRadius = 10;
    qreal magnifierScale = 2.0;

    bool arrowStart = false;
    bool arrowEnd = true;
    int arrowStartStyle = SnapCoveAnnotationArrowTriangle;
    int arrowEndStyle = SnapCoveAnnotationArrowTriangle;
    bool numberSquare = false;

    QJsonObject toJson() const;

    static SnapCoveAnnotationStyle fromJson(const QJsonObject& object);
    static SnapCoveAnnotationStyle fromJson(const QJsonObject& object,
                                            const SnapCoveAnnotationStyle& base);
};

struct SnapCoveAnnotationToolDescriptor
{
    QString id;
    QString displayNameKey;
    QString iconName;
    QString shortcut;
    QString styleConfigKey;
    int order = 100;
    bool hidden = false;
    SnapCoveAnnotationToolInteraction interaction = SnapCoveAnnotationToolInteraction::Drag;
    quint32 capabilities = SnapCoveAnnotationStyleStrokeColor | SnapCoveAnnotationStyleStrokeWidth |
                           SnapCoveAnnotationStyleOpacity;
};

}
