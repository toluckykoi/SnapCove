// @Author      ：幸运锦鲤
// @Time        : 2026-11-30
// @version     : C++
// @Update time : 2026-12-23
// @Description : 剪贴板文本大小写与空白转换工具

#pragma once

#include <QString>

namespace snapcove
{

namespace snapCoveClipboardTransforms
{

QString upper(const QString& text);
QString lower(const QString& text);
QString capitalize(const QString& text);
QString sentenceCase(const QString& text);
QString invertCase(const QString& text);
QString trimWhitespace(const QString& text);
QString removeLineFeeds(const QString& text);
QString addLineFeeds(const QString& text, int count);
QString slugify(const QString& text);
QString camelCase(const QString& text);
QString typoglycemia(const QString& text);
QString appendCurrentTime(const QString& text);

}

}
