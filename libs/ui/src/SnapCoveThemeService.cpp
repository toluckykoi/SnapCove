// @Author      ：幸运锦鲤
// @Time        : 2026-11-12
// @version     : C++
// @Update time : 2026-12-23
// @Description : 主题服务实现

#include <snapcove/SnapCoveLog.h>
#include <snapcove/SnapCovePlatformFont.h>
#include <snapcove/SnapCoveThemeService.h>
#include <snapcove/SnapCoveToolTip.h>

#include <QApplication>
#include <QGuiApplication>
#include <QPalette>
#include <QProcess>
#include <QSettings>
#include <QStandardPaths>
#include <QStyleFactory>
#include <QStyleHints>

#include <optional>

namespace snapcove
{

namespace
{

QString snapCoveBuildStyleSheet(bool dark)
{
    const QString background = dark ? QStringLiteral("#16181d") : QStringLiteral("#f7f8fa");
    const QString panel = dark ? QStringLiteral("#1e2127") : QStringLiteral("#ffffff");
    const QString input = dark ? QStringLiteral("#1e2127") : QStringLiteral("#ffffff");
    const QString text = dark ? QStringLiteral("#e8eaef") : QStringLiteral("#171d28");
    const QString muted = dark ? QStringLiteral("#8f96a3") : QStringLiteral("#717885");
    const QString border = dark ? QStringLiteral("#2f333b") : QStringLiteral("#e5e8ee");
    const QString hover = dark ? QStringLiteral("#272b32") : QStringLiteral("#f1f3f7");
    const QString accent = QStringLiteral("#3b82f6");

    return QStringLiteral(R"(
QWidget {
    background-color: %1;
    color: %4;
    font-family: "%9";
    font-size: 13px;
}
QMainWindow, QDialog, QMessageBox {
    background-color: %1;
}
QLabel {
    background: transparent;
}
QLabel:disabled {
    color: %5;
}
QPushButton {
    background-color: %2;
    border: 1px solid %6;
    border-radius: 6px;
    padding: 6px 14px;
    min-width: 64px;
}
QPushButton:hover {
    background-color: %7;
    border-color: %8;
}
QPushButton:pressed {
    background-color: %8;
    color: #ffffff;
}
QPushButton:disabled {
    color: %5;
    border-color: %6;
}
QLineEdit, QSpinBox, QDoubleSpinBox, QComboBox, QPlainTextEdit, QKeySequenceEdit {
    background-color: %3;
    border: 1px solid %6;
    border-radius: 5px;
    padding: 4px 6px;
    selection-background-color: %8;
    selection-color: #ffffff;
}
QLineEdit:focus, QSpinBox:focus, QDoubleSpinBox:focus, QComboBox:focus,
QPlainTextEdit:focus, QKeySequenceEdit:focus {
    border-color: %8;
}
QComboBox QAbstractItemView {
    background-color: %2;
    border: 1px solid %6;
    selection-background-color: %8;
    selection-color: #ffffff;
}
QListWidget {
    background-color: %2;
    border: 1px solid %6;
    border-radius: 6px;
    padding: 4px;
    outline: none;
}
QListWidget::item {
    border-radius: 4px;
    padding: 8px 10px;
}
QListWidget::item:hover {
    background-color: %7;
}
QListWidget::item:selected {
    background-color: %8;
    color: #ffffff;
}
QScrollArea {
    border: none;
    background: transparent;
}
QScrollArea > QWidget > QWidget {
    background: transparent;
}
QMenuBar {
    background-color: %2;
    border-bottom: 1px solid %6;
}
QMenuBar::item {
    padding: 5px 10px;
    background: transparent;
}
QMenuBar::item:selected {
    background-color: %8;
    color: #ffffff;
    border-radius: 4px;
}
QMenu {
    background-color: %2;
    border: 1px solid %6;
    border-radius: 8px;
    padding: 4px;
}
QMenu::item {
    padding: 6px 24px 6px 20px;
    border-radius: 4px;
}
QMenu::item:selected {
    background-color: %8;
    color: #ffffff;
}
QMenu::separator {
    height: 1px;
    background: %6;
    margin: 4px 8px;
}
QCheckBox {
    spacing: 8px;
    background: transparent;
}
QCheckBox::indicator {
    width: 16px;
    height: 16px;
    border: 1px solid %6;
    border-radius: 3px;
    background-color: %3;
}
QCheckBox::indicator:hover {
    border-color: %8;
}
QCheckBox::indicator:checked {
    background-color: %8;
    border-color: %8;
    image: url(:/snapcove/icons/check.png);
}
QCheckBox::indicator:disabled {
    background-color: %2;
    border-color: %6;
}
QGroupBox {
    border: 1px solid %6;
    border-radius: 6px;
    margin-top: 10px;
    padding-top: 8px;
}
QToolTip {
    background-color: %2;
    color: %4;
    border: 1px solid %6;
    padding: 4px 6px;
}
QScrollBar:vertical {
    background: transparent;
    width: 10px;
    margin: 2px;
}
QScrollBar::handle:vertical {
    background: %6;
    border-radius: 5px;
    min-height: 24px;
}
QScrollBar::handle:vertical:hover {
    background: %8;
}
QScrollBar::add-line:vertical, QScrollBar::sub-line:vertical {
    height: 0px;
}
QScrollBar:horizontal {
    background: transparent;
    height: 10px;
    margin: 2px;
}
QScrollBar::handle:horizontal {
    background: %6;
    border-radius: 5px;
    min-width: 24px;
}
QScrollBar::add-line:horizontal, QScrollBar::sub-line:horizontal {
    width: 0px;
}
)")
        .arg(background, panel, input, text, muted, border, hover, accent, snapCoveUiFontFamily());
}

#if defined(Q_OS_LINUX)
QString snapCoveRunHelper(const QString& program, const QStringList& arguments, int timeoutMs = 500)
{
    if (program.isEmpty() || QStandardPaths::findExecutable(program).isEmpty())
    {
        return {};
    }
    QProcess process;
    process.start(program, arguments, QIODevice::ReadOnly);
    if (!process.waitForStarted(timeoutMs))
    {
        return {};
    }
    if (!process.waitForFinished(timeoutMs))
    {
        process.kill();
        process.waitForFinished(100);
        return {};
    }
    if (process.exitStatus() != QProcess::NormalExit || process.exitCode() != 0)
    {
        return {};
    }
    return QString::fromLocal8Bit(process.readAllStandardOutput()).trimmed();
}

std::optional<bool> snapCoveLinuxSchemePrefersDark()
{
    const QString colorScheme =
        snapCoveRunHelper(QStringLiteral("gsettings"),
                          {QStringLiteral("get"), QStringLiteral("org.gnome.desktop.interface"),
                           QStringLiteral("color-scheme")});
    if (colorScheme.contains(QStringLiteral("prefer-dark")))
    {
        return true;
    }
    if (colorScheme.contains(QStringLiteral("prefer-light")))
    {
        return false;
    }

    const QString gtkTheme =
        snapCoveRunHelper(QStringLiteral("gsettings"),
                          {QStringLiteral("get"), QStringLiteral("org.gnome.desktop.interface"),
                           QStringLiteral("gtk-theme")});
    if (!gtkTheme.isEmpty())
    {
        return gtkTheme.contains(QStringLiteral("dark"), Qt::CaseInsensitive);
    }

    for (const QString& tool : {QStringLiteral("kreadconfig6"), QStringLiteral("kreadconfig5")})
    {
        const QString kdeScheme =
            snapCoveRunHelper(tool, {QStringLiteral("--file"), QStringLiteral("kdeglobals"),
                                     QStringLiteral("--group"), QStringLiteral("General"),
                                     QStringLiteral("--key"), QStringLiteral("ColorScheme")});
        if (!kdeScheme.isEmpty())
        {
            return kdeScheme.contains(QStringLiteral("dark"), Qt::CaseInsensitive);
        }
    }
    return std::nullopt;
}
#endif

QPalette snapCoveBuildPalette(bool dark)
{
    QPalette palette;
    if (dark)
    {
        palette.setColor(QPalette::Window, QColor(QStringLiteral("#16181d")));
        palette.setColor(QPalette::WindowText, QColor(QStringLiteral("#e8eaef")));
        palette.setColor(QPalette::Base, QColor(QStringLiteral("#1e2127")));
        palette.setColor(QPalette::AlternateBase, QColor(QStringLiteral("#252932")));
        palette.setColor(QPalette::Text, QColor(QStringLiteral("#e8eaef")));
        palette.setColor(QPalette::Button, QColor(QStringLiteral("#1e2127")));
        palette.setColor(QPalette::ButtonText, QColor(QStringLiteral("#e8eaef")));
        palette.setColor(QPalette::Highlight, QColor(QStringLiteral("#3b82f6")));
        palette.setColor(QPalette::HighlightedText, Qt::white);
        palette.setColor(QPalette::ToolTipBase, QColor(QStringLiteral("#1e2127")));
        palette.setColor(QPalette::ToolTipText, QColor(QStringLiteral("#e8eaef")));
        palette.setColor(QPalette::PlaceholderText, QColor(QStringLiteral("#8f96a3")));
        palette.setColor(QPalette::Disabled, QPalette::Text, QColor(QStringLiteral("#6b7280")));
        palette.setColor(QPalette::Disabled, QPalette::ButtonText,
                         QColor(QStringLiteral("#6b7280")));
    }
    else
    {
        palette.setColor(QPalette::Window, QColor(QStringLiteral("#f7f8fa")));
        palette.setColor(QPalette::WindowText, QColor(QStringLiteral("#171d28")));
        palette.setColor(QPalette::Base, QColor(QStringLiteral("#ffffff")));
        palette.setColor(QPalette::AlternateBase, QColor(QStringLiteral("#f1f3f7")));
        palette.setColor(QPalette::Text, QColor(QStringLiteral("#171d28")));
        palette.setColor(QPalette::Button, QColor(QStringLiteral("#ffffff")));
        palette.setColor(QPalette::ButtonText, QColor(QStringLiteral("#171d28")));
        palette.setColor(QPalette::Highlight, QColor(QStringLiteral("#3b82f6")));
        palette.setColor(QPalette::HighlightedText, Qt::white);
        palette.setColor(QPalette::ToolTipBase, QColor(QStringLiteral("#ffffff")));
        palette.setColor(QPalette::ToolTipText, QColor(QStringLiteral("#171d28")));
        palette.setColor(QPalette::PlaceholderText, QColor(QStringLiteral("#717885")));
        palette.setColor(QPalette::Disabled, QPalette::Text, QColor(QStringLiteral("#a5abb5")));
        palette.setColor(QPalette::Disabled, QPalette::ButtonText,
                         QColor(QStringLiteral("#a5abb5")));
    }
    return palette;
}

}

SnapCoveThemeService::SnapCoveThemeService(QApplication* application, QObject* parent)
    : QObject(parent), snapCoveApplication_(application)
{
    if (snapCoveApplication_)
    {
        snapCoveApplication_->setStyle(QStyleFactory::create(QStringLiteral("Fusion")));
    }

    if (auto* hints = QGuiApplication::styleHints())
    {
        connect(hints, &QStyleHints::colorSchemeChanged, this,
                [this](Qt::ColorScheme)
                {
                    if (snapCoveMode_ == QStringLiteral("system"))
                    {
                        snapCoveApply(isDarkSystemTheme());
                    }
                });
    }
    snapCoveStartSystemThemeMonitor();
}

SnapCoveThemeService::~SnapCoveThemeService()
{
    if (snapCoveThemeMonitor_)
    {
        disconnect(snapCoveThemeMonitor_, nullptr, this, nullptr);
        if (snapCoveThemeMonitor_->state() != QProcess::NotRunning)
        {
            snapCoveThemeMonitor_->terminate();
            if (!snapCoveThemeMonitor_->waitForFinished(300))
            {
                snapCoveThemeMonitor_->kill();
                snapCoveThemeMonitor_->waitForFinished(100);
            }
        }
        snapCoveThemeMonitor_->deleteLater();
        snapCoveThemeMonitor_ = nullptr;
    }
}

void SnapCoveThemeService::snapCoveStartSystemThemeMonitor()
{
#if defined(Q_OS_LINUX)
    if (snapCoveThemeMonitor_ ||
        QStandardPaths::findExecutable(QStringLiteral("gsettings")).isEmpty())
    {
        return;
    }
    snapCoveThemeMonitor_ = new QProcess(this);
    snapCoveThemeMonitor_->setProcessChannelMode(QProcess::MergedChannels);
    const auto handleMonitorOutput = [this]
    {
        if (!snapCoveThemeMonitor_)
        {
            return;
        }

        const QByteArray changedKeys = snapCoveThemeMonitor_->readAllStandardOutput() +
                                       snapCoveThemeMonitor_->readAllStandardError();
        const bool dark = isDarkSystemTheme();
        SNAPCOVE_LOG_DEBUG(logcategory::Ui,
                           QStringLiteral("系统主题设置变化: %1 dark=%2")
                               .arg(QString::fromLocal8Bit(changedKeys).trimmed(),
                                    dark ? QStringLiteral("true") : QStringLiteral("false")));
        if (snapCoveMode_ == QStringLiteral("system"))
        {
            snapCoveApply(dark);
        }
    };
    connect(snapCoveThemeMonitor_, &QProcess::readyRead, this, handleMonitorOutput);
    connect(snapCoveThemeMonitor_, &QProcess::finished, this,
            [this](int exitCode, QProcess::ExitStatus status)
            {
                SNAPCOVE_LOG_WARN(logcategory::Ui,
                                  QStringLiteral("系统主题监听已退出: code=%1 status=%2")
                                      .arg(exitCode)
                                      .arg(int(status)));
            });
    connect(snapCoveThemeMonitor_, &QProcess::errorOccurred, this,
            [this](QProcess::ProcessError error)
            {
                if (error == QProcess::FailedToStart)
                {
                    SNAPCOVE_LOG_WARN(logcategory::Ui, QStringLiteral("系统主题监听启动失败"));
                }
            });
    snapCoveThemeMonitor_->start(
        QStringLiteral("gsettings"),
        {QStringLiteral("monitor"), QStringLiteral("org.gnome.desktop.interface")});
    if (!snapCoveThemeMonitor_->waitForStarted(1000))
    {
        SNAPCOVE_LOG_WARN(
            logcategory::Ui,
            QStringLiteral("系统主题监听启动失败: %1").arg(snapCoveThemeMonitor_->errorString()));
        snapCoveThemeMonitor_->deleteLater();
        snapCoveThemeMonitor_ = nullptr;
        return;
    }
    SNAPCOVE_LOG_DEBUG(logcategory::Ui, QStringLiteral("系统主题监听已启动"));
#endif
}

void SnapCoveThemeService::applyMode(const QString& mode)
{
    snapCoveMode_ = mode.isEmpty() ? QStringLiteral("system") : mode;
    bool dark = false;
    if (snapCoveMode_ == QStringLiteral("dark"))
    {
        dark = true;
    }
    else if (snapCoveMode_ == QStringLiteral("light"))
    {
        dark = false;
    }
    else
    {
        dark = isDarkSystemTheme();
    }
    snapCoveApply(dark);
    SNAPCOVE_LOG_INFO(logcategory::Ui, QStringLiteral("主题模式: %1 dark=%2")
                                           .arg(snapCoveMode_, dark ? QStringLiteral("true")
                                                                    : QStringLiteral("false")));
}

QString SnapCoveThemeService::mode() const
{
    return snapCoveMode_;
}

bool SnapCoveThemeService::isDark() const
{
    return snapCoveDark_;
}

QStringList SnapCoveThemeService::supportedModes()
{
    return {QStringLiteral("system"), QStringLiteral("light"), QStringLiteral("dark")};
}

bool SnapCoveThemeService::isDarkSystemTheme()
{
#if defined(Q_OS_LINUX)

    if (const std::optional<bool> linuxDark = snapCoveLinuxSchemePrefersDark())
    {
        return *linuxDark;
    }
#endif

    const Qt::ColorScheme scheme = QGuiApplication::styleHints()->colorScheme();
    if (scheme == Qt::ColorScheme::Dark)
    {
        return true;
    }
    if (scheme == Qt::ColorScheme::Light)
    {
        return false;
    }

#if defined(Q_OS_WIN)
    QSettings personalize(
        QStringLiteral(
            "HKEY_CURRENT_USER\\Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize"),
        QSettings::NativeFormat);
    return personalize.value(QStringLiteral("AppsUseLightTheme"), 1).toInt() == 0;
#else
    const QColor windowColor = QApplication::palette().color(QPalette::Window);
    return windowColor.lightness() < 128;
#endif
}

void SnapCoveThemeService::snapCoveApply(bool dark)
{
    if (!snapCoveApplication_)
    {
        return;
    }
    if (snapCoveDarkApplied_ && dark == snapCoveDark_)
    {
        return;
    }
    const bool changed = snapCoveDarkApplied_ && dark != snapCoveDark_;
    snapCoveDark_ = dark;
    snapCoveDarkApplied_ = true;
    snapCoveApplication_->setPalette(snapCoveBuildPalette(dark));
    snapCoveApplication_->setStyleSheet(snapCoveBuildStyleSheet(dark));
    SnapCoveToolTip::applyTheme(dark);
    if (changed)
    {
        emit snapCoveDarkChanged(dark);
    }
}

}
