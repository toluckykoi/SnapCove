// @Author      ：幸运锦鲤
// @Time        : 2026-11-12
// @version     : C++
// @Update time : 2026-12-23
// @Description : 标注属性面板实现

#include <snapcove/SnapCoveAnnotationPropertyPanel.h>

#include <snapcove/SnapCoveAnnotationIcons.h>
#include <snapcove/SnapCovePopupComboBox.h>
#include <snapcove/SnapCovePopupLayer.h>
#include <snapcove/SnapCoveTranslationInterface.h>

#include <QAbstractItemView>
#include <QAction>
#include <QCheckBox>
#include <QColorDialog>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QEvent>
#include <QFont>
#include <QFontComboBox>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QIcon>
#include <QImage>
#include <QLabel>
#include <QLinearGradient>
#include <QMenu>
#include <QPainter>
#include <QPainterPath>
#include <QPalette>
#include <QPixmap>
#include <QPolygonF>
#include <QPushButton>
#include <QScrollArea>
#include <QSignalBlocker>
#include <QSizePolicy>
#include <QSpinBox>
#include <QToolButton>
#include <QVBoxLayout>
#include <QWidgetAction>

#include <algorithm>
#include <cmath>

namespace snapcove
{

namespace
{

QPixmap snapCovePixelatePreview(bool mosaic)
{
    constexpr int width = 58;
    constexpr int height = 22;
    QImage image(width, height, QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::transparent);
    {
        QPainter painter(&image);
        painter.setRenderHint(QPainter::Antialiasing, true);
        QLinearGradient gradient(0.0, 0.0, width, height);
        gradient.setColorAt(0.0, QColor(64, 156, 255));
        gradient.setColorAt(0.5, QColor(255, 214, 102));
        gradient.setColorAt(1.0, QColor(255, 99, 132));
        painter.fillRect(image.rect(), gradient);
        painter.setPen(Qt::NoPen);
        painter.setBrush(QColor(255, 255, 255, 210));
        painter.drawEllipse(QPointF(width * 0.28, height * 0.5), height * 0.28, height * 0.28);
        painter.setBrush(QColor(20, 30, 60, 190));
        painter.drawRoundedRect(QRectF(width * 0.55, height * 0.18, width * 0.3, height * 0.64),
                                3.0, 3.0);
    }

    if (mosaic)
    {
        constexpr int block = 4;
        image = image
                    .scaled(std::max(1, width / block), std::max(1, height / block),
                            Qt::IgnoreAspectRatio, Qt::FastTransformation)
                    .scaled(width, height, Qt::IgnoreAspectRatio, Qt::FastTransformation);
    }
    else
    {
        constexpr int block = 5;
        image = image
                    .scaled(std::max(1, width / block), std::max(1, height / block),
                            Qt::IgnoreAspectRatio, Qt::SmoothTransformation)
                    .scaled(width, height, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
    }

    QPixmap pixmap(width, height);
    pixmap.fill(Qt::transparent);
    QPainter painter(&pixmap);
    painter.setRenderHint(QPainter::Antialiasing, true);
    QPainterPath clip;
    clip.addRoundedRect(QRectF(0.5, 0.5, width - 1.0, height - 1.0), 4.0, 4.0);
    painter.setClipPath(clip);
    painter.drawImage(0, 0, image);
    painter.setClipping(false);
    painter.setPen(QPen(QColor(255, 255, 255, 80), 1.0));
    painter.setBrush(Qt::NoBrush);
    painter.drawRoundedRect(QRectF(0.5, 0.5, width - 1.0, height - 1.0), 4.0, 4.0);
    return pixmap;
}

const QVector<int>& snapCoveStrokeStyleValues()
{
    static const QVector<int> values = {
        SnapCoveAnnotationStrokeSolid,  SnapCoveAnnotationStrokeDotted,
        SnapCoveAnnotationStrokeDashed, SnapCoveAnnotationStrokeDashDot,
        SnapCoveAnnotationStrokeWavy,
    };
    return values;
}

enum SnapCoveArrowPreset : int
{
    SnapCoveArrowPresetNone = 0,
    SnapCoveArrowPresetTapered,
    SnapCoveArrowPresetTriangle,
    SnapCoveArrowPresetHollow,
    SnapCoveArrowPresetRounded,
    SnapCoveArrowPresetDoubleTapered,
    SnapCoveArrowPresetDoubleTriangle,
    SnapCoveArrowPresetDoubleBar,
    SnapCoveArrowPresetDimension
};

const QVector<int>& snapCoveArrowPresetValues()
{
    static const QVector<int> values = {
        SnapCoveArrowPresetNone,           SnapCoveArrowPresetTapered,
        SnapCoveArrowPresetTriangle,       SnapCoveArrowPresetHollow,
        SnapCoveArrowPresetRounded,        SnapCoveArrowPresetDoubleTapered,
        SnapCoveArrowPresetDoubleTriangle, SnapCoveArrowPresetDoubleBar,
        SnapCoveArrowPresetDimension,
    };
    return values;
}

QIcon snapCoveStrokeStyleIcon(int style, const QColor& color, int size)
{
    constexpr qreal scale = 2.0;
    QPixmap pixmap(int(size * scale), int(size * scale));
    pixmap.setDevicePixelRatio(scale);
    pixmap.fill(Qt::transparent);
    QPainter painter(&pixmap);
    painter.setRenderHint(QPainter::Antialiasing, true);

    const qreal mid = size / 2.0;
    const qreal left = size * 0.18;
    const qreal right = size * 0.82;
    QPen pen(color, std::max<qreal>(1.6, size * 0.11));
    pen.setCapStyle(Qt::RoundCap);
    pen.setJoinStyle(Qt::RoundJoin);
    switch (style)
    {
    case SnapCoveAnnotationStrokeDashed:
        pen.setDashPattern({2.8, 2.0});
        break;
    case SnapCoveAnnotationStrokeDotted:
        pen.setDashPattern({0.15, 1.5});
        break;
    case SnapCoveAnnotationStrokeDashDot:
        pen.setDashPattern({2.8, 1.4, 0.15, 1.4});
        break;
    default:
        break;
    }
    painter.setPen(pen);

    if (style == SnapCoveAnnotationStrokeWavy)
    {
        QPainterPath wave;
        const int samples = std::max(16, int(size * 2.0));
        for (int index = 0; index <= samples; ++index)
        {
            const qreal t = qreal(index) / qreal(samples);
            const qreal x = left + (right - left) * t;
            const qreal y = mid + std::sin(t * 4.0 * 3.14159265358979323846) *
                                      std::max<qreal>(1.0, size * 0.09);
            if (index == 0)
            {
                wave.moveTo(x, y);
            }
            else
            {
                wave.lineTo(x, y);
            }
        }
        painter.setBrush(Qt::NoBrush);
        painter.drawPath(wave);
    }
    else
    {
        painter.drawLine(QPointF(left, mid), QPointF(right, mid));
    }
    return QIcon(pixmap);
}

QIcon snapCoveArrowStyleIcon(int style, const QColor& color, int size, bool start)
{
    constexpr qreal scale = 2.0;
    QPixmap pixmap(int(size * scale), int(size * scale));
    pixmap.setDevicePixelRatio(scale);
    pixmap.fill(Qt::transparent);
    QPainter painter(&pixmap);
    painter.setRenderHint(QPainter::Antialiasing, true);

    const qreal mid = size / 2.0;
    const qreal shaftStart = size * 0.16;
    const qreal shaftEnd = size * 0.84;
    QPen shaft(color, std::max<qreal>(1.6, size * 0.1));
    shaft.setCapStyle(Qt::RoundCap);
    painter.setPen(shaft);
    painter.setBrush(Qt::NoBrush);
    painter.drawLine(QPointF(shaftStart, mid), QPointF(shaftEnd, mid));

    if (style == SnapCoveAnnotationArrowNone)
    {
        return QIcon(pixmap);
    }

    const QPointF tip(start ? QPointF(shaftStart, mid) : QPointF(shaftEnd, mid));
    const QPointF from(start ? QPointF(shaftEnd, mid) : QPointF(shaftStart, mid));
    const qreal length = size * 0.36;
    const qreal halfWidth = size * 0.13;
    const QPointF direction(start ? QPointF(-1.0, 0.0) : QPointF(1.0, 0.0));
    const QPointF normal(-direction.y(), direction.x());
    const QPointF base = tip - direction * length;
    const QPointF left = base + normal * halfWidth;
    const QPointF right = base - normal * halfWidth;

    switch (style)
    {
    case SnapCoveAnnotationArrowHollow:
    {
        QPen hollowPen(color, std::max<qreal>(1.5, size * 0.095));
        hollowPen.setJoinStyle(Qt::RoundJoin);
        painter.setPen(hollowPen);
        painter.setBrush(Qt::NoBrush);
        QPolygonF triangle;
        triangle << tip << left << right;
        painter.drawPolygon(triangle);
        break;
    }
    case SnapCoveAnnotationArrowRounded:
    {
        QPainterPath head;
        head.moveTo(tip);
        head.cubicTo(tip - direction * (length * 0.32) + normal * (halfWidth * 0.92),
                     left + direction * (length * 0.22), left);
        head.quadTo(base - direction * (length * 0.12), right);
        head.cubicTo(right + direction * (length * 0.22),
                     tip - direction * (length * 0.32) - normal * (halfWidth * 0.92), tip);
        painter.setPen(Qt::NoPen);
        painter.setBrush(color);
        painter.drawPath(head);
        break;
    }
    case SnapCoveAnnotationArrowOpen:
    {
        QPen openPen(color, std::max<qreal>(1.6, size * 0.1));
        openPen.setCapStyle(Qt::RoundCap);
        painter.setPen(openPen);
        painter.drawLine(tip, left);
        painter.drawLine(tip, right);
        break;
    }
    case SnapCoveAnnotationArrowCircle:
        painter.setPen(Qt::NoPen);
        painter.setBrush(color);
        painter.drawEllipse(tip, size * 0.12, size * 0.12);
        break;
    case SnapCoveAnnotationArrowBar:
    {
        QPen barPen(color, std::max<qreal>(1.7, size * 0.11));
        barPen.setCapStyle(Qt::RoundCap);
        painter.setPen(barPen);
        painter.drawLine(tip + normal * halfWidth, tip - normal * halfWidth);
        break;
    }
    case SnapCoveAnnotationArrowDiamond:
    {
        const QPointF center = tip - direction * (length * 0.5);
        QPolygonF diamond;
        diamond << tip << center + normal * halfWidth << base << center - normal * halfWidth;
        painter.setPen(Qt::NoPen);
        painter.setBrush(color);
        painter.drawPolygon(diamond);
        break;
    }
    case SnapCoveAnnotationArrowStealth:
    {
        QPolygonF stealth;
        stealth << tip << left << tip - direction * (length * 0.58) << right;
        painter.setPen(Qt::NoPen);
        painter.setBrush(color);
        painter.drawPolygon(stealth);
        break;
    }
    default:
    {
        QPolygonF triangle;
        triangle << tip << left << right;
        painter.setPen(Qt::NoPen);
        painter.setBrush(color);
        painter.drawPolygon(triangle);
        break;
    }
    }
    return QIcon(pixmap);
}

int snapCoveArrowPresetFromStyle(const SnapCoveAnnotationStyle& style)
{
    if (!style.arrowStart && !style.arrowEnd)
    {
        return SnapCoveArrowPresetNone;
    }
    if (style.arrowStart && style.arrowEnd && style.arrowStartStyle == style.arrowEndStyle)
    {
        switch (style.arrowEndStyle)
        {
        case SnapCoveAnnotationArrowTapered:
            return SnapCoveArrowPresetDoubleTapered;
        case SnapCoveAnnotationArrowTriangle:
            return SnapCoveArrowPresetDoubleTriangle;
        case SnapCoveAnnotationArrowBarTriangle:
            return SnapCoveArrowPresetDoubleBar;
        case SnapCoveAnnotationArrowDimension:
            return SnapCoveArrowPresetDimension;
        default:
            break;
        }
    }
    if (!style.arrowEnd)
    {
        return SnapCoveArrowPresetNone;
    }
    switch (style.arrowEndStyle)
    {
    case SnapCoveAnnotationArrowTapered:
        return SnapCoveArrowPresetTapered;
    case SnapCoveAnnotationArrowHollow:
        return SnapCoveArrowPresetHollow;
    case SnapCoveAnnotationArrowRounded:
        return SnapCoveArrowPresetRounded;
    case SnapCoveAnnotationArrowTriangle:
    default:
        return SnapCoveArrowPresetTriangle;
    }
}

void snapCoveApplyArrowPreset(SnapCoveAnnotationStyle& style, int preset)
{
    style.arrowStart = false;
    style.arrowEnd = true;
    switch (preset)
    {
    case SnapCoveArrowPresetNone:
        style.arrowEnd = false;
        break;
    case SnapCoveArrowPresetTapered:
        style.arrowEndStyle = SnapCoveAnnotationArrowTapered;
        break;
    case SnapCoveArrowPresetHollow:
        style.arrowEndStyle = SnapCoveAnnotationArrowHollow;
        break;
    case SnapCoveArrowPresetRounded:
        style.arrowEndStyle = SnapCoveAnnotationArrowRounded;
        break;
    case SnapCoveArrowPresetDoubleTapered:
        style.arrowStart = true;
        style.arrowStartStyle = SnapCoveAnnotationArrowTapered;
        style.arrowEndStyle = SnapCoveAnnotationArrowTapered;
        break;
    case SnapCoveArrowPresetDoubleTriangle:
        style.arrowStart = true;
        style.arrowStartStyle = SnapCoveAnnotationArrowTriangle;
        style.arrowEndStyle = SnapCoveAnnotationArrowTriangle;
        break;
    case SnapCoveArrowPresetDoubleBar:
        style.arrowStart = true;
        style.arrowStartStyle = SnapCoveAnnotationArrowBarTriangle;
        style.arrowEndStyle = SnapCoveAnnotationArrowBarTriangle;
        break;
    case SnapCoveArrowPresetDimension:
        style.arrowStart = true;
        style.arrowStartStyle = SnapCoveAnnotationArrowDimension;
        style.arrowEndStyle = SnapCoveAnnotationArrowDimension;
        break;
    case SnapCoveArrowPresetTriangle:
    default:
        style.arrowEndStyle = SnapCoveAnnotationArrowTriangle;
        break;
    }
}

QIcon snapCoveArrowPresetIcon(int preset, const QColor& color, int size)
{
    switch (preset)
    {
    case SnapCoveArrowPresetNone:
        return snapCoveArrowStyleIcon(SnapCoveAnnotationArrowNone, color, size, false);
    case SnapCoveArrowPresetTriangle:
        return snapCoveArrowStyleIcon(SnapCoveAnnotationArrowTriangle, color, size, false);
    case SnapCoveArrowPresetHollow:
        return snapCoveArrowStyleIcon(SnapCoveAnnotationArrowHollow, color, size, false);
    case SnapCoveArrowPresetRounded:
        return snapCoveArrowStyleIcon(SnapCoveAnnotationArrowRounded, color, size, false);
    default:
        break;
    }

    constexpr qreal scale = 2.0;
    QPixmap pixmap(int(size * scale), int(size * scale));
    pixmap.setDevicePixelRatio(scale);
    pixmap.fill(Qt::transparent);
    QPainter painter(&pixmap);
    painter.setRenderHint(QPainter::Antialiasing, true);

    const qreal mid = size / 2.0;
    const qreal left = size * 0.1;
    const qreal right = size * 0.9;
    const qreal headLength = size * 0.24;
    const qreal halfWidth = size * 0.15;
    const QPointF rightDirection(1.0, 0.0);
    const QPointF leftDirection(-1.0, 0.0);
    const QPointF leftBase = QPointF(left, mid) + rightDirection * headLength;
    const QPointF rightBase = QPointF(right, mid) + leftDirection * headLength;
    const QPointF center((leftBase.x() + rightBase.x()) / 2.0, mid);

    auto headGeometry = [&](const QPointF& tip, const QPointF& direction)
    {
        const QPointF normal(-direction.y(), direction.x());
        return QPolygonF{tip, tip - direction * headLength + normal * halfWidth,
                         tip - direction * headLength - normal * halfWidth};
    };
    auto drawHead = [&](const QPointF& tip, const QPointF& direction)
    {
        painter.setPen(Qt::NoPen);
        painter.setBrush(color);
        painter.drawPolygon(headGeometry(tip, direction));
    };
    auto drawBar = [&](const QPointF& position)
    {
        QPen bar(color, std::max<qreal>(1.6, size * 0.09));
        bar.setCapStyle(Qt::FlatCap);
        painter.setPen(bar);
        painter.setBrush(Qt::NoBrush);
        painter.drawLine(QPointF(position.x(), mid - halfWidth * 1.15),
                         QPointF(position.x(), mid + halfWidth * 1.15));
    };

    QPen shaft(color, std::max<qreal>(1.5, size * 0.09));
    shaft.setCapStyle(Qt::RoundCap);
    painter.setPen(shaft);
    painter.setBrush(Qt::NoBrush);
    if (preset != SnapCoveArrowPresetDoubleTapered && preset != SnapCoveArrowPresetTapered)
    {
        painter.drawLine(QPointF(left, mid), QPointF(right, mid));
    }

    if (preset == SnapCoveArrowPresetDimension)
    {
        drawBar(QPointF(left, mid));
        drawBar(QPointF(right, mid));
    }
    else if (preset == SnapCoveArrowPresetDoubleBar)
    {
        drawHead(QPointF(left, mid), leftDirection);
        drawHead(QPointF(right, mid), rightDirection);
        drawBar(leftBase);
        drawBar(rightBase);
    }
    else if (preset == SnapCoveArrowPresetTapered)
    {
        const qreal baseHalf = std::max<qreal>(0.5, size * 0.05);
        const qreal tailHalf = std::max<qreal>(0.3, size * 0.012);
        QPolygonF body;
        body << QPointF(left, mid - tailHalf) << QPointF(rightBase.x(), mid - baseHalf)
             << QPointF(rightBase.x(), mid + baseHalf) << QPointF(left, mid + tailHalf);
        painter.setPen(Qt::NoPen);
        painter.setBrush(color);
        painter.drawPolygon(body);
        drawHead(QPointF(right, mid), rightDirection);
    }
    else if (preset == SnapCoveArrowPresetDoubleTapered)
    {
        const qreal baseHalf = std::max<qreal>(0.5, size * 0.05);
        const qreal centerHalf = baseHalf * 0.72;
        QPolygonF body;
        body << QPointF(leftBase.x(), mid - baseHalf) << QPointF(center.x(), mid - centerHalf)
             << QPointF(rightBase.x(), mid - baseHalf) << QPointF(rightBase.x(), mid + baseHalf)
             << QPointF(center.x(), mid + centerHalf) << QPointF(leftBase.x(), mid + baseHalf);
        painter.setPen(Qt::NoPen);
        painter.setBrush(color);
        painter.drawPolygon(body);
        drawHead(QPointF(left, mid), leftDirection);
        drawHead(QPointF(right, mid), rightDirection);
    }
    else
    {
        drawHead(QPointF(left, mid), leftDirection);
        drawHead(QPointF(right, mid), rightDirection);
    }

    return QIcon(pixmap);
}

}

SnapCoveAnnotationPropertyPanel::SnapCoveAnnotationPropertyPanel(
    SnapCoveTranslationInterface* translation, QWidget* parent, bool compact)
    : QWidget(parent), snapCoveTranslation_(translation), snapCoveCompact_(compact)
{
    setObjectName(QStringLiteral("snapCoveAnnotationPropertyPanel"));

    QVBoxLayout* root = nullptr;
    QWidget* container = nullptr;
    if (snapCoveCompact_)
    {
        setFixedHeight(32);
        snapCoveCompactLayout_ = new QHBoxLayout(this);
        snapCoveCompactLayout_->setContentsMargins(8, 4, 8, 4);
        snapCoveCompactLayout_->setSpacing(6);
        snapCoveCompactLayout_->setAlignment(Qt::AlignLeft | Qt::AlignVCenter);
        snapCoveCompactLayout_->addWidget(snapCoveBuildCompactBar());
    }
    else
    {
        root = new QVBoxLayout(this);
        root->setContentsMargins(0, 0, 0, 0);
        root->setSpacing(0);

        setFixedWidth(252);
        snapCoveContextLabel_ = new QLabel(this);
        snapCoveContextLabel_->setContentsMargins(12, 10, 12, 4);
        snapCoveContextLabel_->setWordWrap(true);
        root->addWidget(snapCoveContextLabel_);

        container = new QWidget();
        snapCoveForm_ = new QFormLayout(container);
        snapCoveForm_->setContentsMargins(12, 8, 12, 10);
        snapCoveForm_->setHorizontalSpacing(10);
        snapCoveForm_->setVerticalSpacing(9);
        snapCoveForm_->setLabelAlignment(Qt::AlignLeft | Qt::AlignVCenter);
    }

    if (!snapCoveCompact_)
    {
        snapCoveAddRow(SnapCoveAnnotationStyleStrokeStyle,
                       QStringLiteral("annotation.property.strokeStyle"),
                       snapCoveCreateStrokeStyleRow());
    }

    snapCoveStrokeColor_ = snapCoveCreateColorButton(
        QStringLiteral("annotation.property.strokeColor"), snapCoveStyle_.strokeColor);
    snapCoveAddRow(SnapCoveAnnotationStyleStrokeColor,
                   QStringLiteral("annotation.property.strokeColor"), snapCoveStrokeColor_);

    snapCoveFillEnabled_ = new QCheckBox(
        snapCoveText(QStringLiteral("annotation.property.fillEnabled"), QStringLiteral("填充")),
        this);
    snapCoveAddRow(SnapCoveAnnotationStyleFillColor, QString(), snapCoveFillEnabled_);
    connect(snapCoveFillEnabled_, &QCheckBox::toggled, this,
            [this](bool checked)
            {
                if (snapCoveUpdating_)
                {
                    return;
                }
                snapCoveStyle_.fillEnabled = checked;
                snapCoveEmitStyle();
            });

    snapCoveFillColor_ = snapCoveCreateColorButton(QStringLiteral("annotation.property.fillColor"),
                                                   snapCoveStyle_.fillColor);
    snapCoveAddRow(SnapCoveAnnotationStyleFillColor,
                   QStringLiteral("annotation.property.fillColor"), snapCoveFillColor_);

    snapCoveWidth_ = new QSpinBox(this);
    snapCoveWidth_->setRange(1, 80);
    snapCoveWidth_->setSuffix(QStringLiteral(" px"));
    snapCoveAddRow(SnapCoveAnnotationStyleStrokeWidth, QStringLiteral("annotation.property.width"),
                   snapCoveWidth_);
    connect(snapCoveWidth_, &QSpinBox::valueChanged, this,
            [this](int value)
            {
                if (snapCoveUpdating_)
                {
                    return;
                }
                snapCoveStyle_.strokeWidth = value;
                snapCoveEmitStyle();
            });

    snapCoveCornerRadius_ = new QSpinBox(this);
    snapCoveCornerRadius_->setRange(0, 200);
    snapCoveCornerRadius_->setSuffix(QStringLiteral(" px"));
    snapCoveAddRow(SnapCoveAnnotationStyleCornerRadius,
                   QStringLiteral("annotation.property.cornerRadius"), snapCoveCornerRadius_);
    connect(snapCoveCornerRadius_, &QSpinBox::valueChanged, this,
            [this](int value)
            {
                if (snapCoveUpdating_)
                {
                    return;
                }
                snapCoveStyle_.cornerRadius = value;
                snapCoveEmitStyle();
            });

    snapCoveOpacity_ = new QSpinBox(this);
    snapCoveOpacity_->setRange(10, 100);
    snapCoveOpacity_->setSuffix(QStringLiteral(" %"));
    snapCoveAddRow(SnapCoveAnnotationStyleOpacity, QStringLiteral("annotation.property.opacity"),
                   snapCoveOpacity_);
    connect(snapCoveOpacity_, &QSpinBox::valueChanged, this,
            [this](int value)
            {
                if (snapCoveUpdating_)
                {
                    return;
                }
                snapCoveStyle_.opacity = value / 100.0;
                snapCoveEmitStyle();
            });

    snapCoveAddRow(SnapCoveAnnotationStyleFont, QStringLiteral("annotation.property.font"),
                   snapCoveCreateFontRow());

    snapCoveAddRow(SnapCoveAnnotationStyleTextOutline,
                   QStringLiteral("annotation.property.textOutline"), snapCoveCreateOutlineRow());

    snapCoveMosaicBlock_ = new QSpinBox(this);
    snapCoveMosaicBlock_->setRange(2, 160);
    snapCoveMosaicBlock_->setSuffix(QStringLiteral(" px"));
    snapCoveAddRow(SnapCoveAnnotationStyleMosaicBlock,
                   QStringLiteral("annotation.property.mosaicBlock"), snapCoveMosaicBlock_);
    connect(snapCoveMosaicBlock_, &QSpinBox::valueChanged, this,
            [this](int value)
            {
                if (snapCoveUpdating_)
                {
                    return;
                }
                snapCoveStyle_.mosaicBlockSize = value;
                snapCoveEmitStyle();
            });

    snapCoveBlurRadius_ = new QSpinBox(this);
    snapCoveBlurRadius_->setRange(1, 60);
    snapCoveBlurRadius_->setSuffix(QStringLiteral(" px"));
    snapCoveAddRow(SnapCoveAnnotationStyleBlurRadius,
                   QStringLiteral("annotation.property.blurRadius"), snapCoveBlurRadius_);
    connect(snapCoveBlurRadius_, &QSpinBox::valueChanged, this,
            [this](int value)
            {
                if (snapCoveUpdating_)
                {
                    return;
                }
                snapCoveStyle_.blurRadius = value;
                snapCoveEmitStyle();
            });

    snapCoveMagnifierScale_ = new QDoubleSpinBox(this);
    snapCoveMagnifierScale_->setRange(1.0, 8.0);
    snapCoveMagnifierScale_->setDecimals(1);
    snapCoveMagnifierScale_->setSingleStep(0.1);
    snapCoveMagnifierScale_->setSuffix(QStringLiteral("x"));
    snapCoveAddRow(SnapCoveAnnotationStyleMagnifier,
                   QStringLiteral("annotation.property.magnifierScale"), snapCoveMagnifierScale_);
    connect(snapCoveMagnifierScale_, &QDoubleSpinBox::valueChanged, this,
            [this](double value)
            {
                if (snapCoveUpdating_)
                {
                    return;
                }
                snapCoveStyle_.magnifierScale = value;
                snapCoveEmitStyle();
            });

    if (!snapCoveCompact_)
    {
        snapCoveAddRow(SnapCoveAnnotationStyleArrowHeads, QString(), snapCoveCreateArrowRow());
    }

    snapCoveNumberSquare_ = new QCheckBox(
        snapCoveText(QStringLiteral("annotation.property.numberSquare"), QStringLiteral("方形底")),
        this);
    snapCoveAddRow(SnapCoveAnnotationStyleNumberShape, QString(), snapCoveNumberSquare_);
    connect(snapCoveNumberSquare_, &QCheckBox::toggled, this,
            [this](bool checked)
            {
                if (snapCoveUpdating_)
                {
                    return;
                }
                snapCoveStyle_.numberSquare = checked;
                snapCoveEmitStyle();
            });

    if (snapCoveCompact_)
    {
        auto* reset = new QToolButton(this);
        reset->setObjectName(QStringLiteral("snapCoveCompactReset"));
        reset->setText(QStringLiteral("↺"));
        reset->setToolTip(snapCoveText(QStringLiteral("annotation.property.reset"),
                                       QStringLiteral("恢复工具默认样式")));
        reset->setCursor(Qt::PointingHandCursor);
        reset->setFixedSize(24, 24);
        snapCoveCompactLayout_->addSpacing(2);
        snapCoveCompactLayout_->addWidget(reset);
        connect(reset, &QToolButton::clicked, this,
                &SnapCoveAnnotationPropertyPanel::resetRequested);
    }
    else
    {
        auto* scroll = new QScrollArea(this);
        scroll->setWidgetResizable(true);
        scroll->setFrameShape(QFrame::NoFrame);
        scroll->setWidget(container);
        root->addWidget(scroll, 1);

        auto* reset = new QPushButton(snapCoveText(QStringLiteral("annotation.property.reset"),
                                                   QStringLiteral("恢复工具默认样式")),
                                      this);
        reset->setObjectName(QStringLiteral("snapCoveResetButton"));
        reset->setContentsMargins(0, 0, 0, 0);
        reset->setCursor(Qt::PointingHandCursor);
        root->addWidget(reset);
        connect(reset, &QPushButton::clicked, this,
                &SnapCoveAnnotationPropertyPanel::resetRequested);
    }

    snapCoveUpdateRowVisibility(0);
    snapCoveUpdateControls(snapCoveStyle_);
    snapCoveApplyTheme();
}

SnapCoveAnnotationPropertyPanel::SnapCoveTheme
SnapCoveAnnotationPropertyPanel::snapCoveCurrentTheme() const
{
    return snapCoveUiThemeFor(palette());
}

QString SnapCoveAnnotationPropertyPanel::snapCoveBuildStyleSheet(const SnapCoveTheme& theme) const
{
    const QString bg = theme.background.name(QColor::HexRgb);
    const QString surface = theme.surface.name(QColor::HexRgb);
    const QString border = theme.border.name(QColor::HexRgb);
    const QString hover = theme.hover.name(QColor::HexRgb);
    const QString pressed = theme.pressed.name(QColor::HexRgb);
    const QString checked = theme.checked.name(QColor::HexRgb);
    const QString accent = theme.accent.name(QColor::HexRgb);
    const QString icon = snapCoveSoftIconColor(theme).name(QColor::HexRgb);
    const QString muted = theme.muted.name(QColor::HexRgb);
    const QString separator = theme.separator.name(QColor::HexRgb);
    const QString text = theme.text.name(QColor::HexRgb);

    const QString panelBg = snapCoveCompact_ ? QStringLiteral("transparent") : bg;

    QString sheet = QStringLiteral(
        "QWidget#snapCoveAnnotationPropertyPanel { background-color: @PANEL@; }"

        "QWidget#snapCoveCompactBar { background: transparent; }"

        "QToolButton#snapCoveCompactButton {"
        "  background-color: transparent; border: none; border-radius: 8px;"
        "  padding: 0px; color: @ICON@; }"
        "QToolButton#snapCoveCompactButton:hover { background-color: @HOVER@; }"
        "QToolButton#snapCoveCompactButton:pressed { background-color: @PRESSED@; }"
        "QToolButton#snapCoveCompactButton:checked {"
        "  background-color: @CHECKED@; }"

        "QToolButton#snapCoveCompactSwatch {"
        "  background-color: transparent; border: 1px solid transparent;"
        "  border-radius: 7px; padding: 0px; }"
        "QToolButton#snapCoveCompactSwatch:hover {"
        "  border-color: @BORDER@; background-color: @HOVER@; }"
        "QToolButton#snapCoveCompactSwatch:pressed { background-color: @PRESSED@; }"

        "QToolButton#snapCoveCompactReset {"
        "  background-color: transparent; border: none; border-radius: 8px;"
        "  padding: 0px; color: @ICON@; font-size: 17px; }"
        "QToolButton#snapCoveCompactReset:hover {"
        "  background-color: @HOVER@; color: @ACCENT@; }"

        "QWidget#snapCoveCompactBar QFontComboBox {"
        "  background-color: @HOVER@; border: none; border-radius: 7px;"
        "  padding: 0px 4px; color: @TEXT@; font-size: 12px;"
        "  min-height: 20px; max-height: 20px; }"
        "QWidget#snapCoveCompactBar QFontComboBox:hover {"
        "  background-color: @PRESSED@; }"
        "QWidget#snapCoveCompactBar QFontComboBox::drop-down {"
        "  border: none; width: 14px; }"
        "QWidget#snapCoveCompactBar QFontComboBox QAbstractItemView {"
        "  background-color: @BG@; color: @TEXT@; border: 1px solid @BORDER@;"
        "  selection-background-color: @CHECKED@; selection-color: @ACCENT@;"
        "  outline: 0px; }"

        "QWidget#snapCoveCompactBar QComboBox {"
        "  background-color: @HOVER@; border: none; border-radius: 7px;"
        "  padding: 0px 4px; color: @TEXT@; font-size: 12px;"
        "  min-height: 20px; max-height: 20px; }"
        "QWidget#snapCoveCompactBar QComboBox:hover {"
        "  background-color: @PRESSED@; }"
        "QWidget#snapCoveCompactBar QComboBox::drop-down {"
        "  border: none; width: 16px; }"
        "QWidget#snapCoveCompactBar QComboBox QAbstractItemView {"
        "  background-color: @BG@; color: @TEXT@; border: 1px solid @BORDER@;"
        "  selection-background-color: @CHECKED@; selection-color: @ACCENT@;"
        "  outline: 0px; }"

        "QWidget#snapCoveCompactBar QCheckBox {"
        "  color: @MUTED@; font-size: 12px; spacing: 4px;"
        "  background: transparent; }"
        "QWidget#snapCoveCompactBar QCheckBox::indicator {"
        "  width: 14px; height: 14px; border-radius: 4px;"
        "  border: 1px solid @BORDER@; background-color: @SURFACE@; }"
        "QWidget#snapCoveCompactBar QCheckBox::indicator:hover {"
        "  border-color: @ACCENT@; }"
        "QWidget#snapCoveCompactBar QCheckBox::indicator:checked {"
        "  background-color: @ACCENT@; border-color: @ACCENT@; image: none; }"

        "QSpinBox#snapCoveCompactValue, QDoubleSpinBox#snapCoveCompactValue {"
        "  background-color: @HOVER@; border: none;"
        "  border-radius: 8px; padding: 0px 3px; color: @TEXT@; font-size: 13px;"
        "  min-height: 24px; max-height: 24px;"
        "  selection-background-color: @CHECKED@; selection-color: @ACCENT@; }"
        "QSpinBox#snapCoveCompactValue:hover,"
        "QDoubleSpinBox#snapCoveCompactValue:hover {"
        "  background-color: @PRESSED@; }"
        "QSpinBox#snapCoveCompactValue:focus,"
        "QDoubleSpinBox#snapCoveCompactValue:focus {"
        "  background-color: @PRESSED@; }"

        "QToolButton#snapCoveCompactSwitch {"
        "  background-color: transparent; border: none; border-radius: 8px;"
        "  padding: 0px; color: @ICON@; }"
        "QToolButton#snapCoveCompactSwitch:hover { background-color: @HOVER@; }"
        "QToolButton#snapCoveCompactSwitch:pressed { background-color: @PRESSED@; }"
        "QToolButton#snapCoveCompactSwitch:checked { background-color: transparent; }"

        "QSpinBox {"
        "  background-color: @SURFACE@; border: 1px solid @BORDER@;"
        "  border-radius: 6px; padding: 3px 6px; color: @TEXT@;"
        "  selection-background-color: @CHECKED@; selection-color: @ACCENT@; }"
        "QSpinBox:hover { border-color: @ACCENT@; }"
        "QSpinBox:focus { border-color: @ACCENT@; background-color: @SURFACE@; }"
        "QSpinBox::up-button, QSpinBox::down-button {"
        "  background: transparent; border: none; width: 16px; }"
        "QSpinBox::up-button:hover, QSpinBox::down-button:hover {"
        "  background-color: @HOVER@; border-radius: 4px; }"

        "QFontComboBox {"
        "  background-color: @SURFACE@; border: 1px solid @BORDER@;"
        "  border-radius: 6px; padding: 3px 6px; color: @TEXT@; }"
        "QFontComboBox:hover { border-color: @ACCENT@; }"
        "QFontComboBox:focus { border-color: @ACCENT@; }"
        "QFontComboBox QAbstractItemView {"
        "  background-color: @BG@; color: @TEXT@; border: 1px solid @BORDER@;"
        "  selection-background-color: @CHECKED@; selection-color: @ACCENT@;"
        "  outline: 0px; }"

        "QComboBox {"
        "  background-color: @SURFACE@; border: 1px solid @BORDER@;"
        "  border-radius: 6px; padding: 3px 6px; color: @TEXT@; }"
        "QComboBox:hover { border-color: @ACCENT@; }"
        "QComboBox:focus { border-color: @ACCENT@; }"
        "QComboBox::drop-down { border: none; width: 18px; }"
        "QComboBox QAbstractItemView {"
        "  background-color: @BG@; color: @TEXT@; border: 1px solid @BORDER@;"
        "  selection-background-color: @CHECKED@; selection-color: @ACCENT@;"
        "  outline: 0px; }"

        "QToolButton {"
        "  background-color: transparent; border: none; border-radius: 6px;"
        "  padding: 3px 6px; color: @TEXT@; }"
        "QToolButton:hover { background-color: @HOVER@; }"
        "QToolButton:pressed { background-color: @PRESSED@; }"
        "QToolButton:checked { background-color: @CHECKED@; color: @ACCENT@; }"

        "QCheckBox { color: @TEXT@; spacing: 6px; background: transparent; }"
        "QCheckBox::indicator {"
        "  width: 16px; height: 16px; border-radius: 4px;"
        "  border: 1px solid @BORDER@; background-color: @SURFACE@; }"
        "QCheckBox::indicator:hover { border-color: @ACCENT@; }"
        "QCheckBox::indicator:checked {"
        "  background-color: @ACCENT@; border-color: @ACCENT@; image: none; }"
        "QCheckBox::indicator:checked:hover { background-color: @ACCENT@; }"

        "QPushButton {"
        "  background-color: @SURFACE@; border: 1px solid @BORDER@;"
        "  border-radius: 6px; padding: 5px 12px; color: @TEXT@; font-size: 12px; }"
        "QPushButton:hover { background-color: @HOVER@; }"
        "QPushButton:pressed { background-color: @PRESSED@; }"
        "QPushButton#snapCoveColorButton { text-align: left;"
        "  padding-left: 7px; padding-right: 8px; }"
        "QPushButton#snapCoveCompactColorButton {"
        "  background-color: transparent; border: none; border-radius: 6px;"
        "  padding: 0px; }"
        "QPushButton#snapCoveCompactColorButton:hover {"
        "  background-color: @HOVER@; }"

        "QLabel { color: @TEXT@; background: transparent; }"
        "QLabel#snapCoveCompactLabel { color: @MUTED@; font-size: 12px; }"

        "QFrame { background: transparent; }"
        "QFrame#snapCoveDivider { background-color: @SEPARATOR@; border: none; }"

        "QScrollArea { background: transparent; }"
        "QScrollArea > QWidget > QWidget { background: transparent; }"
        "QScrollBar:vertical { background: transparent; width: 8px; margin: 2px; }"
        "QScrollBar::handle:vertical { background: @BORDER@; border-radius: 4px;"
        "  min-height: 24px; }"
        "QScrollBar::handle:vertical:hover { background: @MUTED@; }"
        "QScrollBar::add-line:vertical, QScrollBar::sub-line:vertical {"
        "  height: 0px; }"
        "QScrollBar::add-page:vertical, QScrollBar::sub-page:vertical {"
        "  background: none; }");

    sheet.replace(QStringLiteral("@PANEL@"), panelBg);
    sheet.replace(QStringLiteral("@SURFACE@"), surface);
    sheet.replace(QStringLiteral("@BORDER@"), border);
    sheet.replace(QStringLiteral("@HOVER@"), hover);
    sheet.replace(QStringLiteral("@PRESSED@"), pressed);
    sheet.replace(QStringLiteral("@CHECKED@"), checked);
    sheet.replace(QStringLiteral("@ACCENT@"), accent);
    sheet.replace(QStringLiteral("@ICON@"), icon);
    sheet.replace(QStringLiteral("@MUTED@"), muted);
    sheet.replace(QStringLiteral("@SEPARATOR@"), separator);
    sheet.replace(QStringLiteral("@TEXT@"), text);
    sheet.replace(QStringLiteral("@BG@"), bg);
    return sheet;
}

void SnapCoveAnnotationPropertyPanel::snapCoveApplyTheme()
{
    if (snapCoveApplyingTheme_)
    {
        return;
    }
    snapCoveApplyingTheme_ = true;
    snapCoveTheme_ = snapCoveCurrentTheme();
    setStyleSheet(snapCoveBuildStyleSheet(snapCoveTheme_));
    for (QComboBox* combo : findChildren<QComboBox*>())
    {
        if (auto* popupCombo = dynamic_cast<SnapCovePopupComboBox*>(combo))
        {
            popupCombo->setPopupTheme(snapCoveTheme_);
            continue;
        }
        if (auto* fontCombo = dynamic_cast<SnapCovePopupFontComboBox*>(combo))
        {
            fontCombo->setPopupTheme(snapCoveTheme_);
        }
    }
    snapCoveRefreshThemedIcons();
    snapCoveApplyingTheme_ = false;
}

void SnapCoveAnnotationPropertyPanel::snapCoveRefreshThemedIcons()
{
    snapCoveApplyColorButton(snapCoveStrokeColor_, snapCoveStyle_.strokeColor);
    snapCoveApplyColorButton(snapCoveFillColor_, snapCoveStyle_.fillColor);
    snapCoveApplyColorButton(snapCoveOutlineColor_, snapCoveStyle_.textOutlineColor);
    snapCoveUpdateStrokeStyleControls();

    if (!snapCoveCompact_)
    {
        return;
    }
    const QColor iconColor = snapCoveSoftIconColor(snapCoveTheme_);
    const QColor activeColor = snapCoveTheme_.accent;

    if (snapCoveCompactOpacityIcon_)
    {
        snapCoveCompactOpacityIcon_->setPixmap(
            snapCoveAnnotationIcon(QStringLiteral("contrast"), iconColor, 18).pixmap(18, 18));
    }
    if (snapCoveCompactWidthIcon_)
    {
        snapCoveCompactWidthIcon_->setPixmap(
            snapCoveAnnotationIcon(QStringLiteral("thickness"), iconColor, 16).pixmap(16, 16));
    }
    if (snapCoveCompactMagnifierIcon_)
    {
        snapCoveCompactMagnifierIcon_->setPixmap(
            snapCoveAnnotationIcon(QStringLiteral("magnifier"), iconColor, 18).pixmap(18, 18));
    }
    for (const auto& entry : snapCoveCompactShapeButtons_)
    {
        const bool active = entry.second->isChecked();
        entry.second->setIcon(snapCoveAnnotationIcon(entry.first.contains(QStringLiteral("ellipse"))
                                                         ? QStringLiteral("ellipse")
                                                         : QStringLiteral("rect"),
                                                     active ? activeColor : iconColor, 14));
    }
    for (int i = 0;
         i < snapCoveCompactColorSwatches_.size() && i < snapCoveCompactSwatchColors_.size(); ++i)
    {
        const QColor swatchColor = snapCoveCompactSwatchColors_.at(i);
        snapCoveCompactColorSwatches_.at(i)->setIcon(snapCoveSwatchSquareIcon(
            swatchColor, swatchColor.lightness() > 200 ? snapCoveTheme_.border : swatchColor, 20,
            false));
    }
    snapCoveApplyCompactColor(snapCoveStyle_.strokeColor);
}

void SnapCoveAnnotationPropertyPanel::changeEvent(QEvent* event)
{
    QWidget::changeEvent(event);
    if (event->type() == QEvent::PaletteChange || event->type() == QEvent::ApplicationPaletteChange)
    {
        snapCoveApplyTheme();
    }
}

QString SnapCoveAnnotationPropertyPanel::snapCoveText(const QString& key,
                                                      const QString& fallback) const
{
    return snapCoveTranslate(snapCoveTranslation_, key, fallback);
}

QPushButton* SnapCoveAnnotationPropertyPanel::snapCoveCreateColorButton(const QString& labelKey,
                                                                        const QColor& initial)
{
    Q_UNUSED(labelKey)
    auto* button = new QPushButton(this);
    button->setCursor(Qt::PointingHandCursor);
    button->setIconSize(QSize(16, 16));
    if (snapCoveCompact_)
    {
        button->setObjectName(QStringLiteral("snapCoveCompactColorButton"));
        button->setFixedSize(28, 24);
    }
    else
    {
        button->setObjectName(QStringLiteral("snapCoveColorButton"));
        button->setMinimumHeight(26);
    }
    snapCoveApplyColorButton(button, initial);
    connect(button, &QPushButton::clicked, this, [this, button] { snapCovePickColor(button); });
    return button;
}

void SnapCoveAnnotationPropertyPanel::snapCoveApplyColorButton(QPushButton* button,
                                                               const QColor& color) const
{
    if (!button)
    {
        return;
    }
    button->setProperty("snapCoveColorValue", color);
    const QColor border = color.lightness() > 200 ? snapCoveTheme_.border : color.darker(115);
    button->setIcon(snapCoveSwatchSquareIcon(color, border, 16, color.alpha() < 255));
    button->setIconSize(QSize(16, 16));
    if (!snapCoveCompact_)
    {
        button->setText(color.name(QColor::HexArgb).toUpper());
    }
    button->setToolTip(color.name(QColor::HexArgb).toUpper());
}

QWidget* SnapCoveAnnotationPropertyPanel::snapCoveCreateFontRow()
{
    auto* row = new QWidget(this);
    auto* layout = new QHBoxLayout(row);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(4);

    snapCoveFontFamily_ = new SnapCovePopupFontComboBox(row);
    static_cast<SnapCovePopupFontComboBox*>(snapCoveFontFamily_)->setPopupVisibleRows(8);
    snapCoveFontFamily_->setEditable(false);
    snapCoveFontFamily_->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    snapCoveFontFamily_->setMinimumContentsLength(12);
    if (snapCoveCompact_)
    {
        snapCoveFontFamily_->setFixedSize(176, 20);
    }
    layout->addWidget(snapCoveFontFamily_, snapCoveCompact_ ? 0 : 1);

    snapCoveFontSize_ = new QSpinBox(row);
    snapCoveFontSize_->setRange(8, 160);
    if (snapCoveCompact_)
    {
        snapCoveFontSize_->setObjectName(QStringLiteral("snapCoveCompactValue"));
        snapCoveFontSize_->setButtonSymbols(QAbstractSpinBox::NoButtons);
        snapCoveFontSize_->setAlignment(Qt::AlignCenter);
        snapCoveFontSize_->setFixedSize(34, 18);
    }
    layout->addWidget(snapCoveFontSize_);

    snapCoveBold_ = new QToolButton(row);
    snapCoveBold_->setText(QStringLiteral("B"));
    snapCoveBold_->setCheckable(true);
    QFont boldFont = snapCoveBold_->font();
    boldFont.setBold(true);
    snapCoveBold_->setFont(boldFont);
    snapCoveBold_->setFixedWidth(snapCoveCompact_ ? 20 : 26);
    layout->addWidget(snapCoveBold_);

    snapCoveItalic_ = new QToolButton(row);
    snapCoveItalic_->setText(QStringLiteral("I"));
    snapCoveItalic_->setCheckable(true);
    QFont italicFont = snapCoveItalic_->font();
    italicFont.setItalic(true);
    snapCoveItalic_->setFont(italicFont);
    snapCoveItalic_->setFixedWidth(snapCoveCompact_ ? 20 : 26);
    layout->addWidget(snapCoveItalic_);
    if (snapCoveCompact_)
    {
        for (QToolButton* button : {snapCoveBold_, snapCoveItalic_})
        {
            button->setObjectName(QStringLiteral("snapCoveCompactButton"));
            button->setFixedHeight(20);
            button->setCursor(Qt::PointingHandCursor);
        }
    }

    connect(snapCoveFontFamily_, &QFontComboBox::currentFontChanged, this,
            [this](const QFont& font)
            {
                if (snapCoveUpdating_)
                {
                    return;
                }
                snapCoveStyle_.fontFamily = font.family();
                snapCoveFontFamily_->setToolTip(font.family());
                snapCoveEmitStyle();
            });
    connect(snapCoveFontSize_, &QSpinBox::valueChanged, this,
            [this](int value)
            {
                if (snapCoveUpdating_)
                {
                    return;
                }
                snapCoveStyle_.fontSize = value;
                snapCoveEmitStyle();
            });
    connect(snapCoveBold_, &QToolButton::toggled, this,
            [this](bool checked)
            {
                if (snapCoveUpdating_)
                {
                    return;
                }
                snapCoveStyle_.bold = checked;
                snapCoveEmitStyle();
            });
    connect(snapCoveItalic_, &QToolButton::toggled, this,
            [this](bool checked)
            {
                if (snapCoveUpdating_)
                {
                    return;
                }
                snapCoveStyle_.italic = checked;
                snapCoveEmitStyle();
            });
    return row;
}

QWidget* SnapCoveAnnotationPropertyPanel::snapCoveCreateStrokeStyleRow()
{
    auto* row = new QWidget(this);
    auto* layout = new QHBoxLayout(row);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);
    layout->setAlignment(Qt::AlignLeft | Qt::AlignVCenter);

