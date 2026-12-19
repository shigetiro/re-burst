; SPDX-License-Identifier: GPL-3.0-or-later
; Inno Setup 6 installer script for re:burst (pre:burst, Windows x64)
; Invoke with: iscc /DBUILD_DIR=... /DSOURCE_DIR=... /DOUT_DIR=... /DVERSION=... packaging/windows/preburst.iss

#ifndef BUILD_DIR
  #define BUILD_DIR "..\..\build"
#endif
#ifndef SOURCE_DIR
  #define SOURCE_DIR "..\.."
#endif
#ifndef OUT_DIR
  #define OUT_DIR "..\..\dist"
#endif
#ifndef VERSION
  #define VERSION "0.1.0"
#endif

[Setup]
AppId={{8D6E4A7C-9E3B-4D4B-A1E7-2A5D8F61C001}
AppName=re:burst
AppVersion={#VERSION}
AppVerName=re:burst (pre:burst {#VERSION})
AppPublisher=re:burst
AppPublisherURL=https://github.com/team-osp/re-burst
DefaultDirName={autopf}\reburst\preburst
DefaultGroupName=re:burst
AllowNoIcons=yes
LicenseFile={#SOURCE_DIR}\LICENSE
OutputDir={#OUT_DIR}
OutputBaseFilename=preburst-windows-x64-setup
SetupIconFile={#BUILD_DIR}\generated\preburst.ico
UninstallDisplayIcon={app}\preburst_port.exe
Compression=lzma2/normal
SolidCompression=yes
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
PrivilegesRequired=lowest
PrivilegesRequiredOverridesAllowed=dialog
WizardStyle=modern

[Languages]
Name: "english"; MessagesFile: "compiler:Default.isl"

[Tasks]
Name: "desktopicon"; Description: "{cm:CreateDesktopIcon}"; GroupDescription: "{cm:AdditionalIcons}"; Flags: unchecked

[Files]
Source: "{#BUILD_DIR}\preburst_port.exe"; DestDir: "{app}"; Flags: ignoreversion
Source: "{#BUILD_DIR}\preburst-import.exe"; DestDir: "{app}"; Flags: ignoreversion
Source: "{#BUILD_DIR}\*.dll"; DestDir: "{app}"; Flags: ignoreversion skipifsourcedoesntexist

[Icons]
Name: "{group}\re:burst"; Filename: "{app}\preburst_port.exe"; IconFilename: "{app}\preburst_port.exe"
Name: "{group}\Uninstall re:burst"; Filename: "{uninstallexe}"
Name: "{autodesktop}\re:burst"; Filename: "{app}\preburst_port.exe"; IconFilename: "{app}\preburst_port.exe"; Tasks: desktopicon

[UninstallDelete]
; Remove the large imported package and shader/import caches on uninstall,
; while preserving player saves and settings in %APPDATA%\reburst\preburst.
Type: files; Name: "{localappdata}\reburst\preburst\preburst.pkg"
Type: filesandordirs; Name: "{localappdata}\reburst\preburst\import-cache"
Type: filesandordirs; Name: "{localappdata}\reburst\preburst\cache"
Type: dirifempty; Name: "{localappdata}\reburst\preburst"
Type: dirifempty; Name: "{localappdata}\reburst"
Type: files; Name: "{app}\preburst.pkg"

[Code]
var
  DiscPage: TInputFileWizardPage;

procedure InitializeWizard();
begin
  DiscPage := CreateInputFilePage(
    wpSelectTasks,
    'Game Disc Image (Optional)',
    'Import your Phantasy Star Online Episode I & II Plus (GPOE8P, rev 2) disc',
    'Select your unmodified USA .iso or .gcm disc image to import game assets now. ' +
    'If you leave this blank, re:burst will prompt on first launch.' + #13#10 + #13#10 +
    'Saves are stored in %APPDATA%\reburst\preburst\saves and preserved across uninstalls.'
  );
  DiscPage.Add(
    'Disc image (.iso or .gcm):',
    'GameCube Disc Images (*.iso;*.gcm)|*.iso;*.gcm|All Files (*.*)|*.*',
    '.iso'
  );
end;

procedure CurStepChanged(CurStep: TSetupStep);
var
  IsoPath: string;
  DataDir: string;
  PkgPath: string;
  CacheDir: string;
  Params: string;
  ResultCode: Integer;
begin
  if CurStep = ssPostInstall then
  begin
    IsoPath := Trim(DiscPage.Values[0]);
    if IsoPath <> '' then
    begin
      if not FileExists(IsoPath) then
      begin
        MsgBox('The selected disc image does not exist:' + #13#10 + IsoPath + #13#10#13#10 +
               'You can import it on first launch of re:burst.', mbError, MB_OK);
        Exit;
      end;

      DataDir := ExpandConstant('{localappdata}\reburst\preburst');
      ForceDirectories(DataDir);
      PkgPath := DataDir + '\preburst.pkg';
      CacheDir := DataDir + '\import-cache';
      ForceDirectories(CacheDir);

      WizardForm.StatusLabel.Caption := 'Importing disc assets into preburst.pkg (this may take a minute)...';
      Params := '"' + IsoPath + '" "' + PkgPath + '" "' + CacheDir + '"';
      if not Exec(ExpandConstant('{app}\preburst-import.exe'), Params, '', SW_SHOW, ewWaitUntilTerminated, ResultCode) or (ResultCode <> 0) then
      begin
        MsgBox('Importing the disc failed (exit code ' + IntToStr(ResultCode) + ').' + #13#10 +
               'Make sure it is an unmodified USA Phantasy Star Online Episode I & II Plus (GPOE8P, rev 2) ISO/GCM.' + #13#10#13#10 +
               're:burst is installed and will prompt you again on launch.', mbError, MB_OK);
      end;
    end;
  end;
end;
