// @Author      ：幸运锦鲤
// @Time        : 2026-12-22
// @version     : C++
// @Update time : 2026-12-23
// @Description : 截图历史浏览快捷键辅助实现

#include <snapcove/SnapCoveShotHistoryKeys.h>

#include <QStringList>

namespace snapcove
{

qint64 snapCoveShotHistoryTargetRecordId(const QVector<qint64>& recordIdsNewestFirst,
                                         qint64 currentRecordId, int delta)
{
    if (delta == 0 || recordIdsNewestFirst.isEmpty())
    {
        return 0;
    }
    int baseIndex = -1;
    if (currentRecordId > 0)
    {
        baseIndex = recordIdsNewestFirst.indexOf(currentRecordId);
        if (baseIndex < 0)
        {
            return 0;
        }
    }
    const int targetIndex = baseIndex - delta;
    if (targetIndex < 0 || targetIndex >= recordIdsNewestFirst.size())
    {
        return 0;
    }
    return recordIdsNewestFirst.at(targetIndex);
}

QString snapCoveShotHistoryKeyHint(const QKeySequence& previous, const QKeySequence& next)
{
    QStringList parts;
    if (!previous.isEmpty())
    {
        parts.append(previous.toString(QKeySequence::NativeText));
    }
    if (!next.isEmpty())
    {
        parts.append(next.toString(QKeySequence::NativeText));
    }
    return parts.join(QStringLiteral(" / "));
}

QVector<SnapCoveHistoryRecord> snapCoveShotHistoryBrowseRecords(
    const QVector<SnapCoveHistoryRecord>& records, int limit)
{
    QVector<SnapCoveHistoryRecord> result;
    if (limit <= 0)
    {
        return result;
    }
    result.reserve(qMin(limit, records.size()));
    for (const SnapCoveHistoryRecord& record : records)
    {
        if (record.desktopPath.isEmpty() || record.selectionRect.isEmpty())
        {
            continue;
        }
        result.append(record);
        if (result.size() >= limit)
        {
            break;
        }
    }
    return result;
}

} // namespace snapcove
