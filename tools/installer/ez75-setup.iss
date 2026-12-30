#ifndef MyAppVersion
  #define MyAppVersion "1.1.0"
#endif

#ifndef StageDir
  #define StageDir "..\..\dist\stage"
#endif

#ifndef OutDir
  #define OutDir "..\..\dist"
#endif

#define MyAppName "輕鬆輸入法2027"
#define MyAppPublisher "Ez75 Project"
#define MyAppURL "https://github.com/alphones/ez75-windows"

[Setup]
AppId={{7B4E2A91-6C3D-4F8A-9E12-3D5C7A8B9001}
AppName={#MyAppName}
AppVersion={#MyAppVersion}
AppPublisher={#MyAppPublisher}
AppPublisherURL={#MyAppURL}
AppSupportURL={#MyAppURL}
AppUpdatesURL={#MyAppURL}/releases
DefaultDirName={autopf}\Ez75
DefaultGroupName={#MyAppName}
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
PrivilegesRequired=admin
LicenseFile={#StageDir}\LICENSE
SetupIconFile={#StageDir}\ez75.ico
UninstallDisplayIcon={app}\ez75.ico
OutputDir={#OutDir}
OutputBaseFilename=Ez75-2027-Setup-{#MyAppVersion}
Compression=lzma2/ultra64
SolidCompression=yes
WizardStyle=modern
CloseApplications=no

[Languages]
Name: "english"; MessagesFile: "compiler:Default.isl"

[Files]
Source: "{#StageDir}\x64\eztsf.dll"; DestDir: "{app}\x64"; Flags: ignoreversion restartreplace
Source: "{#StageDir}\x86\eztsf.dll"; DestDir: "{app}\x86"; Flags: ignoreversion restartreplace
Source: "{#StageDir}\data\ez75-main.ezdict"; DestDir: "{app}\data"; Flags: ignoreversion restartreplace
Source: "{#StageDir}\data\ez75-zhuyin.ezdict"; DestDir: "{app}\data"; Flags: ignoreversion restartreplace
Source: "{#StageDir}\data\ez75-lm.ezlm"; DestDir: "{app}\data"; Flags: ignoreversion restartreplace
Source: "{#StageDir}\ezsettings.exe"; DestDir: "{app}"; Flags: ignoreversion restartreplace
Source: "{#StageDir}\ez75.ico"; DestDir: "{app}"; Flags: ignoreversion
Source: "{#StageDir}\LICENSE"; DestDir: "{app}"; Flags: ignoreversion
Source: "{#StageDir}\ezphrase.txt"; DestDir: "{app}"; Flags: ignoreversion
Source: "{#StageDir}\NOTICE.md"; DestDir: "{app}"; Flags: ignoreversion
Source: "{#StageDir}\README.md"; DestDir: "{app}"; Flags: ignoreversion
Source: "{#StageDir}\setup_appcontainer_acl.ps1"; DestDir: "{app}"; Flags: ignoreversion

[Icons]
Name: "{group}\{#MyAppName} 設定"; Filename: "{app}\ezsettings.exe"
Name: "{group}\解除安裝 {#MyAppName}"; Filename: "{uninstallexe}"

[Run]
Filename: "{sys}\icacls.exe"; Parameters: """{app}"" /grant *S-1-15-2-1:(OI)(CI)RX /T"; Flags: runhidden waituntilterminated
Filename: "{sys}\regsvr32.exe"; Parameters: "/s ""{app}\x64\eztsf.dll"""; Flags: runhidden waituntilterminated
Filename: "{syswow64}\regsvr32.exe"; Parameters: "/s ""{app}\x86\eztsf.dll"""; Flags: runhidden waituntilterminated
Filename: "{app}\ezsettings.exe"; Description: "Launch Ez75 2027 Settings"; Flags: nowait postinstall skipifsilent unchecked

[UninstallRun]
Filename: "{sys}\regsvr32.exe"; Parameters: "/u /s ""{app}\x64\eztsf.dll"""; Flags: runhidden waituntilterminated; RunOnceId: "UnregEz75x64"
Filename: "{syswow64}\regsvr32.exe"; Parameters: "/u /s ""{app}\x86\eztsf.dll"""; Flags: runhidden waituntilterminated; RunOnceId: "UnregEz75x86"

[Code]
const
  MOVEFILE_DELAY_UNTIL_REBOOT = $4;

function MoveFileExW(lpExistingFileName, lpNewFileName: string; dwFlags: LongWord): Boolean;
  external 'MoveFileExW@kernel32.dll stdcall';

procedure RotateLockedFile(const FilePath: string);
var
  OldPath: string;
  Timestamp: string;
begin
  if FileExists(FilePath) then
  begin
    Timestamp := GetDateTimeString('yyyymmddhhnnss', #0, #0);
    OldPath := FilePath + '.old.' + Timestamp;
    if RenameFile(FilePath, OldPath) then
    begin
      MoveFileExW(OldPath, '', MOVEFILE_DELAY_UNTIL_REBOOT);
    end;
  end;
end;

procedure CurStepChanged(CurStep: TSetupStep);
var
  UserDataDir: string;
  ResultCode: Integer;
begin
  if CurStep = ssInstall then
  begin
    RotateLockedFile(ExpandConstant('{app}\x64\eztsf.dll'));
    RotateLockedFile(ExpandConstant('{app}\x86\eztsf.dll'));
    RotateLockedFile(ExpandConstant('{app}\data\ez75-main.ezdict'));
    RotateLockedFile(ExpandConstant('{app}\data\ez75-zhuyin.ezdict'));
    RotateLockedFile(ExpandConstant('{app}\data\ez75-lm.ezlm'));
    RotateLockedFile(ExpandConstant('{app}\data\ez75-synth.ezdict'));
    RotateLockedFile(ExpandConstant('{app}\ezsettings.exe'));
  end
  else if CurStep = ssPostInstall then
  begin
    UserDataDir := ExpandConstant('{localappdata}\Ez75');
    ForceDirectories(UserDataDir);
    Exec(ExpandConstant('{sys}\icacls.exe'),
         '"' + UserDataDir + '" /grant *S-1-15-2-1:(OI)(CI)M /T',
         '', SW_HIDE, ewWaitUntilTerminated, ResultCode);
  end;
end;
