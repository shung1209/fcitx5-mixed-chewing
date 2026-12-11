# 混合酷音 Mixed Chewing

支援**許氏與標準注音**的中英文混合輸入法，以 fcitx5-chewing 與 libchewing 為基礎，可與原版新酷音並存。

| 平台 | 最新預先發行版 | 安裝、操作與原始碼 |
| --- | --- | --- |
| Linux／Fcitx 5 | [v0.2.35：一般版與 5×5 試裝包](https://github.com/shung1209/fcitx5-mixed-chewing/releases/tag/v0.2.35) | [mixed-chewing 使用說明](https://github.com/shung1209/fcitx5-mixed-chewing/blob/mixed-chewing/README.md) |
| Windows／PIME | [v0.1.0 Preview 11：EXE](https://github.com/shung1209/fcitx5-mixed-chewing/releases/tag/pime-v0.1.0-preview.11) | [Windows 安裝與按鍵](https://github.com/shung1209/fcitx5-mixed-chewing/blob/feature/pime-extension/windows/pime/README.md) |

## 選擇對應平台

- **Linux**：程式主分支為 `mixed-chewing`，已整合 v0.2.35。首次先安裝一般版，5×5 再加裝 `grid-trial`；兩種套件的指令不同，請依 Linux 文件操作。
- **Windows**：先安裝 PIME，再執行 EXE。`feature/pime-extension` 獨立維護，共用 C++ 解碼及內建詞表，不合併進 Linux；快捷鍵與可用設定請看 Windows 文件。
- 此 **master 保留上游原版程式**，作為來源基準與專案入口。直接建置 master 不會取得混合酷音，請使用上方平台分支或下載 Release。

## 目前版本與限制

v0.2.35／Preview 11 包含有限的混合句子前文、短英文預覽、快取上限與空組字 `@` 直通修正。仍可能中英與同音誤判，不保證所有應用程式或每個單字都正確。

LINE 的 `@` 修正仍需實機確認；Linux 突然出現大量舊內容尚未重現；許氏 `Srujan` 的既有誤判尚未解決。最新狀態與功能差異以各平台說明為準。

[版本紀錄](https://github.com/shung1209/fcitx5-mixed-chewing/blob/mixed-chewing/CHANGELOG.md) · [Linux 使用指南](https://github.com/shung1209/fcitx5-mixed-chewing/blob/mixed-chewing/docs/linux-guide.zh-TW.md) · [檢查與未解問題](https://github.com/shung1209/fcitx5-mixed-chewing/blob/mixed-chewing/docs/cache-and-commit-audit.md)

上游來源為 [fcitx5-chewing](https://github.com/fcitx/fcitx5-chewing)。程式與各詞表／測試的授權請見 [平台分支的授權說明](https://github.com/shung1209/fcitx5-mixed-chewing/blob/mixed-chewing/README.md)。
