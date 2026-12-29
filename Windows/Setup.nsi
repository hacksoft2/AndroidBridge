Unicode true
!include "MUI2.nsh"
!include "x64.nsh"
!include "LogicLib.nsh"
!include "FileFunc.nsh"
!include "nsDialogs.nsh"
!define PRODUCT "Hacksoft Android Bridge"
!define VERSION "1.7.1"
!define EXE "HacksoftBridge.exe"
!define REGKEY "Software\Microsoft\Windows\CurrentVersion\Uninstall\HacksoftBridge"
!define RUNKEY "Software\Microsoft\Windows\CurrentVersion\Run"
Name "${PRODUCT}"
Caption "${PRODUCT} Setup"
OutFile "..\Binaries\Hacksoft Android Bridge Setup ${VERSION} x64.exe"
InstallDir ""
RequestExecutionLevel user
SetCompressor /SOLID lzma
ManifestDPIAware true
VIProductVersion 1.7.1.0
VIAddVersionKey "ProductName" "${PRODUCT}"
VIAddVersionKey "CompanyName" "Hacksoft"
VIAddVersionKey "FileDescription" "${PRODUCT} Setup"
VIAddVersionKey "FileVersion" "${VERSION}"
VIAddVersionKey "ProductVersion" "${VERSION}"
VIAddVersionKey "LegalCopyright" "Copyright Hacksoft"
!define MUI_ABORTWARNING
!define MUI_ICON "bridge.ico"
!define MUI_UNICON "bridge.ico"
Page custom ChooseScope ConfirmScope
!define MUI_DIRECTORYPAGE_TEXT_TOP "Choose the folder for Hacksoft Android Bridge. Browse to select a different folder. For a shared installation, use a folder that other users can read but only administrators can change."
!define MUI_PAGE_CUSTOMFUNCTION_LEAVE ConfirmDirectory
!insertmacro MUI_PAGE_DIRECTORY
!insertmacro MUI_PAGE_LICENSE "..\LICENSE.txt"
Page custom OfferClose RequestExit
!insertmacro MUI_PAGE_INSTFILES
!define MUI_FINISHPAGE_RUN "$INSTDIR\${EXE}"
!define MUI_FINISHPAGE_RUN_PARAMETERS "--setup"
!define MUI_FINISHPAGE_TEXT "Hacksoft Android Bridge is installed.$\r$\n$\r$\nOpen Bridge to set startup options or install the Android app over USB."
!define MUI_FINISHPAGE_RUN_TEXT "Open Hacksoft Android Bridge"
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
    MessageBox MB_OK|MB_ICONEXCLAMATION "Hacksoft Android Bridge is still running. No files were changed. Run setup interactively to close the app." /SD IDOK
    Abort
  ${EndIf}
!macroend

!macro ClosePage PREFIX
Function ${PREFIX}OfferClose
  !insertmacro CheckRunning
  ${If} $0 == 0
    Abort
  ${EndIf}
  !insertmacro MUI_HEADER_TEXT "Close Bridge and continue" "Hacksoft Android Bridge is running on this PC."
  nsDialogs::Create 1018
  Pop $0
  ${If} $0 == error
    Abort
  ${EndIf}
  ${NSD_CreateLabel} 0 2u 100% 40u "Setup can close Hacksoft Android Bridge for you. This ends the Bluetooth session and stops live logging. Your saved files, pairing and settings stay in place."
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
  FindWindow $1 "#32770" "${PRODUCT} ${VERSION}"
  StrCmp $1 0 0 +2
    FindWindow $1 "#32770" "Hacksoft Android Bridge 1.7.0"
  StrCmp $1 0 0 +2
    FindWindow $1 "#32770" "Hacksoft Android Bridge 1.6.1"
  StrCmp $1 0 0 +2
    FindWindow $1 "#32770" "Hacksoft Android Bridge 1.6.0"
  StrCmp $1 0 0 +2
    FindWindow $1 "#32770" "Hacksoft Android Bridge 1.5.0"
  StrCmp $1 0 0 +2
    FindWindow $1 "#32770" "Hacksoft Android Bridge"
  StrCmp $1 0 0 +2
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

