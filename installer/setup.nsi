Unicode true
RequestExecutionLevel user
ManifestDPIAware true
Name "ViceWave · 罪城声浪"
Caption "ViceWave   /   罪城声浪     V2.0"
OutFile "ViceWave-v2.0-Smart-Setup.exe"
SetCompressor zlib
CRCCheck force
ShowInstDetails show
BrandingText "ViceWave    ·    HUD  V2.0"
VIProductVersion "2.0.0.1"
VIAddVersionKey "ProductName" "ViceWave"
VIAddVersionKey "FileDescription" "ViceWave · 罪城声浪安装助手"
VIAddVersionKey "FileVersion" "2.0.0.1"
VIAddVersionKey "LegalCopyright" "ViceWave contributors"

Icon "ViceWave.ico"
SilentInstall silent
Var mutex
Function .onInit
 System::Call 'kernel32::CreateMutexW(p 0,i 0,w "Local\ViceWaveSetup681")p.r0 ?e'
 Pop $1
 StrCpy $mutex $0
 StrCmp $1 0 +2
 Abort
FunctionEnd
Section
 InitPluginsDir
 ClearErrors
 SetOutPath "$PLUGINSDIR"
 File "install.py"
 File "ui.py"
 File "launch.py"
 SetOutPath "$PLUGINSDIR\payload"
 File /r "payload/*"
 SetOutPath "$PLUGINSDIR\dependencies"
 File /r "dependencies/*"
 SetOutPath "$PLUGINSDIR"
 IfErrors fail
 ExecWait '"$PLUGINSDIR\payload\ViceWave\Overlay68\runtime\ViceWave.exe" -I -B "$PLUGINSDIR\launch.py" "$EXEDIR\."' $0
 IfErrors fail
 StrCmp $0 0 done
 fail:
 MessageBox MB_ICONSTOP "安装助手启动失败，请检查临时目录空间和 ViceWave-Setup.log。"
 SetErrorLevel 1
 done:
SectionEnd
