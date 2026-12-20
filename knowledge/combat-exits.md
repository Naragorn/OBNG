# Guard joins, scripted movement and combat exits (2026-12-20)

**Read.** Both the slot EXE and native `bb00a7d` (TESScriptFunctions.cpp:350,
6987, ProcessLists.cpp:3073, Actor.cpp:3132) include a broad sweep
when moving an actor (0x00512540) or clearing an alarm (0x00501D80).
ProcessLists::StopCombatandAlarmonActor (0x00675D50) visits all four
process levels and asks combatants on the two highest to stop combat
against the actor. Actor::StopCombat (0x005F6330) gathers teammates
at 0x005F63BD, checks ally removal at 0x005F63FC, queries events at
0x005F641D and removes members at 0x005F643A. The team request takes
all levels (4), unlike the periodic call (0). The game can change
team fields and remove members before the next search.

**Read.** OBNG `a0676bf`, [Probe] CombatScriptTags=1 with the scoped
step timer records the longest inclusive call ≥1 ms per selected function.
ScriptRunner::Run (0x00517330) carries script and owner in argument slots
1 and 2. MoveTo (0x00512870), StopCombat (0x00501D30) and
StopCombatAlarmOnActor (0x00501D80) carry script and subject in slots
5 and 3. Checked against TESScriptRunManager.cpp:62, TESScript.h:121
and the slot instructions. Inclusive script times can overlap each
other and the exclusive categories. A tagged script is not necessarily
the only script in a step.