Var UserPath
Var SharedPath
Var Previous
Var Other
Var Requested
Var LocationError

; The interactive wizard stays in the original Windows account.
Function ChooseScope
  !insertmacro MUI_HEADER_TEXT "Who should use Hacksoft Android Bridge?" "Each Windows account keeps its own settings and pairing."
  nsDialogs::Create 1018
  Pop $0
  ${If} $0 == error
    SetErrorLevel 3
    Quit
  ${EndIf}
  ${NSD_CreateRadioButton} 0 4u 100% 13u "All users on this PC (administrator approval required)"
  Pop $ScopeAll
  ${NSD_CreateLabel} 12u 20u 93% 22u "Shared Start menu shortcut. The next page lets you choose the folder."
  Pop $0
  ${NSD_CreateRadioButton} 0 46u 100% 13u "Only my Windows account"
  Pop $ScopeThis
  ${NSD_CreateLabel} 12u 62u 93% 25u "Personal Start menu shortcut. No administrator approval is needed."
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

Function LoadLocations
  ReadRegStr $UserPath HKCU "${REGKEY}" "InstallLocation"
  ReadRegStr $SharedPath HKLM "${REGKEY}AllUsers" "InstallLocation"
  ${If} $Machine == 1
    StrCpy $Previous $SharedPath
    StrCpy $Other $UserPath
    StrCpy $INSTDIR "$PROGRAMFILES64\Hacksoft\Android Bridge"
  ${Else}
    StrCpy $Previous $UserPath
    StrCpy $Other $SharedPath
    StrCpy $INSTDIR "$LOCALAPPDATA\Programs\Hacksoft\Android Bridge"
  ${EndIf}
  ; Keep custom paths. Move only the former default for the chosen scope.
  ${If} $Machine == 1
    StrCmp $Previous "$PROGRAMFILES64\Hacksoft Bridge" doneLocations
  ${Else}
    StrCmp $Previous "$LOCALAPPDATA\Programs\Hacksoft Bridge" doneLocations
  ${EndIf}
  ${If} $Previous != ""
    StrCpy $INSTDIR "$Previous"
  ${EndIf}
doneLocations:
FunctionEnd

Function ConfirmScope
  ${NSD_GetState} $ScopeAll $Machine
  Call LoadLocations
FunctionEnd

; Validate in the worker too. Do not mix installations or overwrite another
; application's files. An existing installation can be updated in place.
Function ValidateLocation
  StrCpy $LocationError "Select a dedicated folder on a local drive."
  StrCpy $0 $INSTDIR 2 1
  StrCmp $0 ":\" 0 invalid
  System::Call 'kernel32::GetFullPathNameW(w "$INSTDIR", i ${NSIS_MAX_STRLEN}, w .r1, p 0) i.r0'
  StrCmp $0 0 invalid
  StrCpy $INSTDIR "$1"
  StrLen $0 "$INSTDIR"
  IntCmp $0 3 invalid invalid +1
  StrCpy $LocationError "Choose a shorter folder name so that startup and removal work correctly."
  IntCmp $0 204 +1 +1 invalid
  StrCpy $LocationError "The other installation uses that folder. Choose a separate folder."
  StrCmp $INSTDIR $Other invalid
  StrCmp $INSTDIR $Previous valid
  StrCpy $LocationError "Choose an empty folder or create a new folder for Hacksoft Android Bridge."
  IfFileExists "$INSTDIR\*.*" 0 valid
  FindFirst $0 $1 "$INSTDIR\*.*"
checkItem:
  StrCmp $1 "" done
  StrCmp $1 "." skip
  StrCmp $1 ".." skip
  FindClose $0
  Goto invalid
skip:
  FindNext $0 $1
  Goto checkItem
done:
  FindClose $0
valid:
  StrCpy $LocationError ""
invalid:
  ClearErrors
FunctionEnd

