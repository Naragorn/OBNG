#!/usr/bin/env python3
"""The review page of the other Oblivion plugins' Nexus releases (WaterAA, FoliageAA, Oblivion Frame Fixes, Engine
Crash Fixes, Oblivion Always Active), one section each, for Nadi: the films, pictures and charts made for the page, the numbers, the short
description, the description as Nexus shows it (each repository's docs/nexus-description.bbcode) and what is open
(its docs/nexus.md checklist). Written to <out>/index.html with the files it shows copied beside it, for publishing as
an Artifact. The page is English (Nadi 2026-12-06), like the release texts it shows.

Usage: plugins-review-page.py [--media artifacts/release/plugins] [--out artifacts/evidence/plugins-release]
           [--date 2026-12-06]
Per plugin <media>/<Name>/ may hold video/*-preview.mp4, pictures/*.png|jpg, charts/*.png and numbers.html (a table
the analysis wrote). The rendering of BBCode, the checklist and the style are review-page.py's."""
import glob, html, importlib.util, os, re, shutil, sys, time

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.join(HERE, '..', '..')
spec = importlib.util.spec_from_file_location('review_page', os.path.join(HERE, 'review-page.py'))
review = importlib.util.module_from_spec(spec)
spec.loader.exec_module(review)

# name, repository folder beside OBNG, version, one line on what it is (for the page's overview)
PLUGINS = (('WaterAA', 'WaterAA', '1.0', 'Calm reflections on distant water'),
           ('FoliageAA', 'FoliageAA', '1.0', 'Leaves and grass without the shimmer'),
           ('OblivionFrameFixes', 'OblivionFrameFixes', '1.0', 'Four small engine fixes for smoother frames and shorter hitches'),
           ('EngineCrashFixes', 'EngineCrashFixes', '0.1', 'Engine crash fixes, one so far, plus a probe'),
           ('OblivionAlwaysActive', 'OblivionAlwaysActive', '1.0', 'The game keeps running when another window is in front'))


def short_description(page_md):
    """The mod card's line: the quoted lines under General, else the Summary section."""
    quoted = re.findall(r'^> (.*)$', review.section_of(page_md, 'General'), flags=re.M)
    if quoted:
        return ' '.join(line.strip() for line in quoted)
    return ' '.join(review.section_of(page_md, 'Summary (the one line under the title)').split())


def media(folder, out, name):
    """The plugin's media copied to <out>/<name>/..., as (videos, images, numbers table); the paths are the page's."""
    videos = [f'{name}/video/{n}' for n in review.copy(os.path.join(folder, 'video', '*-preview.mp4'), os.path.join(out, name, 'video'))]
    images = []
    for kind in ('pictures', 'charts'):
        for pattern in ('*.png', '*.jpg'):
            images += [f'{name}/{kind}/{n}' for n in review.copy(os.path.join(folder, kind, pattern), os.path.join(out, name, kind))]
    table = os.path.join(folder, 'numbers.html')
    return videos, images, open(table).read() if os.path.exists(table) else ''


def is_flat(path):
    """A film or chart of the flat screen: "-flat" in its name (foliageaa-8x-flat-preview.mp4, cost-2x-flat.png)."""
    return '-flat' in os.path.basename(path)


def split_tables(tables):
    """numbers.html's tables (each under its <h3>) as (VR, flat screen): a table is the flat screen's when its heading
    names one."""
    parts = re.split(r'(?=<h3>)', tables)
    flat = [p for p in parts if 'flat screen' in p.split('</h3>')[0]]
    return ''.join(p for p in parts if p not in flat), ''.join(flat)


def group(title, videos, images, tables, name):
    """One group of a plugin's section (VR or the flat screen): its heading, films, charts and tables; '' when empty."""
    if not (videos or images or tables):
        return ''
    films = ''.join(f'<figure><video controls muted loop playsinline preload="metadata" src="{v}"></video>'
                    f'<figcaption>Left without {name}, right with it. Full quality: <code>artifacts/release/plugins/'
                    f'{v.replace("-preview", "")}</code></figcaption></figure>' for v in videos)
    pictures = ''.join(f'<img src="{i}" alt="{html.escape(os.path.basename(i))}" loading="lazy">' for i in images)
    return ((f'<h3 class="group">{html.escape(title)}</h3>' if title else '') + films +
            (f'<div class="pictures">{pictures}</div>' if pictures else '') + tables)


