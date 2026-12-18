# SPDX-FileCopyrightText: 2026 Teal Alchemist
# SPDX-License-Identifier: MIT-0

"""Checks that release notes credit compatibility changes to the right commits."""
from pathlib import Path
import runpy
import subprocess
import sys
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
NOTES = runpy.run_path(str(ROOT / 'tools/release_notes.py'))


class ReleaseNotesTests(unittest.TestCase):
    def setUp(self):
        self.directory = tempfile.TemporaryDirectory()
        self.repo = Path(self.directory.name)
        self.git('init', '-q')
        self.git('config', 'user.name', 'Test')
        self.git('config', 'user.email', 'test@example.com')
        self.git('config', 'commit.gpgsign', 'false')
        self.romver = 0

    def tearDown(self):
        self.directory.cleanup()

    def git(self, *args):
        subprocess.run(['git', '-C', str(self.repo), *args], check=True, capture_output=True)

    def commit(self, subject, compat=None, fix=False, other=None):
        if compat is not None:
            games = ''.join(f'  - {{game: "{game}", region: {region}, status: {status}, version: "00.01"}}\n'
                            for game, region, status in compat)
            self.write('site/compat.yml', 'emulator: PCSX2 test\ngames:\n' + games)
        if fix:
            self.romver += 1
            self.write('src/romver/romver.yml', f'version: {self.romver}\n')
        if other:
            self.write(other, subject + '\n')
        self.git('add', '-A')
        self.git('commit', '-q', '--allow-empty', '-m', subject)

    def write(self, name, text):
        path = self.repo / name
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_text(text)

    def notes(self, *args):
        result = subprocess.run([sys.executable, str(ROOT / 'tools/release_notes.py'), '--repo', str(self.repo), *args],
                                check=True, capture_output=True, text=True)
        return result.stdout, result.stderr

    def test_fix_and_loose_updates(self):
        self.commit('[Site] Add list', compat=[('A', 'US', 'Boot'), ('B', 'JP', 'Title'), ('C', 'US', 'Title')])
        self.git('tag', 'v00.01')
        self.commit('[Kernel] Fix A', compat=[('A', 'US', 'In-Game'), ('B', 'JP', 'Title'), ('C', 'US', 'Title')],
                    fix=True)
        self.commit('[Site] Retest', compat=[('A', 'US', 'In-Game'), ('B', 'JP', 'In-Game'), ('C', 'US', 'Title'),
                                             ('D', 'PAL', 'Title')])
        self.commit('[Tools] Tidy', other='tools/x.py')
        self.commit('[CI] Tidy', other='ci.yml')
        stdout, _ = self.notes()
        self.assertEqual(stdout, 'Fixes:\n'
                                 '- [Kernel] Fix A\n'
                                 '  - A (US): Boot → In-Game\n'
                                 '\n'
                                 'Compatibility updates:\n'
                                 'In-Game:\n'
                                 '- B (JP)\n'
                                 'Title:\n'
                                 '- D (PAL)\n'
                                 '\n'
                                 'Other changes:\n'
                                 '- [Tools] Tidy\n')

    def test_fix_without_compat_change_is_listed(self):
        self.commit('[Site] Add list', compat=[('A', 'US', 'Boot')])
        self.git('tag', 'v00.01')
        self.commit('[Kernel] Fix timing', fix=True)
        stdout, _ = self.notes()
        self.assertEqual(stdout, 'Fixes:\n- [Kernel] Fix timing\n')

    def test_later_fix_replaces_loose_update(self):
        self.commit('[Site] Add list', compat=[('A', 'US', 'Title')])
        self.git('tag', 'v00.01')
        self.commit('[Site] Retest', compat=[('A', 'US', 'Boot')])
        self.commit('[Kernel] Fix A', compat=[('A', 'US', 'In-Game')], fix=True)
        stdout, stderr = self.notes()
        self.assertEqual(stdout, 'Fixes:\n- [Kernel] Fix A\n  - A (US): Boot → In-Game\n')
        self.assertNotIn('warning', stderr)

    def test_regression_is_flagged(self):
        self.commit('[Site] Add list', compat=[('A', 'US', 'In-Game'), ('B', 'US', 'Title')])
        self.git('tag', 'v00.01')
        self.commit('[Kernel] Change', compat=[('A', 'US', 'Boot'), ('B', 'US', 'Title')], fix=True)
        self.commit('[Site] Retest', compat=[('A', 'US', 'Boot'), ('B', 'US', 'No Boot')])
        stdout, stderr = self.notes()
        self.assertIn('  - A (US): In-Game → Boot (regression)', stdout)
        self.assertIn('No Boot:\n- B (US) (regression)', stdout)
        self.assertIn('warning: A (US) regressed', stderr)
        self.assertIn('warning: B (US) regressed', stderr)

    def test_tagged_head_uses_the_tag_before_it(self):
        self.commit('[Site] Add list', compat=[('A', 'US', 'Boot')])
        self.git('tag', 'v00.01')
        self.commit('[Kernel] Fix A', compat=[('A', 'US', 'Title')], fix=True)
        self.git('tag', 'v00.02')
        _, stderr = self.notes()
        self.assertIn('since v00.01', stderr)

    def test_project_history_parses(self):
        first = subprocess.run(['git', '-C', str(ROOT), 'rev-list', '--max-parents=0', 'HEAD'],
                               check=True, capture_output=True, text=True).stdout.split()[0]
        fixes, loose, other = NOTES['collect'](ROOT, first, 'HEAD')
        self.assertIsInstance(NOTES['render'](fixes, loose, other), str)


if __name__ == '__main__':
    unittest.main()
