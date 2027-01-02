// @Author      ：幸运锦鲤
// @Time        : 2026-11-12
// @version     : C++
// @Update time : 2026-12-23
// @Description : 应用主类，负责初始化服务、插件、托盘并协调全局应用流程

#pragma once

#include <snapcove/SnapCovePluginHost.h>

#include <QElapsedTimer>
#include <QFuture>
#include <QHash>
#include <QObject>
#include <QPointer>
#include <QString>
#include <QStringList>
#include <QTimer>
#include <QVector>

#include <memory>

class QApplication;
class QDialog;
class QMenu;
class QScreen;
class QSystemTrayIcon;

namespace snapcove
{

class SnapCoveActionRegistry;
class SnapCoveAnnotationRegistry;
class SnapCoveAutostartService;
class SnapCoveConfigService;
class SnapCoveClipboardService;
class SnapCoveEditorService;
class SnapCoveEventBus;
class SnapCoveExporterRegistry;
class SnapCoveHistoryService;
class SnapCoveLoggerService;
class SnapCoveLongShotService;
class SnapCoveRecordService;
class SnapCoveOutputService;
class SnapCoveOverlayService;
class SnapCovePlatformCaptureService;
class SnapCovePlatformService;
class SnapCoveSettingsHost;
class SnapCoveSingleInstanceGuard;
class SnapCoveStorageService;
class SnapCoveThemeService;
class SnapCoveTranslationService;
class SnapCoveUiRegistry;
class SnapCoveQuickPasteWindow;

class SnapCoveApplication final : public QObject
{
    Q_OBJECT

  public:
    SnapCoveApplication(QApplication* application, bool interactive, QObject* parent = nullptr);
    ~SnapCoveApplication() override;

    bool initialize(QString* error);
    void startInteractive();
    void attachSingleInstance(SnapCoveSingleInstanceGuard* guard);
    void handleForwardedCommand(const QStringList& arguments);

    int runCli(const QStringList& arguments);
    void shutdown();

    QVector<SnapCovePluginInfo> pluginInfo() const;
    QVector<SnapCoveScreenInfo> screenInfo() const;
    QString configFilePath() const;

  private:
    bool snapCoveCreateServices(QString* error);
    bool snapCoveRegisterAppConfig(QString* error);
    bool snapCoveLoadPlugins(QString* error);
    bool snapCoveRegisterShortcutSchemas(QString* error);
    void snapCoveBindShortcuts();
    void snapCoveInstallObservers();
    void snapCoveInstallScreenWatchers();
    void snapCoveWatchScreen(QScreen* screen);
    void snapCoveRefreshScreenTopology();
    void snapCoveBuildTrayMenu();
    void snapCoveHandleTrayActivation(int reason);
    void snapCoveExecuteTrayAction(const QString& action);
    void snapCoveApplyShortcutState();
    void snapCoveExecuteForwardedCommand(const QStringList& arguments);
    void snapCoveOpenSettings();
    SnapCoveSettingsHost* snapCoveSettingsHostForScreen(QScreen* screen);
    void snapCoveOpenHistory();
    void snapCoveOpenClipboardQuickPaste();
    void snapCoveToggleClipboardQuickPaste();
    void snapCoveShowFirstRun();
    void snapCoveCloseDialogs();
    void snapCoveShowTrayMessage(const QString& title, const QString& message, bool warning);
    void snapCoveApplyAutostart();
    QString snapCoveText(const QString& key, const QString& fallback) const;
    void snapCoveApplyLogLevel(const QString& level);

