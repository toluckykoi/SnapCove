// @Author      ：幸运锦鲤
// @Time        : 2026-11-30
// @version     : C++
// @Update time : 2026-12-23
// @Description : 剪贴板快捷操作热键管理

#pragma once

#include <QKeySequence>
#include <QObject>
#include <QString>

#include <QVector>

namespace snapcove
{

class SnapCoveClipboardHotkeys final : public QObject
{
    Q_OBJECT

  public:
    explicit SnapCoveClipboardHotkeys(QObject* parent = nullptr);
    ~SnapCoveClipboardHotkeys() override;

    bool initialize(QString* error);
    void shutdown();

    bool registerHotkey(int id, const QKeySequence& sequence, QString* error);
    void unregisterHotkey(int id);
    void unregisterAll();
    QVector<int> registeredIds() const;

  signals:
    void snapCoveHotkeyPressed(int id);

  private:
    static qintptr snapCoveWindowProc(void* window, unsigned int message, quintptr wParam,
                                      qintptr lParam);

    struct Private;
    Private* snapCovePrivate_ = nullptr;
};

}
