Unicode true
!include "MUI2.nsh"
!include "x64.nsh"
!include "LogicLib.nsh"
!include "FileFunc.nsh"
!include "nsDialogs.nsh"
!define PRODUCT "Hacksoft Bridge"
!define VERSION "1.2.3"
!define EXE "HacksoftBridge.exe"
!define REGKEY "Software\Microsoft\Windows\CurrentVersion\Uninstall\HacksoftBridge"
!define RUNKEY "Software\Microsoft\Windows\CurrentVersion\Run"
Name "${PRODUCT}"
OutFile "..\Binaries\HacksoftBridge-Setup-${VERSION}-x64.exe"
InstallDir "$LOCALAPPDATA\Programs\Hacksoft Bridge"
RequestExecutionLevel user
SetCompressor /SOLID lzma
ManifestDPIAware true
VIProductVersion 1.2.3.0
VIAddVersionKey "ProductName" "${PRODUCT}"
VIAddVersionKey "CompanyName" "Hacksoft"
VIAddVersionKey "FileDescription" "Hacksoft Bridge setup for Windows x64"
VIAddVersionKey "FileVersion" "${VERSION}"
VIAddVersionKey "ProductVersion" "${VERSION}"
VIAddVersionKey "LegalCopyright" "Copyright Hacksoft"
!define MUI_ABORTWARNING
!define MUI_ICON "bridge.ico"
!define MUI_UNICON "bridge.ico"
Page custom ChooseScope ConfirmScope
!insertmacro MUI_PAGE_LICENSE "..\LICENSE.txt"
Page custom OfferClose RequestExit
!insertmacro MUI_PAGE_INSTFILES
!define MUI_FINISHPAGE_RUN "$INSTDIR\${EXE}"
!define MUI_FINISHPAGE_RUN_PARAMETERS "--setup"
!define MUI_FINISHPAGE_TEXT "Hacksoft Bridge is installed.$\r$\n$\r$\nOpen Bridge to set startup options or install the Android app over USB."
!define MUI_FINISHPAGE_RUN_TEXT "Open Hacksoft Bridge"
!insertmacro MUI_PAGE_FINISH
!insertmacro MUI_UNPAGE_CONFIRM
UninstPage custom un.OfferClose un.RequestExit
!insertmacro MUI_UNPAGE_INSTFILES
!insertmacro MUI_LANGUAGE "English"

!define BRIDGE_EXIT 114 ; QUITAPP in resource.h. WM_CLOSE only hides the main window.
Var CloseStatus
Var CloseTicks

; This mutex also covers older releases, including a copy hidden in the tray.
; Never force a shutdown, and never close a running app during silent setup.
!macro CheckRunning
  System::Call 'kernel32::OpenMutexW(i 0x100000, i 0, w "Local\Hacksoft.Bridge.Client.1") p.r0'
  ${If} $0 != 0
    System::Call 'kernel32::CloseHandle(p r0)'
  ${EndIf}
!macroend

!macro RequireStopped
  !insertmacro CheckRunning
  ${If} $0 != 0
    SetErrorLevel 2
    MessageBox MB_OK|MB_ICONEXCLAMATION "Hacksoft Bridge is still running. No files were changed. Run setup interactively to close the app." /SD IDOK
    Abort
  ${EndIf}
!macroend

!macro ClosePage PREFIX
Function ${PREFIX}OfferClose
  !insertmacro CheckRunning
  ${If} $0 == 0
    Abort
  ${EndIf}
  !insertmacro MUI_HEADER_TEXT "Close Bridge and continue" "Hacksoft Bridge is running on this PC."
  nsDialogs::Create 1018
  Pop $0
  ${If} $0 == error
    Abort
  ${EndIf}
  ${NSD_CreateLabel} 0 2u 100% 40u "Setup can close Hacksoft Bridge for you. This ends the Bluetooth session and stops live logging. Your saved files, pairing and settings stay in place."
  Pop $0
  ${NSD_CreateLabel} 0 51u 100% 56u "Choose Close app to continue, or Cancel to leave it running."
  Pop $CloseStatus
  GetDlgItem $1 $HWNDPARENT 1
  ${NSD_SetText} $1 "Close app"
  nsDialogs::Show
FunctionEnd

