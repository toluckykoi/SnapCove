#Requires -Version 5.1

# @Author      ：幸运锦鲤
# @Time        : 2026-11-30
# @version     : powershell
# @Update time : 2026-12-21
# @Description : SnapCove Windows 构建入口：Ninja Release 构建主程序，可选测试与打包

$ErrorActionPreference = 'Stop'

if ($env:OS -ne 'Windows_NT') {
    throw 'build-windows.ps1 仅用于 Windows。Linux 构建请执行 scripts/build-linux.sh。'
}

function Show-Usage {
    @'
SnapCove Windows 构建入口（Ninja Release）。

用法：
  .\scripts\build-windows.ps1              # 正式构建：清空 + 配置 + 只编译主程序 SnapCove.exe
  .\scripts\build-windows.ps1 -Test        # 测试构建：主程序 + 测试与调试工具 + 单元测试
  .\scripts\build-windows.ps1 -Package     # 正式构建 + NSIS/ZIP 安装包
  .\scripts\build-windows.ps1 -Arch arm64  # 目标架构：x64（默认）/ arm64（NSIS/MSI/ZIP）
  .\scripts\build-windows.ps1 -Jobs 8      # 限制并行任务数（-j8 / --jobs=8 亦可）
  .\scripts\build-windows.ps1 -DSNAPCOVE_WITH_OPENCV=OFF      # 直接追加 CMake 参数（推荐）
  .\scripts\build-windows.ps1 -- -DSNAPCOVE_WITH_OPENCV=OFF   # 旧写法兼容；PowerShell 会吞掉 --，等价于上一条

-Test 与 -Package 互斥：测试构建不会被打包。

产物：build/ninja-release/bin/SnapCove.exe
'@ | Write-Host
}

$jobs = 0
$jobsSpecified = $false
$runTests = $false
$runPackage = $false
$targetArch = 'x64'
$extraArgs = @()
$scriptArgs = @($args)
$index = 0

while ($index -lt $scriptArgs.Count) {
    $arg = [string]$scriptArgs[$index]
    if ($arg -match '^(?:-h|--help)$') {
        Show-Usage
        exit 0
    } elseif ($arg -eq '--') {
        if ($index + 1 -lt $scriptArgs.Count) {
            $extraArgs = @($scriptArgs[($index + 1)..($scriptArgs.Count - 1)])
        }
        break
    } elseif ($arg -match '^(?:-j|-jobs|--jobs)=?(\d+)$') {
        $jobs = [int]$Matches[1]
        $jobsSpecified = $true
        $index++
    } elseif ($arg -eq '-j' -or $arg -eq '-jobs' -or $arg -eq '--jobs') {
        if ($index + 1 -ge $scriptArgs.Count) {
            throw "参数 $arg 缺少任务数"
        }
        $jobsText = [string]$scriptArgs[$index + 1]
        if ($jobsText -notmatch '^\d+$') {
            throw "并行任务数必须为正整数：JOBS=$jobsText"
        }
        $jobs = [int]$jobsText
        $jobsSpecified = $true
        $index += 2
    } elseif ($arg -match '^(?:-t|--?tests?)$') {
        $runTests = $true
        $index++
    } elseif ($arg -match '^--?package$') {
        $runPackage = $true
        $index++
    } elseif ($arg -eq '-Arch' -or $arg -eq '--arch') {
        if ($index + 1 -ge $scriptArgs.Count) {
            throw "参数 $arg 缺少架构（x64 / arm64）"
        }
        $targetArch = ([string]$scriptArgs[$index + 1]).ToLowerInvariant()
        $index += 2
    } elseif ($arg -match '^--?arch=(.+)$') {
        $targetArch = $Matches[1].ToLowerInvariant()
        $index++
    } elseif ($arg -match '^-D[A-Za-z0-9_]+(?::[A-Za-z0-9_]+)?=') {
        # PowerShell 调用脚本时会吞掉 `--`，故直接接收 -D... 形式的 CMake 参数。
        $extraArgs += $arg
        $index++
    } else {
        throw "未知参数：$arg（见 --help）"
    }
}

