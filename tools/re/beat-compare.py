#!/usr/bin/env python3
"""Two OBVR profiler captures side by side, by the beat's parts (tools/re/beat-profile.py: the render from the pose
wait's end to the present's end, the update from there to the next pose wait): the render sampler's samples by
Oblivion.exe function (the export's function starts) or module, in ms a beat for each capture, sorted by what the
first has more of. For a place that misses the beat against one that keeps it (Nadi's Windows captures: the ring
OBVR writes at a save or at the quit). Frames delivered behind a menu are left out.

Usage: beat-compare.py <capture A> <capture B> <export functions dir> [--top 30] [--names re/symbols]"""
import bisect, collections, csv, glob, os, sys


def opt(name, default):
    return sys.argv[sys.argv.index(name) + 1] if name in sys.argv else default


A, B, export = sys.argv[1:4]
TOP = int(opt('--top', '30'))
root = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..')
starts = sorted(int(os.path.basename(p)[2:-2], 16) for p in glob.glob(os.path.join(export, '0x*.c')))
names = {}
for path in glob.glob(os.path.join(root, 're/symbols/*.csv')):
    for row in csv.reader(open(path, errors='ignore')):
        if len(row) > 1 and row[0].lower().startswith('0x'):
            try:
                names.setdefault(int(row[0], 16), row[1])
            except ValueError:
                pass


def profile(cap):
    world = {int(r['present_id']) for r in csv.DictReader(open(os.path.join(cap, 'frames.csv'))) if r['delivered_mode'] != 'live_menu'}
    events = collections.defaultdict(list)
    for r in csv.DictReader(open(os.path.join(cap, 'cpu_events.csv'))):
        if r['event_type'] == 'poses_wait' and int(r['present_id']) not in world:
            continue
        if r['event_type'] in ('poses_wait', 'present'):
            events[r['event_type']].append((int(r['start_tick']), int(r['end_tick'])))
    waits, presents = sorted(events['poses_wait']), sorted(events['present'])
    present_starts = [s for s, _ in presents]
    spans = []
    for (w0s, w0e), (w1s, _) in zip(waits, waits[1:]):
        i = bisect.bisect_left(present_starts, w0e)
        if i >= len(presents) or presents[i][0] >= w1s or w1s - w0s > 600000:  # a gap of 60 ms: a menu's frames between
            continue
        spans += [(w0e, presents[i][1], 'render'), (presents[i][1], w1s, 'update')]
    spans.sort()
    span_starts = [s[0] for s in spans]
    pages = {int(r['page'], 16): r['module'] for r in csv.DictReader(open(os.path.join(cap, 'samples-modules.csv')))}
    counts = {'render': collections.Counter(), 'update': collections.Counter()}
    ticks = []
    for r in csv.DictReader(open(os.path.join(cap, 'samples.csv'))):
        t, eip = int(r['tick']), int(r['eip'], 16)
        ticks.append(t)
        j = bisect.bisect_right(span_starts, t) - 1
        if j < 0 or t > spans[j][1]:
            continue
        if 0x00401000 <= eip < 0x00A28000:
            key = starts[bisect.bisect_right(starts, eip) - 1]
            key = f"0x{key:08X} {names.get(key, '')}"[:44]
        else:
            key = pages.get(eip >> 16, f"page {eip >> 16:04X}")
        counts[spans[j][2]][key] += 1
    interval = (max(ticks) - min(ticks)) / (len(ticks) - 1) / 1e4
    beats = len(spans) // 2
    return {part: {k: v * interval / beats for k, v in c.items()} for part, c in counts.items()}, beats


(a, beats_a), (b, beats_b) = profile(A), profile(B)
print(f"A {os.path.basename(os.path.normpath(A))} ({beats_a} beats) against B {os.path.basename(os.path.normpath(B))} ({beats_b} beats), ms a beat")
for part in ('render', 'update'):
    ta, tb = sum(a[part].values()), sum(b[part].values())
    print(f"== the {part}: A {ta:.2f}, B {tb:.2f}, A more by {ta - tb:+.2f}")
    keys = sorted(set(a[part]) | set(b[part]), key=lambda k: a[part].get(k, 0) - b[part].get(k, 0), reverse=True)
    for k in keys[:TOP]:
        print(f"   {k:44s} A {a[part].get(k, 0):6.3f}  B {b[part].get(k, 0):6.3f}  {a[part].get(k, 0) - b[part].get(k, 0):+6.3f}")
    less = [k for k in keys[::-1][:5] if a[part].get(k, 0) - b[part].get(k, 0) < -0.02]
    for k in less:
        print(f"   {k:44s} A {a[part].get(k, 0):6.3f}  B {b[part].get(k, 0):6.3f}  {a[part].get(k, 0) - b[part].get(k, 0):+6.3f}")
