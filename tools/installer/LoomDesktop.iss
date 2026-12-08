; LoomDesktop Windows 11 Installer (Inno Setup 6)
; Per-user installation (no admin UAC required), static-CRT native binaries,
; safe upgrade/uninstall with automatic Windows taskbar restoration.

#ifndef AppVersion
  #define AppVersion "1.0.0"
#endif
#ifndef StageDir
  #define StageDir "..\..\out\release-stage"
#endif
#ifndef OutputDir
  #define OutputDir "..\..\out"
#endif

[Setup]
AppId={{B9D56C82-47F2-4A4E-8F76-78C23C4A1D91}
AppName=LoomDesktop
AppVersion={#AppVersion}
AppVerName=LoomDesktop {#AppVersion}
AppPublisher=TheCarlosS5
AppPublisherURL=https://github.com/TheCarlosS5/LoomDesktop
AppSupportURL=https://github.com/TheCarlosS5/LoomDesktop/issues
AppUpdatesURL=https://github.com/TheCarlosS5/LoomDesktop/releases
DefaultDirName={localappdata}\LoomDesktop\app
DefaultGroupName=LoomDesktop
DisableProgramGroupPage=yes
PrivilegesRequired=lowest
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
MinVersion=10.0.19041
LicenseFile={#StageDir}\LICENSE
OutputDir={#OutputDir}
OutputBaseFilename=LoomDesktop-Setup-{#AppVersion}
Compression=lzma2/max
SolidCompression=yes
WizardStyle=modern dynamic
CloseApplications=no
UninstallDisplayName=LoomDesktop {#AppVersion}
UninstallDisplayIcon={app}\loom-shell.exe

[Languages]
Name: "spanish"; MessagesFile: "compiler:Languages\Spanish.isl"
Name: "english"; MessagesFile: "compiler:Default.isl"

[CustomMessages]
spanish.TaskStartup=Iniciar LoomDesktop automáticamente al encender Windows (prioridad alta)
english.TaskStartup=Start LoomDesktop automatically at Windows sign-in (high priority)
spanish.TaskDesktop=Crear acceso directo en el escritorio
english.TaskDesktop=Create a desktop shortcut
spanish.IconSettings=Configuración de LoomDesktop
english.IconSettings=LoomDesktop Settings
spanish.IconRestore=Restaurar barra de tareas de Windows
english.IconRestore=Restore Windows Taskbar
spanish.IconGuide=Guía de uso
english.IconGuide=User Guide
spanish.IconUninstall=Desinstalar LoomDesktop
english.IconUninstall=Uninstall LoomDesktop
spanish.LaunchNow=Iniciar LoomDesktop ahora
english.LaunchNow=Launch LoomDesktop now

[Tasks]
Name: "startup"; Description: "{cm:TaskStartup}"; GroupDescription: "{cm:AdditionalIcons}"
Name: "desktopicon"; Description: "{cm:TaskDesktop}"; GroupDescription: "{cm:AdditionalIcons}"; Flags: unchecked

[Files]
Source: "{#StageDir}\loom-host.exe"; DestDir: "{app}"; Flags: ignoreversion
Source: "{#StageDir}\loom-shell.exe"; DestDir: "{app}"; Flags: ignoreversion
Source: "{#StageDir}\LICENSE"; DestDir: "{app}"; Flags: ignoreversion
Source: "{#StageDir}\LEEME.txt"; DestDir: "{app}"; Flags: ignoreversion
Source: "{#StageDir}\docs\*"; DestDir: "{app}\docs"; Flags: ignoreversion recursesubdirs createallsubdirs
Source: "{#StageDir}\assets\*"; DestDir: "{app}\assets"; Flags: ignoreversion recursesubdirs createallsubdirs

[Icons]
Name: "{group}\LoomDesktop"; Filename: "{app}\loom-host.exe"; WorkingDir: "{app}"
Name: "{group}\{cm:IconSettings}"; Filename: "{app}\loom-shell.exe"; Parameters: "--open-settings"; WorkingDir: "{app}"
Name: "{group}\{cm:IconRestore}"; Filename: "{app}\loom-shell.exe"; Parameters: "--restore-taskbar"; WorkingDir: "{app}"
Name: "{group}\{cm:IconGuide}"; Filename: "{app}\docs\GUIA.md"
Name: "{group}\{cm:IconUninstall}"; Filename: "{uninstallexe}"
Name: "{userdesktop}\LoomDesktop"; Filename: "{app}\loom-host.exe"; WorkingDir: "{app}"; Tasks: desktopicon

[Registry]
Root: HKCU; Subkey: "Software\Microsoft\Windows\CurrentVersion\Run"; ValueType: string; ValueName: "LoomDesktop"; ValueData: """{app}\loom-host.exe"" --startup"; Flags: uninsdeletevalue; Tasks: startup
Root: HKCU; Subkey: "Software\Classes\Directory\Background\shell\LoomCustomize"; Flags: uninsdeletekey dontcreatekey

[Run]
Filename: "{app}\loom-host.exe"; WorkingDir: "{app}"; Description: "{cm:LaunchNow}"; Flags: nowait postinstall skipifsilent

[Code]
const
  WM_CLOSE = $0010;

procedure StopRunningLoom(const InstallDir: string);
var
  BarWnd: HWND;
  ShellExe: string;
  ResultCode: Integer;
begin
  // First ask any running LoomDesktop instance (from any path) to exit gracefully
  // so it restores the Windows taskbar and unregisters AppBars cleanly.
  BarWnd := FindWindowByWindowName('LoomDesktop Bar');
  if BarWnd <> 0 then
  begin
    PostMessage(BarWnd, WM_CLOSE, 0, 0);
    Sleep(900);
  end;
  ShellExe := AddBackslash(InstallDir) + 'loom-shell.exe';
  if FileExists(ShellExe) then
  begin
    Exec(ShellExe, '--quit', '', SW_HIDE, ewWaitUntilTerminated, ResultCode);
  end;
  Exec(ExpandConstant('{sys}\taskkill.exe'), '/IM loom-host.exe /T /F', '', SW_HIDE, ewWaitUntilTerminated, ResultCode);
  Exec(ExpandConstant('{sys}\taskkill.exe'), '/IM loom-shell.exe /T /F', '', SW_HIDE, ewWaitUntilTerminated, ResultCode);
  if FileExists(ShellExe) then
  begin
    Exec(ShellExe, '--restore-taskbar', '', SW_HIDE, ewWaitUntilTerminated, ResultCode);
  end;
  Sleep(250);
end;

function PrepareToInstall(var NeedsRestart: Boolean): String;
begin
  StopRunningLoom(ExpandConstant('{app}'));
  Result := '';
end;

procedure CurUninstallStepChanged(CurUninstallStep: TUninstallStep);
begin
  if CurUninstallStep = usUninstall then
  begin
    StopRunningLoom(ExpandConstant('{app}'));
  end;
end;
