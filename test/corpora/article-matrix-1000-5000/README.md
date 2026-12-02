# 六篇語言／長度回歸語料

純中文、純英文、晶晶體各有 1,000 與 5,000 非空白 Unicode 字元文章（含標點；英文不是以單字計數）。使用完整句子依原順序選集，不截斷單字、不補字母或亂碼。純中文選自既有原創敘事的純中文句；英文選自公版 Alice 與 Father Brown 故事；晶晶體沿用電網與工作坊原創敘事。metadata.json 保存來源及 SHA-256。

長短篇可能重疊，且均是診斷素材再利用，不能當作六份獨立隨機樣本。英文來源見 SOURCE-NOTICE.txt 及上層 SOURCES.md。中文讀音以 pypinyin 0.55.0 產生，沿用意思的顯式讀音修正；未全面人工校對多音字。

在已有 Fcitx TestFrontend 建置及 pypinyin 的環境，執行 tools/verify_article_matrix.py 生成固定按鍵並跑兩種鍵盤；完成後執行 tools/report_article_matrix.py 輸出全文、詞條與原生漢字對照。每案例僅一輪，共 12 次混輸與 4 次純中文原生控制。無 Tab、人工選字或強制原文，不操作實際瀏覽器。