**Measured.** 193140-no-walkers, long flat stress, 40 timers, 97/100,
[lookup results and settings](combat-events.md#timing-the-extended-guard).
All timestamps relative to wave150. Steps include probe overhead. The
times in EventAdd use the performance counter around the add call.
The scoped timer uses CPU ticks and subtracts instrumented children.
These two measures overlap. Do not sum them.

| Serial | Time | Step ms | Lookup ms | Outside ms | Principal work |
|---|---:|---:|---:|---:|---|
| 25047 | +15.68 | 216.844 | 13.367 | 203.477 | 5,895 guard attempts in 131.637 ms |
| 25204 | +24.98 | 360.688 | 20.427 | 340.261 | 9,168 guard attempts in 268.410 ms |
| 25448 | +42.39 | 618.869 | 16.916 | 601.953 | Three MoveTo calls in 550.008 ms |

## Guards

**Measured.** No guard failure in the active-event lookup on either
of the first two steps. The first matched 19,190 of 29,011 visits and
the second 24,667 of 30,384. The latter spent 268.95 ms exclusively in
AddActorToEvent (0x0067CDB0), 24.42 ms in Swap, 13.12 ms in the rest of
EnterCombat (0x0064BBC0), 10.06 ms in DetectActor (0x00640900), 9.89 ms
in UpdateHighList (0x00677EC0) and 7.20 ms in skeleton work. The
longest guard calls in the two steps had references 24461B78 and
24461B74 respectively. EventAdd records the longest in each category,
not the actor of every call. Across the final wave, guards accounted
for 416.08 ms in 15,610 calls, versus 64.51 ms for 2,271 calls blocked
by the player as a member.

**Read.** The slot log identifies Maskar at 24. The local ESP maps
the two ACHR records to MOOCellImperialLegionRecruitSoldier01
(base 01461B6D) and MOOCellImperialLegionRecruitArcher01 (01461B6C).
The guard exclusion from team planning is separate from the lookup
fallback on a fleeing NPC. At 0x0067CDB0 chase handling precedes the
explicit team branch at 0x0067CE28. If no team is supplied, even a
duplicate gets a full team search before the membership test at
0x0067CED6. See SpectatorPackage.cpp:660–710.

**Derived.** The original 180229-player step also had a high hit count
(28,591), more than twice that of serial 23455 (13,937) for similar
query volume. A matched event can lead to attempts to join. These
counts are consistent with a join burst. **Unverified.** Whether any
of the 344.486 ms in that older step were spent adding guards. A hit
does not establish an add or identify its caller.

**Read.** Class B experiment `f3d35ae`. With [Route] CombatJoin=1 and
[Probe] CombatJoinSources=1, CombatGuardTrial=1, alternate ABBA by
guard attempt at 0x0064C230. A passes the original team. B checks for
a duplicate and passes explicit zero only if the list and dispatches
are supported. The original still handles the guard, player pursuit,
allocation, duplicate test and free. No disposition query moves ahead
of the guard check. The timer includes B's scan. Count guardOriginal
in B, including its original team search. Keep player entrants on the
existing path. No change to either installed game or default route.

**Measured.** The 194300-no-walkers replay had no guard attempts.
The 193834 launch had no free slot and produced no capture. To exercise
the branch, `7c365a9` adds a separate `guards` scenario. The first
group of five in each of waves 100 and 150 uses Oblivion.esm
ImperialLegionSoldier (0018B118, class Guard 00034E6E). Keep all
other spawns, positions, settings and times. The control schedule
rejects the changed commands. Never pool these runs with stress.

**Measured.** Exclusive 200228-no-walkers, long flat guards run.
Same `f3d35ae` DLL `15a4226166cd5b0c` and INI `54f819b06e3906e8` as
194300, including alternating lookup mode 8. Last checkpoint 96/105.
Only the expected stereo metadata check failed. The trial alternates
within a step, so the two arms share every full step. Over the 1,208
steps from wave150 through log end (+78.509 s), including zero-work
steps, B cost less per attempt in 39 of 47 steps with both arms.

| Arm | Calls | Total ms | Mean µs/call | Worst call µs | Mean ms/step | Worst ms/step |
|---|---:|---:|---:|---:|---:|---:|
| A, stock guard search | 33,358 | 807.66 | 24.212 | 93.4 | 0.66859 | 117.570 |
| B, check duplicate first | 33,356 | 35.43 | 1.062 | 55.0 | 0.02933 | 3.917 |

**Measured.** B identified 32,743 duplicates. The other 613 attempts
still ran the original search. Both maxima occurred in serial 28588
(+48.522 s). In this single 207.231 ms step, 5,232 A attempts took
117.5696 ms and 5,232 B attempts took 3.9172 ms. **Derived.** Mean
elapsed time per guard attempt fell 95.6% with all fallbacks included.
**Unverified.** Full-frame saving with only B, uncommon guard and
modded pursuit states, and speedup on native. The duplicate-only
planner is shared C++ but the guard trial is connected only to Classic.
Keep this class B experiment opt-in. Avoid speculative disposition
checks or omitting the add call entirely.

## Moving a marker

**Measured.** At +42.39 s, the longest ScriptRunner::Run (0x00517330)
was 550.258 ms for 242A81EC. One MoveTo (0x00512870) alone took
547.119 ms, from script 242A8FA2 on 24464488. Three moves and three
alarm sweeps took 550.008 and 549.988 ms inclusive respectively.
The same step had 465 team collections (180.001 ms exclusive), 465
controller stop calls (0x0061DB00) and 767,228 CheckRemoveAlly calls
(0x00615010, 319.057 ms exclusive). Their instrumentation also costs
time. These are counts of calls, not distinct actors or removals.
The trace gives per-step totals, not a call tree for a single move.

**Measured.** The reverse lookup run 194300-no-walkers (`f3d35ae`)
repeated this with another marker. Serial 22249 took 601.638 ms,
9.336 ms in lookup. MOOAIWantedFunctionScript (242A8FA2) spent
545.836 ms in one MoveTo (0x00512870) on 24464483. In the step,
848,989 CheckRemoveAlly calls took 312.107 ms and 302 team collections
190.157 ms exclusively. **Read.** 01464483 is MOOCellMarkerWanted22
with the same creature base as 01464488.

**Read.** Maskar's MOOAIScript (012A81EC, lines 30–41) calls
MOOAIWantedFunctionScript (012A8FA2). Its line 53 moves the marker to
a door. MOOCellMarkerWanted12 (01464488) is an ACRE whose base is
MOOCreatureMarker (CREA 0146447C). **Derived.** It takes the actor
branch even though it serves as a marker. A marker move can force
combat processing across the scene. The script commands do not
themselves contain the expensive ally list traversal.

**Read.** CombatController.cpp:1711, CombatController.h:918,926
and the Classic instructions at 0x00615010–0x00615049 show the
attacker exclusion (+0x3C), a remove from CurrentAllies (+0x15C)
followed by a recount (+0x178), even after an unsuccessful removal.
0x0065C620 removes only the first matching node. Native `bb00a7d`
has the same operations in CombatController.cpp:1714.

**Derived.** First test a cache confined to a single StopCombat
team-consumption loop. Retain the original group collection and
ordered team writes. Only suppress a repeated controller/actor
removal after proving absence and the same count. More than one
occurrence in CurrentAllies requires more than one removal. Discard
the cache at loop end, re-entry, unknown virtual calls or mutation.
The periodic high-process filter and unconditional deduplication
would be wrong here. Compare resulting lists and counts, including
sparse lists and repeated actors, before routing. This applies to
both engines. **Unverified.** The savings after the necessary checks,
the safety of changing a marker's type, and the frequency of these
episodes in native play. No scripts or game records were changed.

## Reproduction

Use the [Gold Road setup](combat-events.md#reproduction). Keep
CombatAllies and CombatScripts off. Set CombatJoinSources and
CombatScriptTags to 1 in [Probe], and use CombatGuardTrial=1 only
for the guard trial. In [Timed] use SpikeName=step, SpikeScope=step,
SpikeMs=4, SpikeLines=1000. Generate F1–F40 with the slot executable.
For the guard run use `COMBAT_LONG=1 COMBAT_PLUGIN_DIR="$stage"
tools/viblivion/combat-run.sh classic-no-walkers guards` and
`python3 -B tools/viblivion/combat_fallback.py "$capture" --mode guards`.

```sh
python3 -B tools/re/timed-spec.py "$exe" \
    0040D800=step 0040D4D0=swap 00678510=process 00677EC0=high 006245B0=combat \
    00624030=periodic 006411E0=detect 0067C880=team 00440400=anim 00471F20=skeleton \
    00640900=pair 00614F80=ally 005F6540=level 0067CC60=active 0064BBC0=middle \
    00633CB0=enter 0067CDB0=join 0067B6B0=member 0067CB50=bad 006010B0=start \
    0063F950=react 006144D0=highest 005E9D40=help 0067BFD0=remove 005F2820=los \
    004402F0=scripts 00517330=runner 004CCCE0=world 00631BE0=insert 00631C50=list \
    00512870=cmdMove 00501D30=cmdStop 00501D80=cmdAlarm 00675D50=alarm 00512540=move \
    00621170=between 00615010=unally 0061DB00=stopCtrl 0067B670=leave 00628140=pursuers
```
