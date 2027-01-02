// @Author      ：幸运锦鲤
// @Time        : 2026-11-12
// @version     : C++
// @Update time : 2026-12-23
// @Description : 应用入口，负责单实例检查与主流程启动

#include <SnapCoveApplication.h>

#include <snapcove/SnapCoveConsole.h>
#include <snapcove/SnapCoveProcessDpi.h>
#include <snapcove/SnapCoveSingleInstanceGuard.h>
#include <snapcove/SnapCoveVersion.h>

#include <QApplication>
#include <QFileInfo>
#include <QMessageBox>
#include <QStringList>

#include <cstdio>

#if defined(Q_OS_LINUX)
#include <snapcove/SnapCoveLinuxCursorEnvironment.h>
#include <X11/Xlib.h>
#endif

#if defined(__GLIBC__)
#include <malloc.h>
#endif

#if defined(Q_OS_WIN)
#include <windows.h>
#endif

#if defined(Q_OS_WIN)
namespace
{
BOOL WINAPI snapCoveConsoleCtrlHandler(DWORD eventType)
{
    if (eventType == CTRL_CLOSE_EVENT || eventType == CTRL_LOGOFF_EVENT ||
        eventType == CTRL_SHUTDOWN_EVENT)
    {
        if (QCoreApplication* instance = QCoreApplication::instance())
        {
            QMetaObject::invokeMethod(instance, "quit", Qt::QueuedConnection);

            Sleep(1500);
        }
    }
    return FALSE;
}
}
#endif

namespace
{

bool snapCoveHasAnyArgument(const QStringList& arguments, std::initializer_list<const char*> flags)
{
    for (const char* flag : flags)
    {
        if (arguments.contains(QString::fromLatin1(flag)))
        {
            return true;
        }
    }
    return false;
}

void snapCovePrintUsage()
{
    QString text = QStringLiteral(
        "SnapCove %1 (Qt %2)\n\n"
        "用法:\n"
        "  SnapCove                         启动托盘应用（单实例）\n"
        "  SnapCove --version               显示版本\n"
        "  SnapCove --screens               输出屏幕拓扑 JSON\n"
        "  SnapCove --plugins               输出插件清单 JSON\n"
        "  SnapCove --capture-all [--out D] 采集全部屏幕并保存 PNG\n"
        "  SnapCove --selftest-capture      采集自测（尺寸校验 + PNG）\n"
        "  SnapCove --selftest-window-capture [--out D]  窗口级采集自测（WGC 窗口帧校验）\n"
        "  SnapCove --element-probe-selftest  元素检测失败路径自测（不退出）\n"
        "  SnapCove --soak-element-probe [--count N] [--interval MS] [--negative]  "
        "悬停元素检测稳定性测试\n"
        "  SnapCove --soak-capture [--count N] [--out D]  连续采集稳定性测试\n"
        "  SnapCove --soak-history [--count N] [--duration S]  历史库读写稳定性测试\n"
        "  SnapCove --diagnostics            输出诊断信息 JSON\n"
        "  SnapCove --overlay-selftest [--out D]          遮罩选区自动确认自测\n"
        "  SnapCove --inline-edit-selftest  框选→双击→内联标注编辑器自测\n"
        "  SnapCove --selftest-hotkey       全局热键注册/触发自测\n"
        "  SnapCove --edit-image <path>     打开图片进行标注编辑\n"
        "  SnapCove --pin-clipboard         将剪贴板图片/文本贴到屏幕（自测）\n"
        "  SnapCove --ocr-selftest [图片]   贴图 OCR 引擎自测（RapidOCR PP-OCRv6 medium）\n"
        "  SnapCove --ping                  检查已有实例\n"
        "  SnapCove --quit                  退出已有实例\n"
        "  SnapCove --capture-region        让已有实例发起区域截图\n"
        "  SnapCove --capture-translate     让已有实例发起截图翻译\n"
        "  SnapCove --translate-text        让已有实例打开文本翻译\n"
        "  SnapCove --settings              让已有实例打开设置\n"
        "  SnapCove --clipboard             让已有实例打开剪切板历史\n"
        "  SnapCove --open-history          让已有实例打开截图历史\n");
    text = text.arg(QString::fromLatin1(SNAPCOVE_VERSION_DISPLAY), QString::fromLatin1(qVersion()));
    snapcove::SnapCoveConsole::writeStdout(text);
}

}

