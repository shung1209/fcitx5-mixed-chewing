; SPDX-License-Identifier: LGPL-2.1-or-later
; Generated with AI assistance from Codex.
Unicode true
!include "MUI2.nsh"
!include "LogicLib.nsh"
!include "x64.nsh"
!ifndef PAYLOAD
  !error "PAYLOAD must point to the compiled preview ZIP"
!endif
!ifndef INSTALLER_PY
  !error "INSTALLER_PY must point to install_pime.py"
!endif
!ifndef OUTPUT
  !error "OUTPUT must name the setup EXE"
!endif
Name "混合酷音 PIME 0.1.0 Preview 11 符號與快取修正測試"
OutFile "${OUTPUT}"
InstallDir "$PROGRAMFILES32\PIME"
RequestExecutionLevel admin
SetCompressor /SOLID lzma
Icon "input_methods\mixed_chewing\icon.ico"
VIProductVersion "0.1.0.11"
VIAddVersionKey "ProductName" "Mixed Chewing PIME Preview"
VIAddVersionKey "FileDescription" "Mixed Chewing PIME extension installer"
VIAddVersionKey "FileVersion" "0.1.0.11"
VIAddVersionKey "LegalCopyright" "Distributed under LGPL-2.1-or-later"
!define MUI_WELCOMEPAGE_TEXT "安裝混合酷音測試版，或更新已安裝的混合酷音。需要先安裝 PIME；原版新酷音與個人設定會保留。$\r$\n$\r$\n更新前請先完成組字，並關閉使用 PIME 的應用程式。若檔案仍被占用，安裝會停止並保留舊版。"
!insertmacro MUI_PAGE_WELCOME
!define MUI_DIRECTORYPAGE_TEXT_TOP "請選擇已安裝 PIME 的資料夾。安裝程式只新增或更新混合酷音擴充，不會安裝 PIME 本體。"
!insertmacro MUI_PAGE_DIRECTORY
!insertmacro MUI_PAGE_INSTFILES
!define MUI_FINISHPAGE_TEXT "混合酷音測試版安裝完成。$\r$\n$\r$\n保存工作，登出再登入 Windows，讓 PIME 和圖示重新載入。接著用 Win+Space 選擇混合酷音。$\r$\n$\r$\nCtrl+Shift+空白可切換許氏與標準注音。"
!insertmacro MUI_PAGE_FINISH
!insertmacro MUI_LANGUAGE "TradChinese"

Function .onVerifyInstDir
  IfFileExists "$INSTDIR\python\python3\python.exe" +2 0
    Abort
  IfFileExists "$INSTDIR\python\textService.py" +2 0
    Abort
FunctionEnd

Section "混合酷音 PIME"
  IfFileExists "$INSTDIR\python\python3\python.exe" has_python 0
    DetailPrint "PIME Python not found. Install PIME first."
    SetErrorLevel 1
    Abort
  has_python:
  InitPluginsDir
  SetOutPath "$PLUGINSDIR"
  File /oname=payload.zip "${PAYLOAD}"
  File /oname=install_pime.py "${INSTALLER_PY}"
  nsExec::ExecToLog '"$INSTDIR\python\python3\python.exe" -I "$PLUGINSDIR\install_pime.py" --archive "$PLUGINSDIR\payload.zip" --pime-root "$INSTDIR" --upgrade'
  Pop $0
  ${If} $0 != "0"
    DetailPrint "Installation failed (exit: $0). See the details above."
    IfSilent +2 0
      MessageBox MB_ICONSTOP "安裝未完成。請查看詳細記錄；若檔案被占用，請關閉使用 PIME 的應用程式後再試。"
    SetErrorLevel 1
    Abort
  ${EndIf}
  SetErrorLevel 0
SectionEnd
