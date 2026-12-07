#!/usr/bin/env python3
"""Numbers and charts of the other plugins' Nexus pages, from the runs listed in artifacts/release/plugins/runs.txt
("<name> <run folder>" a line; block-p3.sh and block-p2b.sh write it):

- Oblivion Frame Fixes: framefixes-<off|release>-<round>, OBVR's frame-fixes-ab.txt, read with OBVR's
  tools/frame-fixes-ab.py (its measure(); it wants the capture as OBVR-performance-1, a link to the dated folder is
  made): the first frame after the save's load, the scripts of the second house exit, the frames among the monks.
- WaterAA, FoliageAA at 8x and at 2x: <wateraa|foliage8|foliage2>-cost-<off|on>-<round> (foliage8d: 8x with the
  default passes 2 / 2, since 2026-12-07), the beats from the mark film
  to the mark end (beats.py) and the GPU's load between the same two ticks (gpu/<name>.txt, gpu-load.py).
- The same on a flat screen: <...>-flatcost-<off|on>-<round> (measure-fight.sh FLAT=1), the frames from MangoHud's log
  between the same marks (mangohud.py), under the key <plugin>-flat.

Writes <out>/<Plugin>/numbers.html (a table: the mean over the rounds without and with, the change, each round) and
<out>/<Plugin>/charts/<name>.png (1920 x 1080, a panel a number, charts.py's look).

Usage: plugin-charts.py [--runs artifacts/release/plugins/runs.txt] [--out artifacts/release/plugins] [--hz 90]"""
import collections, glob, html, importlib.util, os, re, statistics, sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.join(HERE, '..', '..')
NAME = re.compile(r'^(framefixes)-(off|release)-(\d+)$|^(wateraa|foliage8d|foliage8|foliage2)-(cost|flatcost)-(off|on)-(\d+)$')


def load(name, path):
    spec = importlib.util.spec_from_file_location(name, path)
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


def group(text):
    """runs.txt's cost rounds as {key: {'off'|'on': [folder, ...] in the rounds' order}}; a line without a folder (a
    run that did not end) and every scout or film run left out."""
    found = collections.defaultdict(lambda: collections.defaultdict(dict))
    for line in text.splitlines():
        parts = line.split()
        match = NAME.match(parts[0]) if parts else None
        if not match or len(parts) < 2 or not parts[1].startswith('artifacts/'):
            continue
        if match.group(1):
            key, side, k = match.group(1, 2, 3)
        else:
            key, kind, side, k = match.group(4, 5, 6, 7)
            key += '-flat' if kind == 'flatcost' else ''
        found[key]['on' if side == 'release' else side][int(k)] = parts[1]
    return {key: {side: [rounds[k] for k in sorted(rounds)] for side, rounds in sides.items()} for key, sides in found.items()}


def mean(values):
    values = [v for v in values if v is not None]
    return statistics.mean(values) if values else None


def change(without, with_):
    if not without or with_ is None:
        return ''
    return f'{100.0 * (with_ - without) / without:+.0f} %'


def fmt(value):
    if value is None:
        return '-'
    return f'{value:.2f}' if abs(value) < 1 else f'{value:.1f}' if abs(value) < 100 else f'{value:.0f}'


def table(rows):
    """rows: (what, unit, [without by round], [with by round]) -> an HTML table, or '' for none."""
    if not rows:
        return ''
    body = ''.join(f'<tr><th>{html.escape(what)} ({html.escape(unit)})</th><td>{fmt(mean(off))}</td><td>{fmt(mean(on))}</td>'
                   f'<td>{change(mean(off), mean(on))}</td><td class="rounds">{" / ".join(fmt(v) for v in off)}</td>'
                   f'<td class="rounds">{" / ".join(fmt(v) for v in on)}</td></tr>' for what, unit, off, on in rows)
    return ('<table class="numbers"><tr><th></th><th>without</th><th>with</th><th>change</th><th>runs without</th><th>runs with</th></tr>'
            f'{body}</table>')


def frame_fixes_rows(sides):
    ab = load('frame_fixes_ab', os.path.join(ROOT, '..', 'OBVR', 'tools', 'frame-fixes-ab.py'))

    def measure(folder):
        path = os.path.join(ROOT, folder)
        link = os.path.join(path, 'OBVR-performance-1')
        dated = sorted(glob.glob(os.path.join(path, 'OBVR-performance-2*-1')))
        if dated and not os.path.exists(link):
            os.symlink(os.path.basename(dated[0]), link)
        return ab.measure(path)
    got = {side: [measure(f) for f in folders] for side, folders in sides.items()}
    return [('First frame after loading the save', 'ms', [r['load frame ms'] for r in got['off']], [r['load frame ms'] for r in got['on']]),
            ('Scripts when leaving the house the second time', 'ms', [r['exit house-2 ms'] for r in got['off']], [r['exit house-2 ms'] for r in got['on']]),
            ('Frame interval among the monks, mean', 'ms', [r['monks interval'] for r in got['off']], [r['monks interval'] for r in got['on']]),
            ('Frame interval among the monks, 95th percentile', 'ms', [r['monks interval95'] for r in got['off']], [r['monks interval95'] for r in got['on']])]


