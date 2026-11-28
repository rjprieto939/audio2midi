; Instalador de Windows para Audio 2 MIDI (Inno Setup 6)
; Se compila en GitHub Actions con:  iscc packaging\installer.iss
; Requiere haber compilado antes Audio2Midi_VST3 y Audio2Midi_Standalone en .\build

#define ProjectName "Audio2Midi"
#define ProductName "Audio 2 MIDI"
#define Publisher "RJ Prieto Audio"
#define Version Trim(FileRead(FileOpen("..\VERSION")))
#define Artefacts "..\build\" + ProjectName + "_artefacts\Release"

[Setup]
AppId={{6C1F3B0E-8F2A-4C3B-9A51-2D7E4A9B6F10}
AppName={#ProductName}
AppVersion={#Version}
AppVerName={#ProductName} {#Version}
AppPublisher={#Publisher}
DefaultDirName={autopf}\{#ProductName}
DefaultGroupName={#ProductName}
DisableProgramGroupPage=yes
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
PrivilegesRequired=admin
OutputDir=Output
OutputBaseFilename=Audio2Midi-Setup-Windows
UninstallDisplayIcon={app}\{#ProductName}.exe
UninstallDisplayName={#ProductName}
Compression=lzma2
SolidCompression=yes
WizardStyle=modern
DisableDirPage=yes
DisableReadyPage=yes
DisableWelcomePage=yes
ShowLanguageDialog=no

[Languages]
Name: "spanish"; MessagesFile: "compiler:Languages\Spanish.isl"

[Files]
Source: "{#Artefacts}\Standalone\{#ProductName}.exe"; DestDir: "{app}"; Flags: ignoreversion
Source: "{#Artefacts}\VST3\{#ProductName}.vst3\*"; DestDir: "{commoncf64}\VST3\{#ProductName}.vst3"; Excludes: "*.ilk,*.pdb"; Flags: ignoreversion recursesubdirs createallsubdirs

[Icons]
Name: "{autoprograms}\{#ProductName}"; Filename: "{app}\{#ProductName}.exe"
Name: "{autodesktop}\{#ProductName}"; Filename: "{app}\{#ProductName}.exe"

[Run]
Filename: "{app}\{#ProductName}.exe"; Description: "Abrir {#ProductName} ahora"; Flags: nowait postinstall skipifsilent
