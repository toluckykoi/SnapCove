// @Author      ：幸运锦鲤
// @Time        : 2026-11-12
// @version     : C++
// @Update time : 2026-12-23
// @Description : 形状、箭头、折线、画笔、文字、马赛克等标注工具实现

#include <snapcove/SnapCoveAnnotationTools.h>

#include <utility>

namespace snapcove
{

namespace
{

SnapCoveAnnotationStyle snapCoveBaseStyle()
{
    SnapCoveAnnotationStyle style;
    style.strokeColor = QColor(255, 59, 48);
    style.strokeWidth = 3.0;
    style.opacity = 1.0;
    return style;
}

SnapCoveAnnotationStyle snapCoveHighlightStyle()
{
    SnapCoveAnnotationStyle style = snapCoveBaseStyle();
    style.strokeColor = QColor(255, 235, 59, 110);
    style.strokeWidth = 18.0;
    return style;
}

SnapCoveAnnotationStyle snapCoveLineStyle()
{
    SnapCoveAnnotationStyle style = snapCoveBaseStyle();
    style.arrowEnd = false;
    style.arrowStart = false;
    return style;
}

SnapCoveAnnotationStyle snapCoveMarkerStyle()
{
    SnapCoveAnnotationStyle style = snapCoveBaseStyle();
    style.strokeWidth = 10.0;
    return style;
}

SnapCoveAnnotationStyle snapCoveArrowStyle()
{
    SnapCoveAnnotationStyle style = snapCoveBaseStyle();
    style.strokeWidth = 10.0;
    return style;
}

SnapCoveAnnotationStyle snapCoveTextStyle()
{
    SnapCoveAnnotationStyle style = snapCoveBaseStyle();
    style.fillColor = QColor(0, 0, 0, 150);
    return style;
}

SnapCoveAnnotationStyle snapCoveMagnifierStyle()
{
    SnapCoveAnnotationStyle style = snapCoveBaseStyle();
    style.strokeWidth = 3.0;
    style.magnifierScale = 2.0;
    return style;
}

SnapCoveAnnotationStyle snapCovePathMosaicStyle()
{
    SnapCoveAnnotationStyle style = snapCoveBaseStyle();
    style.strokeWidth = 26.0;
    style.mosaicBlockSize = 14;
    return style;
}

SnapCoveAnnotationStyle snapCovePixelEraserStyle()
{
    SnapCoveAnnotationStyle style = snapCoveBaseStyle();
    style.strokeWidth = 26.0;
    style.strokeColor = QColor(255, 255, 255);
    return style;
}

SnapCoveAnnotationStyle snapCovePathBlurStyle()
{
    SnapCoveAnnotationStyle style = snapCoveBaseStyle();
    style.strokeWidth = 26.0;
    style.blurRadius = 12;
    return style;
}

SnapCoveAnnotationStyle snapCoveNumberStyle()
{
    SnapCoveAnnotationStyle style = snapCoveBaseStyle();
    style.fillEnabled = true;
    style.fillColor = QColor(255, 59, 48);
    style.strokeWidth = 29.0;
    style.fontSize = 30;
    style.bold = true;
    return style;
}

SnapCoveAnnotationStyle snapCoveWatermarkStyle()
{
    SnapCoveAnnotationStyle style = snapCoveBaseStyle();
    style.strokeColor = QColor(120, 120, 128);
    style.fontSize = 28.0;
    style.bold = true;
    style.opacity = 0.45;
    return style;
}

struct SnapCoveBuiltinDefinition
{
    const char* suffix;
    const char* shortcut;
    int order;
    SnapCoveAnnotationToolInteraction interaction;
    quint32 capabilities;
    SnapCoveAnnotationStyle style;
};

QVector<SnapCoveBuiltinDefinition> snapCoveDefinitions()
{
    const SnapCoveAnnotationStyle base = snapCoveBaseStyle();
    return {
        {"rect", "R", 10, SnapCoveAnnotationToolInteraction::Drag,
         SnapCoveAnnotationStyleStrokeColor | SnapCoveAnnotationStyleFillColor |
             SnapCoveAnnotationStyleStrokeWidth | SnapCoveAnnotationStyleOpacity |
             SnapCoveAnnotationStyleStrokeStyle | SnapCoveAnnotationStyleCornerRadius,
         base},
        {"ellipse", "E", 20, SnapCoveAnnotationToolInteraction::Drag,
         SnapCoveAnnotationStyleStrokeColor | SnapCoveAnnotationStyleFillColor |
             SnapCoveAnnotationStyleStrokeWidth | SnapCoveAnnotationStyleOpacity |
             SnapCoveAnnotationStyleStrokeStyle,
         base},
        {"line", "L", 25, SnapCoveAnnotationToolInteraction::Drag,
         SnapCoveAnnotationStyleStrokeColor | SnapCoveAnnotationStyleStrokeWidth |
             SnapCoveAnnotationStyleOpacity | SnapCoveAnnotationStyleArrowHeads |
             SnapCoveAnnotationStyleStrokeStyle,
         snapCoveLineStyle()},
        {"arrow", "A", 30, SnapCoveAnnotationToolInteraction::Drag,
         SnapCoveAnnotationStyleStrokeColor | SnapCoveAnnotationStyleStrokeWidth |
             SnapCoveAnnotationStyleOpacity | SnapCoveAnnotationStyleArrowHeads,
         snapCoveArrowStyle()},
        {"polyline", "G", 35, SnapCoveAnnotationToolInteraction::MultiPoint,
         SnapCoveAnnotationStyleStrokeColor | SnapCoveAnnotationStyleStrokeWidth |
             SnapCoveAnnotationStyleOpacity | SnapCoveAnnotationStyleArrowHeads |
             SnapCoveAnnotationStyleStrokeStyle,
         snapCoveLineStyle()},
        {"pen", "P", 40, SnapCoveAnnotationToolInteraction::Freehand,
         SnapCoveAnnotationStyleStrokeColor | SnapCoveAnnotationStyleStrokeWidth |
             SnapCoveAnnotationStyleOpacity,
         base},
        {"marker", "K", 45, SnapCoveAnnotationToolInteraction::Freehand,
         SnapCoveAnnotationStyleStrokeColor | SnapCoveAnnotationStyleStrokeWidth |
             SnapCoveAnnotationStyleOpacity,
         snapCoveMarkerStyle()},
        {"highlight", "H", 50, SnapCoveAnnotationToolInteraction::Freehand,
         SnapCoveAnnotationStyleStrokeColor | SnapCoveAnnotationStyleStrokeWidth |
             SnapCoveAnnotationStyleOpacity,
         snapCoveHighlightStyle()},
        {"text", "T", 60, SnapCoveAnnotationToolInteraction::Click,
         SnapCoveAnnotationStyleStrokeColor | SnapCoveAnnotationStyleFillColor |
             SnapCoveAnnotationStyleOpacity | SnapCoveAnnotationStyleFont |
             SnapCoveAnnotationStyleTextOutline,
         snapCoveTextStyle()},
        {"watermark", "W", 65, SnapCoveAnnotationToolInteraction::Drag,
         SnapCoveAnnotationStyleStrokeColor | SnapCoveAnnotationStyleOpacity |
             SnapCoveAnnotationStyleFont,
         snapCoveWatermarkStyle()},
        {"number", "N", 70, SnapCoveAnnotationToolInteraction::Click,
         SnapCoveAnnotationStyleStrokeColor | SnapCoveAnnotationStyleFillColor |
             SnapCoveAnnotationStyleStrokeWidth | SnapCoveAnnotationStyleOpacity |
             SnapCoveAnnotationStyleFont | SnapCoveAnnotationStyleNumberShape,
         snapCoveNumberStyle()},
        {"magnifier", "Z", 75, SnapCoveAnnotationToolInteraction::Drag,
         SnapCoveAnnotationStyleStrokeColor | SnapCoveAnnotationStyleStrokeWidth |
             SnapCoveAnnotationStyleOpacity | SnapCoveAnnotationStyleMagnifier,
         snapCoveMagnifierStyle()},
        {"mosaic", "", 80, SnapCoveAnnotationToolInteraction::Drag,
         SnapCoveAnnotationStylePixelate | SnapCoveAnnotationStyleMosaicBlock |
             SnapCoveAnnotationStyleOpacity,
         base},
        {"autoMosaic", "U", 85, SnapCoveAnnotationToolInteraction::Drag,
         SnapCoveAnnotationStylePixelate | SnapCoveAnnotationStyleMosaicBlock |
             SnapCoveAnnotationStyleOpacity,
         base},
        {"pathMosaic", "M", 80, SnapCoveAnnotationToolInteraction::Freehand,
         SnapCoveAnnotationStyleStrokeWidth | SnapCoveAnnotationStylePixelate |
             SnapCoveAnnotationStyleMosaicBlock | SnapCoveAnnotationStyleOpacity,
         snapCovePathMosaicStyle()},
        {"blur", "", 90, SnapCoveAnnotationToolInteraction::Drag,
         SnapCoveAnnotationStylePixelate | SnapCoveAnnotationStyleBlurRadius |
             SnapCoveAnnotationStyleOpacity,
         base},
        {"brushBlur", "B", 90, SnapCoveAnnotationToolInteraction::Freehand,
         SnapCoveAnnotationStyleStrokeWidth | SnapCoveAnnotationStylePixelate |
             SnapCoveAnnotationStyleBlurRadius | SnapCoveAnnotationStyleOpacity,
         snapCovePathBlurStyle()},
        {"eraser", "X", 100, SnapCoveAnnotationToolInteraction::Erase, 0u, base},
        {"pixelEraser", "J", 105, SnapCoveAnnotationToolInteraction::Freehand,
         SnapCoveAnnotationStyleStrokeWidth | SnapCoveAnnotationStyleOpacity,
         snapCovePixelEraserStyle()},
        {"rectEraser", "Q", 107, SnapCoveAnnotationToolInteraction::Drag,
         SnapCoveAnnotationStyleOpacity, base},
    };
}

QString snapCoveToolId(const QString& suffix)
{
    return QStringLiteral("snapcove.annotation.").append(suffix);
}

}

QVector<SnapCoveAnnotationToolDescriptor>
snapCoveBuiltinAnnotationDescriptors(const QString& styleKeyPrefix)
{
    QVector<SnapCoveAnnotationToolDescriptor> descriptors;
    const auto definitions = snapCoveDefinitions();
    descriptors.reserve(definitions.size());
    for (const SnapCoveBuiltinDefinition& definition : definitions)
    {
        const QString suffix = QString::fromLatin1(definition.suffix);
        SnapCoveAnnotationToolDescriptor descriptor;
        descriptor.id = snapCoveToolId(suffix);
        descriptor.displayNameKey = QStringLiteral("annotation.tool.").append(suffix);
        descriptor.iconName = suffix;
        descriptor.shortcut = QString::fromLatin1(definition.shortcut);
        descriptor.styleConfigKey =
            definition.interaction == SnapCoveAnnotationToolInteraction::Erase
                ? QString()
                : styleKeyPrefix + QStringLiteral("style.") + suffix;
        if (suffix == QStringLiteral("pathMosaic"))
        {
            descriptor.displayNameKey = QStringLiteral("annotation.tool.mosaic");
            descriptor.iconName = QStringLiteral("mosaic");
        }
        else if (suffix == QStringLiteral("brushBlur"))
        {
            descriptor.displayNameKey = QStringLiteral("annotation.tool.blur");
            descriptor.iconName = QStringLiteral("blur");
        }
        else if (suffix == QStringLiteral("mosaic") || suffix == QStringLiteral("blur"))
        {
            descriptor.hidden = true;
        }
        descriptor.order = definition.order;
        descriptor.interaction = definition.interaction;
        descriptor.capabilities = definition.capabilities;
        descriptors.append(descriptor);
    }
    return descriptors;
}

bool snapCoveRegisterBuiltinAnnotationTools(SnapCoveAnnotationRegistryInterface* registry,
                                            const QString& styleKeyPrefix, QString* error)
{
    if (!registry)
    {
        if (error)
        {
            *error = QStringLiteral("标注注册表不可用");
        }
        return false;
    }

    const auto definitions = snapCoveDefinitions();
    const auto descriptors = snapCoveBuiltinAnnotationDescriptors(styleKeyPrefix);
    for (int index = 0; index < descriptors.size(); ++index)
    {
        const SnapCoveAnnotationToolDescriptor descriptor = descriptors.at(index);
        const SnapCoveAnnotationStyle defaultStyle = definitions.at(index).style;
        const QString suffix = QString::fromLatin1(definitions.at(index).suffix);

        SnapCoveAnnotationToolFactory factory;
        if (suffix == QStringLiteral("rect") || suffix == QStringLiteral("ellipse"))
        {
            const auto shape = suffix == QStringLiteral("ellipse")
                                   ? SnapCoveShapeAnnotationItem::Shape::Ellipse
                                   : SnapCoveShapeAnnotationItem::Shape::Rectangle;
            factory = [descriptor, shape, defaultStyle]
            { return std::make_unique<SnapCoveShapeTool>(descriptor, shape, defaultStyle); };
        }
        else if (suffix == QStringLiteral("arrow") || suffix == QStringLiteral("line"))
        {
            factory = [descriptor, defaultStyle]
            {
                return std::make_unique<SnapCoveArrowTool>(descriptor, descriptor.id, defaultStyle);
            };
        }
        else if (suffix == QStringLiteral("polyline"))
        {
            factory = [descriptor, defaultStyle]
            { return std::make_unique<SnapCovePolylineTool>(descriptor, defaultStyle); };
        }
        else if (suffix == QStringLiteral("pen") || suffix == QStringLiteral("marker") ||
                 suffix == QStringLiteral("highlight"))
        {
            const auto mode = suffix == QStringLiteral("highlight")
                                  ? SnapCoveStrokeAnnotationItem::Mode::Highlight
                                  : (suffix == QStringLiteral("marker")
                                         ? SnapCoveStrokeAnnotationItem::Mode::Marker
                                         : SnapCoveStrokeAnnotationItem::Mode::Pen);
            factory = [descriptor, mode, defaultStyle]
            { return std::make_unique<SnapCoveStrokeTool>(descriptor, mode, defaultStyle); };
        }
        else if (suffix == QStringLiteral("text"))
        {
            factory = [descriptor, defaultStyle]
            { return std::make_unique<SnapCoveTextTool>(descriptor, defaultStyle); };
        }
        else if (suffix == QStringLiteral("watermark"))
        {
            factory = [descriptor, defaultStyle]
            { return std::make_unique<SnapCoveWatermarkTool>(descriptor, defaultStyle); };
        }
        else if (suffix == QStringLiteral("number"))
        {
            factory = [descriptor, defaultStyle]
            { return std::make_unique<SnapCoveNumberTool>(descriptor, defaultStyle); };
        }
        else if (suffix == QStringLiteral("magnifier"))
        {
            factory = [descriptor, defaultStyle]
            { return std::make_unique<SnapCoveMagnifierTool>(descriptor, defaultStyle); };
        }
        else if (suffix == QStringLiteral("mosaic") || suffix == QStringLiteral("autoMosaic") ||
                 suffix == QStringLiteral("blur") || suffix == QStringLiteral("rectEraser"))
        {
            SnapCovePixelateAnnotationItem::Mode mode =
                SnapCovePixelateAnnotationItem::Mode::Mosaic;
            if (suffix == QStringLiteral("blur"))
            {
                mode = SnapCovePixelateAnnotationItem::Mode::Blur;
            }
            else if (suffix == QStringLiteral("autoMosaic"))
            {
                mode = SnapCovePixelateAnnotationItem::Mode::AutoMosaic;
            }
            else if (suffix == QStringLiteral("rectEraser"))
            {
                mode = SnapCovePixelateAnnotationItem::Mode::Erase;
            }
            factory = [descriptor, mode, defaultStyle]
            { return std::make_unique<SnapCovePixelateTool>(descriptor, mode, defaultStyle); };
        }
        else if (suffix == QStringLiteral("pathMosaic") ||
                 suffix == QStringLiteral("pixelEraser") || suffix == QStringLiteral("brushBlur"))
        {
            const auto mode = suffix == QStringLiteral("pixelEraser")
                                  ? SnapCovePathPixelateAnnotationItem::Mode::PixelEraser
                                  : (suffix == QStringLiteral("brushBlur")
                                         ? SnapCovePathPixelateAnnotationItem::Mode::BlurPath
                                         : SnapCovePathPixelateAnnotationItem::Mode::MosaicPath);
            factory = [descriptor, mode, defaultStyle]
            { return std::make_unique<SnapCovePathPixelateTool>(descriptor, mode, defaultStyle); };
        }
        else if (suffix == QStringLiteral("eraser"))
        {
            factory = [descriptor] { return std::make_unique<SnapCoveEraserTool>(descriptor); };
        }

        if (!factory)
        {
            if (error)
            {
                *error = QStringLiteral("未实现的内置标注工具: %1").arg(suffix);
            }
            return false;
        }
        if (!registry->registerTool(descriptor, std::move(factory), error))
        {
            return false;
        }
    }
    return true;
}

SnapCoveShapeTool::SnapCoveShapeTool(SnapCoveAnnotationToolDescriptor descriptor,
                                     SnapCoveShapeAnnotationItem::Shape shape,
                                     SnapCoveAnnotationStyle defaultStyle)
    : snapCoveDescriptor_(std::move(descriptor)), snapCoveShape_(shape),
      snapCoveDefaultStyle_(std::move(defaultStyle))
{
}

SnapCoveAnnotationToolDescriptor SnapCoveShapeTool::descriptor() const
{
    return snapCoveDescriptor_;
}

SnapCoveAnnotationStyle SnapCoveShapeTool::defaultStyle() const
{
    return snapCoveDefaultStyle_;
}

std::unique_ptr<SnapCoveAnnotationItem>
SnapCoveShapeTool::createItem(const SnapCoveAnnotationStyle& style)
{
    auto item = std::make_unique<SnapCoveShapeAnnotationItem>(snapCoveShape_);
    item->setStyle(style);
    return item;
}

std::unique_ptr<SnapCoveAnnotationItem>
SnapCoveShapeTool::createItemFromJson(const QJsonObject& object)
{
    auto item = createItem(snapCoveDefaultStyle_);
    item->fromJson(object);
    return item;
}

void SnapCoveShapeTool::updateItemGeometry(SnapCoveAnnotationItem& item, const QPointF& start,
                                           const QPointF& current)
{
    item.setGeometryRect(QRectF(start, current).normalized());
}

SnapCoveArrowTool::SnapCoveArrowTool(SnapCoveAnnotationToolDescriptor descriptor, QString typeId,
                                     SnapCoveAnnotationStyle defaultStyle)
    : snapCoveDescriptor_(std::move(descriptor)), snapCoveTypeId_(std::move(typeId)),
      snapCoveDefaultStyle_(std::move(defaultStyle))
{
    if (snapCoveTypeId_.isEmpty())
    {
        snapCoveTypeId_ = snapCoveDescriptor_.id;
    }
}

SnapCoveAnnotationToolDescriptor SnapCoveArrowTool::descriptor() const
{
    return snapCoveDescriptor_;
}

SnapCoveAnnotationStyle SnapCoveArrowTool::defaultStyle() const
{
    return snapCoveDefaultStyle_;
}

std::unique_ptr<SnapCoveAnnotationItem>
SnapCoveArrowTool::createItem(const SnapCoveAnnotationStyle& style)
{
    auto item = std::make_unique<SnapCoveArrowAnnotationItem>(snapCoveTypeId_);
    item->setStyle(style);
    return item;
}

std::unique_ptr<SnapCoveAnnotationItem>
SnapCoveArrowTool::createItemFromJson(const QJsonObject& object)
{
    auto item = createItem(snapCoveDefaultStyle_);
    item->fromJson(object);
    return item;
}

void SnapCoveArrowTool::updateItemGeometry(SnapCoveAnnotationItem& item, const QPointF& start,
                                           const QPointF& current)
{
    static_cast<SnapCoveArrowAnnotationItem&>(item).setPoints(start, current);
}

SnapCovePolylineTool::SnapCovePolylineTool(SnapCoveAnnotationToolDescriptor descriptor,
                                           SnapCoveAnnotationStyle defaultStyle)
    : snapCoveDescriptor_(std::move(descriptor)), snapCoveDefaultStyle_(std::move(defaultStyle))
{
}

SnapCoveAnnotationToolDescriptor SnapCovePolylineTool::descriptor() const
{
    return snapCoveDescriptor_;
}

SnapCoveAnnotationStyle SnapCovePolylineTool::defaultStyle() const
{
    return snapCoveDefaultStyle_;
}

std::unique_ptr<SnapCoveAnnotationItem>
SnapCovePolylineTool::createItem(const SnapCoveAnnotationStyle& style)
{
    auto item = std::make_unique<SnapCovePolylineAnnotationItem>();
    item->setStyle(style);
    return item;
}

std::unique_ptr<SnapCoveAnnotationItem>
SnapCovePolylineTool::createItemFromJson(const QJsonObject& object)
{
    auto item = createItem(snapCoveDefaultStyle_);
    item->fromJson(object);
    return item;
}

void SnapCovePolylineTool::updateItemGeometry(SnapCoveAnnotationItem& item, const QPointF& start,
                                              const QPointF& current)
{
    static_cast<SnapCovePolylineAnnotationItem&>(item).setPoints({start, current});
}

void SnapCovePolylineTool::appendPoint(SnapCoveAnnotationItem& item, const QPointF& point)
{
    static_cast<SnapCovePolylineAnnotationItem&>(item).appendPoint(point);
}

void SnapCovePolylineTool::setPreviewPoint(SnapCoveAnnotationItem& item, const QPointF& point)
{
    static_cast<SnapCovePolylineAnnotationItem&>(item).setCursorPoint(point);
}

SnapCoveStrokeTool::SnapCoveStrokeTool(SnapCoveAnnotationToolDescriptor descriptor,
                                       SnapCoveStrokeAnnotationItem::Mode mode,
                                       SnapCoveAnnotationStyle defaultStyle)
    : snapCoveDescriptor_(std::move(descriptor)), snapCoveMode_(mode),
      snapCoveDefaultStyle_(std::move(defaultStyle))
{
}

SnapCoveAnnotationToolDescriptor SnapCoveStrokeTool::descriptor() const
{
    return snapCoveDescriptor_;
}

SnapCoveAnnotationStyle SnapCoveStrokeTool::defaultStyle() const
{
    return snapCoveDefaultStyle_;
}

std::unique_ptr<SnapCoveAnnotationItem>
SnapCoveStrokeTool::createItem(const SnapCoveAnnotationStyle& style)
{
    auto item = std::make_unique<SnapCoveStrokeAnnotationItem>(snapCoveMode_);
    item->setStyle(style);
    return item;
}

std::unique_ptr<SnapCoveAnnotationItem>
SnapCoveStrokeTool::createItemFromJson(const QJsonObject& object)
{
    auto item = createItem(snapCoveDefaultStyle_);
    item->fromJson(object);
    return item;
}

void SnapCoveStrokeTool::updateItemGeometry(SnapCoveAnnotationItem& item, const QPointF& start,
                                            const QPointF& current)
{
    static_cast<SnapCoveStrokeAnnotationItem&>(item).setPoints({start, current});
}

void SnapCoveStrokeTool::appendPoint(SnapCoveAnnotationItem& item, const QPointF& point)
{
    static_cast<SnapCoveStrokeAnnotationItem&>(item).appendPoint(point);
}

SnapCoveTextTool::SnapCoveTextTool(SnapCoveAnnotationToolDescriptor descriptor,
                                   SnapCoveAnnotationStyle defaultStyle)
    : snapCoveDescriptor_(std::move(descriptor)), snapCoveDefaultStyle_(std::move(defaultStyle))
{
}

SnapCoveAnnotationToolDescriptor SnapCoveTextTool::descriptor() const
{
    return snapCoveDescriptor_;
}

SnapCoveAnnotationStyle SnapCoveTextTool::defaultStyle() const
{
    return snapCoveDefaultStyle_;
}

std::unique_ptr<SnapCoveAnnotationItem>
SnapCoveTextTool::createItem(const SnapCoveAnnotationStyle& style)
{
    auto item = std::make_unique<SnapCoveTextAnnotationItem>();
    item->setStyle(style);
    return item;
}

std::unique_ptr<SnapCoveAnnotationItem>
SnapCoveTextTool::createItemFromJson(const QJsonObject& object)
{
    auto item = createItem(snapCoveDefaultStyle_);
    item->fromJson(object);
    return item;
}

void SnapCoveTextTool::updateItemGeometry(SnapCoveAnnotationItem& item, const QPointF& start,
                                          const QPointF& current)
{
    Q_UNUSED(item)
    Q_UNUSED(start)
    Q_UNUSED(current)
}

SnapCovePixelateTool::SnapCovePixelateTool(SnapCoveAnnotationToolDescriptor descriptor,
                                           SnapCovePixelateAnnotationItem::Mode mode,
                                           SnapCoveAnnotationStyle defaultStyle)
    : snapCoveDescriptor_(std::move(descriptor)), snapCoveMode_(mode),
      snapCoveDefaultStyle_(std::move(defaultStyle))
{
}

SnapCoveAnnotationToolDescriptor SnapCovePixelateTool::descriptor() const
{
    return snapCoveDescriptor_;
}

SnapCoveAnnotationStyle SnapCovePixelateTool::defaultStyle() const
{
    return snapCoveDefaultStyle_;
}

std::unique_ptr<SnapCoveAnnotationItem>
SnapCovePixelateTool::createItem(const SnapCoveAnnotationStyle& style)
{
    auto item = std::make_unique<SnapCovePixelateAnnotationItem>(snapCoveMode_);
    item->setStyle(style);
    return item;
}

std::unique_ptr<SnapCoveAnnotationItem>
SnapCovePixelateTool::createItemFromJson(const QJsonObject& object)
{
    auto item = createItem(snapCoveDefaultStyle_);
    item->fromJson(object);
    return item;
}

void SnapCovePixelateTool::updateItemGeometry(SnapCoveAnnotationItem& item, const QPointF& start,
                                              const QPointF& current)
{
    item.setGeometryRect(QRectF(start, current).normalized());
}

SnapCovePathPixelateTool::SnapCovePathPixelateTool(SnapCoveAnnotationToolDescriptor descriptor,
                                                   SnapCovePathPixelateAnnotationItem::Mode mode,
                                                   SnapCoveAnnotationStyle defaultStyle)
    : snapCoveDescriptor_(std::move(descriptor)), snapCoveMode_(mode),
      snapCoveDefaultStyle_(std::move(defaultStyle))
{
}

SnapCoveAnnotationToolDescriptor SnapCovePathPixelateTool::descriptor() const
{
    return snapCoveDescriptor_;
}

SnapCoveAnnotationStyle SnapCovePathPixelateTool::defaultStyle() const
{
    return snapCoveDefaultStyle_;
}

std::unique_ptr<SnapCoveAnnotationItem>
SnapCovePathPixelateTool::createItem(const SnapCoveAnnotationStyle& style)
{
    auto item = std::make_unique<SnapCovePathPixelateAnnotationItem>(snapCoveMode_);
    item->setStyle(style);
    return item;
}

std::unique_ptr<SnapCoveAnnotationItem>
SnapCovePathPixelateTool::createItemFromJson(const QJsonObject& object)
{
    auto item = createItem(snapCoveDefaultStyle_);
    item->fromJson(object);
    return item;
}

void SnapCovePathPixelateTool::updateItemGeometry(SnapCoveAnnotationItem& item,
                                                  const QPointF& start, const QPointF& current)
{
    static_cast<SnapCovePathPixelateAnnotationItem&>(item).setPoints({start, current});
}

void SnapCovePathPixelateTool::appendPoint(SnapCoveAnnotationItem& item, const QPointF& point)
{
    static_cast<SnapCovePathPixelateAnnotationItem&>(item).appendPoint(point);
}

SnapCoveMagnifierTool::SnapCoveMagnifierTool(SnapCoveAnnotationToolDescriptor descriptor,
                                             SnapCoveAnnotationStyle defaultStyle)
    : snapCoveDescriptor_(std::move(descriptor)), snapCoveDefaultStyle_(std::move(defaultStyle))
{
}

SnapCoveAnnotationToolDescriptor SnapCoveMagnifierTool::descriptor() const
{
    return snapCoveDescriptor_;
}

SnapCoveAnnotationStyle SnapCoveMagnifierTool::defaultStyle() const
{
    return snapCoveDefaultStyle_;
}

std::unique_ptr<SnapCoveAnnotationItem>
SnapCoveMagnifierTool::createItem(const SnapCoveAnnotationStyle& style)
{
    auto item = std::make_unique<SnapCoveMagnifierAnnotationItem>();
    item->setStyle(style);
    return item;
}

std::unique_ptr<SnapCoveAnnotationItem>
SnapCoveMagnifierTool::createItemFromJson(const QJsonObject& object)
{
    auto item = createItem(snapCoveDefaultStyle_);
    item->fromJson(object);
    return item;
}

void SnapCoveMagnifierTool::updateItemGeometry(SnapCoveAnnotationItem& item, const QPointF& start,
                                               const QPointF& current)
{
    item.setGeometryRect(QRectF(start, current).normalized());
}

SnapCoveNumberTool::SnapCoveNumberTool(SnapCoveAnnotationToolDescriptor descriptor,
                                       SnapCoveAnnotationStyle defaultStyle)
    : snapCoveDescriptor_(std::move(descriptor)), snapCoveDefaultStyle_(std::move(defaultStyle))
{
}

SnapCoveAnnotationToolDescriptor SnapCoveNumberTool::descriptor() const
{
    return snapCoveDescriptor_;
}

SnapCoveAnnotationStyle SnapCoveNumberTool::defaultStyle() const
{
    return snapCoveDefaultStyle_;
}

std::unique_ptr<SnapCoveAnnotationItem>
SnapCoveNumberTool::createItem(const SnapCoveAnnotationStyle& style)
{
    auto item = std::make_unique<SnapCoveNumberAnnotationItem>();
    SnapCoveAnnotationStyle adjusted = style;
    if (adjusted.strokeWidth < 8.0)
    {
        adjusted.strokeWidth = snapCoveDefaultStyle_.strokeWidth;
    }
    item->setStyle(adjusted);
    return item;
}

std::unique_ptr<SnapCoveAnnotationItem>
SnapCoveNumberTool::createItemFromJson(const QJsonObject& object)
{
    auto item = createItem(snapCoveDefaultStyle_);
    item->fromJson(object);
    return item;
}

void SnapCoveNumberTool::updateItemGeometry(SnapCoveAnnotationItem& item, const QPointF& start,
                                            const QPointF& current)
{
    Q_UNUSED(item)
    Q_UNUSED(start)
    Q_UNUSED(current)
}

void SnapCoveNumberTool::setItemSequence(SnapCoveAnnotationItem& item, int sequence)
{
    static_cast<SnapCoveNumberAnnotationItem&>(item).setNumber(sequence);
}

SnapCoveWatermarkTool::SnapCoveWatermarkTool(SnapCoveAnnotationToolDescriptor descriptor,
                                             SnapCoveAnnotationStyle defaultStyle)
    : snapCoveDescriptor_(std::move(descriptor)), snapCoveDefaultStyle_(std::move(defaultStyle))
{
}

SnapCoveAnnotationToolDescriptor SnapCoveWatermarkTool::descriptor() const
{
    return snapCoveDescriptor_;
}

SnapCoveAnnotationStyle SnapCoveWatermarkTool::defaultStyle() const
{
    return snapCoveDefaultStyle_;
}

std::unique_ptr<SnapCoveAnnotationItem>
SnapCoveWatermarkTool::createItem(const SnapCoveAnnotationStyle& style)
{
    auto item = std::make_unique<SnapCoveWatermarkAnnotationItem>();
    item->setStyle(style);
    return item;
}

std::unique_ptr<SnapCoveAnnotationItem>
SnapCoveWatermarkTool::createItemFromJson(const QJsonObject& object)
{
    auto item = createItem(snapCoveDefaultStyle_);
    item->fromJson(object);
    return item;
}

void SnapCoveWatermarkTool::updateItemGeometry(SnapCoveAnnotationItem& item, const QPointF& start,
                                               const QPointF& current)
{
    item.setGeometryRect(QRectF(start, current).normalized());
}

SnapCoveEraserTool::SnapCoveEraserTool(SnapCoveAnnotationToolDescriptor descriptor)
    : snapCoveDescriptor_(std::move(descriptor))
{
}

SnapCoveAnnotationToolDescriptor SnapCoveEraserTool::descriptor() const
{
    return snapCoveDescriptor_;
}

SnapCoveAnnotationStyle SnapCoveEraserTool::defaultStyle() const
{
    return {};
}

std::unique_ptr<SnapCoveAnnotationItem>
SnapCoveEraserTool::createItem(const SnapCoveAnnotationStyle& style)
{
    Q_UNUSED(style)
    return nullptr;
}

std::unique_ptr<SnapCoveAnnotationItem>
SnapCoveEraserTool::createItemFromJson(const QJsonObject& object)
{
    Q_UNUSED(object)
    return nullptr;
}

void SnapCoveEraserTool::updateItemGeometry(SnapCoveAnnotationItem& item, const QPointF& start,
                                            const QPointF& current)
{
    Q_UNUSED(item)
    Q_UNUSED(start)
    Q_UNUSED(current)
}

}
