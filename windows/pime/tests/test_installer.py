# SPDX-License-Identifier: LGPL-2.1-or-later
# Generated with AI assistance from Codex.
import importlib.util
from pathlib import Path
import tempfile
import unittest
import zipfile
import json
from unittest.mock import patch

spec = importlib.util.spec_from_file_location('install_pime', Path(__file__).resolve().parents[1] / 'install_pime.py')
installer = importlib.util.module_from_spec(spec)
spec.loader.exec_module(installer)


class ArchiveTests(unittest.TestCase):
    def test_extracts_regular_paths(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            archive = root / 'test.zip'
            with zipfile.ZipFile(archive, 'w') as output:
                output.writestr('input_methods/mixed_chewing/ime.json', '{}')
            installer.extract(archive, root / 'out')
            self.assertEqual((root / 'out/input_methods/mixed_chewing/ime.json').read_text(), '{}')

    def test_rejects_paths_outside_destination_before_writing(self):
        for name in ('../escape', '/absolute', 'C:/absolute', '..\\escape'):
            with self.subTest(name=name), tempfile.TemporaryDirectory() as directory:
                root = Path(directory)
                archive = root / 'test.zip'
                with zipfile.ZipFile(archive, 'w') as output:
                    output.writestr(name, 'bad')
                with self.assertRaises(ValueError):
                    installer.extract(archive, root / 'out')
                self.assertFalse((root / 'escape').exists())


class ModuleInstallTests(unittest.TestCase):
    def setUp(self):
        self.temporary = tempfile.TemporaryDirectory()
        self.root = Path(self.temporary.name)
        self.module = self.root / 'incoming'
        self.module.mkdir()
        (self.module / 'ime.json').write_text(json.dumps({'guid': installer.GUID}))
        (self.module / 'version').write_text('new')
        self.licenses = self.root / 'licenses'
        self.licenses.mkdir()
        (self.licenses / 'COPYING').write_text('license')
        self.methods = self.root / 'pime' / 'python' / 'input_methods'
        self.methods.mkdir(parents=True)
        self.target = self.methods / 'mixed_chewing'
        self.backups = self.root / 'pime' / 'MixedChewingBackups'
        original = self.methods / 'chewing'
        original.mkdir()
        (original / 'sentinel').write_text('original')

    def tearDown(self):
        self.temporary.cleanup()

    def install(self, upgrade=False):
        return installer.install_module(self.module, self.licenses, self.target, self.backups, upgrade)

    def test_first_install_and_upgrade_preserve_original(self):
        self.assertIsNone(self.install())
        (self.target / 'version').write_text('old')
        with self.assertRaises(ValueError):
            self.install()
        backup = self.install(upgrade=True)
        self.assertEqual((backup / 'version').read_text(), 'old')
        self.assertEqual((self.target / 'version').read_text(), 'new')
        self.assertEqual((self.methods / 'chewing' / 'sentinel').read_text(), 'original')
        self.assertNotIn(self.methods, backup.parents)

    def test_failed_replacement_restores_previous_module(self):
        self.install()
        (self.target / 'version').write_text('old')
        original_rename = Path.rename
        def fail_staged(path, destination):
            if path.name == 'module':
                raise OSError('replacement blocked')
            return original_rename(path, destination)
        with patch.object(Path, 'rename', fail_staged), self.assertRaises(OSError):
            self.install(upgrade=True)
        self.assertEqual((self.target / 'version').read_text(), 'old')
        self.assertEqual(list(self.methods.glob('.mixed-chewing-stage-*')), [])

    def test_rejects_unrelated_existing_module(self):
        self.install()
        (self.target / 'ime.json').write_text('{"guid":"other"}')
        with self.assertRaises(ValueError):
            self.install(upgrade=True)
        self.assertFalse(self.backups.exists())


if __name__ == '__main__':
    unittest.main()
