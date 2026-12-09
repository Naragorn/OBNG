# The player's movement pace: walk, run, and the gamepad's factor

How Oblivion.exe 1.2.416 turns the player's input into a walk or a run and how
fast the legs and the step go. Found for OBVR's analog walk (2026-10-31).

## Read in the EXE

- **Speeds.** Actor walk speed 0x005E3590 and run speed 0x005E3750: thiscall,
  no arguments, float in ST0, plain `ret`; both begin
  `83 EC 10 56 8B F1 8B 06` and return 0 when vtable +0x25C is true (meaning
  unverified). GetCurrentSpeed 0x005E65B0 picks by the movement flags: 0x200
  run, 0x800 swim, 0x2000 fly, else walk.
  - Walk (0x00547C00): `fMoveCharWalkMin 90 + Speed x 0.01 x (fMoveCharWalkMax
    130 - Min)`, times `(1 - w x fMoveEncumEffect 0.4)` (no weapon drawn:
    `fMoveEncumEffectNoWea 0.3` and `x fMoveNoWeaponMult 1.2`), times
    `fMoveSneakMult 0.75` sneaking (0x400 without 0x800). Creatures use
    fMoveCreatureWalkMin/Max.
  - Run (0x00547D00): walk x `(fMoveRunMult 3.0 + Athletics x 0.01 x
    fMoveRunAthleticsMult 1.0)`.
- **The step is root motion.** UpdateMovement 0x0063C730 takes the step from
  the movement animation's root motion (0x004723A0, ActorAnimData +0xC..+0x14),
  then calls Move (vtable +0x1B4) with it. The animation's rate (+0xBC) is set
  in 0x005FCAB0 (0x005FE03B..0x005FE06C) as GetSpeed / the animation's authored
  speed x a factor. There is no backward or sideways multiplier (the strings
  fMoveBackwardMult / fMoveSideMult are not in the EXE).
- **The gamepad's factor 0x00B14E58** (.data, 1.0 in the file). The player's
  handler 0x00671620 writes `|stick| x 0.02`, at most 1, only when a gamepad
  stick is deflected (0x00672144, 0x00672185), and hands it to 0x005FCAB0
  (0x00672E0D). So it scales the legs and the step together.
- **Always Run** is the byte PlayerCharacter +0x58B (the control toggles it at
  0x00671E82). Off: the Run control held sets 0x200. On: Run not held runs,
  Run held walks.
- Per frame without a horse: SetMovementFlags (0x00631B50) at 0x006725A5, the
  animation update 0x005FCAB0 at 0x00672E0D, then UpdateMovement at 0x00672EFD.

## Measured in the game (OBVR harness analog-walk, 2026-10-31 13:50)

- The harness character: walk 114.5, run 355.0 units a second (the getters'
  values, logged).
- The factor written as 0.63 with the walk: 71 units in the first second
  (72 expected); 1.0 with the run: 346 in the first second.
- The octant's step turned by 15 degrees inside Move still walked through the
  character controller: 29.9 degrees measured for 30 asked.

## What a modern engine does instead

An analog locomotion input (a 0..1 magnitude and a direction) blends the
walk and run animations by speed (a 1D blend space) and drives the
controller from the wanted velocity, with the animation's rate matched to
it; root motion is optional. Oblivion has the factor, but only the gamepad
feeds it, and only one animation plays per gait.

## The factor is clamped to 1 every frame (read and measured 2026-10-31)

- Read: in 0x00671620 the clamp `if (1.0 < factor) factor = 1.0` on 0x00B14E58
  sits outside the gamepad's branch, so it runs every frame; a value over 1
  written from outside never reaches the animation update.
- Measured: 1.40 written each frame, the run stayed at 355 units a second.
- The call that hands it on: `fld [0x00B14E58]` at 0x00672E04, `fstp [esp]`,
  `call 0x005FCAB0` at 0x00672E0D (thiscall, the pace and the turn factor,
  `ret 8` at 0x005FE2DF). Taking that call and passing 1.40 gave 494 units a
  second (x1.42) with the run's legs.

## A blocking player walks (measured 2026-11-26, OBVR)

