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

### The flight on a quiet machine in the profile `performance` (2026-12-15)

Measured, two rounds a side; `artifacts/release/waterfront-quiet-20261215b.sh` (rounds 4 and 5), `-c.sh` and one
flight more (rounds 6 and 7: three flights flown again because other work ran beside them - a node build beside the
VR flight without OBNG of round 5, node and Chrome beside the end of the flat flight with OBNG of round 5, `gh`
beside the VR flight without OBNG of round 6; they stand in runs.txt as `disturbed-...`). OBNG.dll md5 40845074,
the player INI, the mod list as on 2026-12-14. Every flight below is quiet by `foreign-load.py` and ended on the route.

| | frames a second | stutters | frames of 20 ms or more | longest frame |
| --- | --- | --- | --- | --- |
| VR without OBNG (rounds 4, 7) | 68.2, 66.5 | 33, 67 | 1869, 1975 | 77.8 ms, 122.2 ms |
| VR with OBNG (rounds 4, 5) | 89.5, 89.3 | 2, 1 | 39, 59 | 33.3 ms, 33.3 ms |
| flat without OBNG (rounds 4, 5) | 212, 210 | 5, 7 | 12, 19 | 56.4 ms, 832 ms |
| flat with OBNG (rounds 4, 6) | 271, 258 | 0, 0 | 0, 0 | 19.7 ms, 19.8 ms |

- The numbers of 2026-12-14 at midday hold: with OBNG 89.6 frames a second and 6.26 ms of work a frame in the median
  (6.21 at midday). Derived: the midday rounds flew in `performance` or as fast, and round 3 of the evening (7.10 ms)
  flew in a slower profile.
- **The frame of 0.8 s without OBNG is the game's, not the machine's** (derived): it came again in the flat flight of
  round 5 on a quiet machine, at 49.2 s - the place of round 1's (49.4 s). In VR it came once in six flights, at
  31.2 s (round 2); rounds 4 and 5 have a frame of 33 and of 67 ms at 31.2 s. With OBNG no flight has it (longest
  33.3 ms in VR, 21.2 ms flat). Unverified what the game does there.
- **With OBNG one stutter is fixed: 46.3 - 46.6 s, in five of five measured VR flights.** It is one frame whose update
  takes 15.6 - 18.8 ms against 1.8 - 2.2 around it, with drawing as before (6.8 - 8.7 ms): 22.4 ms and more, just
  over two beats, so the frame takes three (OBVR's capture, rounds 3, 4, 5). The timed flight of 2026-12-14 has the
  same step at 46.32 s: one call of ProcessLists::UpdateProcessLists 0x00678510 of 14.1 ms (1 ms in the frames
  round it), the step 22.1 ms - a hair under two beats, which is why that flight counted no stutter there.
- The timed flight's other long calls of 0x00678510: 8.0 ms at 7.37 s, 9.8 ms at 8.32 s (round 2's stutter at
  8.4 s), 12.0 ms at 30.50 s, 7.7 ms at 65.32 s, 7.6 ms at 84.32 s. Three of them lie 19.00 s apart (46.32, 65.32,
  84.32) and 8.32 is two such steps before: something in the AI's lists comes round every 19 s. Unverified what.
- Found the same day: the 19 s are the Unofficial Oblivion Patch's `UOPAOEScript`, which makes every guard with a bow
  in reach equip a sword, and the time is the engine's - an equip away from a bow binds the actor's 290 animation
  sequences again, twice (6.6 - 7.2 ms a guard; knowledge/equip-animation-reload.md).
  `[Route] EquipReloadOnce` (built that day, off in the player INI) leaves the second binding out: two flights with it
  have no stutter (longest frame 22.2 ms), the two without it flown in turn have 2 and 1.
- The stutter at 78.5 s (rounds 3 and 4) is an update of 13.6 - 13.8 ms on top of drawing of 9 - 10 ms. Not timed yet.
- The stutter at 12.1 s (rounds 1 and 3; a grid attach inside a frame of heavy drawing, above) did not come in
  rounds 4 and 5.

## The capture began after the flight's first mark with OBNG (found 2026-12-15)

