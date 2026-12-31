# SnapCove Windows 打包

本目录实现 **Inno Setup 主安装器 + MSIX 右键菜单扩展（可选）+ ZIP 绿色升级**。

## 目录结构

| 文件 | 用途 |
|------|------|
| `SnapCove.iss` | Inno Setup 脚本，生成主安装器 |
| `SnapCove.rc` | 把 `packaging/branding/windows/SnapCove.ico` 嵌入 `SnapCove.exe` |
| `upgrade-zip.bat` | ZIP 绿色升级脚本 |
| `packaging/branding/windows/SnapCove.ico` | 安装包/快捷方式图标（多尺寸 ICO） |
| `SnapCove.ico` | 兼容旧路径的副本，与 `packaging/branding/windows/SnapCove.ico` 保持一致 |

## 前置条件

1. 安装 Inno Setup 6.7+（下载：<https://github.com/jrsoftware/issrc/releases>）
2. 已构建并部署 Qt 运行时的产物在 `build/ninja-release/bin/`
   - 若缺少 Qt 插件目录，先执行：
     ```powershell
     & "$env:QT_ROOT\bin\windeployqt.exe" build\ninja-release\bin\SnapCove.exe
     ```
3. 设置 `QT_ROOT` 指向 Qt 安装目录（与构建一致，例如先执行 `. .\scripts\env-windows.ps1`）；`SnapCove.iss` 会从 `$env:QT_ROOT\translations` 取出 6 个 `qtbase_*.qm`（zh_CN/zh_TW/ja/ko/ru/de）安装到 `{app}\translations`，否则 ISCC 编译会直接报错
4. 图标位于 `packaging/branding/windows/SnapCove.ico`

## 生成安装包

```powershell
& "C:\Program Files (x86)\Inno Setup 6\ISCC.exe" packaging/windows/SnapCove.iss
```

产物输出到 `build/packages/SnapCove-1.0.10-Windows-x86_64.exe`。

## 生成 ZIP 绿色版（用于升级）

```powershell
Compress-Archive -Path build\ninja-release\bin\* -DestinationPath build\packages\SnapCove-1.0.10-Windows-x86_64.zip
```

升级时运行：
```bat
upgrade-zip.bat "%LOCALAPPDATA%\Programs\SnapCove" "SnapCove-1.0.10-Windows-x86_64.zip"
```

## MSIX 右键菜单扩展（可选）

Shell 右键菜单扩展可用 MSIX 打包。SnapCove 当前仅提供托盘菜单，尚无 Shell 扩展 DLL。
如需资源管理器右键菜单能力：

1. 开发一个实现 `IExplorerCommand`（Win10+ 推荐）或 `IShellExtInit`/`IContextMenu` 的 Shell 扩展 DLL
2. 用 Visual Studio "Windows Application Packaging Project" 或 `makeappx.exe` 打包成 MSIX
3. 注册包（签名需 `Developer` 或受信证书）

MSIX 模板示例见 `msix/`（若创建）。

## 方案说明

| 特性 | SnapCove |
|------|----------|
| 主安装器 | Inno Setup 6.7+ |
| 安装目录 | `%LOCALAPPDATA%\Programs\SnapCove` |
| 权限 | 用户级（免管理员） |
| 右键菜单 | MSIX（可选，需开发） |
| 升级 | .exe + ZIP |
| 数据压缩 | LZMA2/max（Inno） |
