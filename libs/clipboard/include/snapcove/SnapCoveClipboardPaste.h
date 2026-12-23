// @Author      ：幸运锦鲤
// @Time        : 2026-11-30
// @version     : C++
// @Update time : 2026-12-23
// @Description : 剪贴板内容粘贴与定位

#pragma once

#include <snapcove/SnapCoveClipboardTypes.h>

#include <QHash>
#include <QKeySequence>
#include <QObject>
#include <QString>

namespace snapcove
{

enum class SnapCoveClipboardPasteAnchor
{
    Target,
    Caret,
    Cursor
};

class SnapCoveClipboardPaste final : public QObject
{
    Q_OBJECT

  public:
    explicit SnapCoveClipboardPaste(QObject* parent = nullptr);
    ~SnapCoveClipboardPaste() override;

    void setPasteShortcut(const QKeySequence& shortcut);
    QKeySequence pasteShortcut() const;

    void setPasteDelayMs(int milliseconds);
    void setRestoreForegroundTimeout(bool restore);
    void setPasteAnchor(SnapCoveClipboardPasteAnchor anchor);
    SnapCoveClipboardPasteAnchor pasteAnchor() const;
    void setCopyShortcut(const QKeySequence& shortcut);
    void setCutShortcut(const QKeySequence& shortcut);
    void setApplicationPasteShortcuts(const QHash<QString, QKeySequence>& shortcuts);

    bool writeToClipboard(const QVector<SnapCoveClipboardFormat>& formats, bool plainTextOnly,
                          QString* error) const;

    bool rememberForegroundWindow();
    quintptr targetWindow() const;
    void setTargetWindow(quintptr window);

    bool activateTarget(QString* error) const;
    bool sendPaste(QString* error) const;
    bool sendCopy(QString* error) const;
    bool sendCut(QString* error) const;
    bool pasteToRememberedTarget(bool sendPaste, QString* error) const;
    QString targetProcessName() const;
    bool isTargetElevated() const;
    bool isCurrentProcessElevated() const;

    static bool clipboardHasSnapCoveIgnoreMarker();
    static void clearSnapCoveIgnoreMarker();

  private:
    bool snapCoveWriteNative(const QVector<SnapCoveClipboardFormat>& formats, bool plainTextOnly,
                             QString* error) const;

    QKeySequence snapCovePasteShortcut_ = QKeySequence(QStringLiteral("Ctrl+V"));
    QKeySequence snapCoveCopyShortcut_ = QKeySequence(QStringLiteral("Ctrl+C"));
    QKeySequence snapCoveCutShortcut_ = QKeySequence(QStringLiteral("Ctrl+X"));
    QHash<QString, QKeySequence> snapCoveApplicationPasteShortcuts_;
    SnapCoveClipboardPasteAnchor snapCovePasteAnchor_ = SnapCoveClipboardPasteAnchor::Target;
    int snapCovePasteDelayMs_ = 80;
    bool snapCoveRestoreForegroundTimeout_ = true;
    quintptr snapCoveTargetWindow_ = 0;
};

}
