// @Author      ：幸运锦鲤
// @Time        : 2026-11-17
// @version     : C++
// @Update time : 2026-12-23
// @Description : GIF 导出实现

#include <snapcove/SnapCoveGifExporter.h>

#include <snapcove/SnapCoveEventTrack.h>
#include <snapcove/SnapCoveIntermediateTrack.h>
#include <snapcove/SnapCoveRecordEffects.h>

#include <QColor>
#include <QDir>
#include <QFile>
#include <QHash>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <limits>
#include <numeric>
#include <vector>

namespace snapcove
{

namespace
{

int snapCoveGifPaletteColors(int qualityLevel)
{
    switch (std::clamp(qualityLevel, 1, 5))
    {
    case 1:
        return 64;
    case 2:
        return 96;
    case 3:
        return 128;
    case 4:
        return 192;
    default:
        return 256;
    }
}

int snapCoveGifFps(int qualityLevel)
{
    switch (std::clamp(qualityLevel, 1, 5))
    {
    case 1:
        return 8;
    case 2:
        return 10;
    case 3:
        return 12;
    case 4:
        return 15;
    default:
        return 20;
    }
}

int snapCoveGifMaxWidth(int qualityLevel)
{
    switch (std::clamp(qualityLevel, 1, 5))
    {
    case 1:
        return 480;
    case 2:
        return 640;
    case 3:
        return 800;
    case 4:
        return 1000;
    default:
        return 1280;
    }
}

float snapCoveGifDitherStrength(int qualityLevel)
{
    switch (std::clamp(qualityLevel, 1, 5))
    {
    case 1:
        return 0.0f;
    case 2:
        return 0.15f;
    case 3:
        return 0.25f;
    case 4:
        return 0.5f;
    default:
        return 0.85f;
    }
}

QSize snapCoveGifOutputSize(const QSize& input, int qualityLevel)
{
    if (!input.isValid() || input.width() <= 0 || input.height() <= 0 || input.width() > 65535 ||
        input.height() > 65535)
    {
        return input;
    }
    const int maxWidth = snapCoveGifMaxWidth(qualityLevel);
    if (input.width() <= maxWidth)
    {
        return input;
    }
    const int height = std::max(
        1, int(std::lround(double(input.height()) * double(maxWidth) / double(input.width()))));
    return QSize(maxWidth, height);
}

QVector<quint32> snapCoveNormalizeGifPalette(const QVector<quint32>& palette)
{
    QVector<quint32> table = palette;
    if (table.isEmpty())
    {
        table.append(0xFF000000u);
    }
    if (table.size() > 256)
    {
        table.resize(256);
    }
    while (table.size() < 256)
    {
        table.append(table.last());
    }
    return table;
}

int snapCoveGifDelayAt(const QVector<int>& delays, int frameIndex)
{
    return frameIndex >= 0 && frameIndex < delays.size() ? delays.at(frameIndex) : 100;
}

struct SnapCoveColorBin
{
    quint64 count = 0;
    quint64 sumR = 0;
    quint64 sumG = 0;
    quint64 sumB = 0;
};

struct SnapCoveColorPoint
{
    int r = 0;
    int g = 0;
    int b = 0;
    quint64 weight = 0;
};

int snapCoveBinIndex(int r, int g, int b)
{
    return ((r >> 3) * 32 + (g >> 3)) * 32 + (b >> 3);
}

bool snapCovePixelsDiffer(QRgb left, QRgb right)
{
    return std::abs(qRed(left) - qRed(right)) > 6 || std::abs(qGreen(left) - qGreen(right)) > 6 ||
           std::abs(qBlue(left) - qBlue(right)) > 6;
}

void snapCoveAccumulateFrame(const QImage& frame, const QImage* previous,
                             QVector<SnapCoveColorBin>* bins)
{
    if (!bins || frame.isNull())
    {
        return;
    }
    const QImage rgb = frame.convertToFormat(QImage::Format_RGB32);
    const QImage previousRgb = previous && !previous->isNull()
                                   ? previous->convertToFormat(QImage::Format_RGB32)
                                   : QImage();
    const int stride = std::max(1, std::min(rgb.width(), rgb.height()) / 240);
    for (int y = 0; y < rgb.height(); y += stride)
    {
        const QRgb* line = reinterpret_cast<const QRgb*>(rgb.constScanLine(y));
        const QRgb* previousLine =
            previousRgb.isNull() ? nullptr
                                 : reinterpret_cast<const QRgb*>(previousRgb.constScanLine(y));
        for (int x = 0; x < rgb.width(); x += stride)
        {
            const QRgb pixel = line[x];
            const quint64 weight =
                previousLine && !snapCovePixelsDiffer(pixel, previousLine[x]) ? 1 : 4;
            SnapCoveColorBin& bin =
                (*bins)[snapCoveBinIndex(qRed(pixel), qGreen(pixel), qBlue(pixel))];
            bin.count += weight;
            bin.sumR += quint64(qRed(pixel)) * weight;
            bin.sumG += quint64(qGreen(pixel)) * weight;
            bin.sumB += quint64(qBlue(pixel)) * weight;
        }
    }
}

QVector<quint32> snapCoveBuildPaletteFromBins(const QVector<SnapCoveColorBin>& bins,
                                              int qualityLevel)
{
    std::vector<SnapCoveColorPoint> points;
    points.reserve(4096);
    for (const SnapCoveColorBin& bin : bins)
    {
        if (bin.count == 0)
        {
            continue;
        }
        SnapCoveColorPoint point;
        point.r = int(bin.sumR / bin.count);
        point.g = int(bin.sumG / bin.count);
        point.b = int(bin.sumB / bin.count);
        point.weight = bin.count;
        points.push_back(point);
    }

    const int targetColors = snapCoveGifPaletteColors(qualityLevel);
    QVector<quint32> palette;
    palette.append(0xFF000000u);
    palette.append(0xFFFFFFFFu);
    if (points.empty())
    {
    }
    else
    {
        std::vector<int> order(points.size());
        std::iota(order.begin(), order.end(), 0);
        std::sort(order.begin(), order.end(), [&points](int left, int right)
                  { return points[size_t(left)].weight > points[size_t(right)].weight; });
        const int seedCount = std::min<int>(int(order.size()), std::max(8, targetColors / 5));
        for (int i = 0; i < seedCount; ++i)
        {
            const SnapCoveColorPoint& point = points[size_t(order[size_t(i)])];
            const quint32 color =
                0xFF000000u | (quint32(point.r) << 16) | (quint32(point.g) << 8) | quint32(point.b);
            if (!palette.contains(color))
            {
                palette.append(color);
            }
        }

        struct Box
        {
            int begin = 0;
            int end = 0;
        };
        std::vector<Box> boxes;
        boxes.push_back({0, int(points.size())});

        const int remainingColors = std::max(2, targetColors - int(palette.size()));
        while (int(boxes.size()) < remainingColors)
        {
            int bestIndex = -1;
            double bestScore = 0.0;
            for (int i = 0; i < int(boxes.size()); ++i)
            {
                const Box& box = boxes[size_t(i)];
                if (box.end - box.begin < 2)
                {
                    continue;
                }
                int minimum[3] = {255, 255, 255};
                int maximum[3] = {0, 0, 0};
                quint64 weight = 0;
                for (int p = box.begin; p < box.end; ++p)
                {
                    const SnapCoveColorPoint& point = points[size_t(p)];
                    minimum[0] = std::min(minimum[0], point.r);
                    minimum[1] = std::min(minimum[1], point.g);
                    minimum[2] = std::min(minimum[2], point.b);
                    maximum[0] = std::max(maximum[0], point.r);
                    maximum[1] = std::max(maximum[1], point.g);
                    maximum[2] = std::max(maximum[2], point.b);
                    weight += point.weight;
                }
                const int range = std::max(
                    {maximum[0] - minimum[0], maximum[1] - minimum[1], maximum[2] - minimum[2]});
                const double score = double(range) * std::sqrt(double(weight));
                if (score > bestScore)
                {
                    bestScore = score;
                    bestIndex = i;
                }
            }
            if (bestIndex < 0)
            {
                break;
            }

            Box box = boxes[size_t(bestIndex)];
            int minimum[3] = {255, 255, 255};
            int maximum[3] = {0, 0, 0};
            for (int p = box.begin; p < box.end; ++p)
            {
                const SnapCoveColorPoint& point = points[size_t(p)];
                minimum[0] = std::min(minimum[0], point.r);
                minimum[1] = std::min(minimum[1], point.g);
                minimum[2] = std::min(minimum[2], point.b);
                maximum[0] = std::max(maximum[0], point.r);
                maximum[1] = std::max(maximum[1], point.g);
                maximum[2] = std::max(maximum[2], point.b);
            }
            int axis = 0;
            for (int channel = 1; channel < 3; ++channel)
            {
                if (maximum[channel] - minimum[channel] > maximum[axis] - minimum[axis])
                {
                    axis = channel;
                }
            }
            const auto channel = [axis](const SnapCoveColorPoint& point)
            { return axis == 0 ? point.r : (axis == 1 ? point.g : point.b); };
            std::sort(points.begin() + box.begin, points.begin() + box.end,
                      [&channel](const SnapCoveColorPoint& left, const SnapCoveColorPoint& right)
                      { return channel(left) < channel(right); });

            quint64 totalWeight = 0;
            for (int p = box.begin; p < box.end; ++p)
            {
                totalWeight += points[size_t(p)].weight;
            }
            quint64 accumulated = 0;
            int split = box.begin + 1;
            for (int p = box.begin; p < box.end - 1; ++p)
            {
                accumulated += points[size_t(p)].weight;
                if (accumulated * 2 >= totalWeight)
                {
                    split = p + 1;
                    break;
                }
            }
            split = std::clamp(split, box.begin + 1, box.end - 1);
            boxes[size_t(bestIndex)] = {box.begin, split};
            boxes.push_back({split, box.end});
        }

        for (const Box& box : boxes)
        {
            quint64 totalWeight = 0;
            quint64 red = 0;
            quint64 green = 0;
            quint64 blue = 0;
            for (int p = box.begin; p < box.end; ++p)
            {
                const SnapCoveColorPoint& point = points[size_t(p)];
                totalWeight += point.weight;
                red += quint64(point.r) * point.weight;
                green += quint64(point.g) * point.weight;
                blue += quint64(point.b) * point.weight;
            }
            if (totalWeight == 0)
            {
                continue;
            }
            const quint32 color = 0xFF000000u | (quint32(red / totalWeight) << 16) |
                                  (quint32(green / totalWeight) << 8) | quint32(blue / totalWeight);
            if (!palette.contains(color))
            {
                palette.append(color);
            }
        }
    }
    if (palette.isEmpty())
    {
        palette.append(0xFF000000u);
    }
    while (palette.size() < 256)
    {
        palette.append(palette.last());
    }
    palette.resize(256);
    return palette;
}

int snapCoveNearestPaletteIndex(const QVector<quint32>& palette, int red, int green, int blue)
{
    int best = 0;
    int bestDistance = 1 << 30;
    for (int i = 0; i < palette.size(); ++i)
    {
        const quint32 candidate = palette.at(i);
        const int dr = red - int((candidate >> 16) & 0xFF);
        const int dg = green - int((candidate >> 8) & 0xFF);
        const int db = blue - int(candidate & 0xFF);
        const int distance = dr * dr + dg * dg + db * db;
        if (distance < bestDistance)
        {
            bestDistance = distance;
            best = i;
        }
    }
    return best;
}

QVector<quint8> snapCoveBuildLookupTable(const QVector<quint32>& palette)
{
    QVector<quint8> lookup(32 * 32 * 32);
    for (int r = 0; r < 32; ++r)
    {
        for (int g = 0; g < 32; ++g)
        {
            for (int b = 0; b < 32; ++b)
            {
                lookup[(r * 32 + g) * 32 + b] = quint8(
                    snapCoveNearestPaletteIndex(palette, r * 255 / 31, g * 255 / 31, b * 255 / 31));
            }
        }
    }
    return lookup;
}

void snapCoveWriteBits(std::vector<quint8>& out, quint32 value, int bitCount, int& bitPos)
{
    for (int i = 0; i < bitCount; ++i)
    {
        const int byteIndex = bitPos / 8;
        if (byteIndex >= int(out.size()))
        {
            out.push_back(0);
        }
        if ((value >> i) & 1u)
        {
            out[size_t(byteIndex)] |= quint8(1 << (bitPos % 8));
        }
        ++bitPos;
    }
}

std::vector<quint8> snapCoveLzwCompress(const QVector<quint8>& indices, int bitsPerPixel)
{
    const int clearCode = 1 << bitsPerPixel;
    const int endCode = clearCode + 1;
    int codeWidth = bitsPerPixel + 1;
    int nextCode = endCode + 1;
    int symbolsInDict = 0;

    std::vector<quint8> out;
    int bitPos = 0;
    snapCoveWriteBits(out, quint32(clearCode), codeWidth, bitPos);

    struct SnapCoveLzwEntry
    {
        int prefix = -1;
        int suffix = -1;
        int code = -1;
    };
    constexpr size_t dictionarySize = 8192;
    std::vector<SnapCoveLzwEntry> dictionary(dictionarySize);
    const auto clearDictionary = [&dictionary]
    {
        for (SnapCoveLzwEntry& entry : dictionary)
        {
            entry.prefix = -1;
            entry.suffix = -1;
            entry.code = -1;
        }
    };
    const auto lookup = [&dictionary](int prefixValue, int suffixValue)
    {
        size_t slot = (size_t(prefixValue) * 257u + size_t(suffixValue)) & (dictionarySize - 1);
        while (dictionary[slot].code >= 0)
        {
            if (dictionary[slot].prefix == prefixValue && dictionary[slot].suffix == suffixValue)
            {
                return dictionary[slot].code;
            }
            slot = (slot + 1) & (dictionarySize - 1);
        }
        return -1;
    };
    const auto insert = [&dictionary](int prefixValue, int suffixValue, int codeValue)
    {
        size_t slot = (size_t(prefixValue) * 257u + size_t(suffixValue)) & (dictionarySize - 1);
        while (dictionary[slot].code >= 0)
        {
            slot = (slot + 1) & (dictionarySize - 1);
        }
        dictionary[slot].prefix = prefixValue;
        dictionary[slot].suffix = suffixValue;
        dictionary[slot].code = codeValue;
    };
    clearDictionary();
    int prefix = indices.isEmpty() ? -1 : indices.at(0);
    for (int i = 1; i < indices.size(); ++i)
    {
        const int suffix = indices.at(i);
        const int found = lookup(prefix, suffix);
        if (found >= 0)
        {
            prefix = found;
        }
        else
        {
            snapCoveWriteBits(out, quint32(prefix), codeWidth, bitPos);
            insert(prefix, suffix, nextCode);
            prefix = suffix;
            ++nextCode;
            ++symbolsInDict;
            if (nextCode == (1 << codeWidth) + 1 && codeWidth < 12)
            {
                ++codeWidth;
            }
            if (symbolsInDict >= 4094 - clearCode)
            {
                snapCoveWriteBits(out, quint32(clearCode), codeWidth, bitPos);
                clearDictionary();
                codeWidth = bitsPerPixel + 1;
                nextCode = endCode + 1;
                symbolsInDict = 0;
            }
        }
    }
    if (prefix >= 0)
    {
        snapCoveWriteBits(out, quint32(prefix), codeWidth, bitPos);
    }
    snapCoveWriteBits(out, quint32(endCode), codeWidth, bitPos);
    if (bitPos % 8 != 0)
    {
        bitPos += 8 - (bitPos % 8);
    }
    return out;
}

}

void snapCoveQuantizePixels(const QImage& frame, const QVector<quint8>& lookup,
                            QVector<quint8>& indices)
{
    if (frame.isNull() || lookup.size() != 32 * 32 * 32)
    {
        indices.clear();
        return;
    }
    const QImage rgb = frame.format() == QImage::Format_RGB32
                           ? frame
                           : frame.convertToFormat(QImage::Format_RGB32);
    const int width = rgb.width();
    const int height = rgb.height();
    indices.resize(width * height);
    for (int y = 0; y < height; ++y)
    {
        const QRgb* line = reinterpret_cast<const QRgb*>(rgb.constScanLine(y));
        quint8* out = indices.data() + size_t(y) * size_t(width);
        for (int x = 0; x < width; ++x)
        {
            const QRgb pixel = line[x];
            out[x] =
                lookup[((qRed(pixel) >> 3) * 32 + (qGreen(pixel) >> 3)) * 32 + (qBlue(pixel) >> 3)];
        }
    }
}

void snapCoveQuantizePixelsDithered(const QImage& frame, const QVector<quint32>& palette,
                                    const QVector<quint8>& lookup, float strength,
                                    QVector<quint8>& indices)
{
    if (frame.isNull() || palette.isEmpty() || lookup.size() != 32 * 32 * 32)
    {
        indices.clear();
        return;
    }
    const QImage rgb = frame.convertToFormat(QImage::Format_RGB32);
    const int width = rgb.width();
    const int height = rgb.height();
    indices.resize(width * height);
    static constexpr int bayer[4][4] = {
        {0, 8, 2, 10},
        {12, 4, 14, 6},
        {3, 11, 1, 9},
        {15, 7, 13, 5},
    };
    const float amplitude = std::clamp(strength, 0.0f, 1.0f) * 28.0f;
    for (int y = 0; y < height; ++y)
    {
        const QRgb* line = reinterpret_cast<const QRgb*>(rgb.constScanLine(y));
        quint8* out = indices.data() + size_t(y) * size_t(width);
        for (int x = 0; x < width; ++x)
        {
            const int baseRed = qRed(line[x]);
            const int baseGreen = qGreen(line[x]);
            const int baseBlue = qBlue(line[x]);
            const quint8 baseIndex =
                lookup[(baseRed >> 3) * 32 * 32 + (baseGreen >> 3) * 32 + (baseBlue >> 3)];
            const quint32 baseMapped = palette.at(baseIndex);
            const int baseError = std::max({std::abs(baseRed - int((baseMapped >> 16) & 0xFF)),
                                            std::abs(baseGreen - int((baseMapped >> 8) & 0xFF)),
                                            std::abs(baseBlue - int(baseMapped & 0xFF))});
            if (baseError <= 4)
            {
                out[x] = baseIndex;
                continue;
            }
            const float offset = (float(bayer[y & 3][x & 3]) + 0.5f) / 16.0f - 0.5f;
            const int red = std::clamp(int(std::lround(baseRed + offset * amplitude)), 0, 255);
            const int green = std::clamp(int(std::lround(baseGreen + offset * amplitude)), 0, 255);
            const int blue = std::clamp(int(std::lround(baseBlue + offset * amplitude)), 0, 255);
            const quint8 index = lookup[(red >> 3) * 32 * 32 + (green >> 3) * 32 + (blue >> 3)];
            out[x] = index;
        }
    }
}

QVector<quint32> SnapCoveGifExporter::buildPalette(const QImage& frame, int qualityLevel)
{
    QVector<SnapCoveColorBin> bins(32 * 32 * 32);
    if (!frame.isNull())
    {
        snapCoveAccumulateFrame(frame, nullptr, &bins);
    }
    return snapCoveBuildPaletteFromBins(bins, qualityLevel);
}

void SnapCoveGifExporter::quantizeFrame(const QImage& frame, const QVector<quint32>& palette,
                                        QVector<quint8>* indices, QVector<quint8>* lookupTable)
{
    if (!indices || palette.isEmpty())
    {
        if (indices)
        {
            indices->clear();
        }
        return;
    }
    const QVector<quint32> normalizedPalette = snapCoveNormalizeGifPalette(palette);
    if (!lookupTable || lookupTable->size() != 32 * 32 * 32)
    {
        const QVector<quint8> lookup = snapCoveBuildLookupTable(normalizedPalette);
        if (lookupTable)
        {
            *lookupTable = lookup;
        }
        snapCoveQuantizePixels(frame, lookup, *indices);
        return;
    }
    snapCoveQuantizePixels(frame, *lookupTable, *indices);
}

bool SnapCoveGifExporter::writeGif(const QString& path, const QSize& size,
                                   const QVector<quint32>& palette,
                                   const QVector<QVector<quint8>>& indexedFrames,
                                   const QVector<int>& delaysMs, bool playLoop, QString* error)
{
    if (error)
    {
        error->clear();
    }
    if (indexedFrames.isEmpty() || palette.isEmpty())
    {
        if (error)
        {
            *error = QStringLiteral("GIF 帧为空");
        }
        return false;
    }
    if (size.width() <= 0 || size.height() <= 0 || size.width() > 65535 || size.height() > 65535 ||
        qint64(size.width()) * size.height() > qint64(std::numeric_limits<int>::max()))
    {
        if (error)
        {
            *error = QStringLiteral("GIF 尺寸无效: %1x%2").arg(size.width()).arg(size.height());
        }
        return false;
    }
    if (palette.size() > 256)
    {
        if (error)
        {
            *error = QStringLiteral("GIF 调色板超过 256 色");
        }
        return false;
    }
    const qint64 expectedIndices = qint64(size.width()) * size.height();
    for (int frameIndex = 0; frameIndex < indexedFrames.size(); ++frameIndex)
    {
        if (qint64(indexedFrames.at(frameIndex).size()) != expectedIndices)
        {
            if (error)
            {
                *error = QStringLiteral("GIF 第 %1 帧索引数量与画布不符").arg(frameIndex);
            }
            return false;
        }
    }
    const QVector<quint32> paletteTable = snapCoveNormalizeGifPalette(palette);
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly))
    {
        if (error)
        {
            *error = QStringLiteral("无法创建 GIF: %1").arg(path);
        }
        return false;
    }

    file.write("GIF89a", 6);
    file.putChar(char(size.width() & 0xFF));
    file.putChar(char((size.width() >> 8) & 0xFF));
    file.putChar(char(size.height() & 0xFF));
    file.putChar(char((size.height() >> 8) & 0xFF));
    file.write("\xF7", 1);
    file.putChar(char(0));
    file.putChar(char(0));

    for (const quint32 color : paletteTable)
    {
        file.putChar(char((color >> 16) & 0xFF));
        file.putChar(char((color >> 8) & 0xFF));
        file.putChar(char(color & 0xFF));
    }

    if (playLoop)
    {
        file.putChar(char(0x21));
        file.write("\xFF", 1);
        file.putChar(char(11));
        file.write("NETSCAPE2.0", 11);
        file.putChar(char(3));
        file.putChar(char(1));
        file.putChar(char(0));
        file.putChar(char(0));
        file.putChar(char(0));
    }

    const int bitsPerPixel = 8;
    for (int frameIndex = 0; frameIndex < indexedFrames.size(); ++frameIndex)
    {
        const QVector<quint8>& indices = indexedFrames.at(frameIndex);

        file.putChar(char(0x21));
        file.write("\xF9", 1);
        file.putChar(char(4));
        const int delayCs = std::clamp(snapCoveGifDelayAt(delaysMs, frameIndex) / 10, 2, 655);
        file.putChar(char(0x04));
        file.putChar(char(delayCs & 0xFF));
        file.putChar(char((delayCs >> 8) & 0xFF));
        file.putChar(char(0));
        file.putChar(char(0));

        int minX = size.width();
        int minY = size.height();
        int maxX = -1;
        int maxY = -1;
        if (frameIndex == 0)
        {
            minX = minY = 0;
            maxX = size.width() - 1;
            maxY = size.height() - 1;
        }
        else
        {
            const QVector<quint8>& previous = indexedFrames.at(frameIndex - 1);
            for (int y = 0; y < size.height(); ++y)
            {
                const quint8* currentRow = indices.constData() + size_t(y) * size_t(size.width());
                const quint8* previousRow = previous.constData() + size_t(y) * size_t(size.width());
                for (int x = 0; x < size.width(); ++x)
                {
                    if (currentRow[x] != previousRow[x])
                    {
                        minX = std::min(minX, x);
                        maxX = std::max(maxX, x);
                        minY = std::min(minY, y);
                        maxY = std::max(maxY, y);
                    }
                }
            }
            if (maxX < 0)
            {
                minX = minY = 0;
                maxX = maxY = 0;
            }
        }
        const int width = maxX - minX + 1;
        const int height = maxY - minY + 1;

        file.putChar(char(0x2C));
        file.putChar(char(minX & 0xFF));
        file.putChar(char((minX >> 8) & 0xFF));
        file.putChar(char(minY & 0xFF));
        file.putChar(char((minY >> 8) & 0xFF));
        file.putChar(char(width & 0xFF));
        file.putChar(char((width >> 8) & 0xFF));
        file.putChar(char(height & 0xFF));
        file.putChar(char((height >> 8) & 0xFF));
        file.putChar(char(0));

        QVector<quint8> subImage;
        subImage.reserve(width * height);
        for (int y = minY; y <= maxY; ++y)
        {
            const quint8* row = indices.constData() + size_t(y) * size_t(size.width());
            for (int x = minX; x <= maxX; ++x)
            {
                subImage.append(row[x]);
            }
        }
        const std::vector<quint8> compressed = snapCoveLzwCompress(subImage, bitsPerPixel);

        file.putChar(char(bitsPerPixel));
        size_t offset = 0;
        while (offset < compressed.size())
        {
            const size_t chunk = std::min<size_t>(255, compressed.size() - offset);
            file.putChar(char(chunk));
            file.write(reinterpret_cast<const char*>(compressed.data() + offset), qint64(chunk));
            offset += chunk;
        }
        file.putChar(char(0));
    }

    file.putChar(char(0x3B));
    file.flush();
    if (file.error() != QFileDevice::NoError)
    {
        if (error)
        {
            *error = QStringLiteral("GIF 写入失败: %1").arg(path);
        }
        file.close();
        QFile::remove(path);
        return false;
    }
    return true;
}

