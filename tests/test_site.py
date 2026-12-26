# SPDX-FileCopyrightText: 2026 Teal Alchemist
# SPDX-License-Identifier: MIT-0

"""Checks the compatibility list and that the project site builds."""
import hashlib
from pathlib import Path
import re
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

    def test_rejects_malformed_serial(self):
        with self.assertRaisesRegex(ValueError, 'serial'):
            self.load('- {game: A, region: US, status: Title, version: "00.01", serial: SLUS_211.11}\n')

    def test_rejects_link_without_serial(self):
        with self.assertRaisesRegex(ValueError, 'needs a serial'):
            self.load('- {game: A, region: US, status: Title, version: "00.01", link: "https://example.com"}\n')

    def test_rejects_plain_http_link(self):
        with self.assertRaisesRegex(ValueError, 'https'):
            self.load('- {game: A, region: US, status: Title, version: "00.01", serial: SLUS-21111, '
                      'link: "http://example.com"}\n')

    def test_rows_carry_status_serial_and_link(self):
        _, entries = self.load('- {game: A, region: US, status: In-Game, version: "00.01", serial: SLUS-21111, '
                               'link: "https://example.com/a"}\n'
                               '- {game: B, region: JP, status: Title, version: "00.01"}\n')
        rows = SITE['compat_rows'](entries, {'flags.svg': '01234567'})
        self.assertIn('<tr data-status="In-Game">', rows)
        self.assertIn('<td class="serial"><a href="https://example.com/a">SLUS-21111</a></td>', rows)
        self.assertIn('<td class="serial"></td>', rows)
        self.assertIn('flags.svg?v=01234567#US', rows)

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
            self.assertIn('href="https://psxdatacenter.com/psx2/">PlayStation 2 DataCenter</a>', page)
            self.assertIn('Download v00.00', page)
            self.assertIn('Released 2026-01-02', page)
            self.assertFalse((output / 'compat.yml').exists())

    def test_asset_links_carry_a_content_hash(self):
        with tempfile.TemporaryDirectory() as directory:
            output = Path(directory) / 'public'
            subprocess.run([sys.executable, str(ROOT / 'tools/build_site.py'), '--output', str(output),
                            '--project-url', 'https://example.com/tealbios'],
                           check=True, capture_output=True)
            page = (output / 'index.html').read_text()
            for name in SITE['ASSETS']:
                digest = hashlib.sha256((ROOT / 'site' / name).read_bytes()).hexdigest()[:8]
                self.assertIn(f'{name}?v={digest}', page)
            # No link to an asset is left without its hash.
            for name in SITE['ASSETS']:
                self.assertIsNone(re.search(rf'(href|src)="{re.escape(name)}[#"]', page), name)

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