Found while cutting the Waterfront's film: its two sides showed different places at the same moment.

- **Measured:** OBVR's `[Performance] StartAfterSeconds` counts from the game's start, a hand script's marks from the
  script's first line. With OBNG the game reaches the script about 3 s sooner. The flights ask for the capture at 58 s,
  timed for the game without OBNG (there it begins 0.3 s after to 1.9 s before the mark `flight`). With OBNG it began
  3.1 - 3.4 s after the mark in every VR flight since 2026-12-09 (1.4 s in the round flown in `power-saver`): the
  Imperial City flight's runs of the release page, the Waterfront's rounds 1 - 7 and the deployed build's flights.
  The first 3 s of a flight with OBNG are in none of those numbers; without OBNG they are (0 to 3 of a flight's 24 to
  134 stutters lie there). The flat flights are not touched: MangoHud logs from the game's start.
- **Measured after the fix, one flight each with OBNG.dll 21498992 and the capture from 1.8 and 2.1 s before the
  mark** (`artifacts/release/covered-flights-20261215.sh`, runs `obng-profile-ic-waterfront-quiet/20261215-153849`,
  quiet, and `obng-profile-ic-flight-quiet/20261215-154217`, `gh` beside its start): the Waterfront 89.7 fps and no
  stutter in its whole 89.7 s, the Imperial City flight 88.6 fps and one stutter in its 90 s (66.7 ms at 45.2 s). In
  the first 3.4 s no frame is longer than 22.2 ms (23.5 ms in the Imperial City flight), the harness's picture of the
  window included. Derived: the gap hid no stutter in these two flights; what it hid in the earlier ones cannot be
  measured any more.
- **The fix:** `tools/measure-fight.sh CAPTURE_EARLIER=<s>` asks for the capture that much sooner (a copy of the
  scenario); `tools/release/measure.sh` sets 2 s without OBNG and 5 s with it for the flights and the films, and
  `tools/release/beats.py <run> --covers FIRST [LAST]` fails a run whose capture misses a part of the stretch. The
  Waterfront's scripts capture 98 s instead of 94. The Imperial City flight's capture fills OBVR's table (262 144
  events, the most `MaxRecords` takes) after 114 - 117 s: it covers `flight` to `leg-5` with these starts, not the
  whole flight to `flight-end` on both sides.
