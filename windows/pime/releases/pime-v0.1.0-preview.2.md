Windows／PIME 混合酷音 Preview 2，修正短字候選重複並加入合法的一聲中文備選。維持獨立 PIME 分支，不合併回 Linux。

## 安裝／更新

先安裝 PIME，再下載 `mixed-chewing-pime-v0.1.0-preview.2-setup.exe` 並雙擊。支援首次安裝與從 Preview 1 更新；原版新酷音、使用者設定與詞庫保留，舊模組備份在 PIME 的 `MixedChewingBackups`。檔案被占用時會停止，請先完成組字並關閉使用 PIME 的應用程式。

安裝成功後保存工作，登出再登入 Windows，按 Win+Space 選擇「混合酷音測試版 (PIME)」。已驗證的 PIME 環境使用 Python 3.8.10／32 位元；本包提供 x86 DLL，不包含 PIME 本體。

## 本版修正

- 候選按完整輸出文字去重，適用 `by`、`te` 等短字，不再重複列出同一個英文解讀。
- 加入合法的一聲整音節與尾段備選；許氏 `by` 可列出 `by`／「八」，獨立英文按 Space 仍保留英文。
- ↓ 或 Shift+↓ 第一次只開清單，再按移動，Enter 確認；開清單不會自行改選或送出。
- 延續「混」字圖示，Ctrl+Shift+Space 切換許氏／標準注音並記住選擇。

Windows 核心／接口測試包含 8,844 個布局／語境案例，安裝程式另驗證首次安裝、更新備份、原版模組及設定保留。EXE 自動測試使用模擬 TSF 註冊 DLL；仍需 WinBoat 與其他實際應用程式驗證。本版不會改動已發布的 Preview 1 安裝檔。

完整同音字選字、個人學習、中文標點選單及終端機模式尚未移植。密碼欄位、Office、瀏覽器與長文相容性仍需測試；敏感欄位請只用假字串驗證。目前沒有自動移除工具，請勿對整個 PIME 執行 `regsvr32 /u`。

[操作文件](https://github.com/shung1209/fcitx5-mixed-chewing/blob/pime-v0.1.0-preview.2/windows/pime/README.md) · [測試回報](https://github.com/shung1209/fcitx5-mixed-chewing/blob/pime-v0.1.0-preview.2/windows/pime/TESTING.md)
