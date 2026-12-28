Unicode true
!include "MUI2.nsh"
!include "x64.nsh"
!include "LogicLib.nsh"
!define PRODUCT "Hacksoft Bridge"
!define VERSION "1.2.0"
!define EXE "HacksoftBridge.exe"
!define REGKEY "Software\Microsoft\Windows\CurrentVersion\Uninstall\HacksoftBridge"
!define RUNKEY "Software\Microsoft\Windows\CurrentVersion\Run"
Name "${PRODUCT}"
OutFile "..\Binaries\HacksoftBridge-Setup-${VERSION}-x64.exe"
InstallDir "$LOCALAPPDATA\Programs\Hacksoft Bridge"
RequestExecutionLevel user
SetCompressor /SOLID lzma
ManifestDPIAware true
VIProductVersion 1.2.0.0
VIAddVersionKey "ProductName" "${PRODUCT}"
VIAddVersionKey "CompanyName" "Hacksoft"
VIAddVersionKey "FileDescription" "Hacksoft Bridge setup for Windows x64"
VIAddVersionKey "FileVersion" "${VERSION}"
VIAddVersionKey "ProductVersion" "${VERSION}"
VIAddVersionKey "LegalCopyright" "Copyright Hacksoft"
!define MUI_ABORTWARNING
!define MUI_ICON "bridge.ico"
!define MUI_UNICON "bridge.ico"
!define MUI_WELCOMEPAGE_TEXT "Install Hacksoft Bridge for this Windows account. The setup wizard can also install the Android app over USB.$\r$\n$\r$\nExit any running copy of Hacksoft Bridge from its tray icon before you continue."
!insertmacro MUI_PAGE_WELCOME
!insertmacro MUI_PAGE_LICENSE "..\LICENSE.txt"
!insertmacro MUI_PAGE_INSTFILES
!define MUI_FINISHPAGE_RUN "$INSTDIR\${EXE}"
!define MUI_FINISHPAGE_RUN_PARAMETERS "--setup"
!define MUI_FINISHPAGE_RUN_TEXT "Open Bridge to choose startup and Android setup options"
!insertmacro MUI_PAGE_FINISH
!insertmacro MUI_UNPAGE_CONFIRM
!insertmacro MUI_UNPAGE_INSTFILES
!insertmacro MUI_LANGUAGE "English"

!macro CheckRunning
checkAgain:
  System::Call 'kernel32::OpenMutexW(i 0x100000, i 0, w "Local\Hacksoft.Bridge.Client.1") p.r0'
  ${If} $0 != 0
    System::Call 'kernel32::CloseHandle(p r0)'
    MessageBox MB_RETRYCANCEL|MB_ICONEXCLAMATION "Hacksoft Bridge is running. Right-click its tray icon, choose Exit, then retry." /SD IDCANCEL IDRETRY checkAgain
    Abort
  ${EndIf}
!macroend

Function .onInit
  ${IfNot} ${RunningX64}
    MessageBox MB_OK|MB_ICONSTOP "This installer requires 64-bit Windows." /SD IDOK
    Abort
  ${EndIf}
  SetRegView 64
  SetShellVarContext current
  !insertmacro CheckRunning
FunctionEnd

Section "Hacksoft Bridge"
  SetOutPath "$INSTDIR"
  File "${EXE}"
  File "..\LICENSE.txt"
  File "..\docs\MANUAL.md"
  SetOutPath "$INSTDIR\ThirdParty\android"
  File "..\ThirdParty\android\*.TXT"
  SetOutPath "$INSTDIR\ThirdParty\dotnet"
  File "..\ThirdParty\dotnet\*.TXT"
  SetOutPath "$INSTDIR"
  WriteUninstaller "$INSTDIR\Uninstall.exe"
  CreateShortCut "$SMPROGRAMS\Hacksoft Bridge.lnk" "$INSTDIR\${EXE}"
  WriteRegStr HKCU "${REGKEY}" "DisplayName" "${PRODUCT}"
  WriteRegStr HKCU "${REGKEY}" "DisplayVersion" "${VERSION}"
  WriteRegStr HKCU "${REGKEY}" "Publisher" "Hacksoft"
  WriteRegStr HKCU "${REGKEY}" "InstallLocation" "$INSTDIR"
  WriteRegStr HKCU "${REGKEY}" "DisplayIcon" "$INSTDIR\${EXE}"
  WriteRegStr HKCU "${REGKEY}" "UninstallString" '"$INSTDIR\Uninstall.exe"'
  WriteRegStr HKCU "${REGKEY}" "QuietUninstallString" '"$INSTDIR\Uninstall.exe" /S'
  WriteRegDWORD HKCU "${REGKEY}" "NoModify" 1
  WriteRegDWORD HKCU "${REGKEY}" "NoRepair" 1
SectionEnd

Function un.onInit
  SetRegView 64
  SetShellVarContext current
  !insertmacro CheckRunning
FunctionEnd

Section "Uninstall"
  ReadRegStr $0 HKCU "${RUNKEY}" "HacksoftBridge"
  ${If} $0 == '"$INSTDIR\${EXE}" --tray'
    DeleteRegValue HKCU "${RUNKEY}" "HacksoftBridge"
  ${EndIf}
  ReadRegStr $0 HKCU "${REGKEY}" "InstallLocation"
  ${If} $0 == "$INSTDIR"
    Delete "$SMPROGRAMS\Hacksoft Bridge.lnk"
    DeleteRegKey HKCU "${REGKEY}"
  ${EndIf}
  Delete "$INSTDIR\${EXE}"
  Delete "$INSTDIR\LICENSE.txt"
  Delete "$INSTDIR\MANUAL.md"
  Delete "$INSTDIR\ThirdParty\android\LICENSE.TXT"
  Delete "$INSTDIR\ThirdParty\android\THIRD-PARTY-NOTICES.TXT"
  Delete "$INSTDIR\ThirdParty\dotnet\LICENSE.TXT"
  Delete "$INSTDIR\ThirdParty\dotnet\THIRD-PARTY-NOTICES.TXT"
  RMDir "$INSTDIR\ThirdParty\android"
  RMDir "$INSTDIR\ThirdParty\dotnet"
  RMDir "$INSTDIR\ThirdParty"
  Delete "$INSTDIR\Uninstall.exe"
  RMDir "$INSTDIR"
SectionEnd
