# 混合酷音 Mixed Chewing

支援**許氏與標準注音**的中英文混合輸入法，以 fcitx5-chewing 與 libchewing 為基礎，可與原版新酷音並存。

| 平台 | 最新預先發行版 | 安裝與使用 |
| --- | --- | --- |
| Linux／Fcitx 5 | [v0.2.36：一般版與 5×5 試裝包](https://github.com/shung1209/fcitx5-mixed-chewing/releases/tag/v0.2.36) | [Linux 主分支說明](https://github.com/shung1209/fcitx5-mixed-chewing/blob/mixed-chewing/README.md) |
| Windows／PIME | [v0.1.0 Preview 12：EXE](https://github.com/shung1209/fcitx5-mixed-chewing/releases/tag/pime-v0.1.0-preview.12) | [Windows 安裝、布局與按鍵](windows/pime/README.md) |

本分支為獨立的 **`feature/pime-extension`**。共用 Linux 的實際 C++ 解碼與內建詞表，Python 只轉送 PIME 事件與管理組字；PIME 不合併進 Linux。兩平台的快捷鍵及功能範圍不同。

## Windows 快速開始

1. 先安裝 PIME，下載 Preview 12 的 `setup.exe`。
2. 完成組字並關閉使用 PIME 的應用程式，執行安裝器。
3. 保存工作後登出再登入 Windows，按 Win+Space 選擇混合酷音。
4. 空組字時按 **Ctrl+Shift+Space** 切換許氏／標準注音。

安裝保留原版 PIME 新酷音、布局設定與詞庫。候選可逐字修改，Shift+↓ 切換 5×5。詳見 [Windows 說明](windows/pime/README.md)、[開發與進階安裝](windows/pime/DEVELOPMENT.md) 及 [測試指南](windows/pime/TESTING.md)。

## 已知限制

中英同鍵、同音字仍可能誤判。許氏 `Srujan` 尚有既有中文誤判；LINE `@` 直通修正仍需實機確認。個人學習、中文標點選單及終端機模式等 Linux 功能尚未移植，詳見 Windows 文件。自動測試通過不等同所有應用程式均已驗收。

程式碼與新增測試為 LGPL-2.1-or-later；沿用的 `test/testchewing.cpp` 為 GPL-2.0-or-later。詞表與字型依各自授權，見 [AUTHORS](AUTHORS)、[LICENSES](LICENSES) 及 [SCOWL 授權](data/standard-dictionary/Copyright)。
