// @Author      ：幸运锦鲤
// @Time        : 2026-11-22
// @version     : C++
// @Update time : 2026-12-23
// @Description : 选区历史管理实现

#include <snapcove/SnapCoveSelectionHistory.h>

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>

#include <algorithm>

namespace snapcove
{

namespace
{

constexpr int snapCoveSelectionHistoryVersion = 1;

}

void SnapCoveSelectionHistory::setCapacity(int capacity)
{
    snapCoveCapacity_ = std::clamp(capacity, 0, 99999);
    if (snapCoveCapacity_ == 0)
    {
        const bool hadItems = !snapCoveItems_.isEmpty();
        if (hadItems)
        {
            snapCoveItems_.clear();
            snapCoveCursor_.setCount(0);
            save();
        }
        return;
    }
    int removed = 0;
    while (snapCoveItems_.size() > snapCoveCapacity_)
    {
        snapCoveItems_.removeFirst();
        ++removed;
    }
    snapCoveCursor_.setCount(snapCoveItems_.size());
    if (removed > 0)
    {
        save();
    }
}

int SnapCoveSelectionHistory::capacity() const
{
    return snapCoveCapacity_;
}

void SnapCoveSelectionHistory::push(const QRect& physical)
{
    if (snapCoveCapacity_ <= 0 || physical.isEmpty())
    {
        return;
    }
    if (snapCoveItems_.isEmpty() || snapCoveItems_.last() != physical)
    {
        snapCoveItems_.append(physical);
        while (snapCoveItems_.size() > snapCoveCapacity_)
        {
            snapCoveItems_.removeFirst();
        }
        save();
    }
    snapCoveCursor_.setCount(snapCoveItems_.size());
    snapCoveCursor_.reset();
}

bool SnapCoveSelectionHistory::isEmpty() const
{
    return snapCoveItems_.isEmpty();
}

int SnapCoveSelectionHistory::size() const
{
    return snapCoveItems_.size();
}

int SnapCoveSelectionHistory::index() const
{
    return snapCoveCursor_.index();
}

void SnapCoveSelectionHistory::setIndex(int index)
{
    snapCoveCursor_.setIndex(index);
}

void SnapCoveSelectionHistory::reset()
{
    snapCoveCursor_.reset();
}

bool SnapCoveSelectionHistory::step(int delta, int* newIndex)
{
    return snapCoveCursor_.step(delta, newIndex);
}

QRect SnapCoveSelectionHistory::at(int index) const
{
    if (index >= 0 || snapCoveItems_.isEmpty())
    {
        return {};
    }
    const int dataIndex = snapCoveItems_.size() + index;
    if (dataIndex < 0 || dataIndex >= snapCoveItems_.size())
    {
        return {};
    }
    return snapCoveItems_.at(dataIndex);
}

void SnapCoveSelectionHistory::clear(QString* error)
{
    snapCoveItems_.clear();
    snapCoveCursor_.setCount(0);
    save(error);
}

void SnapCoveSelectionHistory::setStorePath(const QString& path)
{
    const QString normalized = path.trimmed().isEmpty() ? QString() : QDir::cleanPath(path);
    if (snapCoveStorePath_ == normalized)
    {
        return;
    }
    snapCoveStorePath_ = normalized;
    if (!snapCoveStorePath_.isEmpty())
    {
        load();
    }
}

QString SnapCoveSelectionHistory::storePath() const
{
    return snapCoveStorePath_;
}

bool SnapCoveSelectionHistory::load(QString* error)
{
    snapCoveItems_.clear();
    snapCoveCursor_.setCount(0);
    if (snapCoveStorePath_.isEmpty())
    {
        return true;
    }

    QFile file(snapCoveStorePath_);
    if (!file.exists())
    {
        return true;
    }
    if (!file.open(QIODevice::ReadOnly))
    {
        if (error)
        {
            *error = QStringLiteral("无法读取选区历史: %1").arg(snapCoveStorePath_);
        }
        return false;
    }

    QJsonParseError parseError;
    const QJsonDocument document = QJsonDocument::fromJson(file.readAll(), &parseError);
    if (parseError.error != QJsonParseError::NoError || !document.isObject())
    {
        if (error)
        {
            *error = QStringLiteral("选区历史格式错误: %1").arg(parseError.errorString());
        }
        return false;
    }

    const QJsonArray areas = document.object().value(QStringLiteral("areas")).toArray();
    for (const QJsonValue& value : areas)
    {
        const QJsonArray rect = value.toArray();
        if (rect.size() != 4)
        {
            continue;
        }
        const QRect area(rect.at(0).toInt(), rect.at(1).toInt(), rect.at(2).toInt(),
                         rect.at(3).toInt());
        if (area.isEmpty())
        {
            continue;
        }
        snapCoveItems_.append(area);
    }
    while (snapCoveCapacity_ > 0 && snapCoveItems_.size() > snapCoveCapacity_)
    {
        snapCoveItems_.removeFirst();
    }
    snapCoveCursor_.setCount(snapCoveItems_.size());
    return true;
}

bool SnapCoveSelectionHistory::save(QString* error) const
{
    if (snapCoveStorePath_.isEmpty())
    {
        return true;
    }

    const QFileInfo info(snapCoveStorePath_);
    if (!QDir().mkpath(info.absolutePath()))
    {
        if (error)
        {
            *error = QStringLiteral("无法创建选区历史目录: %1").arg(info.absolutePath());
        }
        return false;
    }

    QJsonArray areas;
    for (const QRect& area : snapCoveItems_)
    {
        QJsonArray rect;
        rect.append(area.x());
        rect.append(area.y());
        rect.append(area.width());
        rect.append(area.height());
        areas.append(rect);
    }
    QJsonObject root;
    root.insert(QStringLiteral("version"), snapCoveSelectionHistoryVersion);
    root.insert(QStringLiteral("areas"), areas);

    QSaveFile file(snapCoveStorePath_);
    if (!file.open(QIODevice::WriteOnly))
    {
        if (error)
        {
            *error = QStringLiteral("无法写入选区历史: %1").arg(snapCoveStorePath_);
        }
        return false;
    }
    const QByteArray payload = QJsonDocument(root).toJson(QJsonDocument::Compact);
    if (file.write(payload) != payload.size() || !file.commit())
    {
        if (error)
        {
            *error = QStringLiteral("保存选区历史失败: %1").arg(snapCoveStorePath_);
        }
        return false;
    }
    return true;
}

}
