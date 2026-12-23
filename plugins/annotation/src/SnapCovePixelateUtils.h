// @Author      ：幸运锦鲤
// @Time        : 2026-11-30
// @version     : C++
// @Update time : 2026-12-23
// @Description : 马赛克模糊处理工具

#pragma once

#include <QImage>

namespace snapcove
{

QImage snapCoveBoxBlur(QImage image, int radius);
QImage snapCoveBlurRegion(const QImage& region, int radius);

}
