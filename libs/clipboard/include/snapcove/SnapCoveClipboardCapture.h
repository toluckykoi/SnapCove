// @Author      ：幸运锦鲤
// @Time        : 2026-11-30
// @version     : C++
// @Update time : 2026-12-23
// @Description : 剪贴板内容捕获，监听并记录文本 / 图片等变化

#pragma once

#include <snapcove/SnapCoveClipboardTypes.h>

#include <QObject>
#include <QStringList>

namespace snapcove
{

class SnapCoveClipboardCapture final : public QObject
{
    Q_OBJECT

  public:
    explicit SnapCoveClipboardCapture(QObject* parent = nullptr);
    ~SnapCoveClipboardCapture() override;

    bool start(QString* error);
    void stop();
    bool isRunning() const;

    void setDebounceMs(int milliseconds);
    void setMaxClipBytes(qint64 bytes);
    void setIgnoreFormats(const QStringList& formats);
    void setIncludeApplications(const QStringList& patterns);
    void setExcludeApplications(const QStringList& patterns);
    void setCaptureAllFormats(bool allFormats);
    void setAdjustRtfCrc(bool adjust);
    void setDescriptionMaxChars(int maxChars);
    void setIgnoreDibApplications(const QStringList& patterns);
    void setSuppressed(bool suppressed);
    bool isSuppressed() const;

    void markNextChangeAsSelfCopy();
    void requestCaptureNow();

    static QStringList defaultIgnoredFormats();

  signals:
    void snapCoveClipboardCaptured(const snapcove::SnapCoveClipboardItem& item);
    void snapCoveClipboardCaptureSkipped(const QString& reason);
    void snapCoveClipboardCaptureFailed(const QString& reason);

  private:
    void snapCoveOnNativeClipboardUpdate();
    void snapCoveCaptureAfterDebounce();
    void snapCoveCaptureNow(bool force);
    static qintptr snapCoveWindowProc(void* window, unsigned int message, quintptr wParam,
                                      qintptr lParam);

    struct Private;
    Private* snapCovePrivate_ = nullptr;
};

}
