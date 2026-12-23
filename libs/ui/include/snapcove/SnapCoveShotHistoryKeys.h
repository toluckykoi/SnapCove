// @Author      ：幸运锦鲤
// @Time        : 2026-12-22
// @version     : C++
// @Update time : 2026-12-23
// @Description : 截图历史浏览快捷键辅助

#pragma once

#include <snapcove/SnapCoveHistoryTypes.h>

#include <QKeySequence>
#include <QString>
#include <QVector>
#include <QtGlobal>

namespace snapcove
{

qint64 snapCoveShotHistoryTargetRecordId(const QVector<qint64>& recordIdsNewestFirst,
                                         qint64 currentRecordId, int delta);
QString snapCoveShotHistoryKeyHint(const QKeySequence& previous, const QKeySequence& next);
QVector<SnapCoveHistoryRecord> snapCoveShotHistoryBrowseRecords(
    const QVector<SnapCoveHistoryRecord>& records, int limit);

} // namespace snapcove
