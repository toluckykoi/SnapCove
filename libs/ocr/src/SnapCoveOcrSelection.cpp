// @Author      ：幸运锦鲤
// @Time        : 2026-12-05
// @version     : C++
// @Update time : 2026-12-23
// @Description : OCR 字符选取、范围查询与文本提取实现

#include <snapcove/SnapCoveOcrSelection.h>

#include <QHash>
#include <QLineF>
#include <QSet>

#include <algorithm>
#include <cmath>

namespace snapcove
{

namespace
{

bool snapCoveIsCjk(char32_t codepoint)
{
    return (codepoint >= 0x2E80 && codepoint <= 0x9FFF) ||
           (codepoint >= 0xF900 && codepoint <= 0xFAFF) ||
           (codepoint >= 0xFF00 && codepoint <= 0xFFEF) ||
           (codepoint >= 0x20000 && codepoint <= 0x2FA1F);
}

bool snapCoveIsSpace(char32_t codepoint)
{
    if (codepoint > 0xFFFF)
    {
        return false;
    }
    return QChar(static_cast<ushort>(codepoint)).isSpace();
}

bool snapCoveIsWordLike(const QString& text)
{
    if (text.isEmpty())
    {
        return false;
    }
    const QVector<uint> codepoints = text.toUcs4();
    for (uint codepoint : codepoints)
    {
        const QChar character =
            codepoint <= 0xFFFF ? QChar(static_cast<ushort>(codepoint)) : QChar();
        if (codepoint > 0xFFFF)
        {
            return false;
        }
        if (!character.isLetterOrNumber() && character != QLatin1Char('_') &&
            character != QLatin1Char('\'') && character != QLatin1Char('-'))
        {
            return false;
        }
    }
    return true;
}

struct LineCharMap
{
    QVector<int> codepointIndices;
    bool aligned = false;
};

LineCharMap snapCoveLineCharMap(const SnapCoveOcrLine& line)
{
    LineCharMap map;
    const QVector<uint> codepoints = line.text.toUcs4();
    for (int index = 0; index < codepoints.size(); ++index)
    {
        if (!snapCoveIsSpace(codepoints.at(index)))
        {
            map.codepointIndices.append(index);
        }
    }
    map.aligned = map.codepointIndices.size() == line.chars.size();
    return map;
}

bool snapCoveHasSpaceBetween(const SnapCoveOcrLine& line, int a, int b)
{
    if (a < 0 || b < 0 || a >= line.chars.size() || b >= line.chars.size())
    {
        return true;
    }
    const LineCharMap map = snapCoveLineCharMap(line);
    if (!map.aligned)
    {
        return false;
    }
    const int first = std::min(map.codepointIndices.at(a), map.codepointIndices.at(b));
    const int last = std::max(map.codepointIndices.at(a), map.codepointIndices.at(b));
    const QVector<uint> codepoints = line.text.toUcs4();
    for (int index = first + 1; index < last; ++index)
    {
        if (snapCoveIsSpace(codepoints.at(index)))
        {
            return true;
        }
    }
    return false;
}

QString snapCoveLineTextForRange(const SnapCoveOcrLine& line, int firstCharacter, int lastCharacter)
{
    if (line.chars.isEmpty())
    {
        return line.text;
    }
    const int lastIndex = int(line.chars.size()) - 1;
    firstCharacter = std::clamp(firstCharacter, 0, lastIndex);
    lastCharacter = std::clamp(lastCharacter, firstCharacter, lastIndex);

    const LineCharMap map = snapCoveLineCharMap(line);
    if (map.aligned)
    {
        const QVector<uint> codepoints = line.text.toUcs4();
        const int start = map.codepointIndices.at(firstCharacter);
        const int end = map.codepointIndices.at(lastCharacter);
        return QString::fromUcs4(reinterpret_cast<const char32_t*>(codepoints.constData() + start),
                                 end - start + 1);
    }

    QString text;
    double previousRight = 0.0;
    double previousHeight = 1.0;
    bool havePrevious = false;
    for (int index = firstCharacter; index <= lastCharacter; ++index)
    {
        const SnapCoveOcrChar& character = line.chars.at(index);
        if (havePrevious && snapCoveIsWordLike(character.text) &&
            character.box.left() - previousRight >
                0.35 * std::max(previousHeight, character.box.height()))
        {
            text.append(QLatin1Char(' '));
        }
        text.append(character.text);
        previousRight = character.box.right();
        previousHeight = character.box.height();
        havePrevious = true;
    }
    return text;
}

bool snapCoveCharHit(const QRectF& character, const QRectF& rect)
{
    if (character.isEmpty() || rect.isEmpty())
    {
        return false;
    }
    if (character.contains(rect.center()))
    {
        return true;
    }
    const QRectF intersection = character.intersected(rect);
    if (!intersection.isValid())
    {
        return false;
    }
    const double widthRatio = intersection.width() / std::max(1.0, character.width());
    const double heightRatio = intersection.height() / std::max(1.0, character.height());
    const bool horizontalHit = widthRatio >= 0.3 || (rect.width() < 0.4 * character.width() &&
                                                     rect.center().x() >= character.left() - 1.0 &&
                                                     rect.center().x() <= character.right() + 1.0);
    const bool verticalHit = heightRatio >= 0.22 || (rect.height() < 0.4 * character.height() &&
                                                     rect.center().y() >= character.top() - 1.0 &&
                                                     rect.center().y() <= character.bottom() + 1.0);
    return horizontalHit && verticalHit;
}

struct SnapCoveOcrCaret
{
    int line = -1;
    int character = -1;
};

double snapCoveBoxDistanceSquared(const QRectF& box, const QPointF& point)
{
    const double dx = point.x() < box.left()
                          ? box.left() - point.x()
                          : (point.x() > box.right() ? point.x() - box.right() : 0.0);
    const double dy = point.y() < box.top()
                          ? box.top() - point.y()
                          : (point.y() > box.bottom() ? point.y() - box.bottom() : 0.0);
    return dx * dx + dy * dy;
}

SnapCoveOcrCaret snapCoveOcrCaretAt(const SnapCoveOcrResult& result, const QPointF& point)
{
    SnapCoveOcrCaret caret;
    if (result.lines.isEmpty())
    {
        return caret;
    }
    double nearestLine = 1e18;
    for (int lineIndex = 0; lineIndex < result.lines.size(); ++lineIndex)
    {
        const double distance =
            snapCoveBoxDistanceSquared(result.lines.at(lineIndex).box, point);
        if (distance < nearestLine)
        {
            nearestLine = distance;
            caret.line = lineIndex;
        }
    }
    if (caret.line < 0)
    {
        return caret;
    }

    const SnapCoveOcrLine& line = result.lines.at(caret.line);
    if (line.chars.isEmpty())
    {
        return caret;
    }
    int hit = -1;
    double nearestCharacter = 1e18;
    for (int index = 0; index < line.chars.size(); ++index)
    {
        const QRectF box = line.chars.at(index).box;
        if (box.adjusted(-1.0, -1.0, 1.0, 1.0).contains(point))
        {
            hit = index;
            break;
        }
        const QPointF center = box.center();
        const double dx = center.x() - point.x();
        const double dy = center.y() - point.y();
        const double distance = dx * dx + dy * dy;
        if (distance < nearestCharacter)
        {
            nearestCharacter = distance;
            hit = index;
        }
    }
    caret.character = std::max(0, hit);
    return caret;
}

int snapCoveCompareCaret(const SnapCoveOcrCaret& first, const SnapCoveOcrCaret& second)
{
    if (first.line != second.line)
    {
        return first.line < second.line ? -1 : 1;
    }
    if (first.character == second.character)
    {
        return 0;
    }
    return first.character < second.character ? -1 : 1;
}

}

QVector<SnapCoveOcrCharRef> snapCoveOcrCharsInRect(const SnapCoveOcrResult& result,
                                                   const QRectF& rect)
{
    QVector<SnapCoveOcrCharRef> selected;
    if (rect.isEmpty())
    {
        return selected;
    }
    for (int lineIndex = 0; lineIndex < result.lines.size(); ++lineIndex)
    {
        const SnapCoveOcrLine& line = result.lines.at(lineIndex);
        if (!line.box.intersects(rect) && !line.box.contains(rect.center()))
        {
            continue;
        }
        if (line.chars.isEmpty())
        {
            SnapCoveOcrCharRef ref;
            ref.line = lineIndex;
            ref.box = line.box;
            ref.text = line.text;
            selected.append(ref);
            continue;
        }
        int addedForLine = 0;
        for (int characterIndex = 0; characterIndex < line.chars.size(); ++characterIndex)
        {
            const SnapCoveOcrChar& character = line.chars.at(characterIndex);
            if (!snapCoveCharHit(character.box, rect))
            {
                continue;
            }
            SnapCoveOcrCharRef ref;
            ref.line = lineIndex;
            ref.character = characterIndex;
            ref.box = character.box;
            ref.text = character.text;
            selected.append(ref);
            ++addedForLine;
        }
        if (addedForLine == 0)
        {
            const QRectF intersection = line.box.intersected(rect);
            const double lineArea = std::max(1.0, line.box.width() * line.box.height());
            if (intersection.isValid() &&
                intersection.width() * intersection.height() >= 0.45 * lineArea)
            {
                for (int characterIndex = 0; characterIndex < line.chars.size(); ++characterIndex)
                {
                    const SnapCoveOcrChar& character = line.chars.at(characterIndex);
                    SnapCoveOcrCharRef ref;
                    ref.line = lineIndex;
                    ref.character = characterIndex;
                    ref.box = character.box;
                    ref.text = character.text;
                    selected.append(ref);
                }
            }
        }
    }
    return selected;
}

QVector<SnapCoveOcrCharRef> snapCoveOcrCharsInRange(const SnapCoveOcrResult& result,
                                                    const QPointF& anchorPoint,
                                                    const QPointF& focusPoint)
{
    QVector<SnapCoveOcrCharRef> selected;
    if (result.lines.isEmpty())
    {
        return selected;
    }
    SnapCoveOcrCaret anchor = snapCoveOcrCaretAt(result, anchorPoint);
    SnapCoveOcrCaret focus = snapCoveOcrCaretAt(result, focusPoint);
    if (anchor.line < 0 || focus.line < 0)
    {
        return selected;
    }
    if (snapCoveCompareCaret(focus, anchor) < 0)
    {
        std::swap(anchor, focus);
    }

    for (int lineIndex = anchor.line; lineIndex <= focus.line; ++lineIndex)
    {
        const SnapCoveOcrLine& line = result.lines.at(lineIndex);
        if (line.chars.isEmpty())
        {
            SnapCoveOcrCharRef ref;
            ref.line = lineIndex;
            ref.box = line.box;
            ref.text = line.text;
            selected.append(ref);
            continue;
        }
        const int lastIndex = int(line.chars.size()) - 1;
        int firstCharacter = 0;
        int lastCharacter = lastIndex;
        if (lineIndex == anchor.line)
        {
            firstCharacter = std::clamp(anchor.character, 0, lastIndex);
        }
        if (lineIndex == focus.line)
        {
            lastCharacter = std::clamp(focus.character, 0, lastIndex);
        }
        for (int index = firstCharacter; index <= lastCharacter; ++index)
        {
            SnapCoveOcrCharRef ref;
            ref.line = lineIndex;
            ref.character = index;
            ref.box = line.chars.at(index).box;
            ref.text = line.chars.at(index).text;
            selected.append(ref);
        }
    }
    return selected;
}

QVector<SnapCoveOcrCharRef> snapCoveOcrWordAt(const SnapCoveOcrResult& result, const QPointF& point)
{
    QVector<SnapCoveOcrCharRef> selected;
    for (int lineIndex = 0; lineIndex < result.lines.size(); ++lineIndex)
    {
        const SnapCoveOcrLine& line = result.lines.at(lineIndex);
        if (!line.box.adjusted(-2.0, -2.0, 2.0, 2.0).contains(point))
        {
            continue;
        }
        if (line.chars.isEmpty())
        {
            SnapCoveOcrCharRef ref;
            ref.line = lineIndex;
            ref.box = line.box;
            ref.text = line.text;
            selected.append(ref);
            return selected;
        }
        int hit = -1;
        double nearest = 1e9;
        for (int index = 0; index < line.chars.size(); ++index)
        {
            const QRectF box = line.chars.at(index).box;
            if (box.adjusted(-2.0, -2.0, 2.0, 2.0).contains(point))
            {
                hit = index;
                nearest = 0.0;
                break;
            }
            const QPointF center = box.center();
            const double distance = QLineF(center, point).length();
            if (distance < nearest)
            {
                nearest = distance;
                hit = index;
            }
        }
        if (hit < 0 || nearest > 6.0)
        {
            continue;
        }
        const SnapCoveOcrChar& character = line.chars.at(hit);
        QVector<uint> codepoints = character.text.toUcs4();
        if (!codepoints.isEmpty() && snapCoveIsCjk(codepoints.constFirst()))
        {
            SnapCoveOcrCharRef ref;
            ref.line = lineIndex;
            ref.character = hit;
            ref.box = character.box;
            ref.text = character.text;
            selected.append(ref);
            return selected;
        }
        if (!snapCoveIsWordLike(character.text))
        {
            SnapCoveOcrCharRef ref;
            ref.line = lineIndex;
            ref.character = hit;
            ref.box = character.box;
            ref.text = character.text;
            selected.append(ref);
            return selected;
        }
        int first = hit;
        int last = hit;
        const double height = std::max(1.0, character.box.height());
        while (first > 0 && snapCoveIsWordLike(line.chars.at(first - 1).text) &&
               !snapCoveHasSpaceBetween(line, first - 1, first) &&
               character.box.left() - line.chars.at(first - 1).box.right() <= 0.7 * height)
        {
            --first;
        }
        while (last + 1 < line.chars.size() && snapCoveIsWordLike(line.chars.at(last + 1).text) &&
               !snapCoveHasSpaceBetween(line, last, last + 1) &&
               line.chars.at(last + 1).box.left() - line.chars.at(last).box.right() <= 0.7 * height)
        {
            ++last;
        }
        for (int index = first; index <= last; ++index)
        {
            SnapCoveOcrCharRef ref;
            ref.line = lineIndex;
            ref.character = index;
            ref.box = line.chars.at(index).box;
            ref.text = line.chars.at(index).text;
            selected.append(ref);
        }
        return selected;
    }
    return selected;
}

QString snapCoveOcrTextForChars(const SnapCoveOcrResult& result,
                                const QVector<SnapCoveOcrCharRef>& chars)
{
    if (chars.isEmpty())
    {
        return {};
    }
    QHash<int, QVector<SnapCoveOcrCharRef>> byLine;
    for (const SnapCoveOcrCharRef& ref : chars)
    {
        if (ref.line >= 0 && ref.line < result.lines.size())
        {
            byLine[ref.line].append(ref);
        }
    }

    QStringList lines;
    for (int lineIndex = 0; lineIndex < result.lines.size(); ++lineIndex)
    {
        auto it = byLine.constFind(lineIndex);
        if (it == byLine.constEnd() || it->isEmpty())
        {
            continue;
        }
        const SnapCoveOcrLine& line = result.lines.at(lineIndex);
        QString text;
        bool lineOnly = false;
        for (const SnapCoveOcrCharRef& ref : *it)
        {
            if (ref.character < 0)
            {
                lineOnly = true;
                break;
            }
        }
        if (lineOnly)
        {
            text = line.text;
        }
        else
        {
            QVector<int> indices;
            indices.reserve(it->size());
            for (const SnapCoveOcrCharRef& ref : *it)
            {
                indices.append(ref.character);
            }
            std::sort(indices.begin(), indices.end());
            text = snapCoveLineTextForRange(line, indices.constFirst(), indices.constLast());
        }
        text = text.trimmed();
        if (!text.isEmpty())
        {
            lines.append(text);
        }
    }
    return lines.join(QLatin1Char('\n'));
}

bool snapCoveOcrContainsTextAt(const SnapCoveOcrResult& result, const QPointF& point)
{
    if (result.lines.isEmpty())
    {
        return false;
    }
    return !snapCoveOcrWordAt(result, point).isEmpty();
}

}
