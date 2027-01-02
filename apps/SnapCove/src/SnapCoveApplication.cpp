// @Author      ：幸运锦鲤
// @Time        : 2026-11-12
// @version     : C++
// @Update time : 2026-12-23
// @Description : 应用主类实现，负责初始化服务、插件、托盘并协调全局应用流程

#include <SnapCoveApplication.h>

#include <SnapCoveRecordE2eVerify.h>
#include <snapcove/SnapCoveActionRegistry.h>
#include <snapcove/SnapCoveAnnotationIcons.h>
#include <snapcove/SnapCoveAnnotationPropertyPanel.h>
#include <snapcove/SnapCoveAnnotationRegistry.h>
#include <snapcove/SnapCoveAnnotationToolBar.h>
#include <snapcove/SnapCoveAnnotationView.h>
#include <snapcove/SnapCoveAppPaths.h>
#include <snapcove/SnapCoveApplicationMode.h>
#include <snapcove/SnapCoveAsyncCopy.h>
#include <snapcove/SnapCoveAutostartService.h>
#include <snapcove/SnapCoveBuiltinExporters.h>
#include <snapcove/SnapCoveClipboardService.h>
#include <snapcove/SnapCoveClipboardStorage.h>
#include <snapcove/SnapCoveConfigService.h>
#include <snapcove/SnapCoveConsole.h>
#include <snapcove/SnapCoveCoordinateMapper.h>
#include <snapcove/SnapCoveCrashHandler.h>
#include <snapcove/SnapCoveDiagnostics.h>
#include <snapcove/SnapCoveEditorService.h>
#include <snapcove/SnapCoveEventBus.h>
#include <snapcove/SnapCoveEventTrack.h>
#include <snapcove/SnapCoveExporterRegistry.h>
#include <snapcove/SnapCoveFileNaming.h>
#include <snapcove/SnapCoveFirstRunDialog.h>
#include <snapcove/SnapCoveHistoryDialog.h>
#include <snapcove/SnapCoveHistoryService.h>
#include <snapcove/SnapCoveLog.h>
#if defined(Q_OS_LINUX)
#include <snapcove/SnapCoveLinuxCursorEnvironment.h>
#endif
#include <snapcove/SnapCoveLoggerService.h>
#include <snapcove/SnapCoveLongShotService.h>
#include <snapcove/SnapCoveLongShotStitcher.h>
#include <snapcove/SnapCoveMultiTrackRecorder.h>
#include <snapcove/SnapCoveOcrEngine.h>
#include <snapcove/SnapCoveOutputService.h>
#include <snapcove/SnapCoveOutputSettings.h>
#include <snapcove/SnapCoveOverlayManager.h>
#include <snapcove/SnapCoveOverlayService.h>
#include <snapcove/SnapCoveOverlayWindow.h>
#include <snapcove/SnapCovePlatformCaptureService.h>
#include <snapcove/SnapCovePlatformFont.h>
#include <snapcove/SnapCovePlatformService.h>
#include <snapcove/SnapCovePluginHost.h>
#include <snapcove/SnapCovePopupLayer.h>
#include <snapcove/SnapCoveQuickPasteWindow.h>
#include <snapcove/SnapCoveRecordService.h>
#include <snapcove/SnapCoveRecordWindow.h>
#if defined(Q_OS_LINUX)
#include <snapcove/SnapCoveLinuxSession.h>
#endif
#include <snapcove/SnapCoveSettingsDialog.h>
#include <snapcove/SnapCoveSettingsHost.h>
#include <snapcove/SnapCoveSingleInstanceGuard.h>
#include <snapcove/SnapCoveStorageService.h>
#include <snapcove/SnapCoveThemeService.h>
#include <snapcove/SnapCoveToolTip.h>
#include <snapcove/SnapCoveTranslationService.h>
#include <snapcove/SnapCoveUiAutomationDetector.h>
#include <snapcove/SnapCoveUiDiagnostics.h>
#include <snapcove/SnapCoveUiRegistry.h>
#include <snapcove/SnapCoveVersion.h>
#include <snapcove/SnapCoveWindowDetector.h>

#include <chrono>
#include <thread>

#include <QAbstractButton>
#include <QAction>
#include <QApplication>
#include <QColor>
#include <QComboBox>
#include <QCoreApplication>
#include <QCursor>
#include <QDateTime>
#include <QDialog>
#include <QDir>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QFileInfo>
#include <QFont>
#include <QGuiApplication>
#include <QHash>
#include <QIcon>
#include <QImage>
#include <QImageReader>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonValue>
#include <QKeySequence>
#include <QLinearGradient>
#include <QMenu>
#include <QMessageBox>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPalette>
#include <QPixmap>
#include <QProcess>
#include <QPushButton>
#include <QRegularExpression>
#include <QScreen>
#include <QSysInfo>
#include <QSystemTrayIcon>
#include <QTemporaryDir>
#include <QThread>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>
#include <QWidget>
#include <QtConcurrent/QtConcurrentRun>

#include <algorithm>
#include <cmath>

#if defined(Q_OS_WIN)

#include <windows.h>
#include <psapi.h>

#elif defined(Q_OS_LINUX)
#include <snapcove/SnapCoveX11Support.h>

#include <X11/Xlib.h>

#undef Bool
#undef Status

#include <cstdio>
#include <signal.h>
#elif defined(Q_OS_MACOS)
#include <snapcove/SnapCoveMacSupport.h>

#include <fcntl.h>
#include <mach-o/dyld.h>
#include <mach/mach.h>
#include <mach/task_info.h>
#include <unistd.h>

#include <cerrno>
#endif

