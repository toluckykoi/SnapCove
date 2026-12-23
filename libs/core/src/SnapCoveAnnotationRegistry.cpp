// @Author      ：幸运锦鲤
// @Time        : 2026-11-12
// @version     : C++
// @Update time : 2026-12-23
// @Description : 标注工具注册表实现

#include <snapcove/SnapCoveAnnotationRegistry.h>

#include <algorithm>
#include <utility>

namespace snapcove
{

SnapCoveAnnotationRegistry::SnapCoveAnnotationRegistry(QObject* parent) : QObject(parent) {}

SnapCoveAnnotationRegistry::~SnapCoveAnnotationRegistry() = default;

bool SnapCoveAnnotationRegistry::registerTool(const SnapCoveAnnotationToolDescriptor& tool,
                                              SnapCoveAnnotationToolFactory factory, QString* error)
{
    if (tool.id.isEmpty() || tool.displayNameKey.isEmpty())
    {
        if (error)
        {
            *error = QStringLiteral("标注工具描述符不完整: %1").arg(tool.id);
        }
        return false;
    }
    if (!factory)
    {
        if (error)
        {
            *error = QStringLiteral("标注工具缺少工厂: %1").arg(tool.id);
        }
        return false;
    }
    if (snapCoveTools_.contains(tool.id))
    {
        if (error)
        {
            *error = QStringLiteral("标注工具 ID 重复: %1").arg(tool.id);
        }
        return false;
    }
    Entry entry;
    entry.descriptor = tool;
    entry.factory = std::move(factory);
    snapCoveTools_.insert(tool.id, std::move(entry));
    return true;
}

QVector<SnapCoveAnnotationToolDescriptor> SnapCoveAnnotationRegistry::tools() const
{
    QVector<SnapCoveAnnotationToolDescriptor> tools;
    tools.reserve(snapCoveTools_.size());
    for (auto it = snapCoveTools_.cbegin(); it != snapCoveTools_.cend(); ++it)
    {
        tools.append(it.value().descriptor);
    }
    std::sort(tools.begin(), tools.end(),
              [](const auto& left, const auto& right)
              {
                  if (left.order != right.order)
                  {
                      return left.order < right.order;
                  }
                  return left.id < right.id;
              });
    return tools;
}

std::unique_ptr<SnapCoveAnnotationToolInterface>
SnapCoveAnnotationRegistry::createTool(const QString& id) const
{
    const auto it = snapCoveTools_.constFind(id);
    if (it == snapCoveTools_.constEnd() || !it.value().factory)
    {
        return nullptr;
    }
    return it.value().factory();
}

}