    auto* combo = new SnapCovePopupComboBox(row);
    combo->setPopupVisibleRows(5);
    combo->setObjectName(QStringLiteral("snapCoveStrokeStyleCombo"));
    combo->setCursor(Qt::PointingHandCursor);
    combo->setIconSize(snapCoveCompact_ ? QSize(16, 16) : QSize(18, 18));
    combo->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    combo->setMinimumContentsLength(snapCoveCompact_ ? 4 : 6);
    for (int style : snapCoveStrokeStyleValues())
    {
        combo->addItem(snapCoveStrokeStyleIcon(style, snapCoveSoftIconColor(snapCoveTheme_),
                                               snapCoveCompact_ ? 16 : 18),
                       snapCoveStrokeStyleText(style), style);
    }
    combo->setToolTip(
        snapCoveText(QStringLiteral("annotation.property.strokeStyle"), QStringLiteral("线型")));
    if (snapCoveCompact_)
    {
        combo->setFixedWidth(122);
    }
    else
    {
        combo->setMinimumWidth(150);
    }
    connect(combo, &QComboBox::currentIndexChanged, this,
            [this, combo](int index)
            {
                if (snapCoveUpdating_ || index < 0)
                {
                    return;
                }
                snapCoveStyle_.strokeStyle = combo->itemData(index).toInt();
                snapCoveUpdateControls(snapCoveStyle_);
                snapCoveEmitStyle();
            });
    layout->addWidget(combo, 1);
    snapCoveStrokeStyleCombo_ = combo;
    return row;
}

QWidget* SnapCoveAnnotationPropertyPanel::snapCoveCreateOutlineRow()
{
    auto* row = new QWidget(this);
    auto* layout = new QHBoxLayout(row);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(4);

    snapCoveOutlineWidth_ = new QSpinBox(row);
    snapCoveOutlineWidth_->setRange(0, 20);
    snapCoveOutlineWidth_->setSuffix(QStringLiteral(" px"));
    if (snapCoveCompact_)
    {
        snapCoveOutlineWidth_->setObjectName(QStringLiteral("snapCoveCompactValue"));
        snapCoveOutlineWidth_->setButtonSymbols(QAbstractSpinBox::NoButtons);
        snapCoveOutlineWidth_->setAlignment(Qt::AlignCenter);
        snapCoveOutlineWidth_->setFixedSize(38, 18);
    }
    layout->addWidget(snapCoveOutlineWidth_, snapCoveCompact_ ? 0 : 1);

    snapCoveOutlineColor_ = snapCoveCreateColorButton(
        QStringLiteral("annotation.property.outlineColor"), snapCoveStyle_.textOutlineColor);
    if (snapCoveCompact_)
    {
        snapCoveOutlineColor_->setFixedSize(22, 18);
    }
    layout->addWidget(snapCoveOutlineColor_, snapCoveCompact_ ? 0 : 1);

    connect(snapCoveOutlineWidth_, &QSpinBox::valueChanged, this,
            [this](int value)
            {
                if (snapCoveUpdating_)
                {
                    return;
                }
                snapCoveStyle_.textOutlineWidth = value;
                snapCoveEmitStyle();
            });
    return row;
}

QWidget* SnapCoveAnnotationPropertyPanel::snapCoveCreateArrowRow()
{
    auto* row = new QWidget(this);
    auto* layout = new QHBoxLayout(row);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(6);
    layout->setAlignment(Qt::AlignLeft | Qt::AlignVCenter);

    auto* label =
        new QLabel(snapCoveCompact_ ? snapCoveText(QStringLiteral("annotation.property.arrow"),
                                                   QStringLiteral("箭头"))
                                    : snapCoveText(QStringLiteral("annotation.property.arrowStyle"),
                                                   QStringLiteral("箭头样式")),
                   row);
    label->setObjectName(QStringLiteral("snapCoveCompactLabel"));
    layout->addWidget(label);

    auto* combo = new SnapCovePopupComboBox(row);
    combo->setPopupVisibleRows(9);
    combo->setObjectName(QStringLiteral("snapCoveArrowStyleCombo"));
    combo->setCursor(Qt::PointingHandCursor);
    combo->setIconSize(snapCoveCompact_ ? QSize(16, 16) : QSize(18, 18));
    combo->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    combo->setMinimumContentsLength(snapCoveCompact_ ? 4 : 6);
    for (int preset : snapCoveArrowPresetValues())
    {
        combo->addItem(snapCoveArrowPresetIcon(preset, snapCoveSoftIconColor(snapCoveTheme_),
                                               snapCoveCompact_ ? 16 : 18),
                       snapCoveArrowPresetText(preset), preset);
    }
    if (snapCoveCompact_)
    {
        combo->setFixedWidth(108);
    }
    else
    {
        combo->setMinimumWidth(150);
    }
    combo->setToolTip(
        snapCoveText(QStringLiteral("annotation.property.arrowStyle"), QStringLiteral("箭头样式")));
    connect(combo, &QComboBox::currentIndexChanged, this,
            [this, combo](int index)
            {
                if (snapCoveUpdating_ || index < 0)
                {
                    return;
                }
                const int preset = combo->itemData(index).toInt();
                snapCoveApplyArrowPreset(snapCoveStyle_, preset);
                snapCoveUpdateControls(snapCoveStyle_);
                snapCoveEmitStyle();
            });
    layout->addWidget(combo, 1);
    snapCoveArrowStyleCombo_ = combo;
    return row;
}

QString SnapCoveAnnotationPropertyPanel::snapCoveStrokeStyleText(int style) const
{
    switch (style)
    {
    case SnapCoveAnnotationStrokeDotted:
        return snapCoveText(QStringLiteral("annotation.property.strokeStyleDotted"),
                            QStringLiteral("点线"));
    case SnapCoveAnnotationStrokeDashed:
        return snapCoveText(QStringLiteral("annotation.property.strokeStyleDashed"),
                            QStringLiteral("虚线"));
    case SnapCoveAnnotationStrokeDashDot:
        return snapCoveText(QStringLiteral("annotation.property.strokeStyleDashDot"),
                            QStringLiteral("间隔线"));
    case SnapCoveAnnotationStrokeWavy:
        return snapCoveText(QStringLiteral("annotation.property.strokeStyleWavy"),
                            QStringLiteral("波浪线"));
    default:
        return snapCoveText(QStringLiteral("annotation.property.strokeStyleSolid"),
                            QStringLiteral("实线"));
    }
}

QString SnapCoveAnnotationPropertyPanel::snapCoveArrowPresetText(int preset) const
{
    switch (preset)
    {
    case SnapCoveArrowPresetNone:
        return snapCoveText(QStringLiteral("annotation.property.arrowNone"),
                            QStringLiteral("无箭头"));
    case SnapCoveArrowPresetTapered:
        return snapCoveText(QStringLiteral("annotation.property.arrowStyleTapered"),
                            QStringLiteral("单向渐宽"));
    case SnapCoveArrowPresetHollow:
        return snapCoveText(QStringLiteral("annotation.property.arrowStyleHollow"),
                            QStringLiteral("单向空心"));
    case SnapCoveArrowPresetRounded:
        return snapCoveText(QStringLiteral("annotation.property.arrowStyleRounded"),
                            QStringLiteral("单向圆头"));
    case SnapCoveArrowPresetDoubleTapered:
        return snapCoveText(QStringLiteral("annotation.property.arrowStyleDoubleTapered"),
                            QStringLiteral("双向渐宽"));
    case SnapCoveArrowPresetDoubleTriangle:
        return snapCoveText(QStringLiteral("annotation.property.arrowStyleDoubleTriangle"),
                            QStringLiteral("双向实心"));
    case SnapCoveArrowPresetDoubleBar:
        return snapCoveText(QStringLiteral("annotation.property.arrowStyleDoubleBar"),
                            QStringLiteral("双向端线"));
    case SnapCoveArrowPresetDimension:
        return snapCoveText(QStringLiteral("annotation.property.arrowStyleDimension"),
                            QStringLiteral("尺寸线"));
    default:
        return snapCoveText(QStringLiteral("annotation.property.arrowStyleTriangle"),
                            QStringLiteral("单向实心"));
    }
}

void SnapCoveAnnotationPropertyPanel::snapCoveAddRow(quint32 capability, const QString& labelKey,
                                                     QWidget* field)
{
    if (snapCoveCompact_)
    {
        const quint32 compactOwned =
            SnapCoveAnnotationStyleStrokeColor | SnapCoveAnnotationStyleFillColor |
            SnapCoveAnnotationStyleStrokeWidth | SnapCoveAnnotationStyleOpacity |
            SnapCoveAnnotationStyleMagnifier | SnapCoveAnnotationStyleMosaicBlock |
            SnapCoveAnnotationStyleBlurRadius;
        if ((capability & compactOwned) != 0 || snapCoveCompactRow(capability))
        {
            if (field)
            {
                if (!field->parentWidget())
                {
                    field->setParent(this);
                }
                field->setVisible(false);
            }
            return;
        }

        auto* wrapper = new QWidget(this);
        auto* layout = new QHBoxLayout(wrapper);
        layout->setContentsMargins(0, 0, 0, 0);
        layout->setSpacing(5);
        layout->setAlignment(Qt::AlignLeft | Qt::AlignVCenter);
        const quint32 compactLabelFree =
            SnapCoveAnnotationStyleFont | SnapCoveAnnotationStyleTextOutline |
            SnapCoveAnnotationStyleArrowHeads | SnapCoveAnnotationStyleNumberShape;
        if (!labelKey.isEmpty() && (capability & compactLabelFree) == 0)
        {
            auto* label = new QLabel(snapCoveText(labelKey, labelKey), wrapper);
            label->setObjectName(QStringLiteral("snapCoveCompactLabel"));
            layout->addWidget(label);
        }
        layout->addWidget(field);
        if (snapCoveCompactBar_)
        {
            if (auto* barLayout = qobject_cast<QHBoxLayout*>(snapCoveCompactBar_->layout()))
            {
                barLayout->addWidget(wrapper);
            }
        }
        else
        {
            snapCoveCompactLayout_->addWidget(wrapper);
        }
        snapCoveCompactRows_.append(SnapCoveCompactRowInfo{capability, wrapper, nullptr});
        return;
    }
    const int row = snapCoveForm_->rowCount();
    auto* label =
        new QLabel(labelKey.isEmpty() ? QString() : snapCoveText(labelKey, labelKey), this);
    snapCoveForm_->addRow(label, field);
    snapCoveRows_.append(qMakePair(capability, row));
}

QWidget* SnapCoveAnnotationPropertyPanel::snapCoveCompactRow(quint32 capability)
{
    for (const SnapCoveCompactRowInfo& row : snapCoveCompactRows_)
    {
        if (row.capability == capability)
        {
            return row.row;
        }
    }
    return nullptr;
}

QWidget* SnapCoveAnnotationPropertyPanel::snapCoveBuildCompactBar()
{
    auto* bar = new QWidget(this);
    bar->setObjectName(QStringLiteral("snapCoveCompactBar"));
    bar->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Preferred);
    snapCoveCompactBar_ = bar;
    auto* layout = new QHBoxLayout(bar);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(4);
    layout->setAlignment(Qt::AlignLeft | Qt::AlignVCenter);

