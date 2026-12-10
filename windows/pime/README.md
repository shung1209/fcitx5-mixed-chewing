# Windows／PIME 混合酷音測試版

版本 **v0.1.0 Preview 8 標準注音測試版**，開發分支 `feature/pime-extension`。Windows x86 DLL 已在 GitHub Actions 編譯並通過核心／接口測試；**2026-12-08 使用者回報 WinBoat 已安裝、可輸入，持續測試中**。維持獨立分支，以 Windows 預先發行版提供測試；尚未合併 Linux 開發分支。

本模組與原版 PIME 新酷音使用不同的 GUID、模組目錄及 DLL。共用 Linux 版的 `src/mixeddecoder.h` 與內建英文字典，Python 僅負責 PIME 接口與組字狀態。

## 建議：EXE 安裝／更新

從 [Windows 測試建置](https://github.com/shung1209/fcitx5-mixed-chewing/actions/workflows/pime-windows.yml) 的本次成功執行下載 `mixed-chewing-pime-x86-preview`，解壓後執行 `mixed-chewing-pime-v0.1.0-preview.8-standard-test-setup.exe`。這是修正標準注音的試裝包，保留既有 PIME 與布局設定，需管理員權限。

本包需要先安裝 PIME，並非 PIME 本體安裝程式。原版新酷音與個人布局設定保留。EXE 支援更新先前的混合酷音原型，會把舊模組保存在 PIME 的 `MixedChewingBackups`；若檔案被占用而無法移動，會停止，請先關閉使用 PIME 的應用程式。新模組放置失敗時會嘗試恢復舊模組；註冊失敗時會顯示錯誤並保留檔案供排查。

成功後保存工作，登出再登入 Windows，按 Win+Space 選擇「混合酷音測試版 (PIME)」。預設許氏；Ctrl+Shift+Space 可切換標準注音，圖示顯示「混」。

## 進階：ZIP 與首次安裝腳本

已確認環境是 Windows 64 位元、PIME 內建 **Python 3.8.10／32 位元**，所以擴充使用 **x86 DLL**。原版 PIME 須先安裝；不需要另裝 Python 或 C++ 編譯工具。

1. 到 [Windows 建置列表](https://github.com/shung1209/fcitx5-mixed-chewing/actions/workflows/pime-windows.yml)，選擇 `feature/pime-extension` 最新成功的執行，在 Artifacts 下載 `mixed-chewing-pime-x86-preview`。下載 artifact 可能需要登入 GitHub。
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

## 按鍵

| 按鍵 | PIME 原型的操作 |
| --- | --- |
| Space | 候選開啟時確認選字；關閉時英文送出加空格，或完成中文一聲 |
| Enter | 候選開啟時確認中文字並保留組字；關閉時送出整段 |
| Ctrl+Enter | 原始按鍵送出 |
| Ctrl+Shift+Space | 空組字時切換許氏／標準注音，顯示提示並記住選擇 |
| ←／→ | 清單關閉時逐字移動；直排開啟時翻頁，網格開啟時移格 |
| Home／End | 移到整段組字開頭／結尾 |
| Backspace／Delete | 編輯原始按鍵，重新判斷 |
| ↓／↑／Tab | 開啟一般候選；清單內循環選擇 |
| Shift+↓ | 切換直排五筆與五欄 25 筆，保留選取 |
| 1–5／1–9、0、a–o | 一般／網格模式的當頁選字鍵；中文字保留組字，最後 Enter 送出 |
| Page Up／Page Down | 候選開啟時翻頁，一般 5 筆、網格 25 筆 |
| Esc | 關閉候選；候選未開啟時取消組字 |

候選平時隱藏，一般每頁最多 5 筆，網格每頁最多 25 筆，避免拉成整條長清單與超過數字標籤範圍。組字上限為 128 個按鍵；達上限會提示先送出。Preview 3 新增：開清單時會取得游標所在中文音節的同音單字，例如許氏 `ef`／標準注音 `u3` 可選「以、已、乙、椅、蟻」等，英文原文也保留。←／→ 移動組字游標後可重新開清單選前面的字。整句與詞組長度選擇尚未提供。此功能已包含在 Preview 3 安裝檔，舊 Preview 2 不會自動更新。PIME 按鍵與 Linux 版不同，不可直接套用 Linux 操作表。

## 許氏／標準注音

更新到含快捷鍵的版本後，在「混合酷音測試版」啟用時按 **Ctrl+Shift+Space** 即可在許氏／標準注音間切換，畫面會顯示目前布局並保存設定。有未送出的組字時，請先 Enter 送出或 Esc 取消；按住快捷鍵不會反覆切換。其他輸入法不使用此快捷鍵。

設定仍存於 `%LOCALAPPDATA%\MixedChewing\pime.json`，沒有設定檔時預設許氏。較早版本或需要手動指定標準注音時，可在一般 PowerShell 執行：

```powershell
$folder = Join-Path $env:LOCALAPPDATA 'MixedChewing'
New-Item -ItemType Directory -Force -Path $folder | Out-Null
Set-Content -LiteralPath (Join-Path $folder 'pime.json') -Value '{"layout":"default"}' -Encoding ASCII
```

許氏改成 `{"layout":"hsu"}`。切換離開再切回此輸入法後生效，切換前請先送出或取消組字。探測用酷音資料庫每個 service 使用獨立暫存目錄，正常停用後清除；不使用原版新酷音的個人詞庫。

## 測試範圍與限制

詳見 [測試與回報指南](TESTING.md)。目前的可用回報只代表使用者已在 WinBoat 載入並可輸入，尚未完成所有應用程式及兩種鍵盤的驗收。

- 已新增單音節同音單字選字；詞組長度選擇、個人學習、中文標點選單、終端機模式與 Linux 細部設定尚未移植。
- Windows 密碼欄位、瀏覽器、Office、長文與候選視窗相容性仍待驗證。
- 先前 Linux 雲端兩項一聲回歸使用固定同音首選；新版改與同環境原生酷音結果對照，仍驗證完整轉換與送出。發布時請以該提交的 CI 結果判定，不把 Windows 測試當成 Linux 驗證。

## 開發與建置

Windows 自動流程為 [pime-windows.yml](https://github.com/shung1209/fcitx5-mixed-chewing/blob/feature/pime-extension/.github/workflows/pime-windows.yml)。推送此分支的相關檔案後，會建置、測試並打包 x86 artifact；不會自動安裝或合併；只有明確標記 `[release-pime]` 的推送在 Windows 測試通過後，才由獨立發布工作建立指定的 PIME 預先發行版。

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

### 逐字修改（Preview 3）

有多個中文字時，先關閉候選清單（Esc），用 ←／→ 移到要改的字前，按 ↓ 或 Shift+↓。
選好候選後按數字或 Enter，只確認該中文字，整段仍可編輯；之後可以繼續改其他字或打英文。
全部完成、清單關閉時再按 Enter 才送出整段。清單開啟時 ←／→ 等同 Page Up／Page Down。
明確選好的字只保留在這次組字中，不是個人詞庫學習；更動該字注音或取消組字會清除對應選擇。
此功能已包含於 Preview 3，可從上方 PIME 預先發行頁面下載 EXE 更新。

### 5×5 與改選標籤（Preview 4）

- ↓ 開原本的直排 5 筆；Shift+↓ 開五欄、最多 25 筆，再按切回直排，保留目前選取。
- 網格模式：←／→ 左右移格，↑／↓ 上下移列；Page Up／Page Down 翻 25 筆，Tab 依序移動，Enter 確認。
- 標籤依序為 `1234567890abcdefghijklmno`，可直接選當頁 25 格；只在網格清單開啟時攔截這些選字鍵。
- 最後一頁不足 25 筆時不補空白候選；長候選顯示最多 8 字加省略號的摘要，選取仍使用完整內容；實際字寬與外觀待 Windows／WinBoat 測試。
- Esc 關清單保留組字；下一次普通 ↓ 仍開直排模式。Preview 4 安裝檔已包含此功能；舊版需更新。

候選清單只顯示目前要改的字詞，例如組字「我是天aid」時顯示「才／aid／財」，前後文字保留在組字區；選取仍套用完整組字內容。清單一般與網格模式皆適用。

### 一聲句首與連續中文（Preview 5）

句首許氏 `en`、`gk`、`cl`、`ce`、`gw`、`vg` 加空白可完成一聲中文；標準注音 `5jo` 加空白可完成「追」。由共享 C++ 核心處理完整音節，已完成的字保留組字，可改選、接英文與 Ctrl+Enter 原文送出。

標準 `up` 同時是ㄧㄣ與常用英文，句首維持英文優先，連續中文後可完成中文。許氏 `my`／`by` 同樣保留原有英文出口。同音首選仍由酷音詞庫決定，例如ㄧㄣ可能先出「音」，候選可選「因」。需用 Preview 6 的完整 EXE 更新，舊版 DLL 未包含新的核心操作。

### 一聲後的詞組校正（Preview 6）

空白完成一聲只固定中文音節邊界，不固定暫時的同音字。例如許氏 `en`＋空白＋`xaj`，按 Enter 前即可由「音」修正成「因為」。詞組校正仍使用共享 C++ 核心的 libchewing，手動選定的字另行保留。Preview 5 曾把一聲暫時字形固定，建議直接更新 Preview 6。

### Enter 送出後保留語言前文（Preview 7）

「我」Enter 送出、底線消失後，下一段標準 up＋空白或許氏 by＋空白仍可偏向中文；hello Enter 後則保留英文。共享 C++ 核心根據實際輸出分類，混合句看最後的文字語系，數字、標點與 emoji 不洗掉既有語言。

一般組字結束保留標記；強制終止、關閉輸入法、重設與已偵測到的外部鍵盤編輯動作會清除。以同一輸入框連續輸入為範圍；滑鼠移動沒有平台通知時尚無完整偵測，仍需 WinBoat 測試。功能不新增設定或詞庫；請用 Preview 7 的完整 EXE 更新。

發布頁只保留最新 Linux 與 PIME 版本；歷史原始碼仍可從 Git 標籤取得。

### 標準注音與英文姓名（Preview 8 測試）

支援原生可接受的按鍵順序，如中 j5/、聽 uw/、例 ux4、懂 j/23；一般 wu/（聽）的英數／注音標點尾段亦由共享核心正確完成一聲。Stephen、Srujan 不加進詞庫白名單，測試確認完整姓名與大小寫保留。

附 20 輪 × 8 案例的測試結果 JSON；同音字首選仍由原生詞庫決定，不保證每個漢字與原句完全一致。本次由 Actions 提供安裝檔，尚未新增公開 Release。
