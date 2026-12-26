; Inno Setup script - installs Synsmith.exe and the Synsmith VST3.
; Built by CI:  ISCC.exe /DAppVersion=0.1.0 installer\Synsmith.iss

#ifndef AppVersion
  #define AppVersion "0.1.0"
#endif

[Setup]
AppId={{3C9E2A64-5B1D-4F7A-8E3C-9D2B6A1F5E37}
AppName=Synsmith
AppVersion={#AppVersion}
AppPublisher=Synsmith
AppPublisherURL=https://github.com/brown111723/synsmith
DefaultDirName={autopf}\Synsmith
DefaultGroupName=Synsmith
OutputDir=..\dist
OutputBaseFilename=Synsmith-{#AppVersion}-Setup
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
PrivilegesRequired=admin
Compression=lzma2
SolidCompression=yes
WizardStyle=modern
LicenseFile=..\LICENSE
UninstallDisplayIcon={app}\Synsmith.exe
SetupIconFile=..\Resources\Synsmith.ico

[Tasks]
Name: "desktopicon"; Description: "Create a desktop shortcut"; GroupDescription: "Shortcuts:"
Name: "vst3"; Description: "Install the VST3 plug-in (Common Files\VST3)"; GroupDescription: "Plug-in:"

[Files]
Source: "..\build\Synsmith_artefacts\Release\Standalone\Synsmith.exe"; DestDir: "{app}"; Flags: ignoreversion
Source: "..\build\Synsmith_artefacts\Release\VST3\Synsmith.vst3\*"; DestDir: "{commoncf64}\VST3\Synsmith.vst3"; Flags: ignoreversion recursesubdirs createallsubdirs; Tasks: vst3
Source: "..\README.md"; DestDir: "{app}"; Flags: ignoreversion

[Dirs]
Name: "{userdocs}\Synsmith\Presets"

[Icons]
Name: "{group}\Synsmith"; Filename: "{app}\Synsmith.exe"
Name: "{group}\Uninstall Synsmith"; Filename: "{uninstallexe}"
Name: "{autodesktop}\Synsmith"; Filename: "{app}\Synsmith.exe"; Tasks: desktopicon

[Run]
Filename: "{app}\Synsmith.exe"; Description: "Launch Synsmith"; Flags: nowait postinstall skipifsilent
