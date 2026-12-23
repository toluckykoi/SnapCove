// @Author      ：幸运锦鲤
// @Time        : 2026-11-12
// @version     : C++
// @Update time : 2026-12-23
// @Description : 标注类型序列化与辅助实现

#include <snapcove/SnapCoveAnnotationTypes.h>

#include <QJsonValue>

#include <algorithm>

namespace snapcove
{

namespace
{

QColor snapCoveColorFromJson(const QJsonObject& object, const QString& key, const QColor& fallback)
{
    const QJsonValue value = object.value(key);
    if (!value.isString())
    {
        return fallback;
    }
    const QColor color(value.toString());
    return color.isValid() ? color : fallback;
}

}

QJsonObject SnapCoveAnnotationStyle::toJson() const
{
    QJsonObject object;
    object.insert(QStringLiteral("strokeColor"), strokeColor.name(QColor::HexArgb));
    object.insert(QStringLiteral("fillColor"), fillColor.name(QColor::HexArgb));
    object.insert(QStringLiteral("fillEnabled"), fillEnabled);
    object.insert(QStringLiteral("strokeWidth"), strokeWidth);
    object.insert(QStringLiteral("opacity"), opacity);
    object.insert(QStringLiteral("strokeStyle"), strokeStyle);
    object.insert(QStringLiteral("cornerRadius"), cornerRadius);
    object.insert(QStringLiteral("fontFamily"), fontFamily);
    object.insert(QStringLiteral("fontSize"), fontSize);
    object.insert(QStringLiteral("bold"), bold);
    object.insert(QStringLiteral("italic"), italic);
    object.insert(QStringLiteral("textOutlineColor"), textOutlineColor.name(QColor::HexArgb));
    object.insert(QStringLiteral("textOutlineWidth"), textOutlineWidth);
    object.insert(QStringLiteral("mosaicBlockSize"), mosaicBlockSize);
    object.insert(QStringLiteral("blurRadius"), blurRadius);
    object.insert(QStringLiteral("magnifierScale"), magnifierScale);
    object.insert(QStringLiteral("arrowStart"), arrowStart);
    object.insert(QStringLiteral("arrowEnd"), arrowEnd);
    object.insert(QStringLiteral("arrowStartStyle"), arrowStartStyle);
    object.insert(QStringLiteral("arrowEndStyle"), arrowEndStyle);
    object.insert(QStringLiteral("numberSquare"), numberSquare);
    return object;
}

SnapCoveAnnotationStyle SnapCoveAnnotationStyle::fromJson(const QJsonObject& object)
{
    return fromJson(object, SnapCoveAnnotationStyle());
}

SnapCoveAnnotationStyle SnapCoveAnnotationStyle::fromJson(const QJsonObject& object,
                                                          const SnapCoveAnnotationStyle& base)
{
    SnapCoveAnnotationStyle style = base;
    style.strokeColor =
        snapCoveColorFromJson(object, QStringLiteral("strokeColor"), style.strokeColor);
    style.fillColor = snapCoveColorFromJson(object, QStringLiteral("fillColor"), style.fillColor);
    style.fillEnabled = object.value(QStringLiteral("fillEnabled")).toBool(style.fillEnabled);
    style.strokeWidth = object.value(QStringLiteral("strokeWidth")).toDouble(style.strokeWidth);
    style.opacity = object.value(QStringLiteral("opacity")).toDouble(style.opacity);
    style.strokeStyle = object.value(QStringLiteral("strokeStyle")).toInt(style.strokeStyle);
    style.cornerRadius = object.value(QStringLiteral("cornerRadius")).toDouble(style.cornerRadius);
    style.fontFamily = object.value(QStringLiteral("fontFamily")).toString(style.fontFamily);
    style.fontSize = object.value(QStringLiteral("fontSize")).toInt(style.fontSize);
    style.bold = object.value(QStringLiteral("bold")).toBool(style.bold);
    style.italic = object.value(QStringLiteral("italic")).toBool(style.italic);
    style.textOutlineColor =
        snapCoveColorFromJson(object, QStringLiteral("textOutlineColor"), style.textOutlineColor);
    style.textOutlineWidth =
        object.value(QStringLiteral("textOutlineWidth")).toDouble(style.textOutlineWidth);
    style.mosaicBlockSize =
        object.value(QStringLiteral("mosaicBlockSize")).toInt(style.mosaicBlockSize);
    style.blurRadius = object.value(QStringLiteral("blurRadius")).toInt(style.blurRadius);
    style.magnifierScale =
        object.value(QStringLiteral("magnifierScale")).toDouble(style.magnifierScale);
    style.arrowStart = object.value(QStringLiteral("arrowStart")).toBool(style.arrowStart);
    style.arrowEnd = object.value(QStringLiteral("arrowEnd")).toBool(style.arrowEnd);
    style.arrowStartStyle =
        object.value(QStringLiteral("arrowStartStyle")).toInt(style.arrowStartStyle);
    style.arrowEndStyle = object.value(QStringLiteral("arrowEndStyle")).toInt(style.arrowEndStyle);
    style.numberSquare = object.value(QStringLiteral("numberSquare")).toBool(style.numberSquare);

    style.strokeWidth = std::clamp<qreal>(style.strokeWidth, 0.1, 512.0);
    style.opacity = std::clamp<qreal>(style.opacity, 0.05, 1.0);
    style.cornerRadius = std::clamp<qreal>(style.cornerRadius, 0.0, 10000.0);
    style.fontSize = std::clamp(style.fontSize, 1, 2048);
    style.textOutlineWidth = std::clamp<qreal>(style.textOutlineWidth, 0.0, 256.0);
    style.mosaicBlockSize = std::clamp(style.mosaicBlockSize, 1, 1024);
    style.blurRadius = std::clamp(style.blurRadius, 0, 1024);
    style.magnifierScale = std::clamp<qreal>(style.magnifierScale, 1.0, 8.0);
    if (style.strokeStyle < SnapCoveAnnotationStrokeSolid ||
        style.strokeStyle > SnapCoveAnnotationStrokeWavy)
    {
        style.strokeStyle = base.strokeStyle;
    }
    const auto validArrowStyle = [](int value)
    {
        return (value >= SnapCoveAnnotationArrowTriangle &&
                value <= SnapCoveAnnotationArrowDimension) ||
               value == SnapCoveAnnotationArrowNone;
    };
    if (!validArrowStyle(style.arrowStartStyle))
    {
        style.arrowStartStyle = base.arrowStartStyle;
    }
    if (!validArrowStyle(style.arrowEndStyle))
    {
        style.arrowEndStyle = base.arrowEndStyle;
    }
    if (style.fontFamily.isEmpty())
    {
        style.fontFamily = base.fontFamily;
    }
    return style;
}

}