namespace snapcove
{

namespace
{

void snapCovePrintJson(const QJsonObject& object)
{
    SnapCoveConsole::writeStdout(
        QString::fromUtf8(QJsonDocument(object).toJson(QJsonDocument::Indented)));
}

#if defined(Q_OS_MACOS)
bool snapCoveEnsureScreenCaptureAccess(bool interactive, QString* error)
{
    if (mac::screenCaptureAuthorized())
    {
        return true;
    }

    const QString requiredMessage =
        QStringLiteral("SnapCove 需要“屏幕录制”权限才能截图、长截图和录屏。"
                       "请前往“系统设置 → 隐私与安全性 → 屏幕录制”"
                       "（新系统可能显示为“屏幕与系统音频录制”）勾选 SnapCove，"
                       "然后完全退出并重新启动。");
    if (!interactive)
    {
        if (error)
        {
            *error = requiredMessage;
        }
        return false;
    }

    QMessageBox prompt;
    prompt.setIcon(QMessageBox::Warning);
    prompt.setWindowTitle(QStringLiteral("SnapCove"));
    prompt.setText(QStringLiteral("需要授予“屏幕录制”权限"));
    prompt.setInformativeText(
        QStringLiteral("截图、长截图和录屏都依赖此权限。\n\n"
                       "点击“继续授权”后，macOS 会显示系统授权提示；"
                       "如果提示未出现，请点击“打开系统设置”手动勾选 SnapCove。"));
    auto* authorizeButton = prompt.addButton(QStringLiteral("继续授权"), QMessageBox::AcceptRole);
    auto* settingsButton =
        prompt.addButton(QStringLiteral("打开系统设置"), QMessageBox::ActionRole);
    prompt.addButton(QStringLiteral("退出"), QMessageBox::RejectRole);
    prompt.setDefaultButton(authorizeButton);
    prompt.exec();
    if (prompt.clickedButton() == settingsButton)
    {
        if (mac::requestScreenCaptureAccess() && mac::screenCaptureAuthorized())
        {
            return true;
        }
        mac::openScreenCapturePrivacySettings();
        SNAPCOVE_LOG_WARN(logcategory::App, requiredMessage);
        if (error)
        {
            error->clear();
        }
        return false;
    }
    if (prompt.clickedButton() != authorizeButton)
    {
        if (error)
        {
            error->clear();
        }
        return false;
    }

    const bool requested = mac::requestScreenCaptureAccess();
    if (requested && mac::screenCaptureAuthorized())
    {
        return true;
    }

    QMessageBox denied;
    denied.setIcon(QMessageBox::Critical);
    denied.setWindowTitle(QStringLiteral("SnapCove"));
    denied.setText(QStringLiteral("尚未获得“屏幕录制”权限"));
    denied.setInformativeText(
        QStringLiteral("请在“系统设置 → 隐私与安全性 → 屏幕录制”"
                       "（新系统可能显示为“屏幕与系统音频录制”）中勾选 SnapCove。\n\n"
                       "修改权限后必须完全退出并重新启动 SnapCove。"));
    auto* deniedSettingsButton =
        denied.addButton(QStringLiteral("打开系统设置"), QMessageBox::ActionRole);
    denied.addButton(QStringLiteral("退出"), QMessageBox::RejectRole);
    denied.setDefaultButton(deniedSettingsButton);
    denied.exec();
    if (denied.clickedButton() == deniedSettingsButton)
    {
        mac::openScreenCapturePrivacySettings();
    }
    SNAPCOVE_LOG_WARN(logcategory::App, requiredMessage);
    if (error)
    {
        error->clear();
    }
    return false;
}
#endif

QString snapCoveSanitizeFilePart(const QString& text)
{
    QString result = text;
    for (QChar& character : result)
    {
        if (!character.isLetterOrNumber() && character != QLatin1Char('-') &&
            character != QLatin1Char('_'))
        {
            character = QLatin1Char('_');
        }
    }
    return result.isEmpty() ? QStringLiteral("unknown") : result;
}

QPixmap snapCovePaintAppIcon(int size, qreal contentScale = 1.0)
{
    QPixmap pixmap(size, size);
    pixmap.fill(Qt::transparent);

    QPainter painter(&pixmap);
    painter.setRenderHint(QPainter::Antialiasing, true);
    painter.translate(size / 2.0, size / 2.0);
    painter.scale(size / 64.0 * contentScale, size / 64.0 * contentScale);
    painter.translate(-32.0, -32.0);

    const bool simplified = size <= 32;

    QLinearGradient background(10, 6, 54, 58);
    background.setColorAt(0.0, QColor(0xFF, 0xFF, 0xFF));
    background.setColorAt(1.0, simplified ? QColor(0xF4, 0xF8, 0xFF) : QColor(0xEA, 0xF4, 0xFF));

    painter.setPen(Qt::NoPen);
    painter.setBrush(background);
    painter.drawRoundedRect(QRectF(4, 4, 56, 56), 13.5, 13.5);

    painter.setBrush(Qt::NoBrush);
    painter.setPen(QPen(QColor(0xDC, 0xE7, 0xF7), 0.5));
    painter.drawRoundedRect(QRectF(4.5, 4.5, 55, 55), 13, 13);

    QColor selectionFill(0xB9, 0xD8, 0xFF);
    selectionFill.setAlphaF(simplified ? 0.35 : 0.28);
    painter.setPen(Qt::NoPen);
    painter.setBrush(selectionFill);
    painter.drawRoundedRect(QRectF(18.75, 18.75, 26.5, 26.5), 4, 4);

    QLinearGradient ink(18.75, 17.5, 45.25, 46.5);
    ink.setColorAt(0.0, QColor(0x0B, 0x4F, 0xE0));
    ink.setColorAt(1.0, QColor(0x16, 0xB8, 0xFF));
    QPen inkPen(simplified ? QBrush(QColor(0x0B, 0x63, 0xF6)) : QBrush(ink),
                simplified ? 6.25 : 5.625, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin);

    QPainterPath frame;
    frame.moveTo(18.75, 26.25);
    frame.lineTo(18.75, 18.75);
    frame.lineTo(26.25, 18.75);
    frame.moveTo(37.75, 18.75);
    frame.lineTo(45.25, 18.75);
    frame.lineTo(45.25, 26.25);
    frame.moveTo(45.25, 37.75);
    frame.lineTo(45.25, 45.25);
    frame.lineTo(37.75, 45.25);
    frame.moveTo(26.25, 45.25);
    frame.lineTo(18.75, 45.25);
    frame.lineTo(18.75, 37.75);

    painter.setBrush(Qt::NoBrush);
    painter.setPen(inkPen);
    painter.drawPath(frame);

    QPainterPath star;
    if (simplified)
    {
        star.moveTo(32.0, 24.375);
        star.quadTo(33.375, 30.625, 39.625, 32.0);
        star.quadTo(33.375, 33.375, 32.0, 39.625);
        star.quadTo(30.625, 33.375, 24.375, 32.0);
        star.quadTo(30.625, 30.625, 32.0, 24.375);
    }
    else
    {
        star.moveTo(32.0, 25.625);
        star.quadTo(33.25, 30.625, 38.25, 32.0);
        star.quadTo(33.25, 33.375, 32.0, 38.375);
        star.quadTo(30.75, 33.375, 25.75, 32.0);
        star.quadTo(30.75, 30.625, 32.0, 25.625);
    }
    star.closeSubpath();

    painter.setPen(Qt::NoPen);
    painter.setBrush(simplified ? QBrush(QColor(0x0B, 0x63, 0xF6)) : QBrush(ink));
    painter.drawPath(star);

    painter.setBrush(QColor(0x8F, 0xE8, 0xFF));
    const qreal dotRadius = simplified ? 2.5 : 1.875;
    painter.drawEllipse(QPointF(32.0, 32.0), dotRadius, dotRadius);

    if (!simplified)
    {
        QPainterPath sparkle;
        sparkle.moveTo(52.25, 9.375);
        sparkle.quadTo(52.875, 11.125, 54.625, 11.75);
        sparkle.quadTo(52.875, 12.375, 52.25, 14.125);
        sparkle.quadTo(51.625, 12.375, 49.875, 11.75);
        sparkle.quadTo(51.625, 11.125, 52.25, 9.375);
        sparkle.closeSubpath();
        painter.setBrush(QColor(0x8F, 0xE8, 0xFF));
        painter.drawPath(sparkle);
    }

    painter.end();

    return pixmap;
}

QIcon snapCoveMakeAppIcon()
{
    QIcon icon;
    for (int size : {16, 20, 24, 32, 40, 48, 64, 128, 256})
    {
        icon.addPixmap(snapCovePaintAppIcon(size));
    }
    return icon;
}

QIcon snapCoveMakeTrayIcon()
{
    QIcon icon;
    for (int size : {16, 20, 24, 32, 40, 48, 64})
    {
        icon.addPixmap(snapCovePaintAppIcon(size, 1.14));
    }
    return icon;
}

QString snapCoveTrayToolTip()
{
    return QStringLiteral("%1 %2").arg(QStringLiteral(SNAPCOVE_PRODUCT_NAME),
                                       QStringLiteral(SNAPCOVE_VERSION_DISPLAY));
}

SnapCoveConfigItemSchema snapCoveSchema(const QString& key, SnapCoveConfigType type,
                                        const QString& page, const QString& group,
                                        const QString& labelKey, const QVariant& defaultValue,
                                        const QString& descriptionKey = {})
{
    SnapCoveConfigItemSchema item =
        snapCoveConfigItem(key, type, page, group, labelKey, defaultValue);
    item.descriptionKey = descriptionKey;
    return item;
}

SnapCoveConfigItemSchema snapCoveEnumSchema(const QString& key, const QString& page,
                                            const QString& group, const QString& labelKey,
                                            const QStringList& options, const QString& defaultValue)
{
    SnapCoveConfigItemSchema item =
        snapCoveSchema(key, SnapCoveConfigType::Enum, page, group, labelKey, defaultValue);
    item.constraints.insert(QStringLiteral("options"), options);
    return item;
}

SnapCoveConfigItemSchema snapCoveBoolSchema(const QString& key, const QString& page,
                                            const QString& group, const QString& labelKey,
                                            bool defaultValue, const QString& descriptionKey = {})
{
    return snapCoveSchema(key, SnapCoveConfigType::Bool, page, group, labelKey, defaultValue,
                          descriptionKey);
}

SnapCoveConfigItemSchema snapCoveIntSchema(const QString& key, const QString& page,
                                           const QString& group, const QString& labelKey,
                                           int defaultValue, int minimum, int maximum,
                                           const QString& descriptionKey = {})
{
    SnapCoveConfigItemSchema item = snapCoveSchema(key, SnapCoveConfigType::Int, page, group,
                                                   labelKey, defaultValue, descriptionKey);
    item.constraints.insert(QStringLiteral("min"), minimum);
    item.constraints.insert(QStringLiteral("max"), maximum);
    return item;
}

SnapCoveConfigItemSchema snapCoveStringSchema(const QString& key, const QString& page,
                                              const QString& group, const QString& labelKey,
                                              const QString& defaultValue,
                                              const QString& descriptionKey = {})
{
    return snapCoveSchema(key, SnapCoveConfigType::String, page, group, labelKey, defaultValue,
                          descriptionKey);
}

SnapCoveConfigItemSchema snapCovePathSchema(const QString& key, const QString& page,
                                            const QString& group, const QString& labelKey,
                                            const QString& defaultValue)
{
    return snapCoveSchema(key, SnapCoveConfigType::Path, page, group, labelKey, defaultValue);
}

QString snapCoveShortcutConfigKey(const QString& actionId)
{
    return QStringLiteral("snapcove.shortcuts.%1").arg(actionId);
}

QJsonObject snapCoveProcessMetrics()
{
    QJsonObject metrics;
#if defined(Q_OS_WIN)
    DWORD handleCount = 0;
    if (GetProcessHandleCount(GetCurrentProcess(), &handleCount))
    {
        metrics.insert(QStringLiteral("handleCount"), double(handleCount));
    }
    PROCESS_MEMORY_COUNTERS_EX counters{};
    counters.cb = sizeof(counters);
    if (GetProcessMemoryInfo(GetCurrentProcess(),
                             reinterpret_cast<PROCESS_MEMORY_COUNTERS*>(&counters),
                             sizeof(counters)))
    {
        metrics.insert(QStringLiteral("workingSetMB"),
                       double(counters.WorkingSetSize) / (1024.0 * 1024.0));
        metrics.insert(QStringLiteral("privateMB"),
                       double(counters.PrivateUsage) / (1024.0 * 1024.0));
    }
#elif defined(Q_OS_LINUX)
    QFile statusFile(QStringLiteral("/proc/self/status"));
    if (statusFile.open(QIODevice::ReadOnly | QIODevice::Text))
    {
        const QString status = QString::fromLatin1(statusFile.readAll());
        const auto readKb = [&status](const QString& key) -> double
        {
            const QRegularExpression expression(QStringLiteral("^%1:\\s+(\\d+)\\s+kB").arg(key),
                                                QRegularExpression::MultilineOption);
            const QRegularExpressionMatch match = expression.match(status);
            return match.hasMatch() ? match.captured(1).toDouble() / 1024.0 : 0.0;
        };
        const double rss = readKb(QStringLiteral("VmRSS"));
        const double data = readKb(QStringLiteral("VmData"));
        if (rss > 0.0)
        {
            metrics.insert(QStringLiteral("workingSetMB"), rss);
        }
        if (data > 0.0)
        {
            metrics.insert(QStringLiteral("privateMB"), data);
        }
        const QRegularExpression threadExpression(QStringLiteral("^Threads:\\s+(\\d+)\\s*$"),
                                                  QRegularExpression::MultilineOption);
        const QRegularExpressionMatch threadMatch = threadExpression.match(status);
        if (threadMatch.hasMatch())
        {
            metrics.insert(QStringLiteral("threadCount"), threadMatch.captured(1).toDouble());
        }
    }
    const QStringList fds =
        QDir(QStringLiteral("/proc/self/fd"))
            .entryList(QDir::Files | QDir::Dirs | QDir::System | QDir::NoDotAndDotDot);
    metrics.insert(QStringLiteral("handleCount"), double(fds.size()));
#elif defined(Q_OS_MACOS)

    mach_task_basic_info_data_t basic{};
    mach_msg_type_number_t count = MACH_TASK_BASIC_INFO_COUNT;
    if (task_info(mach_task_self(), MACH_TASK_BASIC_INFO, reinterpret_cast<task_info_t>(&basic),
                  &count) == KERN_SUCCESS)
    {
        metrics.insert(QStringLiteral("workingSetMB"),
                       double(basic.resident_size) / (1024.0 * 1024.0));
        metrics.insert(QStringLiteral("privateMB"), double(basic.virtual_size) / (1024.0 * 1024.0));
    }
    task_vm_info_data_t vm{};
    mach_msg_type_number_t vmCount = TASK_VM_INFO_COUNT;
    if (task_info(mach_task_self(), TASK_VM_INFO, reinterpret_cast<task_info_t>(&vm), &vmCount) ==
        KERN_SUCCESS)
    {
        metrics.insert(QStringLiteral("privateMB"), double(vm.phys_footprint) / (1024.0 * 1024.0));
    }

    int fdCount = 0;
    for (int fd = 0; fd < 4096; ++fd)
    {
        errno = 0;
        if (fcntl(fd, F_GETFD) != -1 || errno != EBADF)
        {
            ++fdCount;
        }
    }
    metrics.insert(QStringLiteral("handleCount"), double(fdCount));
#endif
    return metrics;
}

bool snapCoveSendHotkeyChord()
{
#if defined(Q_OS_WIN)
    INPUT inputs[6]{};
    for (INPUT& input : inputs)
    {
        input.type = INPUT_KEYBOARD;
    }
    inputs[0].ki.wVk = VK_CONTROL;
    inputs[1].ki.wVk = VK_MENU;
    inputs[2].ki.wVk = VK_F12;
    inputs[3].ki.wVk = VK_F12;
    inputs[3].ki.dwFlags = KEYEVENTF_KEYUP;
    inputs[4].ki.wVk = VK_MENU;
    inputs[4].ki.dwFlags = KEYEVENTF_KEYUP;
    inputs[5].ki.wVk = VK_CONTROL;
    inputs[5].ki.dwFlags = KEYEVENTF_KEYUP;
    return SendInput(ARRAYSIZE(inputs), inputs, sizeof(INPUT)) == ARRAYSIZE(inputs);
#elif defined(Q_OS_LINUX)
    QString error;
    const bool ok =
        snapcove::x11::sendKeySequence(QKeySequence(QStringLiteral("Ctrl+Shift+F9")), &error);
    if (!ok)
    {
        SNAPCOVE_LOG_WARN(logcategory::Platform, QStringLiteral("发送热键失败: %1").arg(error));
    }
    return ok;
#else
    return false;
#endif
}

QRect snapCoveFocusedTextInputRect(const SnapCovePlatformServiceInterface* platform, int timeoutMs)
{
    if (!platform)
    {
        return QRect();
    }

    static bool snapCoveProbeInFlight = false;
    if (snapCoveProbeInFlight)
    {
        return QRect();
    }
    snapCoveProbeInFlight = true;
    platform->requestFocusedTextInputProbe();
    QElapsedTimer timer;
    timer.start();
    while (platform->focusedTextInputProbePending() && timer.elapsed() < timeoutMs)
    {
        QCoreApplication::processEvents(QEventLoop::ExcludeUserInputEvents, 8);
    }
    snapCoveProbeInFlight = false;
    QRect rect;
    if (!platform->focusedTextInputProbePending() &&
        platform->takeFocusedTextInputRect(&rect, 5000))
    {
        return rect;
    }
    return QRect();
}

}

SnapCoveApplication::SnapCoveApplication(QApplication* application, bool interactive,
                                         QObject* parent)
    : QObject(parent), snapCoveApplication_(application), snapCoveInteractive_(interactive)
{
}

SnapCoveApplication::~SnapCoveApplication()
{
    shutdown();
}

bool SnapCoveApplication::initialize(QString* error)
{
    if (snapCoveInitialized_)
    {
        return true;
    }

    setApplicationMode(snapCoveInteractive_ ? SnapCoveApplicationMode::Interactive
                                            : SnapCoveApplicationMode::CommandLine);

    QString pathsError;
    if (!SnapCoveAppPaths::initialize(&pathsError))
    {
        if (error)
        {
            *error = pathsError;
        }
        return false;
    }

    QString logError;
    if (!SnapCoveLog::initialize(SnapCoveAppPaths::logDir(), SnapCoveLogLevel::Info, &logError))
    {
        SnapCoveConsole::writeStderr(
            QStringLiteral("SnapCove log init failed: %1\n").arg(logError));
    }

    QString crashError;
    if (!SnapCoveCrashHandler::install(SnapCoveAppPaths::logDir(),
                                       QStringLiteral(SNAPCOVE_VERSION_STRING), &crashError))
    {
        SNAPCOVE_LOG_WARN(logcategory::App,
                          QStringLiteral("崩溃处理器安装失败: %1").arg(crashError));
    }

    snapCoveApplication_->setOrganizationName(QStringLiteral("SnapCove"));
    snapCoveApplication_->setApplicationName(QStringLiteral("SnapCove"));
    snapCoveApplication_->setApplicationVersion(QStringLiteral(SNAPCOVE_VERSION_STRING));
    snapCoveApplication_->setQuitOnLastWindowClosed(false);
    snapCoveApplication_->setWindowIcon(snapCoveMakeAppIcon());

    SNAPCOVE_LOG_INFO(logcategory::App, QStringLiteral("SnapCove %1 启动，数据目录=%2")
                                            .arg(QStringLiteral(SNAPCOVE_VERSION_STRING),
                                                 SnapCoveAppPaths::dataDir()));
#if defined(Q_OS_LINUX)
    {
        const QString cursorReport = snapcove::snapCoveLinuxCursorEnvironmentReport();
        if (!cursorReport.isEmpty())
        {
            SNAPCOVE_LOG_INFO(logcategory::Platform, cursorReport);
        }
    }
#endif

    if (!snapCoveCreateServices(error))
    {
        return false;
    }

    if (!snapCoveLoadPlugins(error))
    {
        return false;
    }
    if (!snapCoveRegisterShortcutSchemas(error))
    {
        return false;
    }

    snapCoveInstallObservers();
    snapCoveInstallScreenWatchers();
    if (snapCoveInteractive_)
    {
        snapCoveBindShortcuts();
    }

    snapCoveInitialized_ = true;
    SNAPCOVE_LOG_INFO(logcategory::App,
                      QStringLiteral("应用初始化完成，插件 %1 个，屏幕 %2 个")
                          .arg(snapCovePluginHost_ ? snapCovePluginHost_->plugins().size() : 0)
                          .arg(snapCovePlatform_ ? snapCovePlatform_->screens().size() : 0));
    return true;
}

void SnapCoveApplication::startInteractive()
{
    if (!snapCoveInteractive_)
    {
        return;
    }

    while (QApplication::overrideCursor())
    {
        QApplication::restoreOverrideCursor();
    }

    snapCoveApplyAutostart();

    snapCoveBuildTrayMenu();

    for (int index = 0; index < snapCoveStartupWarnings_.size() && index < 3; ++index)
    {
        snapCoveShowTrayMessage(QStringLiteral("SnapCove"), snapCoveStartupWarnings_[index], true);
    }
    for (const QString& warning : snapCoveStartupWarnings_)
    {
        SNAPCOVE_LOG_WARN(logcategory::App, warning);
    }

    QTimer::singleShot(250, this, &SnapCoveApplication::snapCoveShowFirstRun);
}

void SnapCoveApplication::attachSingleInstance(SnapCoveSingleInstanceGuard* guard)
{
    if (!guard)
    {
        return;
    }
    connect(guard, &SnapCoveSingleInstanceGuard::snapCoveCommandReceived, this,
            &SnapCoveApplication::handleForwardedCommand);

    const QVector<QStringList> pending = guard->takePendingCommands();
    if (!pending.isEmpty())
    {
        SNAPCOVE_LOG_INFO(logcategory::App,
                          QStringLiteral("补发启动早期实例命令: %1 条").arg(pending.size()));
    }
    for (const QStringList& arguments : pending)
    {
        handleForwardedCommand(arguments);
    }
}

void SnapCoveApplication::handleForwardedCommand(const QStringList& arguments)
{
    QTimer::singleShot(0, this,
                       [this, arguments]
                       {
                           if (!snapCoveShuttingDown_)
                           {
                               snapCoveExecuteForwardedCommand(arguments);
                           }
                       });
}

void SnapCoveApplication::snapCoveExecuteForwardedCommand(const QStringList& arguments)
{
    if (arguments.contains(QStringLiteral("--quit")))
    {
        shutdown();
        if (snapCoveApplication_)
        {
            snapCoveApplication_->quit();
        }
        return;
    }
    if (arguments.contains(QStringLiteral("--settings")))
    {
        snapCoveOpenSettings();
        return;
    }
    if (arguments.contains(QStringLiteral("--open-history")))
    {
        snapCoveOpenHistory();
        return;
    }
    if (arguments.contains(QStringLiteral("--clipboard")))
    {
        snapCoveOpenClipboardQuickPaste();
        return;
    }
    if (arguments.contains(QStringLiteral("--translate-text")) && snapCoveActions_)
    {
        snapCoveActions_->trigger(QStringLiteral("snapcove.translate.text"));
        return;
    }
    const QString editImagePath = snapCoveArgumentValue(arguments, QStringLiteral("--edit-image"));
    if (!editImagePath.isEmpty() && snapCoveEditor_)
    {
        QString editError;
        if (!snapCoveEditor_->openEditorForFile(editImagePath, &editError))
        {
            if (snapCoveOutput_)
            {
                snapCoveOutput_->showError(snapCoveText(QStringLiteral("editor.openFailedTitle"),
                                                        QStringLiteral("无法打开图片")),
                                           editError);
            }
        }
        return;
    }
    const QString triggerActionId =
        snapCoveArgumentValue(arguments, QStringLiteral("--trigger-action"));
    if (!triggerActionId.isEmpty() && snapCoveActions_)
    {
        snapCoveActions_->trigger(triggerActionId);
        return;
    }
    if (snapCoveActions_)
    {
        if (arguments.contains(QStringLiteral("--capture-fullscreen")))
        {
            snapCoveActions_->trigger(QStringLiteral("snapcove.capture.fullscreen"));
            return;
        }
        if (arguments.contains(QStringLiteral("--capture-current-screen")))
        {
            snapCoveActions_->trigger(QStringLiteral("snapcove.capture.currentScreen"));
            return;
        }
        if (arguments.contains(QStringLiteral("--capture-region")))
        {
            snapCoveActions_->trigger(QStringLiteral("snapcove.capture.region"));
            return;
        }
        if (arguments.contains(QStringLiteral("--capture-translate")))
        {
            snapCoveActions_->trigger(QStringLiteral("snapcove.capture.translate"));
            return;
        }
        if (arguments.contains(QStringLiteral("--pin-clipboard")))
        {
            if (!snapCoveActions_->trigger(QStringLiteral("snapcove.pin.clipboard")) &&
                snapCoveOutput_)
            {
                snapCoveOutput_->showToast(snapCoveText(QStringLiteral("pin.clipboardEmpty"),
                                                        QStringLiteral("剪贴板没有可贴图的内容")),
                                           2500);
            }
            return;
        }
    }

    if (snapCoveOutput_)
    {
        snapCoveOutput_->showToast(snapCoveText(QStringLiteral("app.toast.alreadyRunning"),
                                                QStringLiteral("SnapCove 已在运行")),
                                   2000);
    }
}

int SnapCoveApplication::runCli(const QStringList& arguments)
{
    if (arguments.contains(QStringLiteral("--screens")))
    {
        return snapCoveCliScreens();
    }
    if (arguments.contains(QStringLiteral("--plugins")))
    {
        return snapCoveCliPlugins();
    }
    if (arguments.contains(QStringLiteral("--selftest-capture")))
    {
        return snapCoveCliCaptureAll(arguments, true);
    }
    if (arguments.contains(QStringLiteral("--capture-all")))
    {
        return snapCoveCliCaptureAll(arguments, false);
    }
    if (arguments.contains(QStringLiteral("--selftest-window-capture")))
    {
        return snapCoveCliWindowCapture(arguments);
    }
    if (arguments.contains(QStringLiteral("--element-probe-selftest")))
    {
        return snapCoveCliElementProbeSelftest(arguments);
    }
    if (arguments.contains(QStringLiteral("--soak-element-probe")))
    {
        return snapCoveCliSoakElementProbe(arguments);
    }
    if (arguments.contains(QStringLiteral("--soak-capture")))
    {
        return snapCoveCliSoak(arguments);
    }
    if (arguments.contains(QStringLiteral("--soak-history")))
    {
        return snapCoveCliSoakHistory(arguments);
    }
    if (arguments.contains(QStringLiteral("--diagnostics")))
    {
        return snapCoveCliDiagnostics();
    }
    if (arguments.contains(QStringLiteral("--overlay-selftest")))
    {
        return snapCoveCliOverlaySelftest(arguments);
    }
    if (arguments.contains(QStringLiteral("--inline-edit-selftest")))
    {
        return snapCoveCliInlineEditSelftest(arguments);
    }
    if (arguments.contains(QStringLiteral("--longshot-selftest")))
    {
        return snapCoveCliLongShotSelftest(arguments);
    }
    if (arguments.contains(QStringLiteral("--longshot-e2e-selftest")))
    {
        return snapCoveCliLongShotE2eSelftest(arguments);
    }
    if (arguments.contains(QStringLiteral("--record-e2e-selftest")))
    {
        return snapCoveCliRecordE2eSelftest(arguments);
    }
    if (arguments.contains(QStringLiteral("--ocr-selftest")))
    {
        return snapCoveCliOcrSelftest(arguments);
    }
    if (arguments.contains(QStringLiteral("--selftest-hotkey")))
    {
        return snapCoveCliHotkeySelftest();
    }
    if (arguments.contains(QStringLiteral("--edit-image")))
    {
        return snapCoveCliEditImage(arguments);
    }
    if (arguments.contains(QStringLiteral("--pin-clipboard")))
    {
        if (!snapCoveActions_ ||
            !snapCoveActions_->trigger(QStringLiteral("snapcove.pin.clipboard")))
        {
            SnapCoveConsole::writeStderr(
                QStringLiteral("无法触发剪贴板贴图（贴图插件未加载或剪贴板为空）\n"));
            return 1;
        }
        return 0;
    }

    SnapCoveConsole::writeStdout(
        QStringLiteral("SnapCove CLI\n"
                       "  --version\n"
                       "  --screens\n"
                       "  --plugins\n"
                       "  --capture-all [--out DIR]\n"
                       "  --selftest-capture [--out DIR]\n"
                       "  --selftest-window-capture [--out DIR]\n"
                       "  --element-probe-selftest\n"
                       "  --soak-element-probe [--count N] [--interval MS] [--negative]\n"
                       "  --soak-capture [--count N] [--out DIR]\n"
                       "  --soak-history [--count N] [--duration SECONDS]\n"
                       "  --diagnostics\n"
                       "  --overlay-selftest [--out DIR]\n"
                       "  --inline-edit-selftest\n"
                       "  --longshot-selftest [--out DIR]\n"
                       "  --longshot-e2e-selftest [--out DIR]\n"
                       "  --ocr-selftest [图片路径]\n"
                       "  --selftest-hotkey\n"
                       "  --edit-image <图片路径>\n"
                       "  --pin-clipboard\n"
                       "  --open-history\n"
                       "  --ping | --quit | --capture-region | --capture-translate"
                       " | --capture-fullscreen | --capture-current-screen | --settings"
                       " | --translate-text\n"));
    return 2;
}

void SnapCoveApplication::shutdown()
{
    if (snapCoveShuttingDown_)
    {
        return;
    }
    snapCoveShuttingDown_ = true;

    snapCoveCloseDialogs();
    qDeleteAll(snapCoveSettingsHosts_);
    snapCoveSettingsHosts_.clear();
    snapCoveWaitForAsyncCopies();
    if (snapCovePrewarmFuture_.isRunning())
    {
        snapCovePrewarmFuture_.waitForFinished();
    }

    if (snapCoveQuickPasteWindow_)
    {
        snapCoveQuickPasteWindow_->setAttribute(Qt::WA_DeleteOnClose, false);
        snapCoveQuickPasteWindow_->hide();
        delete snapCoveQuickPasteWindow_.data();
        snapCoveQuickPasteWindow_.clear();
    }
    if (snapCoveClipboard_)
    {
        snapCoveClipboard_->shutdown();
        snapCoveClipboard_.reset();
    }

    if (snapCoveOverlay_ && snapCoveOverlay_->isActive())
    {
        snapCoveOverlay_->cancelActive();
    }
    if (snapCoveLongShot_ && snapCoveLongShot_->isActive())
    {
        snapCoveLongShot_->cancelActive();
    }
    if (snapCoveRecord_)
    {
        snapCoveRecord_->cancelActive();
    }
    if (snapCoveEditor_)
    {
        snapCoveEditor_->closeAll();
    }
    if (snapCovePlatform_)
    {
        snapCovePlatform_->unregisterAllGlobalShortcuts();
    }
    if (snapCovePluginHost_)
    {
        snapCovePluginHost_->stopAll();
        snapCovePluginHost_->shutdownAll();
        snapCovePluginHost_.reset();
    }
    if (snapCoveCapture_)
    {
        snapCoveCapture_->release();
    }
    if (snapCoveConfig_)
    {
        QString flushError;
        if (!snapCoveConfig_->flush(&flushError))
        {
            SNAPCOVE_LOG_WARN(logcategory::Config,
                              QStringLiteral("退出时保存配置失败: %1").arg(flushError));
        }
    }
    delete snapCoveTrayMenu_;
    snapCoveTrayMenu_ = nullptr;
    if (snapCoveTray_)
    {
        snapCoveTray_->hide();
        QCoreApplication::processEvents(QEventLoop::ExcludeUserInputEvents);
        delete snapCoveTray_;
        snapCoveTray_ = nullptr;
    }
    if (snapCovePlatform_)
    {
        snapCovePlatform_->shutdown();
    }

    SNAPCOVE_LOG_INFO(logcategory::App, QStringLiteral("SnapCove 已退出"));
    SnapCoveCrashHandler::uninstall();
    SnapCoveLog::shutdown();
}

QVector<SnapCovePluginInfo> SnapCoveApplication::pluginInfo() const
{
    return snapCovePluginHost_ ? snapCovePluginHost_->plugins() : QVector<SnapCovePluginInfo>();
}

QVector<SnapCoveScreenInfo> SnapCoveApplication::screenInfo() const
{
    return snapCovePlatform_ ? snapCovePlatform_->screens() : QVector<SnapCoveScreenInfo>();
}

QString SnapCoveApplication::configFilePath() const
{
    return SnapCoveAppPaths::configFilePath();
}

bool SnapCoveApplication::snapCoveCreateServices(QString* error)
{
    snapCoveEvents_ = std::make_unique<SnapCoveEventBus>();
    snapCoveConfig_ = std::make_unique<SnapCoveConfigService>();
    if (!snapCoveConfig_->initialize(SnapCoveAppPaths::configFilePath(),
                                     SnapCoveAppPaths::configBackupFilePath(), error))
    {
        return false;
    }
    snapCoveConfig_->setEventBus(snapCoveEvents_.get());

    snapCoveActions_ = std::make_unique<SnapCoveActionRegistry>();
    snapCoveLogger_ =
        std::make_unique<SnapCoveLoggerService>(QString::fromLatin1(logcategory::App));
    snapCoveStorage_ = std::make_unique<SnapCoveStorageService>(SnapCoveAppPaths::dataDir(),
                                                                SnapCoveAppPaths::cacheDir());
    snapCoveTranslation_ = std::make_unique<SnapCoveTranslationService>();
    snapCoveUiRegistry_ = std::make_unique<SnapCoveUiRegistry>();
    snapCoveAnnotationRegistry_ = std::make_unique<SnapCoveAnnotationRegistry>();
    snapCoveExporterRegistry_ = std::make_unique<SnapCoveExporterRegistry>();

    QString exporterError;
    if (!snapCoveRegisterBuiltinImageExporters(snapCoveExporterRegistry_.get(), &exporterError))
    {
        SNAPCOVE_LOG_WARN(logcategory::Output,
                          QStringLiteral("内置导出器注册失败: %1").arg(exporterError));
    }

    if (!snapCoveRegisterAppConfig(error))
    {
        return false;
    }

    snapCoveHistory_ = std::make_unique<SnapCoveHistoryService>();
    QString historyError;
    if (!snapCoveHistory_->initialize(SnapCoveAppPaths::historyDir(), &historyError))
    {
        if (error)
        {
            *error = QStringLiteral("历史服务初始化失败: %1").arg(historyError);
        }
        return false;
    }
    snapCoveHistory_->setEnabled(
        snapCoveConfig_->value(QStringLiteral("snapcove.history.enabled")).toBool());
    snapCoveHistory_->setMaxEntries(
        snapCoveConfig_->value(QStringLiteral("snapcove.history.maxEntries")).toInt());
    snapCoveHistory_->setThumbnailSize(
        snapCoveConfig_->value(QStringLiteral("snapcove.history.thumbnailSize")).toInt());
    snapCoveHistory_->setAnnotationEnabled(
        snapCoveConfig_->value(QStringLiteral("snapcove.history.recordAnnotation")).toBool());

    snapCoveClipboard_ = std::make_unique<SnapCoveClipboardService>(
        snapCoveConfig_.get(), snapCoveTranslation_.get(), nullptr);
    QString clipboardError;
    if (!snapCoveClipboard_->initialize(SnapCoveAppPaths::dataDir(), &clipboardError))
    {
        snapCoveStartupWarnings_.append(clipboardError);
        SNAPCOVE_LOG_WARN(logcategory::Storage,
                          QStringLiteral("剪切板服务初始化失败: %1").arg(clipboardError));
        snapCoveClipboard_.reset();
    }
    else
    {
        connect(snapCoveClipboard_.get(), &SnapCoveClipboardService::snapCoveToast, this,
                [this](const QString& message, bool error)
                {
                    snapCoveShowTrayMessage(
                        snapCoveText(QStringLiteral("clipboard.title"), QStringLiteral("剪切板")),
                        message, error);
                });
        connect(snapCoveClipboard_.get(), &SnapCoveClipboardService::snapCoveQuickPasteRequested,
                this, &SnapCoveApplication::snapCoveOpenClipboardQuickPaste);
        connect(snapCoveClipboard_.get(),
                &SnapCoveClipboardService::snapCoveQuickPasteHideRequested, this,
                [this]
                {
                    if (snapCoveQuickPasteWindow_)
                    {
                        snapCoveQuickPasteWindow_->snapCoveHideQuickPaste();
                    }
                });
        connect(snapCoveClipboard_.get(), &SnapCoveClipboardService::snapCoveClipChanged, this,
                [this]
                {
                    if (snapCoveQuickPasteWindow_ && snapCoveQuickPasteWindow_->isVisible())
                    {
                        snapCoveQuickPasteWindow_->snapCoveRefresh();
                    }
                });
        connect(snapCoveClipboard_.get(), &SnapCoveClipboardService::snapCoveMonitoringChanged,
                this, [this](bool) { snapCoveBuildTrayMenu(); });
    }

    const QString language =
        snapCoveConfig_->value(QStringLiteral("snapcove.app.language")).toString();
    QString translationError;
    if (!snapCoveTranslation_->initialize(language, &translationError))
    {
        SNAPCOVE_LOG_WARN(logcategory::Translation,
                          QStringLiteral("翻译初始化失败，使用内置中文: %1").arg(translationError));
    }

    snapCoveInstallUiEventTrace();
    SnapCoveToolTip::install();
    SnapCovePopupLayer::install();
    snapCoveTheme_ = std::make_unique<SnapCoveThemeService>(snapCoveApplication_);
    snapCoveTheme_->applyMode(
        snapCoveConfig_->value(QStringLiteral("snapcove.ui.theme")).toString());
    connect(snapCoveTheme_.get(), &SnapCoveThemeService::snapCoveDarkChanged, this,
            [this] { snapCoveBuildTrayMenu(); });
    SnapCoveToolTip::applyTheme(snapCoveTheme_->isDark());
    snapCoveApplyLogLevel(
        snapCoveConfig_->value(QStringLiteral("snapcove.app.logLevel")).toString());

    snapCovePlatform_ = std::make_unique<SnapCovePlatformService>();
    QString platformError;
    if (!snapCovePlatform_->initialize(&platformError))
    {
        if (error)
        {
            *error = QStringLiteral("平台服务初始化失败: %1").arg(platformError);
        }
        return false;
    }
    snapCovePlatform_->requestFocusedTextInputProbe();

    snapCoveAutostart_ = std::make_unique<SnapCoveAutostartService>();

#if defined(Q_OS_MACOS)
    if (!snapCoveEnsureScreenCaptureAccess(snapCoveInteractive_, error))
    {
        return false;
    }
#endif

    snapCoveCapture_ = std::make_shared<SnapCovePlatformCaptureService>();
    QString captureError;
    if (!snapCoveCapture_->initialize(&captureError))
    {
        if (error)
        {
            *error = QStringLiteral("采集服务初始化失败: %1").arg(captureError);
        }
        return false;
    }

    snapCoveOverlay_ = std::make_unique<SnapCoveOverlayService>(
        snapCovePlatform_.get(), snapCoveCapture_.get(), snapCoveTranslation_.get());
    snapCoveOutput_ =
        std::make_unique<SnapCoveOutputService>(snapCoveExporterRegistry_.get(), nullptr,
                                                snapCoveTranslation_.get(), snapCoveConfig_.get());
    snapCoveEditor_ = std::make_unique<SnapCoveEditorService>(
        snapCoveAnnotationRegistry_.get(), snapCoveOutput_.get(), snapCoveConfig_.get(),
        snapCoveTranslation_.get(), snapCoveHistory_.get(), snapCoveEvents_.get());
    snapCoveLongShot_ = std::make_unique<SnapCoveLongShotService>(
        snapCovePlatform_.get(), snapCoveCapture_, snapCoveTranslation_.get());
    snapCoveRecord_ =
        std::make_unique<SnapCoveRecordService>(snapCovePlatform_.get(), snapCoveCapture_.get(),
                                                snapCoveTranslation_.get(), snapCoveConfig_.get());

    SnapCoveActionDescriptor settingsAction;
    settingsAction.id = QStringLiteral("snapcove.app.settings");
    settingsAction.titleKey = QStringLiteral("app.action.settings");
    settingsAction.categoryKey = QStringLiteral("app.category");
    settingsAction.scope = SnapCoveActionScope::Global;
    settingsAction.order = 1000;
    settingsAction.handler = [this](const SnapCoveActionContext&) { snapCoveOpenSettings(); };
    QString actionError;
    if (!snapCoveActions_->registerAction(settingsAction, &actionError))
    {
        if (error)
        {
            *error = QStringLiteral("注册设置动作失败: %1").arg(actionError);
        }
        return false;
    }

    SnapCoveActionDescriptor historyAction;
    historyAction.id = QStringLiteral("snapcove.app.history");
    historyAction.titleKey = QStringLiteral("app.action.history");
    historyAction.categoryKey = QStringLiteral("app.category");
    historyAction.scope = SnapCoveActionScope::Global;
    historyAction.order = 900;
    historyAction.handler = [this](const SnapCoveActionContext&) { snapCoveOpenHistory(); };
    if (!snapCoveActions_->registerAction(historyAction, &actionError))
    {
        if (error)
        {
            *error = QStringLiteral("注册历史动作失败: %1").arg(actionError);
        }
        return false;
    }

    SnapCoveActionDescriptor tourAction;
    tourAction.id = QStringLiteral("snapcove.app.tour");
    tourAction.titleKey = QStringLiteral("app.action.tour");
    tourAction.categoryKey = QStringLiteral("app.category");
    tourAction.scope = SnapCoveActionScope::Global;
    tourAction.order = 901;
    tourAction.handler = [this](const SnapCoveActionContext&) { snapCoveShowFirstRun(); };
    if (!snapCoveActions_->registerAction(tourAction, &actionError))
    {
        if (error)
        {
            *error = QStringLiteral("注册引导动作失败: %1").arg(actionError);
        }
        return false;
    }

    if (snapCoveClipboard_)
    {
        SnapCoveActionDescriptor clipboardAction;
        clipboardAction.id = QStringLiteral("snapcove.clipboard.quickPaste");
        clipboardAction.titleKey = QStringLiteral("clipboard.action.quickPaste");
        clipboardAction.categoryKey = QStringLiteral("clipboard.category");
        clipboardAction.scope = SnapCoveActionScope::Global;
        clipboardAction.order = 800;
        clipboardAction.handler = [this](const SnapCoveActionContext&)
        { snapCoveToggleClipboardQuickPaste(); };
        if (!snapCoveActions_->registerAction(clipboardAction, &actionError))
        {
            SNAPCOVE_LOG_WARN(logcategory::Action,
                              QStringLiteral("注册剪切板动作失败: %1").arg(actionError));
        }
    }

    return true;
}

bool SnapCoveApplication::snapCoveRegisterAppConfig(QString* error)
{
    QVector<SnapCoveConfigItemSchema> items;
    items.append(snapCoveEnumSchema(
        QStringLiteral("snapcove.app.language"), QStringLiteral("general"),
        QStringLiteral("appearance"), QStringLiteral("app.config.language"),
        {QStringLiteral("system"), QStringLiteral("zh_CN"), QStringLiteral("zh_TW"),
         QStringLiteral("en_US"), QStringLiteral("ja_JP"), QStringLiteral("ko_KR"),
         QStringLiteral("ru_RU"), QStringLiteral("de_DE")},
        QStringLiteral("system")));
    items.append(snapCoveEnumSchema(
        QStringLiteral("snapcove.ui.theme"), QStringLiteral("general"),
        QStringLiteral("appearance"), QStringLiteral("app.config.theme"),
        {QStringLiteral("system"), QStringLiteral("light"), QStringLiteral("dark")},
        QStringLiteral("system")));
    items.append(snapCoveEnumSchema(
        QStringLiteral("snapcove.app.logLevel"), QStringLiteral("general"),
        QStringLiteral("advanced"), QStringLiteral("app.config.logLevel"),
        {QStringLiteral("trace"), QStringLiteral("debug"), QStringLiteral("info"),
         QStringLiteral("warning"), QStringLiteral("error")},
        QStringLiteral("info")));

    items.append(snapCoveBoolSchema(QStringLiteral("snapcove.app.trayNotifications"),
                                    QStringLiteral("general"), QStringLiteral("behavior"),
                                    QStringLiteral("app.config.trayNotifications"), true));
    items.append(snapCoveEnumSchema(
        QStringLiteral("snapcove.app.traySingleClick"), QStringLiteral("general"),
        QStringLiteral("behavior"), QStringLiteral("app.config.traySingleClick"),
        {QStringLiteral("noAction"), QStringLiteral("capture"), QStringLiteral("pin"),
         QStringLiteral("settings"), QStringLiteral("disableShortcuts"),
         QStringLiteral("togglePins")},
        QStringLiteral("noAction")));
    items.append(snapCoveEnumSchema(
        QStringLiteral("snapcove.app.trayDoubleClick"), QStringLiteral("general"),
        QStringLiteral("behavior"), QStringLiteral("app.config.trayDoubleClick"),
        {QStringLiteral("noAction"), QStringLiteral("capture"), QStringLiteral("pin"),
         QStringLiteral("settings"), QStringLiteral("disableShortcuts"),
         QStringLiteral("togglePins")},
        QStringLiteral("noAction")));
    items.append(snapCoveEnumSchema(
        QStringLiteral("snapcove.app.trayMiddleClick"), QStringLiteral("general"),
        QStringLiteral("behavior"), QStringLiteral("app.config.trayMiddleClick"),
        {QStringLiteral("noAction"), QStringLiteral("capture"), QStringLiteral("pin"),
         QStringLiteral("settings"), QStringLiteral("disableShortcuts"),
         QStringLiteral("togglePins")},
        QStringLiteral("noAction")));
    SnapCoveConfigItemSchema shortcutsEnabled = snapCoveBoolSchema(
        QStringLiteral("snapcove.app.shortcutsEnabled"), QStringLiteral("general"),
        QStringLiteral("behavior"), QStringLiteral("app.config.shortcutsEnabled"), true);
    shortcutsEnabled.widget = QStringLiteral("hidden");
    items.append(shortcutsEnabled);
    items.append(snapCoveBoolSchema(QStringLiteral("snapcove.app.autoStart"),
                                    QStringLiteral("general"), QStringLiteral("behavior"),
                                    QStringLiteral("app.config.autoStart"), false,
                                    QStringLiteral("app.config.autoStart.description")));
    items.append(snapCoveBoolSchema(QStringLiteral("snapcove.app.confirmClearHistory"),
                                    QStringLiteral("history"), QStringLiteral("behavior"),
                                    QStringLiteral("history.config.confirmClear"), true));
    items.append(snapCoveBoolSchema(QStringLiteral("snapcove.app.confirmDeleteHistory"),
                                    QStringLiteral("history"), QStringLiteral("behavior"),
                                    QStringLiteral("history.config.confirmDelete"), true));

    SnapCoveConfigItemSchema onboarding = snapCoveBoolSchema(
        QStringLiteral("snapcove.app.onboardingShown"), QStringLiteral("general"),
        QStringLiteral("advanced"), QStringLiteral("app.config.onboardingShown"), false);
    onboarding.widget = QStringLiteral("hidden");
    items.append(onboarding);

    items.append(snapCovePathSchema(QString::fromLatin1(outputconfig::Directory),
                                    QStringLiteral("output"), QStringLiteral("save"),
                                    QStringLiteral("output.config.directory"),
                                    snapCoveDefaultOutputDirectory()));
    items.append(
        snapCoveEnumSchema(QString::fromLatin1(outputconfig::Format), QStringLiteral("output"),
                           QStringLiteral("save"), QStringLiteral("output.config.format"),
                           {QStringLiteral("png"), QStringLiteral("jpeg"), QStringLiteral("webp")},
                           QStringLiteral("png")));
    items.append(snapCoveIntSchema(QString::fromLatin1(outputconfig::Quality),
                                   QStringLiteral("output"), QStringLiteral("save"),
                                   QStringLiteral("output.config.quality"), 90, 10, 100));
    items.append(snapCoveStringSchema(
        QString::fromLatin1(outputconfig::FilenameTemplate), QStringLiteral("output"),
        QStringLiteral("naming"), QStringLiteral("output.config.filenameTemplate"),
        QStringLiteral("SnapCove_{yyyy}{MM}{dd}_{HH}{mm}{ss}"),
        QStringLiteral("output.config.filenameTemplate.description")));
    items.append(snapCoveEnumSchema(
        QString::fromLatin1(outputconfig::ConflictPolicy), QStringLiteral("output"),
        QStringLiteral("naming"), QStringLiteral("output.config.conflictPolicy"),
        {QStringLiteral("unique"), QStringLiteral("overwrite"), QStringLiteral("ask")},
        QStringLiteral("unique")));
    items.append(snapCoveBoolSchema(QString::fromLatin1(outputconfig::QuickSave),
                                    QStringLiteral("output"), QStringLiteral("behavior"),
                                    QStringLiteral("output.config.quickSave"), false,
                                    QStringLiteral("output.config.quickSave.description")));
    items.append(snapCoveBoolSchema(QString::fromLatin1(outputconfig::AutoSave),
                                    QStringLiteral("output"), QStringLiteral("behavior"),
                                    QStringLiteral("output.config.autoSave"), false,
                                    QStringLiteral("output.config.autoSave.description")));
    items.append(snapCoveBoolSchema(QString::fromLatin1(outputconfig::CopyAfterSave),
                                    QStringLiteral("output"), QStringLiteral("behavior"),
                                    QStringLiteral("output.config.copyAfterSave"), false));
    items.append(snapCoveBoolSchema(QString::fromLatin1(outputconfig::OpenFolderAfterSave),
                                    QStringLiteral("output"), QStringLiteral("behavior"),
                                    QStringLiteral("output.config.openFolderAfterSave"), false));
    items.append(snapCoveBoolSchema(QString::fromLatin1(outputconfig::AddToHistory),
                                    QStringLiteral("output"), QStringLiteral("behavior"),
                                    QStringLiteral("output.config.addToHistory"), true));

    items.append(snapCoveBoolSchema(QStringLiteral("snapcove.history.enabled"),
                                    QStringLiteral("history"), QStringLiteral("storage"),
                                    QStringLiteral("history.config.enabled"), true));
    items.append(snapCoveIntSchema(QStringLiteral("snapcove.history.maxEntries"),
                                   QStringLiteral("history"), QStringLiteral("storage"),
                                   QStringLiteral("history.config.maxEntries"), 100, 20, 5000));
    items.append(snapCoveIntSchema(QStringLiteral("snapcove.history.thumbnailSize"),
                                   QStringLiteral("history"), QStringLiteral("storage"),
                                   QStringLiteral("history.config.thumbnailSize"), 240, 64, 1024));
    items.append(snapCoveBoolSchema(QStringLiteral("snapcove.history.recordAnnotation"),
                                    QStringLiteral("history"), QStringLiteral("storage"),
                                    QStringLiteral("history.config.recordAnnotation"), true));
    items.append(snapCoveBoolSchema(QStringLiteral("snapcove.history.showThumbnails"),
                                    QStringLiteral("history"), QStringLiteral("display"),
                                    QStringLiteral("history.config.showThumbnails"), true));

    items.append(snapCoveBoolSchema(QStringLiteral("snapcove.clipboard.enabled"),
                                    QStringLiteral("clipboard"), QStringLiteral("clipboard"),
                                    QStringLiteral("clipboard.config.enabled"), true));
    items.append(snapCoveIntSchema(QStringLiteral("snapcove.clipboard.maxEntries"),
                                   QStringLiteral("clipboard"), QStringLiteral("clipboard"),
                                   QStringLiteral("clipboard.config.maxEntries"), 2000, 10,
                                   100000));
    items.append(snapCoveIntSchema(QStringLiteral("snapcove.clipboard.maxClipBytes"),
                                   QStringLiteral("clipboard"), QStringLiteral("clipboard"),
                                   QStringLiteral("clipboard.config.maxClipBytes"), 10485760, 0,
                                   1073741824));
    items.append(snapCoveIntSchema(QStringLiteral("snapcove.clipboard.saveDelayMs"),
                                   QStringLiteral("clipboard"), QStringLiteral("clipboard"),
                                   QStringLiteral("clipboard.config.saveDelayMs"), 150, 0, 5000));
    items.append(snapCoveIntSchema(QStringLiteral("snapcove.clipboard.maxAgeDays"),
                                   QStringLiteral("clipboard"), QStringLiteral("clipboard"),
                                   QStringLiteral("clipboard.config.maxAgeDays"), 0, 0, 3650));
    items.append(snapCoveBoolSchema(QStringLiteral("snapcove.clipboard.dedupe"),
                                    QStringLiteral("clipboard"), QStringLiteral("clipboard"),
                                    QStringLiteral("clipboard.config.dedupe"), true));
    items.append(snapCoveBoolSchema(QStringLiteral("snapcove.clipboard.adjustRtfCrc"),
                                    QStringLiteral("clipboard"), QStringLiteral("clipboard"),
                                    QStringLiteral("clipboard.config.adjustRtfCrc"), true));
    items.append(snapCoveBoolSchema(QStringLiteral("snapcove.clipboard.copySound"),
                                    QStringLiteral("clipboard"), QStringLiteral("clipboard"),
                                    QStringLiteral("clipboard.config.copySound"), false));
    items.append(snapCoveBoolSchema(QStringLiteral("snapcove.clipboard.confirmDelete"),
                                    QStringLiteral("clipboard"), QStringLiteral("clipboard"),
                                    QStringLiteral("clipboard.config.confirmDelete"), false));
    items.append(snapCoveEnumSchema(
        QStringLiteral("snapcove.output.copyAsFile"), QStringLiteral("clipboard"),
        QStringLiteral("clipboard"), QStringLiteral("output.config.copyAsFile"),
        {QStringLiteral("auto"), QStringLiteral("png"), QStringLiteral("jpg"),
         QStringLiteral("webp"), QStringLiteral("bmp"), QStringLiteral("avif")},
        QStringLiteral("auto")));
    items.append(snapCoveBoolSchema(QStringLiteral("snapcove.clipboard.multiPaste.enabled"),
                                    QStringLiteral("clipboard"), QStringLiteral("clipboard"),
                                    QStringLiteral("clipboard.config.multiPaste.enabled"), true));
    items.append(snapCoveStringSchema(QStringLiteral("snapcove.clipboard.multiPaste.separator"),
                                      QStringLiteral("clipboard"), QStringLiteral("clipboard"),
                                      QStringLiteral("clipboard.config.multiPaste.separator"),
                                      QStringLiteral("\n")));
    SnapCoveConfigItemSchema clipboardInclude = snapCoveSchema(
        QStringLiteral("snapcove.clipboard.includeApps"), SnapCoveConfigType::StringList,
        QStringLiteral("clipboard"), QStringLiteral("clipboardApps"),
        QStringLiteral("clipboard.config.includeApps"), QStringList{QStringLiteral("*")},
        QStringLiteral("clipboard.config.includeApps.description"));
    items.append(clipboardInclude);
    SnapCoveConfigItemSchema clipboardExclude = snapCoveSchema(
        QStringLiteral("snapcove.clipboard.excludeApps"), SnapCoveConfigType::StringList,
        QStringLiteral("clipboard"), QStringLiteral("clipboardApps"),
        QStringLiteral("clipboard.config.excludeApps"), QStringList(),
        QStringLiteral("clipboard.config.excludeApps.description"));
    items.append(clipboardExclude);
    SnapCoveConfigItemSchema clipboardIgnore = snapCoveSchema(
        QStringLiteral("snapcove.clipboard.ignoreFormats"), SnapCoveConfigType::StringList,
        QStringLiteral("clipboardTypes"), QStringLiteral("clipboardTypes"),
        QStringLiteral("clipboard.config.ignoreFormats"), QStringList(),
        QStringLiteral("clipboard.config.ignoreFormats.description"));
    items.append(clipboardIgnore);
    items.append(
        snapCoveIntSchema(QStringLiteral("snapcove.clipboard.descriptionLength"),
                          QStringLiteral("clipboardTypes"), QStringLiteral("clipboardTypes"),
                          QStringLiteral("clipboard.config.descriptionLength"), 0, 0, 10000));
    SnapCoveConfigItemSchema ignoreDibApps = snapCoveSchema(
        QStringLiteral("snapcove.clipboard.ignoreDibApps"), SnapCoveConfigType::StringList,
        QStringLiteral("clipboardTypes"), QStringLiteral("clipboardTypes"),
        QStringLiteral("clipboard.config.ignoreDibApps"), QStringList(),
        QStringLiteral("clipboard.config.ignoreDibApps.description"));
    items.append(ignoreDibApps);
    items.append(snapCoveBoolSchema(
        QStringLiteral("snapcove.clipboard.captureAllFormats"), QStringLiteral("clipboardTypes"),
        QStringLiteral("clipboardTypes"), QStringLiteral("clipboard.config.captureAllFormats"),
        true, QStringLiteral("clipboard.config.captureAllFormats.description")));

    items.append(snapCoveIntSchema(QStringLiteral("snapcove.clipboard.quickPaste.rows"),
                                   QStringLiteral("clipboardQuickPaste"),
                                   QStringLiteral("clipboardQuickPaste"),
                                   QStringLiteral("clipboard.config.quickPaste.rows"), 2, 1, 4));
    items.append(snapCoveIntSchema(
        QStringLiteral("snapcove.clipboard.quickPaste.opacity"),
        QStringLiteral("clipboardQuickPaste"), QStringLiteral("clipboardQuickPaste"),
        QStringLiteral("clipboard.config.quickPaste.opacity"), 100, 40, 100));
    items.append(snapCoveIntSchema(
        QStringLiteral("snapcove.clipboard.quickPaste.fontSize"),
        QStringLiteral("clipboardQuickPaste"), QStringLiteral("clipboardQuickPaste"),
        QStringLiteral("clipboard.config.quickPaste.fontSize"), 12, 8, 22));
    items.append(snapCoveBoolSchema(
        QStringLiteral("snapcove.clipboard.quickPaste.showThumbnails"),
        QStringLiteral("clipboardQuickPaste"), QStringLiteral("clipboardQuickPaste"),
        QStringLiteral("clipboard.config.quickPaste.showThumbnails"), true));
    items.append(snapCoveBoolSchema(
        QStringLiteral("snapcove.clipboard.quickPaste.hideOnFocusOut"),
        QStringLiteral("clipboardQuickPaste"), QStringLiteral("clipboardQuickPaste"),
        QStringLiteral("clipboard.config.quickPaste.hideOnFocusOut"), true));
    items.append(snapCoveBoolSchema(
        QStringLiteral("snapcove.clipboard.quickPaste.alwaysOnTop"),
        QStringLiteral("clipboardQuickPaste"), QStringLiteral("clipboardQuickPaste"),
        QStringLiteral("clipboard.config.quickPaste.alwaysOnTop"), true));
    items.append(snapCoveBoolSchema(
        QStringLiteral("snapcove.clipboard.quickPaste.previewVisible"),
        QStringLiteral("clipboardQuickPaste"), QStringLiteral("clipboardQuickPaste"),
        QStringLiteral("clipboard.config.quickPaste.previewVisible"), true));
    items.append(snapCoveBoolSchema(
        QStringLiteral("snapcove.clipboard.quickPaste.rememberGeometry"),
        QStringLiteral("clipboardQuickPaste"), QStringLiteral("clipboardQuickPaste"),
        QStringLiteral("clipboard.config.quickPaste.rememberGeometry"), true));
    SnapCoveConfigItemSchema quickPasteGeometry = snapCoveSchema(
        QStringLiteral("snapcove.clipboard.quickPaste.geometry"), SnapCoveConfigType::String,
        QStringLiteral("clipboardQuickPaste"), QStringLiteral("clipboardQuickPaste"),
        QStringLiteral("clipboard.config.quickPaste.geometry"), QString());
    quickPasteGeometry.widget = QStringLiteral("hidden");
    items.append(quickPasteGeometry);
    items.append(snapCoveEnumSchema(QStringLiteral("snapcove.clipboard.quickPaste.searchMode"),
                                    QStringLiteral("clipboardQuickPaste"),
                                    QStringLiteral("clipboardQuickPaste"),
                                    QStringLiteral("clipboard.config.quickPaste.searchMode"),
                                    {QStringLiteral("simple"), QStringLiteral("contains"),
                                     QStringLiteral("wildcard"), QStringLiteral("regex")},
                                    QStringLiteral("simple")));
    items.append(snapCoveEnumSchema(QStringLiteral("snapcove.clipboard.quickPaste.searchScope"),
                                    QStringLiteral("clipboardQuickPaste"),
                                    QStringLiteral("clipboardQuickPaste"),
                                    QStringLiteral("clipboard.config.quickPaste.searchScope"),
                                    {QStringLiteral("all"), QStringLiteral("description"),
                                     QStringLiteral("fulltext"), QStringLiteral("quick")},
                                    QStringLiteral("all")));
    items.append(snapCoveEnumSchema(
        QStringLiteral("snapcove.clipboard.quickPaste.sort"), QStringLiteral("clipboardQuickPaste"),
        QStringLiteral("clipboardQuickPaste"), QStringLiteral("clipboard.config.quickPaste.sort"),
        {QStringLiteral("newest"), QStringLiteral("oldest"), QStringLiteral("alpha"),
         QStringLiteral("pasted")},
        QStringLiteral("newest")));

    items.append(snapCoveBoolSchema(QStringLiteral("snapcove.clipboard.copyBuffers.enabled"),
                                    QStringLiteral("clipboardBuffers"),
                                    QStringLiteral("clipboardBuffers"),
                                    QStringLiteral("clipboard.config.copyBuffers.enabled"), true));
    items.append(snapCoveIntSchema(QStringLiteral("snapcove.clipboard.copyBuffers.count"),
                                   QStringLiteral("clipboardBuffers"),
                                   QStringLiteral("clipboardBuffers"),
                                   QStringLiteral("clipboard.config.copyBuffers.count"), 5, 1, 5));
    items.append(snapCoveIntSchema(QStringLiteral("snapcove.clipboard.paste.delayMs"),
                                   QStringLiteral("clipboardBuffers"),
                                   QStringLiteral("clipboardPaste"),
                                   QStringLiteral("clipboard.config.paste.delayMs"), 80, 0, 1000));
    items.append(snapCoveEnumSchema(
        QStringLiteral("snapcove.clipboard.paste.anchor"), QStringLiteral("clipboardBuffers"),
        QStringLiteral("clipboardPaste"), QStringLiteral("clipboard.config.paste.anchor"),
        {QStringLiteral("target"), QStringLiteral("caret"), QStringLiteral("cursor")},
        QStringLiteral("target")));
    SnapCoveConfigItemSchema copyShortcut = snapCoveSchema(
        QStringLiteral("snapcove.clipboard.paste.copyShortcut"), SnapCoveConfigType::KeySequence,
        QStringLiteral("clipboardBuffers"), QStringLiteral("clipboardPaste"),
        QStringLiteral("clipboard.config.paste.copyShortcut"), QStringLiteral("Ctrl+C"));
    copyShortcut.shortcutScope = QStringLiteral("clipboard");
    items.append(copyShortcut);
    SnapCoveConfigItemSchema cutShortcut = snapCoveSchema(
        QStringLiteral("snapcove.clipboard.paste.cutShortcut"), SnapCoveConfigType::KeySequence,
        QStringLiteral("clipboardBuffers"), QStringLiteral("clipboardPaste"),
        QStringLiteral("clipboard.config.paste.cutShortcut"), QStringLiteral("Ctrl+X"));
    cutShortcut.shortcutScope = QStringLiteral("clipboard");
    items.append(cutShortcut);
    SnapCoveConfigItemSchema applicationShortcuts = snapCoveSchema(
        QStringLiteral("snapcove.clipboard.paste.appShortcuts"), SnapCoveConfigType::StringList,
        QStringLiteral("clipboardBuffers"), QStringLiteral("clipboardPaste"),
        QStringLiteral("clipboard.config.paste.appShortcuts"), QStringList(),
        QStringLiteral("clipboard.config.paste.appShortcuts.description"));
    items.append(applicationShortcuts);

    items.append(snapCoveBoolSchema(QStringLiteral("snapcove.clipboard.scripts.enabled"),
                                    QStringLiteral("clipboardScripts"),
                                    QStringLiteral("clipboardScripts"),
                                    QStringLiteral("clipboard.config.scripts.enabled"), false));
    items.append(snapCoveSchema(QStringLiteral("snapcove.clipboard.scripts.onCopy"),
                                SnapCoveConfigType::StringList, QStringLiteral("clipboardScripts"),
                                QStringLiteral("clipboardScripts"),
                                QStringLiteral("clipboard.config.scripts.onCopy"), QStringList(),
                                QStringLiteral("clipboard.config.scripts.description")));
    items.append(snapCoveSchema(QStringLiteral("snapcove.clipboard.scripts.onPaste"),
                                SnapCoveConfigType::StringList, QStringLiteral("clipboardScripts"),
                                QStringLiteral("clipboardScripts"),
                                QStringLiteral("clipboard.config.scripts.onPaste"), QStringList(),
                                QStringLiteral("clipboard.config.scripts.description")));

    SnapCoveConfigItemSchema pasteShortcut = snapCoveSchema(
        QStringLiteral("snapcove.clipboard.paste.shortcut"), SnapCoveConfigType::KeySequence,
        QStringLiteral("clipboardShortcuts"), QStringLiteral("clipboardShortcuts"),
        QStringLiteral("clipboard.config.paste.shortcut"), QStringLiteral("Ctrl+V"));
    pasteShortcut.shortcutScope = QStringLiteral("clipboard");
    items.append(pasteShortcut);
    SnapCoveConfigItemSchema quickPasteHotkey = snapCoveSchema(
        QStringLiteral("snapcove.clipboard.hotkey.quickPaste"), SnapCoveConfigType::KeySequence,
        QStringLiteral("clipboardShortcuts"), QStringLiteral("clipboardShortcuts"),
        QStringLiteral("clipboard.config.hotkey.quickPaste"), QStringLiteral("Ctrl+`"));
    quickPasteHotkey.shortcutScope = QStringLiteral("global");
    items.append(quickPasteHotkey);
    for (int position = 1; position <= 10; ++position)
    {
        SnapCoveConfigItemSchema item = snapCoveSchema(
            QStringLiteral("snapcove.clipboard.hotkey.position.%1").arg(position),
            SnapCoveConfigType::KeySequence, QStringLiteral("clipboardShortcuts"),
            QStringLiteral("clipboardPositionHotkeys"),
            QStringLiteral("clipboard.config.hotkey.position.%1").arg(position), QString());
        item.shortcutScope = QStringLiteral("global");
        items.append(item);
    }
    for (int slot = 1; slot <= 5; ++slot)
    {
        SnapCoveConfigItemSchema copyItem = snapCoveSchema(
            QStringLiteral("snapcove.clipboard.hotkey.buffer.copy.%1").arg(slot),
            SnapCoveConfigType::KeySequence, QStringLiteral("clipboardShortcuts"),
            QStringLiteral("clipboardBufferHotkeys"),
            QStringLiteral("clipboard.config.hotkey.buffer.copy.%1").arg(slot), QString());
        copyItem.shortcutScope = QStringLiteral("global");
        items.append(copyItem);
        SnapCoveConfigItemSchema pasteItem = snapCoveSchema(
            QStringLiteral("snapcove.clipboard.hotkey.buffer.paste.%1").arg(slot),
            SnapCoveConfigType::KeySequence, QStringLiteral("clipboardShortcuts"),
            QStringLiteral("clipboardBufferHotkeys"),
            QStringLiteral("clipboard.config.hotkey.buffer.paste.%1").arg(slot), QString());
        pasteItem.shortcutScope = QStringLiteral("global");
        items.append(pasteItem);
        SnapCoveConfigItemSchema cutItem = snapCoveSchema(
            QStringLiteral("snapcove.clipboard.hotkey.buffer.cut.%1").arg(slot),
            SnapCoveConfigType::KeySequence, QStringLiteral("clipboardShortcuts"),
            QStringLiteral("clipboardBufferHotkeys"),
            QStringLiteral("clipboard.config.hotkey.buffer.cut.%1").arg(slot), QString());
        cutItem.shortcutScope = QStringLiteral("global");
        items.append(cutItem);
    }

    if (!snapCoveConfig_->registerSchema(items, error))
    {
        return false;
    }

    const QString directoryKey = QString::fromLatin1(outputconfig::Directory);
    if (snapCoveIsLegacyDefaultOutputDirectory(snapCoveConfig_->value(directoryKey).toString()))
    {
        QString migrateError;
        if (!snapCoveConfig_->setValue(directoryKey, snapCoveDefaultOutputDirectory(),
                                       &migrateError))
        {
            SNAPCOVE_LOG_WARN(logcategory::Output,
                              QStringLiteral("迁移默认保存目录失败: %1").arg(migrateError));
        }
    }
    return true;
}

bool SnapCoveApplication::snapCoveLoadPlugins(QString* error)
{
    SnapCovePluginContextServices services;
    services.logger = snapCoveLogger_.get();
    services.config = snapCoveConfig_.get();
    services.actions = snapCoveActions_.get();
    services.events = snapCoveEvents_.get();
    services.storage = snapCoveStorage_.get();
    services.translation = snapCoveTranslation_.get();
    services.platform = snapCovePlatform_.get();
    services.capture = snapCoveCapture_.get();
    services.overlay = snapCoveOverlay_.get();
    services.output = snapCoveOutput_.get();
    services.ui = snapCoveUiRegistry_.get();
    services.annotations = snapCoveAnnotationRegistry_.get();
    services.exporters = snapCoveExporterRegistry_.get();
    services.editor = snapCoveEditor_.get();
    services.history = snapCoveHistory_.get();
    services.longShot = snapCoveLongShot_.get();
    services.record = snapCoveRecord_.get();
    services.dialogParent = nullptr;

    snapCovePluginHost_ = std::make_unique<SnapCovePluginHost>(
        services, QStringLiteral(SNAPCOVE_VERSION_STRING), this);

    QString discoverError;
    const int staticCount = snapCovePluginHost_->discoverStaticPlugins(&discoverError);
    snapCovePluginHost_->discoverDynamic(SnapCoveAppPaths::pluginDir(), nullptr);
    const QDir appDir(QCoreApplication::applicationDirPath());
    const QString appLocalPluginDir = appDir.filePath(QStringLiteral("plugins"));
    if (QDir::cleanPath(appLocalPluginDir) != QDir::cleanPath(SnapCoveAppPaths::pluginDir()))
    {
        snapCovePluginHost_->discoverDynamic(appLocalPluginDir, nullptr);
    }

    QStringList loadErrors;
    snapCovePluginHost_->loadAll(&loadErrors);
    QStringList startErrors;
    snapCovePluginHost_->startAll(&startErrors);

    for (const SnapCovePluginInfo& info : snapCovePluginHost_->plugins())
    {
        if (info.state == SnapCovePluginState::Rejected ||
            info.state == SnapCovePluginState::Failed || info.state == SnapCovePluginState::Skipped)
        {
            snapCoveStartupWarnings_.append(
                QStringLiteral("%1 %2: %3")
                    .arg(info.id, SnapCovePluginHost::stateName(info.state), info.error));
        }
    }

    SNAPCOVE_LOG_INFO(logcategory::Plugin, QStringLiteral("插件加载完成: 静态 %1 个，错误 %2 个")
                                               .arg(staticCount)
                                               .arg(loadErrors.size() + startErrors.size()));
    Q_UNUSED(error)
    return true;
}

bool SnapCoveApplication::snapCoveRegisterShortcutSchemas(QString* error)
{
    if (!snapCoveConfig_ || !snapCoveActions_)
    {
        if (error)
        {
            *error = QStringLiteral("配置或动作服务不可用");
        }
        return false;
    }

    QVector<SnapCoveConfigItemSchema> items;
    for (const SnapCoveActionDescriptor& action :
         snapCoveActions_->actions(SnapCoveActionScope::Global))
    {
        const QString defaultSequence =
            action.defaultShortcuts.isEmpty()
                ? QString()
                : action.defaultShortcuts.first().toString(QKeySequence::PortableText);
        SnapCoveConfigItemSchema item;
        item.key = snapCoveShortcutConfigKey(action.id);
        item.type = SnapCoveConfigType::KeySequence;
        item.defaultValue = defaultSequence;
        item.page = QStringLiteral("shortcuts");
        item.group = QStringLiteral("global");
        item.labelKey = action.titleKey;
        item.descriptionKey = QString();
        item.shortcutScope = QStringLiteral("global");
        items.append(item);
    }

    if (items.isEmpty())
    {
        return true;
    }
    return snapCoveConfig_->registerSchema(items, error);
}

void SnapCoveApplication::snapCoveBindShortcuts()
{
    if (!snapCovePlatform_ || !snapCoveActions_ || !snapCoveConfig_)
    {
        return;
    }

    if (!snapCoveConfigValue(snapCoveConfig_.get(), QStringLiteral("snapcove.app.shortcutsEnabled"),
                             true)
             .toBool())
    {
        snapCovePlatform_->unregisterAllGlobalShortcuts();
        return;
    }
    snapCovePlatform_->unregisterAllGlobalShortcuts();

    snapCovePlatform_->setGlobalShortcutHandler(
        [this](const QString& actionId)
        {
            if (actionId == snapCoveOverlayCancelActionId())
            {
                if (snapCoveOverlay_ && snapCoveOverlay_->isActive())
                {
                    snapCoveOverlay_->cancelActive();
                    return;
                }
                return;
            }
            if (actionId == snapCoveLongShotCancelActionId())
            {
                if (snapCoveLongShot_ && snapCoveLongShot_->isActive())
                {
                    snapCoveLongShot_->cancelActive();
                }
                return;
            }
            if (!snapCoveActions_)
            {
                return;
            }
            const qint64 nowMs = QDateTime::currentMSecsSinceEpoch();
            if (actionId == snapCoveLastTriggeredAction_ && nowMs - snapCoveLastTriggeredMs_ < 800)
            {
                SNAPCOVE_LOG_INFO(
                    logcategory::Action,
                    QStringLiteral("忽略重复全局快捷键 %1（800ms 时间窗内）").arg(actionId));
                return;
            }
            snapCoveLastTriggeredAction_ = actionId;
            snapCoveLastTriggeredMs_ = nowMs;
            QTimer::singleShot(0, this,
                               [this, actionId]
                               {
                                   if (snapCoveShuttingDown_ || !snapCoveActions_)
                                   {
                                       return;
                                   }
                                   snapCoveActions_->trigger(actionId);
                               });
        });

    for (const SnapCoveActionDescriptor& action :
         snapCoveActions_->actions(SnapCoveActionScope::Global))
    {
        const QString sequenceText =
            snapCoveConfig_->value(snapCoveShortcutConfigKey(action.id)).toString();
        if (sequenceText.isEmpty())
        {
            continue;
        }
        const QKeySequence sequence =
            QKeySequence::fromString(sequenceText, QKeySequence::PortableText);
        QString shortcutError;
        if (!snapCovePlatform_->registerGlobalShortcut(action.id, sequence, &shortcutError))
        {
            snapCoveStartupWarnings_.append(shortcutError);
            SNAPCOVE_LOG_WARN(logcategory::Platform, shortcutError);
        }
    }
}

void SnapCoveApplication::snapCoveInstallObservers()
{
    snapCoveConfig_->addObserver(
        [this](const QString& key, const QVariant& value)
        {
            if (key.startsWith(QStringLiteral("snapcove.clipboard.")))
            {
                if (key == QStringLiteral("snapcove.clipboard.quickPaste.geometry") ||
                    key == QStringLiteral("snapcove.clipboard.quickPaste.rememberGeometry"))
                {
                    return;
                }
                if (snapCoveClipboard_)
                {
                    snapCoveClipboard_->applySettings();
                    if (key.contains(QStringLiteral(".hotkey.")) ||
                        key.endsWith(QStringLiteral(".shortcut")) ||
                        key.contains(QStringLiteral("copyBuffers")))
                    {
                        snapCoveClipboard_->refreshHotkeys();
                    }
                    if (key == QStringLiteral("snapcove.clipboard.maxEntries") &&
                        snapCoveClipboard_->storage())
                    {
                        QString pruneError;
                        snapCoveClipboard_->storage()->prune(std::max(10, value.toInt()), 0,
                                                             &pruneError);
                    }
                }
                if (snapCoveQuickPasteWindow_ && snapCoveQuickPasteWindow_->isVisible())
                {
                    snapCoveQuickPasteWindow_->snapCoveRefresh();
                }
                return;
            }
            if (key == QStringLiteral("snapcove.ui.theme"))
            {
                if (snapCoveTheme_)
                {
                    snapCoveTheme_->applyMode(value.toString());
                    snapCoveBuildTrayMenu();
                }
                return;
            }
            if (key == QStringLiteral("snapcove.app.shortcutsEnabled"))
            {
                snapCoveApplyShortcutState();
                return;
            }
            if (key == QStringLiteral("snapcove.app.language"))
            {
                if (snapCoveTranslation_)
                {
                    snapCoveTranslation_->setLanguage(value.toString());
                }
                snapCoveBuildTrayMenu();
                return;
            }
            if (key == QStringLiteral("snapcove.app.logLevel"))
            {
                snapCoveApplyLogLevel(value.toString());
                return;
            }
            if (key == QStringLiteral("snapcove.app.autoStart"))
            {
                snapCoveApplyAutostart();
                return;
            }
            if (key == QStringLiteral("snapcove.history.enabled"))
            {
                if (snapCoveHistory_)
                {
                    snapCoveHistory_->setEnabled(value.toBool());
                }
                return;
            }
            if (key == QStringLiteral("snapcove.history.maxEntries"))
            {
                if (snapCoveHistory_)
                {
                    snapCoveHistory_->setMaxEntries(value.toInt());
                    QString pruneError;
                    snapCoveHistory_->prune(value.toInt(), &pruneError);
                    if (!pruneError.isEmpty())
                    {
                        SNAPCOVE_LOG_WARN(logcategory::Storage, pruneError);
                    }
                }
                return;
            }
            if (key == QStringLiteral("snapcove.history.thumbnailSize"))
            {
                if (snapCoveHistory_)
                {
                    snapCoveHistory_->setThumbnailSize(value.toInt());
                }
                return;
            }
            if (key == QStringLiteral("snapcove.history.recordAnnotation"))
            {
                if (snapCoveHistory_)
                {
                    snapCoveHistory_->setAnnotationEnabled(value.toBool());
                }
                return;
            }
            if (key.startsWith(QStringLiteral("snapcove.shortcuts.")))
            {
                if (!snapCoveInteractive_ || !snapCovePlatform_)
                {
                    return;
                }
                if (!snapCoveConfigValue(snapCoveConfig_.get(),
                                         QStringLiteral("snapcove.app.shortcutsEnabled"), true)
                         .toBool())
                {
                    return;
                }
                const QString actionId = key.mid(QStringLiteral("snapcove.shortcuts.").size());
                snapCovePlatform_->unregisterGlobalShortcut(actionId);
                const QString sequenceText = value.toString();
                if (sequenceText.isEmpty())
                {
                    return;
                }
                QString shortcutError;
                if (!snapCovePlatform_->registerGlobalShortcut(
                        actionId,
                        QKeySequence::fromString(sequenceText, QKeySequence::PortableText),
                        &shortcutError))
                {
                    snapCoveShowTrayMessage(snapCoveText(QStringLiteral("app.hotkey.title"),
                                                         QStringLiteral("快捷键不可用")),
                                            shortcutError, true);
                }
                return;
            }
        });

    connect(snapCoveTranslation_.get(), &SnapCoveTranslationService::snapCoveLanguageChanged, this,
            [this](const QString&) { snapCoveBuildTrayMenu(); });
}

void SnapCoveApplication::snapCoveInstallScreenWatchers()
{
    if (!snapCoveApplication_ || !snapCovePlatform_ || !snapCoveCapture_)
    {
        return;
    }

    connect(snapCoveApplication_, &QGuiApplication::screenAdded, this,
            [this](QScreen* screen)
            {
                snapCoveWatchScreen(screen);
                QTimer::singleShot(0, this, [this] { snapCoveRefreshScreenTopology(); });
            });
    connect(snapCoveApplication_, &QGuiApplication::screenRemoved, this, [this](QScreen*)
            { QTimer::singleShot(0, this, [this] { snapCoveRefreshScreenTopology(); }); });
    connect(snapCoveApplication_, &QGuiApplication::primaryScreenChanged, this, [this](QScreen*)
            { QTimer::singleShot(0, this, [this] { snapCoveRefreshScreenTopology(); }); });

    for (QScreen* screen : QGuiApplication::screens())
    {
        snapCoveWatchScreen(screen);
    }
}

void SnapCoveApplication::snapCoveWatchScreen(QScreen* screen)
{
    if (!screen)
    {
        return;
    }
    connect(screen, &QScreen::geometryChanged, this,
            &SnapCoveApplication::snapCoveRefreshScreenTopology, Qt::UniqueConnection);
    connect(screen, &QScreen::availableGeometryChanged, this,
            &SnapCoveApplication::snapCoveRefreshScreenTopology, Qt::UniqueConnection);
    connect(screen, &QScreen::logicalDotsPerInchChanged, this,
            &SnapCoveApplication::snapCoveRefreshScreenTopology, Qt::UniqueConnection);
    connect(screen, &QScreen::physicalDotsPerInchChanged, this,
            &SnapCoveApplication::snapCoveRefreshScreenTopology, Qt::UniqueConnection);
    connect(screen, &QScreen::orientationChanged, this,
            &SnapCoveApplication::snapCoveRefreshScreenTopology, Qt::UniqueConnection);
}

void SnapCoveApplication::snapCoveRefreshScreenTopology()
{
    if (snapCoveShuttingDown_)
    {
        return;
    }
    QString refreshError;
    if (snapCovePlatform_ && !snapCovePlatform_->refreshScreens(&refreshError))
    {
        SNAPCOVE_LOG_WARN(logcategory::Platform,
                          QStringLiteral("屏幕拓扑刷新失败: %1").arg(refreshError));
    }
    if (snapCoveCapture_)
    {
        QString captureRefreshError;
        if (!snapCoveCapture_->refreshScreens(&captureRefreshError))
        {
            SNAPCOVE_LOG_WARN(logcategory::Capture,
                              QStringLiteral("采集屏幕拓扑刷新失败: %1").arg(captureRefreshError));
        }
    }
}

void SnapCoveApplication::snapCoveBuildTrayMenu()
{
    if (snapCoveShuttingDown_ || !snapCoveInteractive_ || !QSystemTrayIcon::isSystemTrayAvailable())
    {
        return;
    }

    if (!snapCoveTray_)
    {
        snapCoveTray_ = new QSystemTrayIcon(snapCoveMakeTrayIcon(), this);
        snapCoveTrayMenu_ = new QMenu(nullptr);
        snapcove::snapCoveApplyRoundedMenu(snapCoveTrayMenu_);
#if !defined(Q_OS_MACOS)
        snapCoveTray_->setContextMenu(snapCoveTrayMenu_);
#endif
        snapCoveTraySingleClickTimer_.setSingleShot(true);
        snapCoveTraySingleClickTimer_.setInterval(QApplication::doubleClickInterval() + 80);
        connect(&snapCoveTraySingleClickTimer_, &QTimer::timeout, this,
                [this]
                {
                    const QString singleAction =
                        snapCoveConfig_
                            ? snapCoveConfig_->value(QStringLiteral("snapcove.app.traySingleClick"))
                                  .toString()
                            : QStringLiteral("noAction");
                    snapCoveExecuteTrayAction(singleAction);
                });
        connect(snapCoveTray_, &QSystemTrayIcon::activated, this,
                [this](QSystemTrayIcon::ActivationReason reason)
                { snapCoveHandleTrayActivation(int(reason)); });
        snapCoveTray_->show();
    }
    snapCoveTray_->setIcon(snapCoveMakeTrayIcon());
    snapCoveTray_->setToolTip(snapCoveTrayToolTip());

    const qreal menuFontSize = 12.0;
    QFont menuFont = QApplication::font();
    menuFont.setPointSizeF(menuFontSize);
    menuFont.setFamily(snapCoveUiFontFamily());
    snapCoveTrayMenu_->setFont(menuFont);
    snapcove::snapCoveApplyRoundedMenu(snapCoveTrayMenu_);

    snapCoveTrayMenu_->clear();

    const QStringList captureActions = {
        QStringLiteral("snapcove.capture.region"),
        QStringLiteral("snapcove.capture.fullscreen"),
        QStringLiteral("snapcove.capture.currentScreen"),
        QStringLiteral("snapcove.capture.longShot"),
    };
    const QStringList pinActions = {
        QStringLiteral("snapcove.pin.capture"),
        QStringLiteral("snapcove.pin.clipboard"),
        QStringLiteral("snapcove.pin.toggleAll"),
        QStringLiteral("snapcove.pin.closeAll"),
    };
    const QStringList translateActions = {
        QStringLiteral("snapcove.capture.translate"),
        QStringLiteral("snapcove.translate.text"),
    };
    const QStringList historyActions = {
        QStringLiteral("snapcove.clipboard.quickPaste"),
        QStringLiteral("snapcove.app.history"),
    };
    const QHash<QString, QString> trayTitleKeys = {
        {QStringLiteral("snapcove.capture.region"), QStringLiteral("app.tray.short.captureRegion")},
        {QStringLiteral("snapcove.capture.fullscreen"),
         QStringLiteral("app.tray.short.captureAll")},
        {QStringLiteral("snapcove.capture.currentScreen"),
         QStringLiteral("app.tray.short.captureCurrent")},
        {QStringLiteral("snapcove.capture.longShot"), QStringLiteral("app.tray.short.captureLong")},
        {QStringLiteral("snapcove.capture.translate"),
         QStringLiteral("app.tray.short.captureTranslate")},
        {QStringLiteral("snapcove.translate.text"), QStringLiteral("app.tray.short.translate")},
        {QStringLiteral("snapcove.pin.capture"), QStringLiteral("app.tray.short.pinRegion")},
        {QStringLiteral("snapcove.pin.clipboard"), QStringLiteral("app.tray.short.pinClipboard")},
        {QStringLiteral("snapcove.pin.toggleAll"), QStringLiteral("app.tray.short.pinToggleAll")},
        {QStringLiteral("snapcove.pin.closeAll"), QStringLiteral("app.tray.short.pinCloseAll")},
        {QStringLiteral("snapcove.clipboard.quickPaste"),
         QStringLiteral("app.tray.short.clipboardHistory")},
        {QStringLiteral("snapcove.app.history"), QStringLiteral("app.tray.short.shotHistory")},
    };

    auto addTrayAction = [this](const QString& actionId, const QString& titleKey,
                                bool showShortcut) -> bool
    {
        if (!snapCoveActions_)
        {
            return false;
        }
        const auto action = snapCoveActions_->action(actionId);
        if (!action)
        {
            return false;
        }
        QString title = titleKey.isEmpty()
                            ? snapCoveText(action->titleKey, action->id)
                            : snapCoveText(titleKey, snapCoveText(action->titleKey, action->id));
        if (showShortcut && snapCoveConfig_)
        {
            const QString sequence =
                snapCoveConfig_->value(snapCoveShortcutConfigKey(action->id)).toString();
            const QKeySequence parsed =
                QKeySequence::fromString(sequence, QKeySequence::PortableText);
            const int keyCount = sequence.count(QLatin1Char('+')) + 1;
            if (!sequence.isEmpty() && parsed.count() > 0 && keyCount <= 3)
            {
                title += QLatin1Char('	') + parsed.toString(QKeySequence::NativeText);
            }
        }
        QAction* item = snapCoveTrayMenu_->addAction(title);
        connect(item, &QAction::triggered, this,
                [this, actionId]
                {
                    if (snapCoveActions_)
                    {
                        snapCoveActions_->trigger(actionId);
                    }
                });
        return true;
    };

    auto addSeparatorIfNeeded = [this]
    {
        if (snapCoveTrayMenu_->isEmpty())
        {
            return;
        }
        const QList<QAction*> existingActions = snapCoveTrayMenu_->actions();
        if (!existingActions.isEmpty() && existingActions.last()->isSeparator())
        {
            return;
        }
        snapCoveTrayMenu_->addSeparator();
    };

    auto removeTrailingSeparatorIfAny = [this]
    {
        const QList<QAction*> remainingActions = snapCoveTrayMenu_->actions();
        if (!remainingActions.isEmpty() && remainingActions.last()->isSeparator())
        {
            snapCoveTrayMenu_->removeAction(remainingActions.last());
        }
    };

    auto addTrayGroup = [this, &addTrayAction, &addSeparatorIfNeeded, &removeTrailingSeparatorIfAny,
                         &trayTitleKeys](const QStringList& actionIds)
    {
        bool anyAvailable = false;
        for (const QString& actionId : actionIds)
        {
            if (snapCoveActions_ && snapCoveActions_->hasAction(actionId))
            {
                anyAvailable = true;
                break;
            }
        }
        if (!anyAvailable)
        {
            return;
        }
        addSeparatorIfNeeded();
        bool addedAny = false;
        for (const QString& actionId : actionIds)
        {
            addedAny = addTrayAction(actionId, trayTitleKeys.value(actionId), true) || addedAny;
        }

        if (!addedAny)
        {
            removeTrailingSeparatorIfAny();
        }
    };

    addTrayGroup(captureActions);
    addTrayGroup(translateActions);
    addTrayGroup(pinActions);
    addTrayGroup(historyActions);

    if (snapCoveActions_ && snapCoveActions_->hasAction(QStringLiteral("snapcove.app.settings")))
    {
        addTrayAction(QStringLiteral("snapcove.app.settings"),
                      QStringLiteral("app.tray.short.settings"), false);
    }

    addSeparatorIfNeeded();
    QAction* quitAction = snapCoveTrayMenu_->addAction(snapCoveText(
        QStringLiteral("app.tray.short.quit"),
        snapCoveText(QStringLiteral("app.tray.quit"), QStringLiteral("退出 SnapCove"))));
    connect(quitAction, &QAction::triggered, this,
            [this]
            {
                shutdown();
                if (snapCoveApplication_)
                {
                    snapCoveApplication_->quit();
                }
            });
}

void SnapCoveApplication::snapCoveHandleTrayActivation(int reason)
{
    if (snapCoveShuttingDown_ || !snapCoveConfig_)
    {
        return;
    }
    if (reason == int(QSystemTrayIcon::Context))
    {
#if defined(Q_OS_MACOS)
        if (snapCoveTrayMenu_)
        {
            snapCoveTrayMenu_->popup(QCursor::pos());
        }
#endif
        return;
    }
    if (reason == int(QSystemTrayIcon::Trigger))
    {
        if (snapCoveTrayDoubleClickGuard_.isValid() &&
            snapCoveTrayDoubleClickGuard_.elapsed() < QApplication::doubleClickInterval() + 80)
        {
            return;
        }
        const QString singleAction =
            snapCoveConfig_->value(QStringLiteral("snapcove.app.traySingleClick")).toString();
        if (singleAction.isEmpty() || singleAction == QStringLiteral("noAction"))
        {
            return;
        }
        snapCoveTraySingleClickTimer_.start();
        return;
    }
    if (reason == int(QSystemTrayIcon::DoubleClick))
    {
        const QString doubleAction =
            snapCoveConfig_->value(QStringLiteral("snapcove.app.trayDoubleClick")).toString();
        snapCoveTraySingleClickTimer_.stop();
        snapCoveTrayDoubleClickGuard_.restart();
        snapCoveExecuteTrayAction(doubleAction);
        return;
    }
    if (reason == int(QSystemTrayIcon::MiddleClick))
    {
        snapCoveExecuteTrayAction(
            snapCoveConfig_->value(QStringLiteral("snapcove.app.trayMiddleClick")).toString());
    }
}

void SnapCoveApplication::snapCoveExecuteTrayAction(const QString& action)
{
    if (snapCoveShuttingDown_ || action.isEmpty() || action == QStringLiteral("noAction"))
    {
        return;
    }
    if (action == QStringLiteral("disableShortcuts"))
    {
        if (!snapCoveConfig_)
        {
            return;
        }
        const bool enabled =
            snapCoveConfigValue(snapCoveConfig_.get(),
                                QStringLiteral("snapcove.app.shortcutsEnabled"), true)
                .toBool();
        QString error;
        if (!snapCoveConfig_->setValue(QStringLiteral("snapcove.app.shortcutsEnabled"), !enabled,
                                       &error))
        {
            SNAPCOVE_LOG_WARN(logcategory::Config,
                              QStringLiteral("切换快捷键状态失败: %1").arg(error));
        }
        return;
    }
    QString actionId;
    if (action == QStringLiteral("capture"))
    {
        actionId = QStringLiteral("snapcove.capture.region");
    }
    else if (action == QStringLiteral("pin"))
    {
        actionId = QStringLiteral("snapcove.pin.clipboard");
    }
    else if (action == QStringLiteral("settings"))
    {
        snapCoveOpenSettings();
        return;
    }
    else if (action == QStringLiteral("togglePins"))
    {
        actionId = QStringLiteral("snapcove.pin.toggleAll");
    }
    if (!actionId.isEmpty() && snapCoveActions_)
    {
        snapCoveActions_->trigger(actionId);
    }
}

void SnapCoveApplication::snapCoveApplyShortcutState()
{
    if (!snapCoveConfig_ || snapCoveShuttingDown_)
    {
        return;
    }
    const bool enabled = snapCoveConfigValue(snapCoveConfig_.get(),
                                             QStringLiteral("snapcove.app.shortcutsEnabled"), true)
                             .toBool();
    if (snapCovePlatform_)
    {
        if (enabled)
        {
            snapCoveBindShortcuts();
        }
        else
        {
            snapCovePlatform_->unregisterAllGlobalShortcuts();
        }
    }
    if (snapCoveClipboard_)
    {
        snapCoveClipboard_->refreshHotkeys();
    }
}

SnapCoveSettingsHost* SnapCoveApplication::snapCoveSettingsHostForScreen(QScreen* screen)
{
    if (!screen)
    {
        return nullptr;
    }
    SnapCoveSettingsHost* host = snapCoveSettingsHosts_.value(screen, nullptr);
    if (host)
    {
        return host;
    }
    host = new SnapCoveSettingsHost(screen);
    host->setGeometry(screen->geometry());
    snapCoveSettingsHosts_.insert(screen, host);
    return host;
}

void SnapCoveApplication::snapCoveOpenSettings()
{
    if (!snapCoveConfig_ || !snapCoveTranslation_ || snapCoveShuttingDown_)
    {
        return;
    }
    if (snapCoveOverlay_ && snapCoveOverlay_->isActive())
    {
        SNAPCOVE_LOG_INFO(logcategory::Overlay,
                          QStringLiteral("打开设置前取消当前截图会话"));
        snapCoveOverlay_->cancelActive();
    }
    if (snapCoveSettingsDialog_)
    {
        snapCoveSettingsDialog_->show();
        if (auto* existing = qobject_cast<SnapCoveSettingsDialog*>(snapCoveSettingsDialog_.data()))
        {
            if (auto* host = qobject_cast<SnapCoveSettingsHost*>(existing->parentWidget()))
            {
                host->snapCoveRefreshMask();
            }
        }
        snapCoveSettingsDialog_->raise();
        snapCoveSettingsDialog_->activateWindow();
        return;
    }

    QWidget* parent = nullptr;
    SnapCoveSettingsHost* host = nullptr;
    QScreen* targetScreen = nullptr;
#if defined(Q_OS_LINUX)
    if (snapCoveIsWaylandSession())
    {
        targetScreen = QGuiApplication::screenAt(QCursor::pos());
        if (!targetScreen)
        {
            targetScreen = QGuiApplication::primaryScreen();
        }
        host = snapCoveSettingsHostForScreen(targetScreen);
        parent = host;
    }
#endif

    auto* dialog = new SnapCoveSettingsDialog(snapCoveConfig_.get(), snapCoveTranslation_.get(),
                                              parent, snapCoveClipboard_.get());
    dialog->setAttribute(Qt::WA_DeleteOnClose, true);
    snapCoveSettingsDialog_ = dialog;
    connect(dialog, &QDialog::accepted, this,
            [this]
            {
                if (snapCoveShuttingDown_)
                {
                    return;
                }
                snapCoveBuildTrayMenu();
                QString flushError;
                if (snapCoveConfig_ && !snapCoveConfig_->flush(&flushError) &&
                    !flushError.isEmpty())
                {
                    SNAPCOVE_LOG_WARN(logcategory::Config,
                                      QStringLiteral("设置保存失败: %1").arg(flushError));
                }
            });
    if (host && targetScreen)
    {
        QRect available = targetScreen->availableGeometry();
        if (!available.isValid() || available.isEmpty())
        {
            available = targetScreen->geometry();
        }
        const QSize size = dialog->size();
        int x = available.x() + (available.width() - size.width()) / 2;
        int y = available.y() + (available.height() - size.height()) / 2;
        x = qBound(available.left(), x,
                   qMax(available.left(), available.right() - size.width() + 1));
        y = qBound(available.top(), y,
                   qMax(available.top(), available.bottom() - size.height() + 1));
        dialog->snapCoveSetGlobalGeometry(QRect(QPoint(x, y), size));
    }
    dialog->show();
    if (host)
    {
        host->snapCoveRefreshMask();
    }
    dialog->raise();
    dialog->activateWindow();
}

void SnapCoveApplication::snapCoveOpenHistory()
{
    if (!snapCoveHistory_ || !snapCoveEditor_ || snapCoveShuttingDown_)
    {
        return;
    }
    if (snapCoveOverlay_ && snapCoveOverlay_->isActive())
    {
        return;
    }
    if (snapCoveHistoryDialog_)
    {
        snapCoveHistoryDialog_->show();
        snapCoveHistoryDialog_->raise();
        snapCoveHistoryDialog_->activateWindow();
        return;
    }

    auto* dialog =
        new SnapCoveHistoryDialog(snapCoveHistory_.get(), snapCoveEditor_.get(),
                                  snapCoveTranslation_.get(), snapCoveConfig_.get(), nullptr);
    dialog->setSelectionHistoryPath(
        QDir(SnapCoveAppPaths::dataDir()).filePath(QStringLiteral("selection-history.json")));
    dialog->setAttribute(Qt::WA_DeleteOnClose, true);
    snapCoveHistoryDialog_ = dialog;
    dialog->show();
    dialog->raise();
    dialog->activateWindow();
}

void SnapCoveApplication::snapCoveShowFirstRun()
{
    if (!snapCoveInteractive_ || snapCoveShuttingDown_ || !snapCoveConfig_ || !snapCoveTranslation_)
    {
        return;
    }
    if (snapCoveConfig_->value(QStringLiteral("snapcove.app.onboardingShown")).toBool())
    {
        return;
    }
    if (snapCoveFirstRunDialog_)
    {
        snapCoveFirstRunDialog_->show();
        snapCoveFirstRunDialog_->raise();
        snapCoveFirstRunDialog_->activateWindow();
        return;
    }

    auto* dialog =
        new SnapCoveFirstRunDialog(snapCoveConfig_.get(), snapCoveTranslation_.get(), nullptr);
    dialog->setAttribute(Qt::WA_DeleteOnClose, true);
    snapCoveFirstRunDialog_ = dialog;
    connect(dialog, &QDialog::finished, this,
            [this]
            {
                if (snapCoveShuttingDown_ || !snapCoveConfig_)
                {
                    return;
                }
                QString flushError;
                if (!snapCoveConfig_->setValue(QStringLiteral("snapcove.app.onboardingShown"), true,
                                               &flushError))
                {
                    SNAPCOVE_LOG_WARN(logcategory::Config,
                                      QStringLiteral("保存首次引导状态失败: %1").arg(flushError));
                }
            });
    connect(dialog, &SnapCoveFirstRunDialog::snapCoveOpenSettingsRequested, this,
            [this]
            {
                if (snapCoveShuttingDown_)
                {
                    return;
                }
                QTimer::singleShot(0, this, [this] { snapCoveOpenSettings(); });
            });
    dialog->show();
    dialog->raise();
    dialog->activateWindow();
}

void SnapCoveApplication::snapCoveOpenClipboardQuickPaste()
{
    if (!snapCoveClipboard_ || snapCoveShuttingDown_)
    {
        return;
    }

    const bool needsAnchor = !snapCoveQuickPasteWindow_ || !snapCoveQuickPasteWindow_->isVisible();
    const QRect inputAnchor =
        needsAnchor ? snapCoveFocusedTextInputRect(snapCovePlatform_.get(), 120) : QRect();
    if (snapCoveQuickPasteWindow_)
    {
        snapCoveQuickPasteWindow_->snapCoveRefresh();
        snapCoveQuickPasteWindow_->snapCoveShowNearAnchor(inputAnchor);
        return;
    }

    auto* window =
        new SnapCoveQuickPasteWindow(snapCoveClipboard_.get(), snapCoveTranslation_.get(), nullptr);
    window->setAttribute(Qt::WA_DeleteOnClose, true);
    snapCoveQuickPasteWindow_ = window;
    connect(window, &SnapCoveQuickPasteWindow::snapCoveSettingsRequested, this,
            [this] { snapCoveOpenSettings(); });
    connect(window, &QObject::destroyed, this,
            [this]
            {
                if (snapCoveClipboard_)
                {
                    snapCoveClipboard_->setQuickPasteVisible(false);
                }
            });
    window->snapCoveRefresh();
    window->snapCoveShowNearAnchor(inputAnchor);
}

void SnapCoveApplication::snapCoveToggleClipboardQuickPaste()
{
    if (!snapCoveClipboard_)
    {
        return;
    }
    if (snapCoveQuickPasteWindow_ && snapCoveQuickPasteWindow_->isVisible())
    {
        snapCoveQuickPasteWindow_->snapCoveHideQuickPaste();
        snapCoveClipboard_->setQuickPasteVisible(false);
        return;
    }
    snapCoveOpenClipboardQuickPaste();
    snapCoveClipboard_->setQuickPasteVisible(true);
}

void SnapCoveApplication::snapCoveCloseDialogs()
{
    for (QPointer<QDialog>* dialog :
         {&snapCoveSettingsDialog_, &snapCoveHistoryDialog_, &snapCoveFirstRunDialog_})
    {
        if (*dialog)
        {
            QDialog* target = dialog->data();
            dialog->clear();
            target->setAttribute(Qt::WA_DeleteOnClose, false);
            target->hide();
            delete target;
        }
    }
}

void SnapCoveApplication::snapCoveShowTrayMessage(const QString& title, const QString& message,
                                                  bool warning)
{
    if (!snapCoveTray_ || !snapCoveTray_->isVisible())
    {
        return;
    }
    if (snapCoveConfig_ &&
        !snapCoveConfig_->value(QStringLiteral("snapcove.app.trayNotifications")).toBool())
    {
        return;
    }
    snapCoveTray_->showMessage(
        title, message, warning ? QSystemTrayIcon::Warning : QSystemTrayIcon::Information, 6000);
}

QString SnapCoveApplication::snapCoveText(const QString& key, const QString& fallback) const
{
    return snapCoveTranslate(snapCoveTranslation_.get(), key, fallback);
}

void SnapCoveApplication::snapCoveApplyLogLevel(const QString& level)
{
    SnapCoveLogLevel minimum = SnapCoveLogLevel::Info;
    if (level == QStringLiteral("trace"))
    {
        minimum = SnapCoveLogLevel::Trace;
    }
    else if (level == QStringLiteral("debug"))
    {
        minimum = SnapCoveLogLevel::Debug;
    }
    else if (level == QStringLiteral("info"))
    {
        minimum = SnapCoveLogLevel::Info;
    }
    else if (level == QStringLiteral("warning"))
    {
        minimum = SnapCoveLogLevel::Warning;
    }
    else if (level == QStringLiteral("error"))
    {
        minimum = SnapCoveLogLevel::Error;
    }
    SnapCoveLog::setMinimumLevel(minimum);
}

void SnapCoveApplication::snapCoveApplyAutostart()
{
    if (!snapCoveAutostart_ || !snapCoveConfig_)
    {
        return;
    }

    const bool enabled = snapCoveConfig_->value(QStringLiteral("snapcove.app.autoStart")).toBool();
    QString error;
    if (!snapCoveAutostart_->setEnabled(enabled, &error))
    {
        SNAPCOVE_LOG_WARN(logcategory::App, QStringLiteral("开机启动设置应用失败: %1").arg(error));
        if (snapCoveInteractive_)
        {
            snapCoveShowTrayMessage(
                snapCoveText(QStringLiteral("app.config.autoStart"), QStringLiteral("开机启动")),
                error, true);
        }
    }
}

int SnapCoveApplication::snapCoveCliScreens()
{
    QJsonArray screens;
    for (const SnapCoveScreenInfo& screen : screenInfo())
    {
        QJsonObject object;
        object.insert(QStringLiteral("name"), screen.name);
        object.insert(QStringLiteral("primary"), screen.isPrimary);
        object.insert(QStringLiteral("dpr"), screen.dpr);
        object.insert(QStringLiteral("winDpi"), screen.winDpi);
        object.insert(QStringLiteral("physical"), QStringLiteral("%1,%2 %3x%4")
                                                      .arg(screen.geometryPx.x())
                                                      .arg(screen.geometryPx.y())
                                                      .arg(screen.geometryPx.width())
                                                      .arg(screen.geometryPx.height()));
        object.insert(QStringLiteral("dip"), QStringLiteral("%1,%2 %3x%4")
                                                 .arg(screen.geometryDip.x())
                                                 .arg(screen.geometryDip.y())
                                                 .arg(screen.geometryDip.width())
                                                 .arg(screen.geometryDip.height()));
        object.insert(QStringLiteral("rotation"), screen.rotation);
        screens.append(object);
    }

    QJsonObject root;
    root.insert(QStringLiteral("ok"), !screens.isEmpty());
    root.insert(QStringLiteral("screens"), screens);
    root.insert(QStringLiteral("virtualDesktop"),
                QStringLiteral("%1,%2 %3x%4")
                    .arg(snapCovePlatform_->virtualDesktopPhysical().x())
                    .arg(snapCovePlatform_->virtualDesktopPhysical().y())
                    .arg(snapCovePlatform_->virtualDesktopPhysical().width())
                    .arg(snapCovePlatform_->virtualDesktopPhysical().height()));
    snapCovePrintJson(root);
    return screens.isEmpty() ? 1 : 0;
}

int SnapCoveApplication::snapCoveCliPlugins()
{
    QJsonArray plugins;
    for (const SnapCovePluginInfo& info : pluginInfo())
    {
        QJsonObject object;
        object.insert(QStringLiteral("id"), info.id);
        object.insert(QStringLiteral("name"), info.name);
        object.insert(QStringLiteral("version"), info.version);
        object.insert(QStringLiteral("state"), SnapCovePluginHost::stateName(info.state));
        object.insert(QStringLiteral("static"), info.isStatic);
        object.insert(QStringLiteral("path"), info.path);
        object.insert(QStringLiteral("error"), info.error);
        object.insert(QStringLiteral("loadOrder"), info.loadOrder);
        plugins.append(object);
    }

    QJsonObject root;
    root.insert(QStringLiteral("ok"), true);
    root.insert(QStringLiteral("plugins"), plugins);
    snapCovePrintJson(root);
    return 0;
}

int SnapCoveApplication::snapCoveCliCaptureAll(const QStringList& arguments, bool verifyOnly)
{
    const QString defaultOut =
        verifyOnly ? QDir(QDir::tempPath()).filePath(QStringLiteral("SnapCove-selftest"))
                   : QDir::current().filePath(QStringLiteral("snapcove-capture"));
    const QString outDir = snapCoveArgumentValue(arguments, QStringLiteral("--out"), defaultOut);

    QString prewarmError;
    snapCoveCapture_->prewarm(&prewarmError);
    QThread::msleep(250);
    QCoreApplication::processEvents();

    SnapCoveCaptureOptions options;
    QElapsedTimer timer;
    timer.start();
    QString captureError;
    const QVector<SnapCoveCaptureFrame> frames =
        snapCoveCapture_->captureAll(options, &captureError);
    const qint64 elapsed = timer.elapsed();

    QJsonObject root;
    root.insert(QStringLiteral("ok"), false);
    root.insert(QStringLiteral("elapsedMs"), double(elapsed));

    if (frames.isEmpty())
    {
        root.insert(QStringLiteral("error"), captureError);
        root.insert(QStringLiteral("backends"),
                    QJsonArray::fromStringList(snapCoveCapture_->backendDiagnostics()));
        snapCovePrintJson(root);
        return 1;
    }

    QStringList saved;
    QString saveError;
    const bool savedOk = snapCoveSaveFrames(frames, outDir, &saved, &saveError);

    bool sizesOk = true;
    QJsonArray screens;
    for (int index = 0; index < frames.size(); ++index)
    {
        const SnapCoveCaptureFrame& frame = frames[index];
        const bool sizeOk = frame.image.size() == frame.screen.geometryPx.size();
        sizesOk = sizesOk && sizeOk;
        QJsonObject object;
        object.insert(QStringLiteral("name"), frame.screen.name);
        object.insert(QStringLiteral("backend"), frame.backendId);
        object.insert(QStringLiteral("imageWidth"), frame.image.width());
        object.insert(QStringLiteral("imageHeight"), frame.image.height());
        object.insert(QStringLiteral("expectedWidth"), frame.screen.geometryPx.width());
        object.insert(QStringLiteral("expectedHeight"), frame.screen.geometryPx.height());
        object.insert(QStringLiteral("sizeOk"), sizeOk);
        if (index < saved.size())
        {
            object.insert(QStringLiteral("file"), saved[index]);
        }
        screens.append(object);
    }

    root.insert(QStringLiteral("ok"), sizesOk && savedOk);
    root.insert(QStringLiteral("sizesOk"), sizesOk);
    root.insert(QStringLiteral("saved"), savedOk);
    if (!saveError.isEmpty())
    {
        root.insert(QStringLiteral("saveError"), saveError);
    }
    root.insert(QStringLiteral("outDir"), outDir);
    root.insert(QStringLiteral("screens"), screens);
    root.insert(QStringLiteral("backends"),
                QJsonArray::fromStringList(snapCoveCapture_->backendDiagnostics()));
    snapCovePrintJson(root);
    return (sizesOk && savedOk) ? 0 : 1;
}

int SnapCoveApplication::snapCoveCliWindowCapture(const QStringList& arguments)
{
    const QString outDir = snapCoveArgumentValue(
        arguments, QStringLiteral("--out"),
        QDir(QDir::tempPath()).filePath(QStringLiteral("SnapCove-window-selftest")));
    QDir().mkpath(outDir);

    class ProbeWidget final : public QWidget
    {
      protected:
        void paintEvent(QPaintEvent*) override
        {
            QPainter painter(this);
            painter.fillRect(rect(), QColor(200, 30, 40));
        }
    };

    ProbeWidget probe;
    probe.setWindowTitle(QStringLiteral("SnapCove Window Capture Probe"));
    probe.resize(480, 320);
    probe.show();
    probe.raise();

#if defined(Q_OS_WIN)
    HWND probeHwnd = reinterpret_cast<HWND>(probe.winId());
    HWND probeButton = CreateWindowExW(0, L"BUTTON", L"SnapCove Probe Button",
                                       WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON, 20, 20, 160, 40,
                                       probeHwnd, nullptr, GetModuleHandleW(nullptr), nullptr);

    const quintptr probeHandle = quintptr(probeHwnd);
#elif defined(Q_OS_LINUX)
    Display* probeDisplay = XOpenDisplay(nullptr);
    const quintptr probeHwnd = quintptr(probe.winId());
    quintptr probeButton = 0;
    if (probeDisplay)
    {
        probeButton = quintptr(XCreateSimpleWindow(probeDisplay, Window(probeHwnd), 20, 20, 160, 40,
                                                   0, 0, 0x00FF00FFUL));
        XMapWindow(probeDisplay, Window(probeButton));
        XSync(probeDisplay, False);
    }
    const quintptr probeHandle = probeHwnd;
#elif defined(Q_OS_MACOS)

    quintptr probeButton = 0;
    const quintptr probeHwnd = mac::windowNumberForNativeView(quintptr(probe.winId()));
    const quintptr probeHandle = probeHwnd;
#else
    quintptr probeHwnd = 0;
    quintptr probeButton = 0;
    const quintptr probeHandle = 0;
#endif

    QElapsedTimer settleTimer;
    settleTimer.start();
    while (settleTimer.elapsed() < 600)
    {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
        QThread::msleep(10);
    }
    probe.repaint();

    snapCoveCapture_->prepareWindowCapture(probeHandle, false);
    QElapsedTimer prepareTimer;
    prepareTimer.start();
    while (prepareTimer.elapsed() < 300)
    {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
        QThread::msleep(10);
    }

    SnapCoveCaptureOptions options;
    options.timeoutMs = 2500;
    QElapsedTimer timer;
    timer.start();
    const SnapCoveWindowCaptureResult capture =
        snapCoveCapture_->captureWindow(probeHandle, options);
    const qint64 elapsed = timer.elapsed();

    QJsonObject root;
    root.insert(QStringLiteral("ok"), false);
    root.insert(QStringLiteral("elapsedMs"), double(elapsed));
    root.insert(QStringLiteral("handle"), QString::number(probeHandle));

    if (!capture.isOk())
    {
        root.insert(QStringLiteral("error"), capture.error);
        root.insert(QStringLiteral("backends"),
                    QJsonArray::fromStringList(snapCoveCapture_->backendDiagnostics()));
        snapCovePrintJson(root);
#if defined(Q_OS_WIN)
        if (probeButton)
        {
            DestroyWindow(probeButton);
        }
#elif defined(Q_OS_LINUX)
        if (probeDisplay)
        {
            if (probeButton)
            {
                XDestroyWindow(probeDisplay, Window(probeButton));
            }
            XCloseDisplay(probeDisplay);
        }
#endif
        return 1;
    }

    const QColor center =
        capture.image.pixelColor(capture.image.width() / 2, capture.image.height() / 2);
    const bool colorOk = center.red() > 150 && center.green() < 100 && center.blue() < 100;

    QString cropError;
    const QImage cropped =
        SnapCoveCoordinateMapper::cropWindowCapture(capture, capture.framePhysical, &cropError);
    const bool cropOk = !cropped.isNull() && cropped.size() == capture.framePhysical.size();

    SnapCoveWindowInfo detected;
    const bool detectorOk =
        SnapCoveWindowDetector::windowAtPhysical(capture.framePhysical.center(), &detected, true,
                                                 true, false) &&
        detected.nativeHandle == probeHandle && detected.framePhysical == capture.framePhysical;

    bool childOk = false;
    SnapCoveWindowInfo childDetected;
#if defined(Q_OS_WIN)
    if (probeButton)
    {
        RECT buttonRect{};
        GetWindowRect(probeButton, &buttonRect);
        const QPoint buttonCenter((buttonRect.left + buttonRect.right) / 2,
                                  (buttonRect.top + buttonRect.bottom) / 2);
        childOk = SnapCoveWindowDetector::windowAtPhysical(buttonCenter, &childDetected, true, true,
                                                           false) &&
                  childDetected.nativeHandle == quintptr(probeButton) &&
                  childDetected.topLevelHandle == quintptr(probeHwnd) &&
                  childDetected.framePhysical.width() == buttonRect.right - buttonRect.left &&
                  childDetected.framePhysical.height() == buttonRect.bottom - buttonRect.top;
    }
#elif defined(Q_OS_LINUX)
    if (probeButton)
    {
        const QRect childRect = snapcove::x11::clientRect(probeButton);
        childOk = SnapCoveWindowDetector::windowAtPhysical(childRect.center(), &childDetected, true,
                                                           true, false) &&
                  childDetected.nativeHandle == probeButton &&
                  childDetected.topLevelHandle == probeHwnd &&
                  childDetected.framePhysical.width() == 160 &&
                  childDetected.framePhysical.height() == 40;
    }
#elif defined(Q_OS_MACOS)

    if (probeHwnd != 0)
    {
        childOk =
            detected.nativeHandle != 0 && mac::topLevelAncestor(detected.nativeHandle) == probeHwnd;
        childDetected = detected;
    }
#endif

    const QString imageFile = QDir(outDir).filePath(QStringLiteral("window-capture.png"));
    const bool saved = capture.image.save(imageFile);

    QJsonObject frame;
    frame.insert(QStringLiteral("x"), capture.framePhysical.x());
    frame.insert(QStringLiteral("y"), capture.framePhysical.y());
    frame.insert(QStringLiteral("width"), capture.framePhysical.width());
    frame.insert(QStringLiteral("height"), capture.framePhysical.height());

    root.insert(QStringLiteral("backend"), capture.backendId);
    root.insert(QStringLiteral("imageWidth"), capture.image.width());
    root.insert(QStringLiteral("imageHeight"), capture.image.height());
    root.insert(QStringLiteral("frame"), frame);
    root.insert(QStringLiteral("centerColor"), center.name());
    root.insert(QStringLiteral("colorOk"), colorOk);
    root.insert(QStringLiteral("cropOk"), cropOk);
    root.insert(QStringLiteral("detectorOk"), detectorOk);
    root.insert(QStringLiteral("detectedHandle"), QString::number(detected.nativeHandle));
    root.insert(QStringLiteral("detectedTitle"), detected.title);
    root.insert(QStringLiteral("childOk"), childOk);
    root.insert(QStringLiteral("childHandle"), QString::number(childDetected.nativeHandle));
    root.insert(QStringLiteral("childTopLevelHandle"),
                QString::number(childDetected.topLevelHandle));
    root.insert(QStringLiteral("childClass"), childDetected.className);
    root.insert(QStringLiteral("saved"), saved);
    root.insert(QStringLiteral("file"), imageFile);
    if (!cropError.isEmpty())
    {
        root.insert(QStringLiteral("cropError"), cropError);
    }
#if defined(Q_OS_LINUX)
    if (probeDisplay)
    {
        if (probeButton)
        {
            XDestroyWindow(probeDisplay, Window(probeButton));
        }
        XCloseDisplay(probeDisplay);
    }
#endif
    root.insert(QStringLiteral("ok"), colorOk && cropOk && saved && detectorOk && childOk);
    root.insert(QStringLiteral("backends"),
                QJsonArray::fromStringList(snapCoveCapture_->backendDiagnostics()));

    SNAPCOVE_LOG_INFO(logcategory::Capture,
                      QStringLiteral("窗口采集自测: %1 %2x%3 frame=%4,%5 %6x%7 center=%8")
                          .arg(capture.backendId)
                          .arg(capture.image.width())
                          .arg(capture.image.height())
                          .arg(capture.framePhysical.x())
                          .arg(capture.framePhysical.y())
                          .arg(capture.framePhysical.width())
                          .arg(capture.framePhysical.height())
                          .arg(center.name()));

    snapCovePrintJson(root);
#if defined(Q_OS_WIN)
    if (probeButton)
    {
        DestroyWindow(probeButton);
    }
#endif
    return (colorOk && cropOk && saved && detectorOk && childOk) ? 0 : 1;
}

int SnapCoveApplication::snapCoveCliElementProbeSelftest(const QStringList& arguments)
{
    Q_UNUSED(arguments)

    QJsonObject root;
    const bool accessibilityAvailable = SnapCoveUiAutomationDetector::initialize();
    root.insert(QStringLiteral("accessibilityAvailable"), accessibilityAvailable);
    root.insert(QStringLiteral("enabled"), SnapCoveUiAutomationDetector::enabled());

    QVector<QPoint> points;
    if (snapCovePlatform_)
    {
        for (const SnapCoveScreenInfo& screen : snapCovePlatform_->screens())
        {
            const QRect geometry = screen.geometryPx;
            if (!geometry.isValid())
            {
                continue;
            }
            points.append(geometry.topLeft() + QPoint(2, 2));
            points.append(geometry.center());
            points.append(geometry.bottomRight() - QPoint(2, 2));
        }
    }
    if (points.isEmpty())
    {
        points.append(QPoint(1, 1));
    }

    int attempts = 0;
    int hits = 0;
    const quintptr invalidHandles[] = {1, 0xdeadbeefULL, 0xffffffffULL, quintptr(-1)};
    for (const quintptr handle : invalidHandles)
    {
        for (const QPoint& point : points)
        {
            SnapCoveUiAutomationElement element;
            ++attempts;
            if (SnapCoveUiAutomationDetector::elementInWindowAtPhysical(handle, point, &element,
                                                                        150))
            {
                ++hits;
            }
        }
    }

    for (const QPoint& point : points)
    {
        SnapCoveUiAutomationElement element;
        ++attempts;
        if (SnapCoveUiAutomationDetector::elementAtPhysical(point, &element, 150))
        {
            ++hits;
        }
        SnapCoveUiAutomationDetector::requestAsync(point, 0xdeadbeefULL);
    }

    QElapsedTimer drainTimer;
    drainTimer.start();
    while (SnapCoveUiAutomationDetector::asyncPending() && drainTimer.elapsed() < 5000)
    {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
        QThread::msleep(10);
    }

    int captureAttempts = 0;
    int captureFailures = 0;
    if (snapCoveCapture_)
    {
        SnapCoveCaptureOptions options;
        options.timeoutMs = 500;
        for (const quintptr handle : invalidHandles)
        {
            ++captureAttempts;
            const SnapCoveWindowCaptureResult result =
                snapCoveCapture_->captureWindow(handle, options);
            if (result.image.isNull() || !result.error.isEmpty())
            {
                ++captureFailures;
            }
        }
    }

    root.insert(QStringLiteral("attempts"), attempts);
    root.insert(QStringLiteral("hits"), hits);
    root.insert(QStringLiteral("captureAttempts"), captureAttempts);
    root.insert(QStringLiteral("captureFailures"), captureFailures);
    root.insert(QStringLiteral("survived"), true);
    root.insert(QStringLiteral("ok"), true);
    snapCovePrintJson(root);
    return 0;
}

int SnapCoveApplication::snapCoveCliSoakElementProbe(const QStringList& arguments)
{
    const int count = std::clamp(
        snapCoveArgumentValue(arguments, QStringLiteral("--count"), QStringLiteral("200")).toInt(),
        1, 20000);
    const int intervalMs = std::clamp(
        snapCoveArgumentValue(arguments, QStringLiteral("--interval"), QStringLiteral("60"))
            .toInt(),
        10, 2000);
    const bool negative = arguments.contains(QStringLiteral("--negative"));

    const QString windowValue = snapCoveArgumentValue(arguments, QStringLiteral("--window"));
    const QString pointValue = snapCoveArgumentValue(arguments, QStringLiteral("--point"));

    class ProbeWidget final : public QWidget
    {
      public:
        ProbeWidget()
        {
            auto* layout = new QVBoxLayout(this);
            auto* first = new QPushButton(QStringLiteral("SnapCove Probe Alpha"), this);
            auto* second = new QPushButton(QStringLiteral("SnapCove Probe Beta"), this);
            layout->addWidget(first);
            layout->addWidget(second);
            snapCoveFirst_ = first;
        }

        QPushButton* snapCoveFirst() const
        {
            return snapCoveFirst_;
        }

      private:
        QPushButton* snapCoveFirst_ = nullptr;
    };

    ProbeWidget probe;
    probe.setWindowTitle(QStringLiteral("SnapCove Element Probe Soak"));
    probe.resize(460, 300);
    if (windowValue.isEmpty())
    {
        probe.show();
        probe.raise();
        for (int index = 0; index < 40; ++index)
        {
            QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
            QThread::msleep(5);
        }
    }

    quintptr handle = quintptr(probe.winId());
    QPoint point = probe.mapToGlobal(probe.snapCoveFirst()->rect().center());
    if (!windowValue.isEmpty())
    {
        bool parsed = false;
        const quint64 parsedHandle = windowValue.toULongLong(&parsed, 0);
        if (parsed)
        {
            handle = quintptr(parsedHandle);
        }
    }
    if (!pointValue.isEmpty())
    {
        const QStringList parts = pointValue.split(QLatin1Char(','));
        if (parts.size() == 2)
        {
            point = QPoint(parts.at(0).trimmed().toInt(), parts.at(1).trimmed().toInt());
        }
    }
    else if (!windowValue.isEmpty())
    {
        const QRect frame = SnapCoveWindowDetector::framePhysical(handle);
        if (!frame.isEmpty())
        {
            point = frame.center();
        }
    }
    if (negative)
    {

        if (pointValue.isEmpty())
        {
            point = probe.mapToGlobal(QPoint(probe.width() - 6, probe.height() - 6));
        }
    }

    SnapCoveUiAutomationDetector::setEnabled(true);
    const bool available = SnapCoveUiAutomationDetector::initialize();

    const QJsonObject metricsBefore = snapCoveProcessMetrics();
    QVector<qint64> tickCosts;
    tickCosts.reserve(count);
    QElapsedTimer wall;
    wall.start();
    qint64 blockedMs = 0;
    qint64 worstTickMs = 0;
    int slowTicks = 0;
    int hits = 0;
    int seed = 20261203;
    for (int index = 0; index < count; ++index)
    {

        seed = seed * 1103515245 + 12345;
        const int dx = ((seed >> 16) % 5) - 2;
        seed = seed * 1103515245 + 12345;
        const int dy = ((seed >> 16) % 5) - 2;
        const QPoint current = point + QPoint(dx, dy);

        SnapCoveUiAutomationDetector::requestAsync(current, handle);
        SnapCoveUiAutomationElement element;
        if (SnapCoveUiAutomationDetector::takeAsyncResult(current, handle, 3, 1500, &element))
        {
            ++hits;
        }

        QElapsedTimer tick;
        tick.start();
        QCoreApplication::processEvents(QEventLoop::AllEvents, 5);
        const qint64 tickMs = tick.elapsed();
        tickCosts.append(tickMs);
        blockedMs += tickMs;
        worstTickMs = std::max(worstTickMs, tickMs);
        if (tickMs >= 15)
        {
            ++slowTicks;
        }

        const qint64 elapsed = wall.elapsed();
        const qint64 nextDue = qint64(index + 1) * intervalMs;
        if (nextDue > elapsed)
        {
            QThread::msleep(static_cast<unsigned long>(nextDue - elapsed));
        }
    }

    QVector<qint64> sorted = tickCosts;
    std::sort(sorted.begin(), sorted.end());
    const auto averageOf = [](const QVector<qint64>& values, int from, int to)
    {
        double sum = 0.0;
        int used = 0;
        for (int index = std::max(0, from); index < std::min(to, int(values.size())); ++index)
        {
            sum += double(values.at(index));
            ++used;
        }
        return used > 0 ? sum / double(used) : 0.0;
    };

    const QJsonObject metricsAfter = snapCoveProcessMetrics();
    QJsonObject root;
    root.insert(QStringLiteral("ok"), true);
    root.insert(QStringLiteral("available"), available);
    root.insert(QStringLiteral("negative"), negative);
    root.insert(QStringLiteral("count"), count);
    root.insert(QStringLiteral("intervalMs"), intervalMs);
    root.insert(QStringLiteral("hits"), hits);
    root.insert(QStringLiteral("slowTicks"), slowTicks);
    root.insert(QStringLiteral("blockedMs"), double(blockedMs));
    root.insert(QStringLiteral("wallMs"), double(wall.elapsed()));
    root.insert(QStringLiteral("blockFraction"),
                wall.elapsed() > 0 ? double(blockedMs) / double(wall.elapsed()) : 0.0);
    root.insert(QStringLiteral("worstTickMs"), double(worstTickMs));
    root.insert(QStringLiteral("first10AvgMs"),
                averageOf(tickCosts, 0, std::min(10, int(tickCosts.size()))));
    root.insert(
        QStringLiteral("last10AvgMs"),
        averageOf(tickCosts, std::max(0, int(tickCosts.size()) - 10), int(tickCosts.size())));
    root.insert(QStringLiteral("p50Ms"),
                sorted.isEmpty() ? 0.0 : double(sorted.at(sorted.size() / 2)));
    root.insert(QStringLiteral("p95Ms"),
                sorted.isEmpty()
                    ? 0.0
                    : double(sorted.at(std::min(int(sorted.size()) - 1,
                                                int(std::ceil(sorted.size() * 0.95)) - 1))));
    root.insert(QStringLiteral("maxMs"), sorted.isEmpty() ? 0.0 : double(sorted.last()));
    root.insert(QStringLiteral("metricsBefore"), metricsBefore);
    root.insert(QStringLiteral("metricsAfter"), metricsAfter);
    snapCovePrintJson(root);
    return 0;
}

int SnapCoveApplication::snapCoveCliSoak(const QStringList& arguments)
{
    const int count = std::max(
        1,
        snapCoveArgumentValue(arguments, QStringLiteral("--count"), QStringLiteral("20")).toInt());
    const QString outDir = snapCoveArgumentValue(arguments, QStringLiteral("--out"));

    QString prewarmError;
    snapCoveCapture_->prewarm(&prewarmError);
    QThread::msleep(250);
    QCoreApplication::processEvents();

    QVector<qint64> elapsedValues;
    QStringList failures;
    QStringList backends;
    QElapsedTimer totalTimer;
    totalTimer.start();

    QVector<SnapCoveCaptureFrame> firstFrames;
    for (int iteration = 0; iteration < count; ++iteration)
    {
        SnapCoveCaptureOptions options;
        QElapsedTimer timer;
        timer.start();
        QString captureError;
        const QVector<SnapCoveCaptureFrame> frames =
            snapCoveCapture_->captureAll(options, &captureError);
        const qint64 elapsed = timer.elapsed();
        elapsedValues.append(elapsed);

        if (frames.isEmpty())
        {
            failures.append(QStringLiteral("#%1: %2").arg(iteration).arg(captureError));
        }
        else
        {
            for (const SnapCoveCaptureFrame& frame : frames)
            {
                if (frame.image.size() != frame.screen.geometryPx.size())
                {
                    failures.append(QStringLiteral("#%1 %2 尺寸 %3x%4 != %5x%6")
                                        .arg(iteration)
                                        .arg(frame.screen.name)
                                        .arg(frame.image.width())
                                        .arg(frame.image.height())
                                        .arg(frame.screen.geometryPx.width())
                                        .arg(frame.screen.geometryPx.height()));
                }
                if (!backends.contains(frame.backendId))
                {
                    backends.append(frame.backendId);
                }
            }
            if (iteration == 0)
            {
                firstFrames = frames;
            }
        }
        QCoreApplication::processEvents();
        QThread::msleep(30);
    }

    QVector<qint64> sorted = elapsedValues;
    std::sort(sorted.begin(), sorted.end());
    const qint64 minimum = sorted.isEmpty() ? 0 : sorted.first();
    const qint64 maximum = sorted.isEmpty() ? 0 : sorted.last();
    double sum = 0.0;
    for (const qint64 value : sorted)
    {
        sum += double(value);
    }
    const double average = sorted.isEmpty() ? 0.0 : sum / double(sorted.size());
    const int p95Index = sorted.isEmpty() ? 0
                                          : std::clamp(int(std::ceil(sorted.size() * 0.95)) - 1, 0,
                                                       int(sorted.size()) - 1);
    const qint64 p95 = sorted.isEmpty() ? 0 : sorted[p95Index];

    QJsonArray samples;
    for (const qint64 value : elapsedValues)
    {
        samples.append(double(value));
    }

    QJsonObject root;
    root.insert(QStringLiteral("ok"), failures.isEmpty());
    root.insert(QStringLiteral("count"), count);
    root.insert(QStringLiteral("failures"), QJsonArray::fromStringList(failures));
    root.insert(QStringLiteral("backends"), QJsonArray::fromStringList(backends));
    root.insert(QStringLiteral("minMs"), double(minimum));
    root.insert(QStringLiteral("avgMs"), average);
    root.insert(QStringLiteral("p95Ms"), double(p95));
    root.insert(QStringLiteral("maxMs"), double(maximum));
    root.insert(QStringLiteral("totalMs"), double(totalTimer.elapsed()));
    root.insert(QStringLiteral("samples"), samples);
    if (!outDir.isEmpty() && !firstFrames.isEmpty())
    {
        QStringList saved;
        QString saveError;
        if (snapCoveSaveFrames(firstFrames, outDir, &saved, &saveError))
        {
            root.insert(QStringLiteral("saved"), QJsonArray::fromStringList(saved));
        }
        else
        {
            root.insert(QStringLiteral("saveError"), saveError);
        }
    }
    snapCovePrintJson(root);
    return failures.isEmpty() ? 0 : 1;
}

int SnapCoveApplication::snapCoveCliOverlaySelftest(const QStringList& arguments)
{
    const QString outDir = snapCoveArgumentValue(
        arguments, QStringLiteral("--out"),
        QDir(QDir::tempPath()).filePath(QStringLiteral("SnapCove-overlay-selftest")));

    QString prewarmError;
    snapCoveCapture_->prewarm(&prewarmError);
    QThread::msleep(250);
    QCoreApplication::processEvents();

    SnapCoveCaptureOptions captureOptions;
    QString captureError;
    const QVector<SnapCoveCaptureFrame> frames =
        snapCoveCapture_->captureAll(captureOptions, &captureError);
    if (frames.isEmpty())
    {
        QJsonObject root;
        root.insert(QStringLiteral("ok"), false);
        root.insert(QStringLiteral("error"), captureError);
        snapCovePrintJson(root);
        return 1;
    }

    const QPoint cursor = snapCovePlatform_->cursorPositionPhysical();
    SnapCoveScreenInfo targetScreen;
    if (!snapCovePlatform_->screenAtPhysical(cursor, &targetScreen))
    {
        targetScreen = snapCovePlatform_->screens().isEmpty()
                           ? SnapCoveScreenInfo{}
                           : snapCovePlatform_->screens().first();
    }
    const QSize selectionSize(std::min(640, targetScreen.geometryPx.width() / 2),
                              std::min(400, targetScreen.geometryPx.height() / 2));
    const QRect selection(QPoint(targetScreen.geometryPx.center().x() - selectionSize.width() / 2,
                                 targetScreen.geometryPx.center().y() - selectionSize.height() / 2),
                          selectionSize);

    SnapCoveOverlayOptions options;
    options.showMagnifier = true;
    options.showCrosshair = true;
    options.showSizeInfo = true;
    options.magnifierZoom = 10;
    options.hasInitialSelection = true;
    options.initialSelectionPhysical = selection;
    options.autoConfirmCopyAfterMs = 1600;

    QElapsedTimer timer;
    timer.start();
    QString overlayError;

    const bool began = snapCoveOverlay_->beginSelection(
        frames, options,
        [this, selection, outDir, timer](const SnapCoveOverlayResult& result)
        {
            if (snapCoveCliCompleted_)
            {
                return;
            }
            const bool sizeOk = result.image.size() == selection.size();
            const bool outcomeOk = result.outcome == SnapCoveOverlayOutcome::CopyRequested;
            const bool ok = outcomeOk && sizeOk && result.error.isEmpty();

            QString file;
            QString saveError;
            if (!result.image.isNull() && !outDir.isEmpty())
            {
                QDir().mkpath(outDir);
                file = QDir(outDir).filePath(QStringLiteral("overlay-selftest.png"));
                if (!result.image.save(file, "PNG"))
                {
                    saveError = QStringLiteral("无法保存 %1").arg(file);
                }
            }

            QJsonObject root;
            root.insert(QStringLiteral("ok"), ok && saveError.isEmpty());
            root.insert(QStringLiteral("outcome"), int(result.outcome));
            root.insert(QStringLiteral("expectedWidth"), selection.width());
            root.insert(QStringLiteral("expectedHeight"), selection.height());
            root.insert(QStringLiteral("imageWidth"), result.image.width());
            root.insert(QStringLiteral("imageHeight"), result.image.height());
            root.insert(QStringLiteral("selection"), QStringLiteral("%1,%2 %3x%4")
                                                         .arg(selection.x())
                                                         .arg(selection.y())
                                                         .arg(selection.width())
                                                         .arg(selection.height()));
            root.insert(QStringLiteral("backends"), QJsonArray::fromStringList(result.backends));
            root.insert(QStringLiteral("overlayElapsedMs"), double(result.elapsedMs));
            root.insert(QStringLiteral("totalElapsedMs"), double(timer.elapsed()));
            root.insert(QStringLiteral("error"), result.error.isEmpty() ? saveError : result.error);
            if (!file.isEmpty())
            {
                root.insert(QStringLiteral("file"), file);
            }
            snapCovePrintJson(root);
            snapCoveQuitWith((ok && saveError.isEmpty()) ? 0 : 1);
        },
        &overlayError);

    if (!began)
    {
        QJsonObject root;
        root.insert(QStringLiteral("ok"), false);
        root.insert(QStringLiteral("error"), overlayError);
        snapCovePrintJson(root);
        return 1;
    }

    QTimer::singleShot(8000, this,
                       [this]
                       {
                           if (snapCoveCliCompleted_)
                           {
                               return;
                           }
                           QJsonObject root;
                           root.insert(QStringLiteral("ok"), false);
                           root.insert(QStringLiteral("error"), QStringLiteral("遮罩自测超时"));
                           snapCovePrintJson(root);
                           snapCoveQuitWith(1);
                       });

    return snapCoveApplication_->exec();
}

int SnapCoveApplication::snapCoveCliLongShotSelftest(const QStringList& arguments)
{
    if (!snapCoveCapture_ || !snapCovePlatform_)
    {
        QJsonObject root;
        root.insert(QStringLiteral("ok"), false);
        root.insert(QStringLiteral("error"), QStringLiteral("服务不可用"));
        snapCovePrintJson(root);
        return 1;
    }

    QString prewarmError;
    snapCoveCapture_->prewarm(&prewarmError);
    QThread::msleep(250);
    QCoreApplication::processEvents();

    SnapCoveCaptureOptions captureOptions;
    QString captureError;
    const QVector<SnapCoveCaptureFrame> frames =
        snapCoveCapture_->captureAll(captureOptions, &captureError);
    if (frames.isEmpty())
    {
        QJsonObject root;
        root.insert(QStringLiteral("ok"), false);
        root.insert(QStringLiteral("error"), captureError);
        snapCovePrintJson(root);
        return 1;
    }

    const SnapCoveCaptureFrame& frame = frames.first();
    const QRect screenPx = frame.screen.geometryPx;
    const QSize selectionSize(std::min(480, screenPx.width() / 2),
                              std::min(420, screenPx.height() / 2));
    const QRect selection(QPoint(screenPx.center().x() - selectionSize.width() / 2,
                                 screenPx.center().y() - selectionSize.height() / 2),
                          selectionSize);

    constexpr int captureRounds = 3;
    int captureFailures = 0;
    QImage reference;
    for (int round = 0; round < captureRounds; ++round)
    {
        QString roundError;
        const QVector<SnapCoveCaptureFrame> roundFrames =
            snapCoveCapture_->captureAll(captureOptions, &roundError);
        if (roundFrames.isEmpty())
        {
            ++captureFailures;
            continue;
        }
        const SnapCoveCaptureFrame& current = roundFrames.first();
        const QRect local = selection.translated(-current.screen.geometryPx.topLeft())
                                .intersected(QRect(QPoint(0, 0), current.screen.geometryPx.size()));
        if (local.isEmpty() || current.image.isNull())
        {
            ++captureFailures;
            continue;
        }
        const QImage cropped = current.image.copy(local);
        if (cropped.isNull() || cropped.size() != selectionSize)
        {
            ++captureFailures;
            continue;
        }
        if (reference.isNull())
        {
            reference = cropped;
        }
    }

    if (reference.isNull())
    {
        QJsonObject root;
        root.insert(QStringLiteral("ok"), false);
        root.insert(QStringLiteral("error"), QStringLiteral("真实采集全部失败"));
        snapCovePrintJson(root);
        return 1;
    }

    constexpr int step = 120;
    const int viewHeight = reference.height();
    const int pageHeight = viewHeight + step * 8;
    const int pageWidth = reference.width();
    QImage page(pageWidth, pageHeight, QImage::Format_ARGB32_Premultiplied);
    {
        for (int y = 0; y < pageHeight; ++y)
        {
            auto* target = reinterpret_cast<QRgb*>(page.scanLine(y));
            for (int x = 0; x < pageWidth; ++x)
            {
                const int r = (x * 7 + y * 11) % 251;
                const int g = (x * 13 + y * 3) % 241;
                const int b = (x * 5 + y * 17) % 239;
                target[x] = qRgb(r + 2, g + 2, b + 2);
            }
        }
    }

    SnapCoveLongShotStitcher stitcher;
    stitcher.reset(30000);
    QString stitchError;
    if (!stitcher.setFirstFrame(page.copy(0, 0, page.width(), viewHeight), &stitchError))
    {
        QJsonObject root;
        root.insert(QStringLiteral("ok"), false);
        root.insert(QStringLiteral("error"), stitchError);
        snapCovePrintJson(root);
        return 1;
    }

    int appended = 0;
    int failed = 0;
    int limitReached = 0;
    int top = 0;
    QElapsedTimer stitchTimer;
    stitchTimer.start();
    while (top + viewHeight + step <= pageHeight)
    {
        top += step;
        const SnapCoveLongShotAppendResult result =
            stitcher.appendFrame(page.copy(0, top, page.width(), viewHeight));
        switch (result.status)
        {
        case SnapCoveLongShotAppendResult::Status::Appended:
            ++appended;
            break;
        case SnapCoveLongShotAppendResult::Status::LimitReached:
            ++limitReached;
            break;
        case SnapCoveLongShotAppendResult::Status::MatchFailed:
            ++failed;
            if (failed == 1)
            {
                SNAPCOVE_LOG_WARN(logcategory::Capture,
                                  QStringLiteral("长截图自检拼接失败: 第 %1 帧 disp=%2 %3")
                                      .arg(appended + failed)
                                      .arg(result.displacement)
                                      .arg(result.detail));
            }
            break;
        case SnapCoveLongShotAppendResult::Status::NoChange:
        case SnapCoveLongShotAppendResult::Status::NoNewContent:
            break;
        }
    }

    const QImage stitched = stitcher.image(&stitchError);
    int mismatchedRows = -1;
    if (!stitched.isNull() && stitched.height() == stitcher.height())
    {
        mismatchedRows = 0;
        const QImage expected = page.copy(0, 0, page.width(), stitcher.height());
        for (int y = 0; y < expected.height(); ++y)
        {
            if (memcmp(stitched.constScanLine(y), expected.constScanLine(y),
                       size_t(expected.width() * 4)) != 0)
            {
                ++mismatchedRows;
            }
        }
    }

    const QString outDir = snapCoveArgumentValue(
        arguments, QStringLiteral("--out"),
        QDir(QDir::tempPath()).filePath(QStringLiteral("SnapCove-longshot-selftest")));
    QDir().mkpath(outDir);
    QString savedFile;
    if (!stitched.isNull())
    {
        savedFile = QDir(outDir).filePath(QStringLiteral("longshot-selftest.png"));
        stitched.save(savedFile, "PNG");
    }

    const bool ok = failed == 0 && mismatchedRows == 0 && appended > 0;

    QJsonObject root;
    root.insert(QStringLiteral("ok"), ok);
    root.insert(QStringLiteral("backend"), frame.backendId);
    root.insert(QStringLiteral("screen"), frame.screen.name);
    root.insert(QStringLiteral("captureRounds"), captureRounds);
    root.insert(QStringLiteral("captureFailures"), captureFailures);
    root.insert(QStringLiteral("selectionWidth"), selectionSize.width());
    root.insert(QStringLiteral("selectionHeight"), selectionSize.height());
    root.insert(QStringLiteral("appendedFrames"), appended);
    root.insert(QStringLiteral("failedFrames"), failed);
    root.insert(QStringLiteral("limitReachedFrames"), limitReached);
    root.insert(QStringLiteral("stitchedWidth"), stitched.width());
    root.insert(QStringLiteral("stitchedHeight"), stitched.height());
    root.insert(QStringLiteral("mismatchedRows"), mismatchedRows);
    root.insert(QStringLiteral("stitchElapsedMs"), double(stitchTimer.elapsed()));
    root.insert(QStringLiteral("output"), savedFile);
    if (!ok)
    {
        root.insert(QStringLiteral("error"), failed > 0
                                                 ? QStringLiteral("存在拼接失败的帧")
                                                 : QStringLiteral("拼接结果与原始页面不一致"));
    }
    snapCovePrintJson(root);

    SNAPCOVE_LOG_INFO(logcategory::Capture,
                      QStringLiteral("长截图自检: ok=%1 后端=%2 追加=%3 失败=%4 错位行=%5")
                          .arg(ok)
                          .arg(frame.backendId)
                          .arg(appended)
                          .arg(failed)
                          .arg(mismatchedRows));
    return ok ? 0 : 1;
}

#if defined(Q_OS_WIN)
namespace
{

bool snapCoveE2eReadTargetTop(quintptr windowHandle, int* top, int* maxTop)
{
    HWND window = reinterpret_cast<HWND>(windowHandle);
    wchar_t text[256] = {};
    if (!GetWindowTextW(window, text, 256))
    {
        return false;
    }
    const QRegularExpression pattern(QStringLiteral("top=(-?\\d+) max=(-?\\d+)"));
    const QRegularExpressionMatch match = pattern.match(QString::fromWCharArray(text));
    if (!match.hasMatch())
    {
        return false;
    }
    if (top)
    {
        *top = match.captured(1).toInt();
    }
    if (maxTop)
    {
        *maxTop = match.captured(2).toInt();
    }
    return true;
}

quintptr snapCoveE2eFindTargetWindow()
{
    return reinterpret_cast<quintptr>(FindWindowW(L"SnapCoveLongShotTargetWnd", nullptr));
}

void snapCoveE2eCloseTarget(quintptr target)
{
    if (target)
    {
        PostMessageW(reinterpret_cast<HWND>(target), WM_CLOSE, 0, 0);
    }
}

QRect snapCoveE2eTargetClientRect(quintptr target)
{
    RECT clientRect{};
    GetClientRect(reinterpret_cast<HWND>(target), &clientRect);
    POINT topLeft{0, 0};
    ClientToScreen(reinterpret_cast<HWND>(target), &topLeft);
    return QRect(QPoint(topLeft.x, topLeft.y), QSize(clientRect.right, clientRect.bottom));
}

void snapCoveE2eActivateTarget(quintptr target)
{
    if (GetForegroundWindow() != reinterpret_cast<HWND>(target))
    {
        SetForegroundWindow(reinterpret_cast<HWND>(target));
    }
}

quintptr snapCoveE2eForegroundWindow()
{
    return reinterpret_cast<quintptr>(GetForegroundWindow());
}

bool snapCoveE2eTargetAlive(quintptr target)
{
    return target && IsWindow(reinterpret_cast<HWND>(target));
}

void snapCoveCloseStaleTargetWindows()
{
    for (int attempt = 0; attempt < 12; ++attempt)
    {
        const quintptr window = snapCoveE2eFindTargetWindow();
        if (!window)
        {
            break;
        }
        DWORD processId = 0;
        GetWindowThreadProcessId(reinterpret_cast<HWND>(window), &processId);
        snapCoveE2eCloseTarget(window);
        QThread::msleep(120);
        if (snapCoveE2eTargetAlive(window))
        {
            HANDLE process = OpenProcess(PROCESS_TERMINATE, FALSE, processId);
            if (process)
            {
                TerminateProcess(process, 0);
                CloseHandle(process);
            }
        }
    }
    for (int attempt = 0; attempt < 20; ++attempt)
    {
        if (!snapCoveE2eFindTargetWindow())
        {
            return;
        }
        QThread::msleep(100);
    }
}

}
#elif defined(Q_OS_LINUX)
namespace
{

bool snapCoveE2eReadTargetTop(quintptr target, int* top, int* maxTop)
{
    const QString title = x11::windowTitle(target);
    const QRegularExpression pattern(QStringLiteral("top=(-?\\d+) max=(-?\\d+)"));
    const QRegularExpressionMatch match = pattern.match(title);
    if (!match.hasMatch())
    {
        return false;
    }
    if (top)
    {
        *top = match.captured(1).toInt();
    }
    if (maxTop)
    {
        *maxTop = match.captured(2).toInt();
    }
    return true;
}

quintptr snapCoveE2eFindTargetWindow()
{
    const QVector<quintptr> windows = x11::topLevelWindows(true);
    for (quintptr window : windows)
    {
        if (x11::windowTitle(window).startsWith(QStringLiteral("SnapCoveLongShotTarget")) &&
            x11::isMapped(window))
        {
            return window;
        }
    }
    return 0;
}

void snapCoveE2eCloseTarget(quintptr target)
{
    if (target && x11::isMapped(target))
    {
        x11::closeWindow(target);
        x11::flush();
    }
}

QRect snapCoveE2eTargetClientRect(quintptr target)
{
    return x11::clientRect(target);
}

void snapCoveE2eActivateTarget(quintptr target)
{
    x11::activateWindow(target);
}

quintptr snapCoveE2eForegroundWindow()
{
    return x11::activeWindow();
}

bool snapCoveE2eTargetAlive(quintptr target)
{
    return target && x11::isMapped(target) && !x11::windowTitle(target).isEmpty();
}

void snapCoveCloseStaleTargetWindows()
{
    for (int attempt = 0; attempt < 12; ++attempt)
    {
        const quintptr window = snapCoveE2eFindTargetWindow();
        if (!window)
        {
            break;
        }
        const QString title = x11::windowTitle(window);
        const quint32 processId = x11::windowProcessId(window);
        snapCoveE2eCloseTarget(window);
        QThread::msleep(120);
        if (snapCoveE2eTargetAlive(window))
        {
            if (processId > 1)
            {
                ::kill(pid_t(processId), SIGTERM);
            }
            else
            {
                SNAPCOVE_LOG_WARN(logcategory::Capture,
                                  QStringLiteral("无法结束残留滚动目标窗口: %1").arg(title));
            }
        }
    }
    for (int attempt = 0; attempt < 20; ++attempt)
    {
        if (!snapCoveE2eFindTargetWindow())
        {
            return;
        }
        QThread::msleep(100);
    }
}

}
#endif

namespace
{

QWidget* snapCoveFindLongShotBar()
{
    const QWidgetList topLevels = QApplication::topLevelWidgets();
    for (QWidget* widget : topLevels)
    {
        if (widget->metaObject()->className() == QStringLiteral("snapcove::SnapCoveLongShotBar"))
        {
            return widget;
        }
    }
    return nullptr;
}

bool snapCoveWidgetVisibleOnScreen(QWidget* widget)
{
    if (!widget || !widget->isVisible())
    {
        return false;
    }
#if defined(Q_OS_WIN)
    const HWND hwnd = reinterpret_cast<HWND>(widget->winId());
    if (!hwnd || !IsWindowVisible(hwnd))
    {
        return false;
    }
    RECT rect{};
    if (!GetWindowRect(hwnd, &rect) || rect.right - rect.left < 2 || rect.bottom - rect.top < 2)
    {
        return false;
    }
    const HMONITOR monitor = MonitorFromWindow(hwnd, MONITOR_DEFAULTTONEAREST);
    MONITORINFO info{};
    info.cbSize = sizeof(info);
    if (!GetMonitorInfoW(monitor, &info))
    {
        return false;
    }
    RECT visible{};
    if (!IntersectRect(&visible, &rect, &info.rcWork))
    {
        return false;
    }
    POINT point{(rect.left + rect.right) / 2, (rect.top + rect.bottom) / 2};
    const HWND hit = WindowFromPoint(point);
    return hit && GetAncestor(hit, GA_ROOT) == hwnd;
#elif defined(Q_OS_LINUX)
    const quintptr handle = widget->winId();
    if (!handle)
    {
        return false;
    }
    const QRect frame = snapcove::x11::frameRect(handle);
    if (!snapcove::x11::isMapped(handle) || frame.width() < 2 || frame.height() < 2)
    {
        return false;
    }
    const quintptr hit = snapcove::x11::windowAt(frame.center(), true, false);
    return hit != 0 &&
           snapcove::x11::topLevelAncestor(hit) == snapcove::x11::topLevelAncestor(handle);
#else
    return true;
#endif
}

bool snapCoveWidgetProbeClickable(QWidget* window, QWidget* probe)
{
    if (!window || !probe || !window->isVisible() || !probe->isVisible())
    {
        return false;
    }
#if defined(Q_OS_WIN)
    const HWND windowHandle = reinterpret_cast<HWND>(window->winId());
    const HWND probeHandle = reinterpret_cast<HWND>(probe->winId());
    if (!windowHandle || !probeHandle)
    {
        return false;
    }
    RECT probeRect{};
    if (!GetWindowRect(probeHandle, &probeRect) || probeRect.right - probeRect.left < 2 ||
        probeRect.bottom - probeRect.top < 2)
    {
        return false;
    }
    const POINT point{(probeRect.left + probeRect.right) / 2,
                      (probeRect.top + probeRect.bottom) / 2};
    const HWND hit = WindowFromPoint(point);
    return hit && GetAncestor(hit, GA_ROOT) == GetAncestor(windowHandle, GA_ROOT);
#elif defined(Q_OS_LINUX)
    Q_UNUSED(window)
    const QPoint dipPoint = probe->mapToGlobal(probe->rect().center());
    QScreen* screen = QGuiApplication::screenAt(dipPoint);
    const qreal dpr = screen ? screen->devicePixelRatio() : 1.0;
    const QPoint physical(int(dipPoint.x() * dpr), int(dipPoint.y() * dpr));
    const quintptr hit = snapcove::x11::windowAt(physical, true, true);
    const quintptr probeHandle = probe->winId();
    return hit != 0 && probeHandle != 0 &&
           snapcove::x11::topLevelAncestor(hit) == snapcove::x11::topLevelAncestor(probeHandle);
#else
    Q_UNUSED(window)
    Q_UNUSED(probe)
    return true;
#endif
}

}

int SnapCoveApplication::snapCoveCliOcrSelftest(const QStringList& arguments)
{
    const QString imagePath = snapCoveArgumentValue(arguments, QStringLiteral("--ocr-selftest"));
    QImage image;
    if (!imagePath.isEmpty() && !imagePath.startsWith(QLatin1Char('-')))
    {
        image = QImage(imagePath);
    }
    if (image.isNull())
    {
        image = QImage(760, 220, QImage::Format_RGB32);
        image.fill(Qt::white);
        QPainter painter(&image);
        painter.setRenderHint(QPainter::Antialiasing, true);
        QFont font(QStringLiteral("Arial"));
        font.setPixelSize(58);
        font.setBold(true);
        painter.setFont(font);
        painter.setPen(Qt::black);
        painter.drawText(image.rect().adjusted(30, 30, -30, -30), Qt::AlignLeft | Qt::AlignTop,
                         QStringLiteral("SnapCove OCR 2026"));
    }

    snapcove::SnapCoveOcrEngineSettings settings;
    settings.modelDirectory = snapcove::snapCoveOcrDefaultModelDirectory();
    settings.detLimitSideLen = 2000;
    settings.minConfidence = 0.3F;

    snapcove::SnapCoveOcrEngine engine;
    QString error;
    QElapsedTimer timer;
    timer.start();
    const bool loaded = engine.load(settings, &error);
    const qint64 loadMs = timer.elapsed();

    QJsonObject root;
    root.insert(QStringLiteral("ok"), false);
    root.insert(QStringLiteral("modelDir"), settings.modelDirectory);
    root.insert(QStringLiteral("loadMs"), double(loadMs));
    if (!loaded)
    {
        root.insert(QStringLiteral("error"), error);
        snapCovePrintJson(root);
        return 1;
    }
    root.insert(QStringLiteral("backend"), engine.backendName());
    root.insert(QStringLiteral("backendNote"), engine.backendNote());
    root.insert(QStringLiteral("gpuActive"), engine.gpuActive());

    timer.restart();
    const snapcove::SnapCoveOcrResult result = engine.recognize(image, &error);
    root.insert(QStringLiteral("runMs"), double(timer.elapsed()));
    root.insert(QStringLiteral("imageWidth"), image.width());
    root.insert(QStringLiteral("imageHeight"), image.height());
    if (!error.isEmpty())
    {
        root.insert(QStringLiteral("error"), error);
        snapCovePrintJson(root);
        return 1;
    }

    QJsonArray lines;
    for (const snapcove::SnapCoveOcrLine& line : result.lines)
    {
        QJsonObject lineObject;
        lineObject.insert(QStringLiteral("text"), line.text);
        lineObject.insert(QStringLiteral("confidence"), double(line.confidence));
        lineObject.insert(QStringLiteral("x"), line.box.x());
        lineObject.insert(QStringLiteral("y"), line.box.y());
        lineObject.insert(QStringLiteral("width"), line.box.width());
        lineObject.insert(QStringLiteral("height"), line.box.height());
        lineObject.insert(QStringLiteral("chars"), line.chars.size());
        lines.append(lineObject);
    }
    root.insert(QStringLiteral("lines"), lines);
    root.insert(QStringLiteral("text"), result.fullText());
    root.insert(QStringLiteral("ok"), !result.isEmpty());
    snapCovePrintJson(root);
    return result.isEmpty() ? 1 : 0;
}

int SnapCoveApplication::snapCoveCliLongShotE2eSelftest(const QStringList& arguments)
{
#if !defined(Q_OS_WIN) && !defined(Q_OS_LINUX)
    Q_UNUSED(arguments)
    SnapCoveConsole::writeStderr(QStringLiteral("长截图 e2e 自检仅支持 Windows 与 Linux/X11\n"));
    return 1;
#else
    if (!snapCoveLongShot_)
    {
        QJsonObject root;
        root.insert(QStringLiteral("ok"), false);
        root.insert(QStringLiteral("error"), QStringLiteral("长截图服务不可用"));
        snapCovePrintJson(root);
        return 1;
    }

    const QString outDir = snapCoveArgumentValue(
        arguments, QStringLiteral("--out"),
        QDir(QDir::tempPath()).filePath(QStringLiteral("SnapCove-longshot-e2e")));
    QDir().mkpath(outDir);

    const QString helperPath = QCoreApplication::applicationDirPath() +
                               QStringLiteral("/SnapCoveLongShotTarget")
#if defined(Q_OS_WIN)
                               + QStringLiteral(".exe")
#endif
        ;
    if (!QFileInfo::exists(helperPath))
    {
        QJsonObject root;
        root.insert(QStringLiteral("ok"), false);
        root.insert(QStringLiteral("error"),
                    QStringLiteral("找不到滚动目标程序: %1").arg(helperPath));
        snapCovePrintJson(root);
        return 1;
    }

    QElapsedTimer totalClock;
    totalClock.start();
    bool allOk = true;

    const QVector<QPair<QString, bool>> scenarios = {
        {QStringLiteral("down"), false},
        {QStringLiteral("up"), true},
        {QStringLiteral("manual-down"), false},
    };
    const int repeatCount = std::clamp(
        snapCoveArgumentValue(arguments, QStringLiteral("--repeat"), QStringLiteral("1")).toInt(),
        1, 10);
    QVector<QPair<QString, bool>> runScenarios;
    runScenarios.reserve(scenarios.size() * repeatCount);
    for (int round = 0; round < repeatCount; ++round)
    {
        for (const auto& scenario : scenarios)
        {
            runScenarios.append({repeatCount > 1
                                     ? scenario.first + QStringLiteral("-r%1").arg(round + 1)
                                     : scenario.first,
                                 scenario.second});
        }
    }
    QJsonObject scenarioResults;

    snapCoveCloseStaleTargetWindows();
    for (const auto& scenario : runScenarios)
    {
        const QString& name = scenario.first;
        const bool upward = scenario.second;
        const bool manual = name.startsWith(QStringLiteral("manual"));
        QJsonObject report;
        QElapsedTimer clock;
        clock.start();

        const QString rawPath = QDir(outDir).filePath(name + QStringLiteral("-page.raw"));
        const QString pngPath = QDir(outDir).filePath(name + QStringLiteral("-stitched.png"));
        QFile::remove(rawPath);
        QFile::remove(pngPath);

        QStringList helperArgs{QStringLiteral("--page-out"), rawPath,
                               QStringLiteral("--rows"),     QStringLiteral("3000"),
                               QStringLiteral("--x"),        QStringLiteral("100"),
                               QStringLiteral("--y"),        QStringLiteral("100")};
        if (upward)
        {
            helperArgs << QStringLiteral("--start-bottom");
        }
        if (!QProcess::startDetached(helperPath, helperArgs))
        {
            report.insert(QStringLiteral("ok"), false);
            report.insert(QStringLiteral("error"), QStringLiteral("无法启动滚动目标程序"));
            scenarioResults.insert(name, report);
            allOk = false;
            continue;
        }

        quintptr target = 0;
        for (int i = 0; i < 100 && !target; ++i)
        {
            target = snapCoveE2eFindTargetWindow();
            if (!target)
            {
                QThread::msleep(100);
            }
        }
        if (!target)
        {
            report.insert(QStringLiteral("ok"), false);
            report.insert(QStringLiteral("error"), QStringLiteral("目标窗口未出现"));
            scenarioResults.insert(name, report);
            allOk = false;
            continue;
        }

        bool pageLoaded = false;
        QImage page;
        for (int i = 0; i < 100 && !pageLoaded; ++i)
        {
            QFile rawFile(rawPath);
            if (rawFile.exists() && rawFile.open(QIODevice::ReadOnly))
            {
                const QByteArray raw = rawFile.readAll();
                rawFile.close();
                if (raw.size() > 16 && qstrncmp(raw.constData(), "SCLT", 4) == 0)
                {
                    qint32 width = 0;
                    qint32 rows = 0;
                    qint32 stride = 0;
                    memcpy(&width, raw.constData() + 4, 4);
                    memcpy(&rows, raw.constData() + 8, 4);
                    memcpy(&stride, raw.constData() + 12, 4);
                    constexpr qint32 snapCoveMaxRawDimension = 100000;
                    if (width > 0 && width <= snapCoveMaxRawDimension && rows > 0 &&
                        rows <= snapCoveMaxRawDimension && stride >= qint64(width) * 4 &&
                        stride <= qint64(width) * 4 + 65536 &&
                        raw.size() >= 16 + qint64(rows) * stride)
                    {
                        page = QImage(width, rows, QImage::Format_RGB32);
                        for (int y = 0; y < rows && !page.isNull(); ++y)
                        {
                            memcpy(page.scanLine(y), raw.constData() + 16 + qint64(y) * stride,
                                   size_t(qint64(width) * 4));
                        }
                        pageLoaded = !page.isNull();
                    }
                }
            }
            if (!pageLoaded)
            {
                QThread::msleep(100);
            }
        }
        if (!pageLoaded)
        {
            snapCoveE2eCloseTarget(target);
            report.insert(QStringLiteral("ok"), false);
            report.insert(QStringLiteral("error"), QStringLiteral("页面 ground truth 未写出"));
            scenarioResults.insert(name, report);
            allOk = false;
            continue;
        }

        const QRect selection = snapCoveE2eTargetClientRect(target);
        const int viewportHeight = selection.height();

        if (snapCovePlatform_)
        {
            snapCovePlatform_->ensureWindowForeground(target);
        }
        snapCoveE2eActivateTarget(target);
        SNAPCOVE_LOG_INFO(logcategory::Capture,
                          QStringLiteral("长截图 e2e 目标前台化: target=%1 foreground=%2")
                              .arg(target)
                              .arg(snapCoveE2eForegroundWindow()));

        QThread::msleep(600);

        SnapCoveLongShotRequest request;
        request.selectionPhysical = selection;
        const qreal screenDpr = QGuiApplication::primaryScreen()->devicePixelRatio();
        request.selectionDip = screenDpr > 0.0 ? QRect(qRound(selection.x() / screenDpr),
                                                       qRound(selection.y() / screenDpr),
                                                       qRound(selection.width() / screenDpr),
                                                       qRound(selection.height() / screenDpr))
                                               : selection;
        request.screenDpr = screenDpr;
        request.autoScroll = !manual;
        request.autoDirection = upward ? -1 : 1;
        request.scrollStepDip = 120;
        request.maxHeight = 60000;

        SnapCoveLongShotResult result;
        bool finished = false;
        bool timedOut = false;
        bool uiBarVisible = false;
        QString beginError;
        QEventLoop loop;
        QTimer pollTimer;
        QTimer stopDelayTimer;
        QTimer timeoutTimer;
        QTimer manualScrollTimer;

        if (!snapCoveLongShot_->begin(
                request,
                [&](const SnapCoveLongShotResult& r)
                {
                    result = r;
                    finished = true;
                    QTimer::singleShot(0, &loop, &QEventLoop::quit);
                },
                &beginError))
        {
            snapCoveE2eCloseTarget(target);
            report.insert(QStringLiteral("ok"), false);
            report.insert(QStringLiteral("error"), beginError);
            scenarioResults.insert(name, report);
            allOk = false;
            continue;
        }

        for (int attempt = 0; attempt < 12 && !uiBarVisible; ++attempt)
        {
            QCoreApplication::processEvents(QEventLoop::AllEvents, 40);
            QThread::msleep(40);
            uiBarVisible = snapCoveWidgetVisibleOnScreen(snapCoveFindLongShotBar());
        }
        if (!uiBarVisible)
        {
            allOk = false;
            SNAPCOVE_LOG_WARN(logcategory::Capture,
                              QStringLiteral("长截图 e2e: 工具条不可见或不可点击"));
        }

        const int expectedEndTop = upward ? 0 : page.height() - viewportHeight;
        bool reachedEnd = false;
        pollTimer.setInterval(400);
        manualScrollTimer.setInterval(160);
        if (manual)
        {
            QObject::connect(&manualScrollTimer, &QTimer::timeout, &loop,
                             [&]
                             {
#if defined(Q_OS_LINUX)
                                 x11::warpCursor(selection.center());
                                 x11::sendWheelAt(selection.center(), -1, false, nullptr);
                                 if (snapCoveLongShot_)
                                 {
                                     snapCoveLongShot_->simulateManualWheel(-120,
                                                                            selection.center());
                                 }
#else
                                 SetCursorPos(selection.center().x(), selection.center().y());
                                 mouse_event(MOUSEEVENTF_WHEEL, 0, 0, DWORD(-WHEEL_DELTA), 0);
#endif
                             });
            manualScrollTimer.start();
        }
        stopDelayTimer.setSingleShot(true);
        timeoutTimer.setSingleShot(true);
        timeoutTimer.start(120000);
        QObject::connect(&timeoutTimer, &QTimer::timeout, &loop,
                         [&]
                         {
                             timedOut = true;
                             loop.quit();
                         });
        QObject::connect(&pollTimer, &QTimer::timeout, &pollTimer,
                         [&]
                         {
                             int top = -1;
                             int maxSeen = -1;
                             if (snapCoveE2eReadTargetTop(target, &top, &maxSeen) &&
                                 top == expectedEndTop)
                             {
                                 reachedEnd = true;
                                 pollTimer.stop();
                                 manualScrollTimer.stop();
                                 stopDelayTimer.start(4500);
                             }
                         });
        QObject::connect(&stopDelayTimer, &QTimer::timeout, &stopDelayTimer, [&]
                         { snapCoveLongShot_->finishWithAction(SnapCoveLongShotAction::Copy); });
        pollTimer.start();
        loop.exec();

        pollTimer.stop();
        manualScrollTimer.stop();
        stopDelayTimer.stop();
        timeoutTimer.stop();
        if (snapCoveLongShot_->isActive())
        {
            snapCoveLongShot_->finishWithAction(SnapCoveLongShotAction::Cancel);
            QEventLoop drainLoop;
            QTimer::singleShot(300, &drainLoop, &QEventLoop::quit);
            drainLoop.exec();
        }
        int finalTop = -1;
        int finalMax = -1;
        snapCoveE2eReadTargetTop(target, &finalTop, &finalMax);
        snapCoveE2eCloseTarget(target);

        if (timedOut || !finished)
        {
            report.insert(QStringLiteral("ok"), false);
            report.insert(QStringLiteral("error"), timedOut ? QStringLiteral("自检超时（120s）")
                                                            : QStringLiteral("长截图未正常结束"));
            report.insert(QStringLiteral("finished"), finished);
            report.insert(QStringLiteral("reachedEnd"), reachedEnd);
            report.insert(QStringLiteral("finalTop"), finalTop);
            report.insert(QStringLiteral("finalMax"), finalMax);
            report.insert(QStringLiteral("uiBarVisible"), uiBarVisible);
            report.insert(QStringLiteral("targetHwnd"), qint64(qintptr(target)));
            scenarioResults.insert(name, report);
            allOk = false;
            continue;
        }

        QString exportError;
        const bool saved = result.exportToFile && result.exportToFile(pngPath, &exportError);
        QImageReader reader(pngPath);
        const QImage stitched = reader.read();

        int mismatchedRows = -1;
        if (!saved)
        {
            report.insert(QStringLiteral("exportError"), exportError);
        }
        else if (stitched.height() != page.height() || stitched.width() > page.width())
        {
            mismatchedRows = -2;
        }
        else
        {
            const QImage expectedPage = page.copy(0, 0, stitched.width(), page.height())
                                            .convertToFormat(QImage::Format_RGB32);
            const QImage actualPage = stitched.convertToFormat(QImage::Format_RGB32);
            mismatchedRows = 0;
            constexpr double rowMeanTolerance = 8.0;
            for (int y = 0; y < expectedPage.height(); ++y)
            {
                const auto* expected = reinterpret_cast<const QRgb*>(expectedPage.constScanLine(y));
                const auto* actual = reinterpret_cast<const QRgb*>(actualPage.constScanLine(y));
                qint64 diff = 0;
                for (int x = 0; x < expectedPage.width(); ++x)
                {
                    diff += qAbs(qRed(expected[x]) - qRed(actual[x])) +
                            qAbs(qGreen(expected[x]) - qGreen(actual[x])) +
                            qAbs(qBlue(expected[x]) - qBlue(actual[x]));
                }
                const double mean =
                    expectedPage.width() > 0 ? double(diff) / (3.0 * expectedPage.width()) : 0.0;
                if (mean > rowMeanTolerance)
                {
                    ++mismatchedRows;
                }
            }
        }

        const bool scenarioOk = saved && mismatchedRows == 0 && result.frameCount >= 10 &&
                                stitched.height() == page.height() && uiBarVisible;
        report.insert(QStringLiteral("ok"), scenarioOk);
        report.insert(QStringLiteral("direction"),
                      upward ? QStringLiteral("up") : QStringLiteral("down"));
        report.insert(QStringLiteral("frames"), result.frameCount);
        report.insert(QStringLiteral("stitchedWidth"), stitched.width());
        report.insert(QStringLiteral("stitchedHeight"), stitched.height());
        report.insert(QStringLiteral("expectedHeight"), page.height());
        report.insert(QStringLiteral("mismatchedRows"), mismatchedRows);
        report.insert(QStringLiteral("finalTop"), finalTop);
        report.insert(QStringLiteral("finalMax"), finalMax);
        report.insert(QStringLiteral("uiBarVisible"), uiBarVisible);
        report.insert(QStringLiteral("targetHwnd"), qint64(qintptr(target)));
        report.insert(QStringLiteral("saved"), saved);
        report.insert(QStringLiteral("action"), int(result.action));
        if (!result.error.isEmpty())
        {
            report.insert(QStringLiteral("resultError"), result.error);
        }
        report.insert(QStringLiteral("elapsedMs"), double(clock.elapsed()));
        scenarioResults.insert(name, report);
        if (!scenarioOk)
        {
            allOk = false;
        }

        for (int i = 0; i < 50 && snapCoveE2eTargetAlive(target); ++i)
        {
            QThread::msleep(100);
        }
    }

    QJsonObject root;
    root.insert(QStringLiteral("ok"), allOk);
    root.insert(QStringLiteral("repeat"), repeatCount);
    root.insert(QStringLiteral("scenarios"), scenarioResults);
    root.insert(QStringLiteral("elapsedMs"), double(totalClock.elapsed()));
    snapCovePrintJson(root);
    SNAPCOVE_LOG_INFO(
        logcategory::Capture,
        QStringLiteral("长截图 e2e 自检: ok=%1 用时=%2ms").arg(allOk).arg(totalClock.elapsed()));
    return allOk ? 0 : 1;
#endif
}

int SnapCoveApplication::snapCoveCliInlineEditSelftest(const QStringList& arguments)
{
    Q_UNUSED(arguments)
    if (!snapCoveCapture_ || !snapCoveOverlay_ || !snapCoveEditor_ || !snapCovePlatform_)
    {
        QJsonObject root;
        root.insert(QStringLiteral("ok"), false);
        root.insert(QStringLiteral("error"), QStringLiteral("服务不可用"));
        snapCovePrintJson(root);
        return 1;
    }

    QString prewarmError;
    snapCoveCapture_->prewarm(&prewarmError);
    QThread::msleep(200);
    QCoreApplication::processEvents();

    SnapCoveCaptureOptions captureOptions;
    QString captureError;
    const QVector<SnapCoveCaptureFrame> frames =
        snapCoveCapture_->captureAll(captureOptions, &captureError);
    if (frames.isEmpty())
    {
        QJsonObject root;
        root.insert(QStringLiteral("ok"), false);
        root.insert(QStringLiteral("error"), captureError);
        snapCovePrintJson(root);
        return 1;
    }

    const QPoint cursor = snapCovePlatform_->cursorPositionPhysical();
    SnapCoveScreenInfo targetScreen;
    if (!snapCovePlatform_->screenAtPhysical(cursor, &targetScreen))
    {
        targetScreen = snapCovePlatform_->screens().isEmpty()
                           ? SnapCoveScreenInfo{}
                           : snapCovePlatform_->screens().first();
    }
    const QSize selectionSize(std::min(320, targetScreen.geometryPx.width() / 2),
                              std::min(200, targetScreen.geometryPx.height() / 2));
    const QRect selection(QPoint(targetScreen.geometryPx.center().x() - selectionSize.width() / 2,
                                 targetScreen.geometryPx.center().y() - selectionSize.height() / 2),
                          selectionSize);

    SnapCoveOverlayOptions options;
    options.showMagnifier = false;
    options.showCrosshair = false;
    options.showSizeInfo = true;
    options.hasInitialSelection = true;
    options.initialSelectionPhysical = selection;
    options.saveOnConfirm = false;
    options.editOnConfirm = true;
    options.confirmOnSelectionRelease = true;
    options.keepSelectionVisible = true;
    options.allowSelectionHistoryBrowse = false;

    QString overlayError;
    const bool began = snapCoveOverlay_->beginSelection(
        frames, options,
        [this, selection](const SnapCoveOverlayResult& result)
        {
            if (snapCoveCliCompleted_ || result.image.isNull() || result.selectionDip.isEmpty())
            {
                return;
            }
            SnapCoveEditorRequest request;
            request.image = result.image;
            request.sourceId = QStringLiteral("region");
            request.inlineMode = true;
            request.inlineGeometryDip = result.selectionDip;
            request.screenDpr = result.screenDpr;
            SnapCoveOverlayService* overlay = snapCoveOverlay_.get();
            snapCoveApplyLiveSelection(request, result, overlay);
            SnapCoveApplication* app = this;
            request.onClosed = [app, overlay]
            {
                if (app->snapCoveOverlay_.get() == overlay && overlay)
                {
                    overlay->dismissKeptOverlay();
                }
            };

            QString editorError;
            const bool opened = snapCoveEditor_->openEditor(request, &editorError);

            QJsonObject root;
            root.insert(QStringLiteral("ok"), opened);
            root.insert(QStringLiteral("editorOpened"), opened);
            root.insert(QStringLiteral("liveSelection"), result.liveSelectionSupported);
            root.insert(QStringLiteral("imageWidth"), result.image.width());
            root.insert(QStringLiteral("imageHeight"), result.image.height());
            root.insert(QStringLiteral("expectedWidth"), selection.width());
            root.insert(QStringLiteral("expectedHeight"), selection.height());
            root.insert(QStringLiteral("selection"), QStringLiteral("%1,%2 %3x%4")
                                                         .arg(result.selectionPhysical.x())
                                                         .arg(result.selectionPhysical.y())
                                                         .arg(result.selectionPhysical.width())
                                                         .arg(result.selectionPhysical.height()));
            root.insert(QStringLiteral("error"), editorError);
            snapCovePrintJson(root);

#if defined(Q_OS_WIN)
            QTimer::singleShot(
                180, this,
                [selection]
                {
                    QWidget* editor = nullptr;
                    HWND overlayHwnd = nullptr;
                    for (QWidget* widget : QApplication::topLevelWidgets())
                    {
                        if (widget->findChild<SnapCoveAnnotationView*>())
                        {
                            editor = widget;
                        }
                        if (widget->objectName() == QStringLiteral("snapCoveOverlayWindow"))
                        {
                            overlayHwnd = reinterpret_cast<HWND>(widget->winId());
                        }
                    }
                    if (!editor)
                    {
                        return;
                    }
                    POINT pt{selection.center().x(), selection.center().y()};
                    const HWND hit = WindowFromPoint(pt);
                    const HWND editorHwnd = reinterpret_cast<HWND>(editor->winId());
                    if (hit == editorHwnd)
                    {
                        SNAPCOVE_LOG_INFO(logcategory::Ui,
                                          QStringLiteral("内联自测: 画布命中编辑器"));
                    }
                    else
                    {
                        wchar_t cls[256] = {};
                        GetClassNameW(hit, cls, 256);
                        SNAPCOVE_LOG_WARN(
                            logcategory::Ui,
                            QStringLiteral("内联自测: 画布未命中编辑器 hit=%1 overlay=%2 class=%3")
                                .arg(reinterpret_cast<quintptr>(hit))
                                .arg(reinterpret_cast<quintptr>(overlayHwnd))
                                .arg(QString::fromWCharArray(cls)));
                    }
                });
#endif

            QTimer::singleShot(
                300, this,
                [this]
                {
                    SnapCoveAnnotationToolBar* toolBar = nullptr;
                    for (QWidget* widget : QApplication::topLevelWidgets())
                    {
                        if (auto* candidate = qobject_cast<SnapCoveAnnotationToolBar*>(widget))
                        {
                            toolBar = candidate;
                        }
                    }
                    if (!toolBar)
                    {
                        SNAPCOVE_LOG_WARN(logcategory::Ui,
                                          QStringLiteral("内联自测: 找不到内联工具栏"));
                        return;
                    }
                    for (QToolButton* button : toolBar->findChildren<QToolButton*>())
                    {
                        if (button->property("snapCoveToolId").toString() ==
                            QStringLiteral("snapcove.annotation.pen"))
                        {
                            button->click();
                            break;
                        }
                    }
                    toolBar->setStylePanelVisible(true);
                    SnapCoveAnnotationPropertyPanel* panel = toolBar->stylePanel();
                    QPushButton* colorButton =
                        panel ? panel->findChildren<QPushButton*>().value(0) : nullptr;
                    if (!colorButton)
                    {
                        SNAPCOVE_LOG_WARN(logcategory::Ui,
                                          QStringLiteral("内联自测: 找不到颜色按钮"));
                        return;
                    }
                    QTimer::singleShot(
                        500, this,
                        []
                        {
                            if (auto* dialog =
                                    qobject_cast<QDialog*>(QApplication::activeModalWidget()))
                            {
                                SNAPCOVE_LOG_INFO(logcategory::Ui,
                                                  QStringLiteral("内联自测: 关闭颜色对话框"));
                                dialog->accept();
                            }
                        });
                    colorButton->click();
                    SNAPCOVE_LOG_INFO(logcategory::Ui, QStringLiteral("内联自测: 颜色对话框返回"));

                    QWidget* editorWindow = nullptr;
                    SnapCoveAnnotationView* view = nullptr;
                    for (QWidget* widget : QApplication::topLevelWidgets())
                    {
                        if (auto* candidate = widget->findChild<SnapCoveAnnotationView*>())
                        {
                            editorWindow = widget;
                            view = candidate;
                            break;
                        }
                    }
                    if (!editorWindow || !view)
                    {
                        SNAPCOVE_LOG_WARN(logcategory::Ui,
                                          QStringLiteral("内联自测: 找不到标注视图"));
                        return;
                    }
                    for (QToolButton* button : toolBar->findChildren<QToolButton*>())
                    {
                        if (button->property("snapCoveToolId").toString() ==
                            QStringLiteral("snapcove.annotation.rect"))
                        {
                            button->click();
                            break;
                        }
                    }
                    QWidget* viewport = view->viewport();
                    const QPoint center = viewport->rect().center();
                    const QPoint startGlobal = viewport->mapToGlobal(center);
                    QMouseEvent press(QEvent::MouseButtonPress, QPointF(center),
                                      QPointF(startGlobal), Qt::LeftButton, Qt::LeftButton,
                                      Qt::NoModifier);
                    QApplication::sendEvent(viewport, &press);
                    QMouseEvent move(QEvent::MouseMove, QPointF(center + QPoint(50, 30)),
                                     QPointF(startGlobal + QPoint(50, 30)), Qt::NoButton,
                                     Qt::LeftButton, Qt::NoModifier);
                    QApplication::sendEvent(viewport, &move);
                    QMouseEvent release(QEvent::MouseButtonRelease,
                                        QPointF(center + QPoint(50, 30)),
                                        QPointF(startGlobal + QPoint(50, 30)), Qt::LeftButton,
                                        Qt::NoButton, Qt::NoModifier);
                    QApplication::sendEvent(viewport, &release);

                    QTimer::singleShot(
                        500, this,
                        []
                        {
                            if (auto* box =
                                    qobject_cast<QMessageBox*>(QApplication::activeModalWidget()))
                            {
                                SNAPCOVE_LOG_INFO(logcategory::Ui,
                                                  QStringLiteral("内联自测: 确认关闭未保存标注"));
                                if (QAbstractButton* yes = box->button(QMessageBox::Yes))
                                {
                                    yes->click();
                                }
                                else
                                {
                                    box->accept();
                                }
                            }
                            else if (auto* dialog =
                                         qobject_cast<QDialog*>(QApplication::activeModalWidget()))
                            {
                                dialog->accept();
                            }
                        });
                    editorWindow->close();
                    SNAPCOVE_LOG_INFO(logcategory::Ui, QStringLiteral("内联自测: 编辑器已关闭"));
                });

            QTimer::singleShot(2200, this,
                               [this]
                               {
                                   if (snapCoveEditor_)
                                   {
                                       snapCoveEditor_->closeAll();
                                   }
                                   snapCoveQuitWith(0);
                               });
        },
        &overlayError);

    if (!began)
    {
        QJsonObject root;
        root.insert(QStringLiteral("ok"), false);
        root.insert(QStringLiteral("error"), overlayError);
        snapCovePrintJson(root);
        return 1;
    }

    QTimer::singleShot(
        600, this,
        [this, selection]
        {
            const QPoint center = selection.center();
            QCursor::setPos(center);
            QCoreApplication::processEvents();
            for (QWidget* widget : QApplication::topLevelWidgets())
            {
                auto* overlayWindow = qobject_cast<SnapCoveOverlayWindow*>(widget);
                if (!overlayWindow)
                {
                    continue;
                }
                const QPoint local = overlayWindow->mapFromGlobal(center);
                if (!overlayWindow->isVisible() || !overlayWindow->rect().contains(local))
                {
                    continue;
                }
                QMouseEvent press(QEvent::MouseButtonPress, QPointF(local), QPointF(center),
                                  Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
                QApplication::sendEvent(overlayWindow, &press);
                QMouseEvent release(QEvent::MouseButtonRelease, QPointF(local), QPointF(center),
                                    Qt::LeftButton, Qt::NoButton, Qt::NoModifier);
                QApplication::sendEvent(overlayWindow, &release);
                return;
            }
        });

    QTimer::singleShot(8000, this,
                       [this]
                       {
                           if (snapCoveCliCompleted_)
                           {
                               return;
                           }
                           QJsonObject root;
                           root.insert(QStringLiteral("ok"), false);
                           root.insert(QStringLiteral("error"), QStringLiteral("内联标注自测超时"));
                           snapCovePrintJson(root);
                           snapCoveQuitWith(1);
                       });

    return snapCoveApplication_->exec();
}

int SnapCoveApplication::snapCoveCliHotkeySelftest()
{
    if (!snapCovePlatform_)
    {
        return 1;
    }

    auto triggered = std::make_shared<std::atomic_bool>(false);
    snapCovePlatform_->setGlobalShortcutHandler(
        [triggered](const QString& actionId)
        {
            if (actionId == QStringLiteral("snapcove.selftest.hotkey"))
            {
                triggered->store(true);
            }
        });

    QString registerError;
    const bool registered =
        snapCovePlatform_->registerGlobalShortcut(QStringLiteral("snapcove.selftest.hotkey"),
#if defined(Q_OS_LINUX)
                                                  QKeySequence(QStringLiteral("Ctrl+Shift+F9")),
#else
                                                  QKeySequence(QStringLiteral("Ctrl+Alt+F12")),
#endif
                                                  &registerError);
    if (!registered)
    {
        QJsonObject root;
        root.insert(QStringLiteral("ok"), false);
        root.insert(QStringLiteral("error"), registerError);
        snapCovePrintJson(root);
        return 1;
    }

    QString defaultHotkeyError;
    const bool defaultHotkeyFree = snapCovePlatform_->registerGlobalShortcut(
        QStringLiteral("snapcove.selftest.default"), QKeySequence(QStringLiteral("Ctrl+Alt+W")),
        &defaultHotkeyError);
    if (defaultHotkeyFree)
    {
        snapCovePlatform_->unregisterGlobalShortcut(QStringLiteral("snapcove.selftest.default"));
    }

    QTimer::singleShot(400, this, [] { snapCoveSendHotkeyChord(); });
    QTimer::singleShot(
        2500, this,
        [this, triggered, defaultHotkeyFree, defaultHotkeyError]
        {
            if (snapCoveCliCompleted_)
            {
                return;
            }
            const bool hotkeySeen = triggered->load();
            QJsonObject root;
            root.insert(QStringLiteral("ok"), hotkeySeen);
            root.insert(QStringLiteral("registered"), true);
            root.insert(QStringLiteral("triggered"), hotkeySeen);
            root.insert(QStringLiteral("defaultHotkeyCtrlAltWFree"), defaultHotkeyFree);
            root.insert(QStringLiteral("defaultHotkeyError"), defaultHotkeyError);
            snapCovePrintJson(root);
            snapCovePlatform_->unregisterGlobalShortcut(QStringLiteral("snapcove.selftest.hotkey"));
            snapCoveQuitWith(hotkeySeen ? 0 : 1);
        });

    return snapCoveApplication_->exec();
}

int SnapCoveApplication::snapCoveCliEditImage(const QStringList& arguments)
{
    const QString imagePath = snapCoveArgumentValue(arguments, QStringLiteral("--edit-image"));
    if (imagePath.isEmpty() || !snapCoveEditor_)
    {
        SnapCoveConsole::writeStderr(QStringLiteral("用法: SnapCove --edit-image <图片路径>\n"));
        return 2;
    }

    QString error;
    if (!snapCoveEditor_->openEditorForFile(imagePath, &error))
    {
        SnapCoveConsole::writeStderr(QStringLiteral("SnapCove 无法打开图片: %1\n").arg(error));
        return 1;
    }

    snapCoveApplication_->setQuitOnLastWindowClosed(true);
    return snapCoveApplication_->exec();
}

int SnapCoveApplication::snapCoveCliDiagnostics()
{
    QJsonObject extra;

    QJsonArray screens;
    for (const SnapCoveScreenInfo& screen : screenInfo())
    {
        QJsonObject object;
        object.insert(QStringLiteral("name"), screen.name);
        object.insert(QStringLiteral("primary"), screen.isPrimary);
        object.insert(QStringLiteral("dpr"), screen.dpr);
        object.insert(QStringLiteral("physical"), QStringLiteral("%1,%2 %3x%4")
                                                      .arg(screen.geometryPx.x())
                                                      .arg(screen.geometryPx.y())
                                                      .arg(screen.geometryPx.width())
                                                      .arg(screen.geometryPx.height()));
        screens.append(object);
    }
    extra.insert(QStringLiteral("screens"), screens);

    QJsonArray plugins;
    for (const SnapCovePluginInfo& info : pluginInfo())
    {
        QJsonObject object;
        object.insert(QStringLiteral("id"), info.id);
        object.insert(QStringLiteral("version"), info.version);
        object.insert(QStringLiteral("state"), SnapCovePluginHost::stateName(info.state));
        object.insert(QStringLiteral("static"), info.isStatic);
        object.insert(QStringLiteral("error"), info.error);
        plugins.append(object);
    }
    extra.insert(QStringLiteral("plugins"), plugins);
    extra.insert(QStringLiteral("historyCount"),
                 double(snapCoveHistory_ ? snapCoveHistory_->count() : 0));
    extra.insert(QStringLiteral("process"), snapCoveProcessMetrics());
    extra.insert(QStringLiteral("crashFiles"),
                 QJsonArray::fromStringList(SnapCoveCrashHandler::crashFiles()));

    snapCovePrintJson(SnapCoveDiagnostics::collect(QStringLiteral(SNAPCOVE_VERSION_STRING), extra));
    return 0;
}

int SnapCoveApplication::snapCoveCliSoakHistory(const QStringList& arguments)
{
    const int count = std::clamp(
        snapCoveArgumentValue(arguments, QStringLiteral("--count"), QStringLiteral("200")).toInt(),
        1, 5000);
    const int durationSeconds = std::clamp(
        snapCoveArgumentValue(arguments, QStringLiteral("--duration"), QStringLiteral("0")).toInt(),
        0, 24 * 60 * 60);
    const bool durationMode = durationSeconds > 0;

    QTemporaryDir directory;
    QJsonObject root;
    if (!directory.isValid())
    {
        root.insert(QStringLiteral("ok"), false);
        root.insert(QStringLiteral("error"), QStringLiteral("无法创建临时目录"));
        snapCovePrintJson(root);
        return 1;
    }

    SnapCoveHistoryService history;
    QString error;
    if (!history.initialize(directory.path(), &error))
    {
        root.insert(QStringLiteral("ok"), false);
        root.insert(QStringLiteral("error"), error);
        snapCovePrintJson(root);
        return 1;
    }
    history.setEnabled(true);
    history.setMaxEntries(durationMode ? 1000 : 0);

    const QJsonObject before = snapCoveProcessMetrics();
    QVector<qint64> elapsedValues;
    QStringList failures;
    int attempts = 0;
    QElapsedTimer soakTimer;
    soakTimer.start();

    while (durationMode || attempts < count)
    {
        if (durationMode && soakTimer.elapsed() >= qint64(durationSeconds) * 1000)
        {
            break;
        }
        QImage image(320, 200, QImage::Format_ARGB32_Premultiplied);
        image.fill(QColor(20 + (attempts * 7) % 200, 40, 90));
        QElapsedTimer timer;
        timer.start();
        QString addError;
        const qint64 id = history.addRecord(image, QStringLiteral("soak"), QString(), &addError);
        elapsedValues.append(timer.elapsed());
        if (id <= 0)
        {
            failures.append(QStringLiteral("#%1: %2").arg(attempts).arg(addError));
        }
        ++attempts;
        if (attempts % 25 == 0)
        {
            QCoreApplication::processEvents();
        }
    }

    const int recorded = history.count();
    const int expectedCount = durationMode ? std::min(attempts, history.maxEntries()) : count;
    if (recorded != expectedCount)
    {
        failures.append(QStringLiteral("记录数 %1 != %2").arg(recorded).arg(expectedCount));
    }

    QString queryError;
    const QVector<SnapCoveHistoryRecord> current = history.records(QString(), 1, 0, &queryError);
    const qint64 currentId = current.isEmpty() ? 0 : current.first().id;
    if (currentId <= 0)
    {
        failures.append(QStringLiteral("没有可用的历史记录: %1").arg(queryError));
    }

    QString updateError;
    const bool updated =
        currentId <= 0
            ? false
            : history.updateRecord(currentId, QImage(640, 400, QImage::Format_ARGB32_Premultiplied),
                                   QStringLiteral("{\"version\":1,\"items\":[]}"), &updateError);
    if (!updated)
    {
        failures.append(QStringLiteral("更新记录失败: %1").arg(updateError));
    }
    const bool annotationStored = currentId > 0 && !history.annotationJson(currentId).isEmpty();
    if (!annotationStored)
    {
        failures.append(QStringLiteral("标注 sidecar 未写入"));
    }

    if (currentId > 0 && !history.removeRecord(currentId, &error))
    {
        failures.append(QStringLiteral("删除记录失败: %1").arg(error));
    }
    if (history.count() != recorded - 1)
    {
        failures.append(QStringLiteral("删除后记录数不一致: %1").arg(history.count()));
    }

    const int keep = std::min(10, std::max(0, history.count()));
    history.prune(keep, &error);
    if (history.count() != keep)
    {
        failures.append(QStringLiteral("清理后记录数 %1 != %2").arg(history.count()).arg(keep));
    }

    history.clear(&error);
    if (history.count() != 0)
    {
        failures.append(QStringLiteral("清空后仍有 %1 条").arg(history.count()));
    }
    const int imagesLeft = QDir(QDir(directory.path()).filePath(QStringLiteral("images")))
                               .entryList(QDir::Files)
                               .size();
    const int thumbsLeft = QDir(QDir(directory.path()).filePath(QStringLiteral("thumbs")))
                               .entryList(QDir::Files)
                               .size();
    if (imagesLeft != 0 || thumbsLeft != 0)
    {
        failures.append(
            QStringLiteral("清空后残留图片 %1 张、缩略图 %2 张").arg(imagesLeft).arg(thumbsLeft));
    }

    QVector<qint64> sorted = elapsedValues;
    std::sort(sorted.begin(), sorted.end());
    double sum = 0.0;
    for (const qint64 value : sorted)
    {
        sum += double(value);
    }
    const double average = sorted.isEmpty() ? 0.0 : sum / double(sorted.size());
    const int p95Index = sorted.isEmpty() ? 0
                                          : std::clamp(int(std::ceil(sorted.size() * 0.95)) - 1, 0,
                                                       int(sorted.size()) - 1);

    root.insert(QStringLiteral("ok"), failures.isEmpty());
    root.insert(QStringLiteral("count"), attempts);
    root.insert(QStringLiteral("durationSeconds"), durationSeconds);
    root.insert(QStringLiteral("failures"), QJsonArray::fromStringList(failures));
    root.insert(QStringLiteral("avgAddMs"), average);
    root.insert(QStringLiteral("p95AddMs"), sorted.isEmpty() ? 0 : double(sorted[p95Index]));
    root.insert(QStringLiteral("maxAddMs"), sorted.isEmpty() ? 0 : double(sorted.last()));
    root.insert(QStringLiteral("annotationStored"), annotationStored);
    root.insert(QStringLiteral("filesLeft"), imagesLeft + thumbsLeft);
    root.insert(QStringLiteral("processBefore"), before);
    root.insert(QStringLiteral("processAfter"), snapCoveProcessMetrics());
    snapCovePrintJson(root);
    return failures.isEmpty() ? 0 : 1;
}

QString SnapCoveApplication::snapCoveArgumentValue(const QStringList& arguments,
                                                   const QString& flag,
                                                   const QString& fallback) const
{
    const int index = arguments.indexOf(flag);
    if (index < 0 || index + 1 >= arguments.size())
    {
        return fallback;
    }
    return arguments[index + 1];
}

bool SnapCoveApplication::snapCoveSaveFrames(const QVector<SnapCoveCaptureFrame>& frames,
                                             const QString& directory, QStringList* savedFiles,
                                             QString* error)
{
    if (directory.isEmpty())
    {
        if (error)
        {
            *error = QStringLiteral("输出目录为空");
        }
        return false;
    }
    if (!QDir().mkpath(directory))
    {
        if (error)
        {
            *error = QStringLiteral("无法创建输出目录: %1").arg(directory);
        }
        return false;
    }

    QStringList files;
    for (int index = 0; index < frames.size(); ++index)
    {
        const SnapCoveCaptureFrame& frame = frames[index];
        const QString fileName = QStringLiteral("capture_%1_%2_%3.png")
                                     .arg(index, 2, 10, QLatin1Char('0'))
                                     .arg(snapCoveSanitizeFilePart(frame.backendId),
                                          snapCoveSanitizeFilePart(frame.screen.name));
        const QString path = QDir(directory).filePath(fileName);
        if (!frame.image.save(path, "PNG"))
        {
            if (error)
            {
                *error = QStringLiteral("保存失败: %1").arg(path);
            }
            return false;
        }
        files.append(path);
    }

    if (savedFiles)
    {
        *savedFiles = files;
    }
    return true;
}

void SnapCoveApplication::snapCoveQuitWith(int exitCode)
{
    if (snapCoveCliCompleted_)
    {
        return;
    }
    snapCoveCliCompleted_ = true;
    snapCoveCliExitCode_ = exitCode;
    if (snapCoveApplication_)
    {
        snapCoveApplication_->exit(exitCode);
    }
}

}

namespace
{

QWidget* snapCoveFindRecordToolbar()
{
    const QWidgetList topLevels = QApplication::topLevelWidgets();
    for (QWidget* widget : topLevels)
    {
        if (widget->isVisible() &&
            widget->metaObject()->className() == QStringLiteral("snapcove::SnapCoveRecordWindow"))
        {
            return widget;
        }
    }
    return nullptr;
}

QToolButton* snapCoveFindRecordStartButton(QWidget* toolbar)
{
    if (!toolbar)
    {
        return nullptr;
    }
    if (auto* recordWindow = qobject_cast<snapcove::SnapCoveRecordWindow*>(toolbar))
    {
        QToolButton* button = recordWindow->recordStartButton();
        if (button && button->isVisible())
        {
            return button;
        }
    }
    const QList<QToolButton*> buttons = toolbar->findChildren<QToolButton*>();
    for (QToolButton* button : buttons)
    {
        if (button->isVisible() && button->property("snapCoveRecordPrimary").toBool())
        {
            return button;
        }
    }
    return nullptr;
}

std::thread snapCoveStartMouseActivity(const QRect& selection)
{
    return std::thread(
        [selection]
        {
#if defined(Q_OS_WIN)
            const QPoint center = selection.center();
            const int screenW = GetSystemMetrics(SM_CXSCREEN);
            const int screenH = GetSystemMetrics(SM_CYSCREEN);
            if (screenW <= 1 || screenH <= 1)
            {
                return;
            }
            for (int i = 0; i <= 20; ++i)
            {
                const int tx = selection.left() + 20 + i * 8;
                const int ty = selection.top() + 30 + (i % 2) * 12;
                mouse_event(MOUSEEVENTF_MOVE | MOUSEEVENTF_ABSOLUTE,
                            DWORD(tx * 65535 / (screenW - 1)), DWORD(ty * 65535 / (screenH - 1)), 0,
                            0);
                std::this_thread::sleep_for(std::chrono::milliseconds(15));
            }
            SetCursorPos(center.x(), center.y());
            mouse_event(MOUSEEVENTF_LEFTDOWN, 0, 0, 0, 0);
            mouse_event(MOUSEEVENTF_LEFTUP, 0, 0, 0, 0);
            std::this_thread::sleep_for(std::chrono::milliseconds(80));
            mouse_event(MOUSEEVENTF_RIGHTDOWN, 0, 0, 0, 0);
            mouse_event(MOUSEEVENTF_RIGHTUP, 0, 0, 0, 0);
            std::this_thread::sleep_for(std::chrono::milliseconds(80));
            mouse_event(MOUSEEVENTF_WHEEL, 0, 0, DWORD(-120), 0);
            std::this_thread::sleep_for(std::chrono::milliseconds(80));
#elif defined(Q_OS_LINUX)
            const QPoint center = selection.center();
            for (int i = 0; i <= 20; ++i)
            {
                const QPoint point(selection.left() + 20 + i * 8,
                                   selection.top() + 30 + (i % 2) * 12);
                snapcove::x11::sendPointerMove(point, nullptr);
                std::this_thread::sleep_for(std::chrono::milliseconds(15));
            }
            snapcove::x11::sendPointerMove(center, nullptr);
            snapcove::x11::sendLeftClick(nullptr);
            std::this_thread::sleep_for(std::chrono::milliseconds(80));
            snapcove::x11::sendRightClick(nullptr);
            std::this_thread::sleep_for(std::chrono::milliseconds(80));
#else
            Q_UNUSED(selection)
#endif
        });
}

std::thread snapCoveStartKeyboardActivity()
{
    return std::thread(
        []
        {
#if defined(Q_OS_WIN)
            INPUT down{};
            down.type = INPUT_KEYBOARD;
            down.ki.wVk = VK_SPACE;
            down.ki.dwFlags = 0;
            INPUT up = down;
            up.ki.dwFlags = KEYEVENTF_KEYUP;
            SendInput(1, &down, sizeof(INPUT));
            std::this_thread::sleep_for(std::chrono::milliseconds(120));
            SendInput(1, &up, sizeof(INPUT));
            std::this_thread::sleep_for(std::chrono::milliseconds(120));
#elif defined(Q_OS_LINUX)
            snapcove::x11::sendKeySequence(QKeySequence(Qt::Key_Space), nullptr);
            std::this_thread::sleep_for(std::chrono::milliseconds(120));
#endif
        });
}

}
namespace snapcove
{
int SnapCoveApplication::snapCoveCliRecordE2eSelftest(const QStringList& arguments)
{
#if !defined(Q_OS_WIN) && !defined(Q_OS_LINUX)
    Q_UNUSED(arguments)
    QJsonObject root;
    root.insert(QStringLiteral("ok"), false);
    root.insert(QStringLiteral("error"),
                QStringLiteral("录屏 e2e 自检仅支持 Windows 与 Linux/X11"));
    snapCovePrintJson(root);
    return 1;
#else
    if (!snapCoveRecord_)
    {
        QJsonObject root;
        root.insert(QStringLiteral("ok"), false);
        root.insert(QStringLiteral("error"), QStringLiteral("录屏服务不可用"));
        snapCovePrintJson(root);
        return 1;
    }

    const QString outDir = snapCoveArgumentValue(
        arguments, QStringLiteral("--out"),
        QDir(QDir::tempPath()).filePath(QStringLiteral("SnapCove-record-e2e")));
    QDir().mkpath(outDir);
    const QString helperPath = QCoreApplication::applicationDirPath() +
                               QStringLiteral("/SnapCoveLongShotTarget")
#if defined(Q_OS_WIN)
                               + QStringLiteral(".exe")
#endif
        ;
    if (!QFileInfo::exists(helperPath))
    {
        QJsonObject root;
        root.insert(QStringLiteral("ok"), false);
        root.insert(QStringLiteral("error"),
                    QStringLiteral("找不到滚动目标程序: %1").arg(helperPath));
        snapCovePrintJson(root);
        return 1;
    }

    QElapsedTimer totalClock;
    totalClock.start();

    const QStringList helperArgs{QStringLiteral("--animate"), QStringLiteral("--rows"),
                                 QStringLiteral("600"),       QStringLiteral("--x"),
                                 QStringLiteral("100"),       QStringLiteral("--y"),
                                 QStringLiteral("100")};
    snapCoveCloseStaleTargetWindows();
    if (!QProcess::startDetached(helperPath, helperArgs))
    {
        QJsonObject root;
        root.insert(QStringLiteral("ok"), false);
        root.insert(QStringLiteral("error"), QStringLiteral("无法启动动画目标"));
        snapCovePrintJson(root);
        return 1;
    }
    quintptr target = 0;
    for (int i = 0; i < 100 && !target; ++i)
    {
        target = snapCoveE2eFindTargetWindow();
        if (!target)
        {
            QThread::msleep(100);
        }
    }
    if (!target)
    {
        QJsonObject root;
        root.insert(QStringLiteral("ok"), false);
        root.insert(QStringLiteral("error"), QStringLiteral("目标窗口未出现"));
        snapCovePrintJson(root);
        return 1;
    }
    const QRect selection = snapCoveE2eTargetClientRect(target);
    QThread::msleep(600);

    QVariant previousMouse;
    QVariant previousKeyboard;
    QVariant previousQuickDirectory;
    bool hadPreviousMouse = false;
    bool hadPreviousKeyboard = false;
    bool hadPreviousQuickDirectory = false;
    if (snapCoveConfig_)
    {
        previousMouse = snapCoveConfig_->value(QStringLiteral("snapcove.record.mouse"));
        previousKeyboard = snapCoveConfig_->value(QStringLiteral("snapcove.record.keyboard"));
        previousQuickDirectory =
            snapCoveConfig_->value(QStringLiteral("snapcove.record.quickDirectory"));
        hadPreviousMouse = previousMouse.isValid();
        hadPreviousKeyboard = previousKeyboard.isValid();
        hadPreviousQuickDirectory = previousQuickDirectory.isValid();
        QString ignored;
        snapCoveConfig_->setValue(QStringLiteral("snapcove.record.mouse"), true, &ignored);
        snapCoveConfig_->setValue(QStringLiteral("snapcove.record.keyboard"), true, &ignored);
        snapCoveConfig_->setValue(QStringLiteral("snapcove.record.quickDirectory"), outDir,
                                  &ignored);
    }
    auto restoreRecordConfig = [this, previousMouse, previousKeyboard, previousQuickDirectory,
                                hadPreviousMouse, hadPreviousKeyboard, hadPreviousQuickDirectory]()
    {
        if (!snapCoveConfig_)
        {
            return;
        }
        QString ignored;
        if (hadPreviousMouse)
        {
            snapCoveConfig_->setValue(QStringLiteral("snapcove.record.mouse"), previousMouse,
                                      &ignored);
        }
        else
        {
            snapCoveConfig_->setValue(QStringLiteral("snapcove.record.mouse"), false, &ignored);
        }
        if (hadPreviousKeyboard)
        {
            snapCoveConfig_->setValue(QStringLiteral("snapcove.record.keyboard"), previousKeyboard,
                                      &ignored);
        }
        else
        {
            snapCoveConfig_->setValue(QStringLiteral("snapcove.record.keyboard"), false, &ignored);
        }
        if (hadPreviousQuickDirectory)
        {
            snapCoveConfig_->setValue(QStringLiteral("snapcove.record.quickDirectory"),
                                      previousQuickDirectory, &ignored);
        }
        else
        {
            snapCoveConfig_->setValue(QStringLiteral("snapcove.record.quickDirectory"), QString(),
                                      &ignored);
        }
    };
    QString error;
    if (!snapCoveRecord_->begin(selection, selection, 1.0, &error))
    {
        restoreRecordConfig();
        snapCoveE2eCloseTarget(target);
        QJsonObject root;
        root.insert(QStringLiteral("ok"), false);
        root.insert(QStringLiteral("error"), error);
        snapCovePrintJson(root);
        return 1;
    }

    QWidget* toolbar = nullptr;
    for (int i = 0; i < 20 && !toolbar; ++i)
    {
        toolbar = snapCoveFindRecordToolbar();
        if (!toolbar)
        {
            QThread::msleep(100);
        }
    }
    QToolButton* recButton = snapCoveFindRecordStartButton(toolbar);
    for (int attempt = 0; attempt < 12; ++attempt)
    {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 40);
        QThread::msleep(60);
    }
    const bool recordToolbarVisible =
        snapCoveWidgetVisibleOnScreen(toolbar) && snapCoveWidgetProbeClickable(toolbar, recButton);
    QJsonObject toolbarDiagnostics;
    if (toolbar)
    {
        toolbarDiagnostics.insert(QStringLiteral("geometry"), QStringLiteral("%1,%2 %3x%4")
                                                                  .arg(toolbar->x())
                                                                  .arg(toolbar->y())
                                                                  .arg(toolbar->width())
                                                                  .arg(toolbar->height()));
        toolbarDiagnostics.insert(QStringLiteral("visible"), toolbar->isVisible());
#if defined(Q_OS_WIN)
        const HWND toolbarHandle = reinterpret_cast<HWND>(toolbar->winId());
        RECT toolbarRect{};
        GetWindowRect(toolbarHandle, &toolbarRect);
        toolbarDiagnostics.insert(QStringLiteral("nativeRect"),
                                  QStringLiteral("%1,%2 %3x%4")
                                      .arg(toolbarRect.left)
                                      .arg(toolbarRect.top)
                                      .arg(toolbarRect.right - toolbarRect.left)
                                      .arg(toolbarRect.bottom - toolbarRect.top));
        toolbarDiagnostics.insert(QStringLiteral("exStyle"),
                                  qint64(GetWindowLongPtrW(toolbarHandle, GWL_EXSTYLE)));
        if (recButton)
        {
            RECT buttonRect{};
            GetWindowRect(reinterpret_cast<HWND>(recButton->winId()), &buttonRect);
            const POINT point{(buttonRect.left + buttonRect.right) / 2,
                              (buttonRect.top + buttonRect.bottom) / 2};
            const HWND hit = WindowFromPoint(point);
            toolbarDiagnostics.insert(QStringLiteral("buttonRect"),
                                      QStringLiteral("%1,%2 %3x%4")
                                          .arg(buttonRect.left)
                                          .arg(buttonRect.top)
                                          .arg(buttonRect.right - buttonRect.left)
                                          .arg(buttonRect.bottom - buttonRect.top));
            toolbarDiagnostics.insert(QStringLiteral("hitPid"),
                                      qint64(
                                          [&]
                                          {
                                              DWORD pid = 0;
                                              if (hit)
                                              {
                                                  GetWindowThreadProcessId(hit, &pid);
                                              }
                                              return pid;
                                          }()));
            toolbarDiagnostics.insert(QStringLiteral("selfPid"), qint64(GetCurrentProcessId()));
        }
#endif
    }
    if (!recButton)
    {
        restoreRecordConfig();
        snapCoveRecord_->cancelActive();
        snapCoveE2eCloseTarget(target);
        QJsonObject root;
        root.insert(QStringLiteral("ok"), false);
        root.insert(QStringLiteral("error"), QStringLiteral("找不到 REC 按钮"));
        snapCovePrintJson(root);
        return 1;
    }

