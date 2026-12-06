#!/usr/bin/env python3
"""The release's review page for Nadi: everything a release brings on one page - the films, the numbers and charts,
the screenshots, the Nexus text, the archive and what is open - written to <out>/index.html with the files it shows
copied beside it (charts/, pictures/, video/), for publishing as an Artifact. The page's own words are German (it is
Nadi's page); the release's texts are shown as written.

Usage: review-page.py [--release artifacts/release] [--out artifacts/evidence/<date>-nexus-release]
Reads <release>/numbers.json, charts/*.png, pictures/*.jpg, video/*-preview.mp4, dist/*.sha256 and
docs/nexus-description.bbcode, docs/nexusmods-page.md (its short description and its checklist)."""
import glob, html, json, os, re, shutil, sys, time, zipfile

ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..')
SIDES = (('alone', 'ohne OBNG'), ('obng', 'mit OBNG'))
STRETCH = {'standing': 'stehend', 'looking round': 'umsehen', 'walking the pier': 'den Steg entlang', 'a minute of riding': 'eine Minute Ritt',
           'looking round and walking': 'umsehen und gehen', 'the fight': 'der Kampf'}
FILM_NOTE = {'vr': ', VR: links ohne OBNG, rechts mit. In Echtzeit abgespielt, darunter die Bildrate des jeweiligen Laufs.',
             'flat': ', normaler Bildschirm: links ohne OBNG, rechts mit. In Echtzeit aufgenommen, darunter die Zahlen aus MangoHuds Protokoll des jeweiligen Laufs.'}
VIDEO = {'harbour': 'Anvil, Hafen mit Better Cities', 'market': 'Kaiserstadt, Marktviertel', 'ride': 'Goldstraße Richtung Anvil'}


def bbcode(text):
    """Nexus BBCode as HTML: size, b, i, url, list and code, nothing else."""
    out = html.escape(text)
    out = re.sub(r'\[size=5\]\[b\](.*?)\[/b\]\[/size\]', r'<h3 class="bb-title">\1</h3>', out)
    out = re.sub(r'\[size=4\]\[b\](.*?)\[/b\]\[/size\]', r'<h4>\1</h4>', out)
    out = re.sub(r'\[b\](.*?)\[/b\]', r'<strong>\1</strong>', out, flags=re.S)
    out = re.sub(r'\[i\](.*?)\[/i\]', r'<em>\1</em>', out, flags=re.S)
    out = re.sub(r'\[url=(.*?)\](.*?)\[/url\]', r'<a href="\1">\2</a>', out)
    out = re.sub(r'\[list=1\](.*?)\[/list\]', lambda m: '<ol>' + items(m.group(1)) + '</ol>', out, flags=re.S)
    out = re.sub(r'\[list\](.*?)\[/list\]', lambda m: '<ul>' + items(m.group(1)) + '</ul>', out, flags=re.S)
    blocks = [b.strip() for b in re.split(r'\n\s*\n', out) if b.strip()]
    return '\n'.join(b if b.startswith(('<h', '<ul', '<ol')) else '<p>' + b.replace('\n', '<br>') + '</p>' for b in split_blocks(blocks))


def items(body):
    return ''.join(f'<li>{part.strip()}</li>' for part in body.split('[*]') if part.strip())


def split_blocks(blocks):
    """A heading directly followed by a list or text in the same block: one element each."""
    for block in blocks:
        for piece in re.split(r'(<h[34][^>]*>.*?</h[34]>|<ul>.*?</ul>|<ol>.*?</ol>)', block, flags=re.S):
            if piece.strip():
                yield piece.strip()


def number(value, digits=1):
    return f'{value:.{digits}f}'.replace('.', ',')


def table(numbers, flat=False):
    """Without and with OBNG a stretch a row. VR: frames a second, the frame's work, late beats; flat: frames a second,
    the frame time, the 1 % low."""
    rows = []
    for place, data in numbers.items():
        if not all(side in data['sides'] for side, _ in SIDES):
            continue
        for stretch in data['stretches']:
            a, b = (data['sides'][side]['mean'][stretch] for side, _ in SIDES)
            last = (f'<td>{number(a["low1_fps"], 0)}</td><td class="with">{number(b["low1_fps"], 0)}</td>' if flat else
                    f'<td>{number(a["late_percent"])} %</td><td class="with">{number(b["late_percent"])} %</td>')
            rows.append(f'<tr><th scope="row">{html.escape(data["title"])}<span>{STRETCH.get(stretch, stretch)}</span></th>'
                        f'<td>{number(a["fps"], 0)}</td><td class="with">{number(b["fps"], 0)}</td>'
                        f'<td>{number(a["work_median"])}</td><td class="with">{number(b["work_median"])}</td>' + last + '</tr>')
    third = '1 % langsamste Bilder (fps)' if flat else 'verpasste Takte'
    return ('<div class="scroll"><table><thead><tr><th rowspan="2">Ort</th><th colspan="2">Bilder pro Sekunde</th><th colspan="2">Zeit für ein Bild (ms)</th>'
            f'<th colspan="2">{third}</th></tr><tr><th>ohne</th><th>mit</th><th>ohne</th><th>mit</th><th>ohne</th><th>mit</th></tr></thead><tbody>'
            + ''.join(rows) + '</tbody></table></div>')


