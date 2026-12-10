; Kiln Windows installer (Inno Setup 6).
;
; Build the plug-in first (Release), then compile this script, or just run
; packaging\windows\build_installer.ps1, which does both.
;
;   ISCC packaging\windows\Kiln.iss                       unsigned
;   ISCC /DMyAppVersion=1.1.0 packaging\windows\Kiln.iss  override the version
;   ISCC /DSIGN /S"kiln=signtool.exe sign /fd sha256 /tr http://timestamp.digicert.com /td sha256 /sha1 <thumbprint> $f" packaging\windows\Kiln.iss
;
; Signing happens inside the compiler (SignTool=) when SIGN is defined, so the
; inner Setup .tmp and the uninstaller are signed too, not just the outer .exe.

#ifndef MyAppVersion
  #define MyAppVersion "1.0.0"
#endif
#define MyAppName "Kiln"
#define MyAppPublisher "Velvet Ripple"
#define MyAppURL "https://velvetripple.art"
#define Artefacts "build\Kiln_artefacts\Release"

[Setup]
; Paths below are relative to the repository root.
SourceDir=..\..
OutputDir=dist
OutputBaseFilename=Kiln-{#MyAppVersion}-Windows-Setup
AppId={{9B62E806-DFFA-48E8-AE1C-95D172AFF921}
AppName={#MyAppName}
AppVersion={#MyAppVersion}
AppVerName={#MyAppName} {#MyAppVersion}
AppPublisher={#MyAppPublisher}
AppPublisherURL={#MyAppURL}
AppSupportURL={#MyAppURL}
VersionInfoVersion={#MyAppVersion}
DefaultDirName={autopf}\{#MyAppPublisher}\{#MyAppName}
DefaultGroupName={#MyAppPublisher}
DisableProgramGroupPage=yes
LicenseFile=LICENSE
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
PrivilegesRequired=admin
MinVersion=10.0
Compression=lzma2
SolidCompression=yes
WizardStyle=modern
UninstallDisplayName={#MyAppName} {#MyAppVersion}
CloseApplications=yes
#ifdef SIGN
SignTool=kiln
SignedUninstaller=yes
#endif

[Languages]
Name: "english"; MessagesFile: "compiler:Default.isl"

[Types]
Name: "full"; Description: "VST3 and standalone app"
Name: "vst3only"; Description: "VST3 only"
Name: "custom"; Description: "Custom"; Flags: iscustom

[Components]
Name: "vst3"; Description: "VST3 plug-in"; Types: full vst3only custom
Name: "standalone"; Description: "Standalone app"; Types: full

[Tasks]
Name: "desktopicon"; Description: "Create a desktop shortcut for the standalone app"; Components: standalone; Flags: unchecked

[Files]
; VST3 bundle -> C:\Program Files\Common Files\VST3\Kiln.vst3 (the standard location every host scans)
Source: "{#Artefacts}\VST3\Kiln.vst3\*"; DestDir: "{commoncf64}\VST3\Kiln.vst3"; Components: vst3; Flags: ignoreversion recursesubdirs createallsubdirs
Source: "{#Artefacts}\Standalone\Kiln.exe"; DestDir: "{app}"; Components: standalone; Flags: ignoreversion
Source: "LICENSE"; DestDir: "{app}"; Flags: ignoreversion
Source: "resources\fonts\OFL-*.txt"; DestDir: "{app}\licences"; Flags: ignoreversion

[Icons]
Name: "{group}\{#MyAppName}"; Filename: "{app}\Kiln.exe"; Components: standalone
Name: "{autodesktop}\{#MyAppName}"; Filename: "{app}\Kiln.exe"; Components: standalone; Tasks: desktopicon
Name: "{group}\Uninstall {#MyAppName}"; Filename: "{uninstallexe}"

[Run]
Filename: "{app}\Kiln.exe"; Description: "Launch the standalone app"; Components: standalone; Flags: nowait postinstall skipifsilent unchecked

[UninstallDelete]
Type: dirifempty; Name: "{commoncf64}\VST3\Kiln.vst3"