    int optionComboCount = 0;
    int optionPopupCount = 0;
    if (toolbar)
    {
        const QList<QComboBox*> combos = toolbar->findChildren<QComboBox*>();
        for (QComboBox* combo : combos)
        {
            if (!combo || !combo->isVisible())
            {
                continue;
            }
            ++optionComboCount;
            combo->showPopup();
            QCoreApplication::processEvents(QEventLoop::AllEvents, 40);
            QThread::msleep(30);
            bool popupVisible = false;
            const QList<QWidget*> children = combo->findChildren<QWidget*>();
            for (QWidget* child : children)
            {
                if (child && child->isWindow() && child->isVisible() && child->width() > 80 &&
                    child->height() > 60)
                {
                    popupVisible = true;
                    break;
                }
            }
            if (popupVisible)
            {
                ++optionPopupCount;
            }
            combo->hidePopup();
            QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
        }
    }
    const bool recordOptionsOk = optionComboCount >= 5 && optionPopupCount == optionComboCount;

    bool recordGifModeOk = false;
    if (toolbar)
    {
        auto* formatCombo = toolbar->findChild<QComboBox*>(QStringLiteral("snapCoveRecordFormat"));
        auto* systemAudio =
            toolbar->findChild<QToolButton*>(QStringLiteral("snapCoveRecordSystemAudio"));
        auto* microphone =
            toolbar->findChild<QToolButton*>(QStringLiteral("snapCoveRecordMicrophone"));
        auto* camera = toolbar->findChild<QToolButton*>(QStringLiteral("snapCoveRecordCamera"));
        if (formatCombo && systemAudio && microphone && camera)
        {
            formatCombo->setCurrentIndex(0);
            QCoreApplication::processEvents(QEventLoop::AllEvents, 40);
            const bool gifHides =
                !systemAudio->isVisible() && !microphone->isVisible() && !camera->isVisible();
            formatCombo->setCurrentIndex(1);
            QCoreApplication::processEvents(QEventLoop::AllEvents, 40);
            const bool mp4Restores =
                systemAudio->isVisible() && microphone->isVisible() && camera->isVisible();
            recordGifModeOk = gifHides && mp4Restores;
        }
    }