int main(int argc, char* argv[])
{
#if defined(Q_OS_WIN)

    if (AttachConsole(ATTACH_PARENT_PROCESS))
    {
        FILE* consoleStream = nullptr;
        freopen_s(&consoleStream, "CONOUT$", "w", stdout);
        freopen_s(&consoleStream, "CONOUT$", "w", stderr);
        freopen_s(&consoleStream, "CONIN$", "r", stdin);
    }
#endif

    snapcove::enableProcessDpiAwareness();

#if defined(__GLIBC__)

    mallopt(M_MMAP_THRESHOLD, 128 * 1024);
    mallopt(M_TRIM_THRESHOLD, 128 * 1024);
    mallopt(M_ARENA_MAX, 4);
#endif

#if defined(Q_OS_LINUX)

    XInitThreads();

    snapcove::snapCoveApplyLinuxCursorEnvironment();

#endif

    QApplication application(argc, argv);
#if defined(Q_OS_WIN)
    SetConsoleCtrlHandler(snapCoveConsoleCtrlHandler, TRUE);
#endif
    const QStringList arguments = application.arguments().mid(1);

    if (arguments.contains(QStringLiteral("--version")))
    {
        snapcove::SnapCoveConsole::writeStdout(
            QStringLiteral("SnapCove %1\nQt %2\n")
                .arg(QString::fromLatin1(SNAPCOVE_VERSION_DISPLAY),
                     QString::fromLatin1(qVersion())));
        return 0;
    }
    if (arguments.contains(QStringLiteral("--help")) || arguments.contains(QStringLiteral("-h")))
    {
        snapCovePrintUsage();
        return 0;
    }

    const bool controlCommand = snapCoveHasAnyArgument(arguments, {"--ping", "--quit"});
    if (controlCommand)
    {
        snapcove::SnapCoveSingleInstanceGuard guard;
        QString guardError;
        const auto role = guard.acquire(arguments, &guardError);

        if (role == snapcove::SnapCoveSingleInstanceGuard::Role::Secondary)
        {
            snapcove::SnapCoveConsole::writeStdout(QStringLiteral("SnapCove 实例已接收命令\n"));
            return 0;
        }
        if (role == snapcove::SnapCoveSingleInstanceGuard::Role::Primary)
        {
            snapcove::SnapCoveConsole::writeStdout(QStringLiteral("SnapCove 未在运行\n"));
            return 1;
        }
        snapcove::SnapCoveConsole::writeStderr(
            QStringLiteral("SnapCove 单实例通信失败: %1\n").arg(guardError));
        return 1;
    }

    const bool cliMode = snapCoveHasAnyArgument(
        arguments,
        {"--screens", "--plugins", "--capture-all", "--selftest-capture",
         "--selftest-window-capture", "--element-probe-selftest", "--soak-element-probe",
         "--soak-capture", "--soak-history", "--diagnostics", "--overlay-selftest",
         "--inline-edit-selftest", "--longshot-selftest", "--longshot-e2e-selftest",
         "--record-e2e-selftest", "--ocr-selftest", "--selftest-hotkey", "--edit-image"});

    if (cliMode)
    {
        const bool forwardToPrimary = arguments.contains(QStringLiteral("--edit-image"));
        if (forwardToPrimary)
        {
            QStringList forwardedArguments = arguments;
            const int editIndex = forwardedArguments.indexOf(QStringLiteral("--edit-image"));
            if (editIndex >= 0 && editIndex + 1 < forwardedArguments.size())
            {
                forwardedArguments[editIndex + 1] =
                    QFileInfo(forwardedArguments.at(editIndex + 1)).absoluteFilePath();
            }
            if (snapcove::SnapCoveSingleInstanceGuard::forwardToRunningInstance(forwardedArguments))
            {
                return 0;
            }
        }
        snapcove::SnapCoveApplication controller(&application, false);
        QString error;
        if (!controller.initialize(&error))
        {
            snapcove::SnapCoveConsole::writeStderr(
                QStringLiteral("SnapCove 初始化失败: %1\n").arg(error));
            controller.shutdown();
            return 1;
        }
        const int exitCode = controller.runCli(arguments);
        controller.shutdown();
        return exitCode;
    }

    snapcove::SnapCoveSingleInstanceGuard guard;
    QString guardError;
    const auto role = guard.acquire(arguments, &guardError);
    if (role == snapcove::SnapCoveSingleInstanceGuard::Role::Secondary)
    {
        return 0;
    }
    if (role == snapcove::SnapCoveSingleInstanceGuard::Role::Failed)
    {
        QMessageBox::critical(nullptr, QStringLiteral("SnapCove"),
                              QStringLiteral("无法启动单实例服务:\n%1").arg(guardError));
        return 1;
    }

    snapcove::SnapCoveApplication controller(&application, true);
    QString error;
    if (!controller.initialize(&error))
    {
        if (!error.isEmpty())
        {
            QMessageBox::critical(nullptr, QStringLiteral("SnapCove"),
                                  QStringLiteral("初始化失败:\n%1").arg(error));
        }
        controller.shutdown();
        return 1;
    }

    controller.startInteractive();
    controller.attachSingleInstance(&guard);

    const int exitCode = application.exec();
    controller.shutdown();
    return exitCode;
}
