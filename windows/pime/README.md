# Windows／PIME 混合酷音

最新預先發行版：[v0.1.0 Preview 12](https://github.com/shung1209/fcitx5-mixed-chewing/releases/tag/pime-v0.1.0-preview.12)。開發分支為 `feature/pime-extension`，與 Linux 分開維護，不合併回 Linux。

支援許氏與標準注音、實驗性中英混輸、逐字改選及 5×5 候選。解碼與內建詞表共用 Linux 的 C++ 實作；Python 只負責 PIME 接口及組字狀態。**不要套用 Linux 安裝指令、設定頁或快捷鍵說明。**

## 安裝或更新

1. 先安裝 PIME。本擴充不是 PIME 本體，對應 PIME 內建的 **32 位元 Python 3.8**，使用 x86 DLL；不需另外安裝 Python 或 C++ 工具。
2. 下載 [Preview 12](https://github.com/shung1209/fcitx5-mixed-chewing/releases/tag/pime-v0.1.0-preview.12) 的 `mixed-chewing-pime-v0.1.0-preview.12-setup.exe`。
3. 完成目前組字，關閉使用 PIME 的應用程式，再執行 EXE，選擇已安裝 PIME 的目錄。寫入 Program Files 及註冊輸入法需要管理員權限。
4. 保存工作，**登出再登入 Windows**，用 **Win+Space** 選擇「混合酷音測試版 (PIME)」。預設為許氏。

安裝器只新增或更新混合酷音擴充，保留原版新酷音、布局設定與個人詞庫；舊擴充備份在 PIME 的 `MixedChewingBackups`。若檔案被占用或註冊失敗，請依安裝器訊息處理，不能視為已更新成功。

需要 ZIP、首次安裝腳本或自行建置，見 [進階安裝與開發](DEVELOPMENT.md)。首次安裝腳本不支援更新，已有混合酷音請使用 EXE。目前沒有自動移除工具；不要對整個 PIME 取消註冊。

## 切換許氏與標準注音

在此輸入法啟用、組字清空時，按 **Ctrl+Shift+Space** 切換布局，會顯示提示並記住選擇。先 Enter 送出或 Esc 取消目前組字，按住快捷鍵不會連續切換。

設定位於 `%LOCALAPPDATA%\MixedChewing\pime.json`；沒有設定檔時為許氏。需要手動指定標準注音，可在一般 PowerShell 執行：

```powershell
$folder = Join-Path $env:LOCALAPPDATA 'MixedChewing'
New-Item -ItemType Directory -Force -Path $folder | Out-Null
Set-Content -LiteralPath (Join-Path $folder 'pime.json') -Value '{"layout":"default"}' -Encoding ASCII
```

許氏為 `{"layout":"hsu"}`；手動修改後切換離開再切回輸入法。探測用資料庫使用獨立暫存目錄，不讀取原版新酷音的個人詞庫。

## 常用操作

| 按鍵 | PIME 操作 |
| --- | --- |
| Space | 候選開啟時確認；關閉時英文送出加空格，或完成中文一聲 |
| Enter | 候選開啟時確認中文字並保留組字；關閉時送出 |
| Ctrl+Enter | 原始按鍵送出 |
| Ctrl+Shift+Space | 空組字時切換許氏／標準注音 |
| ↓／↑／Tab | 開啟一般候選；清單內循環選擇 |
| Shift+↓ | 切換一般候選與 5×5 |
| ←／→ | 清單關閉時逐字移動；一般候選中翻頁，網格中移格 |
| Home／End | 移到組字開頭／結尾 |
| PageUp／PageDown | 候選開啟時翻頁 |
| 數字或字母標籤 | 選當頁候選；一般最多 5 筆，網格最多 25 筆 |
| Backspace／Delete | 修改按鍵並重新判斷 |
| Esc | 關候選；候選關閉時取消組字 |

移回某個中文字再開候選，只顯示該處的替代字；確認後可繼續編輯其他字。同音字首選仍由詞庫決定。解碼與組字上限為 128 鍵，超過會提示先送出。

Preview 12 包含有限的句子前文線索、英文冠詞 `a` 保護與快取上限修正。空組字的 `@` 直接交給應用程式；已有組字的信箱內 `@` 保持原流程。[本版說明](releases/pime-v0.1.0-preview.12.md)

## 功能界線與已知問題

- 詞組長度選擇、個人學習、中文標點選單、終端機模式與 Linux 細部設定尚未移植。
- 已選定字只保留在這次組字，並非個人詞庫學習。編輯該字按鍵或取消組字會清除對應選擇。
- 中英同鍵及同音字仍可能誤判；可改選候選或 Ctrl+Enter 送原文。許氏 `Srujan` 的既有中文誤判尚未解決。
- LINE 的 `@` 重複使用直通方式處理，仍需 LINE 實機驗證；不能因 CI 通過就宣稱所有應用程式已驗收。
- 前文依本輸入法實際送出內容累積，不讀取整份文件。沒有平台通知的滑鼠移動或外部文字修改，仍可能使前文失準。

Windows CI 已驗證核心／接口、首次安裝及升級；使用者曾在 WinBoat 載入並可輸入，仍持續測試。回報請附 PIME／混合酷音版本、應用程式、布局與逐鍵操作。[測試與回報指南](TESTING.md)

Preview 12：修正許氏m及標準注音0／9／o的完整音節留下注音符號、無法取得安／挨／欸的情況。保留英文與獨立數字；未完成聲母不強制轉中文。
