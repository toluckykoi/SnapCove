// @Author      ：幸运锦鲤
// @Time        : 2026-12-20
// @version     : C++
// @Update time : 2026-12-23
// @Description : 预览 HTML 清洗与字体辅助实现

#include <snapcove/SnapCovePreviewHtml.h>
#include <snapcove/SnapCovePlatformFont.h>

#include <QFontDatabase>
#include <QRegularExpression>
#include <QStringList>
#include <QTextCharFormat>
#include <QTextCursor>
#include <QTextEdit>

#include <functional>

namespace snapcove
{

namespace
{

bool snapCoveEntityEnd(const QString& text, int index, int* endIndex)
{
    if (text.at(index) != QLatin1Char('&'))
    {
        return false;
    }
    const int limit = qMin(text.size(), index + 12);
    for (int i = index + 1; i < limit; ++i)
    {
        const QChar ch = text.at(i);
        if (ch == QLatin1Char(';'))
        {
            if (i == index + 1)
            {
                return false;
            }
            if (endIndex)
            {
                *endIndex = i + 1;
            }
            return true;
        }
        if (!(ch.isLetterOrNumber() || ch == QLatin1Char('#')))
        {
            return false;
        }
    }
    return false;
}

QString snapCoveCleanFontFamily(const QString& family)
{
    QString cleaned;
    cleaned.reserve(family.size());
    for (const QChar ch : family)
    {
        if (ch.isLetterOrNumber() || ch == QLatin1Char(' ') || ch == QLatin1Char('-') ||
            ch == QLatin1Char('_') || ch == QLatin1Char('.'))
        {
            cleaned.append(ch);
        }
        else if (ch.isSpace())
        {
            cleaned.append(QLatin1Char(' '));
        }
    }
    return cleaned.simplified();
}

QStringList snapCoveFontFamilyTokens(QString value)
{
    value.replace(QStringLiteral("&quot;"), QStringLiteral("\""), Qt::CaseInsensitive);
    value.replace(QStringLiteral("&#34;"), QStringLiteral("\""));
    value.replace(QStringLiteral("&#39;"), QStringLiteral("'"));
    value.replace(QStringLiteral("&apos;"), QStringLiteral("'"), Qt::CaseInsensitive);
    QStringList tokens;
    QString current;
    QChar quote;
    for (const QChar ch : value)
    {
        if (!quote.isNull())
        {
            if (ch == quote)
            {
                quote = QChar();
            }
            else
            {
                current.append(ch);
            }
            continue;
        }
        if (ch == QLatin1Char('"') || ch == QLatin1Char('\''))
        {
            quote = ch;
            continue;
        }
        if (ch == QLatin1Char(','))
        {
            tokens.append(current.simplified());
            current.clear();
            continue;
        }
        current.append(ch);
    }
    tokens.append(current.simplified());
    tokens.removeAll(QString());
    return tokens;
}

bool snapCoveIsMonospaceToken(const QString& token)
{
    const QString lower = token.trimmed().toLower();
    if (lower.isEmpty())
    {
        return false;
    }
    static const QStringList markers{
        QStringLiteral("mono"),       QStringLiteral("courier"), QStringLiteral("consolas"),
        QStringLiteral("menlo"),      QStringLiteral("monaco"),  QStringLiteral("cascadia"),
        QStringLiteral("fixed"),      QStringLiteral("console"), QStringLiteral("inconsolata"),
        QStringLiteral("code"),       QStringLiteral("hack"),    QStringLiteral("terminal")};
    for (const QString& marker : markers)
    {
        if (lower.contains(marker))
        {
            return true;
        }
    }
    return false;
}

QString snapCoveFontFamilyForValue(const QString& value)
{
    const QStringList tokens = snapCoveFontFamilyTokens(value);
    for (const QString& token : tokens)
    {
        if (snapCoveIsMonospaceToken(token))
        {
            return snapCovePreviewFixedFontFamily();
        }
    }
    return snapCovePreviewFontFamily();
}

QString snapCoveRewriteFontFamilyDeclaration(const QString& segment)
{
    static const QRegularExpression pattern(QStringLiteral("font-family\\s*:"),
                                            QRegularExpression::CaseInsensitiveOption);
    const QRegularExpressionMatch match = pattern.match(segment);
    if (!match.hasMatch())
    {
        return segment;
    }
    return segment.left(match.capturedStart()) + match.captured(0) + QLatin1Char(' ') +
           snapCoveFontFamilyForValue(segment.mid(match.capturedEnd()));
}

QString snapCoveSanitizeStyleDeclarations(const QString& style)
{
    QString result;
    result.reserve(style.size() + 16);
    int i = 0;
    const int n = style.size();
    while (i < n)
    {
        const int start = i;
        QChar quote;
        while (i < n)
        {
            const QChar ch = style.at(i);
            if (!quote.isNull())
            {
                if (ch == quote)
                {
                    quote = QChar();
                }
                ++i;
                continue;
            }
            if (ch == QLatin1Char('"') || ch == QLatin1Char('\''))
            {
                quote = ch;
                ++i;
                continue;
            }
            int entityEnd = 0;
            if (ch == QLatin1Char('&') && snapCoveEntityEnd(style, i, &entityEnd))
            {
                i = entityEnd;
                continue;
            }
            if (ch == QLatin1Char(';') || ch == QLatin1Char('}'))
            {
                break;
            }
            ++i;
        }
        result += snapCoveRewriteFontFamilyDeclaration(style.mid(start, i - start));
        if (i < n)
        {
            result += style.at(i);
            ++i;
        }
    }
    return result;
}

QString snapCoveReplaceMatches(const QString& input, const QRegularExpression& pattern,
                               const std::function<QString(const QRegularExpressionMatch&)>& replacer)
{
    QString result;
    result.reserve(input.size() + 32);
    int last = 0;
    QRegularExpressionMatchIterator it = pattern.globalMatch(input);
    while (it.hasNext())
    {
        const QRegularExpressionMatch match = it.next();
        result += input.mid(last, match.capturedStart() - last);
        result += replacer(match);
        last = match.capturedEnd();
    }
    result += input.mid(last);
    return result;
}

QString snapCoveSanitizeFontTag(const QString& tag)
{
    static const QRegularExpression facePattern(
        QStringLiteral("(\\bface\\s*=\\s*)(?:\"([^\"]*)\"|'([^']*)'|([^\\s>]+))"),
        QRegularExpression::CaseInsensitiveOption);
    return snapCoveReplaceMatches(tag, facePattern, [](const QRegularExpressionMatch& match)
    {
        QString value;
        for (int group = 2; group <= 4; ++group)
        {
            if (match.capturedStart(group) >= 0)
            {
                value = match.captured(group);
                break;
            }
        }
        const QString family = snapCoveCleanFontFamily(snapCoveFontFamilyForValue(value));
        return match.captured(1) + QLatin1Char('"') + family + QLatin1Char('"');
    });
}

}

QString snapCovePreviewFontFamily()
{
    const QString family = snapCoveCleanFontFamily(snapCoveUiFontFamily());
    return family.isEmpty() ? QStringLiteral("Sans Serif") : family;
}

QString snapCovePreviewFixedFontFamily()
{
    const QString family = snapCoveCleanFontFamily(
        QFontDatabase::systemFont(QFontDatabase::FixedFont).family());
    return family.isEmpty() ? snapCovePreviewFontFamily() : family;
}

QString snapCoveSanitizePreviewHtml(const QString& html)
{
    if (html.isEmpty())
    {
        return html;
    }
    static const QRegularExpression styleBlockPattern(
        QStringLiteral("(<style\\b[^>]*>)([\\s\\S]*?)(</style\\s*>)"),
        QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression styleAttributePattern(
        QStringLiteral("(\\bstyle\\s*=\\s*)(?:\"([^\"]*)\"|'([^']*)')"),
        QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression fontTagPattern(QStringLiteral("<font\\b[^>]*>"),
                                                   QRegularExpression::CaseInsensitiveOption);

    QString result = snapCoveReplaceMatches(html, styleBlockPattern,
                                            [](const QRegularExpressionMatch& match)
    {
        return match.captured(1) + snapCoveSanitizeStyleDeclarations(match.captured(2)) +
               match.captured(3);
    });
    result = snapCoveReplaceMatches(result, styleAttributePattern,
                                    [](const QRegularExpressionMatch& match)
    {
        const bool doubleQuoted = match.capturedStart(2) >= 0;
        const QString value = doubleQuoted ? match.captured(2) : match.captured(3);
        const QChar quote = doubleQuoted ? QLatin1Char('"') : QLatin1Char('\'');
        return match.captured(1) + quote + snapCoveSanitizeStyleDeclarations(value) + quote;
    });
    result = snapCoveReplaceMatches(result, fontTagPattern,
                                    [](const QRegularExpressionMatch& match)
    { return snapCoveSanitizeFontTag(match.captured(0)); });
    return result;
}

void snapCoveResetPreviewFormat(QTextEdit* edit)
{
    if (!edit)
    {
        return;
    }
    QTextCursor cursor = edit->textCursor();
    cursor.clearSelection();
    cursor.setCharFormat(QTextCharFormat());
    edit->setTextCursor(cursor);
}

}
