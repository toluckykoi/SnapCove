// @Author      ：幸运锦鲤
// @Time        : 2026-11-30
// @version     : C++
// @Update time : 2026-12-23
// @Description : 剪贴板条目、查询与配置类型

#pragma once

#include <QByteArray>
#include <QDateTime>
#include <QImage>
#include <QMetaType>
#include <QString>
#include <QVector>

namespace snapcove
{

inline constexpr double SnapCoveClipboardInvalidSticky = -2147483647.0;

enum class SnapCoveClipboardSticky
{
    None,
    Top,
    Last,
    ReplaceTop
};

enum class SnapCoveClipboardMove
{
    Up,
    Down,
    Top,
    Bottom
};

enum class SnapCoveClipboardPasteMode
{
    Paste,
    PastePlainText,
    CopyOnly,
    PasteKeepOrder
};

struct SnapCoveClipboardFormat
{
    QString name;
    QByteArray data;

    bool operator==(const SnapCoveClipboardFormat& other) const
    {
        return name == other.name && data == other.data;
    }
};

struct SnapCoveClipboardItem
{
    qint64 id = -1;
    QDateTime created;
    QString text;
    qint64 shortcut = 0;
    bool dontAutoDelete = false;
    quint32 crc = 0;
    bool isGroup = false;
    qint64 parentId = 0;
    QString quickPasteText;
    double clipOrder = 0.0;
    double clipGroupOrder = 0.0;
    bool globalShortcut = false;
    qint64 lastPasteDate = 0;
    double stickyClipOrder = SnapCoveClipboardInvalidSticky;
    double stickyClipGroupOrder = SnapCoveClipboardInvalidSticky;
    qint64 moveToGroupShortcut = 0;
    bool globalMoveToGroupShortcut = false;
    QString sourceApp;
    QString sourceTitle;
    QVector<SnapCoveClipboardFormat> formats;
};

struct SnapCoveClipboardQuery
{
    QString search;
    QString searchMode = QStringLiteral("simple");
    QString searchScope = QStringLiteral("all");
    qint64 parentId = -1;
    bool topLevelOnly = true;
    bool includeGroups = true;
    int limit = 500;
    int offset = 0;
    QString sort = QStringLiteral("newest");
};

struct SnapCoveClipboardStats
{
    qint64 itemCount = 0;
    qint64 groupCount = 0;
    qint64 formatCount = 0;
    qint64 dataBytes = 0;
    qint64 databaseBytes = 0;
    qint64 totalCopies = 0;
    qint64 totalPastes = 0;
    qint64 tripCopies = 0;
    qint64 tripPastes = 0;
    qint64 deletedCount = 0;
    QDateTime totalSince;
    QDateTime tripSince;
    QDateTime lastLaunchAt;
    QString lastLaunchVersion;
};

QString snapCoveClipboardTextFromFormats(const QVector<SnapCoveClipboardFormat>& formats,
                                         bool preferPlainText = true);
QString snapCoveClipboardHtmlFromFormats(const QVector<SnapCoveClipboardFormat>& formats);
QImage snapCoveClipboardImageFromFormats(const QVector<SnapCoveClipboardFormat>& formats);
bool snapCoveClipboardFormatIsText(const QString& name);
bool snapCoveClipboardFormatIsImage(const QString& name);
QString snapCoveClipboardFormatSummary(const QVector<SnapCoveClipboardFormat>& formats);
QString snapCoveClipboardShortPreview(const QString& text, int maxCharacters = 180);

}

Q_DECLARE_METATYPE(snapcove::SnapCoveClipboardItem)
Q_DECLARE_METATYPE(snapcove::SnapCoveClipboardFormat)
