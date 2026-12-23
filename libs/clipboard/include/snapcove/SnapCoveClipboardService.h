// @Author      ：幸运锦鲤
// @Time        : 2026-11-30
// @version     : C++
// @Update time : 2026-12-23
// @Description : 剪贴板服务协调器

#pragma once

#include <snapcove/SnapCoveClipboardTypes.h>

#include <QHash>
#include <QKeySequence>
#include <QObject>
#include <QString>

#include <memory>

class QImage;
class QTimer;

namespace snapcove
{

class SnapCoveClipboardCapture;
class SnapCoveClipboardHotkeys;
class SnapCoveClipboardPaste;
class SnapCoveClipboardScripts;
class SnapCoveClipboardStorage;
class SnapCoveConfigServiceInterface;
class SnapCoveTranslationInterface;

class SnapCoveClipboardService final : public QObject
{
    Q_OBJECT

  public:
    SnapCoveClipboardService(SnapCoveConfigServiceInterface* config,
                             SnapCoveTranslationInterface* translation, QObject* parent = nullptr);
    ~SnapCoveClipboardService() override;

    bool initialize(const QString& dataDirectory, QString* error);
    void shutdown();

    SnapCoveClipboardStorage* storage() const;
    SnapCoveClipboardPaste* paste() const;
    SnapCoveConfigServiceInterface* config() const;
    SnapCoveTranslationInterface* translation() const;
    bool isMonitoring() const;
    void setMonitoringEnabled(bool enabled);
    void setMonitoringPaused(bool paused);
    bool isMonitoringPaused() const;
    QString databasePath() const;

    void applySettings();
    void refreshHotkeys();
    void rememberTargetWindow();

    qint64 captureNow(QString* error);
    qint64 createTextClip(const QString& text, const QString& quickPasteText, QString* error);
    qint64 createImageClip(const QImage& image, QString* error);
    bool pasteClip(qint64 id, SnapCoveClipboardPasteMode mode, QString* error);
    bool pasteClipWithText(qint64 id, SnapCoveClipboardPasteMode mode, const QString& overrideText,
                           QString* error);
    bool copyClip(qint64 id, QString* error);
    bool copyTextToClipboard(const QString& text, QString* error) const;
    bool deleteClip(qint64 id, QString* error);
    bool updateClip(qint64 id, const QString& text, const QString& quickPasteText, QString* error);
    QString plainText(qint64 id) const;
    bool registerClipHotkey(qint64 id, const QKeySequence& sequence, QString* error);
    void unregisterClipHotkey(qint64 id);
    void reloadClipHotkeys();
    bool copyBufferToSlot(int slot, bool cut, QString* error);

    void showQuickPaste();
    void hideQuickPaste();
    void toggleQuickPaste();
    bool isQuickPasteVisible() const;
    void setQuickPasteVisible(bool visible);

    static int quickPasteHotkeyId();
    static int positionHotkeyId(int position);
    static int copyBufferHotkeyId(int slot, int action);
    static int clipHotkeyId(int index);
    static qint64 encodeClipHotkey(const QKeySequence& sequence);
    static QKeySequence decodeClipHotkey(qint64 encoded);

  signals:
    void snapCoveClipAdded(qint64 id);
    void snapCoveClipChanged();
    void snapCoveClipboardCaptured(const snapcove::SnapCoveClipboardItem& item);
    void snapCoveMonitoringChanged(bool monitoring);
    void snapCoveToast(const QString& message, bool error);
    void snapCoveQuickPasteRequested();
    void snapCoveQuickPasteHideRequested();
    void snapCovePasteFailed(const QString& error);
    void snapCoveSettingsRequested();

  private:
    void snapCoveHandleHotkey(int id);
    void snapCoveCaptureClip(const SnapCoveClipboardItem& item);
    void snapCoveRegisterStandardHotkeys();

    SnapCoveConfigServiceInterface* snapCoveConfig_ = nullptr;
    SnapCoveTranslationInterface* snapCoveTranslation_ = nullptr;
    std::unique_ptr<SnapCoveClipboardStorage> snapCoveStorage_;
    std::unique_ptr<SnapCoveClipboardPaste> snapCovePaste_;
    std::unique_ptr<SnapCoveClipboardCapture> snapCoveCapture_;
    std::unique_ptr<SnapCoveClipboardScripts> snapCoveScripts_;
    std::unique_ptr<SnapCoveClipboardHotkeys> snapCoveHotkeys_;
    QTimer* snapCoveForegroundTimer_ = nullptr;
    bool snapCoveInitialized_ = false;
    bool snapCoveMonitoringEnabled_ = true;
    bool snapCoveMonitoringPaused_ = false;
    bool snapCoveQuickPasteVisible_ = false;
    qint64 snapCoveTripCopies_ = 0;
    qint64 snapCoveTripPastes_ = 0;
    qint64 snapCoveLastCapturedId_ = -1;
    QHash<qint64, int> snapCoveClipHotkeys_;
    int snapCoveNextClipHotkeyId_ = 10000;
};

}
