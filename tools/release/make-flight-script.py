#!/usr/bin/env python3
"""Writes tools/hand-scripts/obng-profile-ic-flight.txt: the Imperial City flight of OblivionPerfFix's benchmark
(LTSharpe/OblivionRemasteredPerformanceFix, MIT, bench/scenarios/showcase.json, scene rumare-loop-flight: up the Niben
under the stone bridge, once round the Imperial City island over Lake Rumare, back down the east water; 246,000 units
in 111 s at golden hour, clear weather) flown in the 2006 game, for tools/release/measure.sh's place "flight".

The route's waypoints are that file's (the Remastered game keeps the 2006 world's coordinates); only x, y, z are used.
How it is flown here: the player without collision (tcl) at a run speed made independent of the character (the walk
speed's attribute part, the athletics part and the encumbrance set to nothing by game settings: a mod of the list resets
the attributes some seconds after the load; run = 90 x 1.2 x fMoveRunMult with no weapon drawn), the left stick held forward, and the
scripted head turned every frame (STEP) towards the route's direction a little ahead, through a low pass (TAU) so the
picture pans smoothly - in steps of a tenth of a second it jerked (Nadi, 2026-12-09) - ([Hands] WalkDirection=head: the stick
walks where the head looks). No mark falls inside the flight but the sparse ones every LEG seconds - a mark costs the
harness's picture of the window and a beat or two - where the console puts the player back on the route (x, y, z), so
the flight cannot drift far. Differences to the original: one constant speed (the mean of its 1800-2475 units/s), the
height in steps at the marks instead of a glide, no camera easing, and the final climb only to the last mark's height.

--film writes tools/hand-scripts/obng-release-film-flight.txt instead, for the comparison film (measure.sh's place
"film-flight"): one mark "film" at the start and none on the way (the recorder starts a new film at every mark), the
height followed by the head's pitch.

The pitch's scale differs by screen (measured 2026-12-08 with scale 1: the VR flight climbed 2.0 times the route's
height, the flat one 1.17 times), so there are two films' scripts: --name flight --pitch-sign 0.5 for VR and
--name flightflat --pitch-sign 0.85 for the flat game.

Usage: make-flight-script.py <showcase.json> [--film] [--name flight] [--pitch-sign 1] [--speed 2220] [--run-mult 22.4] [--yaw-sign -1] [--fix-xy 0]
--quiet writes obng-profile-ic-<name>-quiet.txt (--name flight --pitch-sign 0.5 for VR, --name flightflat --pitch-sign 0.85 for
the flat game, as the films'): the measuring flight with the marks "flight" and "leg-5" (at 90 s) only
and the film's height by the head's pitch - the harness makes a picture at every mark (gamescope's screenshot, then
ImageMagick at up to 250 % of a core), and the four leg marks put that into the measured 90 s (2026-12-09: a stutter
half a second after the first leg mark in five flights). The picture of "flight" itself falls into the first second.
--speed is what the game flies with --run-mult (measured in a run: the way between two marks over their time)."""
import json, math, os, sys

ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..')
STEP, LEG, AHEAD = 1.0 / 90.0, 18.0, 2400.0  # s between head lines (a line a frame at 90 Hz); s between marks; units the head aims ahead
TAU = 0.45  # s: the head's turn follows the route's direction through a low pass, so the picture pans instead of stepping

HEADER = """# Written by tools/release/make-flight-script.py - do not edit, run it again.
# The Imperial City flight of OblivionPerfFix's benchmark (showcase.json, MIT) in the 2006 game.
ini Render SinglePassStereo=1
ini SelfCheck ShowPanel=0
ini Render GameResolutionWidth=4036
ini Render GameResolutionHeight=3376
expect Single-pass stereo: OBNG took the eyes ok (0)
ini Hands Enabled=1
ini Hands ReachOpens=0
ini Hands BodyCollision=1
ini Hands PhysicsRate=0
ini Hands WalkDirection=head
ini Performance Enabled=1
ini Performance GpuTiming=1
ini Performance StartAfterSeconds=58
ini Performance CaptureSeconds={capture}
ini Performance MaxRecords=262144
ini Performance Sampler=0
expect HandScript: finished
expect Performance: capture 1 started
expect Performance: export
reject Performance: export partial
reject HandScript: WARNING
console-at ready cow Tamriel {cx} {cy}
console-at ready SetNumericINISetting "fAutoVanityModeDelay:Camera" 100000
console-at placed CloseAllMenus
console-at placed set gamehour to 18.25
console-at placed set timescale to 1
console-at placed fw 00038EEE
console-at placed tcl
console-at placed setgs fMoveCharWalkMax 90
console-at placed setgs fMoveRunAthleticsMult 0
console-at placed setgs fMoveEncumEffect 0
console-at placed setgs fMoveEncumEffectNoWea 0
console-at placed setgs fMoveRunMult {mult}
console-at placed player.setpos x {x:.0f}
console-at placed player.setpos y {y:.0f}
console-at placed player.setpos z {z:.0f}
console-at placed player.setangle x 0
console-at placed player.setangle z {h:.1f}
console-at {start} CloseAllMenus
"""


