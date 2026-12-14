#!/usr/bin/env python3
# SPDX-License-Identifier: LGPL-2.1-or-later
"""Stage a local grid trial bundle. Never writes to the running Fcitx install."""
import argparse
import json
import os
import re
from pathlib import Path
import shutil
import subprocess
import tempfile
import uuid
from grid_installer import FILES, digest, runtime_check, validate_bundle


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--engine-build', type=Path, required=True)
    parser.add_argument('--ui-build', type=Path, required=True)
    parser.add_argument('--output', type=Path, required=True)
    args = parser.parse_args()
    repo = Path(__file__).resolve().parents[2]
    engine, ui, output = args.engine_build.resolve(), args.ui_build.resolve(), args.output.resolve()
    cache = (engine / 'CMakeCache.txt').read_text()
    if 'MIXED_CHEWING_GRID_UI_EXPERIMENT:BOOL=ON' not in cache:
        parser.error('Engine build must explicitly enable MIXED_CHEWING_GRID_UI_EXPERIMENT')
    engine_descriptor = (engine / 'src/mixedchewing.conf').read_text()
    engine_min = re.search(r'^0=core:(\d+)\.(\d+)\.(\d+)$', engine_descriptor, re.MULTILINE)
    if not engine_min:
        parser.error('Missing engine build SDK version')
    minimum = max((5, 1, 7), tuple(map(int, engine_min.groups())))
    ui_cache = (ui / 'CMakeCache.txt').read_text()
    if 'CMAKE_PROJECT_VERSION:STATIC=5.1.7' not in ui_cache:
        parser.error('Renderer must use the pinned Fcitx 5.1.7 source; use a fresh renderer build directory')
    output.parent.mkdir(parents=True, exist_ok=True)
    temporary = Path(tempfile.mkdtemp(prefix='.grid-package-', dir=str(output.parent)))
    previous = None
    try:
        with tempfile.TemporaryDirectory(prefix='grid-ui-install-') as stage_name:
            stage = Path(stage_name)
            env = dict(os.environ, DESTDIR=str(stage))
            subprocess.run(['cmake', '--install', str(ui / 'src/ui/classic'), '--component', 'Unspecified'], env=env, check=True, capture_output=True)
            inputs = (
                engine / 'src/libmixedchewing.so',
                stage / 'usr/lib/fcitx5/libmixedgridui.so',
                ui / 'src/ui/classic/mixedgridui.conf',
            )
            for relative, source in zip(FILES, inputs):
                target = temporary / relative
                target.parent.mkdir(parents=True, exist_ok=True)
                shutil.copy2(source, target)
        for relative in FILES[:2]:
            result = subprocess.run(['readelf', '-d', str(temporary / relative)], capture_output=True, text=True, check=True)
            if '(RUNPATH)' in result.stdout or '(RPATH)' in result.stdout:
                raise RuntimeError('Package must not depend on development RPATH: ' + relative)
        revision = os.environ.get('GITHUB_SHA') or subprocess.check_output(
            ['git', '-C', str(repo), 'rev-parse', 'HEAD'], text=True).strip()
        if not re.fullmatch('[0-9a-f]{40}', revision):
            raise RuntimeError('Source revision must be a full Git commit SHA')
        manifest = {
            'schema': 1,
            'name': 'mixed-chewing-linux-grid-trial',
            'engine_source': revision,
            'renderer_source': '8274ece8224c78d338b5773f8a035b2b8eeb80a3',
            'renderer_layout_sha256': digest(repo / 'experiments/grid-ui/mixedgridgeometry.h'),
            'renderer_patch_sha256': digest(repo / 'experiments/grid-ui/renderer-5.1.7.patch'),
            'requires': {'architecture': 'x86_64', 'fcitx5': '>=' + '.'.join(map(str, minimum))},
            'files': {relative: digest(temporary / relative) for relative in FILES},
        }
        (temporary / 'manifest.json').write_text(json.dumps(manifest, ensure_ascii=False, indent=2) + '\n')
        validate_bundle(temporary)
        runtime_check(temporary)
        if output.exists():
            # Replace only a previous, untouched, generated package directory.
            validate_bundle(output)
            actual = {str(path.relative_to(output)) for path in output.rglob('*') if path.is_file()}
            if actual != set(FILES) | {'manifest.json'}:
                raise RuntimeError('Output has extra files; refusing to replace it')
            previous = output.with_name(output.name + '.previous-' + uuid.uuid4().hex)
            output.rename(previous)
        temporary.rename(output)
        if previous:
            shutil.rmtree(previous)
        print('Local trial payload ready: ' + str(output))
    except Exception:
        if previous and previous.exists() and not output.exists():
            previous.rename(output)
        raise
    finally:
        if temporary.exists():
            shutil.rmtree(temporary)


if __name__ == '__main__':
    main()
