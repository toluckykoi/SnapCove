// @Author      ：幸运锦鲤
// @Time        : 2026-11-30
// @version     : C++
// @Update time : 2026-12-23
// @Description : 剪贴板脚本化操作实现

#include <snapcove/SnapCoveClipboardScripts.h>

#include <QJSEngine>
#include <QJSValue>

namespace snapcove
{

bool SnapCoveClipboardScripts::setScripts(const QStringList& onCopy, const QStringList& onPaste,
                                          QString* error)
{
    snapCoveOnCopy_ = onCopy;
    snapCoveOnPaste_ = onPaste;
    if (error)
    {
        error->clear();
    }
    return true;
}

bool SnapCoveClipboardScripts::hasCopyScripts() const
{
    return !snapCoveOnCopy_.isEmpty();
}

bool SnapCoveClipboardScripts::hasPasteScripts() const
{
    return !snapCoveOnPaste_.isEmpty();
}

SnapCoveClipboardScripts::Result
SnapCoveClipboardScripts::processCopy(const SnapCoveClipboardItem& item) const
{
    return snapCoveRun(snapCoveOnCopy_, item);
}

SnapCoveClipboardScripts::Result
SnapCoveClipboardScripts::processPaste(const SnapCoveClipboardItem& item) const
{
    return snapCoveRun(snapCoveOnPaste_, item);
}

SnapCoveClipboardScripts::Result
SnapCoveClipboardScripts::snapCoveRun(const QStringList& scripts,
                                      const SnapCoveClipboardItem& item) const
{
    Result result;
    result.text = item.text;
    result.quickPasteText = item.quickPasteText;
    if (scripts.isEmpty())
    {
        return result;
    }

    QJSEngine engine;
    QJSValue clip = engine.newObject();
    clip.setProperty(QStringLiteral("id"), QJSValue(double(item.id)));
    clip.setProperty(QStringLiteral("text"), item.text);
    clip.setProperty(QStringLiteral("quickPasteText"), item.quickPasteText);
    clip.setProperty(QStringLiteral("sourceApp"), item.sourceApp);
    clip.setProperty(QStringLiteral("sourceTitle"), item.sourceTitle);
    clip.setProperty(QStringLiteral("formatCount"), int(item.formats.size()));
    engine.globalObject().setProperty(QStringLiteral("clip"), clip);

    for (int index = 0; index < scripts.size(); ++index)
    {
        const QString script = scripts.at(index).trimmed();
        if (script.isEmpty())
        {
            continue;
        }
        const QJSValue value =
            engine.evaluate(script, QStringLiteral("on-copy-%1.js").arg(index + 1));
        if (value.isError())
        {
            result.error = value.toString();
            continue;
        }
        if (value.isBool() && value.toBool())
        {
            result.cancel = true;
            return result;
        }
        clip = engine.globalObject().property(QStringLiteral("clip"));
    }

    result.text = clip.property(QStringLiteral("text")).toString();
    result.quickPasteText = clip.property(QStringLiteral("quickPasteText")).toString();
    return result;
}

}
