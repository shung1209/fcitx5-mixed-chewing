# Linux 5×5 候選試裝

5×5 已整合於 Linux 主分支，仍以實驗性顯示元件提供。需先安裝一般版混合酷音，以及 Fcitx 5.1.25 以上的相容 x86_64 環境。視窗位置、縮放與滑鼠互動仍需桌面實測。

Release 的 `grid-trial` 包已附 `grid-package`，解壓後可直接使用下方安裝步驟。只有從原始碼自行建置時，才需要先準備：

```bash
python3 experiments/grid-ui/make_package.py --engine-build /path/to/engine-build --ui-build /path/to/ui-build --output grid-package
python3 experiments/grid-ui/grid_installer.py check --bundle grid-package
```

原本的 `install.sh` 不會安裝這個實驗 UI。試裝與手動啟用：

```bash
sudo bash install-grid.sh
fcitx5 -rd --ui=mixedgridui
```

勾選混合酷音的實驗中英切段，↓ 開啟一般候選，Shift+↓ 切換 5×5，方向鍵移動、PageUp／PageDown 翻頁。此 UI 會取代本次 Fcitx 執行的面板顯示；未修改自動啟動設定。

只返回一般 UI：

```bash
fcitx5 -rd
```

還原試裝前的輸入法檔案：

```bash
sudo bash restore-grid.sh
fcitx5 -rd
```

若原本使用指定的 `--ui`，請改用原本 UI 名稱。備份保存在 `/var/lib/fcitx5-mixed-chewing-grid/`；安裝器不改動使用者設定、詞庫或原有 Classic UI。若其他更新工具改過受管理檔案，還原器會停止，避免覆蓋外部更新。

安裝／還原程式不會自行重啟輸入法。自動測試已驗證隔離目錄的備份、安裝失敗復原與還原；實際視窗位置、縮放、滑鼠操作仍待手動測試。