SnapCoveGifExporter::StreamWriter::StreamWriter(const QString& path, const QSize& size,
                                                const QVector<quint32>& palette, bool playLoop)
{
    if (size.width() <= 0 || size.height() <= 0 || size.width() > 65535 || size.height() > 65535 ||
        qint64(size.width()) * size.height() > qint64(std::numeric_limits<int>::max()) ||
        palette.isEmpty() || palette.size() > 256)
    {
        return;
    }
    std::unique_ptr<QFile> file = std::make_unique<QFile>(path);
    if (!file->open(QIODevice::WriteOnly))
    {
        file->close();
        QFile::remove(path);
        return;
    }
    const QVector<quint32> paletteTable = snapCoveNormalizeGifPalette(palette);
    file->write("GIF89a", 6);
    file->putChar(char(size.width() & 0xFF));
    file->putChar(char((size.width() >> 8) & 0xFF));
    file->putChar(char(size.height() & 0xFF));
    file->putChar(char((size.height() >> 8) & 0xFF));
    file->write("\xF7", 1);
    file->putChar(char(0));
    file->putChar(char(0));
    for (const quint32 color : paletteTable)
    {
        file->putChar(char((color >> 16) & 0xFF));
        file->putChar(char((color >> 8) & 0xFF));
        file->putChar(char(color & 0xFF));
    }
    if (playLoop)
    {
        file->putChar(char(0x21));
        file->write("\xFF", 1);
        file->putChar(char(11));
        file->write("NETSCAPE2.0", 11);
        file->putChar(char(3));
        file->putChar(char(1));
        file->putChar(char(0));
        file->putChar(char(0));
        file->putChar(char(0));
    }
    if (file->error() != QFileDevice::NoError)
    {
        file->close();
        QFile::remove(path);
        return;
    }
    size_ = size;
    file_ = file.release();
}

