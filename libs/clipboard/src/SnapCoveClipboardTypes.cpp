// @Author      ：幸运锦鲤
// @Time        : 2026-11-30
// @version     : C++
// @Update time : 2026-12-23
// @Description : 剪贴板类型辅助实现

#include <snapcove/SnapCoveClipboardTypes.h>

#include <QRegularExpression>
#include <QStringList>

#include <algorithm>
#include <cstring>

#if defined(Q_OS_WIN)
#include <windows.h>
#endif

namespace snapcove
{

namespace
{

const SnapCoveClipboardFormat* snapCoveFindFormat(const QVector<SnapCoveClipboardFormat>& formats,
                                                  const QStringList& names)
{
    for (const SnapCoveClipboardFormat& format : formats)
    {
        for (const QString& name : names)
        {
            if (format.name.compare(name, Qt::CaseInsensitive) == 0)
            {
                return &format;
            }
        }
    }
    return nullptr;
}

QString snapCoveDecodeUtf16(const QByteArray& data)
{
    if (data.isEmpty())
    {
        return {};
    }
    const int maximumCharacters = data.size() / 2;
    QString result(maximumCharacters, Qt::Uninitialized);
    std::memcpy(result.data(), data.constData(),
                static_cast<size_t>(maximumCharacters) * sizeof(QChar));
    const int nullIndex = result.indexOf(QChar(0));
    if (nullIndex >= 0)
    {
        result.truncate(nullIndex);
    }
    return result;
}

QString snapCoveDecodeAnsi(const QByteArray& data)
{
    QByteArray copy = data;
    const int nullIndex = copy.indexOf('\0');
    if (nullIndex >= 0)
    {
        copy.truncate(nullIndex);
    }
    return QString::fromLocal8Bit(copy);
}

QString snapCoveDecodeHtml(const QByteArray& data)
{
    QString text = QString::fromUtf8(data);
    const int htmlStart = text.indexOf(QStringLiteral("<html"), 0, Qt::CaseInsensitive);
    if (htmlStart >= 0)
    {
        text = text.mid(htmlStart);
    }
    return text;
}

QString snapCoveDecodeRtf(const QByteArray& data)
{
    QString text = QString::fromLatin1(data);
    QString result;
    result.reserve(text.size());
    bool escaped = false;
    int skipGroupDepth = 0;
    for (int index = 0; index < text.size(); ++index)
    {
        const QChar character = text.at(index);
        if (escaped)
        {
            escaped = false;
            if (character == QLatin1Char('*'))
            {
                skipGroupDepth = 1;
            }
            continue;
        }
        if (character == QLatin1Char('\\'))
        {
            if (index + 1 < text.size())
            {
                const QChar next = text.at(index + 1);
                if (next == QLatin1Char('\\') || next == QLatin1Char('{') ||
                    next == QLatin1Char('}'))
                {
                    result.append(next);
                    ++index;
                    continue;
                }
            }
            escaped = true;
            while (index + 1 < text.size() && (text.at(index + 1).isLetterOrNumber() ||
                                               text.at(index + 1) == QLatin1Char('-')))
            {
                ++index;
            }
            if (index + 1 < text.size() && text.at(index + 1) == QLatin1Char(' '))
            {
                ++index;
            }
            continue;
        }
        if (character == QLatin1Char('{'))
        {
            if (skipGroupDepth > 0)
            {
                ++skipGroupDepth;
            }
            continue;
        }
        if (character == QLatin1Char('}'))
        {
            if (skipGroupDepth > 0)
            {
                --skipGroupDepth;
            }
            continue;
        }
        if (skipGroupDepth == 0)
        {
            result.append(character);
        }
    }
    return result.simplified();
}

QImage snapCoveImageFromDib(const QByteArray& data)
{
#if defined(Q_OS_WIN)
    if (data.size() < static_cast<int>(sizeof(BITMAPINFOHEADER)))
    {
        return {};
    }
    BITMAPINFOHEADER header{};
    std::memcpy(&header, data.constData(), sizeof(BITMAPINFOHEADER));
    if (header.biSize < sizeof(BITMAPINFOHEADER))
    {
        return {};
    }
    quint32 colours = header.biClrUsed;
    if (colours == 0 && header.biBitCount <= 8)
    {
        colours = 1u << header.biBitCount;
    }
    const quint32 paletteBytes = header.biBitCount <= 8 ? colours * sizeof(RGBQUAD) : 0u;
    const quint32 offset =
        static_cast<quint32>(sizeof(BITMAPFILEHEADER)) + header.biSize + paletteBytes;
    const quint32 total =
        static_cast<quint32>(sizeof(BITMAPFILEHEADER)) + static_cast<quint32>(data.size());

    BITMAPFILEHEADER fileHeader{};
    fileHeader.bfType = 0x4D42;
    fileHeader.bfSize = total;
    fileHeader.bfOffBits = offset;

    QByteArray bitmap;
    bitmap.reserve(static_cast<int>(total));
    bitmap.append(reinterpret_cast<const char*>(&fileHeader), static_cast<int>(sizeof(fileHeader)));
    bitmap.append(data);
    return QImage::fromData(bitmap, "BMP");
#else
    Q_UNUSED(data)
    return {};
#endif
}

}

QString snapCoveClipboardTextFromFormats(const QVector<SnapCoveClipboardFormat>& formats,
                                         bool preferPlainText)
{
    if (const SnapCoveClipboardFormat* unicodeFormat =
            snapCoveFindFormat(formats, {QStringLiteral("CF_UNICODETEXT"),
                                         QStringLiteral("text/plain;charset=utf-16")}))
    {
        const QString text = snapCoveDecodeUtf16(unicodeFormat->data);
        if (!text.isEmpty())
        {
            return text;
        }
    }
    if (const SnapCoveClipboardFormat* textFormat =
            snapCoveFindFormat(formats, {QStringLiteral("CF_TEXT"), QStringLiteral("text/plain")}))
    {
        const QString text = snapCoveDecodeAnsi(textFormat->data);
        if (!text.isEmpty())
        {
            return text;
        }
    }
    if (preferPlainText)
    {
        if (const SnapCoveClipboardFormat* htmlFormat = snapCoveFindFormat(
                formats, {QStringLiteral("HTML Format"), QStringLiteral("text/html")}))
        {
            const QString html = snapCoveDecodeHtml(htmlFormat->data);
            if (!html.isEmpty())
            {
                return html;
            }
        }
        if (const SnapCoveClipboardFormat* rtfFormat =
                snapCoveFindFormat(formats, {QStringLiteral("Rich Text Format")}))
        {
            const QString plain = snapCoveDecodeRtf(rtfFormat->data);
            if (!plain.isEmpty())
            {
                return plain;
            }
        }
    }
    return {};
}

QString snapCoveClipboardHtmlFromFormats(const QVector<SnapCoveClipboardFormat>& formats)
{
    if (const SnapCoveClipboardFormat* format = snapCoveFindFormat(
            formats, {QStringLiteral("HTML Format"), QStringLiteral("text/html")}))
    {
        return snapCoveDecodeHtml(format->data);
    }
    return {};
}

QImage snapCoveClipboardImageFromFormats(const QVector<SnapCoveClipboardFormat>& formats)
{
    if (const SnapCoveClipboardFormat* dibFormat =
            snapCoveFindFormat(formats, {QStringLiteral("CF_DIB"), QStringLiteral("CF_DIBV5")}))
    {
        const QImage image = snapCoveImageFromDib(dibFormat->data);
        if (!image.isNull())
        {
            return image;
        }
    }
    if (const SnapCoveClipboardFormat* pngFormat =
            snapCoveFindFormat(formats, {QStringLiteral("PNG"), QStringLiteral("image/png")}))
    {
        const QImage image = QImage::fromData(pngFormat->data, "PNG");
        if (!image.isNull())
        {
            return image;
        }
    }
    if (const SnapCoveClipboardFormat* jpegFormat =
            snapCoveFindFormat(formats, {QStringLiteral("JFIF"), QStringLiteral("JPEG"),
                                         QStringLiteral("image/jpeg")}))
    {
        const QImage image = QImage::fromData(jpegFormat->data, "JPEG");
        if (!image.isNull())
        {
            return image;
        }
    }

    for (const SnapCoveClipboardFormat& format : formats)
    {
        if (!snapCoveClipboardFormatIsImage(format.name))
        {
            continue;
        }
        const QImage image = QImage::fromData(format.data);
        if (!image.isNull())
        {
            return image;
        }
    }
    return {};
}

bool snapCoveClipboardFormatIsText(const QString& name)
{
    static const QStringList names = {
        QStringLiteral("CF_UNICODETEXT"),   QStringLiteral("CF_TEXT"),
        QStringLiteral("CF_OEMTEXT"),       QStringLiteral("HTML Format"),
        QStringLiteral("Rich Text Format"), QStringLiteral("Rich Text Format Without Objects"),
        QStringLiteral("text/plain"),       QStringLiteral("text/html"),
        QStringLiteral("text/rtf"),
    };
    for (const QString& candidate : names)
    {
        if (name.compare(candidate, Qt::CaseInsensitive) == 0)
        {
            return true;
        }
    }
    return name.startsWith(QStringLiteral("text/"), Qt::CaseInsensitive);
}

bool snapCoveClipboardFormatIsImage(const QString& name)
{
    static const QStringList names = {
        QStringLiteral("CF_DIB"),    QStringLiteral("CF_DIBV5"),   QStringLiteral("CF_BITMAP"),
        QStringLiteral("PNG"),       QStringLiteral("image/png"),  QStringLiteral("JFIF"),
        QStringLiteral("JPEG"),      QStringLiteral("image/jpeg"), QStringLiteral("GIF"),
        QStringLiteral("image/gif"), QStringLiteral("TIFF"),
    };
    for (const QString& candidate : names)
    {
        if (name.compare(candidate, Qt::CaseInsensitive) == 0)
        {
            return true;
        }
    }
    return name.startsWith(QStringLiteral("image/"), Qt::CaseInsensitive);
}

QString snapCoveClipboardFormatSummary(const QVector<SnapCoveClipboardFormat>& formats)
{
    if (formats.isEmpty())
    {
        return QStringLiteral("空");
    }
    bool text = false;
    bool image = false;
    bool files = false;
    for (const SnapCoveClipboardFormat& format : formats)
    {
        if (snapCoveClipboardFormatIsText(format.name))
        {
            text = true;
        }
        else if (snapCoveClipboardFormatIsImage(format.name))
        {
            image = true;
        }
        else if (format.name.compare(QStringLiteral("CF_HDROP"), Qt::CaseInsensitive) == 0)
        {
            files = true;
        }
    }
    QStringList kinds;
    if (text)
    {
        kinds.append(QStringLiteral("文本"));
    }
    if (image)
    {
        kinds.append(QStringLiteral("图片"));
    }
    if (files)
    {
        kinds.append(QStringLiteral("文件"));
    }
    if (kinds.isEmpty())
    {
        kinds.append(QStringLiteral("数据"));
    }
    return QStringLiteral("%1 · %2 个格式")
        .arg(kinds.join(QLatin1Char('+')), QString::number(formats.size()));
}

QString snapCoveClipboardShortPreview(const QString& text, int maxCharacters)
{
    QString normalized = text;
    normalized.replace(QRegularExpression(QStringLiteral("[\\r\\n\\t]+")), QStringLiteral(" "));
    normalized = normalized.simplified();
    if (maxCharacters > 0 && normalized.size() > maxCharacters)
    {
        normalized = normalized.left(maxCharacters).trimmed() + QStringLiteral("…");
    }
    return normalized;
}

}