    auto divider = [bar, layout]() -> QFrame*
    {
        auto* line = new QFrame(bar);
        line->setObjectName(QStringLiteral("snapCoveDivider"));
        line->setFrameShape(QFrame::NoFrame);
        line->setFixedWidth(1);
        line->setFixedHeight(18);
        layout->addWidget(line);
        return line;
    };

    auto addRow = [this, layout, &divider](quint32 capability, QWidget* row, bool withDivider)
    {
        QWidget* dividerWidget = nullptr;
        if (withDivider && layout->count() > 0)
        {
            dividerWidget = divider();
        }
        layout->addWidget(row);
        snapCoveCompactRows_.append(SnapCoveCompactRowInfo{capability, row, dividerWidget});
    };

    snapCoveCompactStrokeStyleRow_ = snapCoveCreateStrokeStyleRow();
    addRow(SnapCoveAnnotationStyleStrokeStyle, snapCoveCompactStrokeStyleRow_, false);

    snapCoveCompactShapeDivider_ = divider();
    auto* shapeRow = new QWidget(bar);
    auto* shapeLayout = new QHBoxLayout(shapeRow);
    shapeLayout->setContentsMargins(0, 0, 0, 0);
    shapeLayout->setSpacing(2);
    shapeLayout->setAlignment(Qt::AlignVCenter);
    snapCoveCompactShapeRow_ = shapeRow;
    layout->addWidget(shapeRow);

