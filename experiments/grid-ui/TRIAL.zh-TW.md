# Linux 一般與5×5候選整合包

v0.2.36起使用單一完整包，不再分一般版與grid-trial；公開v0.2.35的舊包仍依其隨附說明安裝。已發布v0.2.36需相容的x86_64、Fcitx 5.1.25以上環境。本開發分支的新建置已驗證5.1.7；這不會改變既有Release包。[相容性驗證](../../docs/fcitx-5.1.7-compatibility.zh-TW.md)。

完整包解壓後：

```bash
sudo bash install.sh
fcitx5 -rd --ui=mixedgridui
```

↓開一般候選、Shift+↓切換5×5，方向鍵移動、PageUp／PageDown翻頁、Enter確認。只使用一般UI可執行 `fcitx5 -rd`，不需要卸載或更換包。自動啟動設定不會被修改。

完整包自行建置：先建置引擎並啟用 `MIXED_CHEWING_GRID_UI_EXPERIMENT=ON`，再依[建置說明](README.md)建置顯示元件，最後：

```bash
python3 tools/package_linux.py --engine-build /path/to/engine-build --ui-build /path/to/ui-build --output /path/to/complete-bundle
```

`sudo bash uninstall.sh` 還原完整包首次安裝前的檔案，保留設定與詞庫。備份位於 `/var/lib/fcitx5-mixed-chewing-bundle/`。若之前使用舊grid-trial，舊備份目錄仍保留；完整包卸載後，可再用原本的還原器還原舊試裝。`install-grid.sh`、`restore-grid.sh`只是相容入口。

受管理檔案被外部修改時安裝器會停止覆寫。視窗位置、縮放與滑鼠互動仍需桌面實測；隔離安裝測試不代表已完成桌面驗收。
