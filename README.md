# 混合酷音 Mixed Chewing

支援**許氏與標準注音**的中英文混合輸入法，以 [fcitx5-chewing](https://github.com/fcitx/fcitx5-chewing) 與 libchewing 為基礎，可與原版新酷音並存。

**相容性開發分支**（獨立保留、不合併 `mixed-chewing`）：已驗證 Fcitx 5.1.7／5.1.25 的核心回歸，並回移 5×5 顯示元件。[建置、驗證範圍與限制](docs/fcitx-5.1.7-compatibility.zh-TW.md)。現有 v0.2.36 Release 仍是原本要求 5.1.25 的套件，此開發尚未發布。

| 平台 | 最新預先發行版 | 程式分支／說明 |
| --- | --- | --- |
| Linux／Fcitx 5 | [v0.2.36：一般／5×5 完整包](https://github.com/shung1209/fcitx5-mixed-chewing/releases/tag/v0.2.36) | `mixed-chewing`；下方安裝步驟 |
| Windows／PIME | [v0.1.0 Preview 12：EXE](https://github.com/shung1209/fcitx5-mixed-chewing/releases/tag/pime-v0.1.0-preview.12) | 獨立 `feature/pime-extension`；[Windows 安裝與操作](https://github.com/shung1209/fcitx5-mixed-chewing/blob/feature/pime-extension/windows/pime/README.md) |

Linux v0.2.36 的修正已合併至 `mixed-chewing`。PIME 共用解碼核心及內建詞表，維持獨立分支；兩平台的按鍵、設定與已移植功能不完全相同。

## Linux 安裝或更新

需要已安裝 Fcitx 5。預編譯檔針對 Linux x86_64 建置，套件內的 `BUILD-INFO.txt` 列出實際來源與相依版本；不相容的環境請從原始碼建置。

v0.2.36 起改為單一完整安裝包：引擎、一般候選與 5×5 顯示元件一起安裝，不必先裝一般版。不再需要分別下載一般版與網格試裝包。

解壓完整包後，在包內執行：

```bash
sudo bash install.sh
fcitx5 -rd --ui=mixedgridui
```

需要 Fcitx 5.1.25 以上的相容環境。**↓** 開一般候選，**Shift+↓** 切換 5×5；方向鍵移動、PageUp／PageDown 翻頁、Enter 確認。若只使用一般顯示，可執行 `fcitx5 -rd`，不必換套件。

安裝保留設定、詞庫與自動啟動設定，不會自行重啟。首次安裝、一般版升級與舊網格版升級都使用同一個 `install.sh`。`sudo bash uninstall.sh` 還原完整包首次安裝前的檔案；舊網格備份仍保留。安裝器若發現受管理檔案被外部修改，會停止覆寫，請先確認修改來源。

### 從原始碼建置

需要 C++20、CMake、pkg-config、Fcitx5 Core ≥ 5.1.7、Fcitx5 Config、libchewing ≥ 0.13.1 開發檔；測試另需 Fcitx5 TestFrontend 與 Python 3。

```bash
git clone --branch mixed-chewing https://github.com/shung1209/fcitx5-mixed-chewing.git
cd fcitx5-mixed-chewing
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX=/usr
cmake --build build -j2
ctest --test-dir build --output-on-failure
sudo cmake --install build
fcitx5 -rd
```

引擎預設支援兩種候選顯示；完整包還需建置顯示元件，方式見 [實驗說明](experiments/grid-ui/README.md)。不建置測試可加 `-DBUILD_TESTING=OFF`。

## 選擇鍵盤與模式

在 Fcitx 5 設定新增「混合酷音」，並選擇鍵盤布局：

- **Hsu's Keyboard**：許氏，預設布局。
- **Default Keyboard**：標準注音。

「**實驗：自動判斷中英切段**」預設關閉。關閉時直接沿用原生新酷音組字與選字；開啟後使用混合輸入與下列操作，仍可能誤判。切換設定前先 Enter 送出或 Esc 取消組字。

| 按鍵 | Linux 實驗混輸操作 |
| --- | --- |
| 空白 | 英文送出並加空格；中文可完成一聲並保留組字 |
| Enter | 候選開啟時確認選字；候選關閉時送出 |
| ↓ | 開啟中英文或中文候選 |
| Shift+↓ | 一般 UI 開候選；啟用網格 UI 時切換 5×5 |
| ←／→／Home／End | 編輯尚未送出的中文；一般候選開啟時 ←／→ 翻頁 |
| Ctrl+Shift+Enter | 反轉尚未送出部分的中英解讀 |
| Ctrl+Enter | 原樣送出按鍵，適合縮寫、自造詞 |
| Esc／Backspace | 關閉候選、取消組字／刪除一鍵 |
| Tab | 將暫存按鍵交回原生注音 |

文字送到應用程式、底線消失後，不會自動取回重寫。完整操作、中文標點、個人詞表與設定路徑見 [Linux 使用指南](docs/linux-guide.zh-TW.md)。

## 前文判斷與日常學習

混輸會結合按鍵、詞庫與有限的近期中英文線索，協助中文插入英文後接回中文，並保留連續英文片語。它不是語意模型，也無法在下一個鍵出現前確定使用者的意圖。[判斷範圍](docs/sentence-language-context.md)

Linux 可在設定開啟「**自動學習我的用詞**」（預設關閉）：符合條件的陌生英文累積三次正常送出後可自動建詞，中英歧義則依明確改選累積。中文選字沿用新酷音學習。資料留在本機；個人詞條是明文，不儲存整句。[學習與個人詞庫細節](docs/linux-guide.zh-TW.md)

**終端機預設直接輸入、不組字。** Linux 的 Ctrl+Shift+空白可暫開中文，再按切回英文；輸入密碼前應切回英文。無法自動偵測所有終端機密碼提示。這項 Linux 功能與 PIME 切換鍵盤布局的同名快捷鍵不同。

## 已知限制與回報

- 中英同鍵、同音字及無分隔切段仍可能誤判；可選候選、反轉或用 Ctrl+Enter 送原文。
- 英文／跨英文段的整段游標編輯仍有限制；混輸解碼每段最多 128 鍵，超出保留原文。
- LINE 的空組字 `@` 已改為直通相容路徑，仍待實機驗證；Linux 突然出現大量舊內容的回報尚未重現，不能宣稱已修好。
- 許氏 `Srujan` 仍有既有中文誤判，未在本版解決。標準注音姓名回歸另有驗證。
- 5×5 的桌面視窗位置、縮放與滑鼠互動仍需實機測試。PIME 未移植的功能見 Windows 說明。

回報請附版本、平台、應用程式、鍵盤布局、實驗模式是否啟用、逐鍵操作，以及預期／實際結果。[快取與送出檢查紀錄](docs/cache-and-commit-audit.md)

## 驗證、詞庫與來源

Linux 19 組回歸及 PIME 核心／接口 6 組通過；Windows CI 驗證 DLL、首次安裝與升級，Linux 發布流程另驗證 5×5、安裝與還原。Linux 另有雙布局 100 輪、1,800 次 commit 的狀態測試。自動通過不等於所有桌面應用程式已驗收，也不是日常準確率保證。

- [CHANGELOG](CHANGELOG.md)／[v0.2.36 說明](release-notes/v0.2.36.md)
- [標準詞庫來源、授權及更新](data/standard-dictionary/README.md)／[電力詞表](data/POWER-SOURCES.md)
- [語料來源](test/corpora/SOURCES.md)／[歷史測試數據](docs/historical-validation.md)

程式以 fcitx5-chewing 5.1.13 為基準。程式碼與新增測試為 LGPL-2.1-or-later；沿用的 `test/testchewing.cpp` 為 GPL-2.0-or-later。詞表與字型依各自授權，見 [AUTHORS](AUTHORS)、[LICENSES](LICENSES) 及 [SCOWL 授權](data/standard-dictionary/Copyright)。
