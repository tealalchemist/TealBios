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
# Shown as flags from site/flags.svg. The text keys name each region for the
# flag's tooltip and accessible label.
REGIONS = {'US': 'region_us', 'JP': 'region_jp', 'TW': 'region_tw', 'PAL': 'region_pal'}
FIELDS = {'game', 'region', 'status', 'version', 'serial', 'link', 'notes'}
# Files the page links to. Their links carry a hash of the contents so a
# browser fetches a file again only after it changes.
ASSETS = ['style.css', 'cube.js', 'compat.js', 'flags.svg', 'favicon.svg']
# Each language's text is site/text/<code>.yml, and its page is written under
# path. The first language is the default for visitors whose language has no page.
LANGUAGES = {'en': {'path': '', 'locale': 'en_US'},
             'ja': {'path': 'ja/', 'locale': 'ja_JP'}}
# Text keys the build uses itself rather than filling a placeholder of the same name.
CODE_KEYS = {'language_name', 'title', 'description', 'preview_alt', 'download',
             'download_version', 'released', *REGIONS.values()}


def load_text(directory):
    """Read every language's text. Each must have exactly the default language's keys."""
    texts = {}
    for code in LANGUAGES:
        path = directory / f'{code}.yml'
        text = yaml.safe_load(path.read_text(encoding='utf-8'))
        if not isinstance(text, dict):
            raise ValueError(f'{path}: expected a mapping of keys to text')
        for key, value in text.items():
            if not isinstance(value, str) or not value:
                raise ValueError(f'{path}: {key} must be text')
        texts[code] = text
    default, *others = LANGUAGES
    for code in others:
        missing = texts[default].keys() - texts[code].keys()
        extra = texts[code].keys() - texts[default].keys()
        if missing or extra:
            raise ValueError(f'site/text/{code}.yml: missing {sorted(missing)}, unknown {sorted(extra)}')
    missing = CODE_KEYS - texts[default].keys()
    if missing:
        raise ValueError(f'site/text/{default}.yml: missing {sorted(missing)}')
    return texts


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


def status_label(status, text):
    return text['status_' + status.lower().replace(' ', '_').replace('-', '_')]


def compat_summary(entries, text):
    counts = {status: 0 for status in STATUSES}
    for entry in entries:
        counts[entry['status']] += 1
    # compat.js turns each item into a button that filters the list by its status.
    items = ''.join(f'<li class="{status_class(status)}" data-status="{status}">'
                    f'<strong>{count}</strong> {status_label(status, text)}</li>'
                    for status, count in counts.items())
    return f'<ul class="summary">{items}</ul>'


def asset_versions(directory):
    """The first 8 hex digits of each asset's SHA-256, for its links."""
    return {name: hashlib.sha256((directory / name).read_bytes()).hexdigest()[:8] for name in ASSETS}


def asset_url(name, versions, root=''):
    """root leads from the page to the site's top folder, such as ../ for ja/."""
    return f'{root}{name}?v={versions[name]}'


def region_flag(region, versions, text, root):
    name = html.escape(text[REGIONS[region]])
    return (f'<svg class="flag" role="img" aria-label="{name}"><title>{name}</title>'
            f'<use href="{asset_url("flags.svg", versions, root)}#{region}"/></svg>')


def serial_cell(entry):
    serial = entry.get('serial')
    if serial is None:
        return ''
    if entry.get('link'):
        return f'<a href="{html.escape(entry["link"])}">{serial}</a>'
    return serial


def compat_rows(entries, versions, text, lang='en', root=''):
    rows = []
    for entry in sorted(entries, key=lambda e: e['game'].casefold()):
        status = entry['status']
        # Notes are written only in English.
        notes = 'class="notes"'
        if lang != 'en' and entry.get('notes'):
            notes += ' lang="en"'
        cells = [('class="game"', html.escape(entry['game'])),
                 ('class="serial"', serial_cell(entry)),
                 ('class="region"', region_flag(entry['region'], versions, text, root)),
                 ('class="state"', f'<span class="status {status_class(status)}">{status_label(status, text)}</span>'),
                 ('class="version"', html.escape(str(entry['version']))),
                 (notes, html.escape(entry.get('notes') or ''))]
        row = ''.join(f'<td {attributes}>{cell}</td>' for attributes, cell in cells)
        rows.append(f'<tr data-status="{entry["status"]}">{row}</tr>')
    return '\n'.join(rows)


