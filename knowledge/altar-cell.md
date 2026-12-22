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
swings per session. Bash was diverted but not exercised. Viblivion's changed
position after a hit is not yet applied in Remastered, so the next swing needs
both sides aligned again. Input still comes from a script. No statement about
latency or frame time.