    int snapCoveCliScreens();
    int snapCoveCliPlugins();
    int snapCoveCliCaptureAll(const QStringList& arguments, bool verifyOnly);
    int snapCoveCliWindowCapture(const QStringList& arguments);
    int snapCoveCliElementProbeSelftest(const QStringList& arguments);
    int snapCoveCliSoakElementProbe(const QStringList& arguments);
    int snapCoveCliSoak(const QStringList& arguments);
    int snapCoveCliOverlaySelftest(const QStringList& arguments);
    int snapCoveCliInlineEditSelftest(const QStringList& arguments);
    int snapCoveCliLongShotSelftest(const QStringList& arguments);
    int snapCoveCliLongShotE2eSelftest(const QStringList& arguments);
    int snapCoveCliRecordE2eSelftest(const QStringList& arguments);
    int snapCoveCliOcrSelftest(const QStringList& arguments);
    int snapCoveCliHotkeySelftest();
    int snapCoveCliEditImage(const QStringList& arguments);
    int snapCoveCliDiagnostics();
    int snapCoveCliSoakHistory(const QStringList& arguments);
    QString snapCoveArgumentValue(const QStringList& arguments, const QString& flag,
                                  const QString& fallback = {}) const;
    bool snapCoveSaveFrames(const QVector<SnapCoveCaptureFrame>& frames, const QString& directory,
                            QStringList* savedFiles, QString* error);
    void snapCoveQuitWith(int exitCode);

    QApplication* snapCoveApplication_ = nullptr;
    bool snapCoveInteractive_ = false;
    bool snapCoveInitialized_ = false;
    bool snapCoveShuttingDown_ = false;

    std::unique_ptr<SnapCoveEventBus> snapCoveEvents_;
    std::unique_ptr<SnapCoveConfigService> snapCoveConfig_;
    std::unique_ptr<SnapCoveActionRegistry> snapCoveActions_;
    std::unique_ptr<SnapCoveLoggerService> snapCoveLogger_;
    std::unique_ptr<SnapCoveStorageService> snapCoveStorage_;
    std::unique_ptr<SnapCoveHistoryService> snapCoveHistory_;
    std::unique_ptr<SnapCoveClipboardService> snapCoveClipboard_;
    std::unique_ptr<SnapCoveTranslationService> snapCoveTranslation_;
    std::unique_ptr<SnapCoveUiRegistry> snapCoveUiRegistry_;
    std::unique_ptr<SnapCoveAnnotationRegistry> snapCoveAnnotationRegistry_;
    std::unique_ptr<SnapCoveExporterRegistry> snapCoveExporterRegistry_;
    std::unique_ptr<SnapCovePlatformService> snapCovePlatform_;
    std::unique_ptr<SnapCoveAutostartService> snapCoveAutostart_;
    std::shared_ptr<SnapCovePlatformCaptureService> snapCoveCapture_;
    std::unique_ptr<SnapCoveOverlayService> snapCoveOverlay_;
    std::unique_ptr<SnapCoveOutputService> snapCoveOutput_;
    std::unique_ptr<SnapCoveEditorService> snapCoveEditor_;
    std::unique_ptr<SnapCoveLongShotService> snapCoveLongShot_;
    std::unique_ptr<SnapCoveRecordService> snapCoveRecord_;
    std::unique_ptr<SnapCoveThemeService> snapCoveTheme_;
    std::unique_ptr<SnapCovePluginHost> snapCovePluginHost_;

    QSystemTrayIcon* snapCoveTray_ = nullptr;
    QMenu* snapCoveTrayMenu_ = nullptr;
    QTimer snapCoveTraySingleClickTimer_;
    QElapsedTimer snapCoveTrayDoubleClickGuard_;
    QFuture<void> snapCovePrewarmFuture_;
    QStringList snapCoveStartupWarnings_;
    int snapCoveCliExitCode_ = 0;
    bool snapCoveCliCompleted_ = false;
    QPointer<QDialog> snapCoveSettingsDialog_;
    QHash<QScreen*, SnapCoveSettingsHost*> snapCoveSettingsHosts_;
    QPointer<QDialog> snapCoveHistoryDialog_;
    QPointer<QDialog> snapCoveFirstRunDialog_;
    QPointer<SnapCoveQuickPasteWindow> snapCoveQuickPasteWindow_;
    QString snapCoveLastTriggeredAction_;
    qint64 snapCoveLastTriggeredMs_ = 0;
};

}
