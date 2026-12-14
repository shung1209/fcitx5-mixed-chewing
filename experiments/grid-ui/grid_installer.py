#!/usr/bin/env python3
# SPDX-License-Identifier: LGPL-2.1-or-later
"""Install only the grid experiment's three files; never activate an IME."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import platform
import re
import shutil
import stat
import subprocess
import tempfile

FILES = (
    'usr/lib/fcitx5/libmixedchewing.so',
    'usr/lib/fcitx5/libmixedgridui.so',
    'usr/share/fcitx5/addon/mixedgridui.conf',
)
STATE = 'var/lib/fcitx5-mixed-chewing-grid'


def digest(path):
    if path.is_symlink():
        return hashlib.sha256(('symlink:' + os.readlink(path)).encode()).hexdigest()
    return hashlib.sha256(path.read_bytes()).hexdigest()


def target(root, relative):
    path = root / relative
    try:
        path.parent.resolve().relative_to(root)
    except ValueError:
        raise RuntimeError('Target parent escapes the installation root: ' + relative)
    return path


def atomic_bytes(path, data, mode):
    path.parent.mkdir(parents=True, exist_ok=True)
    temporary = None
    try:
        fd, temporary = tempfile.mkstemp(prefix='.' + path.name + '.', dir=str(path.parent))
        with os.fdopen(fd, 'wb') as stream:
            stream.write(data)
            stream.flush()
            os.fsync(stream.fileno())
        os.chmod(temporary, mode)
        os.replace(temporary, path)
    finally:
        if temporary and os.path.lexists(temporary):
            os.unlink(temporary)


def save_state(folder, state):
    atomic_bytes(folder / 'state.json', json.dumps(state, ensure_ascii=False).encode(), 0o600)


def load_state(root):
    folder = target(root, STATE)
    if folder.is_symlink():
        raise RuntimeError('Backup directory must not be a symlink')
    path = folder / 'state.json'
    state = json.loads(path.read_text())
    if not isinstance(state, dict) or state.get('schema') != 1 or set(state.get('files', {})) != set(FILES):
        raise RuntimeError('Unrecognized backup state; existing backups were left intact')
    if state.get('phase') not in ('installed', 'installing', 'restoring') or set(state.get('installed', {})) != set(FILES):
        raise RuntimeError('Invalid installation state')
    for relative in FILES:
        if not isinstance(state['installed'][relative], str) or not re.fullmatch('[0-9a-f]{64}', state['installed'][relative]):
            raise RuntimeError('Invalid installed-file checksum')
        item = state['files'][relative]
        if not isinstance(item.get('exists'), bool):
            raise RuntimeError('Invalid original-file metadata')
        if item['exists']:
            if item.get('kind') not in ('file', 'symlink') or not isinstance(item.get('sha256'), str) or not re.fullmatch('[0-9a-f]{64}', item['sha256']):
                raise RuntimeError('Invalid original-file checksum')
            if not all(isinstance(item.get(key), int) and item[key] >= 0 for key in ('mode', 'uid', 'gid')) or item['mode'] > 0o7777:
                raise RuntimeError('Invalid original-file permissions')
            if item['kind'] == 'symlink' and (not isinstance(item.get('link'), str) or '\0' in item['link']):
                raise RuntimeError('Invalid original symlink')
    return folder, state


def validate_bundle(bundle):
    manifest = json.loads((bundle / 'manifest.json').read_text())
    if not isinstance(manifest, dict) or manifest.get('schema') != 1 or set(manifest.get('files', {})) != set(FILES):
        raise RuntimeError('Invalid grid bundle manifest')
    for relative in FILES:
        path = bundle / relative
        expected = manifest['files'][relative]
        if path.is_symlink() or not path.is_file() or not isinstance(expected, str) or not re.fullmatch('[0-9a-f]{64}', expected):
            raise RuntimeError('Invalid package file: ' + relative)
        if digest(path) != expected:
            raise RuntimeError('Package checksum mismatch: ' + relative)
        if relative.endswith('.so'):
            header = path.read_bytes()[:20]
            if len(header) < 20 or header[:6] != b'\x7fELF\x02\x01' or int.from_bytes(header[16:18], 'little') != 3 or int.from_bytes(header[18:20], 'little') != 62:
                raise RuntimeError('Expected an x86_64 ELF shared library: ' + relative)
    config = (bundle / FILES[2]).read_text()
    if 'Library=libmixedgridui' not in config or 'Category=UI' not in config:
        raise RuntimeError('Unexpected UI addon descriptor')
    return manifest


def runtime_check(bundle):
    if platform.machine().lower() not in ('x86_64', 'amd64'):
        raise RuntimeError('This local experiment package is for x86_64 only')
    minimum = (5, 1, 7)
    manifest = bundle / 'manifest.json'
    if manifest.is_file():
        requirement = json.loads(manifest.read_text()).get('requires', {}).get('fcitx5')
        if requirement is not None:
            declared = re.fullmatch(r'>=(\d+)\.(\d+)\.(\d+)', requirement)
            if not declared:
                raise RuntimeError('Invalid Fcitx runtime requirement in manifest')
            minimum = max(minimum, tuple(map(int, declared.groups())))
    result = subprocess.run(['fcitx5', '--version'], capture_output=True, text=True, check=True)
    match = re.search(r'(\d+)\.(\d+)\.(\d+)', result.stdout + result.stderr)
    if not match or tuple(map(int, match.groups())) < minimum:
        raise RuntimeError('This package requires Fcitx ' + '.'.join(map(str, minimum)) + ' or newer')
    env = {key: value for key, value in os.environ.items() if not key.startswith('LD_')}
    for relative in FILES[:2]:
        result = subprocess.run(['ldd', '-r', str(bundle / relative)], capture_output=True, text=True, env=env)
        output = result.stdout + result.stderr
        if result.returncode or 'not found' in output or 'undefined symbol' in output:
            raise RuntimeError('Unresolved library dependencies for ' + relative + '\n' + output)


def check_current(root, state):
    # Check every file before changing any: do not overwrite another updater.
    for relative in FILES:
        path = target(root, relative)
        original = state['files'][relative]
        valid = {state['installed'][relative]}
        if state['phase'] != 'installed' and relative in state.get('previous', {}):
            valid.add(state['previous'][relative])
        if original['exists']:
            valid.add(original['sha256'])
        if os.path.lexists(path):
            if not (path.is_file() or path.is_symlink()) or digest(path) not in valid:
                raise RuntimeError('File changed outside this installer; left intact: ' + str(path))
        elif state['phase'] == 'installed':
            raise RuntimeError('Installed file was removed outside this installer: ' + str(path))


def restore(root):
    folder, state = load_state(root)
    check_current(root, state)
    # Validate every backup before touching any installed file.
    for index, relative in enumerate(FILES):
        item = state['files'][relative]
        if item['exists'] and item['kind'] == 'file' and digest(folder / 'original' / str(index)) != item['sha256']:
            raise RuntimeError('Backup checksum mismatch: ' + relative)
    state['phase'] = 'restoring'
    save_state(folder, state)
    for index, relative in enumerate(FILES):
        path = target(root, relative)
        item = state['files'][relative]
        if not item['exists']:
            if os.path.lexists(path):
                path.unlink()
        elif item['kind'] == 'symlink':
            temporary = path.with_name(path.name + '.grid-restore-link')
            if os.path.lexists(temporary):
                raise RuntimeError('Restore temporary path already exists: ' + str(temporary))
            os.symlink(item['link'], temporary)
            os.replace(temporary, path)
        else:
            original = folder / 'original' / str(index)
            if digest(original) != item['sha256']:
                raise RuntimeError('Backup checksum mismatch: ' + relative)
            atomic_bytes(path, original.read_bytes(), item['mode'])
        if item['exists'] and os.geteuid() == 0:
            os.chown(path, item['uid'], item['gid'], follow_symlinks=False)
    shutil.rmtree(folder)


def install(root, bundle, require_baseline=True):
    manifest = validate_bundle(bundle)
    if root == Path('/'):
        runtime_check(bundle)
    baseline = target(root, FILES[0])
    if require_baseline and not baseline.is_file():
        raise RuntimeError('請先安裝可正常使用的一般版混合酷音，再試裝網格版。')
    folder = target(root, STATE)
    if folder.is_symlink():
        raise RuntimeError('Backup directory must not be a symlink')
    if folder.exists():
        folder, state = load_state(root)
        if state['phase'] != 'installed':
            raise RuntimeError('An interrupted operation exists; run restore-grid.sh first')
        check_current(root, state)
        if state['installed'] == manifest['files']:
            return False
    else:
        # Collect original metadata before creating state or modifying files.
        entries = {}
        for relative in FILES:
            path = target(root, relative)
            exists = os.path.lexists(path)
            item = {'exists': exists}
            if exists:
                info = path.lstat()
                if not (stat.S_ISREG(info.st_mode) or stat.S_ISLNK(info.st_mode)):
                    raise RuntimeError('Expected a regular file or symlink: ' + str(path))
                item.update(kind='symlink' if path.is_symlink() else 'file', mode=stat.S_IMODE(info.st_mode),
                            uid=info.st_uid, gid=info.st_gid, sha256=digest(path))
                if path.is_symlink():
                    item['link'] = os.readlink(path)
            entries[relative] = item
        folder.mkdir(parents=True, mode=0o700)
        (folder / 'original').mkdir(mode=0o700)
        try:
            for index, relative in enumerate(FILES):
                item = entries[relative]
                if item['exists'] and item['kind'] == 'file':
                    atomic_bytes(folder / 'original' / str(index), target(root, relative).read_bytes(), item['mode'])
            state = {'schema': 1, 'phase': 'installing', 'files': entries, 'installed': manifest['files']}
            save_state(folder, state)
        except Exception:
            shutil.rmtree(folder)
            raise
    # Save the new hashes before copying, so interruption can be restored.
    state['phase'] = 'installing'
    state['previous'] = state['installed']
    state['installed'] = manifest['files']
    save_state(folder, state)
    try:
        for relative in FILES:
            atomic_bytes(target(root, relative), (bundle / relative).read_bytes(), 0o755 if relative.endswith('.so') else 0o644)
        state['phase'] = 'installed'
        state.pop('previous', None)
        save_state(folder, state)
    except Exception:
        restore(root)
        raise
    return True


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('action', choices=('install', 'restore', 'check'))
    parser.add_argument('--bundle', type=Path)
    parser.add_argument('--root', type=Path, default=Path('/'), help='Private staging root for tests; defaults to real system')
    args = parser.parse_args()
    root = args.root.resolve()
    if args.action != 'check' and root == Path('/') and os.geteuid() != 0:
        parser.error('請以 sudo 執行安裝／還原；DESTDIR 只供暫存測試使用。')
    try:
        if args.action == 'restore':
            restore(root)
            print('已還原試裝前的檔案，設定與詞庫未修改。請另行以一般使用者重啟 Fcitx。')
        else:
            if args.bundle is None:
                parser.error('--bundle is required')
            bundle = args.bundle.resolve()
            if args.action == 'check':
                validate_bundle(bundle)
                runtime_check(bundle)
                print('套件校驗與本機相依函式庫檢查通過。')
            else:
                changed = install(root, bundle)
                print('已安裝網格實驗模組。' if changed else '相同網格實驗模組已安裝，原始備份未覆寫。')
                print('未啟用或重啟 Fcitx；原有 UI 設定、原版酷音與詞庫均未修改。')
    except (OSError, ValueError, KeyError, RuntimeError, subprocess.SubprocessError) as error:
        parser.exit(1, '未完成操作：' + str(error) + '\n')


if __name__ == '__main__':
    main()
