#!/usr/bin/env python3
"""The release's review page for Nadi: everything a release brings on one page - the films, the numbers and charts,
the screenshots, the Nexus text, the archive and what is open - written to <out>/index.html with the files it shows
copied beside it (charts/, pictures/, video/), for publishing as an Artifact. The page is English (Nadi 2026-12-06),
like the release's texts it shows.

Usage: review-page.py [--release artifacts/release] [--out artifacts/evidence/<date>-nexus-release]
Reads <release>/numbers.json, runs.txt (the flight's runs, for the stutters counted a run), charts/*.png,
pictures/*.jpg, video/*-preview.mp4, dist/*.sha256 and docs/nexus-description.bbcode, docs/nexusmods-page.md (its
short description and its checklist), docs/travel-stutters-left.md (what is left and what it would take)."""
import glob, html, importlib.util, json, os, re, shutil, sys, time, zipfile

ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..')
SIDES = (('alone', 'without OBNG'), ('obng', 'with OBNG'))
FILM_NOTE = {'vr': ', VR: left without OBNG, right with it. Played in real time, each run\'s frame rate below.',
             'flat': ', flat screen: left without OBNG, right with it. Recorded in real time, the numbers of each run\'s MangoHud log below.'}
VIDEO = {'harbour': 'Anvil harbour with Better Cities', 'market': 'Imperial City, Market District', 'ride': 'The Gold Road towards Anvil',
         'flight': 'Flight round the Imperial City'}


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
    return f'{value:.{digits}f}'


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
            rows.append(f'<tr><th scope="row">{html.escape(data["title"])}<span>{html.escape(stretch)}</span></th>'
                        f'<td>{number(a["fps"], 0)}</td><td class="with">{number(b["fps"], 0)}</td>'
                        f'<td>{number(a["work_median"])}</td><td class="with">{number(b["work_median"])}</td>' + last + '</tr>')
    third = 'slowest 1 % of frames (fps)' if flat else 'late beats'
    return ('<div class="scroll"><table><thead><tr><th rowspan="2">Place</th><th colspan="2">Frames a second</th><th colspan="2">Time for a frame (ms)</th>'
            f'<th colspan="2">{third}</th></tr><tr><th>without</th><th>with</th><th>without</th><th>with</th><th>without</th><th>with</th></tr></thead><tbody>'
            + ''.join(rows) + '</tbody></table></div>')


def module(name):
    spec = importlib.util.spec_from_file_location(name, os.path.join(os.path.dirname(os.path.abspath(__file__)), name + '.py'))
    mod = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(mod)
    return mod


def flight_stutters(release):
    """The flight's runs of <release>/runs.txt: a row a screen with each run's stutters (frames of 33.3 ms or more
    between the marks flight and leg-5) and its longest frame, without and with OBNG. '' when there is no such run."""
    runs = collections_of(os.path.join(release, 'runs.txt'))
    beats, mango = module('beats'), module('mangohud')
    rows = []
    for kind, label in (('release', 'VR, 90 Hz'), ('flat', 'Flat screen, no cap')):
        cells = []
        for side, _ in SIDES:
            counts = []
            for run in runs.get((kind, side), []):
                folder = os.path.join(ROOT, run)
                try:
                    if kind == 'flat':
                        marks, frames, start, _, _ = mango.read_run(folder)
                        ms = [f for t, f in frames if marks['flight'] <= start + t <= marks['leg-5']]
                    else:
                        marks, all_beats = beats.read_run(folder)[:2]
                        ms = [b['beat'] for b in beats.between(all_beats, marks['flight'], marks['leg-5'])]
                except (KeyError, OSError, ValueError):
                    continue
                if ms:
                    counts.append((sum(x >= 33.3 for x in ms), max(ms)))
            cells.append(counts)
        if all(cells):
            rows.append(f'<tr><th scope="row">{label}</th>'
                        f'<td>{", ".join(str(c) for c, _ in cells[0])}</td><td class="with">{", ".join(str(c) for c, _ in cells[1])}</td>'
                        f'<td>{", ".join(number(m, 0) for _, m in cells[0])}</td><td class="with">{", ".join(number(m, 0) for _, m in cells[1])}</td></tr>')
    if not rows:
        return ''
    return ('<div class="scroll"><table><thead><tr><th rowspan="2">Flight round the Imperial City, 90 s</th><th colspan="2">Stutters a flight (frames of 33.3 ms or more)</th>'
            '<th colspan="2">Longest frame a flight (ms)</th></tr><tr><th>without</th><th>with</th><th>without</th><th>with</th></tr></thead><tbody>'
            + ''.join(rows) + '</tbody></table></div>')


