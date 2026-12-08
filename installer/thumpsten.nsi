; Thumpsten - Windows installer (NSIS 3)
; Copyright (C) 2026 Thumpsten authors - SPDX-License-Identifier: GPL-3.0-or-later
; Build: makensis installer/thumpsten.nsi  (from ../build.sh, after the Windows build)

Unicode true
!include "MUI2.nsh"
!include "x64.nsh"

!define NAME      "Thumpsten"
!define VERSION   "1.2.0"
!define BUNDLE    "thumpsten"
!define MANUAL    "Thumpsten-manuel.pdf"
!define MANUAL_EN "Thumpsten-manual.pdf"
!define DIR       "$PROGRAMFILES64\Thumpsten"
!define UNINSTKEY "Software\Microsoft\Windows\CurrentVersion\Uninstall\Thumpsten"

Name "${NAME} ${VERSION}"
OutFile "../bin/Thumpsten-${VERSION}-setup.exe"
RequestExecutionLevel admin
InstallDir "$COMMONFILES64\VST3"
SetCompressor /SOLID lzma

!define MUI_ABORTWARNING
!insertmacro MUI_PAGE_LICENSE "../COPYING"
!insertmacro MUI_PAGE_COMPONENTS
!insertmacro MUI_PAGE_INSTFILES
!insertmacro MUI_UNPAGE_CONFIRM
!insertmacro MUI_UNPAGE_INSTFILES
!insertmacro MUI_LANGUAGE "English"
!insertmacro MUI_LANGUAGE "French"

Function .onInit
    ${IfNot} ${RunningX64}
        MessageBox MB_ICONSTOP "${NAME} needs 64-bit Windows."
        Abort
    ${EndIf}
    SetRegView 64
FunctionEnd

Function un.onInit
    SetRegView 64
FunctionEnd

Section "VST3" SecVST3
    SectionIn RO
    SetOutPath "$COMMONFILES64\VST3"
    File /r "../bin/windows/${BUNDLE}.vst3"
    SetOutPath "${DIR}"
    File "../COPYING"
    File "../THIRD_PARTY_LICENSES.txt"
    WriteUninstaller "${DIR}\uninstall.exe"
    WriteRegStr HKLM "${UNINSTKEY}" "DisplayName" "${NAME}"
    WriteRegStr HKLM "${UNINSTKEY}" "DisplayVersion" "${VERSION}"
    WriteRegStr HKLM "${UNINSTKEY}" "Publisher" "Thumpsten"
    WriteRegStr HKLM "${UNINSTKEY}" "UninstallString" '"${DIR}\uninstall.exe"'
    WriteRegDWORD HKLM "${UNINSTKEY}" "NoModify" 1
    WriteRegDWORD HKLM "${UNINSTKEY}" "NoRepair" 1
SectionEnd

Section "CLAP" SecCLAP
    SetOutPath "$COMMONFILES64\CLAP"
    File "../bin/windows/${BUNDLE}.clap"
SectionEnd

; standalone program (WASAPI audio, MIDI inputs), with a Start menu shortcut for all users
Section "Standalone program" SecStandalone
    SetShellVarContext all
    SetOutPath "${DIR}"
    File "../bin/windows/${BUNDLE}.exe"
    CreateDirectory "$SMPROGRAMS\${NAME}"
    CreateShortcut "$SMPROGRAMS\${NAME}\${NAME}.lnk" "${DIR}\${BUNDLE}.exe"
SectionEnd

; user manuals (English and French, PDF) next to the licence, with Start menu shortcuts
Section "User manuals (PDF)" SecManual
    SetShellVarContext all
    SetOutPath "${DIR}"
    File "/oname=${MANUAL_EN}" "../doc/manual.pdf"
    File "/oname=${MANUAL}" "../doc/manuel.pdf"
    CreateDirectory "$SMPROGRAMS\${NAME}"
    CreateShortcut "$SMPROGRAMS\${NAME}\${NAME} - manual.lnk" "${DIR}\${MANUAL_EN}"
    CreateShortcut "$SMPROGRAMS\${NAME}\${NAME} - manuel.lnk" "${DIR}\${MANUAL}"
SectionEnd

Section "Uninstall"
    SetShellVarContext all
    Delete "$SMPROGRAMS\${NAME}\${NAME}.lnk"
    Delete "$SMPROGRAMS\${NAME}\${NAME} - manual.lnk"
    Delete "$SMPROGRAMS\${NAME}\${NAME} - manuel.lnk"
    RMDir "$SMPROGRAMS\${NAME}"
    RMDir /r "$COMMONFILES64\VST3\${BUNDLE}.vst3"
    Delete "$COMMONFILES64\CLAP\${BUNDLE}.clap"
    Delete "${DIR}\${BUNDLE}.exe"
    Delete "${DIR}\${MANUAL_EN}"
    Delete "${DIR}\${MANUAL}"
    Delete "${DIR}\COPYING"
    Delete "${DIR}\THIRD_PARTY_LICENSES.txt"
    Delete "${DIR}\uninstall.exe"
    RMDir "${DIR}"
    DeleteRegKey HKLM "${UNINSTKEY}"
SectionEnd