SnapCoveGifExporter::StreamWriter::~StreamWriter()
{
    delete file_;
}

void SnapCoveGifExporter::StreamWriter::abort()
{
    failed_ = true;
    if (file_)
    {
        file_->close();
    }
}

SnapCoveGifExporter::StreamWriter::StreamWriter(StreamWriter&& other) noexcept
    : file_(other.file_), size_(other.size_), previous_(std::move(other.previous_)),
      hasPrevious_(other.hasPrevious_), failed_(other.failed_)
{
    other.file_ = nullptr;
    other.hasPrevious_ = false;
    other.failed_ = true;
}

SnapCoveGifExporter::StreamWriter&
SnapCoveGifExporter::StreamWriter::operator=(StreamWriter&& other) noexcept
{
    if (this != &other)
    {
        delete file_;
        file_ = other.file_;
        size_ = other.size_;
        previous_ = std::move(other.previous_);
        hasPrevious_ = other.hasPrevious_;
        failed_ = other.failed_;
        other.file_ = nullptr;
        other.hasPrevious_ = false;
        other.failed_ = true;
    }
    return *this;
}

bool SnapCoveGifExporter::StreamWriter::writeFrame(const QVector<quint8>& indices, int delayMs)
{
    if (!file_ || failed_)
    {
        return false;
    }
    if (size_.width() <= 0 || size_.height() <= 0 ||
        qint64(indices.size()) != qint64(size_.width()) * size_.height())
    {
        failed_ = true;
        return false;
    }
    if (hasPrevious_ && previous_.size() != indices.size())
    {
        hasPrevious_ = false;
        previous_.clear();
    }
    const int bitsPerPixel = 8;
    file_->putChar(char(0x21));
    file_->write("\xF9", 1);
    file_->putChar(char(4));
    const int delayCs = std::clamp(delayMs / 10, 2, 655);
    file_->putChar(char(0x04));
    file_->putChar(char(delayCs & 0xFF));
    file_->putChar(char((delayCs >> 8) & 0xFF));
    file_->putChar(char(0));
    file_->putChar(char(0));

    int minX = size_.width();
    int minY = size_.height();
    int maxX = -1;
    int maxY = -1;
    if (!hasPrevious_)
    {
        minX = minY = 0;
        maxX = size_.width() - 1;
        maxY = size_.height() - 1;
    }
    else
    {
        for (int y = 0; y < size_.height(); ++y)
        {
            const quint8* currentRow = indices.constData() + size_t(y) * size_t(size_.width());
            const quint8* previousRow = previous_.constData() + size_t(y) * size_t(size_.width());
            for (int x = 0; x < size_.width(); ++x)
            {
                if (currentRow[x] != previousRow[x])
                {
                    minX = std::min(minX, x);
                    maxX = std::max(maxX, x);
                    minY = std::min(minY, y);
                    maxY = std::max(maxY, y);
                }
            }
        }
        if (maxX < 0)
        {
            minX = minY = 0;
            maxX = maxY = 0;
        }
    }
    const int width = maxX - minX + 1;
    const int height = maxY - minY + 1;

    file_->putChar(char(0x2C));
    file_->putChar(char(minX & 0xFF));
    file_->putChar(char((minX >> 8) & 0xFF));
    file_->putChar(char(minY & 0xFF));
    file_->putChar(char((minY >> 8) & 0xFF));
    file_->putChar(char(width & 0xFF));
    file_->putChar(char((width >> 8) & 0xFF));
    file_->putChar(char(height & 0xFF));
    file_->putChar(char((height >> 8) & 0xFF));
    file_->putChar(char(0));

    QVector<quint8> subImage;
    subImage.reserve(width * height);
    for (int y = minY; y <= maxY; ++y)
    {
        const quint8* row = indices.constData() + size_t(y) * size_t(size_.width());
        for (int x = minX; x <= maxX; ++x)
        {
            subImage.append(row[x]);
        }
    }
    const std::vector<quint8> compressed = snapCoveLzwCompress(subImage, bitsPerPixel);

    file_->putChar(char(bitsPerPixel));
    size_t offset = 0;
    while (offset < compressed.size())
    {
        const size_t chunk = std::min<size_t>(255, compressed.size() - offset);
        file_->putChar(char(chunk));
        file_->write(reinterpret_cast<const char*>(compressed.data() + offset), qint64(chunk));
        offset += chunk;
    }
    file_->putChar(char(0));

    previous_ = indices;
    hasPrevious_ = true;
    if (file_->error() != QFileDevice::NoError)
    {
        failed_ = true;
        return false;
    }
    return true;
}

