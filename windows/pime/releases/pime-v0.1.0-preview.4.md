Windows／PIME 混合酷音 Preview 4，加入可切換的 5×5 候選，並只顯示目前改選的字詞。

## 安裝與更新

先安裝 PIME，再下載 `mixed-chewing-pime-v0.1.0-preview.4-setup.exe` 執行。可首次安裝或更新舊版混合酷音；保留原版新酷音、個人設定與詞庫，舊模組備份至 PIME 的 MixedChewingBackups。若 DLL 被占用，請先完成組字、關閉使用 PIME 的應用程式再更新。

完成後保存工作、登出再登入 Windows，Win+Space 選擇混合酷音。Ctrl+Shift+Space 切換許氏／標準注音。本包為供 PIME 32 位元 Python 使用的 x86 擴充，不含 PIME 本體。

## 本版變更

- ↓ 開啟直排五筆，Shift+↓ 切換五欄、最多 25 筆，再按切回並保留選取。
- 網格方向鍵移格／移列，Page Up／Down 翻頁；1–9、0、a–o 選當頁，Enter 確認。
- 選字清單只顯示要替換的字詞：組字「我是天aid」時顯示「才／aid／癌／財」，前文留在組字區，避免每個候選重複整句。
- 改選中間中文字或英文片段時，保留兩側內容。候選標籤與完整組字結果分離；長標籤摘要不影響實際輸出。
- 延續逐字修改、英文原文出口及英文字 Space 送出加空格。

## 驗證範圍與限制

發布前重新執行 Windows x86 核心、PIME callback、詞表及安裝封裝自動測試，並以模擬 TSF 註冊驗證 EXE 首次安裝／升級。這不代表 Preview 4 已在 WinBoat 完成視窗外觀、不同 DPI、滑鼠與各應用程式的實機驗收。

既有解碼限制仍保留：標準注音與英文前文下，`desktop_identifier_2026_v123456789` 可能把尾段轉成中文；Ctrl+Enter 可保留原始按鍵。本次不修改共享解碼／排序。

PIME 維持獨立 feature/pime-extension 分支，不合併進 Linux。個人學習、詞組長度選擇、中文標點選單與終端機模式尚未移植。舊版 Release 保留。