Function ${PREFIX}RequestExit
  !insertmacro CheckRunning
  ${If} $0 == 0
    Return
  ${EndIf}
  FindWindow $1 "#32770" "Hacksoft Bridge"
  StrCmp $1 0 cannotFind
  ; Match both the executable name and the Bridge controls before sending Exit.
  System::Call 'user32::GetWindowThreadProcessId(p r1, *i .r2)'
  System::Call 'kernel32::OpenProcess(i 0x1000, i 0, i r2) p.r3'
  StrCmp $3 0 cannotFind
  StrCpy $4 ${NSIS_MAX_STRLEN}
  System::Call 'kernel32::QueryFullProcessImageNameW(p r3, i 0, w .r5, *i r4) i.r6'
  System::Call 'kernel32::CloseHandle(p r3)'
  StrCmp $6 0 cannotFind
  ${GetFileName} "$5" $6
  StrCmp $6 "${EXE}" 0 cannotFind
  GetDlgItem $3 $1 110
  StrCmp $3 0 cannotFind
  GetDlgItem $3 $1 103
  StrCmp $3 0 cannotFind
  System::Call 'user32::IsWindowEnabled(p r1) i.r4'
  StrCmp $4 0 busy
  System::Call 'user32::GetWindowThreadProcessId(p r1, *i .r4)'
  StrCmp $4 $2 0 cannotFind
  System::Call 'user32::PostMessageW(p r1, i ${WM_COMMAND}, p ${BRIDGE_EXIT}, p 0) i.r0'
  StrCmp $0 0 cannotFind
  ${NSD_SetText} $CloseStatus "Waiting for Bridge to finish saving and exit..."
  StrCpy $CloseTicks 40
waitForExit:
  Sleep 100
  !insertmacro CheckRunning
  ${If} $0 == 0
    Return
  ${EndIf}
  IntOp $CloseTicks $CloseTicks - 1
  IntCmp $CloseTicks 0 timeout waitForExit waitForExit
timeout:
  ${NSD_SetText} $CloseStatus "Bridge has not finished closing. Finish any active work in Bridge and try again. Setup will not force it to quit."
  Abort
busy:
  ${NSD_SetText} $CloseStatus "A Bridge dialog is open. Finish the current task or close the dialog, then select Close app."
  Abort
cannotFind:
  ${NSD_SetText} $CloseStatus "Setup cannot identify the running copy. Open Bridge from the tray and choose Exit. Then select Close app again."
  Abort
FunctionEnd
!macroend

!insertmacro ClosePage ""
!insertmacro ClosePage "un."


Var ScopeAll
Var ScopeThis
Var Machine
Var AppLabel
Var Registration

; The interactive wizard runs as the original user. Only the fixed machine
; installation path and shared shortcuts need an elevated worker.
Function ChooseScope
  !insertmacro MUI_HEADER_TEXT "Who should use Hacksoft Bridge?" "Each Windows account keeps its own settings and pairing."
  nsDialogs::Create 1018
  Pop $0
  ${If} $0 == error
    SetErrorLevel 3
    Quit
  ${EndIf}
  ${NSD_CreateRadioButton} 0 4u 100% 13u "All users on this PC (administrator approval required)"
  Pop $ScopeAll
  ${NSD_CreateLabel} 12u 20u 93% 22u "$PROGRAMFILES64\Hacksoft Bridge"
  Pop $0
  ${NSD_CreateRadioButton} 0 46u 100% 13u "Only my Windows account"
  Pop $ScopeThis
  ${NSD_CreateLabel} 12u 62u 93% 25u "$LOCALAPPDATA\Programs\Hacksoft Bridge"
  Pop $0
  ${NSD_CreateLabel} 0 91u 100% 38u "Setup adds a Start menu shortcut. Select the existing installation to update it. Changing the scope creates a separate copy."
  Pop $0
  ${If} $Machine == 1
    ${NSD_Check} $ScopeAll
  ${Else}
    ${NSD_Check} $ScopeThis
  ${EndIf}
  nsDialogs::Show
FunctionEnd

Function ConfirmScope
  ${NSD_GetState} $ScopeAll $Machine
  ${If} $Machine != 1
    MessageBox MB_YESNO|MB_ICONQUESTION "Install Hacksoft Bridge for this Windows account only?$\r$\n$\r$\n$LOCALAPPDATA\Programs\Hacksoft Bridge" IDYES +2
      Abort
  ${EndIf}
FunctionEnd

Function .onInit
  ${IfNot} ${RunningX64}
    MessageBox MB_OK|MB_ICONSTOP "This installer requires 64-bit Windows." /SD IDOK
    Abort
  ${EndIf}
  SetRegView 64
  SetShellVarContext current
  StrCpy $Machine 0
  ${If} ${Silent}
    ${GetParameters} $0
    ClearErrors
    ${GetOptions} $0 "/ALLUSERS" $1
    ${IfNot} ${Errors}
      UserInfo::GetAccountType
      Pop $1
      ${If} $1 != "Admin"
        SetErrorLevel 740
        Quit
      ${EndIf}
      StrCpy $Machine 1
    ${EndIf}
  ${Else}
    ReadRegStr $0 SHCTX "${REGKEY}" "InstallLocation"
    StrCmp $0 "$LOCALAPPDATA\Programs\Hacksoft Bridge" +2
      StrCpy $Machine 1
  ${EndIf}
FunctionEnd

