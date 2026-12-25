; The installer for Windows, made with Inno Setup 6:
;   iscc /DVersion=0.1.0 /DBuild=..\..\build tools\windows\installer.iss
; Installs for one person without asking for an administrator, unless they choose otherwise.

[Setup]
AppId={{A549332D-6E74-4EF6-8D3A-8B4EC3336B04}
AppName=SpritzDAW
AppVersion={#Version}
AppPublisher=SpritzDAW
AppPublisherURL=https://github.com/SakethSripada/SpritzDAW
DefaultDirName={autopf}\SpritzDAW
DefaultGroupName=SpritzDAW
DisableProgramGroupPage=yes
PrivilegesRequired=lowest
PrivilegesRequiredOverridesAllowed=dialog
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
MinVersion=10.0
ChangesAssociations=yes
UninstallDisplayIcon={app}\SpritzDAW.exe
WizardStyle=modern
LicenseFile=..\..\LICENSE
Compression=lzma2
SolidCompression=yes
OutputDir=.
OutputBaseFilename=SpritzDAW-{#Version}-windows

[Tasks]
Name: desktopicon; Description: "{cm:CreateDesktopIcon}"; Flags: unchecked

[InstallDelete]
Type: filesandordirs; Name: "{app}\Sounds"

[Files]
Source: "{#Build}\src\app\SpritzDAW_artefacts\Release\SpritzDAW.exe"; DestDir: "{app}"; Flags: ignoreversion
Source: "{#Build}\src\mcp\daw-mcp.exe"; DestDir: "{app}"; Flags: ignoreversion
Source: "{#Build}\src\app\SpritzDAW_artefacts\Release\Sounds\*"; DestDir: "{app}\Sounds"; Flags: ignoreversion recursesubdirs
Source: "..\..\LICENSE"; DestDir: "{app}"
Source: "{#Build}\Licenses.txt"; DestDir: "{app}"

[Icons]
Name: "{group}\SpritzDAW"; Filename: "{app}\SpritzDAW.exe"
Name: "{autodesktop}\SpritzDAW"; Filename: "{app}\SpritzDAW.exe"; Tasks: desktopicon

[Registry]
Root: HKA; Subkey: "Software\Classes\.spritz"; ValueType: string; ValueData: "SpritzDAW.Project"; Flags: uninsdeletevalue
Root: HKA; Subkey: "Software\Classes\SpritzDAW.Project"; ValueType: string; ValueData: "SpritzDAW project"; Flags: uninsdeletekey
Root: HKA; Subkey: "Software\Classes\SpritzDAW.Project\DefaultIcon"; ValueType: string; ValueData: "{app}\SpritzDAW.exe,0"
Root: HKA; Subkey: "Software\Classes\SpritzDAW.Project\shell\open\command"; ValueType: string; ValueData: """{app}\SpritzDAW.exe"" ""%1"""

[Run]
Filename: "{app}\SpritzDAW.exe"; Description: "{cm:LaunchProgram,SpritzDAW}"; Flags: nowait postinstall skipifsilent
