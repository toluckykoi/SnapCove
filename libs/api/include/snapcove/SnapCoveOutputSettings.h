// @Author      ：幸运锦鲤
// @Time        : 2026-11-12
// @version     : C++
// @Update time : 2026-12-23
// @Description : 输出目录与保存过滤器等输出设置辅助函数

#pragma once

#include <snapcove/SnapCoveFileNaming.h>

#include <QImage>
#include <QString>

class QWidget;

namespace snapcove
{

class SnapCoveConfigServiceInterface;
class SnapCoveOutputServiceInterface;
class SnapCoveTranslationInterface;

QString snapCoveDefaultOutputDirectory();

bool snapCoveIsLegacyDefaultOutputDirectory(const QString& directory);

QString snapCoveSaveImageFilter(const SnapCoveTranslationInterface* translation);

QString snapCoveSaveFilterSuffix(const QString& selectedFilter);

bool snapCoveQuickSaveImage(SnapCoveOutputServiceInterface* output,
                            SnapCoveConfigServiceInterface* config, const QImage& image,
                            const QString& sourceId, QString* savedPath, QString* error);

}
