// @Author      ：幸运锦鲤
// @Time        : 2027-01-01
// @version     : C++
// @Update time : 2027-01-01
// @Description : GNOME 自定义快捷键同步实现（gsettings custom-keybindings）

#include <snapcove/SnapCoveGnomeShortcutSync.h>

#include <QCoreApplication>
#include <QProcess>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QStringList>

namespace snapcove
{

namespace
{

const QString kMediaKeysSchema = QStringLiteral("org.gnome.settings-daemon.plugins.media-keys");
const QString kCustomKeybindingsKey = QStringLiteral("custom-keybindings");
const QString kCustomKeybindingSchema =
    QStringLiteral("org.gnome.settings-daemon.plugins.media-keys.custom-keybinding");
const QString kCustomPathPrefix =
    QStringLiteral("/org/gnome/settings-daemon/plugins/media-keys/custom-keybindings/");
const QString kOwnPrefix = QStringLiteral("snapcove-");

bool snapCoveRunGsettings(const QStringList& arguments, QString* output, QString* error)
{
    QProcess process;
    process.start(QStringLiteral("gsettings"), arguments);
    if (!process.waitForStarted(3000))
    {
        if (error)
        {
            *error = QStringLiteral("无法启动 gsettings");
        }
        return false;
    }
    if (!process.waitForFinished(5000))
    {
        process.kill();
        process.waitForFinished(1000);
        if (error)
        {
            *error = QStringLiteral("gsettings 执行超时");
        }
        return false;
    }
    if (output)
    {
        *output = QString::fromUtf8(process.readAllStandardOutput()).trimmed();
    }
    if (process.exitStatus() != QProcess::NormalExit || process.exitCode() != 0)
    {
        if (error)
        {
            const QString stderrText = QString::fromUtf8(process.readAllStandardError()).trimmed();
            *error = stderrText.isEmpty() ? QStringLiteral("gsettings 返回错误码 %1").arg(process.exitCode())
                                          : stderrText;
        }
        return false;
    }
    return true;
}

QString snapCoveEntryPath(const QString& actionId)
{
    QString slug;
    slug.reserve(actionId.size());
    for (const QChar ch : actionId)
    {
        if (ch.isLetterOrNumber())
        {
            slug.append(ch.toLower());
        }
        else
        {
            slug.append(QLatin1Char('-'));
        }
    }
    return kCustomPathPrefix + kOwnPrefix + slug + QLatin1Char('/');
}

QStringList snapCoveParsePathList(const QString& text)
{
    QStringList paths;
    static const QRegularExpression pattern(QStringLiteral("'([^']*)'"));
    auto matches = pattern.globalMatch(text);
    while (matches.hasNext())
    {
        const auto match = matches.next();
        const QString path = match.captured(1);
        if (!path.isEmpty())
        {
            paths.append(path);
        }
    }
    return paths;
}

bool snapCoveReadPathList(QStringList* paths, QString* error)
{
    QString output;
    if (!snapCoveRunGsettings({QStringLiteral("get"), kMediaKeysSchema, kCustomKeybindingsKey},
                              &output, error))
    {
        return false;
    }
    *paths = snapCoveParsePathList(output);
    return true;
}

bool snapCoveWritePathList(const QStringList& paths, QString* error)
{
    QString value;
    if (paths.isEmpty())
    {
        value = QStringLiteral("@as []");
    }
    else
    {
        QStringList quoted;
        quoted.reserve(paths.size());
        for (const QString& path : paths)
        {
            quoted.append(QLatin1Char('\'') + path + QLatin1Char('\''));
        }
        value = QLatin1Char('[') + quoted.join(QStringLiteral(", ")) + QLatin1Char(']');
    }
    return snapCoveRunGsettings({QStringLiteral("set"), kMediaKeysSchema, kCustomKeybindingsKey, value},
                                nullptr, error);
}

QString snapCoveGvariantString(const QString& text)
{
    QString escaped = text;
    escaped.replace(QLatin1Char('\\'), QStringLiteral("\\\\"));
    escaped.replace(QLatin1Char('\''), QStringLiteral("\\'"));
    return QLatin1Char('\'') + escaped + QLatin1Char('\'');
}

QString snapCoveAcceleratorKey(int key)
{
    if (key >= Qt::Key_A && key <= Qt::Key_Z)
    {
        return QString(QChar('a' + (key - Qt::Key_A)));
    }
    if (key >= Qt::Key_0 && key <= Qt::Key_9)
    {
        return QString(QChar('0' + (key - Qt::Key_0)));
    }
    if (key >= Qt::Key_F1 && key <= Qt::Key_F35)
    {
        return QStringLiteral("F%1").arg(key - Qt::Key_F1 + 1);
    }
    switch (key)
    {
    case Qt::Key_Escape:
        return QStringLiteral("Escape");
    case Qt::Key_Tab:
        return QStringLiteral("Tab");
    case Qt::Key_Backtab:
        return QStringLiteral("ISO_Left_Tab");
    case Qt::Key_Backspace:
        return QStringLiteral("BackSpace");
    case Qt::Key_Return:
        return QStringLiteral("Return");
    case Qt::Key_Enter:
        return QStringLiteral("KP_Enter");
    case Qt::Key_Insert:
        return QStringLiteral("Insert");
    case Qt::Key_Delete:
        return QStringLiteral("Delete");
    case Qt::Key_Pause:
        return QStringLiteral("Pause");
    case Qt::Key_Print:
        return QStringLiteral("Print");
    case Qt::Key_Home:
        return QStringLiteral("Home");
    case Qt::Key_End:
        return QStringLiteral("End");
    case Qt::Key_Left:
        return QStringLiteral("Left");
    case Qt::Key_Up:
        return QStringLiteral("Up");
    case Qt::Key_Right:
        return QStringLiteral("Right");
    case Qt::Key_Down:
        return QStringLiteral("Down");
    case Qt::Key_PageUp:
        return QStringLiteral("Page_Up");
    case Qt::Key_PageDown:
        return QStringLiteral("Page_Down");
    case Qt::Key_Space:
        return QStringLiteral("space");
    case Qt::Key_Plus:
        return QStringLiteral("plus");
    case Qt::Key_Minus:
        return QStringLiteral("minus");
    case Qt::Key_Comma:
        return QStringLiteral("comma");
    case Qt::Key_Period:
        return QStringLiteral("period");
    case Qt::Key_Slash:
        return QStringLiteral("slash");
    case Qt::Key_Backslash:
        return QStringLiteral("backslash");
    case Qt::Key_Semicolon:
        return QStringLiteral("semicolon");
    case Qt::Key_Apostrophe:
        return QStringLiteral("apostrophe");
    case Qt::Key_BracketLeft:
        return QStringLiteral("bracketleft");
    case Qt::Key_BracketRight:
        return QStringLiteral("bracketright");
    case Qt::Key_QuoteLeft:
        return QStringLiteral("grave");
    case Qt::Key_Equal:
        return QStringLiteral("equal");
    default:
        return QString();
    }
}

}

bool SnapCoveGnomeShortcutSync::available(QString* reason)
{
    if (QStandardPaths::findExecutable(QStringLiteral("gsettings")).isEmpty())
    {
        if (reason)
        {
            *reason = QStringLiteral("未找到 gsettings");
        }
        return false;
    }
    QString output;
    QString error;
    if (!snapCoveRunGsettings({QStringLiteral("writable"), kMediaKeysSchema, kCustomKeybindingsKey},
                              &output, &error))
    {
        if (reason)
        {
            *reason = QStringLiteral("GNOME 快捷键配置不可用: %1").arg(error);
        }
        return false;
    }
    if (output.trimmed() != QStringLiteral("true"))
    {
        if (reason)
        {
            *reason = QStringLiteral("GNOME 快捷键配置为只读");
        }
        return false;
    }
    return true;
}

QString SnapCoveGnomeShortcutSync::acceleratorForSequence(const QKeySequence& sequence, bool* ok)
{
    if (ok)
    {
        *ok = false;
    }
    if (sequence.isEmpty() || sequence.count() != 1)
    {
        return QString();
    }
    const int combined = sequence[0];
    const Qt::KeyboardModifiers modifiers =
        Qt::KeyboardModifiers(combined) & (Qt::ShiftModifier | Qt::ControlModifier |
                                           Qt::AltModifier | Qt::MetaModifier | Qt::KeypadModifier);
    const int key = combined & ~Qt::KeyboardModifierMask;
    const QString keyName = snapCoveAcceleratorKey(key);
    if (keyName.isEmpty())
    {
        return QString();
    }
    QString accelerator;
    if (modifiers.testFlag(Qt::ControlModifier))
    {
        accelerator += QStringLiteral("<Control>");
    }
    if (modifiers.testFlag(Qt::AltModifier))
    {
        accelerator += QStringLiteral("<Alt>");
    }
    if (modifiers.testFlag(Qt::ShiftModifier))
    {
        accelerator += QStringLiteral("<Shift>");
    }
    if (modifiers.testFlag(Qt::MetaModifier))
    {
        accelerator += QStringLiteral("<Super>");
    }
    accelerator += keyName;
    if (ok)
    {
        *ok = true;
    }
    return accelerator;
}

QString SnapCoveGnomeShortcutSync::commandForAction(const QString& actionId)
{
    QString executable = qEnvironmentVariable("SNAPCOVE_WAYLAND_COMMAND");
    if (executable.isEmpty())
    {
        executable = qEnvironmentVariable("APPIMAGE");
    }
    if (executable.isEmpty())
    {
        executable = QCoreApplication::applicationFilePath();
    }
    if (executable.contains(QLatin1Char(' ')) || executable.contains(QLatin1Char('\'')) ||
        executable.contains(QLatin1Char('"')))
    {
        executable = QLatin1Char('\'') +
                     QString(executable).replace(QLatin1Char('\''), QStringLiteral("'\\''")) +
                     QLatin1Char('\'');
    }
    return executable + QStringLiteral(" --trigger-action ") + actionId;
}

bool SnapCoveGnomeShortcutSync::registerShortcut(const QString& actionId, const QString& name,
                                                 const QString& accelerator, QString* error)
{
    if (actionId.isEmpty())
    {
        if (error)
        {
            *error = QStringLiteral("动作 ID 为空");
        }
        return false;
    }
    if (accelerator.isEmpty())
    {
        if (error)
        {
            *error = QStringLiteral("无效的快捷键");
        }
        return false;
    }
    const QString entryPath = snapCoveEntryPath(actionId);
    QStringList paths;
    if (!snapCoveReadPathList(&paths, error))
    {
        return false;
    }
    if (!paths.contains(entryPath))
    {
        paths.append(entryPath);
        if (!snapCoveWritePathList(paths, error))
        {
            return false;
        }
    }
    const QString schema = kCustomKeybindingSchema + QLatin1Char(':') + entryPath;
    const QString command = commandForAction(actionId);
    if (!snapCoveRunGsettings({QStringLiteral("set"), schema, QStringLiteral("name"),
                               snapCoveGvariantString(name.isEmpty() ? actionId : name)},
                              nullptr, error) ||
        !snapCoveRunGsettings({QStringLiteral("set"), schema, QStringLiteral("binding"),
                               snapCoveGvariantString(accelerator)},
                              nullptr, error) ||
        !snapCoveRunGsettings({QStringLiteral("set"), schema, QStringLiteral("command"),
                               snapCoveGvariantString(command)},
                              nullptr, error))
    {
        return false;
    }
    return true;
}

bool SnapCoveGnomeShortcutSync::unregisterShortcut(const QString& actionId, QString* error)
{
    const QString entryPath = snapCoveEntryPath(actionId);
    QStringList paths;
    if (!snapCoveReadPathList(&paths, error))
    {
        return false;
    }
    if (paths.removeAll(entryPath) > 0)
    {
        if (!snapCoveWritePathList(paths, error))
        {
            return false;
        }
    }
    snapCoveRunGsettings({QStringLiteral("reset-recursively"),
                          kCustomKeybindingSchema + QLatin1Char(':') + entryPath},
                         nullptr, nullptr);
    return true;
}

void SnapCoveGnomeShortcutSync::unregisterAll()
{
    QStringList paths;
    if (!snapCoveReadPathList(&paths, nullptr))
    {
        return;
    }
    QStringList kept;
    QStringList removed;
    for (const QString& path : paths)
    {
        if (path.startsWith(kCustomPathPrefix + kOwnPrefix))
        {
            removed.append(path);
        }
        else
        {
            kept.append(path);
        }
    }
    if (removed.isEmpty())
    {
        return;
    }
    snapCoveWritePathList(kept, nullptr);
    for (const QString& path : removed)
    {
        snapCoveRunGsettings({QStringLiteral("reset-recursively"),
                              kCustomKeybindingSchema + QLatin1Char(':') + path},
                             nullptr, nullptr);
    }
}

bool SnapCoveGnomeShortcutSync::isRegistered(const QString& actionId)
{
    QStringList paths;
    if (!snapCoveReadPathList(&paths, nullptr))
    {
        return false;
    }
    return paths.contains(snapCoveEntryPath(actionId));
}

}