    auto* fillRow = new QWidget(bar);
    auto* fillLayout = new QHBoxLayout(fillRow);
    fillLayout->setContentsMargins(0, 0, 0, 0);
    fillLayout->setSpacing(4);
    fillLayout->setAlignment(Qt::AlignVCenter);
    snapCoveCompactFillToggle_ = new QToolButton(fillRow);
    snapCoveCompactFillToggle_->setObjectName(QStringLiteral("snapCoveCompactButton"));
    snapCoveCompactFillToggle_->setCheckable(true);
    snapCoveCompactFillToggle_->setCursor(Qt::PointingHandCursor);
    snapCoveCompactFillToggle_->setFixedSize(24, 24);
    snapCoveCompactFillToggle_->setIconSize(QSize(18, 18));
    snapCoveCompactFillToggle_->setToolTip(
        snapCoveText(QStringLiteral("annotation.property.fillEnabled"), QStringLiteral("填充")));
    fillLayout->addWidget(snapCoveCompactFillToggle_);
    auto* fillLabel = new QLabel(
        snapCoveText(QStringLiteral("annotation.property.fill"), QStringLiteral("填充")), fillRow);
    fillLabel->setObjectName(QStringLiteral("snapCoveCompactLabel"));
    fillLayout->addWidget(fillLabel);
    snapCoveCompactFillRow_ = fillRow;
    addRow(SnapCoveAnnotationStyleFillColor, fillRow, true);
    connect(snapCoveCompactFillToggle_, &QToolButton::toggled, this,
            [this](bool checked)
            {
                if (snapCoveUpdating_)
                {
                    return;
                }
                snapCoveStyle_.fillEnabled = checked;
                snapCoveDeriveFillFromStroke(snapCoveStyle_.strokeColor);
                snapCoveApplyCompactColor(snapCoveStyle_.strokeColor);
                snapCoveApplyColorButton(snapCoveFillColor_, snapCoveStyle_.fillColor);
                snapCoveEmitStyle();
            });

