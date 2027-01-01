#!/usr/bin/env python3
"""The release's numbers and charts from the measuring runs listed in artifacts/release/runs.txt
(tools/release/measure.sh: "release-<place>-<side>-<round> <run folder>" a line for VR, "flat-..." for the flat game).

Writes artifacts/release/numbers.json ({"vr": ..., "flat": ...}: every run's summary by stretch and the mean over the
rounds; VR counted at OBVR's pose wait by tools/release/beats.py, flat from MangoHud's frame log by
tools/release/mangohud.py) and 1920 x 1080 pictures into artifacts/release/charts/: fps.png and frame-time.png (VR, each
place's stretches without OBNG against with it), fps-flat.png and frame-time-flat.png (the flat game), trace-<place>.png
and trace-flat-<place>.png (frames a second over the run, half a second a point).

Usage: charts.py [--runs artifacts/release/runs.txt] [--out artifacts/release] [--hz 90]
Needs matplotlib. Colours: the two series by tools' dataviz check (orange and blue on the dark surface)."""
import collections, importlib.util, json, os, statistics, sys, textwrap

import matplotlib
matplotlib.use('Agg')
import matplotlib.pyplot as plt
from matplotlib import font_manager

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.join(HERE, '..', '..')


def load(name):
    spec = importlib.util.spec_from_file_location(name, os.path.join(HERE, name + '.py'))
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


beats, mangohud = load('beats'), load('mangohud')
FLAT_LIMIT_MS = 1000.0 / 60  # the flat charts' line: 60 frames a second

# The stretches end where every run's capture still records: at 90 frames a second OBVR's capture reaches its record
# limit (262 144 events) after about 103 s, so the harbour's walk counts its first two legs and the ride its middle.
PLACES = collections.OrderedDict([
    ('harbour', ("Anvil harbour, Better Cities", [('standing', 'stand', 'stood'), ('looking round', 's1-y0', 'walk-1-out'), ('walking the pier', 'walk-1-out', 'walk-2-out')])),
    ('market', ("Imperial City, Market District", [('looking round', 's1-y0', 'still'), ('standing', 'still', 'done')])),
    ('ride', ("Gold Road towards Anvil", [('a minute of riding', 'ride-30', 'ride-90')])),
    ('flight', ("Flight round the Imperial City", [('90 s of the flight', 'flight', 'leg-5')])),
    ('waterfront', ("Imperial City Waterfront, Better Cities", [('a flight over every building', 'flight', 'flight-end')])),
    ('bravil-flight', ("Bravil, Better Cities with Open Bravil", [('a flight over every building', 'flight', 'flight-end')])),
    ('gold', ("Gold Road, three stops", [('looking round and walking', 's1', 'done')])),
    ('fight', ("Tutorial dungeon, a fight", [('the fight', 'arrived', 'done')])),
])
SIDES = collections.OrderedDict([('alone', ('Without OBNG', '#e76624')), ('obng', ('With OBNG', '#338ced'))])
SURFACE, TEXT, DIM, GRID = '#191919', '#efefef', '#9c9c9c', '#2e2e2e'


def opt(name, default):
    return sys.argv[sys.argv.index(name) + 1] if name in sys.argv else default


def mean_of(summaries):
    """The mean of each number over the rounds' summaries (None when no round has the stretch)."""
    summaries = [s for s in summaries if s]
    return {k: round(statistics.mean(s[k] for s in summaries), 2) for k in summaries[0]} if summaries else None


def read_vr(run, hz):
    """(marks as ticks, beats, the summary of a stretch of beats) of a VR run."""
    marks, all_beats = beats.read_run(run)
    return marks, all_beats, lambda stretch: beats.summary(stretch, hz)


