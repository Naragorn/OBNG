#!/usr/bin/env python3
"""A flight over every building of a town, for measuring stutter and frame rate there (tools/release/measure.sh's
place of the town's name). Two steps:

  make-town-flight.py <town> --sites <Data folder> <Plugins.txt>
      reads the load order (tools/re/esm-area.py) and writes tools/release/routes/<town>.json: every building of the
      town (a static whose model is a house, tavern, tent, tower or ship, and every door that leads into another
      cell, so nothing with an inside is missed), places closer than MERGE units as one, in the order they are flown
      (nearest next, then untangled).
  make-town-flight.py <town> [--speed 750, or the town's own] [--run-mult M] [--map file.png] [--check-every 6]
      reads that file and writes the hand scripts: obng-profile-ic-<town>-quiet.txt (the measuring flight, for VR and the
      flat game alike: the marks "flight" at its start and "flight-end" at its end, none between),
      obng-release-film-<town>.txt (one mark "film"), obng-profile-ic-<town>-speed.txt (straight legs between
      stops, for the speed: tools/release/flight-path.py --legs), and
      obng-profile-ic-<town>-check.txt (a mark every CHECK seconds, where the harness logs the player's place: how far
      the game's flight is from the planned one). A town with a stem of its own writes obng-profile-<stem>-*.txt.

How it is flown: as the Imperial City flight (make-flight-script.py: no collision, a run speed set by game settings,
the stick held forward, the scripted head turned every frame, [Hands] WalkDirection=head). There the head follows the
route by the clock; here the generator flies the route itself first - a point that moves as the game moves the
player, steered at the route AHEAD units in front of it - and writes the head's angles of that flight. So the planned
path is the one the script flies, corners rounded as the head's low pass rounds them, and the generator can say how
close it comes to every building (refused when one is further than REACH units from the path).

Level, at one height: the head's pitch steers the height in this way of flying, but the game climbs far less for a
pitch up than it sinks for the same pitch down (measured 2026-12-12: a flight that followed the roofs sank 1500 units
below its plan, into the lake, where the player stopped). And the head's yaw is written as it grows, not wrapped at
180 degrees: at the jump the game flew about 900 units wide.

Every mark on the way puts the flight about 0.1 - 0.2 s ahead of its plan for that reason, so the check script's
flight drifts where the measuring flight does not; a measuring flight is judged by its end alone.

The check script's flights of 2026-12-12 (a mark a second): the player's heading follows the head within 3 degrees,
the speed on a straight is 748 - 750 units a second at fMoveRunMult 7.568."""
import importlib.util, json, math, os, re, sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.join(HERE, '..', '..')
STEP, TAU = 1.0 / 90.0, 0.2    # s between head lines (one a frame at 90 Hz); the head's low pass
AHEAD = 0.5                    # s of flight the head aims ahead on the route
TURN = 200.0                   # degrees a second the head turns at most (a player's quick look round)
MERGE, REACH = 300.0, 260.0    # units: buildings closer than this are one place; the path must come this close to each
LEAD = 1500.0                  # units: the straight run before the first place and after the last
CHECK = 6.0                    # s between the check script's marks
HOVER = 3.0                    # s the flight waits in the air after its first mark: the mark's long frame is over
                               # before the stick is pushed (the script's clock counts a quarter second of a long
                               # frame at most, the game moves on - a flight begun at the mark was 155 units ahead)
UNITS_PER_MULT = 98.9          # units a second for 1.0 of fMoveRunMult in level flight (measured 2026-12-12 on straight
                               # legs of 8, 16 and 24 s: 748 - 750 at 7.568; a start and a stop cost nothing to speak of)

