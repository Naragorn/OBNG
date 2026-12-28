#!/usr/bin/env python3
"""A run's beats from OBVR's capture (cpu_events.csv), counted at OBVR's pose wait, between two marks of its hand
script - by default a ride's (obng-profile-ride-anvil*.txt: "ride" to "ride-120", the crossings at 6.35 s + 11.79 s k
after "ride"; the crossings are attributed only then).

The headset's beat is the pose wait's end: the wait returns once a period. Between two waits a frame does its render
(from the wait's end to the present's end) and the next frame its update (from there to the next wait). A beat is
missed only when the two together run past the next beat - then the two wait ends are two periods apart. A present
that comes late within the period is no missed beat: the next frame's present comes as much earlier (the beats stay
regular), so counting the presents' intervals (as this tool did before 2026-11-25, 15:40) overstates the misses.

The harness takes a picture of the game's window at every mark (a gamescope screenshot when headless): about 1.4 s
after the mark the game loses one or two beats to it (measured 2026-11-25 in the rides and the fight's hold, every
mark). --skip-pictures leaves out the beats from 0.8 to 2.6 s after every mark - the instrument's, not the game's.

Usage: ride-frame-split.py <run folder>... [--from MARK] [--to MARK] [--skip-pictures] [--lines N] [--samples <dir>]
  --from, --to  the stretch (default ride, ride-120); e.g. --from arrived --to done for the fight's hold. Several
             stretches as lists of the same length, counted together: --from s1,s2 --to s1-walk,s2-walk (the times
             printed are from the first --from mark)
  --lines    how many of the missed beats to list per run (default: all)
  --birds    summarize [Probe] BirdSounds=1 calls ending in retained work intervals (requires SlowCalls=1)
  --hz N     use the configured headset rate instead of inferring it from the median interval
  --skip-after N   exclude beats overlapping the first N seconds after each mark, including the mark itself
  --samples  name what the render sampler caught in each missed beat's render and update, Oblivion.exe by the
             export's function starts, other code by module"""
import bisect, collections, csv, glob, math, os, re, statistics as st, sys


def opt(name, default):
    return sys.argv[sys.argv.index(name) + 1] if name in sys.argv else default


CROSSINGS = [6.35 + 11.79 * k for k in range(10)]


FROMS, TOS = opt('--from', 'ride').split(','), opt('--to', 'ride-120').split(',')
if len(FROMS) != len(TOS):
    sys.exit('--from and --to need as many marks each')
RIDE = FROMS == ['ride']
SKIP = '--skip-pictures' in sys.argv


def positive(name):
    if name not in sys.argv:
        return None
    try:
        value = float(opt(name, ''))
    except (ValueError, IndexError):
        sys.exit(f'{name} needs a positive number')
    if not math.isfinite(value) or value <= 0:
        sys.exit(f'{name} needs a positive number')
    return value


HZ = positive('--hz')
AFTER = positive('--skip-after')
if SKIP and AFTER:
    sys.exit('choose either --skip-pictures or --skip-after')


def capture(run):
    legacy = os.path.join(run, 'OBVR-performance-1-5')
    if os.path.isfile(os.path.join(legacy, 'cpu_events.csv')):
        return legacy
    files = glob.glob(os.path.join(glob.escape(run), 'OBVR-performance-*', 'cpu_events.csv'))
    if len(files) != 1:
        sys.exit(f'{run}: expected one performance capture, found {len(files)}')
    return os.path.dirname(files[0])


def picture(start, end, marks):
    if AFTER:
        return any(start < m + AFTER * 1e7 and end > m for m in marks)
    return SKIP and any(0.8e7 <= start - m <= 2.6e7 for m in marks)


def at_crossing(t):
    return RIDE and any(-0.2 <= t - at <= 0.8 for at in CROSSINGS)


