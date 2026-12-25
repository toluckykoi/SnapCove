#Requires -Version 5.1

# @Author      ：幸运锦鲤
# @Time        : 2026-11-30
# @version     : powershell
# @Update time : 2026-12-21
# @Description : 配置 Windows 构建环境变量（MSVC / Windows SDK / Qt / CMake / Ninja）

if ($env:OS -ne 'Windows_NT') {
    throw 'env-windows.ps1 仅用于 Windows。Linux 构建请执行 scripts/build-linux.sh。'
}

$targetArch = 'x64'
if ($env:SNAPCOVE_TARGET_ARCH) { $targetArch = $env:SNAPCOVE_TARGET_ARCH.ToLowerInvariant() }
if ($targetArch -ne 'x64' -and $targetArch -ne 'arm64') {
    throw "SNAPCOVE_TARGET_ARCH 只接受 x64 / arm64：$targetArch"
}
$isArm64 = $targetArch -eq 'arm64'
$libArch = if ($isArm64) { 'arm64' } else { 'x64' }

if ($env:SNAPCOVE_MSVC_ROOT) { $msvcRoot = $env:SNAPCOVE_MSVC_ROOT } else { $msvcRoot = 'C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Tools\MSVC\14.44.35207' }
if ($env:SNAPCOVE_SDK_ROOT) { $sdkRoot = $env:SNAPCOVE_SDK_ROOT } else { $sdkRoot = 'C:\Program Files (x86)\Windows Kits\10' }
if ($env:SNAPCOVE_SDK_VERSION) { $sdkVersion = $env:SNAPCOVE_SDK_VERSION } else { $sdkVersion = '10.0.26100.0' }
if ($env:SNAPCOVE_QT_ROOT) { $qtRoot = $env:SNAPCOVE_QT_ROOT } else { $qtRoot = 'C:\Qt\6.5.3\msvc2019_64' }
if ($env:SNAPCOVE_CMAKE_BIN) { $cmakeBin = $env:SNAPCOVE_CMAKE_BIN } else { $cmakeBin = 'C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin' }
if ($env:SNAPCOVE_NINJA_BIN) { $ninjaBin = $env:SNAPCOVE_NINJA_BIN } else { $ninjaBin = 'C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\Common7\IDE\CommonExtensions\Microsoft\CMake\Ninja' }

$hostCandidates = if ($isArm64) { @('Hostarm64\arm64', 'Hostx64\arm64') } else { @('Hostx64\x64') }
$msvcBin = $null
foreach ($candidate in $hostCandidates) {
    if (Test-Path -LiteralPath (Join-Path $msvcRoot "bin\$candidate\cl.exe") -PathType Leaf) {
        $msvcBin = Join-Path $msvcRoot "bin\$candidate"
        break
    }
}
if (-not $msvcBin) {
    throw "在 $msvcRoot 下找不到可用的 MSVC 编译器（目标 $targetArch，尝试：$($hostCandidates -join ', ')）"
}

if (-not $isArm64) {
    # 沿用既有 x64 行为（原脚本固定 SysWOW64 cmd）；ARM64 原生会话保持系统默认 COMSPEC。
    $env:COMSPEC = 'C:\Windows\SysWOW64\cmd.exe'
}
$env:MSVC_ROOT = $msvcRoot
$env:SDK_ROOT = $sdkRoot
$env:SDK_VER = $sdkVersion
$env:QT_ROOT = $qtRoot
$env:CMAKE_BIN = $cmakeBin
$env:NINJA_BIN = $ninjaBin
$env:MSVC_BIN_DIR = $msvcBin
$env:SNAPCOVE_TARGET_ARCH = $targetArch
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
    (Join-Path $msvcRoot "lib\$libArch")
    (Join-Path $sdkRoot "Lib\$sdkVersion\ucrt\$libArch")
    (Join-Path $sdkRoot "Lib\$sdkVersion\um\$libArch")
) -join ';'

$env:PATH = (@(
    $msvcBin
    (Join-Path $sdkRoot "bin\$sdkVersion\$libArch")
    (Join-Path $qtRoot 'bin')
    $cmakeBin
    $ninjaBin
) + @($env:PATH -split ';' | Where-Object { $_ })) -join ';'
