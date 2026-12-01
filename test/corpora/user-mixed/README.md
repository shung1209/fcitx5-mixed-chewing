# 使用者混合文章驗證

`life-reflection.txt` 為使用者在對話中提供、要求驗證的文章，七個段落；移除訊息中的 Markdown 續行反斜線，保留文字及標點，段末以換行分隔。未拿這篇文章更新英文詞庫。

`life-reflection-readings.json` 記錄 pypinyin 0.55.0 的讀音及生成鍵序。多音字尚未人工逐字校對，請勿把所有中文差異都歸因於引擎；兩種鍵位各 603 音節已通過原生 libchewing 的可組字檢查。

重新生成需在獨立環境安裝 pypinyin 0.55.0，再執行 `python tools/build_mixed_article_fixture.py`。一般建置不需要此套件。

```bash
cmake --build build --target articleaudit
build/test/articleaudit test/corpora/user-mixed /tmp/article-results standard
build/test/articleaudit test/corpora/user-mixed /tmp/article-results hsu
python3 tools/report_mixed_article_audit.py /tmp/article-results /tmp/article-report
```

實際經 Fcitx 測試前端逐鍵送入中文注音與英文，不按 Tab、不替程式選字。標點使用 Unicode 按鍵事件，未涵蓋實體標點鍵操作；段末 Enter 先完成組字，再產生段落換行。未接受的可列印按鍵按應用程式原文處理。

每種鍵位以獨立程序及乾淨測試詞庫執行。完整文章及中性前文下的 96 次英文單詞分開報告；不將「收到 commit 事件」當成輸出正確，最後與獨立原文比對。

這是手動準確性稽核工具，故意不包裝成必定全過的 CTest。目前完整文章未通過；報告保留全部輸出及錯誤。
