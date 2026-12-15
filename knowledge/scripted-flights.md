# Scripted flights: what moves the player beside the script

How a hand script's flight (the stick held forward, the scripted head turned every frame, `[Hands]
WalkDirection=head`, no collision) really moves the player, found while building the flight over the Waterfront
(`tools/release/make-town-flight.py`, 2026-12-12). The script cannot see where the player is, so everything that moves
the player beside the head's angles puts the flight off its plan for good. Marks as in AGENTS.md.

## What the game does with the script (measured, runs `obng-profile-ic-waterfront-check/20261212-180343`, `-speed/20261212-182710`)

- **Heading.** The player's heading follows the scripted head's yaw within 3 degrees at every one of 88 marks a
  second apart, at turns of up to 200 degrees a second.
- **Speed.** 748 - 750 units a second at `fMoveRunMult` 7.568 on straight legs of 8, 16 and 24 s, in four
  directions (98.9 units a second for 1.0 of the setting, with `fMoveCharWalkMax` 90 and the athletics and
  encumbrance parts set to 0). A start and a stop cost under 20 units together.
- **Level flight keeps its height** to a unit over 87 s (head pitch 0).

## What put the flight off its plan, and what the scripts do about it

| What | Its effect | In the town flight's scripts |
| --- | --- | --- |
| The head's yaw written wrapped at +-180 degrees: at the jump the flight goes wide (measured: about 900 units at one crossing; unverified: which code turns the long way round) | a constant offset from there | the yaw is written as it grows (-338 to 234 degrees in the Waterfront's flight) |
| The head's pitch steers the height, but a pitch up climbs far less than the same pitch down sinks (measured: commands of 9 - 17 degrees up gave 60 - 100 units a second where the same angles down gave 280 - 340) | a flight that follows the roofs sank 1500 units under its plan, below the lake's surface, and stopped there at 67 s (unverified: the player drowned) | level flight at one height |
| Running drains the fatigue; when it is low the game shows its tutorial box "Your Fatigue is low ..." once, a Generic menu that pauses the world for about a second while the script's clock runs on (read in OBVR.log: "Tutorial card", "Menu pause: behind menu Generic") | 850 units behind the plan from there | `tgm` (god mode) at the mark `placed` |
| OBVR's sprint by swung arms (`[Hands] ArmSwingRun`): the scripted hands hang on the head, a quick turn swings them, and OBVR sprints at `SprintFactor` 1.4 for a moment (read: "AnalogWalk: sprinting - the pace factor 1.40", eight times in a flight, none on the straight legs) | the flight ended 460 - 560 units ahead | `ini Hands ArmSwingRun=0` and `SprintFactor=1` |
| A mark's long frame: the script's clock counts 0.25 s of a frame at most (OBVR `CameraHook.cpp`, read), the game moves the whole frame | about 150 units ahead for every mark on the way | no mark on the way; the flight waits 3 s in the air after its first mark before the stick is pushed |

With all five the measuring flight ended 11 units from its plan's end after 65 000 units with OBNG, 33 units
without OBNG (67.7 fps), 12 units in the flat game (runs `obng-profile-ic-waterfront-quiet/20261212-183141`,
`-quiet-alone/20261212-183533`, `-quiet-flat/20261212-183904`). `tools/release/flight-path.py <run>` holds a run's
end against the plan; a run further than 150 units off is not counted.

## For the Imperial City flight and for OBVR

- The Imperial City flight of the release measurement (`obng-profile-ic-flight-quiet.txt`) has the same fatigue box
  in mid flight, with and without OBNG and in the flat game (read in three runs of 2026-12-11: one "Menu pause" each
  between `flight` and `leg-5`). Frames behind a menu are left out of the beats, so the stutter counts do not carry
  it; the box's own opening does cost a frame (the "message box at 52.5 s" of `cell-change-hitches.md`). `tgm` in
  that script would take it out; not done, the release's numbers are measured with it on both sides.
- For OBVR's harness: a scripted head that turns fast triggers the arm-swing sprint, and a script that runs longer
  than about 25 s gets the fatigue box. A script that depends on where the player ends should switch both off.

## The Waterfront's buildings

`tools/re/esm-area.py` lists a worldspace's references in a rectangle over the whole load order (overrides and
deletions followed, persistent references found by position). With Nadi's list of 101 plugins the Waterfront (Tamriel
cells 2..5 x 10..11 and round them) has 138 buildings and doors that lead inside, at 69 places 300 units or more
apart: Better Imperial City.esp places most of them. The flight passes each within 169 units at height 1150; the
five houses on the city wall (floor at 964) and the two towers (from 1666 up) are flown through. By-product of the
route checks, one flight each, not a measurement: 89.6 fps and 2 frames of 33.3 ms or more with OBNG, 67.7 fps and
64 without; 24 - 33 actors loaded, 900 - 1600 draws a frame.

## The Waterfront flight measured (2026-12-14)

Measured, two rounds a side, in turn; OBNG.dll md5 40845074 with the player INI, repository 07dd7e9; the Windows mod
list without Basic Primary Needs and without Maskar's Oblivion Overhaul, no Walkers DLL; `artifacts/release/waterfront-20261214.sh`,
the runs under `artifacts/shadow/obng-profile-ic-waterfront-quiet*/20261214-12*`. Every flight ended on the route (7 to
73 units from the plan's end). A stutter is a frame of 33.3 ms or more between the marks `flight` and `flight-end`.

| | frames a second | stutters | frames of 20 ms or more | longest frame |
| --- | --- | --- | --- | --- |
| VR without OBNG | 67.8, 67.1 | 24, 40 | 1912, 1902 | 77.8 ms, 800 ms |
| VR with OBNG | 89.5, 89.6 | 2, 2 | 45, 36 | 33.3 ms, 33.3 ms |
| flat without OBNG | 206, 211 | 5, 4 | 11, 12 | 809 ms, 53.7 ms |
| flat with OBNG | 272, 275 | 0, 0 | 0, 0 | 19.7 ms, 19.4 ms |

- The two stutters left in VR are three beats long each. One is at 46.3 and 46.4 s of the flight in both rounds (the
  same place on the route), the other at 12.1 and 8.4 s. Not looked into yet.
- Two of the four flights without OBNG have one frame of 0.8 s (VR at 31.2 s, flat at 49.4 s; the flight of 2026-12-12
  without OBNG had none, longest 66.7 ms). Measured in the VR one: the time lies between the present and the next
  frame's begin, in the game's own update, not in a scene pass (OBVR's capture). Unverified whether the game or the
  machine: `tools/obvr-alone-run.sh` keeps no machine-load.txt, so a run without OBNG cannot be checked for foreign
  load. A Citrix session ran on the machine during all eight flights (about 5 % of a core in the samples of the
  flights with OBNG, which `foreign-load.py` calls quiet).
- One more flight with OBNG and the timed probes (`artifacts/shadow/obng-profile-ic-waterfront-quiet/20261214-130012`,
  quiet, on the route; the probes cost time, so its counts are not a measurement): 81 steps of 14 ms or more, 65 of
  them with 80 % or more of their time inside RenderFrame (0x0040D4D0) - the flight's long frames with OBNG are
  drawing, not loading. Its one stutter, at 12.1 s (35.1 ms): RenderFrame 25.9 ms plus a grid attach (0x00444340) of
  6.1 ms in the same step. The stutter at 46 s of the two measured rounds did not come in this flight.
- The flights without OBNG that were to settle the 0.8 s frames were stopped (Nadi, 2026-12-14) before the first one
  ended; open. `tools/obvr-alone-run.sh` keeps machine-load.txt since that day.

### Round 3 in VR (2026-12-14, 22:13) and the machine's power profile

Measured, one flight a side (`artifacts/release/waterfront-quiet-20261214.sh`; the runs
`obng-profile-ic-waterfront-quiet-alone/20261214-221327` and `-quiet/20261214-221701`, both on the route, both quiet
by `foreign-load.py`, no Citrix session in the samples). The block was cut off after these two: the machine was shut
down at 22:21 during the flat flight without OBNG.

| | frames a second | stutters | frames of 20 ms or more | longest frame | work a frame, median |
| --- | --- | --- | --- | --- | --- |
| VR without OBNG | 62.1 | 134 | 2282 | 77.8 ms | 10.21 ms (rounds 1 and 2: 8.9) |
| VR with OBNG | 87.5 | 3 | 223 | 33.3 ms | 7.10 ms (rounds 1 and 2: 6.21) |

- Both sides did 14 - 15 % more work a frame than at midday, with nothing else on the machine. Derived: the machine
  itself ran slower, so this round is not to be averaged with rounds 1 and 2. Unverified why. The power profile is
  the first suspect: on 2026-12-15 the machine stood in `power-saver` (governor `powersave`, energy preference
  `power`; the daemon's state file written that day at 09:27), and no run before that day says which profile it flew
  in. Since 2026-12-15 every run keeps it: `tools/machine-speed.sh` writes the first line of machine-load.txt,
  `foreign-load.py` and `measure-fight.sh` name it.
- No frame of 0.8 s in this flight without OBNG (one flight; two of four had one at midday). Still open.
- With OBNG the stutters at 12.1 s and at 46.6 s came again, plus one at 78.5 s. Over the four flights with OBNG of
  that day (three measured, one with the timed probes): 12.1 s in three, 46.3 - 46.6 s in three. Derived: two fixed
  places on the route, not chance. The one at 12.1 s is read (drawing plus a grid attach, above); the one at 46 s
  has no timed flight that caught it yet.
- The rest of the block (round 3 flat, round 4) was refused on 2026-12-15: the Steam client was not running after
  the restart. `tools/release/measure.sh` now stops at a refused run instead of writing it into runs.txt.
