# 三篇五千字獨立語料與重複驗證

三篇各 **5,000 個非空白 Unicode 字元**，總計 15,000。英文字母、數字與標點皆逐字元計入，不是每篇五千個漢字。

- `grid-operations.txt`：電網維運與跨團隊演練。
- `travel-photography.txt`：山城旅行與攝影日記。
- `community-workshop.txt`：社區書店與創作工作坊。

語料由原創主題敘事與刻意設計的格式案例組成，不是自然文章的隨機樣本。原始素材在 `authoring.json`，生成腳本以完整段落與完整收尾句組合到固定字數，不截斷英文或用重複字元補長度。三篇的十字元片段 Jaccard 重疊率均低於 0.1%，詳細數字、長度與 SHA-256 見 `metadata.json`。此數值只說明文字差異，不證明統計獨立性。

每篇各以許氏、標準注音重跑三次，共 18 個乾淨的 Fcitx 測試程序。個人中英偏好關閉，不按 Tab、不選候選、不補詞、不用 Ctrl+Enter 強制送出。重跑比較全文、獨立詞測試與最後暫存的 SHA-256；重跑次數不乘入準確率樣本分母。

## 95% 的定義

主門檻須同時滿足，且每一篇、每一鍵位、每一次都要通過：

1. 英文、英數詞、數字格式三類各至少保留 95% 的完整項目，大小寫與格式相同且依序出現。
2. 全文非空白字元準確率至少 95%，以 Unicode Levenshtein 編輯距離計算：`max(0, 1 - 距離 / 原文長度)`。每篇 5,000 字元，最多 250 次替換／刪除／插入。

另報各類 precision／F1，揭露多餘輸出；不能因為原詞仍在，就忽略殘留字母。空白差異另有含空白的原始編輯距離。字元指標不折疊大小寫、不把中文標點改成西文、不依發音視同正確。

完全相同的錯誤也可能穩定重現；穩定性不是準確性。合併三篇的平均值也不能取代每篇門檻。三篇固定語料無法證明未見文章的真實準確率必然達到 95%。日後若用這些案例調整引擎，它們就成為回歸資料，應另外準備留出語料確認泛化。

## 注音轉寫

使用 pypinyin 0.55.0 的預設讀音。「意思」的「思」預設輕聲沒有通過目前許氏探測，故以 `reading-overrides.json` 明確標成 `ㄧˋ ㄙ`；原文不變。其他多音字未逐字人工校對。兩種鍵位的所有音節都必須通過原生可組字檢查，缺字或無法轉寫直接失敗，不會略過。

這是給定固定注音鍵序、不人工選字的自動首選驗證，並不等於使用者實際改選後的最終文章品質。所有實際輸出與差異應保留，不能把讀音轉寫問題一律歸因於引擎。

## 重現

生成注音需要另備 pypinyin 0.55.0，執行固定語料不需要：

```bash
python3 tools/build_three_mixed_corpora.py
for stem in grid-operations travel-photography community-workshop; do
  python3 tools/build_mixed_article_fixture.py \
    --corpus test/corpora/mixed-triple-5000 --stem "$stem" \
    --reading-overrides test/corpora/mixed-triple-5000/reading-overrides.json \
    --source-description 'Original themed synthetic verification corpus'
done
python3 test/test_audit_metrics.py
cmake --build build --target articleaudit
python3 tools/repeat_mixed_article_audit.py build/test/articleaudit \
  test/corpora/mixed-triple-5000 /tmp/triple-results /tmp/triple-report \
  --repeats 3 --workers 3
```

精確編輯距離另以獨立的動態規劃實作、Unicode 隨機短字串，以及五千字門檻案例交叉測試。

原生中文對照使用 `articleaudit ... layout stem native-han`：關閉混輸，原英文／數字／標點邊界只負責完成當前中文，不送入那些字串；保留同一批漢字注音。此控制用於診斷，並非混輸表現的理論上限。

標點主要用 Unicode 按鍵事件，未驅動真實 Firefox／Wayland 視窗。若日誌有 libchewing 字典保存警告，本次不宣稱已驗證中文詞庫持久化。

## v0.2.21 實測

| 語料 | 鍵位 | 全文字元準確率 | 英文 | 英數詞 | 數字 | 三次一致 | 同時達95% |
| --- | --- | --- | --- | --- | --- | --- | --- |
| 電網維運與跨團隊演練 | 許氏 | 92.20% | 82/93 | 31/31 | 47/47 | 是 | 否 |
| 電網維運與跨團隊演練 | 標準 | 57.42% | 85/93 | 29/31 | 40/47 | 是 | 否 |
| 山城旅行與攝影日記 | 許氏 | 92.02% | 84/90 | 31/33 | 40/40 | 是 | 否 |
| 山城旅行與攝影日記 | 標準 | 59.70% | 85/90 | 27/33 | 36/40 | 是 | 否 |
| 社區書店與創作工作坊 | 許氏 | 92.50% | 79/88 | 28/29 | 38/38 | 是 | 否 |
| 社區書店與創作工作坊 | 標準 | 60.24% | 83/88 | 27/29 | 32/38 | 是 | 否 |

三篇合計（不重複計入重跑）：許氏全字元 92.24%、英文 245/271、英數詞 90/93、數字 125/125；標準全字元 59.12%、英文 253/271、英數詞 83/93、數字 108/125。兩個 95% 目標尚未同時達成。

原生中文控制兩種鍵位輸出逐位元組相同，三篇各為 92.69%、92.58%、93.20%；這不是混輸表現的理論上限，也不能直接當成錯誤歸因。
