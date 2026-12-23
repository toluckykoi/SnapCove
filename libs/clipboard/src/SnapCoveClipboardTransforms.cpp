// @Author      ：幸运锦鲤
// @Time        : 2026-11-30
// @version     : C++
// @Update time : 2026-12-23
// @Description : 剪贴板文本大小写与空白转换工具实现

#include <snapcove/SnapCoveClipboardTransforms.h>

#include <QDateTime>
#include <QRegularExpression>
#include <QStringList>

#include <algorithm>
#include <random>
#include <vector>

namespace snapcove
{

namespace snapCoveClipboardTransforms
{

namespace
{

QString snapCoveApplySentenceCase(const QString& text)
{
    QString result = text.toLower();
    bool capitalizeNext = true;
    for (QChar& character : result)
    {
        if (capitalizeNext && character.isLetter())
        {
            character = character.toUpper();
            capitalizeNext = false;
            continue;
        }
        if (character == QLatin1Char('.') || character == QLatin1Char('!') ||
            character == QLatin1Char('?') || character == QLatin1Char('\n'))
        {
            capitalizeNext = true;
        }
    }
    return result;
}

QStringList snapCoveWords(const QString& text)
{
    static const QRegularExpression separator(QStringLiteral("[^\\p{L}\\p{N}]+"));
    return text.split(separator, Qt::SkipEmptyParts);
}

}

QString upper(const QString& text)
{
    return text.toUpper();
}

QString lower(const QString& text)
{
    return text.toLower();
}

QString capitalize(const QString& text)
{
    QString result = text.toLower();
    bool startOfWord = true;
    for (QChar& character : result)
    {
        if (character.isLetter())
        {
            if (startOfWord)
            {
                character = character.toUpper();
            }
            startOfWord = false;
        }
        else
        {
            startOfWord = true;
        }
    }
    return result;
}

QString sentenceCase(const QString& text)
{
    return snapCoveApplySentenceCase(text);
}

QString invertCase(const QString& text)
{
    QString result = text;
    for (QChar& character : result)
    {
        if (character.isUpper())
        {
            character = character.toLower();
        }
        else if (character.isLower())
        {
            character = character.toUpper();
        }
    }
    return result;
}

QString trimWhitespace(const QString& text)
{
    return text.trimmed();
}

QString removeLineFeeds(const QString& text)
{
    QString result = text;
    result.replace(QStringLiteral("\r\n"), QStringLiteral(" "));
    result.replace(QLatin1Char('\r'), QLatin1Char(' '));
    result.replace(QLatin1Char('\n'), QLatin1Char(' '));
    return result;
}

QString addLineFeeds(const QString& text, int count)
{
    QString result = text;
    while (result.endsWith(QLatin1Char('\n')) || result.endsWith(QLatin1Char('\r')))
    {
        result.chop(1);
    }
    result.append(QString(count > 0 ? count : 1, QLatin1Char('\n')));
    return result;
}

QString slugify(const QString& text)
{
    QString result;
    result.reserve(text.size());
    bool pendingHyphen = false;
    for (const QChar& character : text)
    {
        if (character.isLetterOrNumber())
        {
            if (pendingHyphen && !result.isEmpty())
            {
                result.append(QLatin1Char('-'));
            }
            pendingHyphen = false;
            result.append(character.toLower());
        }
        else
        {
            pendingHyphen = true;
        }
    }
    return result;
}

QString camelCase(const QString& text)
{
    const QStringList words = snapCoveWords(text);
    if (words.isEmpty())
    {
        return {};
    }
    QString result = words.first().toLower();
    for (int index = 1; index < words.size(); ++index)
    {
        QString word = words.at(index).toLower();
        if (!word.isEmpty())
        {
            word[0] = word.at(0).toUpper();
        }
        result.append(word);
    }
    return result;
}

QString typoglycemia(const QString& text)
{
    QString result;
    result.reserve(text.size());
    std::mt19937 generator(static_cast<unsigned int>(qHash(text, 0x9e3779b9u)));

    int index = 0;
    while (index < text.size())
    {
        if (!text.at(index).isLetter())
        {
            result.append(text.at(index));
            ++index;
            continue;
        }
        int end = index;
        while (end < text.size() && text.at(end).isLetter())
        {
            ++end;
        }
        const QString word = text.mid(index, end - index);
        if (word.size() <= 3)
        {
            result.append(word);
        }
        else
        {
            QString shuffled = word;
            std::vector<QChar> middle;
            middle.reserve(static_cast<size_t>(word.size() - 2));
            for (int position = 1; position < word.size() - 1; ++position)
            {
                middle.push_back(word.at(position));
            }
            std::shuffle(middle.begin(), middle.end(), generator);
            shuffled[0] = word.at(0);
            for (int position = 0; position < static_cast<int>(middle.size()); ++position)
            {
                shuffled[position + 1] = middle.at(static_cast<size_t>(position));
            }
            shuffled[shuffled.size() - 1] = word.at(word.size() - 1);
            result.append(shuffled);
        }
        index = end;
    }
    return result;
}

QString appendCurrentTime(const QString& text)
{
    const QString stamp =
        QDateTime::currentDateTime().toString(QStringLiteral("yyyy-MM-dd HH:mm:ss"));
    if (text.isEmpty())
    {
        return stamp;
    }
    return text + QLatin1Char('\n') + stamp;
}

}

}