def read(run):
    cap = capture(run)
    marks = {m: int(t) for m, t in re.findall(r'HandScript: mark (\S+) .*?tick (\d+)\)', open(os.path.join(run, 'OBVR.log'), errors='ignore').read())}
    events = collections.defaultdict(list)
    for row in csv.DictReader(open(os.path.join(cap, 'cpu_events.csv'))):
        events[row['event_type']].append((int(row['start_tick']), int(row['end_tick'])))
    waits, presents = sorted(events['poses_wait']), sorted(events['present'])
    present_starts = [s for s, _ in presents]
    # frames.csv has a row a present (the same start within a few ticks): delivered_mode live_menu is a frame drawn
    # behind a menu, the world paused - not the game's play, left out like the pictures' beats.
    frames = sorted((int(r['start_tick']), r['delivered_mode']) for r in csv.DictReader(open(os.path.join(cap, 'frames.csv'))))
    frame_starts = [s for s, _ in frames]
    stretches = [(marks[a], marks[b]) for a, b in zip(FROMS, TOS)]
    beats, skipped, menu = [], 0, 0
    for (_, end0), (start1, end1) in zip(waits, waits[1:]):
        if not any(a <= end0 <= b for a, b in stretches):
            continue
        if picture(end0, end1, marks.values()):
            skipped += 1
            continue
        i = bisect.bisect_left(present_starts, end0)
        if i >= len(presents) or presents[i][0] >= start1:
            continue
        j = bisect.bisect_left(frame_starts, presents[i][0] - 1000)
        if j < len(frames) and frames[j][1] == 'live_menu' and abs(frames[j][0] - presents[i][0]) < 1000:
            menu += 1
            continue
        done = presents[i][1]
        beats.append({'t': (end0 - stretches[0][0]) / 1e7, 'beat': (end1 - end0) / 1e4, 'render': (done - end0) / 1e4,
                      'update': (start1 - done) / 1e4, 'ticks': (end0, done, start1)})
    return cap, beats, skipped, menu, sum(b - a for a, b in stretches) / 1e7


def bird_sounds(run, beats):
    path = os.path.join(run, 'plugin-logs', 'OBNG.log')
    if not os.path.isfile(path):
        sys.exit(f'{path} missing')
    with open(path, errors='replace') as log:
        lines = [line.strip() for line in log if line.startswith('BirdSound: ')]
    if not any(line.endswith(' installed') for line in lines):
        sys.exit(f'{run} has no installed BirdSounds probe')
    starts = [b['ticks'][0] for b in beats]
    rows = []
    for line in lines:
        if line.startswith('BirdSound: WAV buffer probe '):
            continue
        if line.startswith('BirdSound: dropped '):
            sys.exit(f'{run} has incomplete bird records ({line})')
        m = re.fullmatch(r'BirdSound: end (\d+) folder \w+ source (\w+) total ([\d.]+) pick ([\d.]+) '
                         r'open ([\d.]+) create ([\d.]+) copy ([\d.]+) ms', line)
        if not m:
            sys.exit(f'{run} has an unreadable bird record ({line})')
        end = int(m[1])
        i = bisect.bisect_right(starts, end) - 1
        if i >= 0 and end <= beats[i]['ticks'][2]:
            rows.append((m[2], *map(float, m.groups()[2:])))
    print(f'  bird calls ending in retained work intervals {len(rows)}')
    if not rows:
        return
    print('    source counts ' + ', '.join(f'{k} {v}' for k, v in sorted(collections.Counter(r[0] for r in rows).items())))
    for index, name in enumerate(('total', 'pick', 'open', 'create', 'copy'), 1):
        times = [r[index] for r in rows]
        print(f'    {name} mean / max {st.mean(times):.4f} / {max(times):.4f} ms')


