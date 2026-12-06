#!/usr/bin/env python3
"""Writes the release films' hand scripts, tools/hand-scripts/obng-release-film-<place>.txt: one continuous shot a
place for a film (tools/measure-fight.sh RECORD=36, through tools/release/measure.sh), the head turned in small steps
so that the picture pans instead of jumping. The shot starts 3 s after the mark "film" (the harness's picture of the
game window costs a beat or two 1.4 s after a mark), and no mark falls inside it. The next mark ("done") ends the
film: the recorder starts a new one at every mark.

OBVR's capture counts its StartAfterSeconds from the game's start, about 22 s before the script's first line
(measured 2026-11-30: a capture asked for at 28 s began 6.4 and 7.2 s into the script). Each script asks for the
capture 16 s after its "film" mark's script time, so it begins some 6 s before the mark and its 52 s cover the shot.

Usage: make-film-scripts.py     (writes the three files; run again after changing a timeline here)"""
import os

ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..')
STEP = 0.05  # seconds between two head lines

COMMON = """ini Render SinglePassStereo=1
ini SelfCheck ShowPanel=0
ini Render GameResolutionWidth=4036
ini Render GameResolutionHeight=3376
expect Single-pass stereo: OBNG took the eyes ok (0)
ini Hands Enabled=1
ini Hands ReachOpens=0
ini Hands BodyCollision=1
ini Hands PhysicsRate=0
ini Performance Enabled=1
ini Performance GpuTiming=1
ini Performance StartAfterSeconds={capture_from}
ini Performance CaptureSeconds=52
ini Performance MaxRecords=262144
ini Performance Sampler=0
console-at ready SetNumericINISetting "fAutoVanityModeDelay:Camera" 100000
expect HandScript: finished
expect Performance: capture 1 started
expect Performance: export
reject Performance: export partial
reject HandScript: WARNING
"""


def pan(start, end, seconds):
    """The head from `start` to `end` degrees of yaw in `seconds`, a line every STEP."""
    steps = round(seconds / STEP)
    lines = []
    for k in range(1, steps + 1):
        lines += [f'head yaw {start + (end - start) * k / steps:.2f}', f'wait {STEP}']
    return lines


def look_and_walk(ahead=0, left=80, right=80, out=7.0, back=6.0, stick=0.5):
    """A look to the left and right of `ahead` (degrees of yaw, positive is left), a walk that way at `stick` (0.5:
    walking, 1: running) for `out` seconds, a turn round, the walk back for `back` seconds."""
    def shot():
        return (['wait 3'] + pan(ahead, ahead + left, 3.2) + pan(ahead + left, ahead - right, 6.4) + pan(ahead - right, ahead, 3.2)
                + [f'left stick 0 {stick}', f'wait {out}', 'left stick 0 0'] + pan(ahead, ahead + 180, 4)
                + [f'left stick 0 {stick}', f'wait {back}', 'left stick 0 0'])
    return shot


PLACES = {
    'harbour': ("""# The release film of Anvil's harbour with Better Cities: Nadi's own save on the quay at night, as played
# (OBNGAnvilHarbourNadi, as tools/hand-scripts/obng-profile-anvil-harbour.txt), the time stopped; a look round, the
# walk along the quay and back. The save stands in a house's doorway; the quay runs at yaw 57 (that scenario's notes),
# open for some 690 units. The hour stays the save's: a jump in time lets Basic Primary Needs.esp take the strength to
# walk.
# The empty inventory: since the mod list of 2026-12-02 the save's player is over-encumbered and does not move (as in
# tools/hand-scripts/obng-profile-anvil-harbour.txt). Unburdened, the full stick runs some 980 units in three
# seconds (obng-harbour-walk-probe/20261206-135410), the half stick walks some 107 in four (as on 2026-11-30): two
# seconds at full stick stay short of the grain sack.
""", 48, ['console-at ready set timescale to 0', 'console-at ready player.removeallitems', 'console-at settle CloseAllMenus', 'console-at film CloseAllMenus'],
                ['wait 14', 'mark ready', 'wait 12', 'mark settle', 'wait 6', 'head yaw 40', 'mark film'], look_and_walk(57, 60, 60, out=2.0, back=2.0, stick=1.0)),
    'market': ("""# The release film of the Imperial City's Market District (coc ICMarketDistrict01, noon, clear weather, the time
# stopped, as tools/hand-scripts/obng-profile-market.txt); a look round, a walk ahead and back. Save OBVRHarnessMOO.
""", 60, ['console-at ready coc ICMarketDistrict01', 'console-at placed set gamehour to 12', 'console-at placed set timescale to 0',
          'console-at placed fw 00038EEE', 'console-at settle CloseAllMenus', 'console-at film CloseAllMenus'],
               ['wait 12', 'mark ready', 'wait 12', 'mark placed', 'wait 12', 'mark settle', 'wait 8', 'head yaw 0', 'mark film'], look_and_walk()),
    'ride': ("""# The release film of the ride from below Kvatch towards Anvil (tools/hand-scripts/obng-profile-ride-anvil.txt: the
# player flies level at a horse's speed on the heading 258 degrees, cells and their actors arrive as on a ride).
# Save OBVRHarnessMOO.
""", 56, ['console-at ready cow Tamriel -33 -4', 'console-at ready set gamehour to 12', 'console-at placed CloseAllMenus',
          'console-at placed player.setangle z 258', 'console-at placed tcl', 'console-at placed player.setav speed 200',
          'console-at placed fw 00038EEE', 'console-at film CloseAllMenus'],
             ['wait 12', 'mark ready', 'wait 16', 'mark placed', 'wait 12', 'head yaw 0', 'mark film'],
             lambda: ['left stick 0 1', 'wait 36', 'left stick 0 0']),
}

for place, (comment, capture_from, console, lead, shot) in PLACES.items():
    text = (comment + '# Written by tools/release/make-film-scripts.py - change the timeline there.\n'
            + COMMON.format(capture_from=capture_from) + '\n'.join(console) + '\n\n' + '\n'.join(lead + shot())
            + '\nmark done\n# The capture\'s export line comes some seconds after its end; the script waits for it.\nwait 18\nmark end\n')
    with open(os.path.join(ROOT, 'tools', 'hand-scripts', f'obng-release-film-{place}.txt'), 'w') as f:
        f.write(text)
    print(place, len(text.splitlines()), 'lines')
