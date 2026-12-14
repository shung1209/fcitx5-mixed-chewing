# SPDX-License-Identifier: LGPL-2.1-or-later
import importlib.util
import json
import os
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest
from unittest.mock import patch

HERE = Path(__file__).resolve().parent
REPO = HERE.parents[1]
spec = importlib.util.spec_from_file_location('grid_installer', HERE / 'grid_installer.py')
installer = importlib.util.module_from_spec(spec)
spec.loader.exec_module(installer)


def fake_library(text):
    header = bytearray(64)
    header[:6] = b'\x7fELF\x02\x01'
    header[16:18] = (3).to_bytes(2, 'little')
    header[18:20] = (62).to_bytes(2, 'little')
    return bytes(header) + text.encode()


class InstallerTests(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory()
        self.base = Path(self.temp.name)
        self.root = self.base / 'system'
        self.root.mkdir()
        self.bundle = self.base / 'bundle'
        self.bundle.mkdir()
        self.original = installer.target(self.root, installer.FILES[0])
        self.original.parent.mkdir(parents=True)
        self.original.write_bytes(b'working stable engine')
        self.original.chmod(0o640)
        self.classic = self.root / 'usr/lib/fcitx5/libclassicui.so'
        self.classic.write_bytes(b'original UI')
        self.user = self.root / 'home/acs/.config/fcitx5/conf/mixed-chewing.conf'
        self.user.parent.mkdir(parents=True)
        self.user.write_bytes(b'private settings and dictionaries')
        self.make_package('first')

    def tearDown(self):
        self.temp.cleanup()

    def make_package(self, version):
        files = {}
        for relative in installer.FILES:
            path = self.bundle / relative
            path.parent.mkdir(parents=True, exist_ok=True)
            if relative.endswith('.so'):
                path.write_bytes(fake_library(relative + version))
            else:
                path.write_text('[Addon]\nCategory=UI\nLibrary=libmixedgridui\nVersion=5.1.25\n')
            files[relative] = installer.digest(path)
        (self.bundle / 'manifest.json').write_text(json.dumps({'schema': 1, 'files': files}))

    def assert_restored(self):
        self.assertEqual(self.original.read_bytes(), b'working stable engine')
        self.assertEqual(self.original.stat().st_mode & 0o777, 0o640)
        self.assertEqual(self.classic.read_bytes(), b'original UI')
        self.assertEqual(self.user.read_bytes(), b'private settings and dictionaries')
        self.assertFalse((self.root / installer.FILES[1]).exists())
        self.assertFalse((self.root / installer.FILES[2]).exists())
        self.assertFalse((self.root / installer.STATE).exists())

    def test_install_and_restore_preserve_original_files_and_settings(self):
        self.assertTrue(installer.install(self.root, self.bundle))
        folder, state = installer.load_state(self.root)
        self.assertEqual(state['phase'], 'installed')
        self.assertEqual((folder / 'original/0').read_bytes(), b'working stable engine')
        installer.restore(self.root)
        self.assert_restored()

    def test_repeat_install_and_upgrade_keep_the_original_backup(self):
        installer.install(self.root, self.bundle)
        self.assertFalse(installer.install(self.root, self.bundle))
        self.make_package('upgrade')
        self.assertTrue(installer.install(self.root, self.bundle))
        self.assertIn(b'upgrade', self.original.read_bytes())
        installer.restore(self.root)
        self.assert_restored()

    def fail_during_copy(self, exception):
        original_writer = installer.atomic_bytes
        copied = []
        def write(path, data, mode):
            if path == self.root / installer.FILES[1]:
                raise exception
            if path == self.original:
                copied.append(True)
            return original_writer(path, data, mode)
        with patch.object(installer, 'atomic_bytes', side_effect=write):
            with self.assertRaises(type(exception)):
                installer.install(self.root, self.bundle)
        self.assertTrue(copied)

    def test_failed_copy_rolls_back_an_initial_install(self):
        self.fail_during_copy(OSError('simulated write failure'))
        self.assert_restored()

    def test_failed_upgrade_also_restores_the_stable_original(self):
        installer.install(self.root, self.bundle)
        self.make_package('second')
        self.fail_during_copy(OSError('simulated update failure'))
        self.assert_restored()

    def test_interrupted_install_can_be_restored_on_next_run(self):
        self.fail_during_copy(KeyboardInterrupt())
        self.assertTrue((self.root / installer.STATE / 'state.json').exists())
        installer.restore(self.root)
        self.assert_restored()

    def test_corrupt_payload_does_not_touch_the_system(self):
        (self.bundle / installer.FILES[0]).write_bytes(b'corrupt')
        with self.assertRaisesRegex(RuntimeError, 'checksum'):
            installer.install(self.root, self.bundle)
        self.assert_restored()

    def test_external_update_is_not_overwritten_by_restore(self):
        installer.install(self.root, self.bundle)
        self.original.write_bytes(b'new independent update')
        with self.assertRaisesRegex(RuntimeError, 'outside this installer'):
            installer.restore(self.root)
        self.assertEqual(self.original.read_bytes(), b'new independent update')
        self.original.write_bytes((self.bundle / installer.FILES[0]).read_bytes())
        installer.restore(self.root)
        self.assert_restored()

    def test_original_ui_symlink_is_restored_without_modifying_its_target(self):
        ui = self.root / installer.FILES[1]
        shared = self.root / 'shared-ui.so'
        shared.write_bytes(b'previous custom UI')
        ui.symlink_to(shared)
        installer.install(self.root, self.bundle)
        self.assertFalse(ui.is_symlink())
        installer.restore(self.root)
        self.assertTrue(ui.is_symlink())
        self.assertEqual(shared.read_bytes(), b'previous custom UI')
        self.assertEqual(self.original.read_bytes(), b'working stable engine')

    def test_invalid_backups_are_rejected_before_any_restore(self):
        installer.install(self.root, self.bundle)
        folder, _ = installer.load_state(self.root)
        (folder / 'original/0').write_bytes(b'broken backup')
        with self.assertRaisesRegex(RuntimeError, 'Backup checksum'):
            installer.restore(self.root)
        self.assertEqual(self.original.read_bytes(), (self.bundle / installer.FILES[0]).read_bytes())

    def test_existing_working_install_is_required(self):
        self.original.unlink()
        with self.assertRaises(RuntimeError):
            installer.install(self.root, self.bundle)
        self.assertFalse((self.root / installer.STATE).exists())

    def test_wrappers_install_and_restore_only_below_destdir(self):
        for name in ('install-grid.sh', 'restore-grid.sh'):
            shutil.copy2(REPO / name, self.base / name)
        shutil.copy2(HERE / 'grid_installer.py', self.base / 'grid_installer.py')
        shutil.copytree(self.bundle, self.base / 'grid-package')
        env = dict(os.environ, DESTDIR=str(self.root))
        for name in ('install-grid.sh', 'restore-grid.sh'):
            subprocess.run(['bash', str(self.base / name)], env=env, check=True, capture_output=True)
        self.assert_restored()


class RuntimeCompatibilityTests(unittest.TestCase):
    def test_supported_fcitx_versions_and_library_resolution(self):
        for version in ('5.1.7', '5.1.25'):
            with self.subTest(version=version), patch.object(installer.platform, 'machine', return_value='x86_64'), patch.object(installer.subprocess, 'run') as run:
                run.side_effect = [subprocess.CompletedProcess([], 0, 'fcitx5 version ' + version, ''),
                                   subprocess.CompletedProcess([], 0, 'all dependencies resolved', ''),
                                   subprocess.CompletedProcess([], 0, 'all dependencies resolved', '')]
                installer.runtime_check(Path('/unused-test-payload'))
                self.assertEqual(run.call_count, 3)

    def test_older_core_is_rejected_before_touching_files(self):
        with patch.object(installer.platform, 'machine', return_value='x86_64'), patch.object(installer.subprocess, 'run', return_value=subprocess.CompletedProcess([], 0, '5.1.6', '')) as run:
            with self.assertRaisesRegex(RuntimeError, '5.1.7'):
                installer.runtime_check(Path('/unused-test-payload'))
            self.assertEqual(run.call_count, 1)

    def test_original_release_keeps_its_higher_requirement(self):
        with tempfile.TemporaryDirectory() as directory:
            bundle = Path(directory)
            (bundle / 'manifest.json').write_text(json.dumps({'requires': {'fcitx5': '>=5.1.25'}}))
            with patch.object(installer.platform, 'machine', return_value='x86_64'), patch.object(installer.subprocess, 'run', return_value=subprocess.CompletedProcess([], 0, '5.1.7', '')):
                with self.assertRaisesRegex(RuntimeError, '5.1.25'):
                    installer.runtime_check(bundle)

    def test_version_alone_cannot_bypass_missing_abi(self):
        with patch.object(installer.platform, 'machine', return_value='x86_64'), patch.object(installer.subprocess, 'run') as run:
            run.side_effect = [subprocess.CompletedProcess([], 0, '5.1.7', ''),
                               subprocess.CompletedProcess([], 0, 'undefined symbol: missing_newer_api', '')]
            with self.assertRaisesRegex(RuntimeError, 'Unresolved library dependencies'):
                installer.runtime_check(Path('/unused-test-payload'))


if __name__ == '__main__':
    unittest.main()