TOWNS = {
    'waterfront': {
        'title': 'Imperial City Waterfront, Better Cities',
        'world': 'Tamriel', 'rect': (8192.0, 36864.0, 28672.0, 53248.0), 'hour': 14,
        # the flight's height: over the houses' ridges (their floors at 110 - 560, a house about 550 high) and the
        # wall's top (960); the five houses on the wall and the two towers (from 1670 up) are flown through
        'height': 1150.0,
        'buildings': r'houselower|lowerclasstavern|wallhouse|tents\\tent|bloatedfloat01|cog01full|maindeck01|piratecabin'
                     r'|bravilrobeext|mausoleum|icautower|farmhouseconstruction|cathedralroof',
    },
    # Bravil with Better Cities' Open Bravil on: in over the Niben from the east, over the docks and the south gate (the
    # place a player named on 2027-01-01), over every building, out over the river to the north-east - so the town's
    # cells load and leave inside the flight. South, west and north of the town the hills are higher than the flight.
    # Not the closed city: that one is a worldspace of its own, without a cell to cross.
    'bravil': {
        'title': 'Bravil, Better Cities with Open Bravil',
        'stem': 'bravil-flight',  # the scripts' names: obng-profile-<stem>-quiet.txt
        'world': 'Tamriel', 'rect': (58000.0, -46000.0, 72000.0, -27500.0), 'hour': 12,
        # over the houses' ridges; the castle's towers (up to 2300) are flown through
        'height': 1900.0,
        # a wide town: 191 buildings and doors at 132 places would be a flight of 160 s and more at the Waterfront's 750
        # units a second. So wider places and a speed between that and the Imperial City flight's 2220: 88 s.
        'speed': 1200.0, 'merge': 1200.0, 'reach': 1200.0,
        'buildings': r'bravil\w*house|bravilfairdeal|bravilrobeext|warlockluck|fightersguild|mageguild|silverhome'
                     r'|bravilgodmara\.|bravilstable|bloatedfloat01|maindeck01|castlekeep|castletower|watergate',
        # the references Open Bravil switches off; what they hold follows them, straight or turned round
        'switched_off': (('better cities resources.esm', 0x0113C3), ('better cities resources.esm', 0x033576)),
        'first': (63097.0, -40923.0),                                   # the tour begins at the place nearest to this
        'enter': (78500.0, -42500.0), 'leave': (74000.0, -15500.0),     # the flight's ends instead of LEAD
        # The switch is thrown in an interior, as the mod's readme asks; its function BANConfig does nothing when called
        # from the console, so its toggle objects are switched here (docs/performance-backlog.md).
        'setup': ('ready coc WeynonPrioryHouse', 'inside CloseAllMenus', 'inside set BANBravilOpen to 1',
                  'inside {form:Better Cities Resources.esm:0113C3}.disable',
                  'inside {form:Better Cities Resources.esm:033576}.disable',
                  'inside SetCellOwnership OBCBravilDummyCell', 'go cow Tamriel {cx} {cy}', 'placed ToggleFirstPerson 1'),
    },
}
PLAYER = ('oblivion.esm', 0x14)  # as an enable parent it is always on: "the opposite of the player" is a thing taken out


def load(name):
    spec = importlib.util.spec_from_file_location(name.replace('-', '_'), os.path.join(HERE, name + '.py'))
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


def merge(places, radius):
    """Places closer than radius to a group's middle join it: [(x, y, z, [names])], the height the group's highest."""
    groups = []
    for x, y, z, name in places:
        for g in groups:
            if math.dist((x, y), (g[0] / g[3], g[1] / g[3])) < radius:
                g[0] += x; g[1] += y; g[2] = max(g[2], z); g[3] += 1; g[4].append(name)
                break
        else:
            groups.append([x, y, z, 1, [name]])
    return [(g[0] / g[3], g[1] / g[3], g[2], sorted(set(g[4]))) for g in groups]


def way(points):
    return sum(math.dist(a[:2], b[:2]) for a, b in zip(points, points[1:]))


def enabled(ref, switched_off):
    """Whether the game shows the reference once the named switches are off: an enable parent decides over the
    reference's own flag. Without switches (the Waterfront's case) its own flag alone, as before."""
    if not switched_off or not ref['parent']:
        return not ref['disabled']
    parent, opposite = ref['parent']
    if parent == PLAYER or parent in switched_off:
        return (parent == PLAYER) != opposite
    return not ref['disabled']


