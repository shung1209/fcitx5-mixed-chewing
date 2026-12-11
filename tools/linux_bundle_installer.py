#!/usr/bin/env python3
# SPDX-License-Identifier: LGPL-2.1-or-later
"""One transaction for the mixed engine, grid UI, descriptors, icon and licenses."""
import argparse
import importlib.util
import json
import os
from pathlib import Path
import subprocess

HERE = Path(__file__).resolve().parent
helper = HERE / 'grid_installer.py'
if not helper.is_file():
    helper = HERE.parent / 'experiments/grid-ui/grid_installer.py'
spec = importlib.util.spec_from_file_location('mixed_install_transaction', helper)
transaction = importlib.util.module_from_spec(spec)
spec.loader.exec_module(transaction)
LEGACY_FILES = transaction.FILES
LEGACY_STATE = transaction.STATE
STATE = 'var/lib/fcitx5-mixed-chewing-bundle'
FILES = LEGACY_FILES + (
    'usr/share/fcitx5/addon/mixedchewing.conf',
    'usr/share/fcitx5/inputmethod/mixed-chewing.conf',
    'usr/share/icons/hicolor/256x256/apps/fcitx-mixed-chewing.png',
    'usr/share/licenses/fcitx5-mixed-chewing/OFL-NotoCJK.txt',
    'usr/share/licenses/fcitx5-mixed-chewing/SCOWL-Copyright.txt',
    'usr/share/licenses/fcitx5-mixed-chewing/LGPL-2.1-or-later.txt',
)


def configure():
    transaction.FILES = FILES
    transaction.STATE = STATE


def preflight(root, bundle, check_legacy=True):
    manifest = json.loads((bundle / 'manifest.json').read_text())
    if manifest.get('kind') != 'mixed-chewing-linux-bundle':
        raise RuntimeError('請使用包含5×5的完整Linux安裝包。')
    # Verify ownership of a prior grid trial before migrating it. Keep its
    # backup directory untouched, so uninstall can restore the prior install.
    if check_legacy and (root / LEGACY_STATE).exists() and not (root / STATE).exists():
        transaction.FILES, transaction.STATE = LEGACY_FILES, LEGACY_STATE
        _, old = transaction.load_state(root)
        if old['phase'] != 'installed':
            raise RuntimeError('舊網格安裝尚未完成還原，請先使用原restore-grid.sh。')
        transaction.check_current(root, old)
    configure()
    transaction.validate_bundle(bundle)
    addon = (bundle / FILES[3]).read_text()
    method = (bundle / FILES[4]).read_text()
    if 'Library=libmixedchewing' not in addon or 'Addon=mixedchewing' not in method:
        raise RuntimeError('混合酷音註冊資料不完整。')
    if not (bundle / FILES[5]).read_bytes().startswith(b'\x89PNG\r\n\x1a\n'):
        raise RuntimeError('輸入法圖示不完整。')


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('action', choices=('install', 'restore', 'check'))
    parser.add_argument('--bundle', type=Path)
    parser.add_argument('--root', type=Path, default=Path('/'))
    args = parser.parse_args()
    root = args.root.resolve()
    if args.action != 'check' and root == Path('/') and os.geteuid() != 0:
        parser.error('請使用sudo；--root僅供隔離試裝。')
    try:
        if args.action == 'restore':
            configure()
            transaction.restore(root)
            print('已還原本次完整安裝前的檔案，設定與詞庫保留。')
        else:
            if args.bundle is None:
                parser.error('--bundle is required')
            bundle = args.bundle.resolve()
            preflight(root, bundle, check_legacy=args.action == 'install')
            if args.action == 'check':
                if root == Path('/'):
                    transaction.runtime_check(bundle)
                print('完整套件校驗通過。')
            else:
                changed = transaction.install(root, bundle, require_baseline=False)
                print('已安裝混合酷音及5×5候選顯示元件。' if changed else '相同版本已安裝，原始備份保留。')
                print('完成目前組字後，請以一般使用者執行：fcitx5 -rd --ui=mixedgridui')
                print('↓開一般候選，Shift+↓切換5×5；設定、詞庫與自動啟動均未修改。')
    except (OSError, ValueError, KeyError, RuntimeError, subprocess.SubprocessError) as error:
        parser.exit(1, '未完成操作：' + str(error) + '\n')


if __name__ == '__main__':
    main()
