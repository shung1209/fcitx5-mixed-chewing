Windows／PIME 混合酷音 Preview 3，加入逐字改選與五筆分頁候選。PIME 維持獨立分支，未合併進 Linux。

## 安裝與更新

先安裝 PIME，再下載 `mixed-chewing-pime-v0.1.0-preview.3-setup.exe` 並執行，可首次安裝或更新舊版混合酷音。更新保留原版 PIME 新酷音、使用者設定與詞庫；舊混合酷音模組會備份至 PIME 的 `MixedChewingBackups`。若檔案被占用，安裝會停止，請先完成組字並關閉使用 PIME 的應用程式。

安裝後保存工作，登出再登入 Windows，按 Win+Space 選擇「混合酷音測試版 (PIME)」。此包為 x86 擴充 DLL，適用 PIME 的 32 位元 Python；不包含 PIME 本體。可用 Ctrl+Shift+Space 切換許氏／標準注音。

## 本版變更

- 同音單字候選：許氏 `ef`／標準 `u3` 可挑「以、已、乙、椅、蟻」等，不再只有首選與英文原文。
- 每頁最多 5 筆，避免超長候選窗及編號亂碼；1–5 對應當頁，←／→ 或 Page Up／Page Down 翻頁。
- 清單關閉時，←／→ 按中文字移動，↓／Shift+↓ 開候選。清單開啟時 Enter、Space 或數字確認中文字後保留組字；清單關閉後 Enter 才送出整段。
- 可以修改第一個字，再修改後面的字、接著打英文；明確改選的中文字保留在本次組字，修改該字注音或取消組字才清除。
- 一聲字改選後接英文不會丟失選擇；Ctrl+Enter 仍保留真正按下的原始按鍵，不額外加入推測的聲調空格。
- 英文 Space 送出仍保留單字與空格；延續短字候選去重及「混」字圖示。

## 驗證範圍與限制

發布流程重新建置 Windows x86 核心，執行 UTF-8、8,844 個布局／語境案例、核心、PIME callback 與安裝封裝等自動測試；EXE 另外測試首次安裝、升級備份，以及原版模組與設定保留。安裝測試使用模擬 TSF 註冊 DLL，不代表新版已經完成 WinBoat 或所有 Windows 應用程式的實機驗收。

同音字查詢與中英判斷共用 C++ 核心，Python 僅處理 PIME 介面與組字編輯狀態。整句詞組長度選擇、Linux 個人學習、中文標點選單與終端機模式尚未移植。原 Preview 1／2 的發布檔保留，不覆寫。

[操作文件](https://github.com/shung1209/fcitx5-mixed-chewing/blob/pime-v0.1.0-preview.3/windows/pime/README.md) · [測試回報](https://github.com/shung1209/fcitx5-mixed-chewing/blob/pime-v0.1.0-preview.3/windows/pime/TESTING.md)
