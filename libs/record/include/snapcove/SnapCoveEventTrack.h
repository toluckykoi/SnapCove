// @Author      ：幸运锦鲤
// @Time        : 2026-11-17
// @version     : C++
// @Update time : 2026-12-23
// @Description : 输入事件轨道快照与写入

#pragma once

#include <snapcove/SnapCoveRecordTypes.h>

#include <QMutex>
#include <QString>
#include <QVector>

namespace snapcove
{

struct SnapCoveEventTrackSnapshot
{
    QVector<SnapCoveTrackEvent> moves;
    QVector<SnapCoveTrackEvent> actions;
    QVector<SnapCoveTrackEvent> keys;
};

class SnapCoveEventTrackWriter final
{
  public:
    static constexpr qint64 snapCoveMoveSampleIntervalMs = 10;
    static constexpr int snapCoveMaxStoredMoves = 250000;

    void append(const SnapCoveTrackEvent& event);

    bool writeMouseJson(const QString& directory, int segmentIndex, QString* error = nullptr) const;
    bool writeKeyboardJson(const QString& directory, int segmentIndex,
                           QString* error = nullptr) const;

    void clear();
    bool isEmpty() const;
    int count() const;

    bool latestMoveAt(qint64 timestampMs, SnapCoveTrackEvent* out) const;
    QVector<SnapCoveTrackEvent> actionEventsBetween(qint64 fromMs, qint64 toMs) const;
    QVector<SnapCoveTrackEvent> moveEventsBetween(qint64 fromMs, qint64 toMs) const;

    SnapCoveEventTrackSnapshot snapshot() const;

    static bool latestMoveIn(const SnapCoveEventTrackSnapshot& snapshot, qint64 timestampMs,
                             SnapCoveTrackEvent* out);
    static QVector<SnapCoveTrackEvent> actionsIn(const SnapCoveEventTrackSnapshot& snapshot,
                                                 qint64 fromMs, qint64 toMs);
    static QVector<SnapCoveTrackEvent> movesIn(const SnapCoveEventTrackSnapshot& snapshot,
                                               qint64 fromMs, qint64 toMs);

  private:
    void snapCoveAppendMoveLocked(const SnapCoveTrackEvent& event);
    void snapCoveCompactMovesLocked();

    mutable QMutex snapCoveMutex_;
    QVector<SnapCoveTrackEvent> snapCoveMoves_;
    QVector<SnapCoveTrackEvent> snapCoveActions_;
    QVector<SnapCoveTrackEvent> snapCoveKeys_;
    qint64 snapCoveMoveWindowStartMs_ = -1;
};

}
