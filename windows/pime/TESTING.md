# PIME 測試與回報

## 已確認

| 項目 | 證據與範圍 |
| --- | --- |
| Windows x86 DLL 與 ZIP 建置 | [成功建置](https://github.com/shung1209/fcitx5-mixed-chewing/actions/runs/47976744091)，對應提交 `c723572` |
| Windows 核心／接口 | 上述建置通過 UTF-8、核心、模擬 PIME callback 共 3 項測試 |
| 首次安裝與輸入 | 2026-12-08 使用者回報 WinBoat 已安裝可用；日常持續測試中 |
| 安裝 ZIP 路徑檢查 | 新增測試在 Linux 通過，包含正常解壓與拒絕越界路徑；待新一輪 Windows CI |

自動 callback 測試使用模擬 TextService，不能代替 Windows TSF 實際輸入。WinBoat 可用也不代表其他 Windows 裝置、每種布局或應用程式皆已驗證。

## 建議日常測試

先用記事本，再換平常使用的瀏覽器與編輯器。以目前選用的布局記錄結果，不必一次做完。

| 類型 | 測試內容 | 觀察重點 |
| --- | --- | --- |
| 英文 | `desktop`、`english`、`is`、`tea's`、`fox`、`jump`、`dog`、`lazy` | Space 後文字保留且加空格 |
| 英數與術語 | `ICCP`、`sensor_42`、`v1.3.7`、`2026`、`13.75` | 大小寫、數字及符號不遺失 |
| 標準注音 | `204g4`（但是）；其他平常中文句子 | Enter 前後的預覽與結果 |
| 許氏 | 平常中文句子，包含連續的一聲 | Space 是否完成音節、是否誤切英文 |
| 混輸 | 中文接 `call`、`text message`、`Python 3.8` 再接中文 | 中英交界、空格與送出結果 |
| 編輯 | 尚未送出時按 ←／→、Home／End、Backspace／Delete | 組字不意外取消，游標與刪除位置合理 |
| 候選與取消 | ↓／↑ 開候選、Esc 關閉、Ctrl+Enter 原文送出 | 確認結果與取消後不殘留舊字 |
| 布局切換 | 空組字時 Ctrl+Shift+Space；再切換輸入法離開／回來 | 提示與布局相符、設定保留；有組字時拒絕切換且文字保留 |
| 應用程式切換 | 換視窗、切換輸入法再切回 | 不補出先前已取消的文字 |

完整同音字選字、個人學習、中文標點選單及終端機模式尚未移植，不列為這版已完成項目。敏感欄位相容性尚未驗證；要檢查時只使用假字串。

## 回報方式

可直接在聊天中提供，或到 [GitHub Issues](https://github.com/shung1209/fcitx5-mixed-chewing/issues) 回報。請附：

- 測試包所屬 commit／建置頁面，以及許氏或標準注音。
- 應用程式名稱、是否剛切換輸入法，以及出錯前是否已有中英文前文。
- 實際按鍵（例如 `204g4`）、按了 Space 還是 Enter。
- 預期結果、實際結果；若方便，可附尚未送出時的畫面。

不需要提供真實密碼、私人詞庫或整篇私人文章。能重現問題的短句與按鍵通常更有用。

## 合併前尚待處理

- 在 Windows 驗證新增的安裝封裝測試與包含安裝腳本的新 ZIP。
- 確認兩種布局、候選與常用應用程式的實測結果。
- 釐清 Linux CI 的 `contextual-language-choice` 與 `live-mixed-decoder` 在「一聲」首選上的失敗；本機 12 項測試通過，雲端尚未全綠。
- 目前維持 `feature/pime-extension`，不把原型標成正式 Windows release。
