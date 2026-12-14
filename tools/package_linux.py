#!/usr/bin/env python3
# SPDX-License-Identifier: LGPL-2.1-or-later
"""Build one complete Linux archive directory; no separate grid download."""
import argparse
import hashlib
import importlib.util
import json
import os
from pathlib import Path
import shutil
import subprocess
import tempfile

REPO = Path(__file__).resolve().parents[1]
spec = importlib.util.spec_from_file_location('linux_bundle', REPO / 'tools/linux_bundle_installer.py')
installer = importlib.util.module_from_spec(spec)
spec.loader.exec_module(installer)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--engine-build', type=Path, required=True)
    parser.add_argument('--ui-build', type=Path, required=True)
    parser.add_argument('--output', type=Path, required=True)
    args = parser.parse_args()
    output = args.output.resolve()
    if output.exists():
        parser.error('Output already exists')
    output.parent.mkdir(parents=True, exist_ok=True)
    temporary = Path(tempfile.mkdtemp(prefix='.mixed-bundle-', dir=str(output.parent)))
    try:
        payload = temporary / 'package'
        subprocess.run(['cmake', '--install', str(args.engine_build.resolve())],
                       env=dict(os.environ, DESTDIR=str(payload)), check=True, capture_output=True)
        grid = temporary / '.grid'
        subprocess.run(['python3', str(REPO / 'experiments/grid-ui/make_package.py'),
                        '--engine-build', str(args.engine_build.resolve()), '--ui-build', str(args.ui_build.resolve()),
                        '--output', str(grid)], check=True, capture_output=True)
        metadata = json.loads((grid / 'manifest.json').read_text())
        for relative in installer.LEGACY_FILES:
            target = payload / relative
            target.parent.mkdir(parents=True, exist_ok=True)
            shutil.copy2(grid / relative, target)
        shutil.rmtree(grid)
        manifest = dict(schema=1, kind='mixed-chewing-linux-bundle',
                        engine_source=metadata['engine_source'], renderer_source=metadata['renderer_source'],
                        renderer_patch_sha256=metadata['renderer_patch_sha256'], requires=metadata['requires'], renderer_layout_sha256=metadata['renderer_layout_sha256'],
                        files={f: hashlib.sha256((payload / f).read_bytes()).hexdigest() for f in installer.FILES})
        (payload / 'manifest.json').write_text(json.dumps(manifest, indent=2) + '\n')
        for name in ('install.sh', 'uninstall.sh', 'install-grid.sh', 'restore-grid.sh', 'README.md', 'README.txt', 'CHANGELOG.md'):
            shutil.copy2(REPO / name, temporary / name)
        shutil.copy2(REPO / 'tools/linux_bundle_installer.py', temporary)
        shutil.copy2(REPO / 'experiments/grid-ui/grid_installer.py', temporary)
        shutil.copytree(REPO / 'docs', temporary / 'docs')
        shutil.copy2(REPO / 'AUTHORS', temporary / 'AUTHORS')
        shutil.copytree(REPO / 'experiments/grid-ui', temporary / 'experiments/grid-ui', ignore=shutil.ignore_patterns('__pycache__'))
        shutil.copytree(REPO / 'LICENSES', temporary / 'LICENSES')
        source = temporary / 'source'
        source.mkdir()
        for name in ('renderer-5.1.7.patch', 'mixedgridgeometry.h', 'build-renderer.sh', 'README.md'):
            shutil.copy2(REPO / 'experiments/grid-ui' / name, source / name)
        shutil.copy2(REPO / 'tools/build_fcitx_baseline.sh', source)
        (temporary / 'SOURCE.txt').write_text('Engine: https://github.com/shung1209/fcitx5-mixed-chewing/tree/' + metadata['engine_source'] + '\nRenderer: https://github.com/fcitx/fcitx5/tree/' + metadata['renderer_source'] + '\nFmt (header-only): https://github.com/fmtlib/fmt/tree/a33701196adfad74917046096bf5a2aa0ab0bb50\n')
        (temporary / 'SHA256SUMS.txt').write_text(''.join(hashlib.sha256(p.read_bytes()).hexdigest() + '  ' + str(p.relative_to(temporary)) + '\n' for p in sorted(temporary.rglob('*')) if p.is_file()))
        temporary.rename(output)
        print('Complete Linux bundle:', output)
    finally:
        if temporary.exists():
            shutil.rmtree(temporary)


if __name__ == '__main__':
    main()