def mark_ticks(text):
    """OBVR.log's marks as {name: tick} (Proton's QueryPerformanceCounter, 100 ns)."""
    return {m: int(t) for m, t in re.findall(r'HandScript: mark (\S+) .*?tick (\d+)\)', text)}


def cost_table(got, flat):
    """got: {'off'|'on': [a round's numbers]} -> the rows. VR: the frame's work and the headset's beats missed (beats.py);
    flat: the frame time and the slowest 1 % (mangohud.py). A number a round lacks is None."""
    pick = lambda side, key: [r.get(key) for r in got.get(side, [])]
    if flat:
        rest = [('Frame time, median', 'ms', 'work_median'), ('Frame time, 99th percentile', 'ms', 'work_p99'),
                ('Slowest 1 % of frames', 'fps', 'low1_fps')]
    else:
        rest = [("A frame's work, median", 'ms', 'work_median'), ("A frame's work, 99th percentile", 'ms', 'work_p99'),
                ('Late beats', '%', 'late_percent')]
    return [(what, unit, pick('off', key), pick('on', key))
            for what, unit, key in [('GPU busy', '%', 'gpu_load_mean'), ('Frames a second', 'fps', 'fps')] + rest]


def cost_rows(sides, hz, gpu_dir, flat):
    beats, gpu = load('beats', os.path.join(HERE, 'beats.py')), load('gpu_load', os.path.join(HERE, 'gpu-load.py'))
    mango = load('mangohud', os.path.join(HERE, 'mangohud.py'))
    names = {folder: name for name, folder in RUN_NAMES.items()}

    def measure(folder):
        path = os.path.join(ROOT, folder)
        if flat:  # MangoHud's frames in wall time; the GPU log is stamped with the monotonic clock the marks count in
            marks, frames, start, _, _ = mango.read_run(path)
            s = mango.summary(mango.stretch(frames, start, marks['film'], marks['end'], list(marks.values())), 1000.0 / hz) or {}
            ticks = mark_ticks(open(os.path.join(path, 'OBVR.log'), errors='ignore').read())
        else:
            ticks, all_beats = beats.read_run(path)
            s = beats.summary(beats.between(all_beats, ticks['film'], ticks['end']), hz) or {}
        gpu_file = os.path.join(gpu_dir, names[folder] + '.txt')
        g = gpu.window(gpu.parse(open(gpu_file).read()), ticks['film'], ticks['end']) if os.path.exists(gpu_file) else {}
        return {**s, **{'gpu_' + k: v for k, v in g.items()}}
    return cost_table({side: [measure(f) for f in folders] for side, folders in sides.items()}, flat)


def chart(rows, title, subtitle, sides, path):
    """A panel a row: the mean without and with as two bars, each round a dot on its bar."""
    charts = load('charts', os.path.join(HERE, 'charts.py'))
    plt = charts.plt
    charts.style()
    fig = plt.figure(figsize=(19.2, 10.8), dpi=100)
    top = charts.heading(fig, title, subtitle)
    colours = ('#e76624', '#338ced')
    x = 0.05
    for (label, colour) in zip(sides, colours):
        fig.patches.append(plt.Rectangle((x, top), 0.012, 0.02, transform=fig.transFigure, color=colour))
        fig.text(x + 0.018, top + 0.001, label, fontsize=22, color=charts.TEXT)
        x += 0.2
    height = (top - 0.1) / len(rows)
    for k, (what, unit, off, on) in enumerate(rows):
        ax = fig.add_axes([0.36, top - 0.04 - (k + 1) * height + 0.02, 0.58, height - 0.05])
        values = [mean(off), mean(on)]
        for y, (value, rounds, colour) in enumerate(zip(values, (off, on), colours)):
            if value is None:
                continue
            ax.barh(y, value, height=0.7, color=colour, zorder=3)
            dots = [v for v in rounds if v is not None]
            ax.scatter(dots, [y] * len(dots), color=charts.TEXT, s=30, zorder=4)
            ax.text(max([value] + dots), y, f'   {fmt(value)} {unit}', va='center', ha='left', fontsize=20, color=charts.TEXT, zorder=5)  # past the dots
        ax.set_yticks([])
        ax.set_ylim(1.6, -0.6)
        ax.set_xlim(0, max([v for v in values if v is not None] + [1e-9]) * 1.35)
        ax.xaxis.grid(True, color=charts.GRID, linewidth=1, zorder=0)
        ax.tick_params(axis='x', labelsize=16)
        fig.text(0.05, top - 0.04 - (k + 0.5) * height + 0.02, what, fontsize=21, color=charts.TEXT, va='center')
    os.makedirs(os.path.dirname(path), exist_ok=True)
    fig.savefig(path)
    plt.close(fig)


