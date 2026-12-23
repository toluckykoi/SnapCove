// @Author      ：幸运锦鲤
// @Time        : 2026-11-17
// @version     : C++
// @Update time : 2026-12-23
// @Description : 输入事件轨道快照与写入实现

#include <snapcove/SnapCoveEventTrack.h>

#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>

#include <algorithm>
#include <iterator>

namespace snapcove
{

namespace
{

QJsonObject snapCoveEventToJson(const SnapCoveTrackEvent& event)
{
    QJsonObject object;
    object.insert(QStringLiteral("t"), double(event.timestampMs));
    switch (event.type)
    {
    case SnapCoveTrackEvent::Type::MouseMove:
        object.insert(QStringLiteral("type"), QStringLiteral("move"));
        object.insert(QStringLiteral("x"), event.x);
        object.insert(QStringLiteral("y"), event.y);
        break;
    case SnapCoveTrackEvent::Type::MouseDown:
        object.insert(QStringLiteral("type"), QStringLiteral("down"));
        object.insert(QStringLiteral("x"), event.x);
        object.insert(QStringLiteral("y"), event.y);
        object.insert(QStringLiteral("button"), event.button);
        break;
    case SnapCoveTrackEvent::Type::MouseUp:
        object.insert(QStringLiteral("type"), QStringLiteral("up"));
        object.insert(QStringLiteral("x"), event.x);
        object.insert(QStringLiteral("y"), event.y);
        object.insert(QStringLiteral("button"), event.button);
        break;
    case SnapCoveTrackEvent::Type::Wheel:
        object.insert(QStringLiteral("type"), QStringLiteral("wheel"));
        object.insert(QStringLiteral("x"), event.x);
        object.insert(QStringLiteral("y"), event.y);
        object.insert(QStringLiteral("delta"), event.button);
        break;
    case SnapCoveTrackEvent::Type::KeyDown:
        object.insert(QStringLiteral("type"), QStringLiteral("keydown"));
        object.insert(QStringLiteral("key"), event.key);
        break;
    case SnapCoveTrackEvent::Type::KeyUp:
        object.insert(QStringLiteral("type"), QStringLiteral("keyup"));
        object.insert(QStringLiteral("key"), event.key);
        break;
    }
    return object;
}

bool snapCoveWriteJson(const QString& path, const QJsonArray& array, QString* error)
{
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Text))
    {
        if (error)
        {
            *error = QStringLiteral("无法创建事件文件: %1").arg(path);
        }
        return false;
    }
    QJsonDocument document(array);
    const QByteArray body = document.toJson(QJsonDocument::Compact);
    if (file.write(body) != body.size() || !file.flush() || file.error() != QFileDevice::NoError)
    {
        if (error)
        {
            *error = QStringLiteral("事件文件写入失败: %1").arg(path);
        }
        file.close();
        QFile::remove(path);
        return false;
    }
    return true;
}

}

void SnapCoveEventTrackWriter::append(const SnapCoveTrackEvent& event)
{
    QMutexLocker locker(&snapCoveMutex_);
    switch (event.type)
    {
    case SnapCoveTrackEvent::Type::MouseMove:
        snapCoveAppendMoveLocked(event);
        break;
    case SnapCoveTrackEvent::Type::KeyDown:
    case SnapCoveTrackEvent::Type::KeyUp:
        snapCoveKeys_.append(event);
        break;
    default:
        snapCoveActions_.append(event);
        break;
    }
}

void SnapCoveEventTrackWriter::snapCoveAppendMoveLocked(const SnapCoveTrackEvent& event)
{
    if (!snapCoveMoves_.isEmpty())
    {
        const SnapCoveTrackEvent& last = snapCoveMoves_.last();
        if (event.x == last.x && event.y == last.y)
        {
            return;
        }
        if (event.timestampMs < last.timestampMs)
        {
            return;
        }
        if (snapCoveMoveWindowStartMs_ >= 0 &&
            event.timestampMs - snapCoveMoveWindowStartMs_ < snapCoveMoveSampleIntervalMs)
        {
            if (snapCoveMoves_.size() == 1 &&
                snapCoveMoves_.last().timestampMs == snapCoveMoveWindowStartMs_)
            {
                snapCoveMoves_.append(event);
            }
            else
            {
                snapCoveMoves_.last() = event;
            }
            return;
        }
    }

    snapCoveMoves_.append(event);
    snapCoveMoveWindowStartMs_ = event.timestampMs;
    if (snapCoveMoves_.size() > snapCoveMaxStoredMoves)
    {
        snapCoveCompactMovesLocked();
    }
}

