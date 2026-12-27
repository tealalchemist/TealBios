# SPDX-FileCopyrightText: 2026 Teal Alchemist
# SPDX-License-Identifier: MIT-0

"""Checks the OSDSYS icon baker and the project's icons."""
from pathlib import Path
import runpy
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
BAKER = runpy.run_path(str(ROOT / 'tools/bake_icons.py'))


def icon(rows, depth=2):
    return {'rows': rows, 'depth': depth}


class BakeIconsTests(unittest.TestCase):
    def test_project_icons_bake(self):
        data = BAKER['bake'](BAKER['load'](ROOT / 'res/icons.json'))
        magic, version, size, count = BAKER['HEADER'].unpack_from(data)
        self.assertEqual((magic, version, size), (b'OSDV', 1, len(data)))
        names = [BAKER['ENTRY'].unpack_from(data, BAKER['HEADER'].size + index * BAKER['ENTRY'].size)[0]
                 for index in range(count)]
        self.assertIn(b'unknown'.ljust(16, b'\0'), names)

    def test_layout(self):
        data = BAKER['bake']({'icons': {'a': icon(['#.........#', '.#.......#.'], 3)}})
        self.assertEqual(len(data) % 16, 0)
        _, _, _, count = BAKER['HEADER'].unpack_from(data)
        name, width, height, depth, _, offset = BAKER['ENTRY'].unpack_from(data, BAKER['HEADER'].size)
        self.assertEqual((count, name.rstrip(b'\0'), width, height, depth), (1, b'a', 11, 2, 3))
        # Two bytes a row, leftmost cell in the top bit.
        self.assertEqual(data[offset:offset + 4], bytes([0x80, 0x20, 0x40, 0x40]))

    def test_rejects_bad_icons(self):
        bad = {
            'uneven rows': icon(['##', '#']),
            'other characters': icon(['#x']),
            'empty': icon(['..']),
            'depth': icon(['#'], 0),
            'too wide': icon(['#' * 33]),
        }
        for reason, entry in bad.items():
            with self.subTest(reason), self.assertRaises(ValueError):
                BAKER['bake']({'icons': {'a': entry}})

        with self.assertRaises(ValueError):
            BAKER['bake']({'icons': {'Bad Name': icon(['#'])}})

        with self.assertRaises(ValueError):
            BAKER['bake']({'icons': {}})

    def test_rejects_repeated_names(self):
        with tempfile.TemporaryDirectory() as directory:
            path = Path(directory) / 'icons.json'
            path.write_text('{"icons": {"a": {"rows": ["#"], "depth": 1}, '
                            '"a": {"rows": ["#"], "depth": 1}}}')
            with self.assertRaises(ValueError):
                BAKER['load'](path)


if __name__ == '__main__':
    unittest.main()
