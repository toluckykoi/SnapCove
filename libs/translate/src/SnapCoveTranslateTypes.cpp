// @Author      ：幸运锦鲤
// @Time        : 2026-12-20
// @version     : C++
// @Update time : 2026-12-23
// @Description : 翻译提供方、类型与语言定义实现

#include <snapcove/SnapCoveTranslateTypes.h>

#include <QColor>
#include <QFont>
#include <QFontMetricsF>
#include <QLinearGradient>
#include <QPainter>
#include <QPainterPath>
#include <QTextLayout>
#include <QTextOption>

#include <algorithm>
#include <cmath>

namespace snapcove
{

namespace
{

struct SnapCoveLanguageMapping
{
    const char* code;
    const char* labelKey;
    const char* youdao;
    const char* baidu;
};

const SnapCoveLanguageMapping snapCoveLanguageMappings[] = {
    {"auto", "translate.language.auto", "auto", "auto"},
    {"zh-CN", "translate.language.zhCn", "zh-CHS", "zh"},
    {"zh-TW", "translate.language.zhTw", "zh-CHT", "cht"},
    {"en", "translate.language.en", "en", "en"},
    {"ja", "translate.language.ja", "ja", "jp"},
    {"ko", "translate.language.ko", "ko", "kor"},
    {"fr", "translate.language.fr", "fr", "fra"},
    {"de", "translate.language.de", "de", "de"},
    {"es", "translate.language.es", "es", "spa"},
    {"ru", "translate.language.ru", "ru", "ru"},
    {"pt", "translate.language.pt", "pt", "pt"},
    {"it", "translate.language.it", "it", "it"},
    {"ar", "translate.language.ar", "ar", "ara"},
    {"th", "translate.language.th", "th", "th"},
    {"vi", "translate.language.vi", "vi", "vie"},
};

const SnapCoveLanguageMapping* snapCoveFindLanguage(const QString& code)
{
    const QString normalized = code.trimmed().toLower().replace(QLatin1Char('_'), QLatin1Char('-'));
    if (normalized == QStringLiteral("zh") || normalized.startsWith(QStringLiteral("zh-hans")) ||
        normalized == QStringLiteral("zh-cn") || normalized == QStringLiteral("zh-sg"))
    {
        return &snapCoveLanguageMappings[1];
    }
    if (normalized == QStringLiteral("zh-tw") || normalized == QStringLiteral("zh-hk") ||
        normalized == QStringLiteral("zh-mo") || normalized.startsWith(QStringLiteral("zh-hant")))
    {
        return &snapCoveLanguageMappings[2];
    }
    const QString primary = normalized.section(QLatin1Char('-'), 0, 0, QString::SectionSkipEmpty);
    if (primary == QStringLiteral("en"))
    {
        return &snapCoveLanguageMappings[3];
    }
    for (const SnapCoveLanguageMapping& mapping : snapCoveLanguageMappings)
    {
        if (primary == QString::fromLatin1(mapping.code).toLower() ||
            normalized == QString::fromLatin1(mapping.youdao).toLower() ||
            normalized == QString::fromLatin1(mapping.baidu).toLower())
        {
            return &mapping;
        }
    }
    return nullptr;
}

QColor snapCoveAverageEdgeColor(const QImage& image, const QRect& rect)
{
    const QRect bounded = rect.intersected(image.rect());
    if (bounded.isEmpty())
    {
        return QColor(255, 255, 255, 225);
    }
    qint64 red = 0;
    qint64 green = 0;
    qint64 blue = 0;
    qint64 count = 0;
    const auto sample = [&](int x, int y)
    {
        const QColor color = image.pixelColor(x, y);
        red += color.red();
        green += color.green();
        blue += color.blue();
        ++count;
    };
    const int left = std::max(0, bounded.left() - 2);
    const int right = std::min(image.width() - 1, bounded.right() + 2);
    const int top = std::max(0, bounded.top() - 2);
    const int bottom = std::min(image.height() - 1, bounded.bottom() + 2);
    const int step = std::max(1, std::min(bounded.width(), bounded.height()) / 12);
    for (int x = left; x <= right; x += step)
    {
        sample(x, top);
        sample(x, bottom);
    }
    for (int y = top; y <= bottom; y += step)
    {
        sample(left, y);
        sample(right, y);
    }
    if (count == 0)
    {
        return QColor(255, 255, 255, 225);
    }
    return QColor(int(red / count), int(green / count), int(blue / count), 232);
}

QColor snapCoveReadableTextColor(const QColor& background)
{
    const qreal luminance =
        0.2126 * background.redF() + 0.7152 * background.greenF() + 0.0722 * background.blueF();
    return luminance > 0.58 ? QColor(24, 28, 36) : QColor(248, 250, 252);
}

QFont snapCoveFitTextFont(const QFont& baseFont, const QString& text, qreal width,
                          qreal innerHeight, qreal maxTextHeight, qreal& chosenHeight)
{
    const qreal basePixelSize = std::clamp(innerHeight * 0.82, 10.0, 72.0);
    const qreal comfortPixelSize = std::max(10.0, basePixelSize * 0.68);
    const qreal minimumPixelSize = std::max(9.0, basePixelSize * 0.45);
    const int flags = Qt::AlignLeft | Qt::AlignVCenter | Qt::TextWordWrap;
    const auto measure = [&](const QFont& candidate)
    {
        const QFontMetricsF metrics(candidate);
        const QRectF needed =
            metrics.boundingRect(QRectF(0.0, 0.0, width, 100000.0), flags, text);
        return std::max(needed.height(), metrics.lineSpacing());
    };
    QFont font = baseFont;
    for (qreal pixelSize = basePixelSize; pixelSize >= comfortPixelSize; pixelSize -= 1.0)
    {
        font.setPixelSize(std::max(1, qRound(pixelSize)));
        const qreal height = measure(font);
        if (height <= innerHeight + 0.5)
        {
            chosenHeight = std::max(innerHeight, height);
            return font;
        }
    }
    for (qreal pixelSize = basePixelSize; pixelSize >= minimumPixelSize; pixelSize -= 1.0)
    {
        font.setPixelSize(std::max(1, qRound(pixelSize)));
        const qreal height = measure(font);
        if (height <= maxTextHeight + 0.5)
        {
            chosenHeight = std::max(innerHeight, height);
            return font;
        }
    }
    font.setPixelSize(std::max(1, qRound(comfortPixelSize)));
    chosenHeight = std::min(maxTextHeight, measure(font));
    return font;
}

} // namespace

QString snapCoveTranslateImageResultTopic()
{
    return QStringLiteral("snapcove.translate.image.result");
}

QString snapCoveTranslateProviderKey(SnapCoveTranslateProvider provider)
{
    switch (provider)
    {
    case SnapCoveTranslateProvider::Youdao:
        return QStringLiteral("youdao");
    case SnapCoveTranslateProvider::Baidu:
        return QStringLiteral("baidu");
    case SnapCoveTranslateProvider::SelfHosted:
        return QStringLiteral("selfHosted");
    }
    return QStringLiteral("youdao");
}

SnapCoveTranslateProvider snapCoveTranslateProviderFromKey(const QString& key)
{
    const QString normalized = key.trimmed().toLower();
    if (normalized == QStringLiteral("baidu"))
    {
        return SnapCoveTranslateProvider::Baidu;
    }
    if (normalized == QStringLiteral("selfhosted") || normalized == QStringLiteral("cloud") ||
        normalized == QStringLiteral("self-hosted"))
    {
        return SnapCoveTranslateProvider::SelfHosted;
    }
    return SnapCoveTranslateProvider::Youdao;
}

QString snapCoveTranslateProviderLabelKey(SnapCoveTranslateProvider provider)
{
    switch (provider)
    {
    case SnapCoveTranslateProvider::Youdao:
        return QStringLiteral("translate.provider.youdao");
    case SnapCoveTranslateProvider::Baidu:
        return QStringLiteral("translate.provider.baidu");
    case SnapCoveTranslateProvider::SelfHosted:
        return QStringLiteral("translate.provider.cloud");
    }
    return QStringLiteral("translate.provider.youdao");
}

QVector<SnapCoveTranslateLanguage> snapCoveTranslateLanguages(bool includeAuto)
{
    QVector<SnapCoveTranslateLanguage> languages;
    for (const SnapCoveLanguageMapping& mapping : snapCoveLanguageMappings)
    {
        if (!includeAuto && QString::fromLatin1(mapping.code) == QStringLiteral("auto"))
        {
            continue;
        }
        languages.append(
            {QString::fromLatin1(mapping.code), QString::fromLatin1(mapping.labelKey)});
    }
    return languages;
}

QString snapCoveTranslateLanguageLabelKey(const QString& code)
{
    const SnapCoveLanguageMapping* mapping = snapCoveFindLanguage(code);
    return mapping ? QString::fromLatin1(mapping->labelKey)
                   : QStringLiteral("translate.language.unknown");
}

QString snapCoveCanonicalTranslateLanguage(const QString& code)
{
    const SnapCoveLanguageMapping* mapping = snapCoveFindLanguage(code);
    return mapping ? QString::fromLatin1(mapping->code) : code.trimmed();
}

QString snapCoveOppositeTranslateLanguage(const QString& language)
{
    const QString canonical = snapCoveCanonicalTranslateLanguage(language);
    if (canonical.isEmpty() || canonical.compare(QStringLiteral("auto"), Qt::CaseInsensitive) == 0)
    {
        return QStringLiteral("en");
    }
    if (canonical.startsWith(QStringLiteral("zh"), Qt::CaseInsensitive))
    {
        return QStringLiteral("en");
    }
    if (canonical.compare(QStringLiteral("en"), Qt::CaseInsensitive) == 0)
    {
        return QStringLiteral("zh-CN");
    }
    return QStringLiteral("zh-CN");
}

QString snapCoveResolveTranslateTargetLanguage(const QString& sourceLanguage,
                                               const QString& targetLanguage)
{
    const QString source = snapCoveCanonicalTranslateLanguage(sourceLanguage);
    const QString target = snapCoveCanonicalTranslateLanguage(targetLanguage);
    const bool sourceAuto =
        source.isEmpty() || source.compare(QStringLiteral("auto"), Qt::CaseInsensitive) == 0;
    const bool targetAuto =
        target.isEmpty() || target.compare(QStringLiteral("auto"), Qt::CaseInsensitive) == 0;
    if (sourceAuto)
    {
        return targetAuto ? QStringLiteral("en") : target;
    }
    if (targetAuto || source.compare(target, Qt::CaseInsensitive) == 0)
    {
        return snapCoveOppositeTranslateLanguage(source);
    }
    return target;
}

QString snapCoveNormalizeTranslateLanguage(const QString& code, SnapCoveTranslateProvider provider,
                                           bool targetLanguage)
{
    const SnapCoveLanguageMapping* mapping = snapCoveFindLanguage(code);
    if (!mapping)
    {
        return code.trimmed();
    }
    if (!targetLanguage && QString::fromLatin1(mapping->code) == QStringLiteral("auto"))
    {
        return QStringLiteral("auto");
    }
    if (targetLanguage && QString::fromLatin1(mapping->code) == QStringLiteral("auto"))
    {
        return QStringLiteral("en");
    }
    if (provider == SnapCoveTranslateProvider::Youdao)
    {
        return QString::fromLatin1(mapping->youdao);
    }
    if (provider == SnapCoveTranslateProvider::Baidu)
    {
        return QString::fromLatin1(mapping->baidu);
    }
    return QString::fromLatin1(mapping->code);
}

QStringList snapCoveTranslateSceneKeys()
{
    return {QStringLiteral("general"), QStringLiteral("web"), QStringLiteral("document"),
            QStringLiteral("code"), QStringLiteral("medical")};
}

QString snapCoveNormalizeTranslateScene(const QString& scene)
{
    const QString normalized = scene.trimmed().toLower();
    if (snapCoveTranslateSceneKeys().contains(normalized))
    {
        return normalized;
    }
    return QStringLiteral("general");
}

QImage snapCoveRenderTranslatedImage(const QImage& sourceImage,
                                     const QVector<SnapCoveTranslatedBlock>& blocks)
{
    if (sourceImage.isNull())
    {
        return {};
    }
    QImage output = sourceImage.convertToFormat(QImage::Format_ARGB32_Premultiplied);
    QPainter painter(&output);
    painter.setRenderHints(QPainter::Antialiasing | QPainter::TextAntialiasing, true);
    for (const SnapCoveTranslatedBlock& block : blocks)
    {
        if (block.translatedText.trimmed().isEmpty())
        {
            continue;
        }
        QRectF box = block.box.normalized();
        if (box.width() <= 2.0 || box.height() <= 2.0)
        {
            continue;
        }
        box.adjust(-2.0, -1.0, 2.0, 1.0);
        box = box.intersected(QRectF(output.rect()));
        if (box.width() <= 4.0 || box.height() <= 4.0)
        {
            continue;
        }
        const qreal paddingX = 4.0;
        const qreal paddingY = 2.0;
        const qreal innerWidth = std::max(8.0, box.width() - paddingX * 2.0);
        const qreal innerHeight = std::max(4.0, box.height() - paddingY * 2.0);
        const qreal maxBoxHeight = std::max(box.height(), box.height() * 2.6);
        const qreal maxTextHeight = std::max(innerHeight, maxBoxHeight - paddingY * 2.0);
        QFont baseFont = painter.font();
        baseFont.setFamily(QStringLiteral("sans-serif"));
        baseFont.setWeight(QFont::DemiBold);
        qreal chosenHeight = innerHeight;
        const QFont fittedFont =
            snapCoveFitTextFont(baseFont, block.translatedText, innerWidth, innerHeight,
                                maxTextHeight, chosenHeight);
        const qreal finalBoxHeight = std::min(maxBoxHeight, std::max(box.height(),
                                                                      chosenHeight + paddingY * 2.0));
        if (finalBoxHeight > box.height() + 0.5)
        {
            qreal top = box.top();
            if (top + finalBoxHeight > output.height())
            {
                top = std::max(0.0, output.height() - finalBoxHeight);
            }
            box = QRectF(box.left(), top, box.width(), finalBoxHeight);
            box = box.intersected(QRectF(output.rect()));
        }
        const QColor background = snapCoveAverageEdgeColor(output, box.toAlignedRect());
        const QColor foreground = snapCoveReadableTextColor(background);
        QPainterPath path;
        path.addRoundedRect(box, std::min(6.0, box.height() * 0.18),
                            std::min(6.0, box.height() * 0.18));
        painter.fillPath(path, background);
        painter.save();
        painter.setClipPath(path);
        painter.setFont(fittedFont);
        painter.setPen(foreground);
        const QRectF textRect = box.adjusted(paddingX, paddingY, -paddingX, -paddingY);
        painter.drawText(textRect, Qt::AlignLeft | Qt::AlignVCenter | Qt::TextWordWrap,
                         block.translatedText);
        painter.restore();
    }
    painter.end();
    return output;
}

} // namespace snapcove
