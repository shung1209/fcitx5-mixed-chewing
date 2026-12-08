# PIME 混合酷音擴充原型

這是獨立的 PIME 模組原型，與原版新酷音使用不同的 GUID 與目錄。目前已完成原始碼與 Linux 上的核心／接口測試；**Windows DLL 尚未編譯驗證，現在還不能直接安裝使用**。

## 已實作

- 共用 `src/mixeddecoder.h` 與內建英文字典，沒有另外維護一套 Python 混輸判斷。
- 可獨立編譯的 C++ DLL 接口，不依賴 Fcitx。
- 許氏與標準注音；PIME Python 3.8 相容接口。
- 英文 Space 送出並加空格、一聲 Space 判斷、Enter 送出、Ctrl+Enter 原文送出。
- 左右／Home／End 移動組字游標，Backspace／Delete 編輯；方向鍵不會取消整段。
- 下／上／Tab 顯示或循環切段候選，1–9 選取，Enter 送出。候選視窗平時隱藏。
- Esc 關閉候選，再按可取消組字；取消組字、關閉輸入法及停用時清除暫存。
- DLL 缺少或位元數不符時顯示訊息並讓按鍵回到應用程式。

這版候選是混輸切段的替代結果，尚未接上完整的新酷音同音字選字介面。Linux 的個人學習、中文標點選單、終端機模式與細部設定也尚未移植。尚未驗證 Windows 密碼欄位、瀏覽器、Office 與候選視窗的實際行為，因此目前僅供開發測試，不能視為 Linux 版功能對等的正式版本。

組字上限為 128 個按鍵；達上限會提示先送出。單一 DLL handle 不可同時從多個執行緒呼叫。

## 已確認的 WinBoat 環境

- Windows 64 位元。
- PIME 位於 `C:\Program Files (x86)\PIME`。
- PIME 內建 Python **3.8.10、32 位元**；擴充 DLL 必須是 **x86**。
- 原版 `python\libchewing\chewing.dll` 保留不變。

擴充將使用自己的 libchewing 0.13.1 `chewing-msvc.dll`，和原版 PIME 的舊 `chewing.dll` 區隔。尚未確認原版 DLL 的 API 版本，不能假設可直接替代。

## Windows 建置

`.github/workflows/pime-windows.yml` 已準備 Windows 2022 的 x86 建置與測試流程。推送 `feature/pime-extension` 的相關變更時會執行，成功後提供 `mixed-chewing-pime-x86-preview` artifact。**目前尚未執行這項 Windows 工作流程**；GitHub artifact 建置成功也仍須在 WinBoat 載入測試。

本機建置則需要 Visual Studio C++ x86 開發環境、CMake >= 3.27、Ninja、Rust >= 1.88 與 32 位元 Python 3.8。從 x86 開發環境的 PowerShell 執行：

```powershell
.\windows\pime\Build-Windows.ps1
```

腳本會下載固定的 libchewing 0.13.1 commit `f071d2e95c531cc39bb4325cd5a5d0e1d51daef8` 與其鎖定詞庫、編譯核心、執行測試並產生 ZIP，不會註冊或修改現有輸入法。ZIP 包含新的 `input_methods\mixed_chewing` 模組、核心 DLL、相依 DLL、詞庫與授權資料。

PIME 註冊與移除流程尚未封裝成安裝程式，請先不要自行覆寫 PIME 原始目錄。WinBoat 實際載入測試後再提供安裝步驟。

## Linux 開發驗證

需 libchewing >= 0.13.1、CMake、C++20 編譯器與 Python；不需要 Fcitx：

```sh
cmake -S windows/pime/native -B /tmp/mixed-chewing-pime-build
cmake --build /tmp/mixed-chewing-pime-build
ctest --test-dir /tmp/mixed-chewing-pime-build --output-on-failure
```

核心測試涵蓋許氏／標準的英文、識別字、標準注音「但是」、第一聲、取消、方向鍵編輯、Space 送出與錯誤輸入。PIME callback 測試使用模擬 TextService，不能取代 Windows TSF 實測。

## 設定與資料

載入時讀取 `%LOCALAPPDATA%\MixedChewing\pime.json`，沒有檔案時預設許氏。切換標準注音可寫入：

```json
{"layout": "default"}
```

許氏為 `{"layout": "hsu"}`；切換離開再切回輸入法後生效。探測用酷音資料庫每個 service 使用獨立暫存目錄，正常停用後移除；不使用或修改原版新酷音的個人詞庫。

## 環境檢查工具

Windows PowerShell 執行：

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File "\\host.lan\Data\Documents\Codex\2026-12-01\f\outputs\fcitx5-mixed-chewing\windows\pime\Inspect-Pime.ps1"
```

工具只讀取安裝資訊並寫入 `pime-environment.json`，不註冊輸入法，也不讀取使用者詞庫或帳號憑證。非標準位置可加 `-PimeRoot "D:\PIME"`。環境報告已排除於 Git 追蹤之外。

接口參考：[PIME 開發說明](https://github.com/EasyIME/PIME/blob/master/HACKING.txt)、[Python TextService](https://github.com/EasyIME/PIME/blob/master/python/textService.py)。Windows 建置依據固定版本的 [libchewing 0.13.1](https://codeberg.org/chewing/libchewing/src/tag/v0.13.1)。