- Measured [M] (OBVR harness arm-swing-weapon.txt, Linux under Proton, no
  SteamVR, runs 20261126-162811-slot1 and 20261126-162952-slot1 in the OBVR
  worktree's artifacts/hand-script): the harness character with an Iron
  Longsword drawn and a torch in the left hand, the left stick pulled fully
  back (the analog walk's run, its pace factor 1). 1.5 s with the torch low:
  482 units (322 a second, the run accelerating to its 355). The next 1.5 s
  with the torch raised into OBVR's block (its block control held, the game
  blocking with the torch): 160 units, 107 a second - the harness
  character's walk (114.5 a second, measured 2026-10-31). The same in both
  runs (two OBVR builds that do not touch the block).
- Not read: where in the EXE the block turns the run into a walk (the run's
  movement flag 0x200 is set from the Run control in 0x00671620, read above;
  the block's own check of it is not found yet). No GMST names a block's
  move speed (none among the fMove* settings in the EXE's strings).
- What it meant for OBVR: a pump of the arm-swing run raised the torch hand
  into the block at each forward swing and broke the run (OBVR's
  controls-spec, "a pump of the run or a weapon's stroke").

## Swimming: the Athletics use and the step's height (read 2026-11-27, OBVR)

- Read [R] (`0x00671620`, the player's control handler): the process's
  movement flags (its vtable +0x2C0) with swim 0x800 (`0x005E0530`) and any
  direction 0xF (`0x005E05B0`), not mounted: a timer at PlayerCharacter
  +0x5A0 grows by the frame time and past 1 s calls the skill use (vtable
  +0x39C) with (0x0D, 1, 0) - Athletics, use 1, the swim use - and restarts.
  The run's use is (0x0D, 0, 0) under 0x200 with its own timer at +0x59C;
  sneaking (0x400 without 0x800) goes to Sneak (0x1F) instead, under further
  conditions not read here. The slot +0x39C
  is the skill use: Actor::Move 0x005EFAE0 calls it with (0x1A, 1, 0),
  Acrobatics, on landing.
- Read [R]: GetCurrentSpeed 0x005E65B0 picks the swim walk 0x005E3920 / swim
  run 0x005E3AD0 by 0x800 (with 0x200 for the run).
- Read [R]: the controller's move 0x0065AF30 turns the step into the world and
  back with 0x0070FDD0, a rotation about z alone; the step's z reaches the
  controller's input unchanged, beside the actor's three angles (+0x20..+0x28).
  Not read [U]: what the swimming state (the controller's vtable +0x80, Havok
  side) does with the input's z and with the pitch - vanilla's swimmer dives
  where it looks, so the pitch is used past this point.
- What a modern engine does instead: a swimming state with its own 3-D
  velocity (buoyancy, drag, input as a desired velocity in the view's or the
  hands' frame), the skill progress counted from distance swum rather than from
  keys held for a second.

## On a horse: the same controls, a turn of its own (read and measured 2026-12-03, OBVR)

Found for OBVR's riding by the reins (OBVR `docs/riding-reins-spec.md`).

- Read [R] (rea-all `0x00671620.c`, the names from tes4decomp's
  `PlayerCharacter.cpp`): mounted, the player's handler reads the same
  controls as on foot and gives them to the horse. Forward and Back set the
  horse's movement flags, Run makes the walk a gallop.
- Read [R]: the left and right controls do not strafe. Each ramps a turn
  speed of its own (`g_fHorseTurnLeftSpeed`, `g_fHorseTurnRightSpeed`) by
  `iHorseTurnDegreesRampUpPerSecond` (80) up to `iHorseTurnDegreesPerSecond`
  (45) and calls the actor's turn-by (`ModHeading`, 0x00659B90) on the horse
  with speed x frame seconds x `fPCTurnScale`. The handler writes that scale
  as 1.5 on every mounted frame, so a held control turns the horse at 67.5
  degrees a second after 0.56 s of ramp.
- Read [R], bytes checked in the EXE: the two calls are `E8 rel32` at
  0x0067247B (left) and 0x006724FF (right), both to 0x00659B90.
- Read [R]: `Actor::PickAnimations` (0x005FCAB0) takes the gamepad's pace
  factor 0x00B14E58 for the player's mount too. Not measured: whether a
  factor under 1 gives the horse a slower gallop as it gives the player a
  slower run.
- Measured [M] (OBVR harness horse-ride-compass.txt, Linux under Proton, no
  SteamVR, run 20261203-120724-slot2 in the OBVR reins worktree): the left
  control held 2.5 s at a stand turned the horse 148.4 degrees, the right one
  149.2; the ramp and 67.5 a second give 149.8. Held 1.5 s while riding
  forward: 80.9 and 81.9 (82.3 expected). The horse turns on the spot: 1.9
  units moved in the 148 degrees.
- Measured [M] (reins-ride.txt, runs 20261203-120120 and 20261203-120704):
  OBVR takes both calls and hands the turn on times a share. A share of 0.55
  for 3 s turned the horse 100.0 to 100.7 degrees (100.9 expected), 0.44 for
  3 s 79.8 to 80.1 (80.7). So the turn's rate can be scaled at the call
  without touching the ramp or the flags.
- Measured [M], same runs: the mounted walk covered 284 to 301 units in 4.2 s
  from a stand, the gallop 977 to 1042 units in 2.2 s; backing 164 to 166
  units in 4 s.
- A console line with the horse's reference before it (`0002008C.setpos x
  ...`) handed whole to xOBSE's `RunScriptLine2` did nothing; the same
  command run with the horse as the calling reference moved it. Guessed [G],
  not checked: the script compiler reads a name that starts with a digit as
  a number, so only form IDs that start with a letter (`FF000BAF.resurrect`
  worked on 2026-10-23) pass as a reference's prefix.

- The pace factor reaches the player's mount (2026-12-09, OBVR's fluid pace
  by the reins). Read [R]: the movement animation's update `0x005FCAB0`
  starts with `if (actor->vt[+0x388]() == player) { turn = [0x00B14E5C];
  pace = [0x00B14E58]; }` - for an actor whose rider is the player it takes
  the player's two factors in place of its arguments (+0x388 as the rider is
  derived [D] from this use and from +0x380 being the mounted horse). The
  handler writes the factor only from a gamepad's stick, so with keys it
  stays where it was last written.
- Measured [M] (OBVR harness reins-ride.txt, Windows, no SteamVR, run
  20261209-225709, OBVR writing the factor each frame of the ride): at 0.89
  falling to 0.85 the horse walked 134.4 units in 2.2 s from a stand, at
  0.56 it walked 82.7 units in 2.0 s (41 a second against 61); the gallop at
  1.00 made 282 units in 0.7 s. So a mount's speed can be set analog inside
  each gait with no hook; only the change of gait stays a step.

What a modern engine does instead: a mount takes an analog steering value
and a wanted speed, turns by a rate scaled with both, and blends its gaits
by speed. Oblivion has two gaits and a digital turn with a ramp; the analog
part has to be put in at the call.
