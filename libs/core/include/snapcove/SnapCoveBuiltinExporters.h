// @Author      ：幸运锦鲤
// @Time        : 2026-11-12
// @version     : C++
// @Update time : 2026-12-23
// @Description : 内置图片导出器注册

#pragma once

#include <QString>

namespace snapcove
{

class SnapCoveExporterRegistryInterface;

bool snapCoveRegisterBuiltinImageExporters(SnapCoveExporterRegistryInterface* registry,
                                           QString* error);

}