    bool recordFrameDraggable = false;
    QWidget* recordFrame = nullptr;
    for (QWidget* widget : QApplication::topLevelWidgets())
    {
        if (widget && widget->objectName() == QStringLiteral("snapCoveRecordFrame") &&
            widget->isVisible())
        {
            recordFrame = widget;
            break;
        }
    }
    if (recordFrame)
    {
        const QRect before = recordFrame->geometry();
        const QPoint delta(36, 22);
        const QPointF local(2.0, recordFrame->height() / 2.0);
        const QPointF global = recordFrame->mapToGlobal(local.toPoint());
        QMouseEvent press(QEvent::MouseButtonPress, local, global, Qt::LeftButton, Qt::LeftButton,
                          Qt::NoModifier);
        QApplication::sendEvent(recordFrame, &press);
        QMouseEvent move(QEvent::MouseMove, local + QPointF(delta), global + QPointF(delta),
                         Qt::NoButton, Qt::LeftButton, Qt::NoModifier);
        QApplication::sendEvent(recordFrame, &move);
        QMouseEvent release(QEvent::MouseButtonRelease, local + QPointF(delta),
                            global + QPointF(delta), Qt::LeftButton, Qt::NoButton, Qt::NoModifier);
        QApplication::sendEvent(recordFrame, &release);
        QCoreApplication::processEvents(QEventLoop::AllEvents, 60);
        const QRect moved = recordFrame->geometry();
        recordFrameDraggable = (moved.topLeft() - before.topLeft()).manhattanLength() >= 20;

        const QPointF backLocal(2.0, recordFrame->height() / 2.0);
        const QPointF backGlobal = recordFrame->mapToGlobal(backLocal.toPoint());
        QMouseEvent backPress(QEvent::MouseButtonPress, backLocal, backGlobal, Qt::LeftButton,
                              Qt::LeftButton, Qt::NoModifier);
        QApplication::sendEvent(recordFrame, &backPress);
        QMouseEvent backMove(QEvent::MouseMove, backLocal - QPointF(delta),
                             backGlobal - QPointF(delta), Qt::NoButton, Qt::LeftButton,
                             Qt::NoModifier);
        QApplication::sendEvent(recordFrame, &backMove);
        QMouseEvent backRelease(QEvent::MouseButtonRelease, backLocal - QPointF(delta),
                                backGlobal - QPointF(delta), Qt::LeftButton, Qt::NoButton,
                                Qt::NoModifier);
        QApplication::sendEvent(recordFrame, &backRelease);
        QCoreApplication::processEvents(QEventLoop::AllEvents, 60);
    }

