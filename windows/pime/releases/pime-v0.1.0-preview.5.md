**此版已由 [Preview 6](https://github.com/shung1209/fcitx5-mixed-chewing/releases/tag/pime-v0.1.0-preview.6) 取代，請下載 Preview 6 安裝檔。**

Preview 5 的普通一聲完成會固定暫時的同音字，可能阻擋「音」後續改成「因為」。Preview 6 已修正，舊版附件保留供追溯。

---

Windows／PIME 混合酷音 Preview 5，修正一聲句首及連續中文的空白完成，延續 5×5 與只顯示改選字詞的候選清單。

## 安裝與更新

先安裝 PIME，再下載 `mixed-chewing-pime-v0.1.0-preview.5-setup.exe`。完整 EXE 可首次安裝或更新舊版，保留原版新酷音、設定與個人詞庫，舊模組備份至 MixedChewingBackups。若 DLL 被占用，請先完成組字並關閉使用 PIME 的程式再更新。

完成後保存工作、登出再登入 Windows，Win+Space 選擇混合酷音；Ctrl+Shift+Space 切換許氏／標準注音。本包為 PIME 32 位元 Python 使用的 x86 擴充，不包含 PIME 本體。

## 一聲修正

- 許氏句首 `en`（ㄧㄣ）、`gk`（剛）、`cl`、`ce`、`gw`、`vg` 加空白可完成中文，不再直接送出字典縮寫。
- 標準注音 `5jo`（追）的數字聲母與尾段，在完成一聲前由共享 C++ 核心重新組成完整音節，避免當成 `5` 加英文而送出。
- 完成後保留組字，可挑選「因」、接英文、移動改字；刪改音節按鍵會清除失效選擇。Ctrl+Enter 保留實際原始按鍵。
- 明確英文前文中的數字保持原文，例如 `18` 不再因一聲完成而變「八」。
- 兩布局 × 十音節 × 四種前文（句首、英文後、第三聲中文後、一聲中文後）的 80 個 Session 案例，以及 Space／Down callback、改選與繼續輸入均加入測試。

## 歧義與驗證界線

標準 `up` 同時代表ㄧㄣ及常用英文，句首仍保留英文優先，連續中文後才優先完成中文；許氏 `my`／`by` 同樣保留既有英文出口。同音首選由原生詞庫決定，ㄧㄣ可能先顯示「音」，仍可挑「因」。本版不宣稱所有中英意圖都能自動分辨。

發布流程重新編譯 Windows x86 DLL、執行 5 組核心／接口／封裝測試，並以模擬 TSF 註冊驗證 EXE 首次安裝與升級、原有模組及設定保留。這不代表 Preview 5 已通過 WinBoat、真實 TSF、各應用程式與不同 DPI 的實機驗收。

既有長識別字限制仍存在：標準注音英文前文下，`desktop_identifier_2026_v123456789` 的尾段可能變中文，可用 Ctrl+Enter 保留原文。詞表本次未修改。

PIME 維持獨立 feature/pime-extension 分支，不合併 Linux。個人學習、詞組長度選擇、中文標點選單與終端機模式仍尚未移植。舊版 Release 保留。
