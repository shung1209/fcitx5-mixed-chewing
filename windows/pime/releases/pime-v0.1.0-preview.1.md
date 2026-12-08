Windows／PIME 混合酷音第一個預先發行版，支援許氏與標準注音。2026-12-08 已有使用者在 WinBoat 安裝並輸入，仍持續測試相容性；不是 Linux v0.2.25 的替代版本。

## 安裝／更新

1. **先安裝 PIME**。本包是擴充，不含 PIME 本體；目前驗證環境為 Windows 64 位元搭配 PIME Python 3.8.10／32 位元。
2. 下載下方 `mixed-chewing-pime-v0.1.0-preview.1-setup.exe`，雙擊並同意管理員權限，選擇既有 PIME 安裝資料夾。
3. 安裝成功後保存工作，登出再登入 Windows，按 Win+Space 選擇「混合酷音測試版 (PIME)」。

已安裝舊測試版也可使用此 EXE 更新。安裝前請完成組字並關閉使用 PIME 的應用程式；檔案仍被占用時會停止。原版新酷音與 `%LOCALAPPDATA%\MixedChewing\pime.json` 保留，舊混合酷音模組備份在 PIME 的 `MixedChewingBackups` 目錄。更新失敗時請查看安裝詳細記錄，不要直接刪除原版 PIME。

## 這版包含

- 共用 C++ 中英切段核心，英文 Space 送出並加空格，支援英數與術語。
- Ctrl+Shift+Space 在空組字時切換許氏／標準注音並保存選擇；預設許氏。
- 組字游標、切段候選、Ctrl+Enter 原文送出。
- 藍底白色「混」字圖示，支援工作列小尺寸。
- 圖形安裝程式、原始 ZIP 與 SHA-256 校驗檔。

Windows 建置需通過核心／接口、安裝 ZIP 驗證，以及 EXE 首次安裝／更新測試才會發布。EXE 自動測試使用模擬 TSF 註冊 DLL；不等於所有 Windows 應用程式的實際輸入都已驗收。

## 已知限制

完整同音字選字、個人學習、中文標點選單與終端機模式尚未移植。密碼欄位、Office、瀏覽器與長文相容性仍待驗證；請不要用真實密碼作測試。目前沒有自動移除工具，請勿對整個 PIME 執行 `regsvr32 /u`。

Linux 雲端 CI 仍有兩項「一聲」首選測試失敗待釐清；本次僅發布 PIME 預先發行版，不合併 Linux 分支，也不宣稱全平台測試皆通過。

[安裝與操作文件](https://github.com/shung1209/fcitx5-mixed-chewing/blob/pime-v0.1.0-preview.1/windows/pime/README.md) · [測試回報指南](https://github.com/shung1209/fcitx5-mixed-chewing/blob/pime-v0.1.0-preview.1/windows/pime/TESTING.md)
