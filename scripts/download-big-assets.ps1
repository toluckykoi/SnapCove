<#
.SYNOPSIS
  下载从 Git 中"外置"的大体积二进制（第三方依赖 / OCR 模型），还原到原路径并校验 SHA-256。
.DESCRIPTION
  背景：GitHub 单文件上限 100MB，opencv_world4140d.dll（128MB）、avcodec-63.dll（117MB）等
        无法进入 Git 历史，改由 Gitee Release v1.0.0 资产分发；仓库内用 .gitignore 排除。
  与 scripts/download-big-assets.sh 同一份清单，Windows 侧（构建/测试机）用本脚本。
.PARAMETER VerifyOnly
  只校验本地已有文件，不下载。
.PARAMETER DryRun
  只打印计划，不联网。
.PARAMETER Only
  只处理指定文件（按文件名，如 avcodec-63.dll）。
.PARAMETER BaseUrl
  覆盖资产基址，默认 Gitee Release v1.0.0。
.EXAMPLE
  pwsh -File scripts/download-big-assets.ps1 -VerifyOnly
  pwsh -File scripts/download-big-assets.ps1 -Only avcodec-63.dll
#>
[CmdletBinding()]
param(
  [switch]$VerifyOnly,
  [switch]$DryRun,
  [string]$Only = '',
  [string]$BaseUrl = ''
)

$ErrorActionPreference = 'Stop'
$scriptRoot = Split-Path -Parent $PSScriptRoot
$root = if ($scriptRoot) { $scriptRoot } else { (Get-Location).Path }
if ([string]::IsNullOrEmpty($BaseUrl)) {
  $BaseUrl = $env:SNAPCOVE_ASSET_BASE_URL
}
if ([string]::IsNullOrEmpty($BaseUrl)) {
  $BaseUrl = 'https://gitee.com/snapcove/SnapCove/releases/download/v1.0.0'
}

# 清单：每行  <目标相对路径>|<整文件期望 SHA-256>|<资产名1> [资产名2 ...]
# 资产名多于 1 个 = 分卷，按顺序拼接为原始文件后再校验。
$manifest = @(
  'third_party/windows/opencv/build/x64/vc16/bin/opencv_world4140d.dll|09d4facfdc12388620e7fa39302bcf97b9a61485a29c181bf3f22bd35d2da148|opencv_world4140d.dll.part00 opencv_world4140d.dll.part01',
  'third_party/windows/ffmpeg/bin/avcodec-63.dll|d4419b75fb51d42cff71932feedbb343b813e1509fc537d70d005bebcdb81eaa|avcodec-63.dll.part00 avcodec-63.dll.part01',
  'third_party/windows/opencv/build/x64/vc16/bin/opencv_world4140.dll|a192cbf006faf48c054468fa2a2e56e3f680b401c23b8f7fb24373ff75654c46|opencv_world4140.dll',
  'third_party/ocr-models/rapidocr/PP-OCRv6_rec_medium.onnx|eef444829dbbe18d7fea59a3f6eb75647518d2b3a9568d27c92e42940204894b|PP-OCRv6_rec_medium.onnx',
  'third_party/ocr-models/rapidocr/PP-OCRv6_det_medium.onnx|92078b7355007ccfffcd4c8cd441a3afd4538904d06881b29a155e1e679907c2|PP-OCRv6_det_medium.onnx',
  'third_party/windows/ffmpeg/bin/avfilter-12.dll|8890aca7b25b2d70f585a0566ee04f1c51de862b54dee2ffe81eed7ec6c6e73c|avfilter-12.dll'
)

function Get-Sha256([string]$path) {
  (Get-FileHash -Algorithm SHA256 -Path $path).Hash.ToLowerInvariant()
}

function Invoke-Download([string]$url, [string]$dest, [int]$maxAttempts = 3) {
  for ($attempt = 1; $attempt -le $maxAttempts; $attempt++) {
    try {
      Invoke-WebRequest -Uri $url -OutFile $dest -UseBasicParsing -TimeoutSec 3600
      return $true
    } catch {
      Write-Host "  retry ${attempt}/${maxAttempts} : $($_.Exception.Message)"
      Start-Sleep -Seconds 5
    }
  }
  return $false
}

Write-Host "SnapCove 大文件外置还原  (base=$BaseUrl)"

$ok = 0; $skipped = 0; $failed = 0
foreach ($line in $manifest) {
  if ([string]::IsNullOrWhiteSpace($line)) { continue }
  $f = $line.Split('|')
  $rel = $f[0]; $expected = $f[1]; $assets = @($f[2].Split(' ', [stringSplitOptions]::RemoveEmptyEntries))
  $name = [System.IO.Path]::GetFileName($rel)
  $target = Join-Path $root ($rel -replace '/', [System.IO.Path]::DirectorySeparatorChar)

  if ($Only -ne '' -and $Only -ne $name) { continue }

  if ($VerifyOnly) {
    if (Test-Path $target -PathType Leaf) {
      if ((Get-Sha256 $target) -eq $expected) { Write-Host "OK   $rel"; $ok++ }
      else { Write-Host "FAIL $rel (sha256 mismatch)"; $failed++ }
    } else { Write-Host "MISS $rel"; $failed++ }
    continue
  }

  if (Test-Path $target -PathType Leaf) {
    if ((Get-Sha256 $target) -eq $expected) { Write-Host "SKIP $name (already valid)"; $skipped++; continue }
    Write-Host "WARN $name 本地校验和不符，将重新下载"
  }

  $dir = Split-Path -Parent $target
  if (-not (Test-Path $dir)) { New-Item -ItemType Directory -Path $dir -Force | Out-Null }
  $tmp = "$target.part"

  if ($DryRun) { Write-Host "DRY  $name : $($assets -join ' + ') -> $rel"; continue }

  $parts = @()
  $good = $true
  for ($i = 0; $i -lt $assets.Count; $i++) {
    $partfile = "$tmp.$i"
    $parts += $partfile
    Write-Host "GET  $($assets[$i])"
    $url = "${BaseUrl}/$($assets[$i])"
    if (-not (Invoke-Download $url $partfile)) { $good = $false }
  }

  if (-not $good) {
    $parts | Where-Object { Test-Path $_ } | Remove-Item -Force
    Write-Warning "FAIL $name (download failed)"; $failed++; continue
  }

  # 流式拼接分卷
  $fs = [System.IO.File]::Open($tmp, 'Create', 'Write', 'ReadWrite')
  try {
    foreach ($p in $parts) {
      $s = [System.IO.File]::OpenRead($p)
      try { $s.CopyTo($fs) } finally { $s.Dispose() }
    }
    $fs.Flush()
  } finally { $fs.Dispose() }
  $parts | Remove-Item -Force -ErrorAction SilentlyContinue

  $actual = Get-Sha256 $tmp
  if ($actual -eq $expected) {
    Move-Item -Path $tmp -Destination $target -Force
    Write-Host "OK   $rel ($((Get-Item $target).Length) bytes)"
    $ok++
  } else {
    Write-Warning "FAIL $name : sha256 $actual != $expected"
    Remove-Item -Path $tmp -Force -ErrorAction SilentlyContinue
    $failed++
  }
}

Write-Host "---- 汇总: ok=$ok skipped=$skipped failed=$failed"
if ($failed -gt 0) { exit 1 }