def sampler(cap, export):
    starts = sorted(int(os.path.basename(p)[2:-2], 16) for p in glob.glob(os.path.join(export, '0x*.c')))
    pages = {int(r['page'], 16): r['module'] for r in csv.DictReader(open(os.path.join(cap, 'samples-modules.csv')))}
    samples = sorted((int(r['tick']), int(r['eip'], 16), r['in_pass'] == '1') for r in csv.DictReader(open(os.path.join(cap, 'samples.csv'))))
    ticks = [s[0] for s in samples]

    def name(eip):
        if 0x00400000 <= eip < 0x00A30000:
            i = bisect.bisect_right(starts, eip) - 1
            return f"0x{starts[i]:08X}" if i >= 0 else f"0x{eip:08X}"
        return pages.get(eip >> 16, f"page {eip >> 16:04X}")

    def caught(a, b):
        got = collections.Counter(name(eip) + ('*' if in_pass else '') for _, eip, in_pass in samples[bisect.bisect_left(ticks, a):bisect.bisect_left(ticks, b)])
        return ', '.join(f"{k} {v}" for k, v in got.most_common(4))
    return caught


export = opt('--samples', '')
for run in [a for a in sys.argv[1:] if os.path.isdir(a) and a != export]:
    cap, beats, skipped, menu, length = read(run)
    if not beats:
        sys.exit(f'{run}: no complete beats left in the selected window')
    period = 1000 / HZ if HZ else st.median(b['beat'] for b in beats)
    work = sorted(b['render'] + b['update'] for b in beats)
    missed = [b for b in beats if b['beat'] > period * 1.5]
    print(f"{os.path.basename(os.path.normpath(run))}: {len(beats)} beats of {period:.2f} ms in the capture{f' ({skipped} left out after the pictures)' if SKIP or AFTER else ''}{f' ({menu} behind a menu left out)' if menu else ''}, "
          f"from {beats[0]['t']:.1f} to {beats[-1]['t']:.1f} s ({len(FROMS)} stretch{'es' if len(FROMS) > 1 else ''} of {length:.1f} s); between two waits a render and an "
          f"update of {st.median(work):.2f} ms (median), p99 {work[int(len(work) * 0.99)]:.2f}, the longest {work[-1]:.1f}")
    if HZ:
        intervals = [b['beat'] for b in beats]
        print(f"  work mean / max {st.mean(work):.2f} / {work[-1]:.2f} ms, "
              f"interval mean / max {st.mean(intervals):.2f} / {max(intervals):.2f} ms at {HZ:g} Hz")
        # Work over budget and a missed pose are distinct, especially near the boundary.
        print(f"  work p95 {work[int(len(work) * 0.95)]:.2f} ms, "
              f"over budget {sum(value > period for value in work)}/{len(work)}")
    if '--birds' in sys.argv:
        bird_sounds(run, beats)
    for part in ('render', 'update'):
        values = sorted(b[part] for b in beats)
        print(f"  the {part}: median {st.median(values):.2f} ms, p90 {values[int(len(values) * 0.9)]:.2f}, p99 {values[int(len(values) * 0.99)]:.2f}")
    at_crossings = f", {sum(1 for b in missed if at_crossing(b['t']))} at the crossings" if RIDE else ''
    print(f"  missed beats: {len(missed)} ({len(missed) * 100.0 / len(beats):.2f} %){at_crossings}; "
          f"the render over 5 ms in {sum(1 for b in missed if b['render'] > 5)}, the update in {sum(1 for b in missed if b['update'] > 5)}")
    moves = [max((b for b in beats if -0.2 <= b['t'] - at <= 0.6), key=lambda b: b['update'], default=None) for at in CROSSINGS] if RIDE else []
    moves = sorted(b['update'] for b in moves if b)
    if moves:
        print(f"  the crossings' longest updates: {len(moves)}, {moves[0]:.1f} - {moves[-1]:.1f} ms (median {st.median(moves):.1f})")
    caught = sampler(cap, export) if export else None
    for b in missed[:int(opt('--lines', '1000'))]:
        line = f"    {b['t']:7.2f} s {b['beat']:5.1f} ms: render {b['render']:5.1f}, update {b['update']:5.1f}{'  (crossing)' if at_crossing(b['t']) else ''}"
        if caught:
            end0, done, start1 = b['ticks']
            line += f"  render [{caught(end0, done)}] update [{caught(done, start1)}]"
        print(line)
