// @Author      ：幸运锦鲤
// @Time        : 2026-11-12
// @version     : C++
// @Update time : 2026-12-23
// @Description : 标注工具接口，负责创建与恢复标注图元

#pragma once

#include <snapcove/SnapCoveAnnotationItem.h>

#include <QJsonObject>
#include <QPointF>

#include <functional>
#include <memory>

namespace snapcove
{

class SnapCoveAnnotationToolInterface
{
  public:
    virtual ~SnapCoveAnnotationToolInterface() = default;

    virtual SnapCoveAnnotationToolDescriptor descriptor() const = 0;
    virtual SnapCoveAnnotationStyle defaultStyle() const = 0;

    virtual std::unique_ptr<SnapCoveAnnotationItem>
    createItem(const SnapCoveAnnotationStyle& style) = 0;
    virtual std::unique_ptr<SnapCoveAnnotationItem>
    createItemFromJson(const QJsonObject& object) = 0;

    virtual void updateItemGeometry(SnapCoveAnnotationItem& item, const QPointF& start,
                                    const QPointF& current) = 0;

    virtual void appendPoint(SnapCoveAnnotationItem& item, const QPointF& point)
    {
        Q_UNUSED(item)
        Q_UNUSED(point)
    }

    virtual void setPreviewPoint(SnapCoveAnnotationItem& item, const QPointF& point)
    {
        Q_UNUSED(item)
        Q_UNUSED(point)
    }

    virtual void setItemSequence(SnapCoveAnnotationItem& item, int sequence)
    {
        Q_UNUSED(item)
        Q_UNUSED(sequence)
    }
};

using SnapCoveAnnotationToolFactory =
    std::function<std::unique_ptr<SnapCoveAnnotationToolInterface>()>;

}