void SnapCoveEventTrackWriter::snapCoveCompactMovesLocked()
{
    const int total = snapCoveMoves_.size();
    if (total <= 1)
    {
        return;
    }
    const int target = std::max(1, snapCoveMaxStoredMoves * 3 / 4);
    const qint64 firstTimestamp = snapCoveMoves_.first().timestampMs;
    const qint64 span = std::max<qint64>(0, snapCoveMoves_.last().timestampMs - firstTimestamp);
    const qint64 bucketMs = std::max<qint64>(1, (span + target - 1) / target);

    int writeIndex = 0;
    qint64 currentBucket = -1;
    for (int readIndex = 0; readIndex < total; ++readIndex)
    {
        const SnapCoveTrackEvent& current = snapCoveMoves_.at(readIndex);
        const qint64 bucket = (current.timestampMs - firstTimestamp) / bucketMs;
        const bool keep = readIndex == 0 || readIndex == total - 1 || bucket != currentBucket;
        if (!keep)
        {
            continue;
        }
        if (writeIndex != readIndex)
        {
            snapCoveMoves_[writeIndex] = current;
        }
        ++writeIndex;
        currentBucket = bucket;
    }
    snapCoveMoves_.resize(writeIndex);
}

SnapCoveEventTrackSnapshot SnapCoveEventTrackWriter::snapshot() const
{
    QMutexLocker locker(&snapCoveMutex_);
    SnapCoveEventTrackSnapshot snapshot;
    snapshot.moves = snapCoveMoves_;
    snapshot.actions = snapCoveActions_;
    snapshot.keys = snapCoveKeys_;
    return snapshot;
}

bool SnapCoveEventTrackWriter::latestMoveIn(const SnapCoveEventTrackSnapshot& snapshot,
                                            qint64 timestampMs, SnapCoveTrackEvent* out)
{
    const auto& moves = snapshot.moves;
    const auto it =
        std::upper_bound(moves.cbegin(), moves.cend(), timestampMs,
                         [](qint64 ts, const SnapCoveTrackEvent& e) { return ts < e.timestampMs; });
    if (it == moves.cbegin())
    {
        return false;
    }
    if (out)
    {
        *out = *std::prev(it);
    }
    return true;
}

QVector<SnapCoveTrackEvent>
SnapCoveEventTrackWriter::movesIn(const SnapCoveEventTrackSnapshot& snapshot, qint64 fromMs,
                                  qint64 toMs)
{
    const auto& moves = snapshot.moves;
    const auto first =
        std::lower_bound(moves.cbegin(), moves.cend(), fromMs,
                         [](const SnapCoveTrackEvent& e, qint64 ts) { return e.timestampMs < ts; });
    const auto last =
        std::lower_bound(first, moves.cend(), toMs,
                         [](const SnapCoveTrackEvent& e, qint64 ts) { return e.timestampMs < ts; });
    return QVector<SnapCoveTrackEvent>(first, last);
}

QVector<SnapCoveTrackEvent>
SnapCoveEventTrackWriter::actionsIn(const SnapCoveEventTrackSnapshot& snapshot, qint64 fromMs,
                                    qint64 toMs)
{
    const auto bounded = [fromMs, toMs](const QVector<SnapCoveTrackEvent>& src)
    {
        const auto first = std::lower_bound(src.cbegin(), src.cend(), fromMs,
                                            [](const SnapCoveTrackEvent& e, qint64 ts)
                                            { return e.timestampMs < ts; });
        const auto last =
            std::lower_bound(first, src.cend(), toMs, [](const SnapCoveTrackEvent& e, qint64 ts)
                             { return e.timestampMs < ts; });
        return std::make_pair(first, last);
    };
    const auto [actionsFirst, actionsLast] = bounded(snapshot.actions);
    const auto [keysFirst, keysLast] = bounded(snapshot.keys);
    QVector<SnapCoveTrackEvent> events;
    events.reserve(int(actionsLast - actionsFirst) + int(keysLast - keysFirst));
    std::merge(actionsFirst, actionsLast, keysFirst, keysLast, std::back_inserter(events),
               [](const SnapCoveTrackEvent& a, const SnapCoveTrackEvent& b)
               { return a.timestampMs < b.timestampMs; });
    return events;
}