def head_tags(site_url, project_url, download_url, version, text, lang):
    """Canonical and language links, link previews and structured data for the page head.

    Without a site URL (a local preview) only the parts that need no address are written.
    """
    tags = [f'<meta property="og:title" content="{html.escape(text["title"])}">',
            f'<meta property="og:description" content="{html.escape(text["description"])}">',
            '<meta property="og:type" content="website">',
            '<meta property="og:site_name" content="TealBios">',
            f'<meta property="og:locale" content="{LANGUAGES[lang]["locale"]}">',
            '<meta name="twitter:card" content="summary_large_image">']
    software = {
        '@context': 'https://schema.org',
        '@type': 'SoftwareApplication',
        'name': 'TealBios',
        'description': text['description'],
        'inLanguage': lang,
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
        url = f'{site_url}/{LANGUAGES[lang]["path"]}'
        tags = [f'<link rel="canonical" href="{url}">',
                *alternate_links(site_url),
                f'<meta property="og:url" content="{url}">',
                f'<meta property="og:image" content="{image}">',
                '<meta property="og:image:width" content="1200">',
                '<meta property="og:image:height" content="630">',
                f'<meta property="og:image:alt" content="{html.escape(text["preview_alt"])}">',
                *tags]
        software['url'] = url
        software['image'] = image
    # Keep "</" out of the script element.
    data = json.dumps(software, indent=2).replace('</', '<\\/')
    tags.append(f'<script type="application/ld+json">\n{data}\n</script>')
    return '\n'.join(tags)


def language_urls(site_url):
    """Each language's page address, then the default's again as x-default."""
    urls = [(code, f'{site_url}/{language["path"]}') for code, language in LANGUAGES.items()]
    return urls + [('x-default', urls[0][1])]


def alternate_links(site_url):
    """Tell search engines about the same page in each language."""
    return [f'<link rel="alternate" hreflang="{code}" href="{url}">'
            for code, url in language_urls(site_url)]


def write_crawler_files(output, site_url):
    """robots.txt and a sitemap of each language's page, which both need the site's address."""
    (output / 'robots.txt').write_text(f'User-agent: *\nAllow: /\n\nSitemap: {site_url}/sitemap.xml\n')
    alternates = ''.join(f'<xhtml:link rel="alternate" hreflang="{code}" href="{url}"/>'
                         for code, url in language_urls(site_url))
    pages = ''.join(f'  <url><loc>{site_url}/{language["path"]}</loc>{alternates}</url>\n'
                    for language in LANGUAGES.values())
    (output / 'sitemap.xml').write_text(
        '<?xml version="1.0" encoding="UTF-8"?>\n'
        '<urlset xmlns="http://www.sitemaps.org/schemas/sitemap/0.9" '
        'xmlns:xhtml="http://www.w3.org/1999/xhtml">\n'
        f'{pages}'
        '</urlset>\n')


def language_link(lang, texts, root):
    """Links from one language's page to the others, each named in its own language."""
    links = []
    for code, language in LANGUAGES.items():
        if code != lang:
            href = f'{root}{language["path"]}' or './'
            links.append(f'<a href="{href}" hreflang="{code}" lang="{code}">'
                         f'{texts[code]["language_name"]}</a>')
    return ''.join(links)


def render_page(template, text, values):
    """Fill the page template with one language's text and the build's values."""
    page_text = {key: value for key, value in text.items() if key not in CODE_KEYS}
    shared = page_text.keys() & values.keys()
    if shared:
        raise ValueError(f'text keys {sorted(shared)} have the names of build values')
    template = Template(template)
    unused = page_text.keys() - set(template.get_identifiers())
    if unused:
        raise ValueError(f'text keys {sorted(unused)} have no placeholder in site/index.html')
    filled = {key: Template(value).substitute(values) for key, value in page_text.items()}
    return template.substitute(values, **filled)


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
    texts = load_text(ROOT / 'site/text')
    versions = asset_versions(ROOT / 'site')
    template = (ROOT / 'site/index.html').read_text(encoding='utf-8')

    if args.output.exists():
        shutil.rmtree(args.output)
    shutil.copytree(ROOT / 'site', args.output, ignore=shutil.ignore_patterns('*.yml', 'text'))
    for lang, language in LANGUAGES.items():
        text = texts[lang]
        root = '../' * language['path'].count('/')
        download_label = text['download']
        if args.version:
            download_label = text['download_version'].format(version=args.version)
        release_date = ''
        if args.date:
            release_date = text['released'].format(date=args.date) + ' · '
        values = {
            'lang': lang,
            'title': html.escape(text['title']),
            'description': html.escape(text['description']),
            'head_tags': head_tags(site_url, project_url, download_url, args.version, text, lang),
            'language_link': language_link(lang, texts, root),
            'compat_emulator': html.escape(emulator),
            'compat_count': len(compat),
            'compat_summary': compat_summary(compat, text),
            'compat_rows': compat_rows(compat, versions, text, lang, root),
            'logo': logo_svg(),
            'download_label': html.escape(download_label),
            'release_date': html.escape(release_date),
            'project_url': project_url,
            'download_url': download_url,
            **{f'asset_{Path(name).stem}_{Path(name).suffix[1:]}': asset_url(name, versions, root)
               for name in ASSETS},
        }
        page = args.output / language['path'] / 'index.html'
        page.parent.mkdir(parents=True, exist_ok=True)
        page.write_text(render_page(template, text, values), encoding='utf-8')
    if site_url:
        write_crawler_files(args.output, site_url)
    print(f'Wrote site to {args.output}')


if __name__ == '__main__':
    main()