    auto* widthRow = new QWidget(bar);
    auto* widthLayout = new QHBoxLayout(widthRow);
    widthLayout->setContentsMargins(0, 0, 0, 0);
    widthLayout->setSpacing(4);
    widthLayout->setAlignment(Qt::AlignVCenter);

    auto* widthIcon = new QLabel(widthRow);
    widthIcon->setPixmap(snapCoveAnnotationIcon(QStringLiteral("thickness"),
                                                snapCoveSoftIconColor(snapCoveTheme_), 16)
                             .pixmap(16, 16));
    widthIcon->setFixedSize(16, 16);
    widthIcon->setScaledContents(true);
    widthIcon->setToolTip(
        snapCoveText(QStringLiteral("annotation.property.width"), QStringLiteral("线条粗细")));
    widthLayout->addWidget(widthIcon);
    snapCoveCompactWidthIcon_ = widthIcon;

    snapCoveCompactWidthSpin_ = new QSpinBox(widthRow);
    snapCoveCompactWidthSpin_->setObjectName(QStringLiteral("snapCoveCompactValue"));
    snapCoveCompactWidthSpin_->setRange(1, 80);
    snapCoveCompactWidthSpin_->setSuffix(QStringLiteral(" px"));
    snapCoveCompactWidthSpin_->setButtonSymbols(QAbstractSpinBox::NoButtons);
    snapCoveCompactWidthSpin_->setFixedSize(56, 24);
    snapCoveCompactWidthSpin_->setAlignment(Qt::AlignCenter);
    snapCoveCompactWidthSpin_->setToolTip(
        snapCoveText(QStringLiteral("annotation.property.width"), QStringLiteral("线条粗细")));
    widthLayout->addWidget(snapCoveCompactWidthSpin_);
    connect(snapCoveCompactWidthSpin_, &QSpinBox::valueChanged, this,
            [this](int value)
            {
                if (snapCoveUpdating_)
                {
                    return;
                }
                snapCoveStyle_.strokeWidth = value;
                snapCoveEmitStyle();
            });
    snapCoveCompactWidthRow_ = widthRow;
    addRow(SnapCoveAnnotationStyleStrokeWidth, widthRow, true);