def read_flat(run, hz):
    """The same of a flat run: MangoHud's frames as beats of their own length (wall time in 100 ns), the picture
    windows after the marks left out."""
    marks, frames, start, _, _ = mangohud.read_run(run)
    walls = list(marks.values())
    kept = [{'tick': (start + t) * 1e7, 'beat': ms, 'render': ms, 'update': 0.0} for t, ms in frames
            if not any(mangohud.PICTURE_AFTER[0] <= start + t - m <= mangohud.PICTURE_AFTER[1] for m in walls)]
    return ({m: w * 1e7 for m, w in marks.items()}, kept,
            lambda stretch: mangohud.summary([b['beat'] for b in stretch], FLAT_LIMIT_MS))


def collect(runs_file, hz, kind='release'):
    """{place: {side: {'runs': [folder], 'rounds': [{stretch: summary}], 'mean': {stretch: summary}, 'series': [...]}}}
    of the runs named <kind>-<place>-<side>-<round>."""
    read = read_flat if kind == 'flat' else read_vr
    found = collections.defaultdict(lambda: collections.defaultdict(list))
    for line in open(runs_file):
        parts = line.split()
        if len(parts) == 2 and parts[0].startswith(kind + '-'):
            _, place, side, _ = parts[0].split('-', 3)
            found[place][side].append(parts[1])
    out = {}
    for place, (title, stretches) in PLACES.items():
        if place not in found:
            continue
        out[place] = {'title': title, 'stretches': [s[0] for s in stretches], 'sides': {}}
        for side in SIDES:
            rounds, series = [], []
            for run in found[place].get(side, []):
                marks, all_beats, summarise = read(os.path.join(ROOT, run), hz)
                if any(a not in marks or b not in marks for _, a, b in stretches):
                    print(f'{run}: marks missing, left out')
                    continue
                rounds.append({name: summarise(beats.between(all_beats, marks[a], marks[b])) for name, a, b in stretches})
                for name, a, b in stretches:  # a capture that ends inside a stretch (its record limit, its duration)
                    inside = beats.between(all_beats, marks[a], marks[b])
                    if not inside or inside[-1]['tick'] < marks[b] - 3e7:
                        print(f'{run}: the capture ends inside "{name}" - CHECK THE STRETCH')
                first, last = marks[stretches[0][1]], marks[stretches[-1][2]]
                series.append(beats.series(beats.between(all_beats, first, last), first))
            if rounds:
                out[place]['sides'][side] = {'runs': found[place][side], 'rounds': rounds, 'series': series[-1],
                                             'mean': {name: mean_of([r[name] for r in rounds]) for name, _, _ in stretches}}
        marks, _, _ = read(os.path.join(ROOT, found[place][next(iter(found[place]))][-1]), hz)
        origin = marks.get(stretches[0][1], 0)
        out[place]['bounds'] = [round((marks[a] - origin) / 1e7, 1) for _, a, _ in stretches if a in marks]
    return out


def style():
    for weight in ('Regular', 'Medium', 'SemiBold', 'Bold'):
        path = f'/usr/share/fonts/OTF/SpaceGrotesk-{weight}.otf'
        if os.path.exists(path):
            font_manager.fontManager.addfont(path)
    plt.rcParams.update({'font.family': ['Space Grotesk', 'DejaVu Sans'], 'font.size': 22, 'text.color': TEXT, 'axes.labelcolor': DIM,
                         'xtick.color': DIM, 'ytick.color': TEXT, 'axes.edgecolor': GRID, 'figure.facecolor': SURFACE, 'axes.facecolor': SURFACE,
                         'savefig.facecolor': SURFACE, 'axes.spines.top': False, 'axes.spines.right': False, 'axes.spines.left': False})


def heading(fig, title, subtitle):
    """The title and the subtitle (wrapped to the picture's width); returns where the legend goes."""
    fig.text(0.05, 0.93, title, fontsize=44, fontweight='bold', color=TEXT)
    lines = textwrap.wrap(subtitle, 115)
    for k, line in enumerate(lines):
        fig.text(0.05, 0.882 - 0.032 * k, line, fontsize=21, color=DIM)
    return 0.83 - 0.032 * (len(lines) - 1)