def heading(a, b):
    """Oblivion's heading in degrees from a to b: 0 is north (+y), 90 east (+x)."""
    return math.degrees(math.atan2(b[0] - a[0], b[1] - a[1])) % 360.0


def at(points, lengths, s):
    """The point at the way s along the polyline."""
    s = max(0.0, min(s, lengths[-1]))
    i = max(j for j in range(len(lengths)) if lengths[j] <= s)
    if i >= len(points) - 1:
        return points[-1]
    f = (s - lengths[i]) / (lengths[i + 1] - lengths[i])
    return [points[i][k] + f * (points[i + 1][k] - points[i][k]) for k in range(3)]


def main():
    def opt(name, default):
        return sys.argv[sys.argv.index(name) + 1] if name in sys.argv else default
    speed, mult, sign, fix = float(opt('--speed', '2220')), opt('--run-mult', '22.4'), float(opt('--yaw-sign', '-1')), opt('--fix-xy', '0') == '1'
    film, pitch_sign = '--film' in sys.argv, float(opt('--pitch-sign', '1'))
    quiet = '--quiet' in sys.argv  # the measuring flight without a mark inside it (see the docstring)
    start = 'film' if film else 'flight'
    scene = json.load(open(sys.argv[1]))['scenes'][0]
    points = [p[:3] for p in scene['path']]
    lengths = [0.0]
    for a, b in zip(points, points[1:]):
        lengths.append(lengths[-1] + math.dist(a[:2], b[:2]))
    total = lengths[-1] / speed
    h0 = heading(points[0], at(points, lengths, AHEAD))
    out = [HEADER.format(capture=int(total) + 8, cx=int(points[0][0] // 4096), cy=int(points[0][1] // 4096), mult=mult,
                         x=points[0][0], y=points[0][1], z=points[0][2], h=h0, start=start)]
    legs = [] if film or quiet else [i * LEG for i in range(1, int(total / LEG) + 1) if total - i * LEG > LEG / 2]
    for n, t in enumerate(legs, 1):
        p = at(points, lengths, t * speed)
        if fix:
            out.append(f'console-at leg-{n} player.setpos x {p[0]:.0f}\nconsole-at leg-{n} player.setpos y {p[1]:.0f}\n')
        out.append(f'console-at leg-{n} player.setpos z {p[2]:.0f}\n')
    out.append('\nwait 12\nmark ready\nwait 16\nmark placed\nwait 12\nhead yaw 0\nmark {start}\nleft stick 0 1\n'.replace('{start}', start))
    t, n, k = 0.0, 0, 0
    turn, climb_now, blend = 0.0, 0.0, 1.0 - math.exp(-STEP / TAU)
    while t < total:
        k += 1
        t = k * STEP
        here, ahead = at(points, lengths, t * speed), at(points, lengths, t * speed + AHEAD)
        want = (heading(here, ahead) - h0 + 180.0) % 360.0 - 180.0
        turn += blend * ((want - turn + 180.0) % 360.0 - 180.0)  # the short way round
        yaw = (sign * turn + 180.0) % 360.0 - 180.0
        out.append(f'wait {STEP:.4f}\nhead yaw {yaw:.2f}\n')
        if film or quiet:  # no mark on the way to set the height at: the head's pitch climbs and sinks along the route
            climb = math.degrees(math.atan2(ahead[2] - here[2], max(1.0, math.dist(here[:2], ahead[:2]))))
            climb_now += blend * (climb - climb_now)
            out.append(f'head pitch {pitch_sign * climb_now:.2f}\n')
        if n < len(legs) and t >= legs[n]:
            n += 1
            out.append(f'mark leg-{n}\nleft stick 0 1\n')
        if quiet and n == 0 and t >= 5 * LEG:  # the window's end under the usual name, its picture after the window
            n = 1
            out.append('mark leg-5\nleft stick 0 1\n')
    out.append('left stick 0 0\nwait 10\nmark done\n' if film else 'mark flight-end\nleft stick 0 0\nwait 10\nmark done\n')
    path = os.path.join(ROOT, f"tools/hand-scripts/obng-release-film-{opt('--name', 'flight')}.txt" if film
                        else f"tools/hand-scripts/obng-profile-ic-{opt('--name', 'flight')}-quiet.txt" if quiet else 'tools/hand-scripts/obng-profile-ic-flight.txt')
    open(path, 'w').write(''.join(out))
    print(f'{path}: {lengths[-1]:.0f} units in {total:.1f} s at {speed:.0f} units/s, start heading {h0:.1f}, {len(legs)} marks on the way')


if __name__ == '__main__':
    main()
