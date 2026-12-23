// @Author      ：幸运锦鲤
// @Time        : 2026-12-11
// @version     : C++
// @Update time : 2026-12-23
// @Description : 进程内存裁剪辅助实现

#include <snapcove/SnapCoveMemory.h>

#include <QtGlobal>

#if defined(Q_OS_WIN)
#include <windows.h>
#elif defined(Q_OS_MACOS)
#include <malloc/malloc.h>
#elif defined(Q_OS_LINUX)

#include <malloc.h>
#endif

namespace snapcove
{

void snapCoveTrimProcessMemory()
{
#if defined(Q_OS_WIN)

    SetProcessWorkingSetSize(GetCurrentProcess(), static_cast<SIZE_T>(-1), static_cast<SIZE_T>(-1));
#elif defined(Q_OS_MACOS)

    malloc_zone_pressure_relief(nullptr, 0);
#elif defined(Q_OS_LINUX) && defined(__GLIBC__)

    malloc_trim(0);
#endif
}

}