Function ConfirmDirectory
  Call ValidateLocation
  ${If} $LocationError != ""
    MessageBox MB_OK|MB_ICONEXCLAMATION "$LocationError"
    Abort
  ${EndIf}
  ${If} $Previous != ""
  ${AndIf} $Previous != $INSTDIR
    MessageBox MB_YESNO|MB_ICONQUESTION "Move Hacksoft Android Bridge to $INSTDIR?$\r$\n$\r$\nAfter installation, setup removes the old app files from $Previous. Your preferences and pairing stay in place." IDYES +2
      Abort
  ${ElseIf} $Machine != 1
    MessageBox MB_YESNO|MB_ICONQUESTION "Install Hacksoft Android Bridge for this Windows account only?$\r$\n$\r$\n$INSTDIR" IDYES +2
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
    ; NSIS reads /D= as the final argument, including unquoted spaces.
    StrCpy $Requested "$INSTDIR"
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
    Call LoadLocations
    ${If} $Requested != ""
      StrCpy $INSTDIR "$Requested"
    ${EndIf}
  ${Else}
    Call LoadLocations
    StrCmp $UserPath "" 0 +2
      StrCpy $Machine 1
  ${EndIf}
FunctionEnd

!macro RemoveAppFiles ROOT
  Delete "${ROOT}\HacksoftBridge.Core.dll"
  Delete "${ROOT}\${EXE}"
  Delete "${ROOT}\LICENSE.txt"
  Delete "${ROOT}\MANUAL.md"
  Delete "${ROOT}\ANDROID.md"
  Delete "${ROOT}\POWERSHELL.md"
  Delete "${ROOT}\ThirdParty\android\LICENSE.TXT"
  Delete "${ROOT}\ThirdParty\android\THIRD-PARTY-NOTICES.TXT"
  Delete "${ROOT}\ThirdParty\dotnet\LICENSE.TXT"
  Delete "${ROOT}\ThirdParty\dotnet\THIRD-PARTY-NOTICES.TXT"
  RMDir "${ROOT}\ThirdParty\android"
  RMDir "${ROOT}\ThirdParty\dotnet"
  RMDir "${ROOT}\ThirdParty"
  Delete "${ROOT}\Uninstall.exe"
  RMDir "${ROOT}"
!macroend

Section "Hacksoft Android Bridge"
  !insertmacro RequireStopped
  StrCpy $AppLabel "${PRODUCT}"
  StrCpy $Registration "${REGKEY}"
  Call ValidateLocation
  StrCmp $LocationError "" +3
    SetErrorLevel 3
    Abort "$LocationError"
  ${If} $Machine == 1
  ${AndIfNot} ${Silent}
    DetailPrint "Waiting for administrator approval..."
    ClearErrors
    ExecShellWait "runas" "$EXEPATH" "/S /ALLUSERS /D=$INSTDIR" SW_SHOWNORMAL
    ${If} ${Errors}
      MessageBox MB_YESNO|MB_ICONQUESTION "Setup did not get administrator approval. Choose a folder for your Windows account only?" IDYES localOnly
      SetErrorLevel 1
      Quit
localOnly:
      StrCpy $Machine 0
      Call LoadLocations
      nsDialogs::SelectFolderDialog "Install Hacksoft Android Bridge for your account" "$INSTDIR"
      Pop $0
      StrCmp $0 error canceled
      StrCmp $0 "" canceled
      StrCpy $INSTDIR $0
      Call ValidateLocation
      ${If} $LocationError != ""
        MessageBox MB_OK|MB_ICONEXCLAMATION "$LocationError"
        Goto localOnly
      ${EndIf}
      ${If} $Previous != ""
      ${AndIf} $Previous != $INSTDIR
        MessageBox MB_YESNO|MB_ICONQUESTION "Move this account's app from $Previous to $INSTDIR? Setup removes the old app files after installation." IDNO canceled
      ${EndIf}
    ${Else}
      ReadRegStr $0 HKLM "${REGKEY}AllUsers" "DisplayVersion"
      StrCmp $0 "${VERSION}" 0 failedMachine
      ReadRegStr $0 HKLM "${REGKEY}AllUsers" "InstallLocation"
      StrCmp $0 $INSTDIR 0 failedMachine
      IfFileExists "$INSTDIR\HacksoftBridge.Core.dll" 0 failedMachine
      IfFileExists "$INSTDIR\${EXE}" complete failedMachine
