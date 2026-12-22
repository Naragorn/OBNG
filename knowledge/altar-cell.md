# Cell changes, readiness and fall damage in Remastered

Follows [the hit study](altar-hit.md). Remastered build 19115871, image base
0x140000000, EXE SHA-256 b7be7e6e…f457. Private mirror, own prefix, disposable
save, shared OBVR run lock, no debugger attached in any trial below. Trace and
gate are in [tools/re/altar](../tools/re/altar/README.md#trace-a-cell-change).

## Result

**Measured.** The natural falls start with a callback of the *previous* change.
Remastered holds the actors during a change and releases them with a delayed
callback at the end of the fade-in. The callback does not check which change it
serves. Leave during its short wait and it releases the actors of the next
change, between the old floor's unload and the new floor's arrival. They fall
for about two seconds, are moved back up, land, and TES charges the whole time.

| Departure | Changes | With a fall | Trial |
|---|---|---|---|
| finished change (phase 0) | 6 | 0 | 5 |
| fading in, release already run (phase 3) | 6 | 0 | 5 |
| before the release (phase 4) | 3 | 2 | 5 |
| before the release, stale callback refused | 6 | 0 | 6 |
| behind the finished gate | 22 | 0 | 8 |

## State of a level change

**Read.** 0x1448858D0 returns the state object. OnFadeToGameBegin
(0x14488CA70) writes 3 to +0x78. 0x144887110 and 0x144890380 set the hold at
+0x200 through 0x144970E80, 0x144968EE0 releases it. The two delayed callbacks
0x144881640 and 0x1448817F0 (table 0x147D7BC98, 0x147D7BCA0) test only that
+0x200 is set. Then they release and clear +0x200 and +0x1F1.

**Measured.** Order of a complete change, trial 5:
1. TES sends Change_Level_With_Fade (0x14665FC73 → 0x144704980).
   Detach_Map_From_Persistant_World comes on the same tick when a cell is left.
2. Old level hidden and unloaded within about 0.3 s. Phase 2, hold 1.
3. New level loaded, then shown 3 to 9 s after the request. Hold 0.
   Floor and walking mode follow in the next sample.
4. Phase 4, then 3 (fade-in begins). 0.17 to 0.2 s later the delayed release.
5. OnFadeToGameAnimationOver (0x14488CA30), phase 0. In the setup that was
   9.7 s after the level was shown.

**Measured.** Both failing departures of trial 5 began 78 and 79 ms after the
fade-in started. The release followed 242 and 120 ms after the new request,
in phase 1, and took the hold from 1 to 0. In trial 6 the same callback arrived
in all six phase 4 departures, after 117 to 240 ms. The plugin did not pass it
on, the hold stayed 1, and every fall timer stayed 0.

**Read.** OnFadeToGameAnimationOver also calls 0x144892830, which removes the
state's bindings from two delegates of the fade widget (+0x500, +0x510). The
callback that loads the next cell is bound to +0x500 (0x1448824C0).
**Derived.** An old fade that ends after a new request can remove that request's
load callback. This fits a dungeon that was never loaded in trials 3 and 4,
where the actors fell without end. **Unverified.** The removal itself was not
observed in those two trials.

**Measured.** A request that leaves before the destination was shown crashes.
Trial 1 stopped in 0x144886EB0, trial 3 in 0x143322D6F through the detach
callback 0x1447058B0, which does not check for a missing level object.

## Who writes the damage

**Measured.** The plugin replaces the callback operand at 0x14486972C, reads AV 8
before and after the original consumer 0x146556090, on the same thread and in
the same call. All first falls began at modifier 0.

| Actor | Case | Fall time | Modifier after |
|---|---|---|---|
| Valen (0001FC43) | set to Z 1500, trial 4 | 0.800 s | −70.206 |
| Piner (0001CB97) | set to Z 1500, trial 4 | 1.067 s | −87.836 |
| Player | set to Z 1500, trial 4 | 0.800 s | −66.226 |
| Player, Piner | cell change, trial 4 | 1.867 s | −154.591, −153.751 (difference) |
| Player, Piner, Valen | cell change, trial 5 | 1.867 s | −154.562, −153.722, −163.803 |

**Measured.** In the cell changes the engine first moves the actors up
(0x1465541F0, from about Z −2350 to −476). It does not reset the UE fall timer
at movement+0x11A4. The landing 0.14 s later reports the full 1.867 s.

This settles the open question of the hit study for both NPCs. It does not
prove the writer in its earlier recordings.

## The gate

A scene is ready after five consecutive samples (about half a second) in which
all of this holds. Any miss, a new object identity or a gap over one second
starts over. No timeout opens it.

- The player's cell has an active pairing entry (cell+0x58) and its level object
  (entry+8) was shown and since then neither hidden, unloaded nor detached. A
  detached level that a late load still shows stays refused.
- The change has ended: +0x78 and +0xC0 are 0 and the hold +0x200 is 0.
- Every bound actor is linked, in that cell, walking on a blocking and walkable
  floor with a base, with fall timer 0, and at its TES position.

**Measured.** The earlier signals open too soon. In trial 1 the TES controller
was idle with the right cell ID while no dungeon level existed. In trial 3 a
gate on level and floor alone still allowed the falls, because the change was
not finished. The first full gate therefore includes the phase.

Leaving a cell needs the verdict for the player, a new Viblivion binding needs
it for all bound actors. An attack may move a pawn, so floor and pose alone do
not end an existing binding. Level, change, link and cell do.

**Measured.** Trial 8 made 22 consecutive changes, 11 each way, and left only on
verdict 0. All 22 delayed releases ran before the next request. No owned actor
reported a fall or needed a rescue.
An earlier series in the same trial stopped after two changes: Valen's own AI had
taken him out of the room, and the scene verdict stayed closed (3, not linked).
The 22 changes ran with AI switched off (`tai`).

**Limits.** Interiors only, two rooms. The gate reports, it does not block a door. A caller
must ask it before it requests a change. Refusing the stale callback (build
option ALTAR_HOLD) removed the falls without waiting. It does not cover the lost
load callback, so it is not a substitute for the gate.

## Fall damage belongs to Viblivion

**Measured.** Build option ALTAR_OWN ends a fall report of the three bound actors
before the TES consumer. The same drops from Z 1500 gave `kept` rows with 0.80 to
0.93 s in trials 7 and 8. HP stayed 16, 122 and 201, both NPC modifiers 0.
Reports are logged only. They are not sent to Viblivion, which has its own fall.

**Read.** Viblivion charges falls in Actor::Move from its own controller's
fDamageTime, through DoDamage. **Measured.** Alone, outdoors, its player fell from
Z 9000 to 3257 and went from 80 to −275.41 HP. The indoor drop used
for Remastered is no test there: Viblivion puts the player back on the floor
within five updates.

**Unverified.** The pass-through for an unowned actor under ALTAR_OWN was not seen
in the game. Prior Maborel was put back on the floor at once in four attempts.
A unit test covers the choice, and earlier builds passed every report on.

## A complete hit without a debugger

**Measured.** Trial 8, session 2167054055, builds ALTAR_LOOP, ALTAR_CUE, ALTAR_CELL
and ALTAR_OWN, native Viblivion bb00a7d. The callback operands at 0x144865D4B,
0x144982BCD (melee, 0x146557770) and 0x14486626F (bash, 0x146557B30) lead to the
plugin. It runs on the TES thread, reads the live pair again and writes the
76-byte contact. [relay.py](../tools/re/altar/relay.py) carries it.

| Swing | Epoch | Viblivion | Remastered display | Remastered HP of Valen |
|---|---|---|---|---|
| 1 | 1 | accepted, loss 6.945 | once | 16 → 16 |
| 1 again | 1 | same reply, no second attack | none | 16 |
| 2 | 1 | rejected | none | 16 |
| 2, forged as accepted after the cell change | – | invalid | none | – |
| 3 | 2, all serials 2 | accepted, loss 6.945 | once | 16 → 16 |

**Measured.** Viblivion applied 16 → 9.055 in swing 1 and 15 → 8.055 in swing 3.
Valen is back at 15 when the reply is sent, as in the hit study.

**Derived.** Swing 1 had pushed Viblivion's Valen back by 21 units, while the
Remastered one stayed in place. That probably put him out of reach in swing 2.

**Measured.** Trial 7. A contact without a reserved swing was dropped, with
modifier 0. A reserved contact was rejected while Viblivion's player faced away.
After the 90 s hold had expired Remastered refused to arm.

**Limits.** One player, one weapon class, one room, one target, at most eight
swings per session. Bash was diverted but not exercised. Positions are the subject of the
next sections. Input still comes from a script. No statement about
latency or frame time.

## Single orders between swings (replaced)

First version, commit 4784702, replaced by the stream below. Between two swings
the relay waited until Viblivion's pair rested in two equal observations and sent
both positions as one 80-byte order. The plugin moved the player and
Valen through the paired sender 0x146A06370 of the
[movement study](altar-live.md#call-sites). Each keeps its own ground height.

An order is refused without the current binding (1), during an open swing (2),
if it is not newer than the last one (3), outside the room (4) or more than 160
units away (5). A new swing cannot be armed until both actors stand within one
unit of the order (7). After 20 samples without that the order is lost (8) and
swings stay closed until a new one arrives.

**Measured.** Trial 10, session 1296245663. After the freeze Remastered received
no position command from the console or the test driver, apart from the cell
change itself.

| Swing | Before it | Viblivion | Valen after it (Viblivion) |
|---|---|---|---|
| 1 | Valen to (348, 510) | accepted | (353.05, 489.82) |
| 2 | Valen follows | rejected, out of reach | same |
| 3 | player follows | accepted | (358.11, 469.64) |
| 4, 5, 6 | both follow | accepted three times | (363.16, 449.46), (368.21, 429.28), (373.27, 409.10) |
| 7 | reserved to test an order during a swing, no attack | rejected | same |
| 8 | cell change and new epoch, both follow | accepted, loss 7.134 | (381.41, 393.49) |

**Measured.** All seven valid orders were confirmed on the next sample, about
0.13 s later, to the logged precision of 0.001 units. Between orders neither
actor moved, also not during the seven swings. Valen stayed at 16 HP with
modifier 0. No fall was reported. The refusals for an order during a swing, an
old one, a distant one and one from before the cell change all left both actors
in place.

**Measured.** In swing 2 Remastered reported a contact that Viblivion rejected
at a distance of 127 units. The two reach rules differ.

**Limits.** Viblivion's player stepped up through a test command (operations 15
and 16), not by walking. The move in Remastered is a jump of about 21 units, not
a glide. Orders carry no heading, both players were turned once by hand and the
step keeps the direction. Only resting poses are sent, so a walking opponent is
not covered. The screenshot shows the player in front of Valen and proves nothing
about his place. The room bounds are fixed in the code.

## Positions and headings as a stream

Viblivion writes one 76-byte frame per update: its world, the update number,
place and heading of both actors, and a checksum
([Stream.h](../tools/re/altar/Stream.h)). The plugin reads it on the TES thread
and sends both actors there. One grant ties a Remastered binding to a Viblivion
world. [Place.h](../tools/re/altar/Place.h) ends it when either side changes, when
a frame is more than 160 units away (5), holds no usable place (4) or is not
reached for 20 steps (8). Menus (9) and half a second without a frame (3) only
pause. A swing can be armed only while the shown pair is with the stream (7).
Relay and console send no positions any more.

**Read.** SetAngle (opcode 0x1009, 0x146A17EA0) uses the paired sender
0x146A06370 with the label 0x14868FF28 and the rotation at +0x58, +0x5C and +0x60
in radians. Flags are 0x5D for actors. In 0x1448B9510 bit 0 keeps the place, bit
1 the rotation, bit 2 the scale. **Derived.** 0x5C sets place and rotation in one
call. **Measured.** It does, in trials 11 to 13. The TES angle at +0x60 follows
without the local setter. The pawn's yaw equals the TES heading minus 90 degrees
in every logged row.

**Read.** 0x14484CA90 corrects the place on the way: call site 0x14484CB12 →
0x144854E40 → 0x14497E050. **Measured.** Without a change Valen came out up to 70
units away, mostly by exactly 47.6 units along X, Y or both. That is twice the
capsule radius of 34 UE units. In trial 12 this rejected one swing and lost the
pair. It happened next to the player (closer than 47.6 units) and also 50 to 107
units away from him. **Derived.** Any contact of the capsule is enough, probably
furniture there. **Measured.** The correction runs on another thread than TES. The
plugin now returns the wanted place for the two bound pawns. All others keep the
original function.

**Measured.** Trial 13, session 1348274761, Viblivion at 45, Remastered at 60 frames
per second. Valen fought freely in Viblivion, its player walked after him with the
forward key and faced him.

| | Trial 12, original correction | Trial 13 |
|---|---|---|
| Largest distance to the last sent place | 70.0 | 6.9 |
| Steps with the pair closer than 47.6 units | 29 | 313 of 1018 |
| Swings accepted | 1 of 2 | 5 of 5 in the fight, 1 of 1 after a cell change |

**Measured.** Time between two steps was 33 ms in the median, 47 ms at the 95th
percentile. At a cap of 30 frames it was 66 ms. The game delivers the timer on
every second frame. While bound, TES and UE place agreed within 0.002 units in all
708 samples. Valen stayed at 16 HP in Remastered, no fall was reported.

**Measured.** A grant for another life of Valen ended at once and blocked the next
swing. An old grant was refused after the cell change. A new one followed again.

**Read.** A contact now has to match one of Viblivion's own last 30 updates, with
both actors in the same one ([Stream.h](../tools/re/altar/Stream.h)). It no longer
needs both to stand still. Reach and facing are still checked at the time of the
decision. Once the presentation follows, Viblivion answers in the update after the
hit instead of waiting for the target to rest.

**Limits.** Valen's own
blows and the health they cost Viblivion's player are not shown. Each actor keeps
Remastered's ground height, stairs were not tested. Pitch is not transferred. The
player in Viblivion walked by a test command that presses its forward key, and the
swing is still a script click in Remastered. Pausing in a menu is covered by unit
tests only. Still one room, one weapon class, one target, eight swings and a hold
of 90 seconds.

**Corrected.** The 6.9 units are not only one step of delay. Remastered moved the
pair itself, see the next section.

## Staying in place

A contact may differ from Viblivion's place by 4 units. Remastered moved the bound
pair further than that in two ways, and one swing of trial 16 was refused for it.

**Read.** Overlapping pawns report to a registry (0x144868450, removed by
0x144851910). Its update 0x144869910 writes a parting speed to the movement
component at +0x1188. Walking (0x14480C0D0) adds it to the pawn's own speed at
0x14480C4E5, the update clears it afterwards.

**Measured.** Trial 18: the field held 200 cm/s for the player and 150 cm/s for
Valen in the median. The moves happened inside the walking function only, away
from the other pawn, and grew with the frame time and not with the overlap.

**Read.** A capsule inside another shape is moved out of it by the slot +0x550
(0x142FF5820). **Measured.** This moved Valen near x 460, y 280 to 360 only. A
picture shows a door frame in front of him in the fight. **Derived.** That is the shape.

The plugin clears the speed before the move and answers the slot with "not moved".
Both apply to the bound pair only. **Measured**, steps more than 4 units off:

| | Before | Now |
|---|---|---|
| Closer than 47.6 units, same session (trial 18) | 34 of 127 | 0 of 33 |
| Valen near the door frame (trial 18, trial 17) | 119 of 825 | 0 of 321 |

Trial 17 had only the second change, trial 18 only the first. Trial 19 has both: the
largest distance was 0.05 units for the player and 1.53 for Valen. Eight of eight
swings were accepted, one of them after a cell change.

**Limits.** The figures can now stand inside each other or inside furniture as far as
Viblivion puts them there. All other actors are still parted.

## Keeping the heading

In trial 19 the first join after a cell change ended with verdict 8, and so did a
second try. Valen's place was right, but his heading stayed 0.3 to 0.4 rad off.
Viblivion had him look away from the player, Remastered turned him towards the player.

**Read.** After each move the slot +0x8B8 (0x142FEF550) turns a pawn towards the
wanted rotation of its controller (slot +0x7A0, stored at controller+0x310), when
bit 4 at +0x2D8 is set. The rate is at +0x2C0, yaw at +0x2C8.

**Measured.** Trial 20: the bit is set at rest as well. A written heading normally
moves the wanted rotation along, so nothing is left to turn. **Derived.** It fails only
while the game keeps its own wanted rotation. The 0.345 rad in 33 ms of trial 19 are
600 degrees per second. Released, Valen stood exactly towards the player.

The plugin skips the turn for the bound pair. In trial 20 the wanted rotation was
held 180 degrees off by hand, in one session with a switch in the test build:

| Rate, degrees per second | Largest error, original turn | Without the turn |
|---|---|---|
| 200, the value at rest | 0.177 and 0.117 rad | 0.000 and 0.000 |
| 600, as in trial 19 | 0.524 rad, not there for 48 steps | 0.000, one swing accepted |

**Limits.** What made the game hold the rotation in trial 19 is unknown, it did not
happen by itself in trial 20.

**Measured.** Trial 21 ran the build without the test switch. All three joins worked:
in the fight, after a cell change with Valen looking away from the player, and with
the wanted rotation held elsewhere at 600 degrees per second. Six of six swings were
accepted. The largest distance was 0.05 units for both, the heading was exact once a
step had been carried out. No fall was reported.

## Walking

Viblivion's frame carries the pace of both actors as well. It is
measured over the last 130 ms. Below 30 units per second it is zero.
[Gait.h](../tools/re/altar/Gait.h) turns it into the two values the game itself
walks by.

**Read.** Both pawns move with one VPairedPawnMovementComponent (pawn+0x770, vtable
0x147D038F0). The locomotion instance 0x1447D1AA0 takes speed, direction and play
rate from its velocity at +0xD0. The pawn's tick 0x144869110 sets the tag
Input.Locomotion.Move while the requested velocity at +0x570 or a key gives a
movement, and tests X and Y one after the other. The state machine then enters
Walking or Running and sets the tag Actor.Locomotion.Moving. In the movement update
0x142FFED80 the slot +0x7F8 (0x144817C60) runs before the move and the slot +0xA10
(0x142FD1430) after it.

**Measured.** A key press in Remastered shows the same chain (trial 14). Velocity
alone starts the speed but no walking state. It also works while TES is held, and
the component then moves the pawn by itself. **Derived.** The plugin therefore
clears the velocity in the first slot and writes both values in the second. Only
the bound pair is touched. It is given back when the grant ends.

**Measured.** Trial 16, 60 frames per second. The slip is the speed of the slower
foot against the body over 0.1 s, median. Without an animation it is 1.

| | Body, cm/s | Slip |
|---|---|---|
| Player with a key in Remastered, no coupling | 283 | 0.55 |
| Valen in a free fight in Viblivion | 138 | 0.52 |
| Player beside him, short moves | 123 | 0.66 |
| Player on a longer way after a cell change | 178 | 0.17 |

The natural run includes starts and stops, so the rows are not exactly comparable.
With a limit of 8 units per second the shoving beside Valen turned the player's steps
around 83 times in 18 s, with 30 it was 3 times in 24 s. Three of four swings were
accepted, the fourth was lost to the parting above. After a release no pawn kept walking.
At 320 cm/s Valen walked, at 450 he ran. That speed was written by hand, no coupled
actor was that fast.

**Limits.** Moves below 30 units per second still slide. Sneaking, swimming,
jumping and turning on the spot are not transferred.

## The target's own swings

Viblivion decides when Valen attacks. Remastered plays the swing and reports whether
it touched the player. Viblivion then decides about hit and damage.
[Swing.h](../tools/re/altar/Swing.h) holds the rules of both sides.

**Read, Remastered.** The combat controller (0x1466CEA30) sends the label
Start_attack (0x148627180) with the animation group through 0x146597FC0. Its receiver
0x14472F880 puts an input tag on the pawn, for groups 20 and 21
Input.Action.Combat.Attack.Light, for 22 to 26 Attack.Power. A key press sets the same
tags. Weapon_Drawn_Sync (0x148619220, sender 0x14659C940, receiver 0x144730990) sets
the drawn weapon at pawn+0x810. The plugin sends both, the game picks the animation.

**Read, Viblivion bb00a7d.** Action 2 is an attack and the groups have the same
numbers. The hit moment calls the virtual Actor::AttackHandling without a target. The
linker's `--wrap` leads that call through LoopSource.inl.

**Rule.** The frame carries the number and group of Valen's latest swing.
The plugin answers with the latest swing on screen and the last one that touched the
player. Viblivion holds its own hit moment back for up to 30 updates. On a contact it
checks both places against its last updates, checks that Valen faces the player within
his reach and calls the original function. Without a contact the swing is a miss. A
swing that Remastered did not show is Viblivion's alone.

**Read.** A pawn with bRestrictedMeleeTargeting (+0x868) reports contacts only with
targets on its list AllowedMeleeTargets (+0x818), tested in 0x144864560. **Measured.**
Trial 22: Valen has the restriction and an empty list. None of his first 69 swings
touched the player. After the byte had been cleared by hand 45 of the next 62 did. The
plugin clears it while Valen is bound and puts it back afterwards.

**Read.** The movement update calls slot +0xC28 (0x142FCFF40), which divides the path
of the animation by the time and gives a speed. **Measured.** Trial 22: during swings
Valen stood up to 10.39 units beside his place, before the first swing 1.53 at most. The
plugin returns zero there for the bound pair.

**Measured.** Trial 22, light swings about 430 ms apart: contacts came 28 to 162 ms or
199 to 399 ms after the order. Each of the early ones followed a swing without a
contact, or one whose contact had been early as well. **Derived.** They belong to the
swing before. The plugin counts a contact within 180 ms for that one.

**Measured.** Trial 23, the build with all of this, 52 swings in two couplings with a
cell change between them: 42 touched the player, the first one included. Viblivion let
all 42 land and took the health from 80 to 70.20. The other ten cost nothing. Contacts
came 221 to 595 ms (light) or 290 to 896 ms (power) after the order. In 1253 steps Valen
stood at most 0.05 units beside his place, the player 0.044. The restriction read 1
before and after each coupling and 0 in the first one, where it was looked at. The
player's own three swings were accepted and nobody fell.

Three of the ten (12, 22, 23) have no settled line in the log: the next swing reached its
hit moment while they still waited. They count as misses like the others.

**Limits.** One room, one weapon and one pair of actors. Blocking has its own
[section](#blows-on-a-guard).

## What the player lost

Viblivion's player loses the health. Remastered shows the bar, the recoil and the blood
at the edge of the screen. Its own saved health is not touched.

**Read.** The HUD sends Set_New_Health_Bar_Value (0x1486381F8) from two places,
0x1466FD4F1 and 0x1467004D3. Both name the receiver 0x14476DB70 and send one float,
current by maximum health. 0x14492F100 writes it to the widget's model at +0xD0. The
plugin takes the receiver's place at both and passes on Viblivion's part while the pair
is bound. 0x1467002D0 with 8 makes the HUD send it again.

**Read.** The hold (0x146571D70) enters a menu mode, which hides the HUD. 0x1466FE270
shows it and 0x1466FE110 hides it. **Measured.** Trials 23 and 24: no HUD in the
pictures of the hold before, HUD with bar after the plugin called 0x1466FE270 once for
each coupling.

**Read.** An ordinary melee hit calls 0x144865960 at 0x14485E36B to show the reaction:
voice, animation listeners, the pawn's own event. Damage is written elsewhere. The
plugin calls it on the UE game thread with point, direction and weapon as the game
derives them. 0x1466FE170 shows the blood with the attacker and the share of the health
lost. The game leaves it out below MinDamagePercentForBloodDropAppearance, **measured**
0.01. The bar blinks below HealthBarBlinkProgressThreshold, **measured** 0.35.

**Rule.** The frame carries the part of the bar by the formula of Viblivion's
own HUD, the number of blows that cost health and the loss of the latest. Each new number
gives one reaction. Blows from before the coupling are not shown.

| Measured | Trial 24, two couplings | Trial 25, start at 18 of 80 HP |
|---|---|---|
| Blows that Viblivion let through | 33 | 26 |
| Reactions sent | 33 | 26 |
| Viblivion's health | 80 to 68.25 | 18 to 11.26 |
| Bar, as points of 80 | 80 to 68 | 18 to 11 |
| Remastered's own part of the bar | 1.0 throughout | 1.0 throughout |
| Head turned within 350 ms, smallest to largest | 33.8 to 60.7° | 31.3 to 61.5° |
| Farthest from its place, player and Valen | 0.036 and 0.031 units | 0.048 and 0.032 units |

Head angles are from the first coupling. Between the blows the largest was 29.9° and
32.2°. In trial 25 all pictures of the fight show red edges, in trial 24, with losses
below 1 %, none do. After the release the bar was full again and the edges were clear.

**Unverified.** Whether the red edges come from the blood message or from the low bar,
both applied in trial 25. The voice was sent but not listened to. Not tested: the
player's death, the first-person view. The inventory and other menus still read
Remastered's own health.

## Blows on a guard

Viblivion decides who has the guard up and whether a blow ends on it. Remastered shows
the stance, the shaken guard and the attacker thrown back. Works for the player's guard.
For Valen's guard only the stance has been seen. The rules are in
[Guard.h](../tools/re/altar/Guard.h).

**Read, Remastered.** TES SetBlock (0x1465C7F30) sends Set_block (0x148618808) with one
bool through 0x14659C940 to 0x14472F6F0. The receiver adds or removes the pawn's input
tag Input.Action.Combat.Block, as a key press does. An ordinary melee hit gives one
record to both ends: OnCombatHitDeal (0x14485D970, attacker) and OnCombatHitTake
(0x14485E3C0, victim).

| Offset | Field |
|---|---|
| +0x00, +0x08 | attacker, target |
| +0x10, +0x14, +0x18 | HealthDamage, FatigueDamage, BlockedPercentage |
| +0x1C, +0x1D, +0x20 | bow, spell, projectile (weak pointer) |
| +0x28, +0x29 | bDoesTargetBlockHit, bDoesTargetPerformBlockAttack |
| +0x2A, +0x2B, +0x2C | staggered, knocked down, bDoesAttackerRecoil |
| +0x2D, +0x2E, +0x30 | alive afterwards, sneak attack, KnockbackForce |

With +0x28 set the victim gets the tag Input.Action.Combat.BlockingHit. With +0x2C the
attacker gets Input.Action.Combat.Recoil. Deal also plays sound and effects when
BlockedPercentage is above 0, and the ordinary reaction when HealthDamage is not 0.
Neither function was seen to write health.

**Read, Viblivion bb00a7d.** Action 6 is a raised guard. SetBlock refuses without a
shield or a drawn weapon. AttackHandling takes CombatFormulas::CalcBlock off the damage,
then calls BlockHit on the victim and Recoil on the attacker. If CheckBlockStagger
says so the victim starts group 29, a counter blow, and the attacker does not recoil.

**Rule.** The frame (152 bytes) carries both stances and for each side the number of
blows on the guard, the part stopped, the health still lost and whether the attacker
recoiled. LoopSource.inl recognises such a blow after AttackHandling: the victim had the
guard up and the attacker is in action 7, or the victim in group 29. The plugin sends a
stance on each change and once at the start. For each new number it calls Deal, then
Take, on the UE game thread, and leaves out the plain reaction to the same blow. On
release it lowers a guard that it raised.

**Measured.** Trial 28, one coupling, Valen fighting for 20 s, the player with a claymore:

| | |
|---|---|
| Blows on the player's guard in Viblivion | 11 |
| Shown as such, sent by the plugin | 11 |
| Pawn tag BlockingHit on the player, Recoiling on Valen | 11 and 11 |
| From the plugin's order to the tag | 0 to 35 ms |
| Damage stopped, by a block skill of a beginner | 1.2 to 1.8 % |
| Blows without a guard, plain reaction | 19 |
| Remastered's own player health | 201 throughout |
| Valen's guard, raised by his own AI | 4 times, tag Blocking 4 times |
| Farthest from its place, player and Valen | 4.90 and 0.05 units |

Times come from two samplers of 10 ms and more. The pictures show the raised sword,
sparks and the player thrown back.

**Open: the player leaves his place.** In 14 of 933 steps the player stood 0.5 to 4.9
units beside his place, all of them 0.2 to 0.35 s after a blow on his guard, after 4 of
11. He was back within the next steps. Without blocking the largest offset in trials 23
to 25 was 0.05. **Derived.** The animation of the shaken guard moves the pawn by a way
that `animated` in Place.inl does not hold back. Find that way first.

**Open: the player's blow on Valen's guard.** It is written and built, never exercised.
Operation 22 was to keep Valen's guard up in Viblivion, but his stance never changed
and four swings landed in full (6.945 each). SetBlock was refused or undone at once,
**unverified** which. He wore the iron shield 000352C1 in both games, was restrained and
had not drawn his fists. In the fight his own AI raised the guard, so a swing during the
fight, or operation 22 after drawing, are the next things to try.

**Not tested.** The counter blow of group 29 (counted, but shown as an ordinary block),
arrows and spells on a guard, a broken shield, the release of the hold while a guard is
up, a second coupling in the same session. Trial 27 is no evidence: the player had not
drawn his weapon in Viblivion, so no guard went up.
