混合酷音 v0.2.13（feature/reduce-tab 實驗分支） — 實驗版

完整操作、上下文判斷規則、安裝與限制請見 README.md。

重點：
- 未勾選實驗模式時為純原生許氏／標準注音，不攔截英文、不需 Tab。
- 勾選後才啟用中英自動切段。
- 切段候選直排、每頁 5 項、長文顯示摘要；不截斷完整輸入。
- 中文預覽加入連續詞組重算，改善部分同音字。
- 新增 C++ 雙路解讀試用模式，預設關閉；設定勾選「實驗：自動判斷中英切段」。
- 英文空白送首選；中文空白完成第一聲並保留原生組字，Enter 送出。
- 許氏 e 空白 cl 空白可組成「一聲」，不需 Tab；保留原生候選與連續選詞。
- ↓ 中文選字，Shift+↑↓ 改切段，Ctrl+Enter 原文送出，Tab 原生中文。
- 標準注音 ji32/32/3callsu3、許氏 xhfdlfdlfcallnef 可試打「我等等call你」。
- 無須逐字確認語言；實驗解讀段的中間游標編輯尚未支援。
- 撤回強制中文規則，bed／bid／led／fad 可直接以小寫按空白送出英文。
- 未知字母組合保留原文；沒有英文前文時按空白選 2，英文前文下可直接送出。
- 第一聲共用空白的歧義仍維持原有操作；這次尚未調整。
- 新增標準注音混輸支援；設定中的 Keyboard Layout 選 Default Keyboard。
- 預設仍為許氏（Hsu's Keyboard），英文詞庫共用。
- 標準注音保留 su3、ji3、sup3 等音節的數字聲調；支援 python3、win11。
- 撞鍵英數詞可大寫起首（Sup3、A1b2）；Tab 明確指定中文，包括第一聲。
- 使用 SCOWL 2026.02.25 美式 size 60 標準拼字詞庫，107,648 個 ASCII 詞形。
- 版本、SHA-256、原附授權與擴充詞對照見 data/standard-dictionary/。
- 加入 1,173 個電力領域詞形，包括 ICCP、SCADA、GOOSE、DNP3、IEC61850 等。
- 明確英文按空白送出原文＋空格。
- 英文片語成立後，to、in 等短字提高英文優先度。
- 前文不足時，1 按目前注音鍵位解讀、2 送出英文。
- Tab 交回注音；Enter 送出英文、不加空格。
- 許氏鍵位支援 python3、win11、abc123、a1b2 等已辨識英文接數字。
- 支援 tea's、it's、don't，以及英文脈絡中的 ASCII 標點。
- 切換應用程式、輸入法或改動已送出的文字後，清除舊前文線索。

升級需安裝模組並重啟 Fcitx 5，僅更新詞表無法取得新程式功能。
預編譯包安裝：sudo bash install.sh
重新啟動：fcitx5 -rd

個人詞表：~/.config/fcitx5/mixed-chewing/english.txt
v0.1.0 的舊模組則讀取 ~/.config/mixed-chewing/english.txt。
中文個人詞庫：~/.local/share/mixed-chewing/chewing.sqlite3。

詞庫含有限的日常詞與故事詞形，不保證任意未見英文都能自動辨識。
故事測試僅統一空白與換行，保留 ASCII 大小寫、引號、數字和標點。
詳見 test/corpora/SOURCES.md 與原附 SOURCE-NOTICE.txt。
