# @Author      ：幸运锦鲤
# @Time        : 2026-11-16
# @version     : powershell
# @Update time : 2026-12-21
# @Description : 长截图滚动探测脚本：生成测试文本并用记事本验证长截图自动滚动

param(
    [int]$Lines = 200
)

$ErrorActionPreference = 'Stop'

Write-Host "1. 生成 $Lines 行测试文本..."
$path = Join-Path $env:TEMP 'snapcove-longshot-probe.txt'
$content = 1..$Lines | ForEach-Object { "Line {0:D4} - SnapCove scrolling capture probe" -f $_ }
Set-Content -Path $path -Value $content -Encoding UTF8

Write-Host "2. 用记事本打开..."
$notepad = Start-Process notepad.exe -ArgumentList "`"$path`"" -PassThru
Start-Sleep -Milliseconds 800

Add-Type -AssemblyName System.Windows.Forms
$bounds = [System.Windows.Forms.Screen]::PrimaryScreen.Bounds
Add-Type @"
using System;
using System.Runtime.InteropServices;
public class Win32Probe {
    [DllImport("user32.dll")] public static extern bool SetWindowPos(IntPtr h, IntPtr a, int x, int y, int cx, int cy, uint f);
    [DllImport("user32.dll")] public static extern IntPtr GetForegroundWindow();
}
"@
[Win32Probe]::SetWindowPos($notepad.MainWindowHandle, [IntPtr]::Zero,
    0, 0, $bounds.Width, $bounds.Height, 0x0040) | Out-Null
Start-Sleep -Milliseconds 400

Write-Host "3. 打开 SnapCove 长截图（Ctrl+Alt+L），框选记事本正文区域，"
Write-Host "   然后观察："
Write-Host "     - 内容是否自动向下滚动"
Write-Host "     - 工具条状态是否显示高度持续增长"
Write-Host "     - 是否在到底后自动停止"
Write-Host ""
Write-Host "测试文本: $path"
Write-Host "记事本 PID: $($notepad.Id)"
Write-Host ""
Write-Host "验证完成后可关闭记事本（内容未修改，不会弹保存提示）。"
