#!/usr/bin/env python3
"""The review page of the other Oblivion plugins' Nexus releases (WaterAA, FoliageAA, Oblivion Frame Fixes, Engine
Crash Fixes, Oblivion Always Active), one section each, for Nadi: the films, pictures and charts made for the page, the numbers, the short
description, the description as Nexus shows it (each repository's docs/nexus-description.bbcode) and what is open
(its docs/nexus.md checklist). Written to <out>/index.html with the files it shows copied beside it, for publishing as
an Artifact. The page's own words are German (Nadi's page); the release texts are shown as written.

Usage: plugins-review-page.py [--media artifacts/release/plugins] [--out artifacts/evidence/plugins-release]
           [--date 06.12.2026]
Per plugin <media>/<Name>/ may hold video/*-preview.mp4, pictures/*.png|jpg, charts/*.png and numbers.html (a table
the analysis wrote). The rendering of BBCode, the checklist and the style are review-page.py's."""
import glob, html, importlib.util, os, re, shutil, sys, time

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.join(HERE, '..', '..')
spec = importlib.util.spec_from_file_location('review_page', os.path.join(HERE, 'review-page.py'))
review = importlib.util.module_from_spec(spec)
spec.loader.exec_module(review)

# name, repository folder beside OBNG, version, one line on what it is (German, for the page's overview)
PLUGINS = (('WaterAA', 'WaterAA', '1.0', 'Ruhige Spiegelungen auf fernem Wasser'),
           ('FoliageAA', 'FoliageAA', '1.0', 'Blätter und Gras ohne Flimmern'),
           ('OblivionFrameFixes', 'OblivionFrameFixes', '1.0', 'Vier kleine Engine-Fixes für ruhigere Bilder und kürzere Hänger'),
           ('EngineCrashFixes', 'EngineCrashFixes', '0.1', 'Abstürze der Engine behoben, einer bisher, dazu eine Sonde'),
           ('OblivionAlwaysActive', 'OblivionAlwaysActive', '1.0', 'Das Spiel läuft weiter, wenn ein anderes Fenster vorne ist'))


def short_description(page_md):
    """The mod card's line: the quoted lines under General, else the Summary section."""
    quoted = re.findall(r'^> (.*)$', review.section_of(page_md, 'General'), flags=re.M)
    if quoted:
        return ' '.join(line.strip() for line in quoted)
    return ' '.join(review.section_of(page_md, 'Summary (the one line under the title)').split())


def media(folder, out, name):
    """The plugin's media copied to <out>/<name>/..., as (videos, images, numbers table)."""
    videos = review.copy(os.path.join(folder, 'video', '*-preview.mp4'), os.path.join(out, name, 'video'))
    images = []
    for kind in ('pictures', 'charts'):
        for pattern in ('*.png', '*.jpg'):
            images += [f'{kind}/{n}' for n in review.copy(os.path.join(folder, kind, pattern), os.path.join(out, name, kind))]
    table = os.path.join(folder, 'numbers.html')
    return videos, images, open(table).read() if os.path.exists(table) else ''


def section(plugin, media_root, out):
    name, repo, version, line = plugin
    folder = os.path.join(ROOT, '..', repo)
    page_md = open(os.path.join(folder, 'docs', 'nexus.md')).read()
    description = open(os.path.join(folder, 'docs', 'nexus-description.bbcode')).read()
    videos, images, table = media(os.path.join(media_root, name), out, name)
    video_html = ''.join(f'<figure><video controls muted loop playsinline preload="metadata" src="{name}/video/{v}"></video>'
                         f'<figcaption>Links ohne {name}, rechts mit. Volle Qualität: <code>artifacts/release/plugins/{name}/video/'
                         f'{v.replace("-preview", "")}</code></figcaption></figure>' for v in videos)
    image_html = ''.join(f'<img src="{name}/{i}" alt="{html.escape(i)}" loading="lazy">' for i in images)
    shown = (video_html + (f'<div class="pictures">{image_html}</div>' if image_html else '') + table) or \
        '<p class="note">Noch keine Filme, Bilder oder Zahlen.</p>'
    return (f'<section id="{name.lower()}"><p class="note">{html.escape(repo)} {version}</p><h2>{html.escape(line)}</h2>{shown}'
            f'<p class="note">Kurzbeschreibung für die Mod-Karte:</p><p>{html.escape(short_description(page_md))}</p>'
            f'<details><summary>Beschreibung, so wie sie auf Nexus erscheint</summary><div class="text">{review.bbcode(description)}</div></details>'
            f'<h3>Offen vor dem Veröffentlichen</h3><ul class="check">{review.checklist(page_md)}</ul></section>')


def main():
    def opt(flag, default):
        return sys.argv[sys.argv.index(flag) + 1] if flag in sys.argv else default
    media_root = os.path.join(ROOT, opt('--media', 'artifacts/release/plugins'))
    out = os.path.join(ROOT, opt('--out', 'artifacts/evidence/plugins-release'))
    os.makedirs(out, exist_ok=True)
    style = re.search(r'<style>.*?</style>', review.TEMPLATE, flags=re.S).group(0).replace('{{', '{').replace('}}', '}')
    nav = ''.join(f'<a href="#{p[0].lower()}">{p[0]}</a>' for p in PLUGINS)
    body = ''.join(section(p, media_root, out) for p in PLUGINS)
    page = (f'<title>Plugin-Releases</title>\n<meta name="claude:viewport-fit-sides" content="cover">\n'
            '<link rel="stylesheet" href="https://fonts.googleapis.com/css2?family=Inter:wght@400;500;600&family=Space+Grotesk:wght@500;700&display=swap">\n'
            f'{style}\n<style>{EXTRA}</style>\n<main><header><section><p class="note">Stand {opt("--date", time.strftime("%d.%m.%Y"))} · '
            'noch nichts veröffentlicht</p><h1>Nexus-Releases der anderen Oblivion-Plugins</h1>'
            '<p class="lead">Je Plugin: was die Seite zeigt, ihr Text und was vor dem Veröffentlichen offen ist. '
            f'Gemessen auf Linux mit der Windows-Modliste, OBVR und OBNG wie gespielt.</p><nav class="chips">{nav}</nav></section></header>'
            f'{body}</main>\n')
    with open(os.path.join(out, 'index.html'), 'w') as f:
        f.write(page)
    files = sorted(os.path.relpath(p, out) for p in glob.glob(os.path.join(out, '*', '*', '*')))
    print(os.path.join(out, 'index.html'), len(page), 'bytes;', len(files), 'files beside it')


EXTRA = '''.chips { display: flex; flex-wrap: wrap; gap: 8px; margin-top: 6px }
.chips a { border: 1px solid var(--line); border-radius: 999px; padding: 4px 12px; text-decoration: none; font-size: 0.92rem }
details summary { cursor: pointer; color: var(--with); margin-bottom: 10px }
h3 { font-size: 1.1rem }'''

if __name__ == '__main__':
    main()
