#!/usr/bin/env python3
# SPDX-FileCopyrightText: 2026 Teal Alchemist
# SPDX-License-Identifier: MIT-0

"""Build the static project site from site/ into an output directory."""
import argparse
import hashlib
import html
import json
import os
from pathlib import Path
import re
import shutil
from string import Template
import sys
import urllib.error
import urllib.request

try:
    import yaml
except ImportError:
    sys.exit('PyYAML is required. Run: source venv/bin/activate && pip install -r requirements.txt')

ROOT = Path(__file__).resolve().parents[1]


def logo_svg():
    """Draw the intro's pixel letters as one SVG path, one unit per pixel."""
    letters = json.loads((ROOT / 'res/intro.json').read_text())['letters']
    pixels = []
    for index, rows in enumerate(letters):
        for y, row in enumerate(rows):
            pixels += [f'M{index * 6 + x} {y}h1v1h-1z' for x, cell in enumerate(row) if cell == '#']
    width = len(letters) * 6 - 1
    return (f'<svg viewBox="0 0 {width} 7" role="img" aria-label="TealBios">'
            f'<path d="{"".join(pixels)}"/></svg>')


STATUSES = ['Complete', 'In-Game', 'Title', 'Boot', 'No Boot']
# Shown as flags from site/flags.svg, with these names as the tooltip and accessible label.
REGIONS = {'US': 'United States', 'JP': 'Japan', 'TW': 'Taiwan', 'PAL': 'PAL (Europe)'}
FIELDS = {'game', 'region', 'status', 'version', 'serial', 'link', 'notes'}
# Files the page links to. Their links carry a hash of the contents so a
# browser fetches a file again only after it changes.
ASSETS = ['style.css', 'cube.js', 'compat.js', 'flags.svg', 'favicon.svg']


def load_compat(path):
    """Read and check the compatibility list. Returns the emulator and the games."""
    data = yaml.safe_load(path.read_text())
    if not isinstance(data, dict) or set(data) != {'emulator', 'games'}:
        raise ValueError(f'{path}: expected emulator and games')
    if not isinstance(data['emulator'], str) or not data['emulator']:
        raise ValueError(f'{path}: emulator must name the build used for testing')
    games = data['games']
    if not isinstance(games, list):
        raise ValueError(f'{path}: games must be a list')
    for index, entry in enumerate(games, 1):
        where = f'{path} game {index}'
        if not isinstance(entry, dict):
            raise ValueError(f'{where}: expected a mapping')
        missing = {'game', 'region', 'status', 'version'} - entry.keys()
        if missing:
            raise ValueError(f'{where}: missing {", ".join(sorted(missing))}')
        unknown = entry.keys() - FIELDS
        if unknown:
            raise ValueError(f'{where}: unknown field {", ".join(sorted(unknown))}')
        if entry['status'] not in STATUSES:
            raise ValueError(f'{where} ({entry["game"]}): unknown status {entry["status"]!r}')
        if entry['region'] not in REGIONS:
            raise ValueError(f'{where} ({entry["game"]}): unknown region {entry["region"]!r}')
        if not isinstance(entry['version'], str) or not re.fullmatch(r'\d\d\.\d\d', entry['version']):
            raise ValueError(f'{where} ({entry["game"]}): version must be a quoted "xx.xx"')
        serial = entry.get('serial')
        if serial is not None and not (isinstance(serial, str) and re.fullmatch(r'[A-Z]{4}-\d{5}', serial)):
            raise ValueError(f'{where} ({entry["game"]}): serial must look like SLUS-21111')
        link = entry.get('link')
        if link is not None:
            if serial is None:
                raise ValueError(f'{where} ({entry["game"]}): a link needs a serial')
            if not (isinstance(link, str) and link.startswith('https://')):
                raise ValueError(f'{where} ({entry["game"]}): link must be an https:// address')
    return data['emulator'], games


def status_class(status):
    return 'status-' + status.lower().replace(' ', '-')


def compat_summary(entries):
    counts = {status: 0 for status in STATUSES}
    for entry in entries:
        counts[entry['status']] += 1
    # compat.js turns each item into a button that filters the list by its status.
    items = ''.join(f'<li class="{status_class(status)}" data-status="{status}">'
                    f'<strong>{count}</strong> {status}</li>'
                    for status, count in counts.items())
    return f'<ul class="summary">{items}</ul>'


def asset_versions(directory):
    """The first 8 hex digits of each asset's SHA-256, for its links."""
    return {name: hashlib.sha256((directory / name).read_bytes()).hexdigest()[:8] for name in ASSETS}


def asset_url(name, versions):
    return f'{name}?v={versions[name]}'


def region_flag(region, versions):
    name = REGIONS[region]
    return (f'<svg class="flag" role="img" aria-label="{name}"><title>{name}</title>'
            f'<use href="{asset_url("flags.svg", versions)}#{region}"/></svg>')


def serial_cell(entry):
    serial = entry.get('serial')
    if serial is None:
        return ''
    if entry.get('link'):
        return f'<a href="{html.escape(entry["link"])}">{serial}</a>'
    return serial


def compat_rows(entries, versions):
    rows = []
    for entry in sorted(entries, key=lambda e: e['game'].casefold()):
        cells = [('game', html.escape(entry['game'])),
                 ('serial', serial_cell(entry)),
                 ('region', region_flag(entry['region'], versions)),
                 ('state', f'<span class="status {status_class(entry["status"])}">{entry["status"]}</span>'),
                 ('version', html.escape(str(entry['version']))),
                 ('notes', html.escape(entry.get('notes') or ''))]
        row = ''.join(f'<td class="{name}">{cell}</td>' for name, cell in cells)
        rows.append(f'<tr data-status="{entry["status"]}">{row}</tr>')
    return '\n'.join(rows)


