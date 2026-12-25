#Requires -Version 5.1

# @Author      ：幸运锦鲤
# @Time        : 2026-11-30
# @version     : powershell
# @Update time : 2026-12-21
# @Description : 配置 Windows 构建环境变量（MSVC / Windows SDK / Qt / CMake / Ninja）

if ($env:OS -ne 'Windows_NT') {
    throw 'env-windows.ps1 仅用于 Windows。Linux 构建请执行 scripts/build-linux.sh。'
}

if ($env:SNAPCOVE_MSVC_ROOT) { $msvcRoot = $env:SNAPCOVE_MSVC_ROOT } else { $msvcRoot = 'C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Tools\MSVC\14.44.35207' }
if ($env:SNAPCOVE_SDK_ROOT) { $sdkRoot = $env:SNAPCOVE_SDK_ROOT } else { $sdkRoot = 'C:\Program Files (x86)\Windows Kits\10' }
if ($env:SNAPCOVE_SDK_VERSION) { $sdkVersion = $env:SNAPCOVE_SDK_VERSION } else { $sdkVersion = '10.0.26100.0' }
if ($env:SNAPCOVE_QT_ROOT) { $qtRoot = $env:SNAPCOVE_QT_ROOT } else { $qtRoot = 'C:\Qt\6.5.3\msvc2019_64' }
if ($env:SNAPCOVE_CMAKE_BIN) { $cmakeBin = $env:SNAPCOVE_CMAKE_BIN } else { $cmakeBin = 'C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin' }
if ($env:SNAPCOVE_NINJA_BIN) { $ninjaBin = $env:SNAPCOVE_NINJA_BIN } else { $ninjaBin = 'C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\Common7\IDE\CommonExtensions\Microsoft\CMake\Ninja' }

$env:COMSPEC = 'C:\Windows\SysWOW64\cmd.exe'
$env:MSVC_ROOT = $msvcRoot
$env:SDK_ROOT = $sdkRoot
$env:SDK_VER = $sdkVersion
$env:QT_ROOT = $qtRoot
$env:CMAKE_BIN = $cmakeBin
$env:NINJA_BIN = $ninjaBin
$env:VCToolsInstallDir = "$msvcRoot\"
$env:WindowsSdkDir = "$sdkRoot\"
$env:WindowsSDKVersion = "$sdkVersion\"

$env:INCLUDE = @(
    (Join-Path $msvcRoot 'include')
    (Join-Path $sdkRoot "Include\$sdkVersion\ucrt")
    (Join-Path $sdkRoot "Include\$sdkVersion\shared")
    (Join-Path $sdkRoot "Include\$sdkVersion\um")
    (Join-Path $sdkRoot "Include\$sdkVersion\winrt")
    (Join-Path $sdkRoot "Include\$sdkVersion\cppwinrt")
) -join ';'

$env:LIB = @(
    (Join-Path $msvcRoot 'lib\x64')
    (Join-Path $sdkRoot "Lib\$sdkVersion\ucrt\x64")
    (Join-Path $sdkRoot "Lib\$sdkVersion\um\x64")
) -join ';'

$env:PATH = (@(
    (Join-Path $msvcRoot 'bin\Hostx64\x64')
    (Join-Path $sdkRoot "bin\$sdkVersion\x64")
    (Join-Path $qtRoot 'bin')
    $cmakeBin
    $ninjaBin
) + @($env:PATH -split ';' | Where-Object { $_ })) -join ';'