def order(points, first=None):
    """The places in flying order: from the westmost (or the one nearest to `first`) the nearest next, then every
    crossing pair of legs turned round while that shortens the way (2-opt on an open path with its start kept)."""
    left = sorted(points, key=lambda p: math.dist(p[:2], first) if first else p[0])
    tour = [left.pop(0)]
    while left:
        nearest = min(left, key=lambda p: math.dist(p[:2], tour[-1][:2]))
        left.remove(nearest)
        tour.append(nearest)
    better = True
    while better:
        better = False
        for i in range(1, len(tour) - 1):
            for j in range(i + 1, len(tour)):
                turned = tour[:i] + tour[i:j + 1][::-1] + tour[j + 1:]
                if way(turned) < way(tour) - 1e-6:
                    tour, better = turned, True
    return tour


def find_sites(town, data_dir, plugins_txt):
    """The town's buildings from the load order, merged and ordered; written to routes/<town>.json."""
    cfg = TOWNS[town]
    area = load(os.path.join('..', 're', 'esm-area'))
    refs = area.area(data_dir, area.load_order(data_dir, plugins_txt), cfg['world'], cfg['rect'])
    live = [r for r in refs if enabled(r, cfg.get('switched_off')) and r['z'] > -2000.0]
    house = re.compile(cfg['buildings'], re.I)
    places = [(r['x'], r['y'], r['z'], r['model'].rsplit('\\', 1)[-1].lower()) for r in live
              if r['type'] == 'STAT' and house.search(r['model'])]
    places += [(r['x'], r['y'], r['z'], 'door ' + r['base_id']) for r in live if r['teleports']]
    tour = order(merge(places, cfg.get('merge', MERGE)), cfg.get('first'))
    out = {'town': town, 'title': cfg['title'], 'world': cfg['world'], 'buildings': len(places),
           'sites': [{'x': round(x, 1), 'y': round(y, 1), 'z': round(z, 1), 'what': names} for x, y, z, names in tour]}
    path = os.path.join(ROOT, 'tools', 'release', 'routes', town + '.json')
    os.makedirs(os.path.dirname(path), exist_ok=True)
    json.dump(out, open(path, 'w'), indent=1)
    print(f'{path}: {len(places)} buildings and doors at {len(tour)} places, {way(tour):.0f} units from the first to the last')


def route_of(sites, height, enter=None, leave=None):
    """The polyline the flight follows, all at one height: a straight run in, every place, a straight run out. The
    runs are LEAD long, or begin and end at the town's own points."""
    pts = [[s['x'], s['y'], height] for s in sites]
    def beyond(a, b):  # the point LEAD units past a, coming from b
        d = max(1.0, math.dist(a[:2], b[:2]))
        return [a[0] + (a[0] - b[0]) / d * LEAD, a[1] + (a[1] - b[1]) / d * LEAD, a[2]]
    return ([[*enter, height] if enter else beyond(pts[0], pts[1])] + pts
            + [[*leave, height] if leave else beyond(pts[-1], pts[-2])])


class Line:
    """A polyline by its way: the point at a way, and the way of the point nearest to a place (searched forward only)."""
    def __init__(self, points):
        self.points, self.ways = points, [0.0]
        for a, b in zip(points, points[1:]):
            self.ways.append(self.ways[-1] + math.dist(a[:2], b[:2]))
        self.total = self.ways[-1]

    def at(self, s):
        s = max(0.0, min(s, self.total))
        i = max(j for j in range(len(self.ways)) if self.ways[j] <= s)
        if i >= len(self.points) - 1:
            return self.points[-1]
        f = (s - self.ways[i]) / max(1e-9, self.ways[i + 1] - self.ways[i])
        return [self.points[i][k] + f * (self.points[i + 1][k] - self.points[i][k]) for k in range(3)]

    def nearest(self, x, y, start, reach):
        """The way in [start, start + reach] whose point is nearest to (x, y)."""
        best, best_d = start, float('inf')
        for i in range(len(self.points) - 1):
            a, b = self.points[i], self.points[i + 1]
            if self.ways[i + 1] < start or self.ways[i] > start + reach:
                continue
            length = max(1e-9, self.ways[i + 1] - self.ways[i])
            f = ((x - a[0]) * (b[0] - a[0]) + (y - a[1]) * (b[1] - a[1])) / (length * length)
            s = max(start, min(start + reach, self.ways[i] + max(0.0, min(1.0, f)) * length))
            p = self.at(s)
            d = math.dist((x, y), p[:2])
            if d < best_d:
                best, best_d = s, d
        return best


