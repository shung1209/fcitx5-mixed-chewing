# 標準注音句子修正試裝

Linux 測試版本 0.2.32，分支 `fix/standard-user-sentences`；PIME 為 Preview 8 標準注音測試版，仍位於獨立 `feature/pime-extension`。這次提供試裝檔，沒有建立新的公開 Release。

## 修正範圍

- 原生 libchewing 接受不同按鍵先後順序，例如中 `j5/ `、聽 `uw/ `、例 `ux4`、懂 `j/23`。共享 C++ 判斷改為每個注音槽位只能出現一次，且每鍵需增加注音，避免把覆寫音符當成合法音節。
- 一般聽 `wu/ ` 可能被拆成英文片段與注音標點；一聲完成時恢復合法完整音節，不從完整英文單字或姓名中剪掉字母。
- Linux 另外避免攔截未知大寫姓名後合法音節的標點韻母，例如 `Srujan` 後的 `ru;3`（講）。PIME 不使用 Linux 標點 UI，這個事件分流不跨平台搬入；實際音節與詞組判斷仍共用 C++。
- Stephen、Srujan 沒有加入產品詞庫白名單；保留大小寫的既有英文路徑，以及 Ctrl+Enter 的實際按鍵順序。
- 許氏鍵位與專屬判斷沒有修改；既有跨布局回歸繼續執行。

## 重複驗證

語料位於 `test/corpora/standard-user-sentences`。四個正常鍵序案例及四個回報鍵序案例，各平台重複 20 輪，共 160 次，輪流無前文、英文送出後及中文送出後。PIME 再以真實 Windows OEM 鍵碼模型跑 24 組 TextService callback 案例。

檢查姓名拼字、大小寫、沒有 ASCII 按鍵／數字／標點殘留、聽不懂／範例完整、相同條件結果可重現與最後組字已送出。Linux 本機 16 組回歸與 PIME 本機獨立核心／接口 6 組通過；Windows DLL／EXE 的自動結果以該次 Actions 工作為準。

這不是 100% 中文語意正確率：原生同音首選仍可能出現「它」「姊是」「蔣」。試裝包附重複結果，可繼續用候選選字。真實 Windows／WinBoat 與桌面 UI 的實機測試仍由使用者進行。舊有長識別字限制仍維持記錄。

## 安裝

Linux 包含一般引擎與可還原的 5×5 引擎；原已使用 5×5 者執行 `sudo bash install-grid.sh`，完成組字後 `fcitx5 -rd --ui=mixedgridui`。一般模式使用 `install.sh`；若先前試裝 5×5，切回一般模式前先用 `restore-grid.sh` 還原。設定與個人詞庫保留，鍵盤布局請選標準注音，並開啟實驗混輸。

Windows 下載本次 Actions 安裝包，解壓後執行 `mixed-chewing-pime-v0.1.0-preview.8-standard-test-setup.exe`。完成後保存工作、登出再登入 Windows；既有標準布局設定保留，亦可在空組字時 Ctrl+Shift+Space 切換布局。原版 PIME 檔案、設定與詞庫保留。
