# @Author      ：幸运锦鲤
# @Time        : 2026-12-23
# @version     : powershell
# @Update time : 2026-12-23
# @Description : SnapCove Windows CI 构建：探测 VS/SDK/Qt 路径 + 安装 NSIS + 正式构建 + 打包（GitHub Actions windows-2022 用）

$ErrorActionPreference = 'Stop'
$Root = (Resolve-Path (Join-Path $PSScriptRoot '../..')).Path
Set-Location $Root

$Jobs = 4
if ($env:JOBS) { $Jobs = [int]$env:JOBS }

# ---- 1. NSIS（打包 exe 安装包用；缺失时仅跳过 NSIS，ZIP 仍可产出）----
if (-not (Get-Command makensis.exe -ErrorAction SilentlyContinue)) {
    winget install --id NSIS.NSIS --silent --accept-package-agreements --accept-source-agreements
}
$nsis = Get-ChildItem "$env:LOCALAPPDATA\Programs\NSIS\makensis.exe" -ErrorAction SilentlyContinue
if ($nsis) { $env:PATH = "$($nsis.DirectoryName);$env:PATH" }

# ---- 2. 安装 Qt 6.5.3 (msvc2019_64) ----
pip install --quiet aqtinstall
$QtRoot = Join-Path $Root 'qt'
if (-not (Test-Path (Join-Path $QtRoot '6.5.3\msvc2019_64\lib\cmake\Qt6\Qt6Config.cmake'))) {
    aqt install-qt windows desktop 6.5.3 win64_msvc2019_64 `
        -O $QtRoot `
        -m qtmultimedia qtsvg qtimageformats qttranslations
}
$env:QT_ROOT = Join-Path $QtRoot '6.5.3\msvc2019_64'

# ---- 3. 用 vswhere 探测 VS2022 BuildTools 与 Windows SDK ----
$vswhere = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
if (-not (Test-Path $vswhere)) { throw "找不到 vswhere.exe" }
$install = & $vswhere -latest -products * `
    -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 `
    -property installationPath | Select-Object -First 1
if (-not $install) { throw "未安装 VS2022 VC++ 工具集" }
$msvc = Get-ChildItem "$install\VC\Tools\MSVC" -Directory |
    Sort-Object Name -Descending | Select-Object -First 1
if (-not $msvc) { throw "找不到 VC\Tools\MSVC 目录" }

$sdkVer = (Get-ChildItem "${env:ProgramFiles(x86)}\Windows Kits\10\Lib" -Directory |
    Where-Object { $_.Name -match '^\d+\.\d+\.\d+\.\d+$' } |
    Sort-Object Name -Descending | Select-Object -First 1).Name
if (-not $sdkVer) { throw "找不到 Windows SDK" }
$sdkRoot = "${env:ProgramFiles(x86)}\Windows Kits\10"

$cmakeBin = "$install\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin"
$ninjaBin  = "$install\Common7\IDE\CommonExtensions\Microsoft\CMake\Ninja"

# ---- 4. 设置与 scripts/env-windows.ps1 一致的环境变量 ----
$env:MSVC_ROOT = $msvc.FullName
$env:SDK_ROOT  = $sdkRoot
$env:SDK_VER   = $sdkVer
$env:CMAKE_BIN = $cmakeBin
$env:NINJA_BIN = $ninjaBin
$env:COMSPEC   = 'C:\Windows\SysWOW64\cmd.exe'
$env:VCToolsInstallDir  = "$($msvc.FullName)\"
$env:WindowsSdkDir      = "$sdkRoot\"
$env:WindowsSDKVersion  = "$sdkVer\"
$env:INCLUDE = @(
    "$($msvc.FullName)\include"
    "$sdkRoot\Include\$sdkVer\ucrt"
    "$sdkRoot\Include\$sdkVer\shared"
    "$sdkRoot\Include\$sdkVer\um"
    "$sdkRoot\Include\$sdkVer\winrt"
    "$sdkRoot\Include\$sdkVer\cppwinrt"
) -join ';'
$env:LIB = @(
    "$($msvc.FullName)\lib\x64"
    "$sdkRoot\Lib\$sdkVer\ucrt\x64"
    "$sdkRoot\Lib\$sdkVer\um\x64"
) -join ';'
$env:PATH = (@(
    "$($msvc.FullName)\bin\Hostx64\x64"
    "$sdkRoot\bin\$sdkVer\x64"
    $env:QT_ROOT + '\bin'
    $cmakeBin
    $ninjaBin
) + @($env:PATH -split ';' | Where-Object { $_ })) -join ';'

# ---- 5. 构建 + 打包（复用本地脚本；项目路径为纯 ASCII，跳过 subst 分支）----
& scripts\build-windows.ps1 -Package -Jobs $Jobs
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

# ---- 6. 收集产物 ----
$dist = Join-Path $Root 'dist'
New-Item -ItemType Directory -Force -Path $dist | Out-Null
Get-ChildItem 'build\ninja-release' -Filter 'SnapCove-*-Windows-*' -File |
    Copy-Item -Destination $dist
Get-ChildItem $dist | Select-Object Name, Length