canceled:
      SetErrorLevel 1
      Quit
failedMachine:
      SetErrorLevel 3
      MessageBox MB_ICONSTOP|MB_OK "Setup could not verify the shared installation. Check the folder and close Bridge in every Windows session."
      Abort
    ${EndIf}
  ${EndIf}
  ${If} $Machine == 1
    SetShellVarContext all
    StrCpy $AppLabel "${PRODUCT} (all users)"
    StrCpy $Registration "${REGKEY}AllUsers"
  ${EndIf}
  ClearErrors
  SetOutPath "$INSTDIR"
  File "HacksoftBridge.Core.dll"
  File "${EXE}"
  File "..\LICENSE.txt"
  File "..\docs\MANUAL.md"
  File "..\docs\ANDROID.md"
  File /oname=POWERSHELL.md "..\PowerShell\HacksoftAndroidBridge\README.md"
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
  IfErrors failedWrite
  ${If} $Previous != ""
    ${If} $Machine == 1
      Delete "$SMPROGRAMS\Hacksoft Bridge (all users).lnk"
    ${Else}
      Delete "$SMPROGRAMS\Hacksoft Bridge.lnk"
    ${EndIf}
  ${EndIf}
  ${If} $Previous != ""
  ${AndIf} $Previous != $INSTDIR
  ${AndIf} ${FileExists} "$Previous\Uninstall.exe"
  ${AndIf} ${FileExists} "$Previous\${EXE}"
    !insertmacro RemoveAppFiles "$Previous"
    IfFileExists "$Previous\${EXE}" 0 +2
      DetailPrint "Close the old copy and remove the remaining files from $Previous."
  ${EndIf}
  Goto complete
failedWrite:
  SetErrorLevel 3
  Abort "Setup could not write the application files or shortcuts."
complete:
  ; Update only this user's existing startup choice. Other accounts are independent.
  ${If} $Previous != ""
  ${AndIf} $Previous != $INSTDIR
    ReadRegStr $0 HKCU "${RUNKEY}" "HacksoftBridge"
    ${If} $0 == '"$Previous\${EXE}" --tray'
      WriteRegStr HKCU "${RUNKEY}" "HacksoftBridge" '"$INSTDIR\${EXE}" --tray'
    ${ElseIf} $0 == '"$Previous\${EXE}" --tray --hotspot'
      WriteRegStr HKCU "${RUNKEY}" "HacksoftBridge" '"$INSTDIR\${EXE}" --tray --hotspot'
    ${ElseIf} $0 == '"$Previous\${EXE}" --tray --hotspot --adb'
      WriteRegStr HKCU "${RUNKEY}" "HacksoftBridge" '"$INSTDIR\${EXE}" --tray --hotspot --adb'
    ${EndIf}
  ${EndIf}
SectionEnd

Function un.onInit
  SetRegView 64
  SetShellVarContext current
  StrCpy $AppLabel "${PRODUCT}"
  StrCpy $Registration "${REGKEY}"
  ReadRegStr $SharedPath HKLM "${REGKEY}AllUsers" "InstallLocation"
  ReadRegStr $UserPath HKCU "${REGKEY}" "InstallLocation"
  ${If} $INSTDIR == $SharedPath
    UserInfo::GetAccountType
    Pop $0
    ${If} $0 != "Admin"
      ${If} ${Silent}
        SetErrorLevel 740
        Quit
      ${EndIf}
      ClearErrors
      ExecShell "runas" "$SharedPath\Uninstall.exe"
      IfErrors 0 +2
        SetErrorLevel 1
      Quit
    ${EndIf}
    SetShellVarContext all
    StrCpy $AppLabel "${PRODUCT} (all users)"
    StrCpy $Registration "${REGKEY}AllUsers"
  ${ElseIf} $INSTDIR != $UserPath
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
  !insertmacro RemoveAppFiles "$INSTDIR"
SectionEnd