def collections_of(runs_file):
    """{(kind, side): [run folder]} of the flight's measuring runs."""
    out = {}
    if os.path.exists(runs_file):
        for line in open(runs_file):
            parts = line.split()
            if len(parts) == 2 and re.fullmatch(r'(release|flat)-flight-(alone|obng)-\w+', parts[0]):
                kind, _, side, _ = parts[0].split('-', 3)
                out.setdefault((kind, side), []).append(parts[1])
    return out


def markdown(text):
    """A small part of Markdown as HTML: ## headings, paragraphs, - lists, | tables |, `code` and **bold**."""
    def inline(t):
        t = html.escape(t)
        t = re.sub(r'`(.+?)`', r'<code>\1</code>', t)
        return re.sub(r'\*\*(.+?)\*\*', r'<strong>\1</strong>', t)
    out = []
    for block in re.split(r'\n\s*\n', text.strip()):
        lines = block.strip().split('\n')
        if lines[0].startswith('# '):
            continue  # the document's own title: the page has its heading
        if lines[0].startswith('## '):
            out.append(f'<h3>{inline(lines[0][3:])}</h3>')
            lines = lines[1:]
            if not lines:
                continue
        if all(l.lstrip().startswith('|') for l in lines):
            rows = [[c.strip() for c in l.strip().strip('|').split('|')] for l in lines if not re.fullmatch(r'[\s|:-]+', l)]
            head = ''.join(f'<th>{inline(c)}</th>' for c in rows[0])
            body = ''.join('<tr>' + ''.join(f'<td>{inline(c)}</td>' for c in r) + '</tr>' for r in rows[1:])
            out.append(f'<div class="scroll"><table class="prose"><thead><tr>{head}</tr></thead><tbody>{body}</tbody></table></div>')
        elif all(l.startswith(('- ', '  ')) for l in lines):
            items_ = re.split(r'^- ', '\n'.join(lines), flags=re.M)[1:]
            out.append('<ul class="files">' + ''.join(f'<li>{inline(" ".join(i.split()))}</li>' for i in items_) + '</ul>')
        else:
            out.append(f'<p>{inline(" ".join(lines))}</p>')
    return '\n'.join(out)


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
    left_path = os.path.join(ROOT, 'docs/travel-stutters-left.md')
    left = markdown(open(left_path).read()) if os.path.exists(left_path) else ''
    stutters = flight_stutters(release)
    description = open(os.path.join(ROOT, 'docs/nexus-description.bbcode')).read()
    charts = copy(os.path.join(release, 'charts', '*.png'), os.path.join(out, 'charts'))
    pictures = copy(os.path.join(release, 'pictures', '*.jpg'), os.path.join(out, 'pictures'))
    videos = copy(os.path.join(release, 'video', '*-preview.mp4'), os.path.join(out, 'video'))
    short = ' '.join(line.lstrip('> ').strip() for line in re.findall(r'^> .*$', section_of(page_md, 'General'), flags=re.M))
    sums = ''.join(open(p).read() for p in sorted(glob.glob(os.path.join(release, 'dist', '*.sha256'))))
    archives = sorted(glob.glob(os.path.join(release, 'dist', '*.zip')))
    inside = [f'{i.filename} ({i.file_size:,} bytes)' for i in zipfile.ZipFile(archives[-1]).infolist()] if archives else []
    harbour = numbers.get('harbour', {}).get('sides', {})
    hero = ''
    if all(side in harbour for side, _ in SIDES):
        a, b = harbour['alone']['mean']['standing'], harbour['obng']['mean']['standing']
        hero = (f'<div class="figures"><div><b>{number(a["fps"], 0)} → {number(b["fps"], 0)}</b><span>frames a second in Anvil harbour</span></div>'
                f'<div><b>{number(a["work_median"])} → {number(b["work_median"])} ms</b><span>time for a frame, of an 11.1 ms budget</span></div>'
                f'<div><b>{number(a["late_percent"], 0)} % → {number(b["late_percent"])} %</b><span>beats of the headset missed</span></div></div>')
    video_html = ''.join(
        f'<figure><video controls muted loop playsinline preload="metadata" src="video/{name}"></video>'
        f'<figcaption>{VIDEO.get(name.split("-")[0], name)}{FILM_NOTE["flat" if "-flat" in name else "vr"]}'
        f' Full quality: <code>artifacts/release/video/{name.replace("-preview", "")}</code></figcaption></figure>' for name in videos)
    chart_order = sorted((n for n in charts if 'flat' not in n), key=lambda n: (not n.startswith('fps'), not n.startswith('frame'), n))
    chart_html = ''.join(f'<img src="charts/{name}" alt="Chart {name}" loading="lazy">' for name in chart_order)
    flat_order = sorted((n for n in charts if 'flat' in n), key=lambda n: (not n.startswith('fps'), not n.startswith('frame'), n))
    flat_html = (FLAT.format(table=table(flat, flat=True), charts=''.join(f'<img src="charts/{n}" alt="Chart {n}" loading="lazy">' for n in flat_order))
                 if flat else '')
    picture_html = ''.join(f'<img src="pictures/{name}" alt="Screenshot {name}" loading="lazy">' for name in pictures)
    page = TEMPLATE.format(date=opt('--date', time.strftime('%Y-%m-%d')), flat=flat_html, hero=hero, videos=video_html or '<p class="note">No film yet.</p>', table=table(numbers), charts=chart_html,
                           pictures=picture_html or '<p class="note">No pictures yet.</p>', short=html.escape(short), description=bbcode(description),
                           stutters=STUTTERS.format(table=stutters) if stutters else '', left=LEFT.format(text=left) if left else '',
                           inside=''.join(f'<li><code>{html.escape(i)}</code></li>' for i in inside), sums=html.escape(sums), checklist=checklist(page_md))
    os.makedirs(out, exist_ok=True)
    with open(os.path.join(out, 'index.html'), 'w') as f:
        f.write(page)
    files = [os.path.join(folder, name) for folder, names in (('charts', charts), ('pictures', pictures), ('video', videos)) for name in names]
    json.dump(files, open(os.path.join(out, 'files.json'), 'w'), indent=1)
    print(os.path.join(out, 'index.html'), f'{len(page)} bytes;', len(files), 'files beside it,',
          sum(os.path.getsize(os.path.join(out, f)) for f in files) // 1024, 'KiB')


TEMPLATE = '''<title>OBNG Nexus Release</title>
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
table.prose th, table.prose td {{ text-align: left; vertical-align: top }}
.text h3 {{ font-size: 1.15rem; margin-top: 10px }}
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
<p class="note">OBNG 0.1.0 · as of {date} · nothing published yet</p>
<h1>OBNG's first Nexus release, for review</h1>
<p class="lead">Films, numbers, pictures, the page text and the package, for VR and for a flat screen. Measured on Linux the way the game is played: the Windows mod list and settings, no Walkers DLL, VR at the Dream Air's picture size and 90 Hz.</p>
{hero}
</section>
</header>
<section><h2>Films</h2>{videos}</section>
<section><h2>Numbers in VR</h2>
<p>"Without OBNG" means OBNG.dll taken out of the game, so OBVR draws each eye on its own. "With" is the OBNG.dll of the package, with the settings as played.</p>
{table}
<div class="charts">{charts}</div></section>
{flat}
{stutters}
{left}
<section><h2>Pictures</h2><div class="pictures">{pictures}</div></section>
<section><h2>Page text</h2>
<p class="note">Short description for the mod card:</p><p>{short}</p>
<p class="note">The description as Nexus shows it, from <code>docs/nexus-description.bbcode</code>:</p>
<div class="text">{description}</div></section>
<section><h2>Package</h2>
<ul class="files">{inside}</ul>
<pre>{sums}</pre></section>
<section><h2>Open before publishing</h2><ul class="check">{checklist}</ul></section>
</main>
'''

STUTTERS = '''<section><h2>Stutters on the flight</h2>
<p>A stutter is a frame of 33.3 ms or more: in the headset at 90 Hz the picture stands for three beats. Counted in the flight's first 90 s, a number a run.</p>
{table}</section>'''

LEFT = '''<section><h2>What is left, and what it would take</h2>
<div class="text">{text}</div></section>'''

FLAT = '''<section><h2>Numbers on a flat screen</h2>
<p>The game in its own window at 2560 x 1440 with no frame rate cap, counted with MangoHud. OBVR is loaded but draws nothing (the harness needs it to drive the game); a run without OBVR.dll at all is still missing.</p>
{table}
<div class="charts">{charts}</div></section>'''

if __name__ == '__main__':
    main()