def heading(a, b):
    """Oblivion's heading in degrees from a to b: 0 is north (+y), 90 east (+x)."""
    return math.degrees(math.atan2(b[0] - a[0], b[1] - a[1])) % 360.0


def fly(line, speed):
    """The route flown as the game flies it: [(t, turn from the start heading, x, y, z)] a frame, and the start
    heading. The head aims at the route AHEAD seconds in front of the nearest point, through its low pass and at no
    more than TURN degrees a second; it stays level, so the flight keeps its height."""
    x, y, z = line.points[0]
    h0 = heading(line.points[0], line.points[1])
    turn = s = 0.0
    blend, reach = 1.0 - math.exp(-STEP / TAU), speed * AHEAD
    frames, k = [], 0
    while s < line.total - 1.0 and k < 90 * 600:
        k += 1
        s = line.nearest(x, y, s, 3.0 * reach)
        aim = line.at(s + reach)
        want = (heading((x, y), aim) - h0 + 180.0) % 360.0 - 180.0
        step = blend * ((want - turn + 180.0) % 360.0 - 180.0)  # the short way round
        turn += max(-TURN * STEP, min(TURN * STEP, step))
        h = math.radians(h0 + turn)
        x += speed * STEP * math.sin(h)
        y += speed * STEP * math.cos(h)
        frames.append((k * STEP, turn, x, y, z))
    return frames, h0


def closeness(frames, sites):
    """For every place the flight's nearest distance to it on the ground, and its height over the place's floor."""
    out = []
    for site in sites:
        f = min(frames, key=lambda f: math.dist((f[2], f[3]), (site['x'], site['y'])))
        out.append((math.dist((f[2], f[3]), (site['x'], site['y'])), f[4] - site['z'], f[0], site))
    return out


def way_in(cfg):
    """The script's lines from the loaded save to the flight's start; with a setup by way of an interior."""
    if 'setup' in cfg:
        return 'wait 12\nmark ready\nwait 8\nmark inside\nwait 3\nmark go\nwait 12\nmark placed\n'
    return 'wait 12\nmark ready\nwait 16\nmark placed\n'