def section_of(markdown, heading):
    found = re.search(rf'^## {re.escape(heading)}\n(.*?)(?=^## |\Z)', markdown, flags=re.S | re.M)
    return found.group(1).strip() if found else ''


def checklist(markdown):
    lines = re.findall(r'^- \[( |x)\] (.*?)(?=^- \[|\Z)', section_of(markdown, 'Publishing checklist'), flags=re.S | re.M)
    return ''.join(f'<li class="{"done" if mark == "x" else "open"}">{html.escape(" ".join(text.split()))}</li>' for mark, text in lines)


def copy(pattern, target):
    os.makedirs(target, exist_ok=True)
    names = []
    for path in sorted(glob.glob(pattern)):
        shutil.copy(path, target)
        names.append(os.path.basename(path))
    return names


def main():
    def opt(name, default):
        return sys.argv[sys.argv.index(name) + 1] if name in sys.argv else default
    release = os.path.join(ROOT, opt('--release', 'artifacts/release'))
    out = os.path.join(ROOT, opt('--out', 'artifacts/evidence/nexus-release'))
    both = json.load(open(os.path.join(release, 'numbers.json')))
    numbers, flat = both.get('vr', both), both.get('flat', {})
    page_md = open(os.path.join(ROOT, 'docs/nexusmods-page.md')).read()
    description = open(os.path.join(ROOT, 'docs/nexus-description.bbcode')).read()
    charts = copy(os.path.join(release, 'charts', '*.png'), os.path.join(out, 'charts'))
    pictures = copy(os.path.join(release, 'pictures', '*.jpg'), os.path.join(out, 'pictures'))
    videos = copy(os.path.join(release, 'video', '*-preview.mp4'), os.path.join(out, 'video'))
    short = ' '.join(line.lstrip('> ').strip() for line in re.findall(r'^> .*$', section_of(page_md, 'General'), flags=re.M))
    sums = ''.join(open(p).read() for p in sorted(glob.glob(os.path.join(release, 'dist', '*.sha256'))))
    archives = sorted(glob.glob(os.path.join(release, 'dist', '*.zip')))
    inside = [f'{i.filename} ({i.file_size:,} Bytes)'.replace(',', '.') for i in zipfile.ZipFile(archives[-1]).infolist()] if archives else []
    harbour = numbers.get('harbour', {}).get('sides', {})
    hero = ''
    if all(side in harbour for side, _ in SIDES):
        a, b = harbour['alone']['mean']['standing'], harbour['obng']['mean']['standing']
        hero = (f'<div class="figures"><div><b>{number(a["fps"], 0)} → {number(b["fps"], 0)}</b><span>Bilder pro Sekunde im Hafen von Anvil</span></div>'
                f'<div><b>{number(a["work_median"])} → {number(b["work_median"])} ms</b><span>Zeit für ein Bild, bei 11,1 ms Budget</span></div>'
                f'<div><b>{number(a["late_percent"], 0)} % → {number(b["late_percent"])} %</b><span>verpasste Takte des Headsets</span></div></div>')
    video_html = ''.join(
        f'<figure><video controls muted loop playsinline preload="metadata" src="video/{name}"></video>'
        f'<figcaption>{VIDEO.get(name.split("-")[0], name)}{FILM_NOTE["flat" if "-flat" in name else "vr"]}'
        f' Volle Qualität: <code>artifacts/release/video/{name.replace("-preview", "")}</code></figcaption></figure>' for name in videos)
    chart_order = sorted((n for n in charts if 'flat' not in n), key=lambda n: (not n.startswith('fps'), not n.startswith('frame'), n))
    chart_html = ''.join(f'<img src="charts/{name}" alt="Diagramm {name}" loading="lazy">' for name in chart_order)
    flat_order = sorted((n for n in charts if 'flat' in n), key=lambda n: (not n.startswith('fps'), not n.startswith('frame'), n))
    flat_html = (FLAT.format(table=table(flat, flat=True), charts=''.join(f'<img src="charts/{n}" alt="Diagramm {n}" loading="lazy">' for n in flat_order))
                 if flat else '')
    picture_html = ''.join(f'<img src="pictures/{name}" alt="Screenshot {name}" loading="lazy">' for name in pictures)
    page = TEMPLATE.format(date=opt('--date', time.strftime('%d.%m.%Y')), flat=flat_html, hero=hero, videos=video_html or '<p class="note">Noch kein Film.</p>', table=table(numbers), charts=chart_html,
                           pictures=picture_html or '<p class="note">Noch keine Bilder.</p>', short=html.escape(short), description=bbcode(description),
                           inside=''.join(f'<li><code>{html.escape(i)}</code></li>' for i in inside), sums=html.escape(sums), checklist=checklist(page_md))
    os.makedirs(out, exist_ok=True)
    with open(os.path.join(out, 'index.html'), 'w') as f:
        f.write(page)
    files = [os.path.join(folder, name) for folder, names in (('charts', charts), ('pictures', pictures), ('video', videos)) for name in names]
    json.dump(files, open(os.path.join(out, 'files.json'), 'w'), indent=1)
    print(os.path.join(out, 'index.html'), f'{len(page)} bytes;', len(files), 'files beside it,',
          sum(os.path.getsize(os.path.join(out, f)) for f in files) // 1024, 'KiB')


TEMPLATE = '''<title>OBNG Nexus-Release</title>
<meta name="claude:viewport-fit-sides" content="cover">
<link rel="stylesheet" href="https://fonts.googleapis.com/css2?family=Inter:wght@400;500;600&family=Space+Grotesk:wght@500;700&display=swap">
<style>
/* One column of release material in reading order: films, numbers, pictures, the page's text, the archive, what is open. */
:root {{ --bg: #191919; --panel: #212325; --line: #33373b; --fg: #efefef; --dim: #a3a8ae; --without: #e76624; --with: #338ced; --open: #e9b44c;
  --display: "Space Grotesk", "Segoe UI", system-ui, sans-serif; --body: "Inter", "Segoe UI", system-ui, sans-serif; --mono: ui-monospace, "JetBrains Mono", Consolas, monospace;
  color-scheme: dark }}
@media (prefers-color-scheme: light) {{ :root:not([data-theme="dark"]) {{ --bg: #f6f6f4; --panel: #ffffff; --line: #d9dadb; --fg: #1b1c1d; --dim: #5d6368;
  --without: #c9531a; --with: #1f6fd0; --open: #9a6a00; color-scheme: light }} }}
:root[data-theme="light"] {{ --bg: #f6f6f4; --panel: #ffffff; --line: #d9dadb; --fg: #1b1c1d; --dim: #5d6368; --without: #c9531a; --with: #1f6fd0; --open: #9a6a00;
  color-scheme: light }}
body {{ background: var(--bg); color: var(--fg); font: 16px/1.55 var(--body); padding-block: 40px 72px;
  padding-left: max(16px, env(safe-area-inset-left, 0px)); padding-right: max(16px, env(safe-area-inset-right, 0px)) }}
main {{ max-width: 1120px; margin: 0 auto; display: flex; flex-direction: column; gap: 56px }}
section {{ display: flex; flex-direction: column; gap: 18px; min-width: 0 }}
h1, h2, h3, h4 {{ font-family: var(--display); margin: 0; text-wrap: balance }}
h1 {{ font-size: clamp(2rem, 5vw, 3.1rem); font-weight: 700; line-height: 1.05 }}
h2 {{ font-size: 1.55rem; font-weight: 700 }}
p {{ margin: 0; max-width: 68ch }}
.lead {{ font-size: 1.12rem; color: var(--dim) }}
.note {{ color: var(--dim); font-size: 0.92rem }}
code {{ font-family: var(--mono); font-size: 0.86em; overflow-wrap: anywhere }}
.figures {{ display: grid; grid-template-columns: repeat(auto-fit, minmax(230px, 1fr)); gap: 24px; border-block: 1px solid var(--line); padding-block: 22px }}
.figures b {{ display: block; font: 700 1.9rem/1.1 var(--display); font-variant-numeric: tabular-nums }}
.figures span {{ color: var(--dim); font-size: 0.92rem }}
figure {{ margin: 0; display: flex; flex-direction: column; gap: 8px }}
video, section > img, .charts img {{ width: 100%; max-width: 100%; height: auto; border-radius: 6px; background: #000; display: block }}
figcaption {{ color: var(--dim); font-size: 0.9rem; max-width: 80ch }}
.charts {{ display: flex; flex-direction: column; gap: 16px }}
.pictures {{ display: grid; grid-template-columns: repeat(auto-fit, minmax(300px, 1fr)); gap: 12px }}
.pictures img {{ width: 100%; height: auto; border-radius: 4px; display: block }}
.scroll {{ overflow-x: auto }}
table {{ border-collapse: collapse; width: 100%; font-variant-numeric: tabular-nums; min-width: 640px }}
th, td {{ padding: 9px 12px; border-bottom: 1px solid var(--line); text-align: right; font-weight: 400 }}
thead th {{ color: var(--dim); font-size: 0.82rem; font-weight: 500; text-align: right }}
thead th:first-child, tbody th {{ text-align: left }}
tbody th span {{ display: block; color: var(--dim); font-size: 0.86rem }}
td.with {{ color: var(--with); font-weight: 600 }}
.text {{ background: var(--panel); border: 1px solid var(--line); border-radius: 8px; padding: 26px clamp(16px, 4vw, 34px); display: flex; flex-direction: column; gap: 12px; min-width: 0 }}
.text h3.bb-title {{ font-size: 1.35rem }}
.text h4 {{ font-size: 1.05rem; margin-top: 10px }}
.text ul, .text ol, .files {{ margin: 0; padding-left: 1.2em; display: flex; flex-direction: column; gap: 5px; max-width: 72ch }}
a {{ color: var(--with) }}
a:focus-visible {{ outline: 2px solid var(--with); outline-offset: 2px }}
pre {{ margin: 0; font: 0.82rem/1.5 var(--mono); overflow-x: auto; color: var(--dim) }}
.check {{ list-style: none; margin: 0; padding: 0; display: flex; flex-direction: column; gap: 10px; max-width: 80ch }}
.check li {{ padding-left: 30px; position: relative }}
.check li::before {{ content: ""; position: absolute; left: 0; top: 0.28em; width: 14px; height: 14px; border: 2px solid var(--open); border-radius: 3px }}
.check li.done::before {{ background: var(--with); border-color: var(--with) }}
</style>
<main>
<header>
<section>
<p class="note">OBNG 0.1.0 · Stand {date} · noch nichts veröffentlicht</p>
<h1>Der erste Nexus-Release von OBNG, zum Durchsehen</h1>
<p class="lead">Filme, Zahlen, Bilder, der Seitentext und das Paket, für VR und für den normalen Bildschirm. Gemessen auf Linux, so wie du spielst: Windows-Modliste und -Einstellungen, ohne Walkers-DLL, VR in der Bildgröße der Dream Air bei 90 Hz.</p>
{hero}
</section>
</header>
<section><h2>Filme</h2>{videos}</section>
<section><h2>Zahlen in VR</h2>
<p>„Ohne OBNG“ heißt: OBNG.dll aus dem Spiel genommen, OBVR zeichnet jedes Auge einzeln. „Mit“ ist die verteilte OBNG.dll mit deinen Einstellungen.</p>
{table}
<div class="charts">{charts}</div></section>
{flat}
<section><h2>Bilder</h2><div class="pictures">{pictures}</div></section>
<section><h2>Seitentext</h2>
<p class="note">Kurzbeschreibung für die Mod-Karte:</p><p>{short}</p>
<p class="note">Beschreibung, so wie sie aus <code>docs/nexus-description.bbcode</code> auf Nexus erscheint:</p>
<div class="text">{description}</div></section>
<section><h2>Paket</h2>
<ul class="files">{inside}</ul>
<pre>{sums}</pre></section>
<section><h2>Offen vor dem Veröffentlichen</h2><ul class="check">{checklist}</ul></section>
</main>
'''

FLAT = '''<section><h2>Zahlen am Monitor (flat)</h2>
<p>Das Spiel in seinem eigenen Fenster bei 2560 x 1440 ohne Bildratenbegrenzung, gezählt mit MangoHud. OBVR ist geladen, zeichnet aber nichts (der Harness braucht es zum Steuern); ein Lauf ganz ohne OBVR.dll fehlt noch.</p>
{table}
<div class="charts">{charts}</div></section>'''

if __name__ == '__main__':
    main()