bool SnapCoveEventTrackWriter::writeMouseJson(const QString& directory, int segmentIndex,
                                              QString* error) const
{
    if (error)
    {
        error->clear();
    }
    const SnapCoveEventTrackSnapshot snapshot = this->snapshot();

    QJsonArray moves;
    for (const SnapCoveTrackEvent& event : snapshot.moves)
    {
        moves.append(snapCoveEventToJson(event));
    }
    QJsonArray clicks;
    for (const SnapCoveTrackEvent& event : snapshot.actions)
    {
        clicks.append(snapCoveEventToJson(event));
    }

    if (!QDir().mkpath(directory))
    {
        if (error)
        {
            *error = QStringLiteral("无法创建录制目录: %1").arg(directory);
        }
        return false;
    }
    const QDir targetDir(directory);
    const QString movesPath =
        targetDir.filePath(QStringLiteral("mousemoves-%1.json").arg(segmentIndex));
    const QString clicksPath =
        targetDir.filePath(QStringLiteral("mouseclicks-%1.json").arg(segmentIndex));
    const bool movesOk = snapCoveWriteJson(movesPath, moves, error);
    QString clicksError;
    const bool clicksOk = snapCoveWriteJson(clicksPath, clicks, error ? &clicksError : nullptr);
    if (!movesOk && !clicksOk && error)
    {
        *error = QStringLiteral("%1; %2").arg(*error, clicksError);
    }
    else if (!clicksOk && error && error->isEmpty())
    {
        *error = clicksError;
    }
    return movesOk && clicksOk;
}

bool SnapCoveEventTrackWriter::writeKeyboardJson(const QString& directory, int segmentIndex,
                                                 QString* error) const
{
    if (error)
    {
        error->clear();
    }
    const SnapCoveEventTrackSnapshot snapshot = this->snapshot();
    QJsonArray keys;
    for (const SnapCoveTrackEvent& event : snapshot.keys)
    {
        keys.append(snapCoveEventToJson(event));
    }
    if (!QDir().mkpath(directory))
    {
        if (error)
        {
            *error = QStringLiteral("无法创建录制目录: %1").arg(directory);
        }
        return false;
    }
    return snapCoveWriteJson(
        QDir(directory).filePath(QStringLiteral("keys-%1.json").arg(segmentIndex)), keys, error);
}

void SnapCoveEventTrackWriter::clear()
{
    QMutexLocker locker(&snapCoveMutex_);
    snapCoveMoves_.clear();
    snapCoveActions_.clear();
    snapCoveKeys_.clear();
    snapCoveMoveWindowStartMs_ = -1;
}

bool SnapCoveEventTrackWriter::isEmpty() const
{
    QMutexLocker locker(&snapCoveMutex_);
    return snapCoveMoves_.isEmpty() && snapCoveActions_.isEmpty() && snapCoveKeys_.isEmpty();
}

int SnapCoveEventTrackWriter::count() const
{
    QMutexLocker locker(&snapCoveMutex_);
    return snapCoveMoves_.size() + snapCoveActions_.size() + snapCoveKeys_.size();
}

bool SnapCoveEventTrackWriter::latestMoveAt(qint64 timestampMs, SnapCoveTrackEvent* out) const
{
    return latestMoveIn(snapshot(), timestampMs, out);
}

QVector<SnapCoveTrackEvent> SnapCoveEventTrackWriter::moveEventsBetween(qint64 fromMs,
                                                                        qint64 toMs) const
{
    return movesIn(snapshot(), fromMs, toMs);
}

QVector<SnapCoveTrackEvent> SnapCoveEventTrackWriter::actionEventsBetween(qint64 fromMs,
                                                                          qint64 toMs) const
{
    return actionsIn(snapshot(), fromMs, toMs);
}

}
