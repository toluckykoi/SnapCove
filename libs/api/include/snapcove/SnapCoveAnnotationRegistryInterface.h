// @Author      ：幸运锦鲤
// @Time        : 2026-11-12
// @version     : C++
// @Update time : 2026-12-23
// @Description : 标注工具注册表接口

#pragma once

#include <snapcove/SnapCoveAnnotationToolInterface.h>
#include <snapcove/SnapCoveAnnotationTypes.h>
#include <snapcove/SnapCoveService.h>

#include <QString>
#include <QVector>

#include <memory>

namespace snapcove
{

class SnapCoveAnnotationRegistryInterface : public SnapCoveService
{
  public:
    ~SnapCoveAnnotationRegistryInterface() override = default;

    virtual bool registerTool(const SnapCoveAnnotationToolDescriptor& tool,
                              SnapCoveAnnotationToolFactory factory, QString* error) = 0;
    virtual QVector<SnapCoveAnnotationToolDescriptor> tools() const = 0;
    virtual std::unique_ptr<SnapCoveAnnotationToolInterface>
    createTool(const QString& id) const = 0;
};

}
