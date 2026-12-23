// @Author      ：幸运锦鲤
// @Time        : 2026-11-12
// @version     : C++
// @Update time : 2026-12-23
// @Description : 文本标注图元实现

#include <snapcove/SnapCoveTextAnnotationItem.h>

#include <QAbstractTextDocumentLayout>
#include <QJsonValue>
#include <QPainter>
#include <QTextDocument>

#include <algorithm>
#include <cmath>

namespace snapcove
{

SnapCoveTextAnnotationItem::SnapCoveTextAnnotationItem()
{
    snapCovePosition_ = QPointF(0.0, 0.0);
}

SnapCoveTextAnnotationItem::~SnapCoveTextAnnotationItem() = default;

QString SnapCoveTextAnnotationItem::typeId() const
{
    return QStringLiteral("snapcove.annotation.text");
}

QFont SnapCoveTextAnnotationItem::snapCoveFont() const
{
    QFont font(style().fontFamily);
    font.setPixelSize(std::max(1, int(std::lround(style().fontSize))));
    font.setBold(style().bold);
    font.setItalic(style().italic);
    return font;
}

void SnapCoveTextAnnotationItem::snapCoveInvalidateDocument()
{
    snapCoveDocumentDirty_ = true;
    snapCoveOutlineCache_ = QImage();
    prepareGeometryChange();
    update();
}

void SnapCoveTextAnnotationItem::snapCoveEnsureDocument() const
{
    if (snapCoveDocument_ && !snapCoveDocumentDirty_)
    {
        return;
    }
    if (!snapCoveDocument_)
    {
        snapCoveDocument_ = std::make_unique<QTextDocument>();
    }
    snapCoveDocument_->setDocumentMargin(0.0);
    snapCoveDocument_->setDefaultFont(snapCoveFont());
    snapCoveDocument_->setPlainText(snapCoveText_);
    snapCoveDocument_->setTextWidth(snapCoveTextWidth_);
    snapCoveDocumentDirty_ = false;
}

QSizeF SnapCoveTextAnnotationItem::snapCoveDocumentSize() const
{
    snapCoveEnsureDocument();
    QSizeF size = snapCoveDocument_->size();
    if (snapCoveText_.isEmpty())
    {
        size = QSizeF(std::max<qreal>(20.0, style().fontSize * 0.8),
                      std::max<qreal>(20.0, style().fontSize * 1.4));
    }
    return size;
}

qreal SnapCoveTextAnnotationItem::snapCoveOutlineExtent() const
{
    return std::max<qreal>(0.0, style().textOutlineWidth) + 2.0;
}

QRectF SnapCoveTextAnnotationItem::geometryRect() const
{
    const QSizeF size = snapCoveDocumentSize();
    return QRectF(snapCovePosition_,
                  QSizeF(std::max<qreal>(1.0, size.width()), std::max<qreal>(1.0, size.height())));
}

void SnapCoveTextAnnotationItem::setGeometryRect(const QRectF& rect)
{
    const QRectF target = rect.normalized();
    const QRectF before = geometryRect();
    bool changed = false;
    if (target.topLeft() != snapCovePosition_)
    {
        snapCovePosition_ = target.topLeft();
        changed = true;
    }
    if (target.width() > 4.0 &&
        (!qFuzzyCompare(target.width(), before.width()) || snapCoveTextWidth_ > 0.0))
    {
        const qreal width = std::max<qreal>(20.0, target.width());
        if (!qFuzzyCompare(width, snapCoveTextWidth_))
        {
            snapCoveTextWidth_ = width;
            snapCoveDocumentDirty_ = true;
            changed = true;
        }
    }
    if (changed)
    {
        prepareGeometryChange();
        update();
    }
}

void SnapCoveTextAnnotationItem::setStyle(const SnapCoveAnnotationStyle& style)
{
    if (style.fontFamily == snapCoveStyle_.fontFamily &&
        style.fontSize == snapCoveStyle_.fontSize && style.bold == snapCoveStyle_.bold &&
        style.italic == snapCoveStyle_.italic && style.strokeColor == snapCoveStyle_.strokeColor &&
        qFuzzyCompare(style.textOutlineWidth + 1.0, snapCoveStyle_.textOutlineWidth + 1.0))
    {
        SnapCoveAnnotationItem::setStyle(style);
        return;
    }
    SnapCoveAnnotationItem::setStyle(style);
    snapCoveDocumentDirty_ = true;
    snapCoveOutlineCache_ = QImage();
    prepareGeometryChange();
    update();
}

bool SnapCoveTextAnnotationItem::supportsTextEditing() const
{
    return true;
}

void SnapCoveTextAnnotationItem::setTextContent(const QString& text)
{
    if (snapCoveText_ == text)
    {
        return;
    }
    snapCoveText_ = text;
    snapCoveDocumentDirty_ = true;
    snapCoveOutlineCache_ = QImage();
    prepareGeometryChange();
    update();
}

QString SnapCoveTextAnnotationItem::textContent() const
{
    return snapCoveText_;
}

QRectF SnapCoveTextAnnotationItem::boundingRect() const
{
    const qreal outlineExtent = snapCoveOutlineExtent();
    const qreal backgroundPad =
        style().fillEnabled ? std::max<qreal>(2.0, style().fontSize * 0.12) : 0.0;
    const qreal horizontal = std::max(outlineExtent, backgroundPad);
    const qreal vertical = std::max(outlineExtent, backgroundPad * 0.6);
    return geometryRect().adjusted(-horizontal, -vertical, horizontal, vertical);
}

void SnapCoveTextAnnotationItem::paint(QPainter* painter, const QStyleOptionGraphicsItem* option,
                                       QWidget* widget)
{
    Q_UNUSED(option)
    Q_UNUSED(widget)
    if (!painter || snapCoveEditing_ || snapCoveText_.isEmpty())
    {
        return;
    }

    snapCoveEnsureDocument();
    painter->save();
    painter->setRenderHint(QPainter::Antialiasing, true);
    painter->setRenderHint(QPainter::TextAntialiasing, true);

    if (style().fillEnabled)
    {
        const QRectF textRect = geometryRect();
        const qreal pad = std::max<qreal>(2.0, style().fontSize * 0.12);
        const QRectF background = textRect.adjusted(-pad, -pad * 0.6, pad, pad * 0.6);
        const qreal radius = std::max<qreal>(2.0, style().fontSize * 0.16);
        painter->setPen(Qt::NoPen);
        painter->setBrush(style().fillColor);
        painter->drawRoundedRect(background, radius, radius);
    }

    const qreal outlineWidth = std::max<qreal>(0.0, style().textOutlineWidth);
    if (outlineWidth > 0.0)
    {
        const QSizeF size = snapCoveDocument_->size();
        const int extent = int(std::ceil(outlineWidth));
        const int imageWidth = int(std::ceil(size.width())) + extent * 2 + 2;
        const int imageHeight = int(std::ceil(size.height())) + extent * 2 + 2;
        if (imageWidth > 0 && imageHeight > 0 && imageWidth <= 16384 && imageHeight <= 16384)
        {
            const QSize cacheSize(imageWidth, imageHeight);
            const QColor outlineColor = style().textOutlineColor;
            if (snapCoveOutlineCache_.isNull() || snapCoveOutlineCache_.size() != cacheSize ||
                snapCoveOutlineCacheColor_ != outlineColor)
            {
                QImage image(cacheSize, QImage::Format_ARGB32_Premultiplied);
                image.fill(Qt::transparent);
                QPainter imagePainter(&image);
                imagePainter.setRenderHint(QPainter::TextAntialiasing, true);
                imagePainter.translate(extent + 1.0, extent + 1.0);
                QAbstractTextDocumentLayout::PaintContext context;
                context.palette.setColor(QPalette::Text, outlineColor);
                snapCoveDocument_->documentLayout()->draw(&imagePainter, context);
                imagePainter.end();
                snapCoveOutlineCache_ = image;
                snapCoveOutlineCacheColor_ = outlineColor;
            }
            static constexpr int snapCoveOutlineSteps = 8;
            for (int step = 0; step < snapCoveOutlineSteps; ++step)
            {
                const qreal angle = 2.0 * 3.14159265358979323846 * step / snapCoveOutlineSteps;
                const QPointF offset(std::cos(angle) * outlineWidth,
                                     std::sin(angle) * outlineWidth);
                painter->drawImage(snapCovePosition_ + QPointF(-extent - 1.0, -extent - 1.0) +
                                       offset,
                                   snapCoveOutlineCache_);
            }
        }
        else
        {
            static constexpr int snapCoveOutlineSteps = 8;
            for (int step = 0; step < snapCoveOutlineSteps; ++step)
            {
                const qreal angle = 2.0 * 3.14159265358979323846 * step / snapCoveOutlineSteps;
                const QPointF offset(std::cos(angle) * outlineWidth,
                                     std::sin(angle) * outlineWidth);
                painter->save();
                painter->translate(snapCovePosition_ + offset);
                QAbstractTextDocumentLayout::PaintContext context;
                context.palette.setColor(QPalette::Text, style().textOutlineColor);
                snapCoveDocument_->documentLayout()->draw(painter, context);
                painter->restore();
            }
        }
    }

    painter->translate(snapCovePosition_);
    QAbstractTextDocumentLayout::PaintContext context;
    context.palette.setColor(QPalette::Text, style().strokeColor);
    snapCoveDocument_->documentLayout()->draw(painter, context);
    painter->restore();
}

bool SnapCoveTextAnnotationItem::hitTest(const QPointF& point, qreal tolerance) const
{
    return geometryRect().adjusted(-tolerance, -tolerance, tolerance, tolerance).contains(point);
}

QJsonObject SnapCoveTextAnnotationItem::toJson() const
{
    QJsonObject object = SnapCoveAnnotationItem::toJson();
    object.insert(QStringLiteral("geometry"), rectToJson(geometryRect()));
    object.insert(QStringLiteral("text"), snapCoveText_);
    object.insert(QStringLiteral("textWidth"), snapCoveTextWidth_);
    return object;
}

void SnapCoveTextAnnotationItem::fromJson(const QJsonObject& object)
{
    SnapCoveAnnotationItem::fromJson(object);
    prepareGeometryChange();
    snapCoveText_ = object.value(QStringLiteral("text")).toString();
    const QRectF rect = rectFromJson(object.value(QStringLiteral("geometry")));
    const QJsonValue textWidthValue = object.value(QStringLiteral("textWidth"));
    const qreal textWidth = textWidthValue.toDouble(-1.0);
    snapCoveTextWidth_ = textWidthValue.isDouble() && qIsFinite(textWidth)
                             ? textWidth
                             : (rect.width() > 4.0 ? rect.width() : -1.0);
    snapCovePosition_ = rect.topLeft();
    snapCoveDocumentDirty_ = true;
    update();
}

QPointF SnapCoveTextAnnotationItem::textPosition() const
{
    return snapCovePosition_;
}

qreal SnapCoveTextAnnotationItem::textWidth() const
{
    return snapCoveTextWidth_;
}

}