Section "Hacksoft Bridge"
  !insertmacro RequireStopped
  StrCpy $INSTDIR "$LOCALAPPDATA\Programs\Hacksoft Bridge"
  StrCpy $AppLabel "${PRODUCT}"
  StrCpy $Registration "${REGKEY}"
  ${If} $Machine == 1
  ${AndIfNot} ${Silent}
    DetailPrint "Waiting for administrator approval..."
    ClearErrors
    ExecShellWait "runas" "$EXEPATH" "/S /ALLUSERS" SW_SHOWNORMAL
    ${If} ${Errors}
      MessageBox MB_YESNO|MB_ICONQUESTION "Setup did not get administrator approval. Install for this Windows account only?$\r$\n$\r$\n$INSTDIR" IDYES localOnly
      SetErrorLevel 1
      Quit
localOnly:
      StrCpy $Machine 0
    ${Else}
      ReadRegStr $0 HKLM "${REGKEY}AllUsers" "DisplayVersion"
      StrCmp $0 "${VERSION}" 0 failedMachine
      IfFileExists "$PROGRAMFILES64\Hacksoft Bridge\${EXE}" 0 failedMachine
      StrCpy $INSTDIR "$PROGRAMFILES64\Hacksoft Bridge"
      Goto complete
failedMachine:
      SetErrorLevel 3
      MessageBox MB_ICONSTOP|MB_OK "Setup could not verify the installation for all users. Check that Bridge is closed in every Windows session and try again."
      Abort
    ${EndIf}
  ${EndIf}
  ${If} $Machine == 1
    SetShellVarContext all
    StrCpy $INSTDIR "$PROGRAMFILES64\Hacksoft Bridge"
    StrCpy $AppLabel "${PRODUCT} (all users)"
    StrCpy $Registration "${REGKEY}AllUsers"
  ${EndIf}
  ClearErrors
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
  CreateShortCut "$SMPROGRAMS\$AppLabel.lnk" "$INSTDIR\${EXE}"
  WriteRegStr SHCTX "$Registration" "DisplayName" "$AppLabel"
  WriteRegStr SHCTX "$Registration" "Publisher" "Hacksoft"
  WriteRegStr SHCTX "$Registration" "InstallLocation" "$INSTDIR"
  WriteRegStr SHCTX "$Registration" "DisplayIcon" "$INSTDIR\${EXE}"
  WriteRegStr SHCTX "$Registration" "UninstallString" '"$INSTDIR\Uninstall.exe"'
  WriteRegStr SHCTX "$Registration" "QuietUninstallString" '"$INSTDIR\Uninstall.exe" /S'
  WriteRegDWORD SHCTX "$Registration" "NoModify" 1
  WriteRegDWORD SHCTX "$Registration" "NoRepair" 1
  IfErrors failedWrite
  WriteRegStr SHCTX "$Registration" "DisplayVersion" "${VERSION}"
  IfErrors failedWrite complete
failedWrite:
  SetErrorLevel 3
  Abort "Setup could not write the application files or shortcuts."
complete:
SectionEnd

Function un.onInit
  SetRegView 64
  SetShellVarContext current
  StrCpy $AppLabel "${PRODUCT}"
  StrCpy $Registration "${REGKEY}"
  ${If} $INSTDIR == "$PROGRAMFILES64\Hacksoft Bridge"
    UserInfo::GetAccountType
    Pop $0
    ${If} $0 != "Admin"
      ${If} ${Silent}
        SetErrorLevel 740
        Quit
      ${EndIf}
      ClearErrors
      ExecShell "runas" "$PROGRAMFILES64\Hacksoft Bridge\Uninstall.exe"
      IfErrors 0 +2
        SetErrorLevel 1
      Quit
    ${EndIf}
    SetShellVarContext all
    StrCpy $AppLabel "${PRODUCT} (all users)"
    StrCpy $Registration "${REGKEY}AllUsers"
  ${ElseIf} $INSTDIR != "$LOCALAPPDATA\Programs\Hacksoft Bridge"
    SetErrorLevel 3
    Abort
  ${EndIf}
FunctionEnd

Section "Uninstall"
  !insertmacro RequireStopped
  ReadRegStr $0 HKCU "${RUNKEY}" "HacksoftBridge"
  ${If} $0 == '"$INSTDIR\${EXE}" --tray'
  ${OrIf} $0 == '"$INSTDIR\${EXE}" --tray --hotspot'
  ${OrIf} $0 == '"$INSTDIR\${EXE}" --tray --hotspot --adb'
    DeleteRegValue HKCU "${RUNKEY}" "HacksoftBridge"
  ${EndIf}
  ReadRegStr $0 SHCTX "$Registration" "InstallLocation"
  ${If} $0 == "$INSTDIR"
    Delete "$SMPROGRAMS\$AppLabel.lnk"
    DeleteRegKey SHCTX "$Registration"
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
