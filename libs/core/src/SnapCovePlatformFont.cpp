// @Author      ：幸运锦鲤
// @Time        : 2026-11-30
// @version     : C++
// @Update time : 2026-12-23
// @Description : 获取界面字体族实现

#include <snapcove/SnapCovePlatformFont.h>

#include <QFontDatabase>
#include <QStringList>

QString snapCoveUiFontFamily()
{
#if defined(Q_OS_WIN)
    return QStringLiteral("Microsoft YaHei UI");
#elif defined(Q_OS_MACOS)
    return QStringLiteral("PingFang SC");
#elif defined(Q_OS_LINUX)
    static const QString family = []
    {
        const QStringList candidates{
            QStringLiteral("Noto Sans CJK SC"), QStringLiteral("Source Han Sans SC"),
            QStringLiteral("WenQuanYi Micro Hei"), QStringLiteral("Noto Sans CJK"),
            QStringLiteral("DejaVu Sans")};
        const QStringList families = QFontDatabase::families();
        for (const QString& candidate : candidates)
        {
            if (families.contains(candidate, Qt::CaseInsensitive))
            {
                return candidate;
            }
        }
        return QStringLiteral("Sans Serif");
    }();
    return family;
#else
    return QStringLiteral("Sans Serif");
#endif
}
