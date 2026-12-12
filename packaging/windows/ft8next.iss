; SPDX-License-Identifier: GPL-3.0-or-later
; Inno Setup script for the FT-8 Next Windows installer.
;   iscc /DAppVersion=0.1.0 /DSourceDir=dist\FT8Next /DOutputDir=dist packaging\windows\ft8next.iss

#ifndef AppVersion
  #define AppVersion "0.0.0"
#endif
#ifndef SourceDir
  #define SourceDir "..\..\dist\FT8Next"
#endif
#ifndef OutputDir
  #define OutputDir "..\..\dist"
#endif

[Setup]
AppId={{6F2B8F7E-4C1D-4E7A-9B0D-3A5C8E2F1D47}
AppName=FT-8 Next
AppVersion={#AppVersion}
AppVerName=FT-8 Next {#AppVersion}
AppPublisher=HG0MV
AppPublisherURL=https://github.com/hg0mv/ft8-next
AppSupportURL=https://github.com/hg0mv/ft8-next/issues
DefaultDirName={autopf}\FT-8 Next
DefaultGroupName=FT-8 Next
DisableProgramGroupPage=yes
LicenseFile={#SourceDir}\LICENSE.txt
OutputDir={#OutputDir}
OutputBaseFilename=FT8Next-{#AppVersion}-windows-x64-setup
SetupIconFile=..\..\data\icons\ft8next.ico
UninstallDisplayIcon={app}\ft8next.exe
Compression=lzma2/max
SolidCompression=yes
WizardStyle=modern
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
PrivilegesRequiredOverridesAllowed=dialog

[Languages]
Name: "english"; MessagesFile: "compiler:Default.isl"
#if FileExists(AddBackslash(CompilerPath) + "Languages\Hungarian.isl")
Name: "hungarian"; MessagesFile: "compiler:Languages\Hungarian.isl"
#endif
Name: "german"; MessagesFile: "compiler:Languages\German.isl"
Name: "french"; MessagesFile: "compiler:Languages\French.isl"
Name: "spanish"; MessagesFile: "compiler:Languages\Spanish.isl"

[Tasks]
Name: "desktopicon"; Description: "{cm:CreateDesktopIcon}"; GroupDescription: "{cm:AdditionalIcons}"; Flags: unchecked

[Files]
Source: "{#SourceDir}\*"; DestDir: "{app}"; Flags: ignoreversion recursesubdirs createallsubdirs

[Icons]
Name: "{autoprograms}\FT-8 Next"; Filename: "{app}\ft8next.exe"
Name: "{autodesktop}\FT-8 Next"; Filename: "{app}\ft8next.exe"; Tasks: desktopicon

[Run]
Filename: "{app}\ft8next.exe"; Description: "{cm:LaunchProgram,FT-8 Next}"; Flags: nowait postinstall skipifsilent
