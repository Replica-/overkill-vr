; Installer of overkill-vr. Build it with scripts\make_installer.ps1.
; Adds files to the game folder and changes none of the game's own.
#define Name "House of the Dead Overkill VR"
#define Version "1.0"
#define SteamId "246580"
#define Start "-applaunch " + SteamId + " typing:0 skip-intro"

[Setup]
AppId={{5B0F6C1E-6F0B-4E0C-9C1B-0E246580A001}
AppName={#Name}
AppVersion={#Version}
AppPublisher=overkill-vr (non-commercial fan project)
VersionInfoVersion={#Version}
DefaultDirName={code:FindGame}
AppendDefaultDirName=no
DirExistsWarning=no
DisableDirPage=no
DisableWelcomePage=no
DefaultGroupName={#Name}
DisableProgramGroupPage=yes
AllowNoIcons=yes
PrivilegesRequired=lowest
UninstallFilesDir={app}\overkill_vr
UninstallDisplayIcon={app}\HOTD_NG.exe
OutputDir=..\dist
OutputBaseFilename=overkill-vr-setup
Compression=lzma2/max
SolidCompression=yes
WizardStyle=modern
CloseApplications=no

[Messages]
WelcomeLabel2=This adds VR to The Typing of the Dead: Overkill and starts it as The House of the Dead: Overkill, with your controllers as the guns.%n%nYou need the game from Steam, SteamVR and a headset. None of the game's own files are changed, and uninstalling puts everything back.
SelectDirLabel3=The VR files go into the folder of the game, the one with HOTD_NG.exe in it.
FinishedLabel=[name] is installed.%n%nStart SteamVR, then use the new shortcut. In the game, B on your free hand opens the VR options: reload mode, gun hand and all buttons.
FinishedLabelNoIcons=[name] is installed.

[Tasks]
Name: desktop; Description: "Put a shortcut on the desktop"

[Files]
Source: "..\build\d3d9.dll"; DestDir: "{app}"; Flags: ignoreversion
Source: "..\assets\weapons\*.owm"; DestDir: "{app}\overkill_vr"; Flags: ignoreversion
Source: "..\assets\sounds\*.wav"; DestDir: "{app}\overkill_vr"; Flags: ignoreversion
Source: "..\README.md"; DestDir: "{app}\overkill_vr"; DestName: "README.txt"; Flags: ignoreversion

[INI]
; Settings that are already there stay.
Filename: "{app}\overkill_vr.ini"; Section: "overkill_vr"; Key: "out"; String: "{app}\overkill_vr\log"; Flags: createkeyifdoesntexist
Filename: "{app}\overkill_vr.ini"; Section: "overkill_vr"; Key: "windowed"; String: "1"; Flags: createkeyifdoesntexist

[Icons]
Name: "{group}\{#Name}"; Filename: "{code:SteamExe}"; Parameters: "{#Start}"; IconFilename: "{app}\HOTD_NG.exe"
Name: "{userdesktop}\{#Name}"; Filename: "{code:SteamExe}"; Parameters: "{#Start}"; IconFilename: "{app}\HOTD_NG.exe"; Tasks: desktop
#define Level(str N, str World, str Title) \
  "Name: ""{group}\Start at a level\" + N + " " + Title + """; Filename: ""{code:SteamExe}""; Parameters: """ + Start + " worldname:" + World + " gamemodename:RunLevel""; IconFilename: ""{app}\HOTD_NG.exe"""
#emit Level("1", "L1_Plantation_House", "Plantation House")
#emit Level("2", "L2_Hospital", "Hospital")
#emit Level("3", "L3_Carnival", "Carnival")
#emit Level("4", "L4_Train", "Train")
#emit Level("5", "L5_Swamps", "Swamps")
#emit Level("6", "L6_Prison", "Prison")
#emit Level("7", "L7_Labs", "Labs")
#emit Level("8", "L8_Strip_Club", "Strip Club")
#emit Level("9", "L9_Factory", "Factory")
Name: "{group}\Uninstall {#Name}"; Filename: "{uninstallexe}"

[UninstallDelete]
Type: files; Name: "{app}\overkill_vr.ini"
Type: files; Name: "{app}\overkill_vr\controls.ini"
Type: filesandordirs; Name: "{app}\overkill_vr\log"
Type: dirifempty; Name: "{app}\overkill_vr"

[Code]
const
  Folder = '\steamapps\common\Typing of the Dead Overkill';
  Mark = 'overkill-vr';

function SteamPath: String;
begin
  Result := '';
  if not RegQueryStringValue(HKCU, 'Software\Valve\Steam', 'SteamPath', Result) then
    RegQueryStringValue(HKLM32, 'SOFTWARE\Valve\Steam', 'InstallPath', Result);
  StringChangeEx(Result, '/', '\', True);
end;

function SteamExe(Param: String): String;
begin
  Result := SteamPath + '\steam.exe';
end;

function HasGame(Dir: String): Boolean;
begin
  Result := FileExists(AddBackslash(Dir) + 'HOTD_NG.exe');
end;

// The game can be in any Steam library; Steam lists them in libraryfolders.vdf.
function FindGame(Param: String): String;
var
  Lines: TArrayOfString;
  I, P: Integer;
  S: String;
begin
  Result := SteamPath + Folder;
  if HasGame(Result) then Exit;
  if LoadStringsFromFile(SteamPath + '\steamapps\libraryfolders.vdf', Lines) then
    for I := 0 to GetArrayLength(Lines) - 1 do begin
      S := Trim(Lines[I]);
      if Pos('"path"', S) <> 1 then Continue;
      S := Trim(Copy(S, 7, Length(S)));
      P := Length(S);
      if P < 3 then Continue;
      S := Copy(S, 2, P - 2);
      StringChangeEx(S, '\\', '\', True);
      if HasGame(S + Folder) then begin
        Result := S + Folder;
        Exit;
      end;
    end;
end;

// Our d3d9.dll carries its product name; other mods use the same file name.
function IsOurs(FileName: String): Boolean;
var
  Data: AnsiString;
  Wide: AnsiString;
  I: Integer;
begin
  Wide := '';
  for I := 1 to Length(Mark) do Wide := Wide + Mark[I] + #0;
  Result := LoadStringFromFile(FileName, Data) and (Pos(Wide, Data) > 0);
end;

function GameRuns: Boolean;
var
  Locator, Service, Found: Variant;
begin
  Result := False;
  try
    Locator := CreateOleObject('WbemScripting.SWbemLocator');
    Service := Locator.ConnectServer('.', 'root\cimv2');
    Found := Service.ExecQuery('SELECT ProcessId FROM Win32_Process WHERE Name="HOTD_NG.exe"');
    Result := Found.Count > 0;
  except
  end;
end;

function Problem(Dir: String): String;
var
  Dll: String;
begin
  Result := '';
  Dll := AddBackslash(Dir) + 'd3d9.dll';
  if not HasGame(Dir) then
    Result := 'The game is not in this folder: there is no HOTD_NG.exe.' + #13#10#13#10 +
              'In Steam, right-click the game, choose Manage, then Browse local files, to see where it is.'
  else if FileExists(Dll) and not IsOurs(Dll) then
    Result := 'Another mod is using d3d9.dll in this folder. Remove that mod first; this one needs the same file name.'
  else if GameRuns then
    Result := 'The game is running. Close it, then try again.';
end;

function NextButtonClick(Page: Integer): Boolean;
var
  Why: String;
begin
  Result := True;
  if Page <> wpSelectDir then Exit;
  Why := Problem(WizardDirValue);
  Result := Why = '';
  if not Result then SuppressibleMsgBox(Why, mbError, MB_OK, IDOK);
end;

function PrepareToInstall(var NeedsRestart: Boolean): String;
begin
  Result := Problem(WizardDirValue);
end;

function InitializeUninstall: Boolean;
begin
  Result := not GameRuns;
  if not Result then SuppressibleMsgBox('The game is running. Close it, then try again.', mbError, MB_OK, IDOK);
end;
