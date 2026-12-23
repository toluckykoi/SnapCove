// @Author      ：幸运锦鲤
// @Time        : 2026-11-12
// @version     : C++
// @Update time : 2026-12-23
// @Description : 控制台编码选择与输出工具

#pragma once

#include <QByteArray>
#include <QString>

namespace snapcove
{

enum class SnapCoveConsoleEncoding
{
    Utf16Console,
    CodePage,
    Utf8,
};

struct SnapCoveConsoleEncodingChoice
{
    SnapCoveConsoleEncoding encoding = SnapCoveConsoleEncoding::Utf8;
    unsigned int codePage = 0;
};

SnapCoveConsoleEncodingChoice snapCoveChooseConsoleEncoding(bool isRealConsole,
                                                            const QByteArray& override);

class SnapCoveConsole final
{
  public:
    static void writeStdout(const QString& text);
    static void writeStderr(const QString& text);

  private:
    SnapCoveConsole() = delete;
};

}
