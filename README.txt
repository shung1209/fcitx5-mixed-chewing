混合酷音 Mixed Chewing
Linux v0.2.36 / Windows PIME Preview 12
本開發分支另驗證Fcitx 5.1.7相容；尚未發布，現有v0.2.36仍要求5.1.25。
詳見docs/fcitx-5.1.7-compatibility.zh-TW.md。

Linux主分支：mixed-chewing
Windows獨立分支：feature/pime-extension，不合併Linux。
下載：https://github.com/shung1209/fcitx5-mixed-chewing/releases

v0.2.36完整Linux包已包含一般候選及5×5，不需先裝一般版。
解壓後 sudo bash install.sh，再 fcitx5 -rd --ui=mixedgridui。
↓開一般候選，Shift+↓切換5×5；需Fcitx 5.1.25以上。
只用一般顯示：fcitx5 -rd，無須換包。
移除並還原首次安裝前檔案：sudo bash uninstall.sh。

先完成目前組字。設定與詞庫保留，安裝器不會自行重啟。
在Fcitx設定新增「混合酷音」：Hsu's Keyboard為許氏，Default Keyboard為標準注音。
「實驗：自動判斷中英切段」預設關閉；開啟後才使用混輸。

混輸常用鍵：
空白：英文送出加空格；中文完成一聲。
Enter：候選開啟時確認，關閉時送出。
↓：開候選；Ctrl+Shift+Enter：反轉解讀；Ctrl+Enter：原文送出。
Esc／Backspace：關候選、取消／刪除；Tab：交回原生注音。

Linux終端機預設不組字；Ctrl+Shift+空白暫開中文，再按切回英文。
輸入密碼前切回英文，無法自動偵測所有密碼提示。

Windows請先安裝PIME，再執行Preview 12 EXE；更新後保存工作並登出再登入。
Windows的Ctrl+Shift+Space切換許氏／標準布局，與Linux終端機功能不同。
Windows操作與未移植功能請看獨立PIME文件，不套用Linux設定。

仍可能中英或同音誤判。LINE @相容修正待實機確認；Linux大量舊內容尚未重現。
許氏Srujan的既有誤判未修正；不保證所有應用程式與所有單字都正確。
完整安裝、操作、資料路徑與授權請看README.md及docs/linux-guide.zh-TW.md。
版本歷史見CHANGELOG.md；測試與未解問題見docs/cache-and-commit-audit.md。
