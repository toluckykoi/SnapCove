#Requires -Version 5.1

# @Author      ：幸运锦鲤
# @Time        : 2026-11-30
# @version     : powershell
# @Update time : 2026-12-21
# @Description : SnapCove Windows 打包脚本：生成 NSIS exe 安装包、MSI 安装包与 ZIP 绿色包

$ErrorActionPreference = 'Stop'

if ($env:OS -ne 'Windows_NT') {
    throw 'package-windows.ps1 仅用于 Windows。Linux 打包请执行 scripts/package-linux.sh。'
}

function Show-Usage {
    @'
SnapCove Windows 打包脚本（NSIS exe + MSI + ZIP）。

用法：
  .\scripts\package-windows.ps1                       # 使用 build/ninja-release
  .\scripts\package-windows.ps1 -BuildDir <目录>      # 指定构建目录
  .\scripts\package-windows.ps1 --build-dir=<目录>    # 同上
'@ | Write-Host
}

$buildDir = ''
$scriptArgs = @($args)
$index = 0

while ($index -lt $scriptArgs.Count) {
    $arg = [string]$scriptArgs[$index]
    if ($arg -match '^(?:-h|--help)$') {
        Show-Usage
        exit 0
    } elseif ($arg -match '^(?:-BuildDir|--?build-dir)=(.+)$') {
        $buildDir = $Matches[1]
        $index++
    } elseif ($arg -match '^(?:-BuildDir|--?build-dir)$') {
        if ($index + 1 -ge $scriptArgs.Count) {
            throw "参数 $arg 缺少目录参数"
        }
        $buildDir = [string]$scriptArgs[$index + 1]
        $index += 2
    } else {
        throw "未知参数：$arg（见 --help）"
    }
}

$root = Split-Path -Parent $PSScriptRoot
if ([string]::IsNullOrWhiteSpace($buildDir)) {
    $buildDir = Join-Path $root 'build\ninja-release'
} else {
    if (-not [System.IO.Path]::IsPathRooted($buildDir)) {
        $buildDir = Join-Path (Get-Location).Path $buildDir
    }
    $buildDir = [System.IO.Path]::GetFullPath($buildDir)
}

. (Join-Path $PSScriptRoot 'env-windows.ps1')

$cpackCommand = Get-Command cpack.exe -ErrorAction SilentlyContinue
if ($cpackCommand) {
    $cpack = $cpackCommand.Source
} else {
    $cpack = Join-Path $env:CMAKE_BIN 'cpack.exe'
}
if (-not (Test-Path -LiteralPath $cpack -PathType Leaf)) {
    throw "找不到 cpack（CMake 安装不完整？）：$cpack"
}

$cpackConfig = Join-Path $buildDir 'CPackConfig.cmake'
if (-not (Test-Path -LiteralPath $cpackConfig -PathType Leaf)) {
    throw "未找到打包配置：$cpackConfig`n请先执行：scripts/build-windows.ps1"
}

if (-not (Get-Command makensis.exe -ErrorAction SilentlyContinue)) {
    Write-Warning '未找到 makensis，NSIS 安装包将生成失败（ZIP 不受影响）'
    Write-Host '      安装方式：winget install NSIS.NSIS'
}

$generators = @('NSIS', 'ZIP')
$wixAvailable = (Get-Command candle.exe -ErrorAction SilentlyContinue) -or ($env:WIX -and (Test-Path -LiteralPath (Join-Path $env:WIX 'candle.exe')))
if ($wixAvailable) {
    $generators += 'WIX'
} else {
    Write-Warning '未找到 WiX Toolset（candle.exe），跳过 MSI 安装包（NSIS/ZIP 不受影响）'
    Write-Host '      安装方式：choco install wixtoolset -y（并设置 WIX 环境变量）'
}

Write-Host "==> 打包（$($generators -join ' + ')）"
Push-Location -LiteralPath $buildDir
try {
    & $cpack -C Release -G ($generators -join ';')
    $packExitCode = $LASTEXITCODE
} finally {
    Pop-Location
}
if ($packExitCode -ne 0) {
    exit $packExitCode
}

Write-Host '==> 安装包：'
Get-ChildItem -LiteralPath $buildDir -Filter 'SnapCove-*-Windows-*.*' -File -ErrorAction SilentlyContinue |
    ForEach-Object { $_.FullName }