- **The films** (`tools/release/make-video.py`) placed picture k at the k-th beat after the mark. Two errors came of
  it, both measured: a capture that began after the mark put the whole side that much late (the side with OBNG: 3.1 s
  in the flight's film, 1.3 s in the market's, 1.6 s in the harbour's), and `beats.py` leaves frames out (behind a
  menu), which moved every later picture (82 frames in the market's film without OBNG). Now a picture is placed by
  every frame's pose wait (`beats.frames`), and the frames before a late capture are counted from the marks' scene
  calls (`filmlogic.lead_frames`; a scene call is a frame: 2033 calls and 2033 waits between two marks) and spread
  over the gap. Check: the market's and the harbour's films run from one mark to the next, and both sides' last
  pictures now fall within 0.02 s of each other (32.78 and 32.80 s, 23.78 and 23.80 s; before 33.7 and 35.3 s). The
  four VR films were cut again from the same takes; the ones before are in
  `artifacts/release/video/before-sync-fix-20261215/`.

## The Imperial City flight in VR again, the capture from before its start (2026-12-15)

For the release page (`artifacts/release/flight-again-20261215.sh` and two single rounds after it; OBNG.dll 21498992,
the stretch `flight` to `leg-5`, 90 s; the capture began 1.7 - 2.0 s before the mark on both sides). Measured:

| round | without OBNG | with OBNG |
| --- | --- | --- |
| 3 | 80.0 fps, 112 stutters, longest 856 ms (quiet) | 88.8 fps, 0 stutters (beside `gh`, not counted) |
| 4 | 79.2 fps, 118 stutters (beside `gh`, not counted) | 88.7 fps, 1 stutter of 33.3 ms (quiet) |
| 5 | 78.0 fps, 122 stutters (beside `gh`, not counted) | 88.6 fps, 2 stutters: 33.3 ms, 77.8 ms (quiet) |
| 6 | 79.5 fps, 108 stutters, longest 856 ms (quiet) | |

- The numbers are those of 2026-12-11 (80.1 and 80.4 fps, 114 and 108 stutters; 88.9 and 88.8 fps, 1 and 0): the
  3 s the capture missed then with OBNG held no stutter in any of today's flights.
- The `gh` beside three flights is the Warp terminal's own: it calls `gh repo view` and `gh pr view` again and again
  (read from the process tree: the parent is `warp`). Each call lives a fraction of a second, two to four at a time
  at 15 - 60 % of a core. The flights without OBNG beside it are 1 - 2.5 % slower than the quiet ones (derived from
  three against two flights).
- New that day: one update of 60 - 64 ms in two of five flights with OBNG (45.2 s in `-154217`, 69.3 s in `-162451`;
  the render of those frames 2.8 and 3.8 ms). The flights of 2026-12-11 had none above 33.3 ms.
- Looked for it the same evening, not found (`artifacts/release/flight-update-hitch-20261215.sh` and `-b.sh`, runs
  in `flight-update-hitch-runs.txt`): ten more flights with OBNG, four with the timed set and the hitch watch, six
  with the watch alone (`HitchWatch=30`, `HitchWatchFrom=3`, `ScriptRuns=8`), have no update over 45 ms. Two of five
  without a probe against none of ten with one is no proof that the probe keeps it away (Fisher's exact test, 0.10).
  What is measured about the two long frames: the 57.7 and 60.7 ms lie between the end of the present and the next
  scene pass, where OBVR logs no event - the game's own loop, or the main thread not running; no counter of OBNG's
  routes carries a time of that size in those flights, and no script of 8 ms or more runs inside a probed flight
  (the eleven the probe names are the load's). Read in the system's log, unverified as a cause: a Citrix client ran
  on the machine all day (not on 2026-12-11) and logged a broken connection 55 s before the second long frame.
- What the watch shows in every probed flight: the step at 22.1 s of 32 - 37 ms is a grid move (models attached,
  properties pushed down, unused textures purged) - the one stutter the page's flights have at that place.
- Since then the watch is on in every VR measuring run with OBNG (Nadi, 2026-12-15): `tools/release/measure.sh`
  passes `Probe.HitchWatch=30 Probe.HitchWatchFrom=3 Probe.ScriptRuns=8` and prints the count of written steps
  inside the stretch (`watch: ...`, read by `tools/release/hitches.py`, moved there from
  `artifacts/release/flight-profile/`); `WATCH=0` flies without it. Not in film runs and not in the flat game.
  Its cost is inside the spread between flights (88.5 - 88.7 fps in the six flights with the watch alone, 88.6 -
  88.8 in the five without a probe). Such a run is no longer exactly the game as played: a thread reads the main
  thread's stack every millisecond inside a step of 3 ms or more. Numbers measured before and after that day's
  change differ by this.

## The Waterfront's films (2026-12-15)

Takes of `tools/hand-scripts/obng-release-film-waterfront.txt` with OBNG.dll 21498992
(`artifacts/release/waterfront-film-20261215.sh`): VR `obng-release-film-waterfront-alone/20261215-144639` and
`obng-release-film-waterfront/20261215-145408` (a browser beside the second one's flight, up to 146 % of a core),
flat `-alone-flat/20261215-150925` and `-flat/20261215-151302` (both quiet). Measured in the films' own stretches:

| | without OBNG | with OBNG |
| --- | --- | --- |
| VR, 3.5 - 58.5 s of the flight (the recorder films 60 s) | 63.4 fps, 41 stutters, longest frame 867 ms | 88.3 fps, 0 stutters, longest 22.2 ms |
| flat, 3 - 89 s | 212 fps, 5 stutters, longest 57.9 ms | 277 fps, 0 stutters, longest 19.7 ms |

`artifacts/release/video/waterfront.mp4` and `waterfront-flat.mp4`, titled "Imperial City Waterfront with Better
Cities". The frame of 0.87 s without OBNG is the one seen before in this flight (above); after it that side flies
0.87 s behind its plan.