def legend(fig, y=0.83):
    x = 0.05
    for name, colour in SIDES.values():
        fig.patches.append(plt.Rectangle((x, y), 0.012, 0.02, transform=fig.transFigure, color=colour))
        fig.text(x + 0.018, y + 0.001, name, fontsize=22, color=TEXT)
        x += 0.16


def bars(numbers, key, title, subtitle, limit, limit_label, unit, path):
    """A place a group, a stretch a pair of bars; the limit (the headset's rate, a frame's time) as a dashed line."""
    places = [(place, data) for place, data in numbers.items() if all(s in data['sides'] for s in SIDES)]
    fig = plt.figure(figsize=(19.2, 10.8), dpi=100)
    ax = fig.add_axes([0.20, 0.08, 0.75, 0.68])
    legend(fig, heading(fig, title, subtitle))
    height, gap, y, ticks = 0.36, 0.04, 0.0, []
    top = max([limit] + [data['sides'][side]['mean'][stretch][key] for _, data in places for stretch in data['stretches'] for side in SIDES])
    for place, data in places:
        ax.text(0, y - 0.12, data['title'], fontsize=22, fontweight='semibold', color=TEXT, va='bottom', ha='left')
        y += 0.38
        for stretch in data['stretches']:
            for k, (side, (_, colour)) in enumerate(SIDES.items()):
                value = data['sides'][side]['mean'][stretch][key]
                at = y + k * (height + gap)
                ax.barh(at, value, height=height, color=colour, zorder=3)
                label = f'{value:.0f}' if unit == 'fps' else f'{value:.1f}'
                inside = value > 0.2 * top
                ax.text(value, at, f'{label}  ' if inside else f'  {label}', va='center', ha='right' if inside else 'left', fontsize=21,
                        fontweight='medium', color='#ffffff' if inside else TEXT, zorder=6,
                        bbox=dict(facecolor=colour, edgecolor='none', pad=1) if inside else None)
            ticks.append((y + (height + gap) / 2, stretch))
            y += 2 * (height + gap) + 0.22
        y += 0.42
    ax.axvline(limit, color=TEXT, linestyle=(0, (6, 5)), linewidth=2, zorder=5)
    right = limit > 0.7 * top
    ax.text(limit, -0.78, f'{limit_label}  ' if right else f'  {limit_label}', ha='right' if right else 'left', va='center', fontsize=20, color=TEXT)
    ax.set_yticks([t for t, _ in ticks])
    ax.set_yticklabels([label for _, label in ticks], fontsize=21, color=DIM)
    ax.tick_params(axis='y', length=0, pad=14)
    ax.set_ylim(y - 0.5, -1.05)
    ax.set_xlim(0, top * 1.08)
    ax.set_xlabel(unit, fontsize=20)
    ax.xaxis.grid(True, color=GRID, linewidth=1, zorder=0)
    ax.set_axisbelow(True)
    fig.savefig(path)
    plt.close(fig)


def trace(place, data, hz, path, flat=False):
    """Frames a second over the run. VR: capped at the headset's rate, its line dashed. Flat: uncapped, a line at 60."""
    fig = plt.figure(figsize=(19.2, 10.8), dpi=100)
    ax = fig.add_axes([0.07, 0.11, 0.86, 0.66])
    if flat:
        heading(fig, f'{data["title"]}, flat: frames per second over the run', 'Each point is half a second, 2560 x 1440, no frame cap. Higher is better.')
    else:
        heading(fig, f'{data["title"]}: frames per second over the run', 'Each point is half a second. The headset wants 90; a dip is a stutter you feel.')
    legend(fig)
    ref = 60.0 if flat else hz
    top = max([ref] + [r[1] for side in data['sides'].values() for r in side['series']]) if flat else hz
    for side, (name, colour) in SIDES.items():
        if side in data['sides']:
            rows = data['sides'][side]['series']
            ax.plot([r[0] for r in rows], [min(r[1], top) for r in rows], color=colour, linewidth=2.5, zorder=3, solid_joinstyle='round')
    head = top * 1.12
    for at, stretch in zip(data['bounds'], data['stretches']):
        ax.axvline(at, color=GRID, linewidth=1.5, zorder=1)
        ax.text(at, head - 0.01 * head, f' {stretch}', fontsize=20, color=DIM, va='top')
    ax.axhline(ref, color=DIM, linestyle=(0, (6, 5)), linewidth=2, zorder=2)
    ax.set_ylim(0, head)
    ax.set_xlim(left=0)
    ax.set_ylabel('frames per second', fontsize=20)
    ax.set_xlabel('seconds', fontsize=20)
    ax.yaxis.grid(True, color=GRID, linewidth=1, zorder=0)
    ax.tick_params(axis='y', colors=DIM)
    fig.savefig(path)
    plt.close(fig)