if ($targetArch -eq 'amd64' -or $targetArch -eq 'x86_64') { $targetArch = 'x64' }
if ($targetArch -eq 'aarch64') { $targetArch = 'arm64' }
if ($targetArch -ne 'x64' -and $targetArch -ne 'arm64') {
    throw "架构只接受 x64 / arm64：$targetArch"
}

if ($runTests -and $runPackage) {
    throw '参数冲突：-Test 与 -Package 不能同时使用。测试与调试请用 -Test，正式发布请用 -Package。'
}

if (-not $jobsSpecified) {
    if ($env:JOBS -and $env:JOBS -match '^\d+$' -and [int]$env:JOBS -ge 1) {
        $jobs = [int]$env:JOBS
    } else {
        $jobs = [Environment]::ProcessorCount
    }
}
if ($jobs -lt 1) {
    throw "并行任务数必须为正整数：JOBS=$jobs"
}

$root = Split-Path -Parent $PSScriptRoot
$mappedRoot = $root
$substDrive = $null

if ($root -match '[^\x00-\x7F]') {
    foreach ($drive in 'Y', 'Z', 'W', 'V', 'U', 'T', 'S', 'R', 'Q') {
        if (-not (Test-Path -LiteralPath "${drive}:\")) {
            & subst "${drive}:" $root | Out-Null
            if ($LASTEXITCODE -eq 0) {
                $substDrive = $drive
                $mappedRoot = "${drive}:\"
                Write-Host "==> 项目路径含非 ASCII 字符，已映射为 ${drive}: 盘（ninja 对中文路径的兼容兜底）"
                break
            }
        }
    }
    if (-not $substDrive) {
        Write-Warning '项目路径含非 ASCII 字符且 subst 映射失败；如构建报 FindFirstFileExA 错误，请手动执行 subst X: "<项目目录>" 后从映射盘构建。'
    }
}

$buildDir = Join-Path $mappedRoot 'build\ninja-release'

function Get-BuildDirOccupants {
    $occupants = @()
    foreach ($process in Get-Process -ErrorAction SilentlyContinue) {
        try {
            $processPath = $process.Path
        } catch {
            continue
        }
        if ($processPath -and $processPath.StartsWith($buildDir, [System.StringComparison]::OrdinalIgnoreCase)) {
            $occupants += "$($process.ProcessName) (PID $($process.Id))"
        }
    }
    return $occupants
}

$env:SNAPCOVE_TARGET_ARCH = $targetArch
. (Join-Path $PSScriptRoot 'env-windows.ps1')

$cmake = Join-Path $env:CMAKE_BIN 'cmake.exe'
$cl = Join-Path $env:MSVC_BIN_DIR 'cl.exe'
$ninja = Join-Path $env:NINJA_BIN 'ninja.exe'

if (-not (Test-Path -LiteralPath $cmake -PathType Leaf)) {
    throw "找不到 CMake：$cmake"
}
if (-not (Test-Path -LiteralPath $cl -PathType Leaf)) {
    throw "找不到 MSVC 编译器：$cl"
}
if (-not (Test-Path -LiteralPath $ninja -PathType Leaf)) {
    throw "找不到 Ninja：$ninja"
}

if (Test-Path -LiteralPath $buildDir) {
    $occupants = @(Get-BuildDirOccupants)
    if ($occupants.Count -gt 0) {
        throw "构建目录正被以下进程占用：$($occupants -join '、')。请先关闭这些进程后重试（避免删除到一半失败）。"
    }
    Write-Host '==> 删除旧构建目录（禁用增量编译）'
    try {
        [System.IO.Directory]::Delete($buildDir, $true)
    } catch {
        $leftovers = @(Get-ChildItem -LiteralPath $buildDir -Force -ErrorAction SilentlyContinue)
        if ($leftovers.Count -eq 0) {
            Write-Host '    目录句柄被占用但内容已清空，继续全新配置。'
        } else {
            throw "删除失败：$buildDir 被占用，请先关闭正在运行的 SnapCove / ninja / cl 进程后重试。"
        }
    }
}

foreach ($stale in 'CMakeCache.txt', 'build.ninja', '.ninja_deps') {
    $stalePath = Join-Path $buildDir $stale
    if (Test-Path -LiteralPath $stalePath) {
        throw "错误：$buildDir 仍残留旧缓存或构建文件（$stale），已中止以避免增量编译。"
    }
}

Write-Host '==> 配置（Ninja Release）'
$buildTestsValue = if ($runTests) { 'ON' } else { 'OFF' }
$configureArgs = @(
    '--fresh'
    '-S', $mappedRoot
    '-B', $buildDir
    '-G', 'Ninja'
    '-DCMAKE_BUILD_TYPE=Release'
    "-DCMAKE_PREFIX_PATH=$($env:QT_ROOT)"
    "-DSNAPCOVE_BUILD_TESTS=$buildTestsValue"
    '-DSNAPCOVE_WARNINGS_AS_ERRORS=OFF'
    "-DCMAKE_CXX_COMPILER=$cl"
    "-DCMAKE_MAKE_PROGRAM=$ninja"
)
if ($targetArch -eq 'arm64') {
    # 声明目标处理器，供 CPack 产物命名（aarch64）与依赖运行时目录选择使用。
    $configureArgs += '-DCMAKE_SYSTEM_PROCESSOR=ARM64'
}
if ($env:SNAPCOVE_QT_HOST_PATH) {
    $configureArgs += "-DQT_HOST_PATH=$($env:SNAPCOVE_QT_HOST_PATH)"
}
if ($env:SNAPCOVE_WINDOWS_DEPS_DIR) {
    $configureArgs += "-DSNAPCOVE_THIRD_PARTY_DIR=$($env:SNAPCOVE_WINDOWS_DEPS_DIR)"
}
if ($extraArgs.Count -gt 0) {
    $configureArgs += $extraArgs
}
& $cmake @configureArgs
if ($LASTEXITCODE -ne 0) {
    exit $LASTEXITCODE
}

Write-Host "==> 编译（-j $jobs）"
if ($runTests) {
    & $cmake --build $buildDir --clean-first -j $jobs
} else {
    & $cmake --build $buildDir --clean-first -j $jobs --target SnapCove
}
if ($LASTEXITCODE -ne 0) {
    exit $LASTEXITCODE
}

if ($runTests) {
    Write-Host '==> 测试'
    $ctest = Join-Path $env:CMAKE_BIN 'ctest.exe'
    if (-not (Test-Path -LiteralPath $ctest -PathType Leaf)) {
        $ctestCommand = Get-Command ctest.exe -ErrorAction SilentlyContinue
        if (-not $ctestCommand) {
            throw '找不到 ctest.exe'
        }
        $ctest = $ctestCommand.Source
    }

    $previousQtPlatform = $env:QT_QPA_PLATFORM
    $testExitCode = 0
    try {
        $env:QT_QPA_PLATFORM = 'offscreen'
        Push-Location -LiteralPath $buildDir
        & $ctest --output-on-failure
        $testExitCode = $LASTEXITCODE
    } finally {
        Pop-Location
        if ($null -eq $previousQtPlatform) {
            Remove-Item Env:QT_QPA_PLATFORM -ErrorAction SilentlyContinue
        } else {
            $env:QT_QPA_PLATFORM = $previousQtPlatform
        }
    }
    if ($testExitCode -ne 0) {
        exit $testExitCode
    }
}

if ($runPackage) {
    Write-Host '==> 打包（NSIS + ZIP）'
    & (Join-Path $PSScriptRoot 'package-windows.ps1') --build-dir $buildDir
    if ($LASTEXITCODE -ne 0) {
        exit $LASTEXITCODE
    }
}

Write-Host "==> 完成：$(Join-Path $buildDir 'bin\SnapCove.exe')"
