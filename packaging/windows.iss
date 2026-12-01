#ifndef AppVersion
  #error Supply /DAppVersion from the compiled identity.h
#endif
#ifndef Stage
  #error Supply /DStage with the absolute CMake installation directory
#endif
[Setup]
AppId={{6273F316-598D-425F-8D3E-047BA46D9F68}
AppName=Escutenus Live
AppVersion={#AppVersion}
DefaultDirName={localappdata}\Programs\Escutenus Live
DefaultGroupName=Escutenus Live
PrivilegesRequired=lowest
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
OutputBaseFilename=Escutenus-Live-{#AppVersion}-Win64
Compression=lzma2
SolidCompression=yes
WizardStyle=modern
UninstallDisplayIcon={app}\bin\escutenus-live.exe
[Languages]
Name: "brazilianportuguese"; MessagesFile: "compiler:Languages\BrazilianPortuguese.isl"
[Files]
Source: "{#Stage}\*"; DestDir: "{app}"; Flags: recursesubdirs createallsubdirs ignoreversion
[Icons]
Name: "{group}\Escutenus Live"; Filename: "{app}\bin\escutenus-live.exe"
