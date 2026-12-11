#!/usr/bin/env python3
# SPDX-License-Identifier: LGPL-2.1-or-later
import hashlib
import importlib.util
import json
import os
from pathlib import Path
import tempfile
import unittest
from unittest.mock import patch

ROOT = Path(__file__).resolve().parents[1]
spec = importlib.util.spec_from_file_location('bundle_installer', ROOT / 'tools/linux_bundle_installer.py')
m = importlib.util.module_from_spec(spec); spec.loader.exec_module(m)
legacy_spec = importlib.util.spec_from_file_location('legacy_grid', ROOT / 'experiments/grid-ui/grid_installer.py')
legacy = importlib.util.module_from_spec(legacy_spec); legacy_spec.loader.exec_module(legacy)


def elf(text):
    data = bytearray(64); data[:6] = b'\x7fELF\x02\x01'; data[16:18] = (3).to_bytes(2, 'little'); data[18:20] = (62).to_bytes(2, 'little')
    return bytes(data) + text.encode()


class BundleTests(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory(); self.base = Path(self.temp.name)
        self.root = self.base / 'system'; self.root.mkdir()
        self.bundle = self.base / 'bundle'; self.bundle.mkdir()
        self.settings = self.root / 'home/user/.config/fcitx5/conf/mixed-chewing.conf'
        self.settings.parent.mkdir(parents=True); self.settings.write_bytes(b'keep settings and dictionary')
        self.make_bundle('one')

    def tearDown(self):
        self.temp.cleanup()

    def make_bundle(self, version):
        for f in m.FILES:
            p = self.bundle / f; p.parent.mkdir(parents=True, exist_ok=True)
            if f.endswith('.so'): p.write_bytes(elf(f + version))
            elif f == m.FILES[2]: p.write_text('[Addon]\nCategory=UI\nLibrary=libmixedgridui\n')
            elif f == m.FILES[3]: p.write_text('[Addon]\nLibrary=libmixedchewing\n')
            elif f == m.FILES[4]: p.write_text('[InputMethod]\nAddon=mixedchewing\n')
            elif f.endswith('.png'): p.write_bytes(b'\x89PNG\r\n\x1a\n' + version.encode())
            else: p.write_text('license ' + version)
        (self.bundle / 'manifest.json').write_text(json.dumps(dict(schema=1,kind='mixed-chewing-linux-bundle',files={f: hashlib.sha256((self.bundle/f).read_bytes()).hexdigest() for f in m.FILES})))

    def install(self):
        m.preflight(self.root, self.bundle)
        return m.transaction.install(self.root, self.bundle, require_baseline=False)

    def restore(self):
        m.configure(); m.transaction.restore(self.root)
        self.assertEqual(self.settings.read_bytes(), b'keep settings and dictionary')

    def test_fresh_install_is_complete_and_restore_removes_only_owned_files(self):
        self.assertTrue(self.install())
        for f in m.FILES: self.assertEqual((self.root/f).read_bytes(), (self.bundle/f).read_bytes())
        self.restore()
        self.assertTrue(all(not (self.root/f).exists() for f in m.FILES))

    def test_update_general_install_and_repeat_preserve_baseline(self):
        old = self.root / m.FILES[0]; old.parent.mkdir(parents=True); old.write_bytes(b'old normal engine'); old.chmod(0o640)
        self.install(); self.assertFalse(self.install()); self.make_bundle('two'); self.install()
        self.restore(); self.assertEqual(old.read_bytes(), b'old normal engine'); self.assertEqual(old.stat().st_mode & 0o777, 0o640)

    def test_legacy_grid_upgrade_and_restore_keep_its_backup_valid(self):
        old = self.root / m.FILES[0]; old.parent.mkdir(parents=True); old.write_bytes(b'old normal')
        grid = self.base / 'grid'; grid.mkdir()
        hashes = {}
        for f in legacy.FILES:
            p=grid/f; p.parent.mkdir(parents=True, exist_ok=True); p.write_bytes((self.bundle/f).read_bytes()); hashes[f]=legacy.digest(p)
        (grid/'manifest.json').write_text(json.dumps(dict(schema=1,files=hashes)))
        legacy.install(self.root, grid)
        backup = (self.root/legacy.STATE/'state.json').read_bytes()
        self.make_bundle('new'); self.install(); self.restore()
        self.assertEqual((self.root/legacy.STATE/'state.json').read_bytes(), backup)
        _, state = legacy.load_state(self.root); legacy.check_current(self.root, state)
        legacy.restore(self.root); self.assertEqual(old.read_bytes(), b'old normal')

    def test_corrupt_payload_does_not_create_registration_or_engine(self):
        (self.bundle/m.FILES[-1]).write_text('corrupt')
        with self.assertRaises(RuntimeError): self.install()
        self.assertTrue(all(not (self.root/f).exists() for f in m.FILES))

    def test_external_change_is_not_overwritten(self):
        self.install(); p=self.root/m.FILES[1]; p.write_bytes(b'external update')
        self.make_bundle('two')
        with self.assertRaises(RuntimeError): self.install()
        self.assertEqual(p.read_bytes(), b'external update')

    def test_partial_failure_restores_original_and_preserves_user_data(self):
        old=self.root/m.FILES[0]; old.parent.mkdir(parents=True); old.write_bytes(b'original')
        m.preflight(self.root,self.bundle); writer=m.transaction.atomic_bytes
        def fail(path,data,mode):
            if path == self.root/m.FILES[4] and data.startswith(b'[InputMethod]'): raise OSError('simulated disk failure')
            return writer(path,data,mode)
        with patch.object(m.transaction,'atomic_bytes',side_effect=fail):
            with self.assertRaises(OSError):m.transaction.install(self.root,self.bundle,require_baseline=False)
        self.assertEqual(old.read_bytes(),b'original')
        self.assertEqual(self.settings.read_bytes(),b'keep settings and dictionary')
        self.assertFalse((self.root/m.STATE).exists())


if __name__=='__main__': unittest.main()
