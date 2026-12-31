










#define MyAppName "SnapCove"
#define MyAppVersion "1.0.10"
#define MyAppPublisher "SnapCove"
#define MyAppExeName "SnapCove.exe"
#define MyAppAssocName "SnapCove"

; Qt 标准控件翻译（未合并的 qtbase_*.qm）。布局与 apps/SnapCove/CMakeLists.txt 的
; CPack 安装一致（Windows: bin/translations；Inno 的 exe 在 {app}，故放 {app}\translations），
; 供 SnapCoveTranslationService 按 applicationDirPath/translations 查找。
; 源目录取 QT_ROOT\translations（先执行 scripts\env-windows.ps1 或手动设置 QT_ROOT）。
#define SnapCoveQtRoot GetEnv("QT_ROOT")
#if SnapCoveQtRoot == ""
#error "未设置 QT_ROOT，无法打包 Qt 翻译（请先执行 . .\scripts\env-windows.ps1 或设置 QT_ROOT 指向 Qt 安装目录）"
#endif
#define SnapCoveQtTranslations SnapCoveQtRoot + "\translations"
#if !FileExists(SnapCoveQtTranslations + "\qtbase_zh_CN.qm")
#error "QT_ROOT\translations 下未找到 qtbase_zh_CN.qm，无法打包 Qt 翻译（请确认安装了 qttranslations）"
#endif

[Setup]

AppId={{8A5F2B3C-1D4E-4F67-9A80-B2C3D4E5F607}
AppName={#MyAppName}
AppVersion={#MyAppVersion}
AppVerName={#MyAppName} {#MyAppVersion}
AppPublisher={#MyAppPublisher}

DefaultDirName={localappdata}\Programs\{#MyAppName}
DefaultGroupName={#MyAppName}
DisableProgramGroupPage=yes

PrivilegesRequired=lowest
PrivilegesRequiredOverridesAllowed=dialog

ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible

Compression=lzma2/max
SolidCompression=yes
WizardStyle=modern
OutputDir=..\..\build\packages
OutputBaseFilename=SnapCove-{#MyAppVersion}-Windows-x86_64
SetupIconFile=..\..\packaging\branding\windows\SnapCove.ico
UninstallDisplayIcon={app}\{#MyAppExeName}
UninstallDisplayName={#MyAppName}
VersionInfoVersion={#MyAppVersion}
VersionInfoDescription=SnapCove Setup
VersionInfoCompany={#MyAppPublisher}
VersionInfoProductName={#MyAppName}
MinVersion=10.0.19041

CloseApplications=yes
RestartApplications=no

SetupLogging=yes

[Languages]
Name: "english"; MessagesFile: "compiler:Default.isl"
Name: "chinesesimplified"; MessagesFile: "compiler:Languages\ChineseSimplified.isl"

[Tasks]
Name: "desktopicon"; Description: "{cm:CreateDesktopIcon}"; GroupDescription: "{cm:AdditionalIcons}"; Flags: unchecked
Name: "startup"; Description: "开机自动启动 SnapCove"; GroupDescription: "附加任务:"; Flags: unchecked

[Files]

Source: "..\..\build\ninja-release\bin\SnapCove.exe"; DestDir: "{app}"; Flags: ignoreversion
Source: "..\..\build\ninja-release\bin\models\rapidocr\*"; DestDir: "{app}\models\rapidocr"; Flags: ignoreversion recursesubdirs

Source: "..\..\build\ninja-release\bin\*.dll"; DestDir: "{app}"; Flags: ignoreversion; Excludes: "opencv_world*d.dll"

Source: "{#SnapCoveQtTranslations}\qtbase_zh_CN.qm"; DestDir: "{app}\translations"; Flags: ignoreversion
Source: "{#SnapCoveQtTranslations}\qtbase_zh_TW.qm"; DestDir: "{app}\translations"; Flags: ignoreversion
Source: "{#SnapCoveQtTranslations}\qtbase_ja.qm"; DestDir: "{app}\translations"; Flags: ignoreversion
Source: "{#SnapCoveQtTranslations}\qtbase_ko.qm"; DestDir: "{app}\translations"; Flags: ignoreversion
Source: "{#SnapCoveQtTranslations}\qtbase_ru.qm"; DestDir: "{app}\translations"; Flags: ignoreversion
Source: "{#SnapCoveQtTranslations}\qtbase_de.qm"; DestDir: "{app}\translations"; Flags: ignoreversion

Source: "..\..\build\ninja-release\bin\platforms\*"; DestDir: "{app}\platforms"; Flags: ignoreversion recursesubdirs; Excludes: "*d.dll *.pdb"
Source: "..\..\build\ninja-release\bin\styles\*"; DestDir: "{app}\styles"; Flags: ignoreversion recursesubdirs; Excludes: "*d.dll *.pdb"
Source: "..\..\build\ninja-release\bin\imageformats\*"; DestDir: "{app}\imageformats"; Flags: ignoreversion recursesubdirs; Excludes: "*d.dll *.pdb"
Source: "..\..\build\ninja-release\bin\sqldrivers\*"; DestDir: "{app}\sqldrivers"; Flags: ignoreversion recursesubdirs; Excludes: "*d.dll *.pdb"
Source: "..\..\build\ninja-release\bin\generic\*"; DestDir: "{app}\generic"; Flags: ignoreversion recursesubdirs; Excludes: "*d.dll *.pdb"
Source: "..\..\build\ninja-release\bin\iconengines\*"; DestDir: "{app}\iconengines"; Flags: ignoreversion recursesubdirs; Excludes: "*d.dll *.pdb"
Source: "..\..\build\ninja-release\bin\networkinformation\*"; DestDir: "{app}\networkinformation"; Flags: ignoreversion recursesubdirs; Excludes: "*d.dll *.pdb"
Source: "..\..\build\ninja-release\bin\platforminputcontexts\*"; DestDir: "{app}\platforminputcontexts"; Flags: ignoreversion recursesubdirs; Excludes: "*d.dll *.pdb"
Source: "..\..\build\ninja-release\bin\tls\*"; DestDir: "{app}\tls"; Flags: ignoreversion recursesubdirs; Excludes: "*d.dll *.pdb"

[Icons]
Name: "{group}\{#MyAppName}"; Filename: "{app}\{#MyAppExeName}"
Name: "{group}\{cm:UninstallProgram,{#MyAppName}}"; Filename: "{uninstallexe}"
Name: "{autodesktop}\{#MyAppName}"; Filename: "{app}\{#MyAppExeName}"; Tasks: desktopicon

[Run]
Filename: "{app}\{#MyAppExeName}"; Description: "{cm:LaunchProgram,{#StringChange(MyAppName, '&', '&&')}}"; Flags: nowait postinstall skipifsilent

[Registry]

Root: HKCU; Subkey: "Software\Microsoft\Windows\CurrentVersion\Run"; ValueType: string; ValueName: "SnapCove"; ValueData: """{app}\{#MyAppExeName}"""; Flags: uninsdeletevalue; Tasks: startup

[Code]
function InitializeSetup(): Boolean;
begin
  Result := True;
end;

procedure CurStepChanged(CurStep: TSetupStep);
begin
  if CurStep = ssPostInstall then
  begin
    // 可选：安装后注册右键菜单（如有 MSIX 或注册表项）
  end;
end;
