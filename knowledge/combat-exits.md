# Guard joins, scripted movement and combat exits (2026-12-20)

For whole-frame measurements with the player packages, see
[0.2.0 Beta 1 against 0.1.5](combat-beta1.md).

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

**Derived.** The initial proposal was a cache confined to a single StopCombat
team-consumption loop. Retain the original group collection and
ordered team writes. Only suppress a repeated controller/actor
removal after proving absence and the same count. More than one
occurrence in CurrentAllies requires more than one removal. Discard
the cache at loop end, re-entry, unknown virtual calls or mutation.
The periodic high-process filter and unconditional deduplication
would be wrong here. Compare resulting lists and counts, including
sparse lists and repeated actors, before routing. This applies to
both engines. **Unverified.** The safety of changing a marker's
type and the frequency of these episodes in native play. No scripts
or game records were changed.

## StopCombat ally route

**Read.** Class A. [Shared code](../src/engine/world/CombatStop.h),
[Classic port](../plugin/src/CombatStop.cpp),
[native port](../tools/viblivion/NativeCombatStop.h). The route is
limited to the ally phase of Actor::StopCombat (0x005F6330). The game
keeps guard and pursuit changes, the player's combat list, event
removal, packages and controller shutdown. The following three changes
run together on the game thread.

1. CheckRemoveAlly (0x00615010). Call the original on the first
   occurrence of a controller. On repeats check for the owner in the
   controller's entire CurrentAllies chain (+0x15C). Walk past holes.
   Run the engine again if another occurrence remains. Only remember
   absence for this controller in this one consumption loop. A collision
   or re-entry can cause extra original calls. The engine just recomputed
   the count (+0x178) or took its self exclusion (+0x3C). No other
   controller's removal changes that list. See CombatController.cpp:1711
   and BSSimpleList::Remove (0x0065C620).
2. GetActorsOnTeam (0x0067C880). The caller pushes 4 at 0x005F63B5.
   The comparison at 0x0067C88F disables the level filter. Reuse the
   periodic collector's per-actor relationship cache with separate keys
   for events containing the owner and events without it. Preserve
   command relationships, side, query direction, and ordered team
   writes. Check the controller dispatch at +0x330 against 0x005E6190
   or the player's null getter 0x006F7070 on Classic. Single-event
   registries, unknown Classic getters, a missing process for a same-side
   participant and scratch overflow fall back before any team writes.
3. Actor::StopCombat (0x005F63BD). Use fixed storage for up to 1,024
   identities and 32,768 hits. Apply the team writes, then visit the
   full hit sequence backwards to reproduce AddHead order. Return a
   null list after consumption so 0x005F63C8 skips the old temporary
   list and its deallocation. No temporary list allocation in this
   path. Cross-check Actor.cpp:3117–3147, SpectatorPackage.cpp:864–948
   and the local slot disassembly. On native use the fork's actual
   getters and virtual dispatch, Actor.cpp:3141–3155 in bb00a7d.

**Read.** [Route] CombatStop on Classic and [General] iCombatStop in
the native overlay. Mode 0 selects original. Mode 1 only replaces the
team call. Mode 2 compares all planned entries, order and written team
values to the actual return list, checks each predicted omission against
the live chain and executes every original removal at 0x005F63FC.
The comparison covers team output and the precondition for omitting
a repeated removal. It does not replay the entire mutable combat state.
Modes 3 and 4 alternate consecutive *calls* ABBA and BAAB. A is stock,
B includes all fallbacks. Each timed interval starts before collection
and ends at the next event query (0x005F641D). The team timer ends
when the list or the plan is ready. B's ordered writes are charged to
the remaining interval alongside consumption. A includes the cost of
destroying the list. Only diagnostic modes record step counters.
The two arms share full frames. Compare the stage time per call and
per step, never assign a frame to one arm.

### Differential runs

**Measured.** OBNG `ee362f5` combat changes. The test DLL was built
on `eb69d9a` before the independent water merge `f81bd04`.
Gold Road, 20261220, exclusive, flat, 2560×1440. The `exits` plan
adds `player.StopCombatAlarmOnActor` at +22 s after wave150 in
the short guards scenario. This forces the same ally stage used
when moving an actor. It need not trigger the original Maskar
script. Classic used the player load with Maskar active and the Walkers
plugin disabled. Native used the official data without
Maskar and with RHI workers off. Actor counts differ across engines.
The wave number counts requested spawns.

| Mode 2 capture | Calls | Plans | Ordered entries | Removal checks | Predicted skips | Differences |
|---|---:|---:|---:|---:|---:|---:|
| Classic 203244-no-walkers | 648 | 431 | 1,125,283 | 1,125,242 | 986,763 | 0 |
| Native 202938 | 684 | 585 | 668,964 | 668,946 | 600,737 | 0 |

**Measured.** At +22.834 s Classic covered 152/152 calls, 1,038,999
entries and 915,174 skips in 1,038,977 checks. Native at +22.136 s
covered 146/146 calls, 267,616 entries and 247,932 skips in 267,604
checks. The wave checkpoint showed 95/100 on Classic. Native reported
134–140/147 PC/total in the +5 to +15 s window. The comparison
runs have no stage times.

### Cost under load

**Measured.** Gold Road, same configuration as the differential runs.
Steps ending after wave150 through +24 s, including the forced exit.
A → B. The mean per call includes B's stock fallbacks. Step columns
give each arm's contribution in ms across all steps in the window,
including steps without exits. Frame columns show the **shared** mean
and worst frame in the standard +5 to +15 s interval, before the
forced exit. Classic counts are from check150. Native counts cover
that same ten-second frame window.

