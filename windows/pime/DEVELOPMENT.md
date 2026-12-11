# PIME 建置與進階安裝

一般使用者請看 [安裝與操作](README.md)，不需要另裝 Python 或編譯工具。

## 進階：ZIP 與首次安裝腳本

已確認環境是 Windows 64 位元、PIME 內建 **Python 3.8.10／32 位元**，所以擴充使用 **x86 DLL**。原版 PIME 須先安裝；不需要另裝 Python 或 C++ 編譯工具。

1. 從 [Preview 11 Release](https://github.com/shung1209/fcitx5-mixed-chewing/releases/tag/pime-v0.1.0-preview.11) 下載 `mixed-chewing-pime-x86-preview.zip`。開發測試包也可從 [Windows 建置列表](https://github.com/shung1209/fcitx5-mixed-chewing/actions/workflows/pime-windows.yml) 的成功執行下載 artifact，後者可能需要登入 GitHub。
2. 保留下載的 ZIP 在 Windows 桌面，解壓縮到一般資料夾。GitHub 可能多包一層 ZIP，請再解開內層，直到看見 `Install-Preview.ps1` 與 `input_methods`。新的測試包會附安裝腳本；較早的測試包可從同分支原始碼的 `windows/pime` 取得腳本。
3. 用系統管理員身分開啟 Windows PowerShell，在安裝腳本所在資料夾執行：

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File .\Install-Preview.ps1
```

4. 看到 `Installed Mixed Chewing preview` 後，保存 Windows 工作，登出再登入，按 **Win+Space** 選擇「混合酷音測試版 (PIME)」。預設使用許氏鍵盤。

需要系統管理員權限，是因為要寫入 PIME 的 `Program Files` 目錄並註冊輸入法項目。只檢查、不安裝可加 `-CheckOnly`，不需系統管理員權限。桌面若有多個 ZIP，請明確指定：

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File .\Install-Preview.ps1 -Archive "$env:USERPROFILE\Desktop\mixed-chewing-pime-x86-preview.zip"
```

腳本先驗證檔案、DLL 位元數，並以實際 PIME Python 測試接口與兩種布局；通過後只新增 `python\input_methods\mixed_chewing`，再使用 PIME 既有 TSF DLL 登錄新輸入法。保留原版 `chewing` 模組、DLL 與個人詞庫；新核心使用自己的 libchewing 0.13.1 `chewing-msvc.dll`。

**這是首次安裝腳本。** 已有 `mixed_chewing` 時會停止，不會覆寫使用中的 DLL。註冊失敗時保留新模組並回報錯誤，不能視為安裝成功。此 PowerShell 腳本不支援更新，更新請使用 EXE。目前尚無自動移除工具；不要對整個 PIME 執行 `regsvr32 /u`，它可能一併移除原有輸入法登錄。

## 開發與建置

Windows 自動流程為 [pime-windows.yml](https://github.com/shung1209/fcitx5-mixed-chewing/blob/feature/pime-extension/.github/workflows/pime-windows.yml)。推送此分支的相關檔案後，會建置、測試並打包 x86 artifact；不會自動安裝或合併；只有明確標記 `[release-pime]` 且不含 `[test-build]` 的推送在 Windows 測試通過後，才由獨立發布工作建立指定的 PIME 預先發行版。

本機 Windows 建置需要 Visual Studio C++ x86 開發環境、CMake >= 3.27、Ninja、Rust >= 1.88 與 32 位元 Python 3.8。從 x86 開發環境的 PowerShell 執行：

```powershell
.\windows\pime\Build-Windows.ps1
```

腳本取得固定 libchewing 0.13.1 commit `f071d2e95c531cc39bb4325cd5a5d0e1d51daef8` 及鎖定詞庫，完成編譯、測試與 ZIP 打包。包內含新模組、DLL、詞庫、安裝腳本與授權資料；不修改既有 PIME。

Linux 上可只測可攜核心，不需 Fcitx，但需要 libchewing >= 0.13.1、C++20、CMake 與 Python：

```sh
cmake -S windows/pime/native -B /tmp/mixed-chewing-pime-build
cmake --build /tmp/mixed-chewing-pime-build
ctest --test-dir /tmp/mixed-chewing-pime-build --output-on-failure
```

環境資訊工具為 `Inspect-Pime.ps1`，只讀取 PIME 安裝資訊並寫入 `pime-environment.json`。不讀取使用者詞庫或帳號憑證，報告排除於 Git 追蹤之外。單一核心 DLL handle 不可同時從多個執行緒呼叫。

接口參考：[PIME 開發說明](https://github.com/EasyIME/PIME/blob/master/HACKING.txt)、[Python TextService](https://github.com/EasyIME/PIME/blob/master/python/textService.py)、[libchewing 0.13.1](https://codeberg.org/chewing/libchewing/src/tag/v0.13.1)。
