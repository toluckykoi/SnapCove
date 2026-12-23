// @Author      ：幸运锦鲤
// @Time        : 2026-11-12
// @version     : C++
// @Update time : 2026-12-23
// @Description : 标注工具注册表实现

#pragma once

#include <snapcove/SnapCoveAnnotationRegistryInterface.h>

#include <QMap>
#include <QObject>

namespace snapcove
{

class SnapCoveAnnotationRegistry final : public QObject, public SnapCoveAnnotationRegistryInterface
{
    Q_OBJECT

  public:
    explicit SnapCoveAnnotationRegistry(QObject* parent = nullptr);
    ~SnapCoveAnnotationRegistry() override;

    bool registerTool(const SnapCoveAnnotationToolDescriptor& tool,
                      SnapCoveAnnotationToolFactory factory, QString* error) override;
    QVector<SnapCoveAnnotationToolDescriptor> tools() const override;
    std::unique_ptr<SnapCoveAnnotationToolInterface> createTool(const QString& id) const override;

  private:
    struct Entry
    {
        SnapCoveAnnotationToolDescriptor descriptor;
        SnapCoveAnnotationToolFactory factory;
    };

    QMap<QString, Entry> snapCoveTools_;
};

}
