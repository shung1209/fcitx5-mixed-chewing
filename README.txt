混合酷音 Mixed Chewing v0.2.21
分支：mixed-chewing（已合併 fix/mixed-numeric-boundaries）

Linux / Fcitx 5 獨立輸入法，支援許氏與標準注音，可與原版新酷音並存。
完整安裝、操作、詞表與限制請見 README.md；版本歷史見 CHANGELOG.md。

模式：
- 預設原生注音，不需 Tab 指定中文。
- 勾選「實驗：自動判斷中英切段」才啟用混輸，仍可能誤判。

中英數修正：
- 數字開頭有獨立解讀路徑，保留日期、時間、小數、百分比與常見識別字。
- 標準注音數字仍可能與音節撞鍵；英文前文提高數字優先，Ctrl+Enter 可送原文。

混輸常用操作：
- ↓ 中文選字；←／→ 在未送出的連續中文中移動游標。
- Ctrl+Shift+Enter 中英解讀反轉，不重打；
- Shift+↑↓ 改中英切段；Ctrl+Enter 原文送出；Tab 交回原生注音。
- , . ? ! ; : 暫留標點，↓ 開候選，Enter 確認；Esc／退格取消。
- 中文標點留在原生組字，可跨標點移動游標重選中文；跨英文段仍有限制。
- 未知字串不單獨當作強英文前文；已知英文與手動英文仍保留優先。
- 個人中英偏好預設關閉，三次已確認反轉才影響首選，設定可清除。

終端機：
- 預設英文直通；Ctrl+Shift+空白暫開中文，再按回英文。
- 回英文取消未送出的組字；離開終端機後恢復英文預設。
- sudo／su 密碼前必須切回英文，無法自動偵測所有密碼提示。

預編譯包：sudo bash install.sh，接著 fcitx5 -rd。
原始碼建置與依賴請見 README.md。重啟前先完成組字。

個人英文詞表：~/.config/fcitx5/mixed-chewing/english.txt
中文個人詞庫：~/.local/share/mixed-chewing/chewing.sqlite3
