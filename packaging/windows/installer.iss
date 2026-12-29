#define AppName "Shine Cactus PC Manager"
#define AppPublisher "SHINE CACTUS"
#define AppVersion "1.0.0-beta.1"
#define AppExeName "PCManager.exe"
#define AppId "ShineCactusPCManager"

[Setup]
AppId={{{#AppId}}
AppName={#AppName}
AppVersion={#AppVersion}
AppPublisher={#AppPublisher}
AppCopyright=Copyright (c) SHINE CACTUS
DefaultDirName={localappdata}\Programs\Shine Cactus\PC Manager
DefaultGroupName=Shine Cactus
AllowNoIcons=no
PrivilegesRequired=lowest
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
OutputDir=..\..\dist
OutputBaseFilename=ShineCactus-PCManager-Setup-1.0.0-beta.1
SetupIconFile=..\..\assets\shine_cactus_app.ico
UninstallDisplayIcon={app}\{#AppExeName}
Compression=lzma2/ultra64
SolidCompression=yes
CloseApplications=no
RestartApplications=no
RestartManagerCloseApplications=no
LicenseFile=..\..\LICENSE

[Languages]
Name: "english"; MessagesFile: "compiler:Default.isl"

[Tasks]
Name: "desktopicon"; Description: "Create a desktop shortcut"; GroupDescription: "Shortcuts:"

[Files]
Source: "..\..\build\PCManager.exe"; DestDir: "{app}"; Flags: ignoreversion

[Icons]
Name: "{group}\Shine Cactus PC Manager"; Filename: "{app}\{#AppExeName}"
Name: "{group}\Uninstall Shine Cactus PC Manager"; Filename: "{uninstallexe}"
Name: "{autodesktop}\Shine Cactus PC Manager"; Filename: "{app}\{#AppExeName}"; Tasks: desktopicon

[Run]
Filename: "{app}\{#AppExeName}"; Description: "Launch Shine Cactus PC Manager"; Flags: nowait postinstall skipifsilent
