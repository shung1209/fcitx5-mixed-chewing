# 混合酷音 Mixed Chewing

Linux／Fcitx 5 的獨立注音輸入法，以 [fcitx5-chewing](https://github.com/fcitx/fcitx5-chewing) 為基礎，支援**許氏與標準注音**。可與原版新酷音並存，另提供實驗性的中英文自動切段，減少切換輸入語言。

目前版本：**v0.2.21 測試版**；本機修正分支：`fix/mixed-numeric-boundaries`。已合併 `feature/mixed-editing-learning`。依序加入中英反轉、前文可信度、中文跨標點組字與可選的個人中英偏好。版本紀錄見 [CHANGELOG](CHANGELOG.md)。

一聲判斷：無英文前文時，只有大型字典收錄的低優先短詞，若也是合法注音音節，按空白可優先完成中文（例如許氏 `gk` →「剛」）。日常詞表及常用短詞受保護；獨立 `my` 保留英文，在連續中文組字中則可完成「ㄇㄚ」。英文前文、大寫起首與 Ctrl＋Enter 仍可保留英文。這是詞表分層規則，並非統計語料詞頻模型。

## 安裝

修正分支尚未推送時，請使用既有工作目錄或預編譯包；以下 clone 指令需等分支發布。

需要 C++20、CMake、pkg-config、Fcitx5 Core ≥ 5.1.13、Fcitx5 Config 與 libchewing ≥ 0.13.1 的開發檔。測試另需 Fcitx5 TestFrontend 與 Python 3。

```bash
git clone --branch fix/mixed-numeric-boundaries https://github.com/shung1209/fcitx5-mixed-chewing.git
cd fcitx5-mixed-chewing
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX=/usr
cmake --build build -j2
ctest --test-dir build --output-on-failure
sudo cmake --install build
fcitx5 -rd
```

不建置測試時可加 `-DBUILD_TESTING=OFF`。如果下載的是附有 `package/` 的預編譯包，改執行 `sudo bash install.sh`，再執行 `fcitx5 -rd`。預編譯包僅在 Linux x86_64、Fcitx 5.1.24、libchewing 0.13.1 環境驗證，其他環境請自行建置。

重啟前先完成目前組字；安裝時請先切到英文鍵盤輸入 sudo 密碼。重新啟動後，在 Fcitx 5 設定新增並選用「混合酷音」。更新原始碼或內建詞表後，需要重新建置、安裝及重啟。

英文送出已調整為先 commit、再清空組字預覽，與原生中文一致；已補事件順序測試，使用者已在獨立 v0.2.19.1 修正版確認 Firefox／Reddit 恢復正常；本版包含同一修正。

## 選擇輸入模式

在混合酷音設定選擇鍵盤配置：

| 設定 | 鍵位 |
| --- | --- |
| Hsu's Keyboard（預設） | 許氏 |
| Default Keyboard | 標準注音 |

「**實驗：自動判斷中英切段**」預設關閉：

- **關閉**：直接使用原生 libchewing 的音節、聲調、組字與選字，不需 Tab 指定中文。
- **開啟**：同一串按鍵同時判斷中文與英文，支援下列混輸操作；仍可能誤判。

切換設定前，先 Enter 完成或 Esc 取消目前組字。一般設定檔為 `~/.config/fcitx5/conf/mixed-chewing.conf`，例如：

```ini
Layout=Hsu's Keyboard
ExperimentalMixedDecoder=True
TerminalDirectInput=True
```

## 混輸操作

| 按鍵 | 功能 |
| --- | --- |
| 空白 | 英文送出並加空格；中文可完成第一聲並保留組字 |
| Enter | 送出目前首選；原生候選開啟時依原生操作確認 |
| ↓ | 開啟中文候選，不需先按 Tab |
| ←／→／Home／End | 在尚未送出的連續中文中移動游標，再按 ↓ 重選字 |
| Shift＋↑／↓ | 開啟、切換中英切段候選 |
| Tab | 將暫存按鍵交回原生注音 |
| Ctrl＋Shift＋Enter | 在目前暫存的英文按鍵與中文解讀之間反轉，不先送出 |
| Ctrl＋Enter | 原樣送出目前保留的按鍵，適用縮寫或自造詞 |
| Backspace／Esc | 刪除最後一鍵／取消組字 |

中英反轉只處理尚未送出的按鍵／最近保留的中文解讀，不會取回應用程式內已送出的文字；若按鍵無有效中文解讀，仍保留原文。

平常不顯示切段候選框；需要時才叫出。切段候選直排、每頁最多 5 項，長文字顯示摘要，點選時仍送出完整內容。中文同音字預覽會參考原生詞組，但不能保證首選正確。

可試打：

- 標準注音 `ji32/32/3callsu3`、許氏 `xhfdlfdlfcallnef`：預期「我等等call你」。
- 許氏 `e`＋空白、`cl`＋空白：可連續組成「一聲」。中文第一聲完成後再按一次空白，會送出中文並加分隔空格。
- `English`、`desktop`、`python3`、`tea's`、`don't`：保留英文大小寫、數字與詞內撇號。

未知英文也會保留原始按鍵。若單字撞到注音而被判成中文，可改選切段或用 Ctrl＋Enter 送原文。前文會影響判斷。已知英文詞、大寫或明確選擇英文可作為較強線索；未知字母串不會單獨讓後續一聲一直偏向英文。例如無前文的小寫 `bed` 可保留英文，剛輸入中文後則可能延續中文方向。

## 中英數交界（v0.2.21 測試）

新增數字開頭的解讀路徑，避免中文遇到數字時整段退回原始按鍵。支援整數、小數、日期、時間、百分比、常見單位、解析度，以及數字結尾的底線識別字與版本號，例如 `08:45`、`13.75`、`25%`、`sensor_19`、`v1.3.7`、`720p`。

數字後的小數點、千分位逗號及時間冒號暫留在同一段；合法未完成注音的標點鍵仍交給注音。常用完整英文詞增加固定可信度，避免被拆成幾個短詞／中文字；沒有從測試文章補詞。

標準注音 `18`／「八」、`2/3`／「等」存在相同按鍵。中文／中性情境保留合法注音；明確英文前文後優先數字，並延續該英文脈絡。需指定原文時可用 Ctrl＋Enter。這仍是啟發式判斷，並非所有無分隔中英數都能正確切段。

## 中文標點

實驗混輸模式下，`, . ? ! ; :` 暫留在預覽：

1. 按 **↓** 開候選。
2. 用上下鍵或數字挑選，Enter 確認；也可點選候選。中文標點會插入原生組字，再按 Enter 才送出整段。
3. 若繼續打字，會確認目前預覽的標點。沒有中文組字的半形標點沿用直接送出；中文標點與已有中文前文則保留在組字區。Backspace／Esc 可取消尚未確認的標點。

中文前文優先 `，。？！；：`，英文及無前文保留半形。逗號另有 `、`，句號另有 `．`。未完成注音仍優先使用其鍵位；關閉實驗模式則維持原生符號操作。

透過上述候選插入的中文標點可留在原生組字中，用 ←／→／Home／End 跨過標點，再按 ↓ 重選前文。仍受原生組字長度限制；英文段、已送出的文字及缺少原生符號表時的回退路徑，不保證可整段回編。

## 終端機與密碼

「**終端機直接輸入（不組字，避免密碼預覽）**」預設開啟。在可辨識的終端機中，預設直接傳遞按鍵，不顯示組字。

- **Ctrl＋Shift＋空白**：暫時開啟中文／混輸，再按一次回英文。需先選用混合酷音。
- 切回英文會取消未送出的組字；需要保留的文字請先 Enter 送出。
- 離開或重新進入終端機時，恢復英文預設。
- 關閉 `TerminalDirectInput` 可在終端機持續使用中文，也會停用此專用快捷鍵。

終端機通常不會通知輸入法目前是 `sudo`／`su` 密碼提示。**手動開啟中文後，輸入密碼前必須切回英文**。收到 Password／Sensitive 標記時一律不組字；未標記且無法辨識的內嵌終端機，仍需手動切換英文鍵盤。請用假字串確認防護，不要用真實密碼測試。

## 個人中英偏好（預設關閉）

勾選「**學習中英改選偏好**」後，以 Ctrl＋Shift＋Enter 改選，再用 Enter 或空白確認時，才累積該解讀的偏好；取消、僅顯示候選、一般自動猜測不會學習。先轉入原生候選再選字的流程，目前不納入這項中英偏好學習。

相同鍵位、語境類別、詞界及短詞累積淨三次確認後才提高其首選；相反選擇可逐步抵銷。只處理同時具有英文詞條與合法中文解讀的小寫短詞（最多 8 鍵），最多保留 512 筆。這不是全文訓練或任意文字記憶。

偏好寫入 `~/.config/fcitx5/mixed-chewing/language-preferences.tsv`，內容為組合鍵的雜湊識別碼與有界次數，不儲存原文句子。勾選「**清除中英改選偏好**」並套用可清除，該勾選會自動恢復；關閉學習選項會同時停止使用這些偏好。原生 libchewing 的中文選詞學習維持原有行為。

## 個人詞表與資料

個人英文詞表：`~/.config/fcitx5/mixed-chewing/english.txt`。每行一詞，以英文字母起頭，可含數字及詞內 ASCII 撇號，最多 64 字元；比對不分大小寫，送出保留原輸入大小寫。

```text
# 新增術語或人名
Kubernetes
# 停用內建詞或派生所有格
-git
-tea's
```

編輯後切換輸入法再切回，或重新載入：

```bash
busctl --user call org.fcitx.Fcitx5 /controller org.fcitx.Fcitx.Controller1 ReloadAddonConfig s mixedchewing
```

中文個人詞庫預設為 `~/.local/share/mixed-chewing/chewing.sqlite3`，與原版新酷音獨立。Fcitx／XDG 設定會影響實際路徑；`FCITX_CONFIG_HOME` 可指定設定根目錄，`MIXED_CHEWING_DATA_HOME` 可覆寫本模組資料根目錄。v0.1.0 的英文詞表舊路徑為 `~/.config/mixed-chewing/english.txt`。

## 詞庫與測試

內建 SCOWL 2026.02.25 美式 size 60／variant level 1，共 107,648 個 ASCII 詞形，另有日常 2,398 詞、電力 1,173 詞形與故事 8,653 詞形。各層有重疊，不能直接相加。

- [標準詞庫來源、授權與更新](data/standard-dictionary/README.md)
- [電力詞表](data/power-english.txt)與[來源](data/POWER-SOURCES.md)
- [故事語料來源](test/corpora/SOURCES.md)
- [使用者中英混合文章驗證](test/corpora/user-mixed/README.md)
- [五千字中英數文章與詞界對照](test/corpora/mixed-numeric-5000/README.md)：保留未通過結果，分開統計英文、英數詞及數字格式。
- [解讀器設計與評估](docs/mixed-decoder-prototype.md)

```bash
# 離線驗證固定標準詞庫
python3 tools/update_standard_dictionary.py --check
# 從既有故事語料重建詞庫
python3 tools/build_story_vocabulary.py
```

目前 12 組自動測試涵蓋原生中文、兩種鍵位、英文詞形、故事全文、混合文章、候選、編輯、終端機防護與標點。新增操作另測雙向反轉與原文保留、上下文可信度、跨中文標點選字、偏好確認／取消／清除／重新載入，以及終端機防護。

故事也用於建立詞庫，因此通過代表已知語料的輸入完整性。使用者文章中的 96 次英文在兩鍵位均能依序保留，**不代表整篇中文或未見文章都正確**。自動測試透過 Fcitx 測試介面執行，實際 Wayland 應用程式仍需試打。

## 已知限制

- 中英撞鍵、同音字及切段仍可能誤判；解讀器每段最多分析 128 鍵，超出保留原文。
- 英文與跨英文段的整段游標編輯尚未完整支援；已送出的文字由應用程式管理。
- 數字起頭、底線識別字、網址與 Unicode 彎引號不保證作為同一段可編輯暫存。
- 英文接續通常需要中文音節完成、未開啟候選且游標在緩衝末端。
- 判斷在本機執行，不需 Python 常駐或外部服務；不讀取應用程式周圍文字，預設不額外記錄輸入；個人中英偏好須明確開啟，儲存範圍如上。中文個人詞庫仍沿用 libchewing 的選詞學習。

## 移除、來源與授權

使用 `/usr` 安裝前綴時，先從 Fcitx 清單移除混合酷音，再執行：

```bash
sudo bash uninstall.sh
fcitx5 -rd
```

個人設定與詞庫保留。其他安裝前綴請依 `build/install_manifest.txt` 移除。Addon ID 為 `mixedchewing`，輸入法 ID 為 `mixed-chewing`，不覆蓋原版新酷音檔案。

Git 歷史保留自上游 5.1.13，基準提交 `60096e8ef49df21de6c155d7a0785a58fcccb955`。程式碼與新增測試為 LGPL-2.1-or-later；沿用的 `test/testchewing.cpp` 為 GPL-2.0-or-later，見 [AUTHORS](AUTHORS) 與 [LICENSES](LICENSES)。SCOWL 依[原附授權](data/standard-dictionary/Copyright)，故事文字依各自來源聲明。

回報問題請附預期內容、實際結果、逐鍵順序、版本與應用程式，避免提供密碼或私人內容。
