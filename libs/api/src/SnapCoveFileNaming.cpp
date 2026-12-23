// @Author      ：幸运锦鲤
// @Time        : 2026-11-12
// @version     : C++
// @Update time : 2026-12-23
// @Description : 输出文件名模板解析、清洗与路径生成工具实现

#include <snapcove/SnapCoveFileNaming.h>

#include <QDir>
#include <QFileInfo>
#include <QRegularExpression>
#include <QStringList>

#include <algorithm>

namespace snapcove
{

namespace
{

constexpr int snapCoveMaxUniqueAttempts = 9999;

QString snapCoveNormalizedExtension(const QString& extension)
{
    QString result = extension.trimmed().toLower();
    if (result.startsWith(QLatin1Char('.')))
    {
        result.remove(0, 1);
    }
    if (result.isEmpty() || result.contains(QLatin1Char('/')) ||
        result.contains(QLatin1Char('\\')) || result.contains(QLatin1Char(':')) ||
        result.contains(QLatin1Char('.')))
    {
        result = QStringLiteral("png");
    }
    return result;
}

}

QString snapCoveSanitizeFileStem(const QString& text)
{
    QString result = text;
    static const QRegularExpression invalid(QStringLiteral("[<>:\"/\\\\|?*\\x00-\\x1F]"));
    result.replace(invalid, QStringLiteral("_"));
    result = result.trimmed();
    while (result.endsWith(QLatin1Char('.')) || result.endsWith(QLatin1Char(' ')))
    {
        result.chop(1);
    }
    while (result.startsWith(QLatin1Char('.')))
    {
        result.remove(0, 1);
    }
    static const QRegularExpression reserved(
        QStringLiteral("^(con|prn|aux|nul|com[1-9]|lpt[1-9])(\\..*)?$"),
        QRegularExpression::CaseInsensitiveOption);
    if (reserved.match(result).hasMatch())
    {
        result.prepend(QStringLiteral("_"));
    }
    if (result.isEmpty())
    {
        result = QStringLiteral("SnapCove");
    }
    if (result.size() > 160)
    {
        result.truncate(160);
        while (result.endsWith(QLatin1Char('.')) || result.endsWith(QLatin1Char(' ')))
        {
            result.chop(1);
        }
        if (result.isEmpty())
        {
            result = QStringLiteral("SnapCove");
        }
        if (reserved.match(result).hasMatch())
        {
            result.prepend(QStringLiteral("_"));
        }
    }
    return result;
}

QString snapCoveExpandFileNameTemplate(const QString& templateText,
                                       const SnapCoveFileNameContext& context, QString* warning)
{
    QString result = templateText.trimmed();
    if (result.isEmpty())
    {
        result = QStringLiteral("SnapCove_{yyyy}{MM}{dd}_{HH}{mm}{ss}");
    }

    const QDateTime timestamp =
        context.timestamp.isValid() ? context.timestamp : QDateTime::currentDateTime();
    const QString dateText = timestamp.toString(QStringLiteral("yyyyMMdd"));
    const QString timeText = timestamp.toString(QStringLiteral("HHmmss"));

    struct Token
    {
        const char* name;
        QString value;
    };
    const Token tokens[] = {
        {"{yyyy}", timestamp.toString(QStringLiteral("yyyy"))},
        {"{MM}", timestamp.toString(QStringLiteral("MM"))},
        {"{dd}", timestamp.toString(QStringLiteral("dd"))},
        {"{HH}", timestamp.toString(QStringLiteral("HH"))},
        {"{mm}", timestamp.toString(QStringLiteral("mm"))},
        {"{ss}", timestamp.toString(QStringLiteral("ss"))},
        {"{zzz}", timestamp.toString(QStringLiteral("zzz"))},
        {"{date}", dateText},
        {"{time}", timeText},
        {"{datetime}", dateText + QLatin1Char('_') + timeText},
        {"{source}", context.sourceId.isEmpty() ? QStringLiteral("capture") : context.sourceId},
        {"{width}", QString::number(context.width)},
        {"{height}", QString::number(context.height)},
        {"{counter}", QString::number(std::max(1, context.counter))},
    };

    QStringList unknown;
    for (const Token& token : tokens)
    {
        result.replace(QLatin1String(token.name), token.value);
    }

    static const QRegularExpression placeholder(QStringLiteral("\\{[A-Za-z_][A-Za-z0-9_]*\\}"));
    auto match = placeholder.globalMatch(result);
    while (match.hasNext())
    {
        const QString tokenText = match.next().captured(0);
        if (!unknown.contains(tokenText))
        {
            unknown.append(tokenText);
        }
    }
    if (warning && !unknown.isEmpty())
    {
        *warning = QStringLiteral("未知文件名占位符: %1").arg(unknown.join(QStringLiteral(", ")));
    }

    result = snapCoveSanitizeFileStem(result);
    return result;
}

QString snapCoveResolveOutputPath(const QString& directory, const QString& templateText,
                                  const QString& extension, const QString& conflictPolicy,
                                  const SnapCoveFileNameContext& context, QString* error)
{
    QString baseDirectory = directory.trimmed();
    if (baseDirectory.isEmpty())
    {
        if (error)
        {
            *error = QStringLiteral("保存目录为空");
        }
        return {};
    }
    baseDirectory = QDir::cleanPath(baseDirectory);
    if (!QDir().mkpath(baseDirectory))
    {
        if (error)
        {
            *error = QStringLiteral("无法创建保存目录: %1").arg(baseDirectory);
        }
        return {};
    }

    const QString extensionText = snapCoveNormalizedExtension(extension);
    QString stem = snapCoveExpandFileNameTemplate(templateText, context, nullptr);
    stem = snapCoveSanitizeFileStem(stem);

    const QString policy = conflictPolicy.trimmed().toLower();
    if (policy == QStringLiteral("overwrite"))
    {
        return QDir(baseDirectory).filePath(QStringLiteral("%1.%2").arg(stem, extensionText));
    }

    QString candidate =
        QDir(baseDirectory).filePath(QStringLiteral("%1.%2").arg(stem, extensionText));
    if (!QFileInfo::exists(candidate))
    {
        return candidate;
    }

    for (int attempt = 1; attempt <= snapCoveMaxUniqueAttempts; ++attempt)
    {
        candidate =
            QDir(baseDirectory)
                .filePath(QStringLiteral("%1_%2.%3").arg(stem).arg(attempt).arg(extensionText));
        if (!QFileInfo::exists(candidate))
        {
            return candidate;
        }
    }

    if (error)
    {
        *error = QStringLiteral("无法为 %1 生成唯一文件名").arg(stem);
    }
    return {};
}

}
