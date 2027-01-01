# SPDX-FileCopyrightText: 2026 Teal Alchemist
# SPDX-License-Identifier: MIT-0

"""Checks the compatibility list, the site's text and that the project site builds."""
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
        text = SITE['load_text'](ROOT / 'site/text')['en']
        rows = SITE['compat_rows'](entries, {'flags.svg': '01234567'}, text)
        self.assertIn('<tr data-status="In-Game">', rows)
        self.assertIn('<td class="serial"><a href="https://example.com/a">SLUS-21111</a></td>', rows)
        self.assertIn('<td class="serial"></td>', rows)
        self.assertIn('flags.svg?v=01234567#US', rows)
        self.assertIn('aria-label="United States"', rows)

    def test_rows_in_another_language_mark_english_notes(self):
        _, entries = self.load('- {game: A, region: JP, status: Boot, version: "00.01", notes: Hangs}\n')
        text = SITE['load_text'](ROOT / 'site/text')['ja']
        rows = SITE['compat_rows'](entries, {'flags.svg': '01234567'}, text, 'ja', '../')
        self.assertIn('<td class="notes" lang="en">Hangs</td>', rows)
        self.assertIn('>起動</span>', rows)
        self.assertIn('href="../flags.svg?v=01234567#JP"', rows)

    def test_requires_emulator(self):
        with tempfile.TemporaryDirectory() as directory:
            path = Path(directory) / 'compat.yml'
            path.write_text('games: []\n')
            with self.assertRaisesRegex(ValueError, 'emulator'):
                SITE['load_compat'](path)


class TextTests(unittest.TestCase):
    def write(self, directory, code, text):
        (Path(directory) / f'{code}.yml').write_text(text, encoding='utf-8')

    def test_every_language_has_the_same_keys(self):
        texts = SITE['load_text'](ROOT / 'site/text')
        self.assertEqual(set(texts), set(SITE['LANGUAGES']))

    def test_rejects_a_missing_key(self):
        english = (ROOT / 'site/text/en.yml').read_text(encoding='utf-8')
        with tempfile.TemporaryDirectory() as directory:
            self.write(directory, 'en', english)
            self.write(directory, 'ja', english.replace('nav_faq: FAQ\n', ''))
            with self.assertRaisesRegex(ValueError, "missing \\['nav_faq'\\]"):
                SITE['load_text'](Path(directory))

    def test_rejects_a_key_without_a_placeholder(self):
        with self.assertRaisesRegex(ValueError, 'no placeholder'):
            SITE['render_page']('<p>$shown</p>', {'shown': 'A', 'unshown': 'B'}, {})

    def test_text_may_use_build_values(self):
        page = SITE['render_page']('<p>$tested</p>', {'tested': '$count games'}, {'count': 3})
        self.assertEqual(page, '<p>3 games</p>')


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
            self.assertFalse((output / 'text').exists())
            self.assertIn('<a href="ja/" hreflang="ja" lang="ja">日本語</a>', page)

    def test_japanese_page_builds(self):
        with tempfile.TemporaryDirectory() as directory:
            output = Path(directory) / 'public'
            subprocess.run([sys.executable, str(ROOT / 'tools/build_site.py'), '--output', str(output),
                            '--version', 'v00.00', '--date', '2026-01-02', '--project-url', 'https://example.com/tealbios'],
                           check=True, capture_output=True)
            page = (output / 'ja/index.html').read_text(encoding='utf-8')
            self.assertNotIn('$', page)
            self.assertIn('<html lang="ja">', page)
            self.assertIn('ダウンロード v00.00', page)
            self.assertIn('<a href="../" hreflang="en" lang="en">English</a>', page)
            self.assertIn('Ratchet &amp; Clank', page)
            for name in SITE['ASSETS']:
                self.assertIsNone(re.search(rf'(href|src)="{re.escape(name)}', page), name)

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
            sitemap = (output / 'sitemap.xml').read_text()
            self.assertIn('<loc>https://pages.example.com/tealbios/</loc>', sitemap)
            self.assertIn('<loc>https://pages.example.com/tealbios/ja/</loc>', sitemap)
            self.assertIn('<link rel="alternate" hreflang="ja" href="https://pages.example.com/tealbios/ja/">', page)
            japanese = (output / 'ja/index.html').read_text(encoding='utf-8')
            self.assertIn('<link rel="canonical" href="https://pages.example.com/tealbios/ja/">', japanese)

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
