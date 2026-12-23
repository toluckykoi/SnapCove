# @Author      ：幸运锦鲤
# @Time        : 2026-12-05
# @version     : powershell
# @Update time : 2026-12-21
# @Description : 下载并校验 PP-OCRv6 / PP-OCRv5 OCR 模型（Windows）

param(
    [string]$Destination = (Join-Path $PSScriptRoot "..\third_party\ocr-models\rapidocr"),
    [int]$MaxAttempts = 0,
    [switch]$Force
)

$ErrorActionPreference = "Stop"
$ProgressPreference = "SilentlyContinue"

$destinationPath = [System.IO.Path]::GetFullPath($Destination)
New-Item -ItemType Directory -Force -Path $destinationPath | Out-Null

$models = @(
    @{
        Name = "PP-OCRv6_det_medium.onnx"
        Url = "https://www.modelscope.cn/models/RapidAI/RapidOCR/resolve/v3.10.0/onnx/PP-OCRv6/det/PP-OCRv6_det_medium.onnx"
        Sha256 = "92078b7355007ccfffcd4c8cd441a3afd4538904d06881b29a155e1e679907c2"
        Note = "PP-OCRv6 medium text detector (best quality)"
    },
    @{
        Name = "PP-OCRv6_rec_medium.onnx"
        Url = "https://www.modelscope.cn/models/RapidAI/RapidOCR/resolve/v3.10.0/onnx/PP-OCRv6/rec/PP-OCRv6_rec_medium.onnx"
        Sha256 = "eef444829dbbe18d7fea59a3f6eb75647518d2b3a9568d27c92e42940204894b"
        Note = "PP-OCRv6 medium text recognizer (best quality)"
    },
    @{
        Name = "ppocrv6_dict.txt"
        Url = "https://www.modelscope.cn/models/RapidAI/RapidOCR/resolve/v3.10.0/paddle/PP-OCRv6/rec/PP-OCRv6_rec_medium/ppocrv6_dict.txt"
        Sha256 = "b5f2bfe2bdd9448429e3e82b51c789775d9b42f2403d082b00662eb77e401c5d"
        Note = "PP-OCRv6 medium recognition dictionary"
    },
    @{
        Name = "ch_PP-LCNet_x1_0_textline_ori_cls_server.onnx"
        Url = "https://www.modelscope.cn/models/RapidAI/RapidOCR/resolve/v3.9.2/onnx/PP-OCRv5/cls/ch_PP-LCNet_x1_0_textline_ori_cls_server.onnx"
        Sha256 = "7d3c02ef6c7da8ae08b4347cc7695b2081aae68c325d64375724ecf39c99e743"
        Note = "PP-OCRv5 server text-line orientation classifier"
    }
)

function Get-Sha256([string]$Path) {
    return (Get-FileHash -LiteralPath $Path -Algorithm SHA256).Hash.ToLowerInvariant()
}

function Save-Url([string]$Url, [string]$Path) {
    $curl = Get-Command curl.exe -ErrorAction SilentlyContinue
    if ($curl) {
        & $curl.Source -L --fail --retry 5 --retry-all-errors --connect-timeout 30 --max-time 1800 -o $Path $Url
        if ($LASTEXITCODE -ne 0) {
            throw "curl exited with code $LASTEXITCODE"
        }
    } else {
        Invoke-WebRequest -Uri $Url -OutFile $Path -UseBasicParsing
    }
}

$manifest = @()
foreach ($model in $models) {
    $target = Join-Path $destinationPath $model.Name
    $partial = "$target.part"
    if ((Test-Path -LiteralPath $target) -and (-not $Force)) {
        if ([string]::IsNullOrWhiteSpace($model.Sha256)) {
            Write-Host "Keeping existing $($model.Name)"
            $manifest += [ordered]@{
                file = $model.Name
                sha256 = (Get-Sha256 $target)
                size = (Get-Item -LiteralPath $target).Length
                source = $model.Url
                note = $model.Note
            }
            continue
        }
        if ((Get-Sha256 $target) -eq $model.Sha256) {
            Write-Host "Verified $($model.Name)"
            $manifest += [ordered]@{
                file = $model.Name
                sha256 = $model.Sha256
                size = (Get-Item -LiteralPath $target).Length
                source = $model.Url
                note = $model.Note
            }
            continue
        }
    }

    $downloaded = $false
    $attempt = 0
    while (-not $downloaded) {
        $attempt++
        if (($MaxAttempts -gt 0) -and ($attempt -gt $MaxAttempts)) {
            throw "Failed to download $($model.Name) after $MaxAttempts attempts"
        }
        Write-Host "Downloading $($model.Name) (attempt $attempt)..."
        try {
            if (Test-Path -LiteralPath $partial) {
                Remove-Item -LiteralPath $partial -Force
            }
            Save-Url $model.Url $partial
            if (-not [string]::IsNullOrWhiteSpace($model.Sha256)) {
                $actual = Get-Sha256 $partial
                if ($actual -ne $model.Sha256) {
                    throw "SHA-256 mismatch: got $actual, expected $($model.Sha256)"
                }
            }
            Move-Item -LiteralPath $partial -Destination $target -Force
            $downloaded = $true
        } catch {
            Write-Warning $_.Exception.Message
            if (Test-Path -LiteralPath $partial) {
                Remove-Item -LiteralPath $partial -Force -ErrorAction SilentlyContinue
            }
            Start-Sleep -Seconds ([Math]::Min(30, [Math]::Max(2, $attempt * 2)))
        }
    }

    $actualSha = Get-Sha256 $target
    Write-Host "OK $($model.Name) ($((Get-Item -LiteralPath $target).Length) bytes, SHA-256 $actualSha)"
    $manifest += [ordered]@{
        file = $model.Name
        sha256 = $actualSha
        size = (Get-Item -LiteralPath $target).Length
        source = $model.Url
        note = $model.Note
    }
}

$manifestPath = Join-Path $destinationPath "models.json"
$manifest | ConvertTo-Json -Depth 5 | Set-Content -LiteralPath $manifestPath -Encoding UTF8
Write-Host "Wrote $manifestPath"