PLUGINS = {'framefixes': ('OblivionFrameFixes', 'load', 'Frame Fixes: the first frame after a load', 'Without the fixes,With the fixes'),
           'wateraa': ('WaterAA', 'cost', 'WaterAA in VR: what it costs', 'Without WaterAA,With WaterAA'),
           'foliage8': ('FoliageAA', 'cost-8x', 'FoliageAA in VR, 8x antialiasing', 'Without FoliageAA,With FoliageAA (8 / 4 passes)'),
           'foliage2': ('FoliageAA', 'cost-2x', 'FoliageAA in VR, 2x antialiasing', 'Without FoliageAA,With FoliageAA (2 / 2 passes)'),
           'foliage8d': ('FoliageAA', 'cost-8x-default', 'FoliageAA in VR, 8x antialiasing, default passes', 'Without FoliageAA,With FoliageAA (2 / 2 passes)'),
           'wateraa-flat': ('WaterAA', 'cost-flat', 'WaterAA on a flat screen: what it costs', 'Without WaterAA,With WaterAA'),
           'foliage8-flat': ('FoliageAA', 'cost-8x-flat', 'FoliageAA on a flat screen, 8x antialiasing', 'Without FoliageAA,With FoliageAA (8 / 4 passes)'),
           'foliage2-flat': ('FoliageAA', 'cost-2x-flat', 'FoliageAA on a flat screen, 2x antialiasing', 'Without FoliageAA,With FoliageAA (2 / 2 passes)'),
           'foliage8d-flat': ('FoliageAA', 'cost-8x-default-flat', 'FoliageAA on a flat screen, 8x antialiasing, default passes',
                              'Without FoliageAA,With FoliageAA (2 / 2 passes)')}
SUBTITLE = ('Linux, the Windows mod list (69 plugins), OBVR and OBNG as played, the headset stand-in at 4036 x 3376 an eye and '
            '90 Hz (no SteamVR). Bars: the mean of the rounds; dots: each round.')
SUBTITLE_FLAT = ("Linux, the Windows mod list (69 plugins), OBNG as played, OBVR loaded but drawing nothing; the game's own window "
                 'at 2560 x 1440 with no frame cap, counted with MangoHud. Bars: the mean of the rounds; dots: each round.')
RUN_NAMES = {}


def main():
    def opt(flag, default):
        return sys.argv[sys.argv.index(flag) + 1] if flag in sys.argv else default
    runs_file = os.path.join(ROOT, opt('--runs', 'artifacts/release/plugins/runs.txt'))
    out = os.path.join(ROOT, opt('--out', 'artifacts/release/plugins'))
    hz = float(opt('--hz', '90'))
    text = open(runs_file).read()
    RUN_NAMES.update({p[0]: p[1] for p in (line.split() for line in text.splitlines()) if len(p) > 1})
    tables = collections.defaultdict(str)
    for key, sides in group(text).items():
        if set(sides) != {'off', 'on'}:
            print(f'{key}: only {sorted(sides)} - skipped')
            continue
        plugin, name, title, labels = PLUGINS[key]
        flat = key.endswith('-flat')
        rows = frame_fixes_rows(sides) if key == 'framefixes' else cost_rows(sides, hz, os.path.join(out, 'gpu'), flat)
        chart(rows[:1] if key == 'framefixes' else rows[:3], title, SUBTITLE_FLAT if flat else SUBTITLE, labels.split(','),
              os.path.join(out, plugin, 'charts', name + '.png'))
        tables[plugin] += f'<h3>{html.escape(title)}</h3>' + table(rows)
        for what, unit, off, on in rows:
            print(f'{key:10} {what:50} {fmt(mean(off)):>8} {fmt(mean(on)):>8} {change(mean(off), mean(on)):>7}   {off} {on}')
    for plugin, body in tables.items():
        with open(os.path.join(out, plugin, 'numbers.html'), 'w') as f:
            f.write(body)


if __name__ == '__main__':
    main()
