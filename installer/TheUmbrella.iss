; TheUmbrella by Umberfield Audio: the Windows installer (Inno Setup 6). The GitHub build makes TheUmbrella-Setup.exe from
; this file; by hand, after a Release build, with the plugin's VST3 folder copied into Dist:
;   iscc /DMyVersion=0.1.0 /DDist=..\build\TheUmbrella_artefacts\Release installer\TheUmbrella.iss

#ifndef MyVersion
  #define MyVersion "0.1.0"
#endif
#ifndef Dist
  #define Dist "..\build\TheUmbrella_artefacts\Release"
#endif
#define MyApp "TheUmbrella"
#define MyId "TheUmbrella"
#define MyAppId "{{5F640FAD-BB80-4E70-95F3-0AB63CB58CCE}"
#define MyExe MyApp + ".exe"

[Setup]
AppId={#MyAppId}
AppName={#MyApp}
AppVersion={#MyVersion}
AppVerName={#MyApp} {#MyVersion}
AppPublisher=Umberfield Audio
DefaultDirName={autopf}\Umberfield Audio\{#MyApp}
DefaultGroupName={#MyApp}
DisableProgramGroupPage=yes
PrivilegesRequired=admin
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
OutputDir=Output
OutputBaseFilename={#MyId}-Setup
Compression=lzma2
SolidCompression=yes
WizardStyle=modern
UninstallDisplayIcon={app}\{#MyExe}
UninstallDisplayName={#MyApp}
MinVersion=10.0
SetupIconFile=Umberfield.ico
WizardSmallImageFile=Umberfield-wizard.bmp,Umberfield-wizard-2x.bmp

[Tasks]
Name: "desktopicon"; Description: "Put a {#MyApp} shortcut on the desktop"; GroupDescription: "Shortcuts:"

[Files]
Source: "{#Dist}\{#MyExe}"; DestDir: "{app}"; Flags: ignoreversion
Source: "{#Dist}\VST3\{#MyApp}.vst3\*"; DestDir: "{commoncf64}\VST3\Umberfield Audio\{#MyApp}.vst3"; Flags: recursesubdirs createallsubdirs ignoreversion
; one uninstaller for all Umberfield Audio products: the newest version stays, and it goes with the last product
Source: "uninstaller\windows\Output\Umberfield Uninstaller.exe"; DestDir: "{commonpf64}\Umberfield Audio"; Flags: sharedfile uninsnosharedfileprompt

[Icons]
Name: "{commonprograms}\Umberfield Audio\Umberfield Uninstaller"; Filename: "{commonpf64}\Umberfield Audio\Umberfield Uninstaller.exe"; Comment: "Remove Umberfield Audio products"; Flags: uninsneveruninstall
Name: "{group}\{#MyApp}"; Filename: "{app}\{#MyExe}"
Name: "{group}\Uninstall {#MyApp}"; Filename: "{uninstallexe}"
Name: "{autodesktop}\{#MyApp}"; Filename: "{app}\{#MyExe}"; Tasks: desktopicon

[Run]
Filename: "{app}\{#MyExe}"; Description: "Open {#MyApp} now"; Flags: nowait postinstall skipifsilent runasoriginaluser

[Code]
// Umberfield Uninstaller is shared by all Umberfield Audio products. Windows counts them, and takes the program away with
// the last one; its Start menu entry goes here.
procedure CurUninstallStepChanged(CurUninstallStep: TUninstallStep);
begin
  if (CurUninstallStep = usPostUninstall) and not FileExists(ExpandConstant('{commonpf64}\Umberfield Audio\Umberfield Uninstaller.exe')) then
  begin
    DeleteFile(ExpandConstant('{commonprograms}\Umberfield Audio\Umberfield Uninstaller.lnk'));
    RemoveDir(ExpandConstant('{commonprograms}\Umberfield Audio'));
    RemoveDir(ExpandConstant('{commonpf64}\Umberfield Audio'));
  end;
end;
