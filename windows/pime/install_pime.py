# SPDX-License-Identifier: LGPL-2.1-or-later
# Generated with AI assistance from Codex.
"""Install the separate preview module using PIME's own 32-bit Python."""
import argparse
import ctypes
import importlib
import json
import os
from pathlib import Path
import shutil
import struct
import subprocess
import sys
import tempfile
import zipfile
import uuid

GUID = '{12F78C55-1A67-49AC-BF79-A346B1A824B7}'


def machine(path):
    with path.open('rb') as stream:
        if stream.read(2) != b'MZ':
            raise ValueError('Not a Windows DLL: ' + str(path))
        stream.seek(60)
        offset = struct.unpack('<I', stream.read(4))[0]
        stream.seek(offset)
        if stream.read(4) != b'PE\0\0':
            raise ValueError('Invalid Windows DLL: ' + str(path))
        return struct.unpack('<H', stream.read(2))[0]


def extract(archive, destination):
    destination.mkdir()
    with zipfile.ZipFile(archive) as source:
        total = 0
        for info in source.infolist():
            relative = Path(info.filename.replace('\\', '/'))
            target = (destination / relative).resolve()
            if destination.resolve() not in target.parents or relative.is_absolute() or ':' in info.filename:
                raise ValueError('Unsafe archive entry: ' + info.filename)
            total += info.file_size
            if total > 100 * 1024 * 1024:
                raise ValueError('Unexpectedly large preview archive')
        source.extractall(destination)
    return destination


def unpack(archive, temporary):
    root = extract(archive, temporary / 'outer')
    if not (root / 'input_methods' / 'mixed_chewing' / 'ime.json').is_file():
        # GitHub artifact ZIP wraps the actual preview ZIP once.
        nested = list(root.glob('mixed-chewing-pime-x86-preview.zip'))
        if len(nested) != 1:
            raise ValueError('Preview module not found in archive')
        root = extract(nested[0], temporary / 'inner')
    module = root / 'input_methods' / 'mixed_chewing'
    manifest = json.loads((module / 'ime.json').read_text(encoding='utf-8'))
    if manifest.get('guid', '').upper() != GUID or manifest.get('moduleName') != 'mixed_chewing_ime':
        raise ValueError('Unexpected input method identity')
    for name in ('native/mixed_chewing_core.dll', 'native/chewing-msvc.dll'):
        if machine(module / name) != 0x14c:
            raise ValueError('Preview requires x86 DLLs: ' + name)
    for name in ('mixed_chewing_ime.py', 'native.py', 'session.py', '__init__.py', 'icon.ico',
                 'native/dict/word.dat', 'native/dict/tsi.dat', 'native/dict/symbols.dat', 'native/dict/swkb.dat'):
        if not (module / name).is_file():
            raise ValueError('Missing preview file: ' + name)
    if not (root / 'licenses').is_dir():
        raise ValueError('Preview license files are missing')
    return root, module


def preflight(module, pime, temporary):
    # Import against the actual installed TextService, then test the bundled DLL.
    # Runs in a child so its DLL handles are released before copy/cleanup.
    code = '''import sys
from pathlib import Path
sys.path.insert(0, sys.argv[1])
sys.path.insert(0, sys.argv[2])
from mixed_chewing.mixed_chewing_ime import MixedChewingTextService
from mixed_chewing.native import Decoder
folder = Path(sys.argv[2]) / 'mixed_chewing'
for layout in ('hsu', 'default'):
    d = Decoder(str(folder/'native'/'mixed_chewing_core.dll'), str(folder/'native'/'dict'), str(Path(sys.argv[3])/('probe-'+layout)), layout)
    try:
        assert d.decode('desktop', 1, True)[0]['text'] == 'desktop'
    finally:
        d.close()
print('Installed PIME API and both decoder layouts: OK')
'''
    script = temporary / 'preflight.py'
    script.write_text(code, encoding='utf-8')
    subprocess.run([sys.executable, '-I', str(script), str(pime / 'python'), str(module.parent), str(temporary)],
                   check=True, timeout=30)


