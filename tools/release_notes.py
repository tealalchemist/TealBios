#!/usr/bin/env python3
# SPDX-FileCopyrightText: 2026 Teal Alchemist
# SPDX-License-Identifier: MIT-0

"""Draft release notes from the commits and compatibility changes since the last release tag.

A commit that bumps ROMVER is a fix, and the compatibility changes in that commit are credited
to it. Compatibility changes in other commits are listed separately, grouped by their new status,
unless a later fix changed the same game.
"""
import argparse
from pathlib import Path
import subprocess
import sys

try:
    import yaml
except ImportError:
    sys.exit('PyYAML is required. Run: source venv/bin/activate && pip install -r requirements.txt')

ROOT = Path(__file__).resolve().parents[1]
COMPAT = 'site/compat.yml'
ROMVER = 'src/romver/romver.yml'
STATUSES = ['Complete', 'In-Game', 'Title', 'Boot', 'No Boot']
UNLISTED = ('[Site]', '[CI]', '[Readme]')


def git(repo, *args, check=True):
    result = subprocess.run(['git', '-C', str(repo), *args], capture_output=True, text=True, check=check)
    return result.stdout if result.returncode == 0 else None


def previous_tag(repo, until):
    """The newest v* tag before until, or None if there is none."""
    tag = git(repo, 'describe', '--tags', '--abbrev=0', '--match', 'v*', f'{until}^', check=False)
    return tag.strip() if tag else None


def compat_at(repo, rev):
    """Status by (game, region) at rev; empty if the list doesn't exist there."""
    text = git(repo, 'show', f'{rev}:{COMPAT}', check=False) if rev else None
    if text is None:
        return {}
    return {(entry['game'], entry['region']): entry['status'] for entry in yaml.safe_load(text)['games']}


def compat_changes(before, after):
    """(game, region, old status, new status) for each change; a status is None if absent."""
    keys = sorted(before.keys() | after.keys())
    return [(*key, before.get(key), after.get(key)) for key in keys if before.get(key) != after.get(key)]


def is_regression(old, new):
    return old is not None and new is not None and STATUSES.index(new) > STATUSES.index(old)


def collect(repo, since, until):
    """Walk the commits in order. Returns the fixes, loose compat changes and other commits."""
    span = f'{since}..{until}' if since else until
    log = git(repo, 'log', '--reverse', '--format=%H%x00%s', span)
    fixes, loose, other = [], {}, []
    for line in log.splitlines():
        commit, subject = line.split('\0', 1)
        files = set(git(repo, 'diff-tree', '--root', '--no-commit-id', '--name-only', '-r', commit).split())
        parent = git(repo, 'rev-parse', '--verify', '--quiet', f'{commit}^', check=False)
        changes = []
        if COMPAT in files:
            changes = compat_changes(compat_at(repo, parent and parent.strip()), compat_at(repo, commit))
        if ROMVER in files:
            fixes.append((subject, changes))
            for game, region, _, _ in changes:
                loose.pop((game, region), None)
            continue
        for game, region, old, new in changes:
            first = loose.get((game, region), (old, new))[0]
            loose[(game, region)] = (first, new)
        if COMPAT not in files and not subject.startswith(UNLISTED):
            other.append(subject)
    loose = [(*key, old, new) for key, (old, new) in sorted(loose.items()) if old != new]
    return fixes, loose, other


def describe(game, region, old, new):
    if new is None:
        return f'{game} ({region}): removed'
    text = f'{game} ({region}): {old} → {new}' if old else f'{game} ({region}): {new}'
    return text + (' (regression)' if is_regression(old, new) else '')


def render(fixes, loose, other):
    sections = []
    if fixes:
        lines = ['Fixes:']
        for subject, changes in fixes:
            lines.append(f'- {subject}')
            lines += [f'  - {describe(*change)}' for change in changes]
        sections.append('\n'.join(lines))
    if loose:
        lines = ['Compatibility updates:']
        for status in STATUSES:
            games = [(game, region, old) for game, region, old, new in loose if new == status]
            if games:
                lines.append(f'{status}:')
                lines += [f'- {game} ({region})' + (' (regression)' if is_regression(old, status) else '')
                          for game, region, old in games]
        removed = [f'- {game} ({region})' for game, region, _, new in loose if new is None]
        if removed:
            lines += ['Removed:', *removed]
        sections.append('\n'.join(lines))
    if other:
        sections.append('\n'.join(['Other changes:', *[f'- {subject}' for subject in other]]))
    return '\n\n'.join(sections) + '\n'


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument('--since', help='release tag to start after (default: the previous v* tag)')
    parser.add_argument('--until', default='HEAD', help='last commit to include (default: HEAD)')
    parser.add_argument('--repo', type=Path, default=ROOT, help=argparse.SUPPRESS)
    args = parser.parse_args()

    since = args.since or previous_tag(args.repo, args.until)
    fixes, loose, other = collect(args.repo, since, args.until)
    changes = [change for _, fixed in fixes for change in fixed] + loose
    for game, region, old, new in changes:
        if is_regression(old, new):
            print(f'warning: {game} ({region}) regressed from {old} to {new}', file=sys.stderr)
    print(f'Changes since {since or "the first commit"}.', file=sys.stderr)
    sys.stdout.write(render(fixes, loose, other))


if __name__ == '__main__':
    main()
