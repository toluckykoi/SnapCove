// @Author      ：幸运锦鲤
// @Time        : 2026-11-12
// @version     : C++
// @Update time : 2026-12-23
// @Description : 标注图标与色块图标生成

#pragma once

#include <QColor>
#include <QIcon>
#include <QPixmap>
#include <QString>

namespace snapcove
{

QIcon snapCoveAnnotationIcon(const QString& name, const QColor& color = QColor(210, 210, 215),
                             int targetSize = 24);

// 按物理像素尺寸渲染图标，便于构建多 DPI 的高清 QIcon。
QPixmap snapCoveAnnotationPixmap(const QString& name, const QColor& color, int pixelSize);

QIcon snapCoveSwatchIcon(const QColor& fill, const QColor& border, int diameter);

QIcon snapCoveSwatchSquareIcon(const QColor& fill, const QColor& border, int size, bool rainbow);

}
