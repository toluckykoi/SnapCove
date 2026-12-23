// @Author      ：幸运锦鲤
// @Time        : 2026-11-30
// @version     : C++
// @Update time : 2026-12-23
// @Description : 剪贴板脚本化操作

#pragma once

#include <snapcove/SnapCoveClipboardTypes.h>

#include <QString>
#include <QStringList>

namespace snapcove
{

class SnapCoveClipboardScripts
{
  public:
    struct Result
    {
        bool cancel = false;
        QString text;
        QString quickPasteText;
        QString error;
    };

    bool setScripts(const QStringList& onCopy, const QStringList& onPaste,
                    QString* error = nullptr);
    bool hasCopyScripts() const;
    bool hasPasteScripts() const;

    Result processCopy(const SnapCoveClipboardItem& item) const;
    Result processPaste(const SnapCoveClipboardItem& item) const;

  private:
    Result snapCoveRun(const QStringList& scripts, const SnapCoveClipboardItem& item) const;

    QStringList snapCoveOnCopy_;
    QStringList snapCoveOnPaste_;
};

}