    auto* cornerRow = new QWidget(bar);
    auto* cornerLayout = new QHBoxLayout(cornerRow);
    cornerLayout->setContentsMargins(0, 0, 0, 0);
    cornerLayout->setSpacing(4);
    cornerLayout->setAlignment(Qt::AlignVCenter);

    snapCoveCompactCornerRadiusButton_ = new QToolButton(cornerRow);
    snapCoveCompactCornerRadiusButton_->setObjectName(QStringLiteral("snapCoveCompactButton"));
    snapCoveCompactCornerRadiusButton_->setCursor(Qt::ArrowCursor);
    snapCoveCompactCornerRadiusButton_->setFixedSize(24, 24);
    snapCoveCompactCornerRadiusButton_->setIconSize(QSize(18, 18));
    snapCoveCompactCornerRadiusButton_->setToolTip(
        snapCoveText(QStringLiteral("annotation.property.cornerRadius"), QStringLiteral("圆角")));
    cornerLayout->addWidget(snapCoveCompactCornerRadiusButton_);

    snapCoveCompactCornerRadiusSpin_ = new QSpinBox(cornerRow);
    snapCoveCompactCornerRadiusSpin_->setObjectName(QStringLiteral("snapCoveCompactValue"));
    snapCoveCompactCornerRadiusSpin_->setRange(0, 200);
    snapCoveCompactCornerRadiusSpin_->setButtonSymbols(QAbstractSpinBox::NoButtons);
    snapCoveCompactCornerRadiusSpin_->setFixedSize(40, 24);
    snapCoveCompactCornerRadiusSpin_->setAlignment(Qt::AlignCenter);
    snapCoveCompactCornerRadiusSpin_->setToolTip(snapCoveText(
        QStringLiteral("annotation.property.cornerRadius"), QStringLiteral("圆角半径")));
    cornerLayout->addWidget(snapCoveCompactCornerRadiusSpin_);
    connect(snapCoveCompactCornerRadiusSpin_, &QSpinBox::valueChanged, this,
            [this](int value)
            {
                if (snapCoveUpdating_)
                {
                    return;
                }
                snapCoveStyle_.cornerRadius = value;
                snapCoveEmitStyle();
            });
    snapCoveCompactCornerRadiusRow_ = cornerRow;
    addRow(SnapCoveAnnotationStyleCornerRadius, cornerRow, true);

    QWidget* arrowRow = snapCoveCreateArrowRow();
    addRow(SnapCoveAnnotationStyleArrowHeads, arrowRow, true);

    snapCoveCompactMagnifierRow_ = snapCoveBuildMagnifierRow();
    addRow(SnapCoveAnnotationStyleMagnifier, snapCoveCompactMagnifierRow_, true);

    auto* opacityRow = new QWidget(bar);
    auto* opacityLayout = new QHBoxLayout(opacityRow);
    opacityLayout->setContentsMargins(0, 0, 0, 0);
    opacityLayout->setSpacing(4);
    opacityLayout->setAlignment(Qt::AlignVCenter);
    snapCoveCompactOpacityIcon_ = new QLabel(opacityRow);
    snapCoveCompactOpacityIcon_->setPixmap(
        snapCoveAnnotationIcon(QStringLiteral("contrast"), snapCoveSoftIconColor(snapCoveTheme_),
                               18)
            .pixmap(18, 18));
    snapCoveCompactOpacityIcon_->setFixedSize(18, 18);
    snapCoveCompactOpacityIcon_->setScaledContents(true);
    snapCoveCompactOpacityIcon_->setAlignment(Qt::AlignCenter);
    opacityLayout->addWidget(snapCoveCompactOpacityIcon_);
    snapCoveCompactOpacitySpin_ = new QSpinBox(opacityRow);
    snapCoveCompactOpacitySpin_->setObjectName(QStringLiteral("snapCoveCompactValue"));
    snapCoveCompactOpacitySpin_->setRange(10, 100);
    snapCoveCompactOpacitySpin_->setSuffix(QStringLiteral("%"));
    snapCoveCompactOpacitySpin_->setButtonSymbols(QAbstractSpinBox::NoButtons);
    snapCoveCompactOpacitySpin_->setFixedSize(44, 24);
    snapCoveCompactOpacitySpin_->setAlignment(Qt::AlignCenter);
    snapCoveCompactOpacitySpin_->setToolTip(
        snapCoveText(QStringLiteral("annotation.property.opacity"), QStringLiteral("不透明度")));
    opacityLayout->addWidget(snapCoveCompactOpacitySpin_);
    connect(snapCoveCompactOpacitySpin_, &QSpinBox::valueChanged, this,
            [this](int value)
            {
                if (snapCoveUpdating_)
                {
                    return;
                }
                snapCoveStyle_.opacity = value / 100.0;
                snapCoveEmitStyle();
            });
    snapCoveCompactOpacityRow_ = opacityRow;
    addRow(SnapCoveAnnotationStyleOpacity, opacityRow, true);

    snapCoveCompactColorRow_ = snapCoveBuildColorSwatchRow();
    addRow(SnapCoveAnnotationStyleStrokeColor, snapCoveCompactColorRow_, true);

    snapCoveCompactMosaicRow_ = snapCoveBuildMosaicRow();
    addRow(SnapCoveAnnotationStylePixelate, snapCoveCompactMosaicRow_, true);

    return bar;
}

