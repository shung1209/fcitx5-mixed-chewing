# SPDX-License-Identifier: LGPL-2.1-or-later
# Generated with AI assistance from Codex.
"""Assemble a separate x86 PIME module; never modifies an installed PIME."""
import argparse
from pathlib import Path
import shutil
import struct
import tempfile
import zipfile

ROOT = Path(__file__).resolve().parent


def require_x86(path):
    data = path.read_bytes()
    if len(data) < 64 or data[:2] != b'MZ':
        raise ValueError('Not a Windows PE file: ' + str(path))
    offset = struct.unpack_from('<I', data, 60)[0]
    if offset + 6 > len(data) or data[offset:offset + 4] != b'PE\0\0':
        raise ValueError('Invalid Windows PE header: ' + str(path))
    if struct.unpack_from('<H', data, offset + 4)[0] != 0x14c:
        raise ValueError('Expected an x86 (32-bit) DLL: ' + str(path))


def icon():
    # Original 32px blue tile and white M; uncompressed Windows ICO.
    pixels = bytearray()
    for y in reversed(range(32)):
        for x in range(32):
            white = 7 <= x <= 24 and 7 <= y <= 24 and (x in (7, 8, 23, 24) or abs(x - 15.5) == abs(y - 7))
            pixels.extend((255, 255, 255, 255) if white else (220, 110, 40, 255))
    bitmap = struct.pack('<IiiHHIIiiII', 40, 32, 64, 1, 32, 0, len(pixels), 0, 0, 0, 0) + pixels + bytes(128)
    return struct.pack('<HHH', 0, 1, 1) + struct.pack('<BBBBHHII', 32, 32, 0, 0, 1, 32, len(bitmap), 22) + bitmap


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--core', type=Path, required=True)
    parser.add_argument('--chewing', type=Path, required=True)
    parser.add_argument('--dict', type=Path, required=True)
    parser.add_argument('--dependency-license', type=Path, action='append', required=True)
    parser.add_argument('--output', type=Path, required=True)
    args = parser.parse_args()
    require_x86(args.core)
    require_x86(args.chewing)
    for name in ('word.dat', 'tsi.dat', 'symbols.dat', 'swkb.dat'):
        if not (args.dict / name).is_file():
            parser.error('Missing dictionary file: ' + name)
    for path in args.dependency_license:
        if not path.is_file():
            parser.error('Missing license: ' + str(path))
    with tempfile.TemporaryDirectory() as temporary:
        base = Path(temporary)
        module = base / 'input_methods' / 'mixed_chewing'
        shutil.copytree(ROOT / 'input_methods' / 'mixed_chewing', module,
                        ignore=shutil.ignore_patterns('__pycache__', '*.pyc'))
        native = module / 'native'
        native.mkdir()
        shutil.copy2(args.core, native / 'mixed_chewing_core.dll')
        # Keep the library's original name: the core import table refers to it.
        # chewing-msvc.dll is distinct from PIME's older chewing.dll.
        shutil.copy2(args.chewing, native / args.chewing.name)
        (native / 'dict').mkdir()
        for name in ('word.dat', 'tsi.dat', 'symbols.dat', 'swkb.dat', 'alt.dat', 'mini.dat'):
            if (args.dict / name).is_file():
                shutil.copy2(args.dict / name, native / 'dict' / name)
        (module / 'icon.ico').write_bytes(icon())
        licenses = base / 'licenses'
        licenses.mkdir()
        shutil.copy2(ROOT.parents[1] / 'LICENSES' / 'LGPL-2.1-or-later.txt', licenses)
        shutil.copy2(ROOT.parents[1] / 'data' / 'standard-dictionary' / 'Copyright', licenses / 'SCOWL-Copyright.txt')
        for i, path in enumerate(args.dependency_license):
            shutil.copy2(path, licenses / ('dependency-%d-%s' % (i, path.name)))
        shutil.copy2(ROOT / 'README.md', base / 'README.md')
        for name in ('Install-Preview.ps1', 'install_pime.py', 'TESTING.md'):
            shutil.copy2(ROOT / name, base / name)
        args.output.parent.mkdir(parents=True, exist_ok=True)
        with zipfile.ZipFile(args.output, 'w', zipfile.ZIP_DEFLATED) as archive:
            for path in sorted(base.rglob('*')):
                if path.is_file():
                    archive.write(path, path.relative_to(base))
    print(args.output)


if __name__ == '__main__':
    main()
