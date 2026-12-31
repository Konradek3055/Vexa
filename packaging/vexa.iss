; Windows installer (Inno Setup 6): VX language, VX Engine, PATH, file types. For the current user, no administrator needed.
;   iscc /DSource=out\VXEngine packaging\vexa.iss      -> out\VexaSetup-x64.exe
#ifndef Source
  #define Source "..\out\VXEngine"
#endif
#ifndef Version
  #define Version "0.0"
#endif
[Setup]
AppId={{6B0F6B1E-7C1C-4E0B-9C53-5B8A3D1E4A77}
AppName=Vexa
AppVersion={#Version}
AppPublisher=Vexa
AppPublisherURL=https://github.com/Konradek3055/Vexa
DefaultDirName={localappdata}\Programs\Vexa
DefaultGroupName=Vexa
DisableProgramGroupPage=yes
PrivilegesRequired=lowest
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
ChangesEnvironment=yes
ChangesAssociations=yes
Compression=lzma2
SolidCompression=yes
WizardStyle=modern
OutputDir=..\out
OutputBaseFilename=VexaSetup-x64
UninstallDisplayName=Vexa
UninstallDisplayIcon={app}\vx.exe
#ifdef Sign
SignTool=vexa
SignedUninstaller=yes
#endif

[Languages]
Name: "en"; MessagesFile: "compiler:Default.isl"
Name: "pl"; MessagesFile: "compiler:Languages\Polish.isl"

[CustomMessages]
en.Path=Add vx to PATH (type "vx" in any terminal)
pl.Path=Dodaj vx do PATH (wpisujesz "vx" w każdym terminalu)
en.Types=Open .vx and .vxp files with Vexa
pl.Types=Otwieraj pliki .vx i .vxp w Vexie
en.Engine=VX Engine (game editor and examples)
pl.Engine=VX Engine (edytor gier i przykłady)
en.Language=VX language (needed)
pl.Language=Język VX (wymagany)

[Types]
Name: "full"; Description: "{cm:Engine}"
Name: "custom"; Description: "{cm:Language}"; Flags: iscustom

[Components]
Name: "language"; Description: "{cm:Language}"; Types: full custom; Flags: fixed
Name: "engine"; Description: "{cm:Engine}"; Types: full

[Tasks]
Name: "path"; Description: "{cm:Path}"
Name: "types"; Description: "{cm:Types}"
Name: "desktopicon"; Description: "{cm:CreateDesktopIcon}"; Components: engine; Flags: unchecked

[Files]
Source: "{#Source}\vx.exe"; DestDir: "{app}"; Components: language; Flags: ignoreversion
; the package manager
Source: "{#Source}\vxpm.exe"; DestDir: "{app}"; Components: language; Flags: ignoreversion
Source: "{#Source}\*.dll"; DestDir: "{app}"; Components: language; Flags: ignoreversion skipifsourcedoesntexist
Source: "{#Source}\*.txt"; DestDir: "{app}"; Components: language; Flags: ignoreversion skipifsourcedoesntexist
Source: "{#Source}\vxengine.exe"; DestDir: "{app}"; Components: engine; Flags: ignoreversion
Source: "{#Source}\docs\*"; DestDir: "{app}\docs"; Components: engine; Flags: ignoreversion recursesubdirs skipifsourcedoesntexist
; the players for exported games: the APK, and the programs for the other systems in it
Source: "{#Source}\players\*"; DestDir: "{app}\players"; Components: engine; Flags: ignoreversion skipifsourcedoesntexist
; FSR and XeSS, with their licences
Source: "{#Source}\upscalers\*"; DestDir: "{app}\upscalers"; Components: engine; Flags: ignoreversion skipifsourcedoesntexist
Source: "{#Source}\examples\*"; DestDir: "{app}\examples"; Components: engine; Flags: ignoreversion recursesubdirs

[Icons]
Name: "{group}\VX Engine"; Filename: "{app}\vxengine.exe"; WorkingDir: "{userdocs}"; Components: engine
Name: "{group}\VX console"; Filename: "{app}\vx.exe"; WorkingDir: "{%USERPROFILE}"
Name: "{userdesktop}\VX Engine"; Filename: "{app}\vxengine.exe"; WorkingDir: "{userdocs}"; Tasks: desktopicon

[Registry]
Root: HKCU; Subkey: "Software\Classes\.vx"; ValueType: string; ValueData: "Vexa.Program"; Tasks: types; Flags: uninsdeletevalue
Root: HKCU; Subkey: "Software\Classes\Vexa.Program"; ValueType: string; ValueData: "VX program"; Tasks: types; Flags: uninsdeletekey
; the window stays open after the program ends
Root: HKCU; Subkey: "Software\Classes\Vexa.Program\shell\open\command"; ValueType: string; ValueData: "cmd.exe /k """"{app}\vx.exe"" ""%1"""""; Tasks: types
Root: HKCU; Subkey: "Software\Classes\.vxp"; ValueType: string; ValueData: "Vexa.Project"; Tasks: types; Components: engine; Flags: uninsdeletevalue
Root: HKCU; Subkey: "Software\Classes\Vexa.Project"; ValueType: string; ValueData: "VX Engine project"; Tasks: types; Components: engine; Flags: uninsdeletekey
Root: HKCU; Subkey: "Software\Classes\Vexa.Project\shell\open\command"; ValueType: string; ValueData: """{app}\vxengine.exe"" ""%1"""; Tasks: types; Components: engine

[UninstallDelete]
Type: filesandordirs; Name: "{app}\library"

[Run]
; the editor has updated itself: it comes back
Filename: "{app}\vxengine.exe"; Components: engine; Flags: nowait; Check: Relaunch

[Code]
function Relaunch: Boolean;
begin
  Result := ExpandConstant('{param:relaunch|0}') = '1';
end;
const Env = 'Environment';
function Without(Path, Dir: String): String;
var Part: String; P: Integer;
begin
  Result := '';
  while Path <> '' do begin
    P := Pos(';', Path);
    if P = 0 then P := Length(Path) + 1;
    Part := Copy(Path, 1, P - 1);
    Delete(Path, 1, P);
    if (Part <> '') and (CompareText(RemoveBackslash(Part), RemoveBackslash(Dir)) <> 0) then begin
      if Result <> '' then Result := Result + ';';
      Result := Result + Part;
    end;
  end;
end;
procedure SetPath(Add: Boolean);
var Path, New: String;
begin
  if not RegQueryStringValue(HKEY_CURRENT_USER, Env, 'Path', Path) then Path := '';
  New := Without(Path, ExpandConstant('{app}'));
  if Add then begin
    if New <> '' then New := New + ';';
    New := New + ExpandConstant('{app}');
  end;
  if New <> Path then RegWriteExpandStringValue(HKEY_CURRENT_USER, Env, 'Path', New);
end;
procedure CurStepChanged(Step: TSetupStep);
begin
  if (Step = ssPostInstall) and WizardIsTaskSelected('path') then SetPath(True);
end;
procedure CurUninstallStepChanged(Step: TUninstallStep);
begin
  if Step = usUninstall then SetPath(False);
end;