QWidget* SnapCoveAnnotationPropertyPanel::snapCoveBuildColorSwatchRow()
{
    auto* row = new QWidget(this);
    auto* layout = new QHBoxLayout(row);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(4);
    layout->setAlignment(Qt::AlignLeft | Qt::AlignVCenter);

    snapCoveCompactColorCurrent_ = new QToolButton(row);
    snapCoveCompactColorCurrent_->setObjectName(QStringLiteral("snapCoveCompactSwatch"));
    snapCoveCompactColorCurrent_->setCursor(Qt::PointingHandCursor);
    snapCoveCompactColorCurrent_->setFixedSize(26, 26);
    snapCoveCompactColorCurrent_->setIconSize(QSize(22, 22));
    snapCoveCompactColorCurrent_->setToolTip(snapCoveText(
        QStringLiteral("annotation.property.chooseColor"), QStringLiteral("选择颜色")));
    layout->addWidget(snapCoveCompactColorCurrent_);
    connect(snapCoveCompactColorCurrent_, &QToolButton::clicked, this,
            [this] { snapCovePickColor(snapCoveStrokeColor_); });

    const QVector<QColor> presets = {QColor(0xe5, 0x3e, 0x2e), QColor(0xd9, 0x7a, 0x00),
                                     QColor(0xe6, 0xb8, 0x3a), QColor(0x4c, 0xaf, 0x50),
                                     QColor(0x42, 0x84, 0xf5), QColor(0x1f, 0x23, 0x28),
                                     QColor(0xff, 0xff, 0xff)};
    for (int i = 0; i < presets.size(); ++i)
    {
        const QColor& color = presets.at(i);
        auto* swatch = new QToolButton(row);
        swatch->setObjectName(QStringLiteral("snapCoveCompactSwatch"));
        swatch->setCursor(Qt::PointingHandCursor);
        swatch->setFixedSize(23, 23);
        swatch->setIconSize(QSize(20, 20));
        swatch->setProperty("snapCoveSwatchColor", color);
        swatch->setToolTip(color.name(QColor::HexRgb).toUpper());
        swatch->setIcon(snapCoveSwatchSquareIcon(
            color, color.lightness() > 200 ? snapCoveTheme_.border : color, 20, false));
        connect(swatch, &QToolButton::clicked, this,
                [this, color]
                {
                    snapCoveStyle_.strokeColor = color;
                    snapCoveDeriveFillFromStroke(color);
                    snapCoveApplyCompactColor(color);
                    snapCoveUpdateControls(snapCoveStyle_);
                    snapCoveEmitStyle();
                });
        layout->addWidget(swatch);
        snapCoveCompactColorSwatches_.append(swatch);
        snapCoveCompactSwatchColors_.append(color);
    }
    return row;
}

QWidget* SnapCoveAnnotationPropertyPanel::snapCoveBuildMosaicRow()
{
    auto* row = new QWidget(this);
    auto* layout = new QHBoxLayout(row);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(4);
    layout->setAlignment(Qt::AlignVCenter);

    auto* modeMenu = new QMenu(row);
    snapcove::snapCoveApplyRoundedMenu(modeMenu);
    modeMenu->setWindowFlag(Qt::WindowStaysOnTopHint, true);
    modeMenu->setProperty("snapCovePromotePopup", true);
    const QVector<QPair<QString, bool>> modes = {
        {snapCoveText(QStringLiteral("annotation.property.mosaic"), QStringLiteral("马赛克")),
         true},
        {snapCoveText(QStringLiteral("annotation.property.blur"), QStringLiteral("模糊")), false},
    };
    for (const auto& mode : modes)
    {
        auto* item = new QToolButton(modeMenu);
        item->setToolButtonStyle(Qt::ToolButtonIconOnly);
        item->setIcon(QIcon(snapCovePixelatePreview(mode.second)));
        item->setIconSize(QSize(58, 22));
        item->setFixedSize(70, 30);
        item->setAutoRaise(true);
        item->setCursor(Qt::PointingHandCursor);
        item->setToolTip(mode.first);
        auto* action = new QWidgetAction(modeMenu);
        action->setDefaultWidget(item);
        modeMenu->addAction(action);
        connect(item, &QToolButton::clicked, this,
                [this, modeMenu, mosaic = mode.second]
                {
                    modeMenu->close();
                    if (snapCoveUpdating_)
                    {
                        return;
                    }
                    emit pixelateModeRequested(mosaic);
                });
    }
    snapCoveCompactMosaicModeButton_ = new QToolButton(row);
    snapCoveCompactMosaicModeButton_->setObjectName(QStringLiteral("snapCoveCompactButton"));
    snapCoveCompactMosaicModeButton_->setCursor(Qt::PointingHandCursor);
    snapCoveCompactMosaicModeButton_->setFixedSize(66, 28);
    snapCoveCompactMosaicModeButton_->setToolButtonStyle(Qt::ToolButtonIconOnly);
    snapCoveCompactMosaicModeButton_->setIconSize(QSize(58, 22));
    snapCoveCompactMosaicModeButton_->setIcon(QIcon(snapCovePixelatePreview(true)));
    snapCoveCompactMosaicModeButton_->setToolTip(
        snapCoveText(QStringLiteral("annotation.property.mosaic"), QStringLiteral("马赛克")));
    snapCoveCompactMosaicModeButton_->setMenu(modeMenu);
    snapCoveCompactMosaicModeButton_->setPopupMode(QToolButton::InstantPopup);
    layout->addWidget(snapCoveCompactMosaicModeButton_);

    snapCoveCompactMosaicSpin_ = new QSpinBox(row);
    snapCoveCompactMosaicSpin_->setObjectName(QStringLiteral("snapCoveCompactValue"));
    snapCoveCompactMosaicSpin_->setRange(2, 160);
    snapCoveCompactMosaicSpin_->setSuffix(QStringLiteral(" px"));
    snapCoveCompactMosaicSpin_->setButtonSymbols(QAbstractSpinBox::NoButtons);
    snapCoveCompactMosaicSpin_->setFixedSize(56, 24);
    snapCoveCompactMosaicSpin_->setAlignment(Qt::AlignCenter);
    snapCoveCompactMosaicSpin_->setToolTip(snapCoveText(
        QStringLiteral("annotation.property.mosaicBlock"), QStringLiteral("马赛克块大小")));
    connect(snapCoveCompactMosaicSpin_, &QSpinBox::valueChanged, this,
            [this](int value)
            {
                if (snapCoveUpdating_)
                {
                    return;
                }
                if (snapCovePixelateToolId_.contains(QStringLiteral("mosaic"), Qt::CaseInsensitive))
                {
                    snapCoveStyle_.mosaicBlockSize = value;
                }
                else
                {
                    snapCoveStyle_.blurRadius = value;
                }
                snapCoveEmitStyle();
            });
    layout->addWidget(snapCoveCompactMosaicSpin_);

    return row;
}

QWidget* SnapCoveAnnotationPropertyPanel::snapCoveBuildMagnifierRow()
{
    auto* row = new QWidget(this);
    auto* layout = new QHBoxLayout(row);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(4);
    layout->setAlignment(Qt::AlignVCenter);

    snapCoveCompactMagnifierIcon_ = new QLabel(row);
    snapCoveCompactMagnifierIcon_->setPixmap(
        snapCoveAnnotationIcon(QStringLiteral("magnifier"), snapCoveSoftIconColor(snapCoveTheme_),
                               18)
            .pixmap(18, 18));
    snapCoveCompactMagnifierIcon_->setFixedSize(18, 18);
    snapCoveCompactMagnifierIcon_->setScaledContents(true);
    snapCoveCompactMagnifierIcon_->setAlignment(Qt::AlignCenter);
    snapCoveCompactMagnifierIcon_->setToolTip(snapCoveText(
        QStringLiteral("annotation.property.magnifierScale"), QStringLiteral("放大倍数")));
    layout->addWidget(snapCoveCompactMagnifierIcon_);

    snapCoveCompactMagnifierSpin_ = new QDoubleSpinBox(row);
    snapCoveCompactMagnifierSpin_->setObjectName(QStringLiteral("snapCoveCompactValue"));
    snapCoveCompactMagnifierSpin_->setRange(1.0, 8.0);
    snapCoveCompactMagnifierSpin_->setDecimals(1);
    snapCoveCompactMagnifierSpin_->setSingleStep(0.1);
    snapCoveCompactMagnifierSpin_->setSuffix(QStringLiteral("x"));
    snapCoveCompactMagnifierSpin_->setButtonSymbols(QAbstractSpinBox::NoButtons);
    snapCoveCompactMagnifierSpin_->setFixedSize(46, 24);
    snapCoveCompactMagnifierSpin_->setAlignment(Qt::AlignCenter);
    snapCoveCompactMagnifierSpin_->setToolTip(snapCoveText(
        QStringLiteral("annotation.property.magnifierScale"), QStringLiteral("放大倍数")));
    layout->addWidget(snapCoveCompactMagnifierSpin_);
    connect(snapCoveCompactMagnifierSpin_, &QDoubleSpinBox::valueChanged, this,
            [this](double value)
            {
                if (snapCoveUpdating_)
                {
                    return;
                }
                snapCoveStyle_.magnifierScale = value;
                snapCoveEmitStyle();
            });
    return row;
}

void SnapCoveAnnotationPropertyPanel::snapCoveEnsureShapeButtons()
{
    if (!snapCoveCompactShapeRow_ || !snapCoveCompactShapeButtons_.isEmpty())
    {
        return;
    }
    auto* shapeLayout = qobject_cast<QHBoxLayout*>(snapCoveCompactShapeRow_->layout());
    if (!shapeLayout)
    {
        return;
    }
    const QVector<QString> toolIds{QStringLiteral("snapcove.annotation.rect"),
                                   QStringLiteral("snapcove.annotation.ellipse")};
    for (const QString& toolId : toolIds)
    {
        const bool ellipse = toolId.contains(QStringLiteral("ellipse"));
        const QString iconName = ellipse ? QStringLiteral("ellipse") : QStringLiteral("rect");
        auto* button = new QToolButton(snapCoveCompactShapeRow_);
        button->setObjectName(QStringLiteral("snapCoveCompactButton"));
        button->setCheckable(true);
        button->setAutoExclusive(true);
        button->setCursor(Qt::PointingHandCursor);
        button->setFixedSize(24, 24);
        button->setIconSize(QSize(18, 18));
        button->setProperty("snapCoveShapeToolId", toolId);
        button->setAttribute(Qt::WA_AlwaysShowToolTips, true);
        button->setToolTip(snapCoveText(ellipse ? QStringLiteral("annotation.tool.ellipse")
                                                : QStringLiteral("annotation.tool.rect"),
                                        ellipse ? QStringLiteral("椭圆") : QStringLiteral("矩形")));
        button->setIcon(
            snapCoveAnnotationIcon(iconName, snapCoveSoftIconColor(snapCoveTheme_), 18));
        connect(button, &QToolButton::clicked, this,
                [this, toolId] { emit shapeToolRequested(toolId); });
        shapeLayout->addWidget(button);
        snapCoveCompactShapeButtons_.append(qMakePair(toolId, button));
    }
}

void SnapCoveAnnotationPropertyPanel::setShapeTools(const QString& currentToolId,
                                                    const QStringList& toolIds)
{
    snapCoveShapeToolId_ = currentToolId;
    snapCoveShapeToolIds_ = toolIds;
    if (!snapCoveCompactShapeRow_)
    {
        return;
    }
    const bool wasVisible = !snapCoveCompactShapeRow_->isHidden();
    snapCoveEnsureShapeButtons();

    bool anyAvailable = false;
    for (const auto& entry : snapCoveCompactShapeButtons_)
    {
        const bool available = toolIds.contains(entry.first);
        const bool active = available && entry.first == currentToolId;
        anyAvailable = anyAvailable || available;
        entry.second->setVisible(available);
        entry.second->setChecked(active);
        entry.second->setIcon(snapCoveAnnotationIcon(
            entry.first.contains(QStringLiteral("ellipse")) ? QStringLiteral("ellipse")
                                                            : QStringLiteral("rect"),
            active ? snapCoveTheme_.accent : snapCoveSoftIconColor(snapCoveTheme_), 18));
    }

    const bool visible = !toolIds.isEmpty() && !currentToolId.isEmpty() && anyAvailable;
    snapCoveCompactShapeRow_->setVisible(visible);
    if (snapCoveCompactShapeDivider_)
    {
        snapCoveCompactShapeDivider_->setVisible(visible);
    }
    if (visible != wasVisible)
    {
        emit compactLayoutChanged();
    }
}

void SnapCoveAnnotationPropertyPanel::snapCoveApplyCompactColor(const QColor& color)
{
    if (snapCoveCompactColorCurrent_)
    {
        snapCoveCompactColorCurrent_->setIcon(snapCoveSwatchSquareIcon(
            color, color.lightness() > 200 ? snapCoveTheme_.border : color, 22, true));
        snapCoveCompactColorCurrent_->setToolTip(color.name(QColor::HexArgb));
    }
    if (snapCoveCompactFillToggle_)
    {
        snapCoveCompactFillToggle_->setIcon(snapCoveAnnotationIcon(
            snapCoveStyle_.fillEnabled ? QStringLiteral("fillCircleOn")
                                       : QStringLiteral("fillCircle"),
            snapCoveStyle_.fillEnabled ? snapCoveTheme_.accent : snapCoveTheme_.muted, 18));
    }
}

