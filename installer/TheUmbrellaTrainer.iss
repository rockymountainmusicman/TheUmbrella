; TheUmbrella Trainer: trains captures on the computer itself, for TheUmbrella's "Train on this computer". Made by
; .github/workflows/trainer.yml. Two sizes of the same product: one for the processor only, and one that also uses an NVIDIA
; graphics card. Installing one replaces the other.
#ifndef MyVersion
  #define MyVersion "0.1.0"
#endif
#ifndef MyFile
  #define MyFile "TheUmbrellaTrainer-Setup"
#endif

[Setup]
AppId={{B0B1D1D5-6E0C-4C53-9D0E-2F6B7C1A84E9}
AppName=TheUmbrella Trainer
AppVersion={#MyVersion}
AppPublisher=Umberfield Audio
DefaultDirName={autopf}\Umberfield Audio\TheUmbrella Trainer
DisableDirPage=yes
DisableProgramGroupPage=yes
PrivilegesRequired=admin
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
OutputDir=Output
OutputBaseFilename={#MyFile}
Compression=lzma2/fast
SolidCompression=no
; a graphics card's part is larger than one file may be: then .bin files lie beside the installer
DiskSpanning=yes
DiskSliceSize=1900000000
WizardStyle=modern
UninstallDisplayName=TheUmbrella Trainer
MinVersion=10.0
SetupIconFile=Umberfield.ico
WizardSmallImageFile=Umberfield-wizard.bmp,Umberfield-wizard-2x.bmp

[InstallDelete]
Type: filesandordirs; Name: "{app}\_internal"

[Files]
Source: "..\dist\TheUmbrellaTrainer\*"; DestDir: "{app}"; Flags: recursesubdirs createallsubdirs ignoreversion
