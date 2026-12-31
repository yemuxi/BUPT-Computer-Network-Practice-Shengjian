#ifndef DistDir
#define DistDir SourcePath + "声间通话\dist"
#endif
[Setup]
AppId=BUPT-Shengjian-x64
AppName=声间通话
AppVersion=1.0.0
DefaultDirName={localappdata}\Programs\Shengjian
DisableDirPage=no
PrivilegesRequired=lowest
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
OutputBaseFilename=Shengjian-Setup-x64
Compression=lzma2/fast
SolidCompression=yes
WizardStyle=modern
UninstallDisplayIcon={app}\Shengjian.exe
SetupLogging=yes
[Languages]
Name: "zhcn"; MessagesFile: "compiler:Languages\ChineseSimplified.isl"
[Files]
Source: "{#DistDir}\*"; DestDir: "{app}"; Flags: ignoreversion recursesubdirs createallsubdirs
Source: "Qt-LGPL-3.0.txt"; DestDir: "{app}"; Flags: ignoreversion
Source: "THIRD_PARTY.md"; DestDir: "{app}"; Flags: ignoreversion
[Icons]
Name: "{userdesktop}\声间通话"; Filename: "{app}\Shengjian.exe"; WorkingDir: "{app}"
Name: "{userprograms}\声间通话"; Filename: "{app}\Shengjian.exe"; WorkingDir: "{app}"
[Run]
Filename: "{app}\VC_redist.x64.exe"; Parameters: "/install /passive /norestart"; StatusMsg: "正在安装 Microsoft Visual C++ x64 运行库…"; Flags: shellexec waituntilterminated; Verb: "runas"; Check: NeedRuntime
Filename: "{app}\Shengjian.exe"; Description: "启动声间通话"; Flags: nowait postinstall skipifsilent; Check: RuntimeReady
[Code]
function NeedRuntime: Boolean;
var
  Installed, Major, Minor, Build: Cardinal;
  Key: String;
begin
  Key := 'SOFTWARE\Microsoft\VisualStudio\14.0\VC\Runtimes\x64';
  Result := True;
  if RegQueryDWordValue(HKLM64, Key, 'Installed', Installed) and (Installed = 1)
    and RegQueryDWordValue(HKLM64, Key, 'Major', Major)
    and RegQueryDWordValue(HKLM64, Key, 'Minor', Minor)
    and RegQueryDWordValue(HKLM64, Key, 'Bld', Build) then
    Result := (Major < 14) or ((Major = 14) and ((Minor < 50) or ((Minor = 50) and (Build < 35719))));
  if Result then Log('VC needed') else Log('VC ready');
end;
function RuntimeReady: Boolean;
begin
  Result := not NeedRuntime;
  if not Result then
    SuppressibleMsgBox('请先运行安装目录中的 VC_redist.x64.exe，安装成功后再启动声间通话。', mbInformation, MB_OK, IDOK);
end;

