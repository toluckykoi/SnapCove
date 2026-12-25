#Requires -Version 5.1

# @Author      ：幸运锦鲤
# @Time        : 2026-12-25
# @version     : powershell
# @Update time : 2026-12-25
# @Description : 准备 Windows arm64 构建所需第三方依赖（FFmpeg winarm64 预编译 + 源码编译 OpenCV），输出到 third_party/windows-arm64

$ErrorActionPreference = 'Stop'

if ($env:OS -ne 'Windows_NT') {
    throw 'build-windows-arm64-deps.ps1 仅用于 Windows。'
}

function Show-Usage {
    @'
SnapCove Windows arm64 第三方依赖脚本（FFmpeg / OpenCV）。

用法：
  .\scripts\build-windows-arm64-deps.ps1                 # 生成 third_party/windows-arm64
  .\scripts\build-windows-arm64-deps.ps1 -Jobs 4         # 限制 OpenCV 并行任务数
  .\scripts\build-windows-arm64-deps.ps1 -Dest <目录>    # 指定输出前缀

说明：
  - FFmpeg：下载 BtbN FFmpeg-Builds 的 winarm64 gpl-shared 预编译包（含 include/lib/bin）。
  - OpenCV：下载 4.14.0 源码，用当前 arm64 MSVC 工具链编译 world（仅含 core + imgproc，与 Linux 依赖脚本模块集一致）。
'@ | Write-Host
}

$jobs = [Environment]::ProcessorCount
$dest = ''

$scriptArgs = @($args)
$index = 0
while ($index -lt $scriptArgs.Count) {
    $arg = [string]$scriptArgs[$index]
    if ($arg -match '^(?:-h|--help)$') {
        Show-Usage
        exit 0
    } elseif ($arg -match '^(?:-j|-jobs|--jobs)=?(\d+)$') {
        $jobs = [int]$Matches[1]
        $index++
    } elseif ($arg -eq '-j' -or $arg -eq '-jobs' -or $arg -eq '--jobs') {
        if ($index + 1 -ge $scriptArgs.Count) { throw "参数 $arg 缺少任务数" }
        $jobs = [int][string]$scriptArgs[$index + 1]
        $index += 2
    } elseif ($arg -match '^(?:-Dest|--dest)=(.+)$') {
        $dest = $Matches[1]
        $index++
    } elseif ($arg -eq '-Dest' -or $arg -eq '--dest') {
        if ($index + 1 -ge $scriptArgs.Count) { throw "参数 $arg 缺少目录" }
        $dest = [string]$scriptArgs[$index + 1]
        $index += 2
    } else {
        throw "未知参数：$arg（见 --help）"
    }
}
if ($jobs -lt 1) { throw "并行任务数必须为正整数：$jobs" }

$root = Split-Path -Parent $PSScriptRoot
if ([string]::IsNullOrWhiteSpace($dest)) {
    $dest = Join-Path $root 'third_party\windows-arm64'
}
$env:SNAPCOVE_TARGET_ARCH = 'arm64'
. (Join-Path $PSScriptRoot 'env-windows.ps1')

$cmake = Join-Path $env:CMAKE_BIN 'cmake.exe'
$ninja = Join-Path $env:NINJA_BIN 'ninja.exe'
$cl = Join-Path $env:MSVC_BIN_DIR 'cl.exe'
foreach ($tool in @($cmake, $ninja, $cl)) {
    if (-not (Test-Path -LiteralPath $tool -PathType Leaf)) {
        throw "找不到工具：$tool"
    }
}

New-Item -ItemType Directory -Force -Path $dest | Out-Null
$dest = [System.IO.Path]::GetFullPath($dest)

$ffmpegVersion = if ($env:SNAPCOVE_FFMPEG_WINARM64_URL) {
    $env:SNAPCOVE_FFMPEG_WINARM64_URL
} else {
    'https://github.com/BtbN/FFmpeg-Builds/releases/download/latest/ffmpeg-master-latest-winarm64-gpl-shared.zip'
}

$ffmpegRoot = Join-Path $dest 'ffmpeg'
if (-not (Test-Path -LiteralPath (Join-Path $ffmpegRoot 'include\libavcodec\avcodec.h') -PathType Leaf)) {
    Write-Host "==> 下载 FFmpeg winarm64：$ffmpegVersion"
    $tmp = Join-Path $env:RUNNER_TEMP ("snapcove-ffmpeg-" + [Guid]::NewGuid().ToString('N'))
    New-Item -ItemType Directory -Force -Path $tmp | Out-Null
    try {
        $zip = Join-Path $tmp 'ffmpeg.zip'
        Invoke-WebRequest -Uri $ffmpegVersion -OutFile $zip -UseBasicParsing
        Expand-Archive -LiteralPath $zip -DestinationPath (Join-Path $tmp 'x') -Force
        $inner = Get-ChildItem -LiteralPath (Join-Path $tmp 'x') -Directory | Select-Object -First 1
        if (-not $inner) { throw 'FFmpeg 压缩包内容为空' }
        if (Test-Path -LiteralPath $ffmpegRoot) { Remove-Item -Recurse -Force -LiteralPath $ffmpegRoot }
        New-Item -ItemType Directory -Force -Path $ffmpegRoot | Out-Null
        foreach ($sub in 'bin', 'include', 'lib') {
            $src = Join-Path $inner.FullName $sub
            if (-not (Test-Path -LiteralPath $src)) { throw "FFmpeg 包缺少 $sub 目录：$src" }
            Copy-Item -Recurse -Force -LiteralPath $src -Destination $ffmpegRoot
        }
    } finally {
        Remove-Item -Recurse -Force -LiteralPath $tmp -ErrorAction SilentlyContinue
    }
} else {
    Write-Host "==> FFmpeg winarm64 已存在，跳过：$ffmpegRoot"
}

