// @Author      ：幸运锦鲤
// @Time        : 2026-12-27
// @version     : C++
// @Update time : 2026-12-27
// @Description : Linux 启动前置光标主题/尺寸环境解析

#pragma once

#include <QString>

namespace snapcove
{

// 在构造 QApplication 之前调用（Linux/X11）：从 XSETTINGS / Xrm / GTK settings.ini /
// gsettings 依次解析光标主题与尺寸，并写入 XCURSOR_THEME / XCURSOR_SIZE（已有环境变量不覆盖）。
// 返回解析结果摘要，供日志初始化后记录。
QString snapCoveApplyLinuxCursorEnvironment();

// 返回上一次解析结果摘要（未解析时为空）。
QString snapCoveLinuxCursorEnvironmentReport();

}
