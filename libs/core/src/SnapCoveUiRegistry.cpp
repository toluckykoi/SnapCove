// @Author      ：幸运锦鲤
// @Time        : 2026-11-12
// @version     : C++
// @Update time : 2026-12-23
// @Description : UI 注册表实现

#include <snapcove/SnapCoveUiRegistry.h>

#include <snapcove/SnapCoveLog.h>

#include <algorithm>

namespace snapcove
{

SnapCoveUiRegistry::SnapCoveUiRegistry(QObject* parent) : QObject(parent) {}

SnapCoveUiRegistry::~SnapCoveUiRegistry() = default;

bool SnapCoveUiRegistry::registerSettingsPage(const SnapCoveSettingsPageDescriptor& page,
                                              QString* error)
{
    if (page.id.isEmpty() || page.titleKey.isEmpty() || !page.factory)
    {
        if (error)
        {
            *error = QStringLiteral("设置页描述符不完整: %1").arg(page.id);
        }
        return false;
    }
    if (snapCoveSettingsPages_.contains(page.id))
    {
        if (error)
        {
            *error = QStringLiteral("设置页 ID 重复: %1").arg(page.id);
        }
        return false;
    }
    snapCoveSettingsPages_.insert(page.id, page);
    SNAPCOVE_LOG_INFO(logcategory::Ui, QStringLiteral("注册设置页: %1").arg(page.id));
    return true;
}

QVector<SnapCoveSettingsPageDescriptor> SnapCoveUiRegistry::settingsPages() const
{
    QVector<SnapCoveSettingsPageDescriptor> pages;
    pages.reserve(snapCoveSettingsPages_.size());
    for (auto it = snapCoveSettingsPages_.cbegin(); it != snapCoveSettingsPages_.cend(); ++it)
    {
        pages.append(it.value());
    }
    std::sort(pages.begin(), pages.end(),
              [](const auto& left, const auto& right)
              {
                  if (left.order != right.order)
                  {
                      return left.order < right.order;
                  }
                  return left.id < right.id;
              });
    return pages;
}

bool SnapCoveUiRegistry::registerTrayAction(const QString& actionId, int order, QString* error)
{
    if (actionId.isEmpty())
    {
        if (error)
        {
            *error = QStringLiteral("托盘动作 ID 为空");
        }
        return false;
    }
    for (const TrayEntry& entry : snapCoveTrayEntries_)
    {
        if (entry.actionId == actionId)
        {
            if (error)
            {
                *error = QStringLiteral("托盘动作重复: %1").arg(actionId);
            }
            return false;
        }
    }
    snapCoveTrayEntries_.append(TrayEntry{actionId, order});
    return true;
}

QVector<QString> SnapCoveUiRegistry::trayActions() const
{
    QVector<TrayEntry> entries = snapCoveTrayEntries_;
    std::sort(entries.begin(), entries.end(),
              [](const TrayEntry& left, const TrayEntry& right)
              {
                  if (left.order != right.order)
                  {
                      return left.order < right.order;
                  }
                  return left.actionId < right.actionId;
              });

    QVector<QString> ids;
    ids.reserve(entries.size());
    for (const TrayEntry& entry : entries)
    {
        ids.append(entry.actionId);
    }
    return ids;
}

}
