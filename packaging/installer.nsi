Unicode true

; makensis starts in this folder. The paths below are relative to the project root.
!cd ".."

!include "MUI2.nsh"
!include "x64.nsh"
!searchparse /file "package.blood" '    version: "' APP_VERSION '"'

!define UNINSTALL_KEY "Software\Microsoft\Windows\CurrentVersion\Uninstall\Radio Blood"

Name "Radio Blood"
OutFile "dist\radio-blood-windows-x64-setup.exe"
InstallDir "$LOCALAPPDATA\Programs\Radio Blood"
RequestExecutionLevel user
SetCompressor /SOLID lzma

!define MUI_ICON "packaging\radio-blood.ico"
!define MUI_UNICON "packaging\radio-blood.ico"
!define MUI_FINISHPAGE_RUN "$INSTDIR\radio-blood.exe"
!insertmacro MUI_PAGE_INSTFILES
!insertmacro MUI_PAGE_FINISH
!insertmacro MUI_UNPAGE_CONFIRM
!insertmacro MUI_UNPAGE_INSTFILES
!insertmacro MUI_LANGUAGE "English"

Function .onInit
    ${IfNot} ${RunningX64}
        MessageBox MB_OK|MB_ICONSTOP "Radio Blood requires 64-bit Windows." /SD IDOK
        SetErrorLevel 1
        Quit
    ${EndIf}
    SetRegView 64
FunctionEnd

Section "Install"
    SetShellVarContext current
    SetOutPath "$INSTDIR"
    File "dist\radio-blood.exe"
    File "dist\LICENSE"
    SetOutPath "$INSTDIR\licenses\blood"
    File "dist\licenses\blood\LICENSE"
    File "dist\licenses\blood\THIRD-PARTY-NOTICES.md"
    File "dist\licenses\blood\UNICODE-LICENSE.txt"
    SetOutPath "$INSTDIR\assets\fonts"
    File "dist\assets\fonts\Anton-Regular.ttf"
    File "dist\assets\fonts\Anton-OFL.txt"
    File "dist\assets\fonts\IBMPlexMono-Regular.ttf"
    File "dist\assets\fonts\IBMPlexMono-Bold.ttf"
    File "dist\assets\fonts\IBMPlexMono-OFL.txt"

    SetOutPath "$INSTDIR"
    WriteUninstaller "$INSTDIR\Uninstall.exe"
    CreateShortcut "$SMPROGRAMS\Radio Blood.lnk" "$INSTDIR\radio-blood.exe"
    WriteRegStr HKCU "${UNINSTALL_KEY}" "DisplayName" "Radio Blood"
    WriteRegStr HKCU "${UNINSTALL_KEY}" "DisplayVersion" "${APP_VERSION}"
    WriteRegStr HKCU "${UNINSTALL_KEY}" "DisplayIcon" "$INSTDIR\radio-blood.exe"
    WriteRegStr HKCU "${UNINSTALL_KEY}" "InstallLocation" "$INSTDIR"
    WriteRegStr HKCU "${UNINSTALL_KEY}" "UninstallString" '"$INSTDIR\Uninstall.exe"'
    WriteRegDWORD HKCU "${UNINSTALL_KEY}" "NoModify" 1
    WriteRegDWORD HKCU "${UNINSTALL_KEY}" "NoRepair" 1
SectionEnd

Section "Uninstall"
    SetRegView 64
    SetShellVarContext current
    ClearErrors
    Delete "$INSTDIR\radio-blood.exe"
    ${If} ${Errors}
        MessageBox MB_OK|MB_ICONEXCLAMATION "Close Radio Blood and try uninstalling again." /SD IDOK
        SetErrorLevel 1
        Quit
    ${EndIf}
    Delete "$INSTDIR\LICENSE"
    Delete "$INSTDIR\licenses\blood\LICENSE"
    Delete "$INSTDIR\licenses\blood\THIRD-PARTY-NOTICES.md"
    Delete "$INSTDIR\licenses\blood\UNICODE-LICENSE.txt"
    RMDir "$INSTDIR\licenses\blood"
    RMDir "$INSTDIR\licenses"
    Delete "$INSTDIR\assets\fonts\Anton-Regular.ttf"
    Delete "$INSTDIR\assets\fonts\Anton-OFL.txt"
    Delete "$INSTDIR\assets\fonts\IBMPlexMono-Regular.ttf"
    Delete "$INSTDIR\assets\fonts\IBMPlexMono-Bold.ttf"
    Delete "$INSTDIR\assets\fonts\IBMPlexMono-OFL.txt"
    RMDir "$INSTDIR\assets\fonts"
    RMDir "$INSTDIR\assets"
    Delete "$SMPROGRAMS\Radio Blood.lnk"
    DeleteRegKey HKCU "${UNINSTALL_KEY}"
    Delete "$INSTDIR\Uninstall.exe"
    RMDir "$INSTDIR"
SectionEnd