def script(town, frames, h0, start, run_mult, marks=()):
    """One hand script's text: the Imperial City flight's header with this town's start, then the head's angle a
    frame. start is the first mark's name ("flight" or "film"); marks are (seconds, name) on the way."""
    cfg, flight = TOWNS[town], load('make-flight-script')
    x, y, z = frames[0][2:5]
    head = flight.HEADER.format(capture=int(frames[-1][0]) + 12, cx=int(x // 4096), cy=int(y // 4096), mult=f'{run_mult:.3f}',
                                x=x, y=y, z=z, h=h0, start=start)
    head = head.replace("# The Imperial City flight of OblivionPerfFix's benchmark (showcase.json, MIT) in the 2006 game.",
                        f"# A flight over every building of {cfg['title']} (tools/release/routes/{town}.json).")
    head = head.replace('# Written by tools/release/make-flight-script.py', '# Written by tools/release/make-town-flight.py')
    head = head.replace('set gamehour to 18.25', f"set gamehour to {cfg['hour']}")
    # No sprint by swung arms: the scripted hands hang on the head, a quick turn of it swings them, and OBVR sprints
    # (1.4 times the run) for a moment - eight times in a flight, which then ended 460 - 560 units ahead (2026-12-12).
    head = head.replace('ini Hands WalkDirection=head\n', 'ini Hands WalkDirection=head\nini Hands ArmSwingRun=0\nini Hands SprintFactor=1\n')
    # God mode: running drains the fatigue, and the game's "Your Fatigue is low" box pauses the world for a second
    # in mid flight - the script's clock runs on, and the flight is 850 units behind its plan from there (2026-12-12).
    head = head.replace('console-at placed tcl\n', 'console-at placed tcl\nconsole-at placed tgm\n')
    if 'setup' in cfg:
        lines = ''.join(f'console-at {l}\n' for l in cfg['setup']).replace('{cx}', str(int(x // 4096))).replace('{cy}', str(int(y // 4096)))
        cow = f'console-at ready cow Tamriel {int(x // 4096)} {int(y // 4096)}\n'
        assert cow in head, 'the header has no line for the start cell'
        head = head.replace(cow, lines)
        # The way by the interior takes 7 s more than the straight one, so the capture begins 7 s later. Ring=0: a
        # player's INI may have the ring on, and a ring is written at the game's end only.
        assert 'StartAfterSeconds=58\n' in head, 'the header starts the capture at another time'
        head = head.replace('StartAfterSeconds=58\n', 'StartAfterSeconds=65\nini Performance Ring=0\n')
    out = [head, f'\n{way_in(cfg)}wait 12\nhead yaw 0\nhead pitch 0\nmark {start}\nwait {HOVER:.0f}\nleft stick 0 1\n']
    marks = list(marks)
    for t, turn, *_ in frames:
        yaw = -turn  # the head's yaw counts the other way round than the heading; not wrapped at 180 (UNWRAP)
        out.append(f'wait {STEP:.4f}\nhead yaw {yaw:.2f}\n')
        if marks and t >= marks[0][0]:
            out.append(f'mark {marks.pop(0)[1]}\nleft stick 0 1\n')
    out.append('left stick 0 0\nwait 10\nmark done\n' if start == 'film' else 'mark flight-end\nleft stick 0 0\nwait 10\nmark done\n')
    return ''.join(out)


def speed_script(town, frames, h0, run_mult):
    """The speed check's hand script: straight legs of 8, 16 and 24 s out and back and two of 8 s across, the player
    stopped for a mark before and after each. The 24 s leg's way less the 8 s leg's, over 16 s, is the cruise speed
    for this fMoveRunMult (UNITS_PER_MULT); what is left of the 8 s leg is what a start and a stop cost."""
    text = script(town, frames[:2], h0, 'flight', run_mult)
    head = text[:text.index('\nwait 12\nmark ready')].replace('console-at flight CloseAllMenus', 'console-at s0 CloseAllMenus')
    head = head.replace('ini Performance Enabled=1', 'ini Performance Enabled=0')
    head = '\n'.join(l for l in head.split('\n') if not l.startswith(('expect Performance', 'reject Performance')))
    out = [head, f'\n{way_in(TOWNS[town])}wait 12\nhead yaw 0\nhead pitch 0\nmark s0\nwait 3\n']
    for n, (seconds, yaw) in enumerate(((8, 0), (16, 180), (24, 0), (8, -90), (8, 90)), 1):
        out.append(f'head yaw {yaw}\nwait 1\nleft stick 0 1\n' + f'wait {STEP:.4f}\n' * int(round(seconds / STEP))
                   + f'left stick 0 0\nwait 1\nmark s{n}\nwait 3\n')
    out.append('mark flight-end\nwait 2\nmark done\n')
    return ''.join(out)


def draw(path, sites, line, frames):
    import matplotlib
    matplotlib.use('Agg')
    import matplotlib.pyplot as plt
    fig, ax = plt.subplots(figsize=(14, 10))
    ax.plot([p[0] for p in line.points], [p[1] for p in line.points], color='#bbbbbb', lw=1, label='the route')
    ax.plot([f[2] for f in frames], [f[3] for f in frames], color='#338ced', lw=1.5, label='as flown')
    ax.scatter([s['x'] for s in sites], [s['y'] for s in sites], color='#e76624', s=30, zorder=3, label='buildings')
    for n, s in enumerate(sites, 1):
        ax.annotate(str(n), (s['x'], s['y']), fontsize=7, xytext=(4, 4), textcoords='offset points')
    ax.set_aspect('equal'); ax.legend(); ax.set_title('north up; units')
    fig.savefig(path, dpi=110, bbox_inches='tight')


def main():
    def opt(name, default):
        return sys.argv[sys.argv.index(name) + 1] if name in sys.argv else default
    town = sys.argv[1]
    if '--sites' in sys.argv:
        i = sys.argv.index('--sites')
        return find_sites(town, sys.argv[i + 1], sys.argv[i + 2])
    sites = json.load(open(os.path.join(ROOT, 'tools', 'release', 'routes', town + '.json')))['sites']
    speed = float(opt('--speed', str(TOWNS[town].get('speed', 750.0))))
    limit = TOWNS[town].get('reach', REACH)
    run_mult = float(opt('--run-mult', str(speed / UNITS_PER_MULT)))
    line = Line(route_of(sites, TOWNS[town]['height'], TOWNS[town].get('enter'), TOWNS[town].get('leave')))
    frames, h0 = fly(line, speed)
    near = closeness(frames, sites)
    far = [n for n in near if n[0] > limit]
    if '--map' in sys.argv:
        draw(opt('--map', ''), sites, line, frames)
    print(f'{len(sites)} places, {line.total:.0f} units in {frames[-1][0]:.1f} s at {speed:.0f} units/s (fMoveRunMult {run_mult:.3f}); '
          f'the path passes every place within {max(n[0] for n in near):.0f} units, {min(n[1] for n in near):.0f} to '
          f'{max(n[1] for n in near):.0f} units over it')
    if far:
        for d, _, t, site in far:
            print(f'  NOT OVER: {site["what"]} at {site["x"]:.0f} {site["y"]:.0f} - {d:.0f} units off at {t:.1f} s')
        sys.exit(f'{len(far)} places further than {limit:.0f} units from the path; nothing written')
    scripts = os.path.join(ROOT, 'tools', 'hand-scripts')
    every = float(opt('--check-every', str(CHECK)))  # s between the check script's marks
    check = [(n * every, f'c{n}') for n in range(1, int(frames[-1][0] / every) + 1)]
    stem = TOWNS[town].get('stem', f'ic-{town}')
    for name, start, marks in ((f'obng-profile-{stem}-quiet.txt', 'flight', ()),
                               (f'obng-release-film-{town}.txt', 'film', ()),
                               (f'obng-profile-{stem}-check.txt', 'flight', check)):
        open(os.path.join(scripts, name), 'w').write(script(town, frames, h0, start, run_mult, marks))
        print(f'  {name}')
    # The plan: where the flight is at every check mark and at its end, and its place every half second - what
    # tools/release/flight-path.py holds a run's marks against.
    at_mark = [(t, name) for t, name in check] + [(frames[-1][0], 'flight-end')]
    open(os.path.join(scripts, f'obng-profile-{stem}-speed.txt'), 'w').write(speed_script(town, frames, h0, run_mult))
    print(f'  obng-profile-{stem}-speed.txt')
    plan = {'speed': speed, 'run_mult': run_mult, 'seconds': round(frames[-1][0], 2), 'reach': limit,
            'way': round(speed * frames[-1][0]), 'end_heading': round((h0 + frames[-1][1]) % 360.0, 1),
            'marks': [{'mark': name, 't': round(t, 2), 'x': round(f[2]), 'y': round(f[3]), 'z': round(f[4])}
                      for t, name in at_mark for f in [min(frames, key=lambda f: abs(f[0] - t))]],
            'path': [[round(f[0], 2), round(f[2]), round(f[3]), round(f[4])] for f in frames[::45]]}
    json.dump(plan, open(os.path.join(ROOT, 'tools', 'release', 'routes', town + '-plan.json'), 'w'), indent=1)


if __name__ == '__main__':
    main()
