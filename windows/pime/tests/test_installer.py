# SPDX-License-Identifier: LGPL-2.1-or-later
# Generated with AI assistance from Codex.
import importlib.util
from pathlib import Path
import tempfile
import unittest
import zipfile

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


if __name__ == '__main__':
    unittest.main()
