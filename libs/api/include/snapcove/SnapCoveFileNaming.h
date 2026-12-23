// @Author      ：幸运锦鲤
// @Time        : 2026-11-12
// @version     : C++
// @Update time : 2026-12-23
// @Description : 输出文件名模板解析、清洗与路径生成工具

#pragma once

#include <QDateTime>
#include <QString>

namespace snapcove
{

namespace outputconfig
{
inline constexpr const char* Directory = "snapcove.output.directory";
inline constexpr const char* Format = "snapcove.output.format";
inline constexpr const char* Quality = "snapcove.output.quality";
inline constexpr const char* FilenameTemplate = "snapcove.output.filenameTemplate";
inline constexpr const char* ConflictPolicy = "snapcove.output.conflictPolicy";
inline constexpr const char* QuickSave = "snapcove.output.quickSave";
inline constexpr const char* AutoSave = "snapcove.output.autoSave";
inline constexpr const char* CopyAfterSave = "snapcove.output.copyAfterSave";
inline constexpr const char* OpenFolderAfterSave = "snapcove.output.openFolderAfterSave";
inline constexpr const char* AddToHistory = "snapcove.output.addToHistory";
}

struct SnapCoveFileNameContext
{
    QDateTime timestamp = QDateTime::currentDateTime();
    QString sourceId;
    int width = 0;
    int height = 0;
    int counter = 1;
};

QString snapCoveSanitizeFileStem(const QString& text);

QString snapCoveExpandFileNameTemplate(const QString& templateText,
                                       const SnapCoveFileNameContext& context, QString* warning);

QString snapCoveResolveOutputPath(const QString& directory, const QString& templateText,
                                  const QString& extension, const QString& conflictPolicy,
                                  const SnapCoveFileNameContext& context, QString* error);

}
