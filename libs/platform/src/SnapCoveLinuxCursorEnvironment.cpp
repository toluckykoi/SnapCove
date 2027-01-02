// @Author      ：幸运锦鲤
// @Time        : 2026-12-27
// @version     : C++
// @Update time : 2026-12-27
// @Description : Linux 启动前置光标主题/尺寸环境解析实现

#include <snapcove/SnapCoveLinuxCursorEnvironment.h>
#include <snapcove/SnapCoveLinuxSession.h>

#include <QDir>
#include <QElapsedTimer>
#include <QFileInfo>
#include <QProcess>
#include <QSettings>
#include <QStringList>
#include <QThread>
#include <QtGlobal>

#if defined(Q_OS_LINUX) && defined(SNAPCOVE_X11)
#include <X11/Xatom.h>
#include <X11/Xlib.h>
#include <X11/Xresource.h>
#endif

#if defined(Q_OS_LINUX)
#include <cstring>
#endif

namespace snapcove
{

#if defined(Q_OS_LINUX)
bool snapCoveIsWaylandSession()
{
    const QString platform = qEnvironmentVariable("QT_QPA_PLATFORM").toLower();
    if (platform.contains(QStringLiteral("wayland")))
    {
        return true;
    }
    const QString sessionType = qEnvironmentVariable("XDG_SESSION_TYPE").toLower();
    if (sessionType == QStringLiteral("wayland"))
    {
        return true;
    }
    if (!qEnvironmentVariableIsEmpty("WAYLAND_DISPLAY") &&
        qEnvironmentVariableIsEmpty("DISPLAY"))
    {
        return true;
    }
    return false;
}

bool snapCoveIsGnomeDesktop()
{
    const QString desktop = qEnvironmentVariable("XDG_CURRENT_DESKTOP").toLower();
    if (desktop.contains(QStringLiteral("gnome")) || desktop.contains(QStringLiteral("ubuntu")))
    {
        return true;
    }
    const QString sessionDesktop = qEnvironmentVariable("XDG_SESSION_DESKTOP").toLower();
    return sessionDesktop.contains(QStringLiteral("gnome")) ||
           sessionDesktop.contains(QStringLiteral("ubuntu"));
}
#else
bool snapCoveIsWaylandSession()
{
    return false;
}

bool snapCoveIsGnomeDesktop()
{
    return false;
}
#endif

namespace
{

QString& snapCoveCursorReportStorage()
{
    static QString report;
    return report;
}

bool& snapCoveCursorAppliedStorage()
{
    static bool applied = false;
    return applied;
}

#if defined(Q_OS_LINUX)

bool snapCoveValidCursorSize(int size)
{
    return size >= 8 && size <= 512;
}

int snapCoveParseCursorSize(const QString& text)
{
    bool ok = false;
    const int value = text.trimmed().toInt(&ok);
    return (ok && snapCoveValidCursorSize(value)) ? value : 0;
}

quint16 snapCoveReadU16(const unsigned char* data, bool msbFirst)
{
    if (msbFirst)
    {
        return quint16((quint16(data[0]) << 8) | quint16(data[1]));
    }
    return quint16((quint16(data[1]) << 8) | quint16(data[0]));
}

quint32 snapCoveReadU32(const unsigned char* data, bool msbFirst)
{
    if (msbFirst)
    {
        return (quint32(data[0]) << 24) | (quint32(data[1]) << 16) |
               (quint32(data[2]) << 8) | quint32(data[3]);
    }
    return (quint32(data[3]) << 24) | (quint32(data[2]) << 16) |
           (quint32(data[1]) << 8) | quint32(data[0]);
}

QString snapCoveXSettingsString(const unsigned char* data, quint32 length)
{
    if (!data || length == 0)
    {
        return {};
    }
    quint32 actual = 0;
    while (actual < length && data[actual] != 0)
    {
        ++actual;
    }
    return QString::fromUtf8(reinterpret_cast<const char*>(data), int(actual)).trimmed();
}

#if defined(SNAPCOVE_X11)

constexpr int kSnapCoveXSettingsWaitMs = 500;
constexpr int kSnapCoveResolveBudgetMs = 900;
constexpr int kSnapCoveGsettingsStartTimeoutMs = 300;
constexpr int kSnapCoveGsettingsFinishTimeoutMs = 600;

int gSnapCoveXErrorCode = 0;

int snapCoveXErrorHandler(Display*, XErrorEvent* event)
{
    if (event)
    {
        gSnapCoveXErrorCode = event->error_code;
    }
    return 0;
}

struct SnapCoveXSettingsResult
{
    QString theme;
    int size = 0;
};

void snapCoveParseXSettings(const unsigned char* data, unsigned long size,
                            SnapCoveXSettingsResult* result)
{
    if (!data || size < 12 || !result)
    {
        return;
    }
    const bool msbFirst = data[0] == 1;
    const quint32 count = snapCoveReadU32(data + 8, msbFirst);
    unsigned long offset = 12;
    for (quint32 index = 0; index < count; ++index)
    {
        if (offset + 4 > size)
        {
            break;
        }
        const unsigned char type = data[offset];
        const quint16 nameLength = snapCoveReadU16(data + offset + 2, msbFirst);
        offset += 4;
        if (offset + nameLength > size)
        {
            break;
        }
        const QString name = snapCoveXSettingsString(data + offset, nameLength);
        offset += nameLength;
        offset = (offset + 3UL) & ~3UL;
        if (offset + 4 > size)
        {
            break;
        }
        offset += 4; // last_change_serial
        if (type == 0)
        {
            if (offset + 4 > size)
            {
                break;
            }
            const quint32 value = snapCoveReadU32(data + offset, msbFirst);
            offset += 4;
            if (name == QLatin1String("Gtk/CursorThemeSize"))
            {
                const int parsed = int(value);
                if (snapCoveValidCursorSize(parsed))
                {
                    result->size = parsed;
                }
            }
        }
        else if (type == 1)
        {
            if (offset + 4 > size)
            {
                break;
            }
            const quint32 length = snapCoveReadU32(data + offset, msbFirst);
            offset += 4;
            if (offset + length > size)
            {
                break;
            }
            if (name == QLatin1String("Gtk/CursorThemeName"))
            {
                result->theme = snapCoveXSettingsString(data + offset, length);
            }
            offset += length;
            offset = (offset + 3UL) & ~3UL;
        }
        else if (type == 2)
        {
            if (offset + 8 > size)
            {
                break;
            }
            offset += 8;
        }
        else
        {
            break;
        }
    }
}

SnapCoveXSettingsResult snapCoveReadXSettings(qint64 waitBudgetMs)
{
    SnapCoveXSettingsResult result;
    if (qEnvironmentVariableIsEmpty("DISPLAY"))
    {
        return result;
    }
    Display* display = XOpenDisplay(nullptr);
    if (!display)
    {
        return result;
    }
    gSnapCoveXErrorCode = 0;
    XErrorHandler previousHandler = XSetErrorHandler(snapCoveXErrorHandler);
    const Atom selectionAtom = XInternAtom(display, "_XSETTINGS_S0", False);
    Window owner = None;
    if (selectionAtom != None && waitBudgetMs > 0)
    {
        QElapsedTimer timer;
        timer.start();
        for (;;)
        {
            owner = XGetSelectionOwner(display, selectionAtom);
            if (owner != None || timer.elapsed() >= waitBudgetMs)
            {
                break;
            }
            const qint64 remaining = waitBudgetMs - timer.elapsed();
            if (remaining <= 0)
            {
                break;
            }
            QThread::msleep(static_cast<unsigned long>(qMin<qint64>(50, remaining)));
        }
        XSync(display, False);
    }
    else if (selectionAtom != None)
    {
        owner = XGetSelectionOwner(display, selectionAtom);
    }
    if (owner != None)
    {
        const Atom settingsAtom = XInternAtom(display, "_XSETTINGS_SETTINGS", False);
        if (settingsAtom != None)
        {
            Atom actualType = None;
            int actualFormat = 0;
            unsigned long items = 0;
            unsigned long bytesAfter = 0;
            unsigned char* property = nullptr;
            const int status = XGetWindowProperty(display, owner, settingsAtom, 0, 65536, False,
                                                  AnyPropertyType, &actualType, &actualFormat,
                                                  &items, &bytesAfter, &property);
            if (status == Success && property && actualFormat == 8 && items > 0)
            {
                snapCoveParseXSettings(property, items, &result);
            }
            if (property)
            {
                XFree(property);
            }
        }
    }
    XSync(display, False);
    XSetErrorHandler(previousHandler);
    XCloseDisplay(display);
    return result;
}

struct SnapCoveXrmResult
{
    QString theme;
    int size = 0;
};

SnapCoveXrmResult snapCoveReadXrm()
{
    SnapCoveXrmResult result;
    if (qEnvironmentVariableIsEmpty("DISPLAY"))
    {
        return result;
    }
    Display* display = XOpenDisplay(nullptr);
    if (!display)
    {
        return result;
    }
    gSnapCoveXErrorCode = 0;
    XErrorHandler previousHandler = XSetErrorHandler(snapCoveXErrorHandler);
    XrmInitialize();
    const char* resources = XResourceManagerString(display);
    if (resources)
    {
        XrmDatabase database = XrmGetStringDatabase(resources);
        if (database)
        {
            const auto readResource = [database](const char* name, const char* klass) -> QString
            {
                char* type = nullptr;
                XrmValue value{};
                if (XrmGetResource(database, name, klass, &type, &value) && value.addr)
                {
                    const char* text = static_cast<const char*>(value.addr);
                    size_t length = value.size;
                    while (length > 0 && text[length - 1] == '\0')
                    {
                        --length;
                    }
                    return QString::fromLatin1(text, int(length)).trimmed();
                }
                return {};
            };
            result.theme = readResource("Xcursor.theme", "Xcursor.Theme");
            result.size = snapCoveParseCursorSize(readResource("Xcursor.size", "Xcursor.Size"));
            XrmDestroyDatabase(database);
        }
    }
    XSync(display, False);
    XSetErrorHandler(previousHandler);
    XCloseDisplay(display);
    return result;
}

#endif // SNAPCOVE_X11

struct SnapCoveGtkIniResult
{
    QString theme;
    int size = 0;
};

SnapCoveGtkIniResult snapCoveReadGtkSettingsIni()
{
    SnapCoveGtkIniResult result;
    const QString path =
        QDir::homePath() + QStringLiteral("/.config/gtk-3.0/settings.ini");
    if (!QFileInfo::exists(path))
    {
        return result;
    }
    QSettings settings(path, QSettings::IniFormat);
    const auto readValue = [&settings](const QString& groupedKey, const QString& bareKey) -> QString
    {
        if (settings.contains(groupedKey))
        {
            return settings.value(groupedKey).toString().trimmed();
        }
        return settings.value(bareKey).toString().trimmed();
    };
    result.theme = readValue(QStringLiteral("Settings/gtk-cursor-theme-name"),
                             QStringLiteral("gtk-cursor-theme-name"));
    result.size = snapCoveParseCursorSize(
        readValue(QStringLiteral("Settings/gtk-cursor-theme-size"),
                  QStringLiteral("gtk-cursor-theme-size")));
    return result;
}

QString snapCoveReadGsettings(const QString& key, int budgetMs)
{
    if (budgetMs <= 0)
    {
        return {};
    }
    QElapsedTimer timer;
    timer.start();
    QProcess process;
    process.start(QStringLiteral("gsettings"),
                  {QStringLiteral("get"), QStringLiteral("org.gnome.desktop.interface"), key});
    const int startTimeout = qMin(kSnapCoveGsettingsStartTimeoutMs, budgetMs);
    if (!process.waitForStarted(startTimeout))
    {
        return {};
    }
    const int finishBudget = budgetMs - int(timer.elapsed());
    if (finishBudget <= 0)
    {
        process.kill();
        process.waitForFinished(100);
        return {};
    }
    const int finishTimeout = qMin(kSnapCoveGsettingsFinishTimeoutMs, finishBudget);
    if (!process.waitForFinished(finishTimeout))
    {
        process.kill();
        process.waitForFinished(100);
        return {};
    }
    if (process.exitStatus() != QProcess::NormalExit || process.exitCode() != 0)
    {
        return {};
    }
    QString output = QString::fromLocal8Bit(process.readAllStandardOutput()).trimmed();
    if (output.size() >= 2 &&
        ((output.startsWith(QLatin1Char('\'')) && output.endsWith(QLatin1Char('\''))) ||
         (output.startsWith(QLatin1Char('"')) && output.endsWith(QLatin1Char('"')))))
    {
        output = output.mid(1, output.size() - 2).trimmed();
    }
    return output;
}

#endif // Q_OS_LINUX

} // namespace

QString snapCoveApplyLinuxCursorEnvironment()
{
    if (snapCoveCursorAppliedStorage())
    {
        return snapCoveCursorReportStorage();
    }
    snapCoveCursorAppliedStorage() = true;

#if defined(Q_OS_LINUX)
    QElapsedTimer resolveTimer;
    resolveTimer.start();
    const auto remainingBudgetMs = [&resolveTimer]() -> qint64
    {
        return qMax<qint64>(0, kSnapCoveResolveBudgetMs - resolveTimer.elapsed());
    };
    const bool wayland = snapCoveIsWaylandSession();
    QString theme = QString::fromLocal8Bit(qgetenv("XCURSOR_THEME")).trimmed();
    int size = snapCoveParseCursorSize(QString::fromLocal8Bit(qgetenv("XCURSOR_SIZE")));
    QString themeSource = theme.isEmpty() ? QString() : QStringLiteral("环境变量 XCURSOR_THEME");
    QString sizeSource = size > 0 ? QStringLiteral("环境变量 XCURSOR_SIZE") : QString();

    if (!wayland)
    {
#if defined(SNAPCOVE_X11)
        if (theme.isEmpty() || size <= 0)
        {
            const qint64 waitBudget =
                qMin<qint64>(kSnapCoveXSettingsWaitMs, remainingBudgetMs());
            const SnapCoveXSettingsResult xsettings = snapCoveReadXSettings(waitBudget);
            if (theme.isEmpty() && !xsettings.theme.isEmpty())
            {
                theme = xsettings.theme;
                themeSource = QStringLiteral("XSETTINGS Gtk/CursorThemeName");
            }
            if (size <= 0 && xsettings.size > 0)
            {
                size = xsettings.size;
                sizeSource = QStringLiteral("XSETTINGS Gtk/CursorThemeSize");
            }
        }
        if (theme.isEmpty() || size <= 0)
        {
            const SnapCoveXrmResult xrm = snapCoveReadXrm();
            if (theme.isEmpty() && !xrm.theme.isEmpty())
            {
                theme = xrm.theme;
                themeSource = QStringLiteral("Xrm Xcursor.theme");
            }
            if (size <= 0 && xrm.size > 0)
            {
                size = xrm.size;
                sizeSource = QStringLiteral("Xrm Xcursor.size");
            }
        }
#endif
    }

    if (theme.isEmpty() || size <= 0)
    {
        const SnapCoveGtkIniResult ini = snapCoveReadGtkSettingsIni();
        if (theme.isEmpty() && !ini.theme.isEmpty())
        {
            theme = ini.theme;
            themeSource = QStringLiteral("~/.config/gtk-3.0/settings.ini");
        }
        if (size <= 0 && ini.size > 0)
        {
            size = ini.size;
            sizeSource = QStringLiteral("~/.config/gtk-3.0/settings.ini");
        }
    }

    if (theme.isEmpty())
    {
        const QString gsettingsTheme =
            snapCoveReadGsettings(QStringLiteral("cursor-theme"), int(remainingBudgetMs()));
        if (!gsettingsTheme.isEmpty())
        {
            theme = gsettingsTheme;
            themeSource = QStringLiteral("gsettings cursor-theme");
        }
    }
    if (size <= 0)
    {
        const QString gsettingsSize =
            snapCoveReadGsettings(QStringLiteral("cursor-size"), int(remainingBudgetMs()));
        const int parsed = snapCoveParseCursorSize(gsettingsSize);
        if (parsed > 0)
        {
            size = parsed;
            sizeSource = QStringLiteral("gsettings cursor-size");
        }
    }

    if (qEnvironmentVariableIsEmpty("XCURSOR_THEME") && !theme.isEmpty())
    {
        qputenv("XCURSOR_THEME", theme.toUtf8());
    }
    if (qEnvironmentVariableIsEmpty("XCURSOR_SIZE") && size > 0)
    {
        qputenv("XCURSOR_SIZE", QByteArray::number(size));
    }

    const QString report =
        QStringLiteral("Linux 光标主题前置解析: theme=%1 (%2), size=%3 (%4), session=%5")
            .arg(theme.isEmpty() ? QStringLiteral("未解析") : theme,
                 themeSource.isEmpty() ? QStringLiteral("无") : themeSource,
                 size > 0 ? QString::number(size) : QStringLiteral("未解析"),
                 sizeSource.isEmpty() ? QStringLiteral("无") : sizeSource,
                 wayland ? QStringLiteral("wayland") : QStringLiteral("x11"));
    snapCoveCursorReportStorage() = report;
    return report;
#else
    return {};
#endif
}

QString snapCoveLinuxCursorEnvironmentReport()
{
    return snapCoveCursorReportStorage();
}

} // namespace snapcove
