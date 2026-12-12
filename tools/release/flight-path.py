#!/usr/bin/env python3
"""A town flight's path in a run against its plan (tools/release/make-town-flight.py, routes/<town>-plan.json): at
every mark the run and the plan share, how far the player was from where the plan has the flight, and from the
plan's whole path. The game flies the script's head angles at its own speed with nothing to correct it, so a speed a
little off the planned one shows as a growing distance; the check script's marks (every few seconds) give the speed
the game really flew, for make-town-flight.py --speed. A measuring flight has only its end to hold against the plan.

Usage: flight-path.py <run folder> [--town waterfront] [--off 150]
       flight-path.py <run folder> --legs      the speed check's legs (the -speed script)
Exit 1 when the flight's end is further than --off units from the plan's end (the flight did not pass over every
building for sure), 2 when the run has no end mark."""
import json, math, os, re, sys

ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..')


def marks_of(log_text):
    """{mark: (script seconds, x, y, z)} from OBVR.log: a mark's line, then the player's place written for it."""
    out, name, t = {}, None, 0.0
    for line in log_text.splitlines():
        m = re.search(r'HandScript: mark (\S+) \(t=([\d.]+) s', line)
        if m:
            name, t = m.group(1), float(m.group(2))
            continue
        m = re.search(r'HandScript: player at (-?[\d.]+) (-?[\d.]+) (-?[\d.]+)', line)
        if m and name:
            out[name] = (t, float(m.group(1)), float(m.group(2)), float(m.group(3)))
            name = None
    return out


def off_path(path, x, y):
    """The distance on the ground from (x, y) to the plan's path (a polyline of [t, x, y, z])."""
    best = float('inf')
    for a, b in zip(path, path[1:]):
        dx, dy = b[1] - a[1], b[2] - a[2]
        f = max(0.0, min(1.0, ((x - a[1]) * dx + (y - a[2]) * dy) / max(1e-9, dx * dx + dy * dy)))
        best = min(best, math.dist((x, y), (a[1] + f * dx, a[2] + f * dy)))
    return best


def compare(plan, marks):
    """[(mark, off the plan's place at that time, off the plan's path, height off)] and the game's speed over the
    plan's (the ways between successive shared marks, summed), or None with fewer than two shared marks."""
    rows, flown, planned, last = [], 0.0, 0.0, None
    start = marks.get('flight', marks.get('film'))
    for want in plan['marks']:
        got = marks.get(want['mark'])
        if not got:
            continue
        rows.append((want['mark'], math.dist(got[1:3], (want['x'], want['y'])), off_path(plan['path'], got[1], got[2]), got[3] - want['z']))
        if last:
            flown += math.dist(got[1:3], last[0][1:3])
            planned += math.dist((want['x'], want['y']), (last[1]['x'], last[1]['y']))
        last = (got, want)
    return rows, (flown / planned if planned > 0 and len(rows) > 2 else None), start


def legs(marks):
    """The speed check's legs (make-town-flight.py's -speed script): each leg's way over its seconds, and the cruise
    speed from the 24 s leg and the 8 s leg."""
    names, seconds = ['s0', 's1', 's2', 's3', 's4', 's5'], [8, 16, 24, 8, 8]
    ways = [math.dist(marks[a][1:3], marks[b][1:3]) for a, b in zip(names, names[1:])]
    for (a, b), way, s in zip(zip(names, names[1:]), ways, seconds):
        print(f'  {a} to {b}: {way:8.1f} units in {s:2d} s = {way / s:6.1f} units a second, height {marks[b][3]:.0f}')
    cruise = (ways[2] - ways[0]) / 16.0
    print(f'  cruise speed {cruise:.1f} units a second; a start and a stop cost {cruise * 8 - ways[0]:+.0f} units')


def main():
    def opt(name, default):
        return sys.argv[sys.argv.index(name) + 1] if name in sys.argv else default
    run, town, limit = sys.argv[1], opt('--town', 'waterfront'), float(opt('--off', '150'))
    plan = json.load(open(os.path.join(ROOT, 'tools', 'release', 'routes', town + '-plan.json')))
    marks = marks_of(open(os.path.join(run, 'OBVR.log'), errors='ignore').read())
    if '--legs' in sys.argv:
        return legs(marks)
    rows, ratio, _ = compare(plan, marks)
    for name, off_place, off_line, up in rows:
        print(f'  {name:11s} {off_place:6.0f} units from the plan\'s place, {off_line:5.0f} from its path, {up:+5.0f} in height')
    if ratio:
        print(f'  the game flew {ratio:.4f} times the planned way between the marks: --speed {plan["speed"] * ratio:.0f} '
              f'for fMoveRunMult {plan["run_mult"]:.3f}')
    got, want = marks.get('flight-end'), next((m for m in plan['marks'] if m['mark'] == 'flight-end'), None)
    if not got or not want:
        print('no flight-end mark in the run')
        sys.exit(2)
    # The end against the plan's end, along the last heading (ahead: the game flew faster than planned) and across it.
    h = math.radians(plan['end_heading'])
    dx, dy = got[1] - want['x'], got[2] - want['y']
    ahead, across = dx * math.sin(h) + dy * math.cos(h), dx * math.cos(h) - dy * math.sin(h)
    off = math.hypot(dx, dy)
    ok = off <= limit
    print(f'{os.path.basename(os.path.normpath(run))}: the flight ended {off:.0f} units from the plan\'s end ({ahead:+.0f} ahead, '
          f'{across:+.0f} to the right; a speed of {plan["speed"] * (1.0 + ahead / plan["way"]):.1f} for fMoveRunMult '
          f'{plan["run_mult"]:.3f} would end level) - '
          f'{"on the route" if ok else "OFF THE ROUTE: not every building was passed over for sure"}')
    sys.exit(0 if ok else 1)


if __name__ == '__main__':
    main()