void SnapCoveAnnotationPropertyPanel::setPixelateTool(const QString& toolId)
{
    snapCovePixelateToolId_ = toolId;
    const bool mosaic = toolId.contains(QStringLiteral("mosaic"), Qt::CaseInsensitive);
    if (snapCoveCompactMosaicModeButton_)
    {
        snapCoveCompactMosaicModeButton_->setIcon(QIcon(snapCovePixelatePreview(mosaic)));
        snapCoveCompactMosaicModeButton_->setToolTip(
            mosaic
                ? snapCoveText(QStringLiteral("annotation.property.mosaic"),
                               QStringLiteral("马赛克"))
                : snapCoveText(QStringLiteral("annotation.property.blur"), QStringLiteral("模糊")));
    }
    if (snapCoveCompactMosaicSpin_)
    {
        snapCoveCompactMosaicSpin_->setToolTip(
            mosaic ? snapCoveText(QStringLiteral("annotation.property.mosaicBlock"),
                                  QStringLiteral("马赛克块大小"))
                   : snapCoveText(QStringLiteral("annotation.property.blurRadius"),
                                  QStringLiteral("模糊半径")));
        snapCoveUpdating_ = true;
        if (mosaic)
        {
            snapCoveCompactMosaicSpin_->setRange(2, 160);
            snapCoveCompactMosaicSpin_->setValue(
                std::clamp(snapCoveStyle_.mosaicBlockSize, 2, 160));
        }
        else
        {
            snapCoveCompactMosaicSpin_->setRange(1, 60);
            snapCoveCompactMosaicSpin_->setValue(std::clamp(snapCoveStyle_.blurRadius, 1, 60));
        }
        snapCoveUpdating_ = false;
    }
}

void SnapCoveAnnotationPropertyPanel::snapCoveDeriveFillFromStroke(const QColor& color)
{
    if (!snapCoveStyle_.fillEnabled)
    {
        return;
    }
    QColor fill = color;
    fill.setAlpha(48);
    snapCoveStyle_.fillColor = fill;
}

void SnapCoveAnnotationPropertyPanel::snapCoveUpdateRowVisibility(quint32 capabilities)
{
    if (snapCoveCompact_)
    {
        bool anyVisible = snapCoveCompactShapeRow_ && !snapCoveCompactShapeRow_->isHidden();
        bool seenVisible = anyVisible;
        for (const SnapCoveCompactRowInfo& info : snapCoveCompactRows_)
        {
            const bool visible = info.capability == 0 || (capabilities & info.capability) != 0;
            if (info.row)
            {
                info.row->setVisible(visible);
            }
            if (info.divider)
            {
                info.divider->setVisible(visible && seenVisible);
            }
            if (visible)
            {
                seenVisible = true;
                anyVisible = true;
            }
        }
        if (snapCoveCompactBar_)
        {
            snapCoveCompactBar_->setVisible(anyVisible);
        }
        emit compactLayoutChanged();
        return;
    }
    for (const auto& row : snapCoveRows_)
    {
        const bool visible = row.first != 0 && (capabilities & row.first) == row.first;
        snapCoveForm_->setRowVisible(row.second, visible);
    }
}

void SnapCoveAnnotationPropertyPanel::snapCoveUpdateControls(const SnapCoveAnnotationStyle& style)
{
    snapCoveUpdating_ = true;

    if (snapCoveCompactWidthSpin_)
    {
        snapCoveCompactWidthSpin_->setValue(std::clamp(int(std::lround(style.strokeWidth)), 1, 80));
    }
    if (snapCoveCompactCornerRadiusSpin_)
    {
        snapCoveCompactCornerRadiusSpin_->setValue(
            std::clamp(int(std::lround(style.cornerRadius)), 0, 200));
    }
    if (snapCoveCompactFillToggle_)
    {
        snapCoveCompactFillToggle_->setChecked(style.fillEnabled);
    }
    if (snapCoveCompactOpacitySpin_)
    {
        snapCoveCompactOpacitySpin_->setValue(
            std::clamp(int(std::lround(style.opacity * 100.0)), 10, 100));
    }
    if (snapCoveCompactMosaicSpin_)
    {
        if (snapCovePixelateToolId_.contains(QStringLiteral("mosaic"), Qt::CaseInsensitive))
        {
            snapCoveCompactMosaicSpin_->setValue(std::clamp(style.mosaicBlockSize, 2, 160));
        }
        else
        {
            snapCoveCompactMosaicSpin_->setValue(std::clamp(style.blurRadius, 1, 60));
        }
    }
    if (snapCoveCompactMagnifierSpin_)
    {
        snapCoveCompactMagnifierSpin_->setValue(std::clamp<qreal>(style.magnifierScale, 1.0, 8.0));
    }
    if (snapCoveCompact_)
    {
        snapCoveApplyCompactColor(style.strokeColor);
    }

    snapCoveApplyColorButton(snapCoveStrokeColor_, style.strokeColor);
    snapCoveApplyColorButton(snapCoveFillColor_, style.fillColor);
    snapCoveApplyColorButton(snapCoveOutlineColor_, style.textOutlineColor);
    snapCoveFillEnabled_->setChecked(style.fillEnabled);
    snapCoveWidth_->setValue(std::clamp(int(std::lround(style.strokeWidth)), 1, 80));
    if (snapCoveCornerRadius_)
    {
        snapCoveCornerRadius_->setValue(std::clamp(int(std::lround(style.cornerRadius)), 0, 200));
    }
    snapCoveOpacity_->setValue(std::clamp(int(std::lround(style.opacity * 100.0)), 10, 100));
    snapCoveFontFamily_->setCurrentFont(QFont(style.fontFamily));
    snapCoveFontFamily_->setToolTip(style.fontFamily);
    snapCoveFontSize_->setValue(std::clamp(style.fontSize, 8, 160));
    snapCoveBold_->setChecked(style.bold);
    snapCoveItalic_->setChecked(style.italic);
    snapCoveOutlineWidth_->setValue(std::clamp(int(std::lround(style.textOutlineWidth)), 0, 20));
    snapCoveMosaicBlock_->setValue(std::clamp(style.mosaicBlockSize, 2, 160));
    snapCoveBlurRadius_->setValue(std::clamp(style.blurRadius, 1, 60));
    if (snapCoveMagnifierScale_)
    {
        snapCoveMagnifierScale_->setValue(std::clamp<qreal>(style.magnifierScale, 1.0, 8.0));
    }
    snapCoveNumberSquare_->setChecked(style.numberSquare);
    snapCoveUpdateStrokeStyleControls();

    snapCoveUpdating_ = false;
}

void SnapCoveAnnotationPropertyPanel::setContext(const SnapCoveAnnotationStyle& style,
                                                 quint32 capabilities, bool hasSelection)
{
    snapCoveStyle_ = style;
    snapCoveCapabilities_ = capabilities;
    snapCoveUpdateControls(style);
    snapCoveUpdateRowVisibility(capabilities);

    const bool numberTool = (capabilities & SnapCoveAnnotationStyleNumberShape) != 0;
    const QString widthTooltip =
        numberTool
            ? QStringLiteral("序号尺寸 (px)")
            : snapCoveText(QStringLiteral("annotation.property.width"), QStringLiteral("线条粗细"));
    if (snapCoveWidth_)
    {
        snapCoveWidth_->setToolTip(widthTooltip);
    }
    if (snapCoveCompactWidthSpin_)
    {
        snapCoveCompactWidthSpin_->setToolTip(widthTooltip);
    }

    if (!snapCoveCompact_)
    {
        snapCoveContextLabel_->setText(
            hasSelection ? snapCoveText(QStringLiteral("annotation.property.selection"),
                                        QStringLiteral("已选中标注：修改实时生效"))
                         : snapCoveText(QStringLiteral("annotation.property.toolStyle"),
                                        QStringLiteral("当前工具默认样式")));
    }
    const bool hasAnyControl = capabilities != 0;
    setEnabled(hasAnyControl);
}

void SnapCoveAnnotationPropertyPanel::snapCoveUpdateStrokeStyleControls()
{
    const QColor iconColor = snapCoveSoftIconColor(snapCoveTheme_);
    const QColor activeColor = snapCoveTheme_.accent;
    if (snapCoveStrokeStyleCombo_)
    {
        const QSignalBlocker blocker(snapCoveStrokeStyleCombo_);
        const int currentIndex = snapCoveStrokeStyleCombo_->findData(snapCoveStyle_.strokeStyle);
        if (currentIndex >= 0)
        {
            snapCoveStrokeStyleCombo_->setCurrentIndex(currentIndex);
        }
        for (int index = 0; index < snapCoveStrokeStyleCombo_->count(); ++index)
        {
            const int style = snapCoveStrokeStyleCombo_->itemData(index).toInt();
            snapCoveStrokeStyleCombo_->setItemIcon(
                index, snapCoveStrokeStyleIcon(
                           style, style == snapCoveStyle_.strokeStyle ? activeColor : iconColor,
                           snapCoveCompact_ ? 16 : 18));
        }
        snapCoveStrokeStyleCombo_->setToolTip(QStringLiteral("%1: %2").arg(
            snapCoveText(QStringLiteral("annotation.property.strokeStyle"), QStringLiteral("线型")),
            snapCoveStrokeStyleText(snapCoveStyle_.strokeStyle)));
    }

    if (snapCoveArrowStyleCombo_)
    {
        const QSignalBlocker blocker(snapCoveArrowStyleCombo_);
        const int shownPreset = snapCoveArrowPresetFromStyle(snapCoveStyle_);
        const int currentIndex = snapCoveArrowStyleCombo_->findData(shownPreset);
        if (currentIndex >= 0)
        {
            snapCoveArrowStyleCombo_->setCurrentIndex(currentIndex);
        }
        for (int index = 0; index < snapCoveArrowStyleCombo_->count(); ++index)
        {
            const int preset = snapCoveArrowStyleCombo_->itemData(index).toInt();
            snapCoveArrowStyleCombo_->setItemIcon(
                index,
                snapCoveArrowPresetIcon(preset, preset == shownPreset ? activeColor : iconColor,
                                        snapCoveCompact_ ? 16 : 18));
        }
        snapCoveArrowStyleCombo_->setToolTip(QStringLiteral("%1: %2").arg(
            snapCoveText(QStringLiteral("annotation.property.arrowStyle"),
                         QStringLiteral("箭头样式")),
            snapCoveArrowPresetText(shownPreset)));
    }

    if (snapCoveCompactCornerRadiusButton_)
    {
        snapCoveCompactCornerRadiusButton_->setIcon(
            snapCoveAnnotationIcon(QStringLiteral("cornerRadius"), iconColor, 18));
    }
}

void SnapCoveAnnotationPropertyPanel::snapCoveEmitStyle()
{
    emit styleEdited(snapCoveStyle_);
}

void SnapCoveAnnotationPropertyPanel::snapCovePickColor(QPushButton* button)
{
    if (!button || snapCoveUpdating_)
    {
        return;
    }
    QColor current = button->property("snapCoveColorValue").value<QColor>();
    if (!current.isValid())
    {
        current = QColor(button->text());
    }
    const QColor color = QColorDialog::getColor(
        current.isValid() ? current : QColor(Qt::red), window(),
        snapCoveText(QStringLiteral("annotation.property.chooseColor"), QStringLiteral("选择颜色")),
        QColorDialog::ShowAlphaChannel);
    if (!color.isValid())
    {
        return;
    }

    if (button == snapCoveStrokeColor_)
    {
        snapCoveStyle_.strokeColor = color;
    }
    else if (button == snapCoveFillColor_)
    {
        snapCoveStyle_.fillColor = color;
    }
    else if (button == snapCoveOutlineColor_)
    {
        snapCoveStyle_.textOutlineColor = color;
    }
    snapCoveUpdateControls(snapCoveStyle_);
    snapCoveEmitStyle();
}

}