    QThread::msleep(300);
    recButton->click();

    QElapsedTimer waitClock;
    waitClock.start();
    while (!snapCoveRecord_->recorder()->isRecording() && waitClock.elapsed() < 15000)
    {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 50);
    }
    if (!snapCoveRecord_->recorder()->isRecording())
    {
        restoreRecordConfig();
        snapCoveRecord_->cancelActive();
        snapCoveE2eCloseTarget(target);
        QJsonObject root;
        root.insert(QStringLiteral("ok"), false);
        root.insert(QStringLiteral("error"), QStringLiteral("录制未启动"));
        snapCovePrintJson(root);
        return 1;
    }

    std::thread mouseInjector = snapCoveStartMouseActivity(selection);
    std::thread keyboardInjector = snapCoveStartKeyboardActivity();

    while (snapCoveRecord_->recorder()->elapsedMs() < 4200 && waitClock.elapsed() < 20000)
    {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 50);
    }
    if (mouseInjector.joinable())
    {
        mouseInjector.join();
    }
    if (keyboardInjector.joinable())
    {
        keyboardInjector.join();
    }
    snapCoveRecord_->recorder()->stopRecording();

    waitClock.restart();
    while (snapCoveRecord_->recorder()->isExporting() && waitClock.elapsed() < 60000)
    {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 50);
    }
    const bool exportDone = !snapCoveRecord_->recorder()->isExporting();

    QDir tempDir(outDir);
    const QStringList mp4Candidates = tempDir.entryList(
        QStringList{QStringLiteral("SnapCove-record-*.mp4")}, QDir::Files, QDir::Time);
    const QString mp4Path =
        mp4Candidates.isEmpty() ? QString() : tempDir.filePath(mp4Candidates.first());

    const SnapCoveRecordSession& session = snapCoveRecord_->recorder()->session();
    const QString gifPath = QDir(session.directory).filePath(QStringLiteral("export.gif"));
    QEventLoop gifLoop;
    QTimer gifTimeout;
    gifTimeout.setSingleShot(true);
    gifTimeout.start(60000);
    connect(snapCoveRecord_->recorder(), &SnapCoveMultiTrackRecorder::exportFinished, &gifLoop,
            &QEventLoop::quit);
    connect(&gifTimeout, &QTimer::timeout, &gifLoop, &QEventLoop::quit);
    snapCoveRecord_->recorder()->exportToGif(gifPath, 3);
    gifLoop.exec();

    SnapCoveRecordE2eVerification verification;
    QString verifyError;
    const bool verified = snapCoveVerifyRecordOutputs(mp4Path, gifPath, session.directory,
                                                      &verification, &verifyError);

    bool allOk = verified && exportDone && recordToolbarVisible && recordOptionsOk &&
                 recordGifModeOk && recordFrameDraggable;
    const bool dedupOk = session.logicalFrames > session.physicalFrames;
    if (!dedupOk)
    {
        allOk = false;
    }

    QWidget* dialog = nullptr;
    const QWidgetList topLevels = QApplication::topLevelWidgets();
    for (QWidget* widget : topLevels)
    {
        if (widget->isVisible() && widget->metaObject()->className() ==
                                       QStringLiteral("snapcove::SnapCoveRecordExportDialog"))
        {
            dialog = widget;
        }
    }
    if (dialog)
    {
        QPushButton* completeButton = nullptr;
        const QList<QPushButton*> buttons = dialog->findChildren<QPushButton*>();
        for (QPushButton* button : buttons)
        {
            if (button->isVisible() && button->property("snapCoveDialogPrimary").toBool())
            {
                completeButton = button;
                break;
            }
        }
        if (completeButton)
        {
            completeButton->click();
        }
    }
    snapCoveE2eCloseTarget(target);
    waitClock.restart();
    while (snapCoveRecord_->isActive() && waitClock.elapsed() < 5000)
    {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 50);
    }
    restoreRecordConfig();

    QJsonObject result;
    result.insert(QStringLiteral("exportDone"), exportDone);
    result.insert(QStringLiteral("recordToolbarVisible"), recordToolbarVisible);
    result.insert(QStringLiteral("recordOptionComboCount"), optionComboCount);
    result.insert(QStringLiteral("recordOptionPopupCount"), optionPopupCount);
    result.insert(QStringLiteral("recordOptionsOk"), recordOptionsOk);
    result.insert(QStringLiteral("recordGifModeOk"), recordGifModeOk);
    result.insert(QStringLiteral("recordFrameDraggable"), recordFrameDraggable);
    result.insert(QStringLiteral("recordToolbarDiagnostics"), toolbarDiagnostics);
    result.insert(QStringLiteral("mp4Frames"), verification.mp4Frames);
    result.insert(QStringLiteral("mp4DurationMs"), double(verification.mp4DurationMs));
    result.insert(QStringLiteral("mp4Width"), verification.mp4Width);
    result.insert(QStringLiteral("mp4Height"), verification.mp4Height);
    result.insert(QStringLiteral("gifFrames"), verification.gifFrames);
    result.insert(QStringLiteral("gifWidth"), verification.gifWidth);
    result.insert(QStringLiteral("gifHeight"), verification.gifHeight);
    result.insert(QStringLiteral("gifLoop"), verification.gifLoop);
    result.insert(QStringLiteral("mouseMoveEvents"), verification.mouseMoveEvents);
    result.insert(QStringLiteral("mouseClickEvents"), verification.mouseClickEvents);
    result.insert(QStringLiteral("keyEvents"), verification.keyEvents);
    result.insert(QStringLiteral("recordMouse"), snapCoveRecord_->recorder()->config().recordMouse);
    result.insert(QStringLiteral("recordKeyboard"),
                  snapCoveRecord_->recorder()->config().recordKeyboard);
    result.insert(QStringLiteral("eventCount"), snapCoveRecord_->recorder()->eventTrack().count());
    result.insert(QStringLiteral("logicalFrames"), session.logicalFrames);
    result.insert(QStringLiteral("physicalFrames"), session.physicalFrames);
    result.insert(QStringLiteral("dedupPercent"),
                  session.logicalFrames > 0
                      ? int(100.0 - 100.0 * session.physicalFrames / session.logicalFrames)
                      : 0);
    result.insert(QStringLiteral("dedupOk"), dedupOk);
    result.insert(QStringLiteral("mp4Path"), mp4Path);
    result.insert(QStringLiteral("gifPath"), gifPath);
    result.insert(QStringLiteral("elapsedMs"), double(totalClock.elapsed()));
    if (!verified)
    {
        result.insert(QStringLiteral("verifyError"), verifyError);
    }

    QJsonObject root;
    root.insert(QStringLiteral("ok"), allOk);
    root.insert(QStringLiteral("result"), result);
    snapCovePrintJson(root);
    SNAPCOVE_LOG_INFO(
        logcategory::Capture,
        QStringLiteral("录屏 e2e 自检: ok=%1 用时=%2ms").arg(allOk).arg(totalClock.elapsed()));
    return allOk ? 0 : 1;
#endif
}

}