def registrations(pime):
    windows = Path(os.environ['WINDIR'])
    results = []
    for arch, expected in (('x86', 0x14c), ('x64', 0x8664)):
        dll = pime / arch / 'PIMETextService.dll'
        if dll.is_file():
            if machine(dll) != expected:
                raise ValueError('PIME text service architecture mismatch: ' + str(dll))
            registrar = windows / ('SysWOW64' if arch == 'x86' else 'Sysnative') / 'regsvr32.exe'
            if not registrar.is_file():
                raise ValueError('Cannot locate matching regsvr32: ' + str(registrar))
            results.append((registrar, dll))
    if not results:
        raise ValueError('Cannot locate PIME x86/x64 text services; installation layout needs inspection')
    return results


def install_module(module, licenses, target, backup_root, upgrade=False):
    """Stage a full module, retain upgrades outside PIME's discovery folder."""
    existing = target.exists()
    if target.is_symlink():
        raise ValueError('Refusing to replace a linked module folder')
    if existing:
        if not upgrade:
            raise ValueError('mixed_chewing already exists; use the upgrade installer')
        old = json.loads((target / 'ime.json').read_text(encoding='utf-8-sig'))
        if old.get('guid', '').upper() != GUID:
            raise ValueError('Existing module has an unexpected identity; nothing replaced')
    backup = None
    with tempfile.TemporaryDirectory(prefix='.mixed-chewing-stage-', dir=str(target.parent)) as directory:
        staged = Path(directory) / 'module'
        shutil.copytree(module, staged)
        shutil.copytree(licenses, staged / 'licenses')
        if existing:
            backup_root.mkdir(parents=True, exist_ok=True)
            backup = backup_root / uuid.uuid4().hex
            # Windows rejects this if an active process prevents moving it.
            # In that case the current installation remains intact.
            target.rename(backup)
        try:
            staged.rename(target)
        except Exception:
            if backup:
                backup.rename(target)
            raise
    return backup


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--archive', type=Path, required=True)
    parser.add_argument('--pime-root', type=Path, default=Path(sys.executable).resolve().parents[2])
    parser.add_argument('--check-only', action='store_true')
    parser.add_argument('--upgrade', action='store_true')
    args = parser.parse_args()
    if os.name != 'nt' or struct.calcsize('P') != 4:
        parser.error('Run with the installed PIME 32-bit Python on Windows')
    pime = args.pime_root.resolve()
    if not (pime / 'python' / 'textService.py').is_file():
        parser.error('Invalid PIME installation folder')
    target = pime / 'python' / 'input_methods' / 'mixed_chewing'
    if not args.check_only and target.exists() and not args.upgrade:
        parser.error('mixed_chewing already exists. This first-install script does not overwrite an existing module')
    commands = registrations(pime)
    with tempfile.TemporaryDirectory(prefix='mixed-chewing-install-') as directory:
        temporary = Path(directory)
        root, module = unpack(args.archive.resolve(), temporary)
        preflight(module, pime, temporary)
        print('Preflight passed. Original chewing module is unchanged.', flush=True)
        if args.check_only:
            return
        if not ctypes.windll.shell32.IsUserAnAdmin():
            parser.error('Run PowerShell as Administrator to install into Program Files and register the new profile')
        # Copy only our new folder. Never call DllUnregisterServer: it removes
        # all PIME profiles, including the original input method.
        backup = install_module(module, root / 'licenses', target,
                                pime / 'MixedChewingBackups', args.upgrade)
        if backup:
            print('Previous mixed-chewing module retained at: ' + str(backup), flush=True)
        for registrar, dll in commands:
            result = subprocess.run([str(registrar), '/s', str(dll)], timeout=30)
            if result.returncode:
                raise RuntimeError('PIME registration failed (%d). New module retained at %s; original module unchanged.' % (result.returncode, target))
        print('Installed Mixed Chewing preview. Save work, sign out of Windows and sign in again.')
        print('Then use Win+Space to select the new PIME mixed-chewing preview.')


if __name__ == '__main__':
    main()