def main():
    out, hz = os.path.join(ROOT, opt('--out', 'artifacts/release')), float(opt('--hz', '90'))
    runs = os.path.join(ROOT, opt('--runs', 'artifacts/release/runs.txt'))
    numbers, flat = collect(runs, hz), collect(runs, hz, 'flat')
    os.makedirs(os.path.join(out, 'charts'), exist_ok=True)
    json.dump({'vr': numbers, 'flat': flat}, open(os.path.join(out, 'numbers.json'), 'w'), indent=1)
    style()
    if flat:
        flat_conditions = 'Oblivion (2006) on a monitor at 2560 x 1440, no frame cap, 108 plugins in the load order, view distances at the top, Ryzen 7 7800X3D, RTX 4090'
        bars(flat, 'fps', 'Frames per second on a monitor', flat_conditions, 60.0, '60 fps', 'fps', os.path.join(out, 'charts', 'fps-flat.png'))
        bars(flat, 'work_median', 'Time for one frame on a monitor (shorter is better)', flat_conditions, FLAT_LIMIT_MS, '16.7 ms: 60 fps',
             'milliseconds', os.path.join(out, 'charts', 'frame-time-flat.png'))
        for place, data in flat.items():
            trace(place, data, hz, os.path.join(out, 'charts', f'trace-flat-{place}.png'), flat=True)
            for stretch in data['stretches']:
                cells = [(lambda m: f"{m['fps']:6.1f} fps, {m['work_median']:5.2f} ms (p99 {m['work_p99']:5.1f}), 1 % low {m['low1_fps']:6.1f} fps"
                          if m else 'no run')(data['sides'].get(side, {}).get('mean', {}).get(stretch)) for side in SIDES]
                print(f'flat {place:8} {stretch:22} | ' + ' | '.join(cells))
    conditions = 'Oblivion (2006) with OBVR at a Pimax Dream Air\'s picture size (4036 x 3376 an eye) and 90 Hz, 108 plugins in the load order, view distances at the top'
    bars(numbers, 'fps', 'Frames per second in VR', conditions, hz, f'the headset\'s {hz:.0f}', 'fps', os.path.join(out, 'charts', 'fps.png'))
    bars(numbers, 'work_median', 'Time the game needs for one frame (shorter is better)', conditions, 1000.0 / hz,
         f'{1000.0 / hz:.1f} ms: one frame at {hz:.0f} Hz', 'milliseconds', os.path.join(out, 'charts', 'frame-time.png'))
    for place, data in numbers.items():
        trace(place, data, hz, os.path.join(out, 'charts', f'trace-{place}.png'))
        for stretch in data['stretches']:
            cells = []
            for side in SIDES:
                m = data['sides'].get(side, {}).get('mean', {}).get(stretch)
                cells.append(f"{m['fps']:5.1f} fps, {m['work_median']:5.2f} ms (p99 {m['work_p99']:5.1f}), late {m['late_percent']:5.1f} %, longest {m['longest']:6.1f} ms" if m else 'no run')
            print(f'{place:8} {stretch:26} | ' + ' | '.join(cells))


if __name__ == '__main__':
    main()