| Capture | PC/total | Steps | Calls A/B | B plans | µs/call | Mean ms/step | Worst ms/step | Frame ms mean/max |
|---|---|---:|---:|---:|---:|---:|---:|---:|
| Classic 204027 ABBA | 95/100 | 380 | 314/313 | 159 | 925.05 → 93.08 | 0.764 → 0.077 | 288.02 → 26.93 | 60.99/165.68 |
| Classic 204826 BAAB | 95/100 | 357 | 418/419 | 183 | 852.76 → 97.02 | 0.998 → 0.114 | 272.34 → 25.99 | 67.52/199.65 |
| Native 203607 ABBA | 126–140/145–146 | 856 | 319/320 | 279 | 691.98 → 104.07 | 0.258 → 0.039 | 57.27 → 6.38 | 29.96/110.91 |
| Native 204335 BAAB | 138–140/147–148 | 780 | 283/283 | 227 | 563.48 → 85.07 | 0.204 → 0.031 | 38.59 → 3.88 | 37.82/91.20 |

**Measured.** Individual steps. For each run take the largest sum
of the arms after +21.5 s. Also include the earlier native peaks.

| Capture | Offset s | Calls A/B | Stage ms A → B | Collection ms A → B | Skips/checks in B |
|---|---:|---:|---:|---:|---:|
| Classic 204027 | 22.590 | 77/77 | 288.02 → 26.93 | 125.91 → 5.24 | 466,228/528,031 |
| Classic 204826 | 22.490 | 77/76 | 272.34 → 25.99 | 120.04 → 5.25 | 473,465/525,102 |
| Native 203607 | 22.041 | 72/72 | 33.66 → 4.64 | 16.23 → 2.98 | 85,996/87,453 |
| Native 204335 | 22.013 | 72/72 | 11.04 → 1.74 | 6.63 → 1.09 | 33,114/34,873 |
| Native 203607 | 11.199 | 38/38 | 57.27 → 6.38 | 27.92 → 3.37 | 128,623/137,781 |
| Native 204335 | 10.867 | 14/14 | 38.59 → 3.88 | 15.74 → 1.72 | 79,676/85,297 |

**Derived.** Pool the two orders by summed stage time divided by
calls in each arm, separately per engine. All units below are µs
per call. Collection and remaining time split the same interval.
The latter includes ordered writes in B and temporary list destruction
in A, so this cannot isolate the speed of CheckRemoveAlly alone.

| Engine | Collection | Remainder | Total | Reduction |
|---|---:|---:|---:|---:|
| Classic | 382.55 → 22.00 | 501.22 → 73.33 | 883.77 → 95.34 | 89.2% |
| Native | 310.14 → 59.48 | 321.44 → 35.67 | 631.58 → 95.15 | 84.9% |

**Measured.** The three Classic captures finished the script.
Their runner returned 1 for the missing stand-in eye textures,
refresh rate and IPD in flat mode. This was the only reported
problem. Both timed native runs exited 0. Neither engine used SteamVR.

**Derived.** The 390 Classic fallbacks in 732 B calls did not
dominate time. Both alarm steps built a plan for every B call.
In the first 21.5 s, the two Classic runs together spent 76.16 ms
in 553 A calls and 16.84 ms in 555 B calls. The first run alone had
just 2.43 and 2.19 ms respectively in that interval. Native had
329.16 ms in 347 A calls and 49.60 ms in 346 B calls before +21.5 s.
Its largest bursts preceded the forced exit in both runs.

**Unverified.** Calls for different actors can have different costs.
Reversing the sequence tests sensitivity to order. It does not give
identical actor state on both sides. These timings do not establish
a whole-frame or VR gain, a speedup for every individual call or the
exact savings on the earlier MOOCellMarkerWanted22 move. The largest
optimized Classic contribution alone still exceeded the VR budget.

### Repeating the ally check

**Read.** Use the [Gold Road setup](combat-events.md#reproduction),
the standard short run, player settings on Classic with PeriodicAllies,
CombatJoin, CombatActive and CombatLookup at 1. Leave probes and
[Timed] off. In a separate plugin directory (`stage`) set [Route]
CombatStop to 2, 3 or 4 to match `mode`. Pass the same mode to native.
After each run pass the slot capture directory or the native result
directory as `capture`. Use `--game-stop` instead of `--stop` to build
the native gameplay overlay `OblivionStop`. This is a separate build
on `bb00a7d`, independent of the earlier native probe variants. The
Classic player preset and native gameplay overlay enable mode 1.
Set the respective key to 0 to disable. No game installation changed.

```sh
python3 -B tools/viblivion/combat_probe.py --stop
COMBAT_PLUGIN_DIR="$stage" tools/viblivion/combat-run.sh classic-no-walkers exits
VIBLIVION_EXE="$PWD/artifacts/combat/OblivionStopProbe" COMBAT_STOP="$mode" \
    COMBAT_RHI_WORKERS=0 tools/viblivion/combat-run.sh native exits
python3 -B tools/viblivion/combat_stop.py "$capture"
python3 -B tools/viblivion/combat_report.py "$capture" exits
```

**Measured.** SHA-256 prefixes for the comparison and timing builds.
Classic script `5b09a82f47a6b9fd`, DLL `9db4a0b433d11d04`,
INI `be9f7b5d1e54dde2` (2), `00eaf19dcd144966` (3),
`55304706f7278914` (4). Native `b3d965a6e901d046` (2) and
`19be7493493a6e84` (3/4). Timing kept the original inner loop
free of the per-removal observer. The fresh `ee362f5` player builds
are `9f8b344231ff6a55` (DLL) and `09b431bfed619eb0` (native).
The comparisons and timings above use diagnostic modes. Neither
player build was measured as a whole in a headset.

## Reproduction

The following settings apply to the guard and movement traces only.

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
