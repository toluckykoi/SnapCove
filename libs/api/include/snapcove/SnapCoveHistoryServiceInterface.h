// @Author      ：幸运锦鲤
// @Time        : 2026-11-12
// @version     : C++
// @Update time : 2026-12-23
// @Description : 历史记录服务接口

#pragma once

#include <snapcove/SnapCoveHistoryTypes.h>
#include <snapcove/SnapCoveService.h>

#include <QImage>
#include <QString>
#include <QVector>

namespace snapcove
{

class SnapCoveHistoryServiceInterface : public SnapCoveService
{
  public:
    ~SnapCoveHistoryServiceInterface() override = default;

    virtual bool isEnabled() const = 0;
    virtual void setEnabled(bool enabled) = 0;
    virtual QString historyDirectory() const
    {
        return {};
    }

    virtual qint64 addRecord(const QImage& image, const QString& sourceId,
                             const QString& annotationJson, QString* error) = 0;

    virtual qint64 addRecord(const QImage& image, const QString& sourceId,
                             const QString& annotationJson, const SnapCoveHistorySnapshot& snapshot,
                             QString* error)
    {
        Q_UNUSED(snapshot);
        return addRecord(image, sourceId, annotationJson, error);
    }

    virtual bool updateRecord(qint64 id, const QImage& image, const QString& annotationJson,
                              QString* error) = 0;

    virtual QVector<SnapCoveHistoryRecord> records(const QString& search, int limit, int offset,
                                                   QString* error) const = 0;
    virtual int count() const = 0;

    virtual bool removeRecord(qint64 id, QString* error) = 0;
    virtual bool clear(QString* error) = 0;

    virtual int prune(int keepCount, QString* error) = 0;

    virtual QString annotationJson(qint64 id) const = 0;
};

}