def section(plugin, media_root, out):
    name, repo, version, line = plugin
    folder = os.path.join(ROOT, '..', repo)
    page_md = open(os.path.join(folder, 'docs', 'nexus.md')).read()
    description = open(os.path.join(folder, 'docs', 'nexus-description.bbcode')).read()
    videos, images, table = media(os.path.join(media_root, name), out, name)
    vr_tables, flat_tables = split_tables(table)
    flat = group('On a flat screen', [v for v in videos if is_flat(v)], [i for i in images if is_flat(i)], flat_tables, name)
    vr = group('In VR' if flat else '', [v for v in videos if not is_flat(v)], [i for i in images if not is_flat(i)], vr_tables, name)
    shown = (vr + flat) or '<p class="note">No films, pictures or numbers yet.</p>'
    return (f'<section id="{name.lower()}"><p class="note">{html.escape(repo)} {version}</p><h2>{html.escape(line)}</h2>{shown}'
            f'<p class="note">Short description for the mod card:</p><p>{html.escape(short_description(page_md))}</p>'
            f'<details><summary>The description as Nexus shows it</summary><div class="text">{review.bbcode(description)}</div></details>'
            f'<h3>Open before publishing</h3><ul class="check">{review.checklist(page_md)}</ul></section>')


def main():
    def opt(flag, default):
        return sys.argv[sys.argv.index(flag) + 1] if flag in sys.argv else default
    media_root = os.path.join(ROOT, opt('--media', 'artifacts/release/plugins'))
    out = os.path.join(ROOT, opt('--out', 'artifacts/evidence/plugins-release'))
    os.makedirs(out, exist_ok=True)
    style = re.search(r'<style>.*?</style>', review.TEMPLATE, flags=re.S).group(0).replace('{{', '{').replace('}}', '}')
    nav = ''.join(f'<a href="#{p[0].lower()}">{p[0]}</a>' for p in PLUGINS)
    body = ''.join(section(p, media_root, out) for p in PLUGINS)
    page = (f'<title>Oblivion Plugin Releases</title>\n<meta name="claude:viewport-fit-sides" content="cover">\n'
            '<link rel="stylesheet" href="https://fonts.googleapis.com/css2?family=Inter:wght@400;500;600&family=Space+Grotesk:wght@500;700&display=swap">\n'
            f'{style}\n<style>{EXTRA}</style>\n<main><header><section><p class="note">As of {opt("--date", time.strftime("%Y-%m-%d"))} · '
            'nothing published yet</p><h1>Nexus releases of the other Oblivion plugins</h1>'
            '<p class="lead">For each plugin: what its page shows, its text, and what is open before publishing. '
            f'Measured on Linux with the Windows mod list, OBVR and OBNG as played.</p><nav class="chips">{nav}</nav></section></header>'
            f'{body}</main>\n')
    with open(os.path.join(out, 'index.html'), 'w') as f:
        f.write(page)
    files = sorted(os.path.relpath(p, out) for p in glob.glob(os.path.join(out, '*', '*', '*')))
    print(os.path.join(out, 'index.html'), len(page), 'bytes;', len(files), 'files beside it')


EXTRA = '''.chips { display: flex; flex-wrap: wrap; gap: 8px; margin-top: 6px }
.chips a { border: 1px solid var(--line); border-radius: 999px; padding: 4px 12px; text-decoration: none; font-size: 0.92rem }
details summary { cursor: pointer; color: var(--with); margin-bottom: 10px }
h3 { font-size: 1.1rem }
h3.group { font-size: 1.35rem; margin-top: 28px; padding-top: 14px; border-top: 1px solid var(--line) }'''

if __name__ == '__main__':
    main()
