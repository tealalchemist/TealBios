# SPDX-FileCopyrightText: 2026 Teal Alchemist
# SPDX-License-Identifier: MIT-0

"""Synthetic ROM packing tests; no original BIOS is needed."""
import contextlib
import io
from pathlib import Path
import runpy
import tempfile
from types import SimpleNamespace
import unittest

import yaml

ROM = runpy.run_path(str(Path(__file__).resolve().parents[1] / 'tools/rom'))


class PackTests(unittest.TestCase):
    def setUp(self):
        self.temporary = tempfile.TemporaryDirectory()
        self.addCleanup(self.temporary.cleanup)
        self.root = Path(self.temporary.name)
        for name, data in [('RESET.bin', bytes(16)), ('IGREETING.irx', b'G' * 63),
                           ('NEXT', b'untouched')]:
            (self.root / name).write_bytes(data)

    def test_standalone_pins_bootstrap_and_generates_empty_extinfo(self):
        config = {'rom': {'size': 1024}, 'files': [
            {'name': 'RESET', 'source': 'RESET.bin'},
            {'name': 'IOPBOOT', 'source': 'IGREETING.irx', 'offset': 256},
            {'name': 'NEXT', 'source': 'NEXT'}]}
        output = self.root / 'standalone.bin'
        with contextlib.redirect_stdout(io.StringIO()):
            ROM['pack_project'](SimpleNamespace(module_dir=self.root,
                output=output, manifest=self.root / 'project.yml', force=False), config)
        image = output.read_bytes()
        entries, _ = ROM['read_directory'](image)
        self.assertEqual(entries[2]['name'], 'EXTINFO')
        self.assertEqual(entries[2]['size'], 0)
        self.assertTrue(all(entry['extinfo_size'] == 0 for entry in entries))
        self.assertEqual(entries[4]['offset'], 256)
        self.assertEqual(image[256:319], b'G' * 63)


class VariantTests(unittest.TestCase):
    ENTRIES = [
        {'name': 'RESET', 'source': 'RESET.bin'},
        {'name': 'OSDSYS', 'source': 'OSDSYS', 'variants': {'headless': 'OSDSYS-HEADLESS'}},
        {'name': 'FONTM', 'source': 'FONTM', 'variants': {'headless': None}},
        {'name': 'KERNEL', 'source': 'KERNEL'},
    ]

    def test_default_keeps_every_entry(self):
        selected = ROM['select_variant'](self.ENTRIES, None)
        self.assertEqual([e['source'] for e in selected], ['RESET.bin', 'OSDSYS', 'FONTM', 'KERNEL'])

    def test_variant_replaces_and_omits_entries(self):
        selected = ROM['select_variant'](self.ENTRIES, 'headless')
        self.assertEqual([e['name'] for e in selected], ['RESET', 'OSDSYS', 'KERNEL'])
        self.assertEqual(selected[1]['source'], 'OSDSYS-HEADLESS')

    def test_rejects_unknown_variant(self):
        with self.assertRaisesRegex(ValueError, 'Unknown variant'):
            ROM['select_variant'](self.ENTRIES, 'headles')

    def test_project_manifest_variants_name_staged_modules(self):
        manifest = yaml.safe_load((Path(__file__).resolve().parents[1] / 'res/manifest.yml').read_text())
        headless = ROM['select_variant'](manifest['files'], 'headless')
        names = [e['name'] for e in headless]
        self.assertIn('OSDSYS', names)
        self.assertNotIn('FONTM', names)
        self.assertEqual(len(names), len(set(names)))

if __name__ == '__main__':
    unittest.main()
