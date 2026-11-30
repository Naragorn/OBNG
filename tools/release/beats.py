#!/usr/bin/env python3
"""A run's headset beats for the release's numbers, from OBVR's capture (cpu_events.csv) and its marks (OBVR.log).

The headset's beat is the end of OBVR's pose wait: the wait returns once a period. Between two wait ends a frame
does its render (to the present's end) and the next frame its update (to the next wait's start); their sum is the
frame's work. A beat is late when two wait ends are more than 1.5 periods apart (tools/re/ride-frame-split.py, the
same counting). Left out: frames drawn behind a menu, and the beats 0.8 - 2.6 s after every mark (the harness's
picture of the game window costs one or two beats there).

Usage: beats.py <run folder> [--from MARK] [--to MARK] [--hz 90] [--json]
As a module: read_run, beats, summary, series."""
import bisect, collections, csv, glob, json, os, re, statistics, sys

TICKS_PER_SECOND = 1e7  # the capture's qpc_frequency under Proton and on Windows (manifest.json)


def beats(waits, presents, menu_starts=(), marks=(), skip_pictures=True):
    """waits, presents: sorted (start, end) ticks; menu_starts: sorted present starts of frames behind a menu;
    marks: mark ticks. Returns one dict a beat: tick (the wait's end), beat, render, update in ms."""
    present_starts = [s for s, _ in presents]
    out = []
    for (_, end0), (start1, end1) in zip(waits, waits[1:]):
        if skip_pictures and any(0.8e7 <= end0 - m <= 2.6e7 for m in marks):
            continue
        i = bisect.bisect_left(present_starts, end0)
        if i >= len(presents) or presents[i][0] >= start1:
            continue
        j = bisect.bisect_left(menu_starts, presents[i][0] - 1000)
        if j < len(menu_starts) and abs(menu_starts[j] - presents[i][0]) < 1000:
            continue
        done = presents[i][1]
        out.append({'tick': end0, 'beat': (end1 - end0) / 1e4, 'render': (done - end0) / 1e4, 'update': (start1 - done) / 1e4})
    return out


def between(all_beats, first, last):
    return [b for b in all_beats if first <= b['tick'] <= last]


def percentile(values, share):
    ordered = sorted(values)
    return ordered[min(len(ordered) - 1, int(share * len(ordered)))]


def summary(stretch, hz):
    """The numbers of a stretch of beats: frames a second as delivered (frames over the time they took), the work's
    median and 99th percentile, the longest beat, the share of late beats."""
    if not stretch:
        return None
    period = 1000.0 / hz
    work = [b['render'] + b['update'] for b in stretch]
    total = sum(b['beat'] for b in stretch)
    return {'frames': len(stretch), 'seconds': round(total / 1000.0, 2), 'fps': round(len(stretch) * 1000.0 / total, 1),
            'work_median': round(statistics.median(work), 2), 'work_p99': round(percentile(work, 0.99), 2),
            'render_median': round(statistics.median(b['render'] for b in stretch), 2),
            'update_median': round(statistics.median(b['update'] for b in stretch), 2),
            'longest': round(max(b['beat'] for b in stretch), 1),
            'late_percent': round(100.0 * sum(b['beat'] > 1.5 * period for b in stretch) / len(stretch), 2)}


def series(stretch, origin, step=0.5):
    """Windows of `step` seconds from the tick `origin`: [seconds, frames a second, the work's median, the longest
    beat]; a window without a beat (one frame longer than the window) carries the beat that covers it."""
    windows = collections.defaultdict(list)
    for b in stretch:
        windows[int((b['tick'] - origin) / TICKS_PER_SECOND / step)].append(b)
    out, last = [], None
    if not windows:
        return out
    for k in range(min(windows), max(windows) + 1):
        inside = windows.get(k)
        if inside:
            total = sum(b['beat'] for b in inside)
            last = [round(len(inside) * 1000.0 / total, 1), round(statistics.median(b['render'] + b['update'] for b in inside), 2),
                    round(max(b['beat'] for b in inside), 1)]
        out.append([round(k * step, 2)] + last)
    return out


def read_run(run, skip_pictures=True):
    """(marks {name: tick}, beats) of a run folder."""
    caps = [c for c in sorted(glob.glob(os.path.join(run, 'OBVR-performance-*'))) if os.path.isdir(c) and not c.endswith('-report')]
    if not caps:
        sys.exit(f'no capture in {run}')
    cap = caps[-1]
    marks = {m: int(t) for m, t in re.findall(r'HandScript: mark (\S+) .*?tick (\d+)\)', open(os.path.join(run, 'OBVR.log'), errors='ignore').read())}
    events = collections.defaultdict(list)
    for row in csv.DictReader(open(os.path.join(cap, 'cpu_events.csv'))):
        if row['event_type'] in ('poses_wait', 'present'):
            events[row['event_type']].append((int(row['start_tick']), int(row['end_tick'])))
    menu = sorted(int(r['start_tick']) for r in csv.DictReader(open(os.path.join(cap, 'frames.csv'))) if r['delivered_mode'] == 'live_menu')
    return marks, beats(sorted(events['poses_wait']), sorted(events['present']), menu, list(marks.values()), skip_pictures)


def main():
    def opt(name, default):
        return sys.argv[sys.argv.index(name) + 1] if name in sys.argv else default
    marks, all_beats = read_run(sys.argv[1])
    first, last = marks.get(opt('--from', ''), 0), marks.get(opt('--to', ''), 1 << 62)
    result = summary(between(all_beats, first, last), float(opt('--hz', '90')))
    if '--json' in sys.argv:
        print(json.dumps(result))
    elif result:
        print(f"{result['frames']} frames in {result['seconds']} s: {result['fps']} a second, work {result['work_median']} ms median "
              f"(render {result['render_median']}, update {result['update_median']}), p99 {result['work_p99']}, longest beat "
              f"{result['longest']} ms, {result['late_percent']} % late; marks: {' '.join(marks)}")
    else:
        print('no beats in the stretch; marks:', ' '.join(marks))


if __name__ == '__main__':
    main()