bool SnapCoveGifExporter::StreamWriter::finish(QString* error)
{
    if (!file_)
    {
        if (error)
        {
            *error = QStringLiteral("无法创建 GIF 文件");
        }
        return false;
    }
    file_->putChar(char(0x3B));
    file_->flush();
    if (failed_ || file_->error() != QFileDevice::NoError)
    {
        if (error)
        {
            *error = QStringLiteral("GIF 写入失败: %1").arg(file_->fileName());
        }
        const QString path = file_->fileName();
        file_->close();
        QFile::remove(path);
        return false;
    }
    return true;
}

bool SnapCoveGifExporter::exportGif(const QString& path, int qualityLevel, bool playLoop,
                                    int targetFps, const SnapCoveRecordSession& session,
                                    const SnapCoveEventTrackWriter& eventTrack,
                                    const SnapCoveRecordConfig& config,
                                    const std::function<bool(int, int)>& progress,
                                    const std::function<bool()>& cancelled, QString* error)
{
    if (error)
    {
        error->clear();
    }
    SnapCoveIntermediateTrackReader reader;
    if (!reader.open(session.directory, error))
    {
        return false;
    }
    const qint64 logicalCount = reader.logicalCount();
    if (logicalCount <= 0)
    {
        if (error)
        {
            *error = QStringLiteral("录制内容为空");
        }
        return false;
    }

    const int fps = targetFps > 0 ? std::clamp(targetFps, 5, 30) : snapCoveGifFps(qualityLevel);
    const qint64 stepMs = std::max<qint64>(1, 1000 / fps);
    const qint64 timelineEnd = std::max<qint64>(
        session.durationMs, reader.timestampAt(reader.logicalCount() - 1) + stepMs);
    QVector<qint64> sampleTimes;
    for (qint64 t = 0; t < timelineEnd; t += stepMs)
    {
        sampleTimes.append(t);
    }
    if (sampleTimes.isEmpty())
    {
        sampleTimes.append(0);
    }

    SnapCoveCameraTrackReader cameraTrack;
    if (config.cameraEnabled)
    {
        cameraTrack.load(QDir(session.directory).filePath(QStringLiteral("camera_record.dat")));
    }

    const QSize sourceSize = reader.frameSize().isValid() ? reader.frameSize() : session.frameSize;
    const QSize outputSize = snapCoveGifOutputSize(sourceSize, qualityLevel);
    if (!outputSize.isValid() || outputSize.width() <= 0 || outputSize.height() <= 0 ||
        outputSize.width() > 65535 || outputSize.height() > 65535)
    {
        if (error)
        {
            *error = QStringLiteral("GIF 输出尺寸无效");
        }
        return false;
    }

    const SnapCoveEventTrackSnapshot eventSnapshot = eventTrack.snapshot();
    const auto renderAt = [&](qint64 sampleTime, qint64 nextTime, qint64* previousPhysical,
                              QImage* previousFrame, QImage* output, QString* renderError)
    {
        const qint64 logical = snapCoveLogicalIndexAt(reader, sampleTime);
        QImage frame = snapCoveDecodeFrameCached(reader, logical, previousPhysical, previousFrame,
                                                 renderError);
        if (frame.isNull())
        {
            return false;
        }
        frame = SnapCoveRecordEffects::apply(frame, eventSnapshot, sampleTime,
                                             std::max(nextTime, sampleTime + 1), session, &config);
        if (!cameraTrack.isEmpty())
        {
            const QImage cameraFrame = cameraTrack.frameAt(sampleTime);
            if (!cameraFrame.isNull())
            {
                SnapCoveRecordEffects::drawCameraOverlay(&frame, cameraFrame, config);
            }
        }
        if (frame.size() != outputSize)
        {
            frame = frame.scaled(outputSize, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
        }
        if (frame.isNull())
        {
            if (renderError)
            {
                *renderError = QStringLiteral("GIF 帧缩放失败");
            }
            return false;
        }
        *output = frame.convertToFormat(QImage::Format_RGB32);
        return true;
    };

    QVector<SnapCoveColorBin> bins(32 * 32 * 32);
    {
        const int paletteSampleCount = std::min<int>(32, int(sampleTimes.size()));
        QImage previousSample;
        QImage previousDecoded;
        qint64 previousPhysical = -1;
        for (int s = 0; s < paletteSampleCount; ++s)
        {
            if (cancelled && cancelled())
            {
                if (error)
                {
                    *error = QStringLiteral("导出已取消");
                }
                return false;
            }
            const int index =
                paletteSampleCount <= 1
                    ? 0
                    : int(qint64(s) * (sampleTimes.size() - 1) / (paletteSampleCount - 1));
            const qint64 sampleTime = sampleTimes.at(index);
            const qint64 nextTime =
                index + 1 < sampleTimes.size() ? sampleTimes.at(index + 1) : timelineEnd;
            QImage sample;
            QString renderError;
            if (!renderAt(sampleTime, nextTime, &previousPhysical, &previousDecoded, &sample,
                          &renderError))
            {
                if (error)
                {
                    *error =
                        renderError.isEmpty() ? QStringLiteral("GIF 调色板采样失败") : renderError;
                }
                return false;
            }
            snapCoveAccumulateFrame(sample, s == 0 ? nullptr : &previousSample, &bins);
            previousSample = sample;
            if (progress)
            {
                const int percent = int((qint64(s) + 1) * 10 / qint64(paletteSampleCount));
                if (!progress(percent, int(SnapCoveRecordExportStage::VideoTrack)))
                {
                    if (error)
                    {
                        *error = QStringLiteral("导出已取消");
                    }
                    return false;
                }
            }
        }
    }
    const QVector<quint32> palette = snapCoveBuildPaletteFromBins(bins, qualityLevel);
    const QVector<quint8> lookupTable = snapCoveBuildLookupTable(palette);

    StreamWriter writer(path, outputSize, palette, playLoop);
    if (!writer.isValid())
    {
        QFile::remove(path);
        if (error)
        {
            *error = QStringLiteral("无法创建 GIF: %1").arg(path);
        }
        return false;
    }
    const auto discardOnFailure = [&writer, &path]()
    {
        writer.abort();
        QFile::remove(path);
    };
    QVector<quint8> indices;
    QImage previous;
    qint64 previousPhysical = -1;
    for (int i = 0; i < sampleTimes.size(); ++i)
    {
        if (cancelled && cancelled())
        {
            if (error)
            {
                *error = QStringLiteral("导出已取消");
            }
            discardOnFailure();
            return false;
        }
        const qint64 nextTime = i + 1 < sampleTimes.size() ? sampleTimes.at(i + 1) : timelineEnd;
        QImage frame;
        QString renderError;
        if (!renderAt(sampleTimes.at(i), nextTime, &previousPhysical, &previous, &frame,
                      &renderError))
        {
            if (error && error->isEmpty())
            {
                *error = renderError.isEmpty() ? QStringLiteral("GIF 帧解码失败") : renderError;
            }
            discardOnFailure();
            return false;
        }

        const float ditherStrength = snapCoveGifDitherStrength(qualityLevel);
        if (ditherStrength > 0.0f)
        {
            snapCoveQuantizePixelsDithered(frame, palette, lookupTable, ditherStrength, indices);
        }
        else
        {
            snapCoveQuantizePixels(frame, lookupTable, indices);
        }
        if (!writer.writeFrame(indices, int(stepMs)))
        {
            if (error && error->isEmpty())
            {
                *error = QStringLiteral("GIF 写入失败: %1").arg(path);
            }
            discardOnFailure();
            return false;
        }

        if (progress)
        {
            const int percent = 10 + int((qint64(i) + 1) * 85 / qint64(sampleTimes.size()));
            if (!progress(percent, int(SnapCoveRecordExportStage::VideoTrack)))
            {
                if (error)
                {
                    *error = QStringLiteral("导出已取消");
                }
                discardOnFailure();
                return false;
            }
        }
    }

    if (!writer.finish(error))
    {
        QFile::remove(path);
        return false;
    }
    if (progress)
    {
        progress(100, int(SnapCoveRecordExportStage::Complete));
    }
    return true;
}

}
