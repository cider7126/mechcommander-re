; The Windows installer for players: Inno Setup (jrsoftware.org, free), built
; by tools/build_package.py --installer from the package folder it has just
; staged:
;   iscc /DAppVersion=<version> /DDist=<package folder> /DStem=<Setup's name, no .exe> /O<out dir> tools\package\installer.iss
; It installs for this user by default into the BattleTech family folder,
; %LOCALAPPDATA%\Programs\BattleTech\MechCommander Gold Rebuild (or where the other
; games are, battletech-root.txt), with a Start-menu shortcut (a desktop one
; ticked by default) and an uninstaller; for every user, into
; %ProgramFiles%\BattleTech, when asked. (re-setup-kit's DESIGN.md, Where a
; game lives.) The copy of the game the setup makes goes into install\ beside
; the program (an earlier version's moves there from the player's folder at its
; first start); the player's settings (mcg.cfg), saves, story\ and the
; log live in %APPDATA%\BattleTech\MechCommander Gold Rebuild. The uninstaller and
; every update leave both alone.
; No file of the original game is in the installer.

#ifndef AppVersion
  #define AppVersion "dev"
#endif
#ifndef Dist
  #error Give /DDist=<the package folder> (build_package.py does).
#endif
; The AppId. This one is the release's, the same every version; a test build
; gives a stand-in (build_package.py --setup-appid, /DAppGuid=<GUID>) so it
; installs beside a real install and never over it. CMakeLists.txt reads this
; line for the program's own default (src/SDL/SDLSetup.cpp, setup_record_names).
#define ReleaseGuid "1E7506F5-407B-4D1C-BB84-5DD7E52AB2EB"
#ifndef AppGuid
  #define AppGuid ReleaseGuid
#endif
#define AppIdBraced "{{" + AppGuid
; With a stand-in AppId, stand-in names too (build_package.py gives them): the
; title the Apps list, the shortcuts and the game's folder are called by, and
; the family record's file name, so a test install leaves the real ones alone.
; No ' in either (they are Pascal strings in [Code] too).
#ifndef AppTitle
  #define AppTitle "MechCommander Gold Rebuild"
#endif
#ifndef RootRecordName
  #define RootRecordName "battletech-root.txt"
#endif
; All three the release's, or all three stand-ins: a stand-in AppId with the
; real names would take over the real shortcuts and family record, and the
; release's AppId with stand-in names would install over the real install.
#define StandIns (AppGuid != ReleaseGuid) + (AppTitle != "MechCommander Gold Rebuild") + (RootRecordName != "battletech-root.txt")
#if StandIns != 0 && StandIns != 3
  #error AppGuid, AppTitle and RootRecordName are all the release's or all stand-ins (build_package.py --setup-appid)
#endif
#define UninstallName "{" + AppGuid + "}_is1"
#ifndef Stem
  #define Stem "MCG-Rebuild-v" + AppVersion + "-setup"
#endif

