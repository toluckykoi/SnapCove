// @Author      ：幸运锦鲤
// @Time        : 2026-12-05
// @version     : C++
// @Update time : 2026-12-23
// @Description : OCR 类型与阅读顺序排序辅助实现

#include <snapcove/SnapCoveOcrTypes.h>

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonParseError>
#include <QJsonValue>

#include <algorithm>
#include <cmath>

namespace snapcove
{

namespace
{

QJsonArray snapCoveRectToJson(const QRectF& rect)
{
    QJsonArray array;
    array.append(std::round(rect.x() * 100.0) / 100.0);
    array.append(std::round(rect.y() * 100.0) / 100.0);
    array.append(std::round(rect.width() * 100.0) / 100.0);
    array.append(std::round(rect.height() * 100.0) / 100.0);
    return array;
}

QRectF snapCoveRectFromJson(const QJsonValue& value)
{
    if (!value.isArray())
    {
        return {};
    }
    const QJsonArray array = value.toArray();
    if (array.size() < 4)
    {
        return {};
    }
    return QRectF(array.at(0).toDouble(), array.at(1).toDouble(), array.at(2).toDouble(),
                  array.at(3).toDouble());
}

double snapCoveMedianHeight(const QVector<SnapCoveOcrLine>& lines)
{
    QVector<double> heights;
    heights.reserve(lines.size());
    for (const SnapCoveOcrLine& line : lines)
    {
        if (line.box.height() > 0.0)
        {
            heights.append(line.box.height());
        }
    }
    if (heights.isEmpty())
    {
        return 1.0;
    }
    std::sort(heights.begin(), heights.end());
    return std::max(1.0, heights.at(heights.size() / 2));
}

bool snapCoveRectVerticalOverlap(const QRectF& a, const QRectF& b)
{
    const double top = std::max(a.top(), b.top());
    const double bottom = std::min(a.bottom(), b.bottom());
    if (bottom <= top)
    {
        return false;
    }
    const double smallest = std::max(1.0, std::min(a.height(), b.height()));
    return (bottom - top) / smallest >= 0.35;
}

}

bool SnapCoveOcrResult::isEmpty() const
{
    for (const SnapCoveOcrLine& line : lines)
    {
        if (!line.text.trimmed().isEmpty())
        {
            return false;
        }
    }
    return true;
}

QString SnapCoveOcrResult::fullText() const
{
    QStringList parts;
    parts.reserve(lines.size());
    for (const SnapCoveOcrLine& line : lines)
    {
        const QString text = line.text.trimmed();
        if (!text.isEmpty())
        {
            parts.append(text);
        }
    }
    return parts.join(QLatin1Char('\n'));
}

QJsonObject SnapCoveOcrResult::toJson() const
{
    QJsonObject root;
    root.insert(QStringLiteral("version"), 1);
    root.insert(QStringLiteral("sourceWidth"), sourceSize.width());
    root.insert(QStringLiteral("sourceHeight"), sourceSize.height());
    root.insert(QStringLiteral("inverted"), inverted);

    QJsonArray lineArray;
    for (const SnapCoveOcrLine& line : lines)
    {
        QJsonObject lineObject;
        lineObject.insert(QStringLiteral("box"), snapCoveRectToJson(line.box));
        lineObject.insert(QStringLiteral("text"), line.text);
        lineObject.insert(QStringLiteral("confidence"), double(line.confidence));

        QJsonArray charArray;
        for (const SnapCoveOcrChar& character : line.chars)
        {
            QJsonObject charObject;
            charObject.insert(QStringLiteral("box"), snapCoveRectToJson(character.box));
            charObject.insert(QStringLiteral("text"), character.text);
            charObject.insert(QStringLiteral("confidence"), double(character.confidence));
            charArray.append(charObject);
        }
        lineObject.insert(QStringLiteral("chars"), charArray);
        lineArray.append(lineObject);
    }
    root.insert(QStringLiteral("lines"), lineArray);
    return root;
}

QString SnapCoveOcrResult::toJsonString() const
{
    return QString::fromUtf8(QJsonDocument(toJson()).toJson(QJsonDocument::Compact));
}

SnapCoveOcrResult SnapCoveOcrResult::fromJson(const QJsonObject& object, bool* ok)
{
    SnapCoveOcrResult result;
    bool valid = true;
    result.sourceSize = QSize(object.value(QStringLiteral("sourceWidth")).toInt(),
                              object.value(QStringLiteral("sourceHeight")).toInt());
    result.inverted = object.value(QStringLiteral("inverted")).toBool(false);

    const QJsonValue lineValue = object.value(QStringLiteral("lines"));
    if (!lineValue.isArray())
    {
        valid = false;
    }
    else
    {
        const QJsonArray lineArray = lineValue.toArray();
        result.lines.reserve(lineArray.size());
        for (const QJsonValue& value : lineArray)
        {
            if (!value.isObject())
            {
                continue;
            }
            const QJsonObject lineObject = value.toObject();
            SnapCoveOcrLine line;
            line.box = snapCoveRectFromJson(lineObject.value(QStringLiteral("box")));
            line.text = lineObject.value(QStringLiteral("text")).toString();
            line.confidence = float(lineObject.value(QStringLiteral("confidence")).toDouble());
            const QJsonArray charArray = lineObject.value(QStringLiteral("chars")).toArray();
            line.chars.reserve(charArray.size());
            for (const QJsonValue& charValue : charArray)
            {
                if (!charValue.isObject())
                {
                    continue;
                }
                const QJsonObject charObject = charValue.toObject();
                SnapCoveOcrChar character;
                character.box = snapCoveRectFromJson(charObject.value(QStringLiteral("box")));
                character.text = charObject.value(QStringLiteral("text")).toString();
                character.confidence =
                    float(charObject.value(QStringLiteral("confidence")).toDouble());
                line.chars.append(character);
            }
            if (!line.text.trimmed().isEmpty())
            {
                result.lines.append(line);
            }
        }
    }
    if (ok)
    {
        *ok = valid;
    }
    return result;
}

SnapCoveOcrResult SnapCoveOcrResult::fromJsonString(const QString& json, bool* ok)
{
    QJsonParseError parseError;
    const QJsonDocument document = QJsonDocument::fromJson(json.toUtf8(), &parseError);
    if (parseError.error != QJsonParseError::NoError || !document.isObject())
    {
        if (ok)
        {
            *ok = false;
        }
        return {};
    }
    return fromJson(document.object(), ok);
}

void snapCoveOcrSortReadingOrder(SnapCoveOcrResult* result)
{
    if (!result || result->lines.size() < 2)
    {
        return;
    }
    const double medianHeight = snapCoveMedianHeight(result->lines);
    const double rowTolerance = std::max(1.0, medianHeight * 0.55);

    struct Row
    {
        QRectF bounds;
        QVector<int> indices;
    };

    QVector<Row> rows;
    for (int index = 0; index < result->lines.size(); ++index)
    {
        const SnapCoveOcrLine& line = result->lines.at(index);
        int bestRow = -1;
        double bestDistance = 0.0;
        for (int rowIndex = 0; rowIndex < rows.size(); ++rowIndex)
        {
            const Row& row = rows.at(rowIndex);
            if (!snapCoveRectVerticalOverlap(line.box, row.bounds))
            {
                continue;
            }
            const double distance = std::abs(line.box.center().y() - row.bounds.center().y());
            if (distance <= rowTolerance && (bestRow < 0 || distance < bestDistance))
            {
                bestRow = rowIndex;
                bestDistance = distance;
            }
        }
        if (bestRow < 0)
        {
            Row row;
            row.bounds = line.box;
            row.indices.append(index);
            rows.append(row);
        }
        else
        {
            Row& row = rows[bestRow];
            row.bounds = row.bounds.united(line.box);
            row.indices.append(index);
        }
    }

    std::sort(rows.begin(), rows.end(),
              [](const Row& a, const Row& b)
              {
                  if (std::abs(a.bounds.top() - b.bounds.top()) < 0.5)
                  {
                      return a.bounds.left() < b.bounds.left();
                  }
                  return a.bounds.top() < b.bounds.top();
              });

    QVector<SnapCoveOcrLine> sorted;
    sorted.reserve(result->lines.size());
    for (Row& row : rows)
    {
        std::sort(row.indices.begin(), row.indices.end(),
                  [result](int a, int b)
                  {
                      const QRectF& left = result->lines.at(a).box;
                      const QRectF& right = result->lines.at(b).box;
                      if (std::abs(left.left() - right.left()) < 1.0)
                      {
                          return left.top() < right.top();
                      }
                      return left.left() < right.left();
                  });
        for (int index : row.indices)
        {
            sorted.append(result->lines.at(index));
        }
    }
    result->lines = sorted;
}

}
