# SPDX-FileCopyrightText: 2026 Teal Alchemist
# SPDX-License-Identifier: MIT-0

"""Checks the compatibility list and that the project site builds."""
from pathlib import Path
import runpy
import subprocess
import sys
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
SITE = runpy.run_path(str(ROOT / 'tools/build_site.py'))


class CompatTests(unittest.TestCase):
    def load(self, text):
        with tempfile.TemporaryDirectory() as directory:
            path = Path(directory) / 'compat.yml'
            path.write_text('emulator: PCSX2 test\ngames:\n' + text)
            return SITE['load_compat'](path)

    def test_project_list_is_valid(self):
        _, entries = SITE['load_compat'](ROOT / 'site/compat.yml')
        self.assertTrue(entries)
        games = [(entry['game'], entry['region']) for entry in entries]
        self.assertEqual(len(games), len(set(games)), 'duplicate game and region')

    def test_every_region_has_a_flag(self):
        flags = (ROOT / 'site/flags.svg').read_text()
        for region in SITE['REGIONS']:
            self.assertIn(f'<symbol id="{region}"', flags)

    def test_rejects_unknown_status(self):
        with self.assertRaisesRegex(ValueError, 'unknown status'):
            self.load('- {game: A, region: US, status: Playable, version: "00.01"}\n')

    def test_rejects_unknown_region(self):
        with self.assertRaisesRegex(ValueError, 'unknown region'):
            self.load('- {game: A, region: Unspecified, status: Title, version: "00.01"}\n')

    def test_rejects_missing_field(self):
        with self.assertRaisesRegex(ValueError, 'missing version'):
            self.load('- {game: A, region: US, status: Title}\n')

    def test_rejects_short_version(self):
        with self.assertRaisesRegex(ValueError, 'xx.xx'):
            self.load('- {game: A, region: US, status: Title, version: "0.26"}\n')

    def test_requires_emulator(self):
        with tempfile.TemporaryDirectory() as directory:
            path = Path(directory) / 'compat.yml'
            path.write_text('games: []\n')
            with self.assertRaisesRegex(ValueError, 'emulator'):
                SITE['load_compat'](path)


class BuildTests(unittest.TestCase):
    def test_site_builds_with_no_placeholders_left(self):
        with tempfile.TemporaryDirectory() as directory:
            output = Path(directory) / 'public'
            subprocess.run([sys.executable, str(ROOT / 'tools/build_site.py'), '--output', str(output),
                            '--version', 'v00.00', '--date', '2026-01-02', '--project-url', 'https://example.com/tealbios'],
                           check=True, capture_output=True)
            page = (output / 'index.html').read_text()
            self.assertNotIn('$', page)
            self.assertIn('Ratchet &amp; Clank', page)
            self.assertIn('Download v00.00', page)
            self.assertIn('Released 2026-01-02', page)
            self.assertFalse((output / 'compat.yml').exists())

    def test_site_url_adds_canonical_previews_and_crawler_files(self):
        with tempfile.TemporaryDirectory() as directory:
            output = Path(directory) / 'public'
            subprocess.run([sys.executable, str(ROOT / 'tools/build_site.py'), '--output', str(output),
                            '--version', 'v00.00', '--project-url', 'https://example.com/tealbios',
                            '--site-url', 'https://pages.example.com/tealbios/'],
                           check=True, capture_output=True)
            page = (output / 'index.html').read_text()
            self.assertNotIn('$', page)
            self.assertIn('<link rel="canonical" href="https://pages.example.com/tealbios/">', page)
            self.assertIn('content="https://pages.example.com/tealbios/preview.png"', page)
            self.assertIn('"softwareVersion": "00.00"', page)
            self.assertTrue((output / 'preview.png').exists())
            self.assertIn('Sitemap: https://pages.example.com/tealbios/sitemap.xml',
                          (output / 'robots.txt').read_text())
            self.assertIn('<loc>https://pages.example.com/tealbios/</loc>',
                          (output / 'sitemap.xml').read_text())

    def test_site_builds_without_a_release(self):
        with tempfile.TemporaryDirectory() as directory:
            output = Path(directory) / 'public'
            subprocess.run([sys.executable, str(ROOT / 'tools/build_site.py'), '--output', str(output),
                            '--project-url', 'https://example.com/tealbios'],
                           check=True, capture_output=True)
            page = (output / 'index.html').read_text()
            self.assertNotIn('$', page)
            self.assertIn('>Download<', page)
            self.assertNotIn('rel="canonical"', page)
            self.assertFalse((output / 'robots.txt').exists())
            self.assertNotIn('Released', page)
            self.assertNotIn('permalink', page)


if __name__ == '__main__':
    unittest.main()