TITLE = 'TealBios: a free PS2 BIOS for PCSX2 and other emulators'
DESCRIPTION = ('TealBios is a free, open source PlayStation 2 BIOS for PCSX2 and other '
               'emulators. Download it and play PS2 games without dumping a BIOS from a console.')


def head_tags(site_url, project_url, download_url, version):
    """Canonical link, link previews and structured data for the page head.

    Without a site URL (a local preview) only the parts that need no address are written.
    """
    tags = [f'<meta property="og:title" content="{html.escape(TITLE)}">',
            f'<meta property="og:description" content="{html.escape(DESCRIPTION)}">',
            '<meta property="og:type" content="website">',
            '<meta property="og:site_name" content="TealBios">',
            '<meta name="twitter:card" content="summary_large_image">']
    software = {
        '@context': 'https://schema.org',
        '@type': 'SoftwareApplication',
        'name': 'TealBios',
        'description': DESCRIPTION,
        'applicationCategory': 'UtilitiesApplication',
        'operatingSystem': 'PlayStation 2 emulators such as PCSX2',
        'license': f'{project_url}/-/blob/main/LICENSE.txt',
        'downloadUrl': download_url,
        'offers': {'@type': 'Offer', 'price': '0', 'priceCurrency': 'USD'},
    }
    if version:
        software['softwareVersion'] = version.lstrip('v')
    if site_url:
        image = f'{site_url}/preview.png'
        tags = [f'<link rel="canonical" href="{site_url}/">',
                f'<meta property="og:url" content="{site_url}/">',
                f'<meta property="og:image" content="{image}">',
                '<meta property="og:image:width" content="1200">',
                '<meta property="og:image:height" content="630">',
                '<meta property="og:image:alt" content="The TealBios logo built from teal cubes">',
                *tags]
        software['url'] = f'{site_url}/'
        software['image'] = image
    # Keep "</" out of the script element.
    data = json.dumps(software, indent=2).replace('</', '<\\/')
    tags.append(f'<script type="application/ld+json">\n{data}\n</script>')
    return '\n'.join(tags)


def write_crawler_files(output, site_url):
    """robots.txt and a one-page sitemap, which both need the site's address."""
    (output / 'robots.txt').write_text(f'User-agent: *\nAllow: /\n\nSitemap: {site_url}/sitemap.xml\n')
    (output / 'sitemap.xml').write_text(
        '<?xml version="1.0" encoding="UTF-8"?>\n'
        '<urlset xmlns="http://www.sitemaps.org/schemas/sitemap/0.9">\n'
        f'  <url><loc>{site_url}/</loc></url>\n'
        '</urlset>\n')


def latest_release():
    """Return the tag and date of the project's newest GitLab release, or None."""
    url = (f'{os.environ["CI_API_V4_URL"]}/projects/{os.environ["CI_PROJECT_ID"]}'
           '/releases/permalink/latest')
    request = urllib.request.Request(url, headers={'JOB-TOKEN': os.environ['CI_JOB_TOKEN']})
    try:
        with urllib.request.urlopen(request, timeout=30) as response:
            release = json.load(response)
    except urllib.error.HTTPError as error:
        if error.code == 404:
            return None
        raise
    return release['tag_name'], release['released_at'][:10]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--output', type=Path, required=True)
    parser.add_argument('--project-url', required=True)
    parser.add_argument('--site-url', help='Where the site is published, for the canonical link, '
                        'link previews and sitemap')
    parser.add_argument('--version', help='Release tag, such as v00.25')
    parser.add_argument('--date', help='Release date, YYYY-MM-DD')
    parser.add_argument('--latest-release', action='store_true',
                        help='Read the version and date of the newest release from GitLab CI')
    args = parser.parse_args()

    if args.latest_release:
        release = latest_release()
        if release:
            args.version, args.date = release

    project_url = args.project_url.rstrip('/')
    site_url = (args.site_url or '').rstrip('/')
    # Release assets keep the same filepath, so this link follows the newest release.
    download_url = (f'{project_url}/-/releases/permalink/latest/downloads/TealBios.zip'
                    if args.version else f'{project_url}/-/releases')
    emulator, compat = load_compat(ROOT / 'site/compat.yml')
    versions = asset_versions(ROOT / 'site')
    values = {
        'title': html.escape(TITLE),
        'description': html.escape(DESCRIPTION),
        'head_tags': head_tags(site_url, project_url, download_url, args.version),
        'compat_emulator': html.escape(emulator),
        'compat_count': len(compat),
        'compat_summary': compat_summary(compat),
        'compat_rows': compat_rows(compat, versions),
        'logo': logo_svg(),
        'download_label': f'Download {args.version}' if args.version else 'Download',
        'release_date': f'Released {args.date} · ' if args.date else '',
        'project_url': project_url,
        'download_url': download_url,
        **{f'asset_{Path(name).stem}_{Path(name).suffix[1:]}': asset_url(name, versions) for name in ASSETS},
    }

    if args.output.exists():
        shutil.rmtree(args.output)
    shutil.copytree(ROOT / 'site', args.output, ignore=shutil.ignore_patterns('*.yml'))
    page = args.output / 'index.html'
    page.write_text(Template(page.read_text()).substitute(values))
    if site_url:
        write_crawler_files(args.output, site_url)
    print(f'Wrote site to {args.output}')


if __name__ == '__main__':
    main()
