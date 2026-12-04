Unicode true
RequestExecutionLevel user
Name "Generals Modernized"
OutFile "${OUTPUT}"
Icon "${GAME_ICON}"
SilentInstall silent
AutoCloseWindow true
CRCCheck force
SetCompressor zlib
!include FileFunc.nsh

Var runtime
Var staging
Var arguments

Section
    ${GetParameters} $arguments
    StrCpy $runtime "$LOCALAPPDATA\GeneralsModernized\packages\${PACKAGE_ID}"
    IfFileExists "$runtime\generals.exe" play
    ClearErrors
    CreateDirectory "$LOCALAPPDATA\GeneralsModernized\packages"
    GetTempFileName $staging "$LOCALAPPDATA\GeneralsModernized\packages"
    IfErrors failed
    Delete "$staging"
    SetOutPath "$staging"
    IfErrors failed
    File /r "${STAGE}\*"
    IfErrors discard
    ; Release the working directory before publishing the complete payload.
    SetOutPath "$LOCALAPPDATA\GeneralsModernized\packages"
    ClearErrors
    Rename "$staging" "$runtime"
    IfErrors 0 play
    ; Another launch can finish extracting the same payload first.
    IfFileExists "$runtime\generals.exe" 0 discard
    RMDir /r "$staging"
play:
    SetOutPath "$runtime"
    ClearErrors
    ExecWait '"$runtime\generals.exe" -standalone $arguments' $0
    IfErrors failed
    SetErrorLevel $0
    Quit
discard:
    SetOutPath "$LOCALAPPDATA\GeneralsModernized\packages"
    RMDir /r "$staging"
failed:
    MessageBox MB_OK|MB_ICONSTOP "Could not start Generals Modernized. Check available disk space and access to $runtime."
    SetErrorLevel 1
SectionEnd