$opencvVersion = if ($env:OPENCV_VERSION) { $env:OPENCV_VERSION } else { '4.14.0' }
$opencvRoot = Join-Path $dest 'opencv'
$opencvBuild = Join-Path $opencvRoot 'build'
$opencvConfig = Join-Path $opencvBuild 'OpenCVConfig.cmake'
if (-not (Test-Path -LiteralPath $opencvConfig -PathType Leaf)) {
    $cache = Join-Path $root 'build\deps-src'
    New-Item -ItemType Directory -Force -Path $cache | Out-Null
    $tarball = Join-Path $cache "opencv-$opencvVersion.tar.gz"
    if (-not (Test-Path -LiteralPath $tarball -PathType Leaf)) {
        Write-Host "==> 下载 OpenCV $opencvVersion 源码"
        Invoke-WebRequest -Uri "https://github.com/opencv/opencv/archive/refs/tags/$opencvVersion.tar.gz" -OutFile $tarball -UseBasicParsing
    }
    $src = Join-Path $cache "opencv-$opencvVersion-arm64"
    $build = Join-Path $cache "opencv-build-arm64-$opencvVersion"
    if (Test-Path -LiteralPath $src) { Remove-Item -Recurse -Force -LiteralPath $src }
    if (Test-Path -LiteralPath $build) { Remove-Item -Recurse -Force -LiteralPath $build }
    New-Item -ItemType Directory -Force -Path $src | Out-Null
    & tar.exe xzf $tarball -C $src
    if ($LASTEXITCODE -ne 0) { throw '解压 OpenCV 源码失败' }
    $srcRoot = Get-ChildItem -LiteralPath $src -Directory | Select-Object -First 1
    if (-not $srcRoot) { throw 'OpenCV 源码目录为空' }

    Write-Host "==> 编译 OpenCV $opencvVersion（arm64，world：core + imgproc）"
    $configure = @(
        '-S', $srcRoot.FullName
        '-B', $build
        '-G', 'Ninja'
        '-DCMAKE_BUILD_TYPE=Release'
        "-DCMAKE_INSTALL_PREFIX=$opencvBuild"
        "-DCMAKE_C_COMPILER=$cl"
        "-DCMAKE_CXX_COMPILER=$cl"
        "-DCMAKE_MAKE_PROGRAM=$ninja"
        '-DCMAKE_SYSTEM_PROCESSOR=ARM64'
        '-DCMAKE_INSTALL_LIBDIR=lib'
        '-DCMAKE_INSTALL_BINDIR=bin'
        '-DBUILD_LIST=core,imgproc'
        '-DBUILD_SHARED_LIBS=ON'
        '-DBUILD_opencv_world=ON'
        # OpenCV 4.14 的 world/CMakeLists.txt 在 BUILD_opencv_imgcodecs/highgui 仍为 ON 时会调用
        # 未加载模块才定义的 ocv_*_configure_target()，BUILD_LIST 裁剪后必须显式关闭它们。
        '-DBUILD_opencv_imgcodecs=OFF'
        '-DBUILD_opencv_highgui=OFF'
        '-DBUILD_TESTS=OFF'
        '-DBUILD_PERF_TESTS=OFF'
        '-DBUILD_EXAMPLES=OFF'
        '-DBUILD_opencv_apps=OFF'
        '-DBUILD_JAVA=OFF'
        '-DBUILD_opencv_python2=OFF'
        '-DBUILD_opencv_python3=OFF'
        '-DWITH_IPP=OFF'
        '-DWITH_OPENCL=OFF'
        '-DWITH_TBB=OFF'
        '-DWITH_OPENMP=OFF'
        '-DWITH_FFMPEG=OFF'
        '-DWITH_GSTREAMER=OFF'
        '-DWITH_V4L=OFF'
        '-DWITH_GTK=OFF'
        '-DWITH_QT=OFF'
        '-DWITH_JPEG=OFF'
        '-DWITH_PNG=OFF'
        '-DWITH_TIFF=OFF'
        '-DWITH_WEBP=OFF'
        '-DWITH_OPENEXR=OFF'
        '-DWITH_EIGEN=OFF'
        '-DWITH_LAPACK=OFF'
        '-DWITH_PROTOBUF=OFF'
        '-DWITH_1394=OFF'
        '-DCV_TRACE=OFF'
        '-DOPENCV_ENABLE_NONFREE=OFF'
        '-DCPU_BASELINE=NEON'
        '-DCPU_DISPATCH='
    )
    & $cmake @configure
    if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
    & $cmake --build $build --parallel $jobs
    if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
    & $cmake --install $build
    if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
} else {
    Write-Host "==> OpenCV arm64 已存在，跳过：$opencvRoot"
}

Write-Host "==> Windows arm64 依赖就绪：$dest"
Write-Host "    构建时设置：`$env:SNAPCOVE_WINDOWS_DEPS_DIR = '$dest'"