[Setup]
; This project's own AppId, the same every version: a new installer upgrades
; the old install in place.
AppId={#AppIdBraced}}
AppName={#AppTitle}
AppVersion={#AppVersion}
AppVerName={#AppTitle} {#AppVersion}
AppPublisher={#AppTitle} (a fan project)
AppComments=MechCommander Gold (1999), reverse engineered and rebuilt. It needs your own copy of the game.
; The folder: [Code] DefaultDir. The folder page every time, an upgrade's
; too: it offers the folder already installed to, unless that is an earlier
; version's default ({autopf}\MechCommander Gold Rebuild), which moves into the
; family folder. A silent run with no /DIR (an earlier version's in-game
; update) stays where it is.
DefaultDirName={code:DefaultDir}
UsePreviousAppDir=no
DisableDirPage=no
DefaultGroupName={#AppTitle}
DisableProgramGroupPage=yes
; For this user by default (no administrator rights); every user when picked
; in the first dialog or with /ALLUSERS. Over an earlier install the scope is
; that install's (earlier versions installed for every user by default): one
; install, one Add/Remove entry.
PrivilegesRequired=lowest
PrivilegesRequiredOverridesAllowed=dialog commandline
UsePreviousPrivileges=yes
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
UninstallDisplayIcon={app}\mcg.exe
SetupIconFile=icon\mcg.ico
UninstallDisplayName={#AppTitle}
; The Setup's file name without .exe: MCG-Rebuild-v<version>-setup (build_package.py's setup_stem).
OutputBaseFilename={#Stem}
Compression=lzma2/max
SolidCompression=yes
WizardStyle=modern
#if FileExists(AddBackslash(Dist) + "LICENSE")
LicenseFile={#Dist}\LICENSE
#endif

[Tasks]
Name: "desktopicon"; Description: "{cm:CreateDesktopIcon}"; GroupDescription: "{cm:AdditionalIcons}"

[Dirs]
; The original game's files the game sets up beside the program. The game runs
; unelevated, so in an all-users install every user may change it. The
; uninstaller removes it only when empty (Inno's own rule for [Dirs]); one
; holding files is removed only when the player says so ([Code], the last step).
Name: "{app}\install"; Permissions: users-modify

[Files]
Source: "{#Dist}\*"; DestDir: "{app}"; Flags: ignoreversion recursesubdirs createallsubdirs

[InstallDelete]
; licenses\ is ours and replaced whole, so a file an earlier version shipped and this one dropped doesn't linger.
Type: filesandordirs; Name: "{app}\licenses"

[Icons]
Name: "{autoprograms}\{#AppTitle}"; Filename: "{app}\mcg.exe"; WorkingDir: "{app}"; Comment: "MechCommander Gold, rebuilt"
Name: "{autoprograms}\{#AppTitle} - Read me"; Filename: "{app}\README.txt"
Name: "{autodesktop}\{#AppTitle}"; Filename: "{app}\mcg.exe"; WorkingDir: "{app}"; Comment: "MechCommander Gold, rebuilt"; Tasks: desktopicon

[Run]
Filename: "{app}\mcg.exe"; Description: "{cm:LaunchProgram,{#AppTitle}}"; Flags: nowait postinstall skipifsilent

[UninstallDelete]
; Only what the installer put in {app}; the player's folder in %APPDATA% stays.
Type: filesandordirs; Name: "{app}\data"
Type: dirifempty; Name: "{app}"

[Messages]
UninstalledAll=%1 was removed from your computer.%n%nYour settings and saved games are kept in %APPDATA%\BattleTech\MechCommander Gold Rebuild, and the copy of the game it set up in the install folder where it was installed. Delete them to remove them too. Your own copy of MechCommander Gold was never changed.

[CustomMessages]
RemoveGameFiles=Also remove the copy of the game it set up, in %1?%n%nYour own copy of MechCommander Gold is not there and is never changed.

[Code]
// The family folder (re-setup-kit's DESIGN.md, Where a game lives): every game's
// folder in one family root, the one battletech-root.txt records, so each game
// installs beside the others. Shared by the three games' Setups, these names
// changed.
const
  GameKey = 'mcg';
  GameFolder = '{#AppTitle}';
  UninstallKey = 'Software\Microsoft\Windows\CurrentVersion\Uninstall\{#UninstallName}';

var
  PreviousLooked: Boolean;
  PreviousDir: String;

{ --- Two self-contained pieces every game's Setup shares (2026-11-28: the same in MW3, PM, MW1 Rebuild, Inception,
  Revenge); copy them as they are. --- }

{ A UTF-8 file's text (the kit writes its records UTF-8 without a BOM). LoadStringFromFile hands over the bytes as an
  AnsiString, and UTF8Decode took them through the ANSI code page first, so every letter outside it became "?". Here
  Windows decodes the bytes themselves. False (Text '') when the file can't be read or isn't UTF-8; a BOM is dropped. }
function MultiByteToWideChar(CodePage, Flags: Cardinal; const Src: AnsiString; SrcLen: Integer; Dst: String; DstLen: Integer): Integer;
  external 'MultiByteToWideChar@kernel32.dll stdcall';

function ReadUtf8File(const Path: String; var Text: String): Boolean;
var
  Raw: AnsiString;
  N: Integer;
begin
  Text := '';
  Result := False;
  if not LoadStringFromFile(Path, Raw) then exit;
  if Length(Raw) = 0 then begin
    Result := True;
    exit;
  end;
  N := MultiByteToWideChar(65001, 8, Raw, Length(Raw), Text, 0);  { CP_UTF8, MB_ERR_INVALID_CHARS }
  if N <= 0 then exit;
  SetLength(Text, N);
  if MultiByteToWideChar(65001, 8, Raw, Length(Raw), Text, N) <> N then begin
    Text := '';
    exit;
  end;
  if Ord(Text[1]) = $FEFF then Delete(Text, 1, 1);
  Result := True;
end;

{ S without spaces, tabs and line ends at either end, by index: Inno's Trim takes text through the ANSI code page, so a
  path's letters outside it became '?' (bt dev 2, case 3c). Use it, never Trim, on anything that can hold a path. }
function TrimText(const S: String): String;
var
  A, B: Integer;
begin
  A := 1;
  B := Length(S);
  while (A <= B) and ((S[A] = ' ') or (S[A] = #9) or (S[A] = #13) or (S[A] = #10)) do A := A + 1;
  while (B >= A) and ((S[B] = ' ') or (S[B] = #9) or (S[B] = #13) or (S[B] = #10)) do B := B - 1;
  Result := Copy(S, A, B - A + 1);
end;

{ Whether Dir is a whole folder path Windows takes: a drive's (X:\...) or a share's (\\server\share...), no control
  character and none of < > " | ? *, and no colon past the drive's. }
function UsableFolderPath(const Dir: String): Boolean;
var
  I: Integer;
  C: Char;
begin
  Result := False;
  if Length(Dir) < 3 then exit;
  { Each character compared as itself: Pos(C, '...') takes a Char through the ANSI code page, so a letter outside it
    (日, Cyrillic on a Western one) became '?' and matched (bt dev 2, case 3c). }
  C := Dir[1];
  if not (((Copy(Dir, 2, 2) = ':\') and (((Ord(C) >= Ord('A')) and (Ord(C) <= Ord('Z'))) or ((Ord(C) >= Ord('a')) and (Ord(C) <= Ord('z'))))) or
          (Copy(Dir, 1, 2) = '\\')) then exit;
  for I := 1 to Length(Dir) do begin
    C := Dir[I];
    if (Ord(C) < 32) or (C = '<') or (C = '>') or (C = '"') or (C = '|') or (C = '?') or (C = '*') or ((C = ':') and (I <> 2)) then exit;
  end;
  Result := True;
end;

{ One copy per AppId: Inno reads only this run's own registry root (HKA), so a run the other way (for everyone when it
  is installed for just this user, or the reverse) would install a second copy with a second Apps entry. Refused with
  plain words (a box, unless silent; always logged) while that copy's folder is there. True: refused, stop. }
function RefuseOtherScope(const Game, KeyName: String): Boolean;
var
  Key, Dir, Now_, Then_: String;
  Found: Boolean;
begin
  Result := False;
  Key := 'Software\Microsoft\Windows\CurrentVersion\Uninstall\' + KeyName;
  if IsAdminInstallMode then
    Found := RegQueryStringValue(HKCU, Key, 'Inno Setup: App Path', Dir)
  else begin
    Found := IsWin64 and RegQueryStringValue(HKLM64, Key, 'Inno Setup: App Path', Dir);
    if not Found then Found := RegQueryStringValue(HKLM32, Key, 'Inno Setup: App Path', Dir);
  end;
  if not Found or (Dir = '') then exit;
  Dir := RemoveBackslashUnlessRoot(Dir);
  if IsAdminInstallMode then begin
    Then_ := 'just you';
    Now_ := 'everyone on this computer';
  end else begin
    Then_ := 'everyone on this computer';
    Now_ := 'just you';
  end;
  if not DirExists(Dir) then begin
    Log(Game + ' Setup: a registration for ' + Then_ + ' names ' + Dir + ', which is not there: not a copy, installed for ' + Now_);
    exit;
  end;
  Log(Game + ' Setup: already installed for ' + Then_ + ' in ' + Dir + ': this run for ' + Now_ + ' refused');
  if not WizardSilent then
    MsgBox(Game + ' is already installed for ' + Then_ + ', in ' + Dir + '.' + #13#10#13#10 +
           'Uninstall it first (Settings, Apps), or run this Setup again and install it for ' + Then_ + '.', mbError, MB_OK);
  Result := True;
end;

{ --- end of the shared pieces --- }

function SameDir(A, B: String): Boolean;
begin
  Result := (A <> '') and (B <> '') and (CompareText(RemoveBackslashUnlessRoot(A), RemoveBackslashUnlessRoot(B)) = 0);
end;

function RegisteredDir(Root: Integer; var Dir: String): Boolean;
var
  Found: String;
begin
  Result := RegQueryStringValue(Root, UninstallKey, 'Inno Setup: App Path', Found) and (Found <> '');
  if Result then Dir := Found;
end;

// The earlier install's folder, in either scope, "" for none.
function PreviousAppDir(): String;
begin
  if not PreviousLooked then begin
    PreviousLooked := True;
    PreviousDir := '';
    if not RegisteredDir(HKA, PreviousDir) then
      if not RegisteredDir(HKCU, PreviousDir) then
        if not RegisteredDir(HKLM64, PreviousDir) then
          RegisteredDir(HKLM32, PreviousDir);
  end;
  Result := PreviousDir;
end;

function DirGiven(): Boolean;
var
  I: Integer;
begin
  Result := False;
  for I := 1 to ParamCount do
    if CompareText(Copy(ParamStr(I), 1, 5), '/DIR=') = 0 then Result := True;
end;

function FamilyRecord(): String;
begin
  Result := ExpandConstant('{userappdata}\BattleTech\{#RootRecordName}');
end;

// battletech-root.txt's root and scope (key=value lines, unknown keys ignored).
function RecordedRoot(var Scope: String): String;
var
  Text, Line, Key: String;
  Cut, Eq: Integer;
begin
  Result := '';
  Scope := '';
  if not ReadUtf8File(FamilyRecord(), Text) then exit;
  StringChangeEx(Text, #13#10, #10, True);
  Text := Text + #10;
  while Text <> '' do begin
    Cut := Pos(#10, Text);
    Line := Copy(Text, 1, Cut - 1);
    Delete(Text, 1, Cut);
    Eq := Pos('=', Line);
    if Eq > 0 then begin
      Key := TrimText(Copy(Line, 1, Eq - 1));
      if Key = 'root' then Result := TrimText(Copy(Line, Eq + 1, MaxInt))
      else if Key = 'scope' then Scope := TrimText(Copy(Line, Eq + 1, MaxInt));
    end;
  end;
end;

// The root a new install goes in: the recorded one while it is there or can be
// made again and is of this install's scope (never a per-user root for every
// user, never an all-users root for this user alone); else the default.
function FamilyRoot(): String;
var
  Scope: String;
begin
  Result := RecordedRoot(Scope);
  if (Result <> '') and not UsableFolderPath(Result) then begin
    Log(GameFolder + ' Setup: {#RootRecordName} names ' + Result + ', not a folder path: the default family folder is used');
    Result := '';
  end;
  if (Result <> '') and not (DirExists(Result) or DirExists(ExtractFileDir(RemoveBackslashUnlessRoot(Result)))) then Result := '';
  if IsAdminInstallMode() and (Scope <> 'all') then Result := '';
  if not IsAdminInstallMode() and (Scope = 'all') then Result := '';
  if Result = '' then begin
    if IsAdminInstallMode() then Result := ExpandConstant('{commonpf}\BattleTech')
    else Result := ExpandConstant('{userpf}\BattleTech');
  end;
end;

function DefaultDir(Param: String): String;
var
  Previous: String;
begin
  Previous := PreviousAppDir();
  // An earlier version's in-game update runs this silently and restarts the
  // program from where it was: it stays there; its next update moves it.
  if WizardSilent() and not DirGiven() and (Previous <> '') then begin
    Result := Previous;
    exit;
  end;
  // A folder the player picked stays.
  if Previous <> '' then begin
    Result := Previous;
    exit;
  end;
  Result := AddBackslash(FamilyRoot()) + GameFolder;
end;

procedure WriteUtf8(FileName: String; Lines: TArrayOfString);
var
  Temp: String;
begin
  Temp := FileName + '.new';
  if SaveStringsToUTF8FileWithoutBOM(Temp, Lines, False) then begin
    DeleteFile(FileName);
    if not RenameFile(Temp, FileName) then DeleteFile(Temp);
  end;
end;

// The game's own mark in Dir: rebuild-game-folder.txt (re-setup-kit's
// game_folder.h) with a game=<this game> line. The launcher writes it, so does
// this Setup, and an uninstall that kept the copy of the game keeps it.
function MarkedForUs(const Dir: String): Boolean;
var
  Lines: TArrayOfString;
  I: Integer;
begin
  Result := False;
  if not LoadStringsFromFile(AddBackslash(Dir) + 'rebuild-game-folder.txt', Lines) then exit;
  for I := 0 to GetArrayLength(Lines) - 1 do
    if TrimText(Lines[I]) = 'game=' + GameKey then Result := True;
end;

function HoldsAnything(const Dir: String): Boolean;
var
  F: TFindRec;
begin
  Result := False;
  if not FindFirst(AddBackslash(Dir) + '*', F) then exit;
  try
    repeat
      if (F.Name <> '.') and (F.Name <> '..') then Result := True;
    until Result or not FindNext(F);
  finally
    FindClose(F);
  end;
end;

// --- The old-installs pass, from mech3-re's tools/windows/installer.iss and the Remake's (2026-11-29). ---
var
  Notes: String;

procedure Say(const S: String);
begin
  Log(GameFolder + ' Setup: ' + S);
end;

// Said in the log and on the finish page.
procedure Note(const S: String);
begin
  Say(S);
  if Notes <> '' then Notes := Notes + #13#10#13#10;
  Notes := Notes + S;
end;


procedure CurPageChanged(CurPageID: Integer);
begin
  if (CurPageID = wpFinished) and (Notes <> '') then
    WizardForm.FinishedLabel.Caption := WizardForm.FinishedLabel.Caption + #13#10#13#10 + Notes;
end;

// Never into a folder holding someone else's files (the original game's own
// folder often has this game's name), as MW3's Setup does. Taken: the folder
// this game is installed in now, one with its mark, an empty one, a new one.
// Refused with a box a silent run (/SUPPRESSMSGBOXES) answers itself, as a
// plain MsgBox waits for ever under /VERYSILENT with /DIR at such a folder;
// always logged. False on a silent run ends it with an error.
function NextButtonClick(CurPageID: Integer): Boolean;
var
  Dir: String;
begin
  Result := True;
  if CurPageID <> wpSelectDir then exit;
  Dir := RemoveBackslashUnlessRoot(WizardDirValue());
  if SameDir(Dir, PreviousAppDir()) or MarkedForUs(Dir) or not HoldsAnything(Dir) then exit;
  Log(GameFolder + ' Setup: refused: ' + Dir + ' already holds files that are not this game''s');
  SuppressibleMsgBox(Dir + ' already holds files that are not this game''s (perhaps the original game''s own folder). ' +
                     'Pick another folder, or an empty one; ' + AddBackslash(FamilyRoot()) + GameFolder + ' is the usual one.',
                     mbError, MB_OK, IDOK);
  Result := False;
end;

function InitializeSetup(): Boolean;
begin
  Result := True;
  if RefuseOtherScope(GameFolder, '{#UninstallName}') then begin
    Result := False;
    exit;
  end;
end;

procedure CurStepChanged(CurStep: TSetupStep);
var
  Mark, Root: TArrayOfString;
  App: String;
begin
  if CurStep <> ssPostInstall then exit;
  App := ExpandConstant('{app}');
  // The game's mark (re-setup-kit's game_folder.h, its words), and the family root.
  SetArrayLength(Mark, 2);
  Mark[0] := '# A game''s folder, made by a rebuild''s launcher or the game''s setup: its program and its game files.';
  Mark[1] := 'game=' + GameKey;
  WriteUtf8(AddBackslash(App) + 'rebuild-game-folder.txt', Mark);
  SetArrayLength(Root, 4);
  Root[0] := 'root=' + ExtractFileDir(RemoveBackslashUnlessRoot(App));
  if IsAdminInstallMode() then Root[1] := 'scope=all' else Root[1] := 'scope=user';
  Root[2] := 'by=' + GameKey;
  Root[3] := 'at=' + GetDateTimeString('yyyy-mm-dd', '-', ':');
  ForceDirectories(ExtractFileDir(FamilyRecord()));
  WriteUtf8(FamilyRecord(), Root);
end;

// The game folder's two marks, which [Code] and the game wrote (the uninstaller doesn't know them), and then the
// folder itself if that left it empty (RemoveDir takes only an empty one).
procedure RemoveMarks();
begin
  DeleteFile(ExpandConstant('{app}\rebuild-game-folder.txt'));
  DeleteFile(ExpandConstant('{app}\rebuild-games.txt'));
  RemoveDir(ExpandConstant('{app}'));
end;

// The copy of the game the setup made is kept unless the player asks, once,
// in an uninstall with a player at it (default No); a silent uninstall keeps it.
// The marks stay with a kept copy (they keep it found); with no copy they go.
procedure CurUninstallStepChanged(CurUninstallStep: TUninstallStep);
var
  Install: String;
begin
  if CurUninstallStep <> usPostUninstall then exit;
  Install := ExpandConstant('{app}\install');
  if not DirExists(Install) then begin
    RemoveMarks();
    exit;
  end;
  if UninstallSilent() then exit;
  if MsgBox(FmtMessage(CustomMessage('RemoveGameFiles'), [Install]), mbConfirmation, MB_YESNO or MB_DEFBUTTON2) = IDYES then begin
    DelTree(Install, True, True, True);
    RemoveMarks();
  end;
end;
