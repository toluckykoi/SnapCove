// @Author      ：幸运锦鲤
// @Time        : 2026-12-20
// @version     : C++
// @Update time : 2026-12-23
// @Description : 预览 HTML 清洗与字体辅助

#pragma once

#include <QString>

class QTextEdit;

namespace snapcove
{

QString snapCovePreviewFontFamily();
QString snapCovePreviewFixedFontFamily();
QString snapCoveSanitizePreviewHtml(const QString& html);
void snapCoveResetPreviewFormat(QTextEdit* edit);

}
