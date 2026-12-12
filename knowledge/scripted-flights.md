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
