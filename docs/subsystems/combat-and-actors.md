# Combat and actors

[Master roadmap](../master-roadmap.md) · [Engine jobs](engine-jobs.md) · [Viblivion](engine-presentation.md)

Updated 2026-12-22. The benchmark and the first five Classic routes exist.
The [scene profiles](../../knowledge/combat-render.md) point to repeated
work inside the primitive draws in both engines.
Track mass entry, guard pursuit and combat exits separately.
The [package comparison](../../knowledge/combat-beta1.md) is the baseline
for player impact. Older instrumented steps explain where to look.

## Where the VR fight stands (2026-12-22, handoff)

Nadi stopped the work here on 2026-12-22. Nothing is running, nothing is half
built. This section is enough to go on. The evidence is in
[combat-vr.md](../../knowledge/combat-vr.md).

**The state.** The Gold Road fight of fifty in single-pass stereo, 90 Hz,
stand-in Dream Air, Linux: about 17 ms of work a frame against 11.11, so it runs
at 45 fps. 0.1.5 needed 18.71 ms where the state of that morning needed 16.21. The scene
pass is about 7 ms, the rest about 10.

| Part | Result | Switch |
|---|---|---|
| Light lists, the five combat routes | On in both games and for players | `LightListIndex=1` and the `Combat*` lines |
| Bounds above a turning head | 0.48 -> 0.26 ms, whole frame not measurable | `HeadTurnBounds=0` |
| Search for a node by name | 0.36 -> 0.29 ms, 124 million searches compared, 0 different, whole frame not measurable | `NodeByName=0` |
| Drawing | No single target. Free drawing would still leave 13 to 28 % of the frames too long | none |

Both routes at 0 are finished and on main. They stay off because no gain of the
whole frame was shown. They were never measured together.

**Open, in the order I would take it.**

1. *How many fighters hold 90 Hz?* Fifty is an extreme. Nadi was asked and said
   not now. `fifty()` in [combat.py](../../tools/viblivion/combat.py) spawns ten
   groups of five: give it a count, then run 10, 20 and 30. If the border lies just
   under a usual fight, 1 to 2 ms are worth a large rebuild, otherwise not.
2. *One draw for both eyes*, ceiling 1.2 to 1.4 ms here. Its first stage is built;
   the fixed version waits on the branch `stereo-twin-1c` for its first run in the
   game ([what is known](single-pass-stereo.md#one-draw-for-both-eyes-what-is-known-2026-12-22)).
3. *Vertex data packed again*, 0.41 ms a frame under PackUntransformedVB
   0x0076FE20. Which geometry it is was not counted.
4. *Fewer bone searches.* `Actor::ProcessTracking 0x00603500` searches three bones
   per actor per frame before it asks whether the actor is visible. Keeping what was
   found could save at most the search's 0.3 ms.
5. *Scenery drawn together*, at most 1.5 to 1.9 ms (derived), large.
6. *Single frames of 41 to 45 ms.* Seen with and without HeadTurnBounds; the
   samples point at no one place.

Actor updates on threads are parked by Nadi. Windows, SteamVR and a real headset
are unmeasured for this fight.

**How to measure.**

1. `tools/build-plugin.sh --no-deploy`, then `tools/viblivion/step-tail.sh
   <new absolute dir> <absolute build-plugin> --census`. Replace the package's INI
   by the installed Linux one and change only the line under test.
2. Run it as in [Repeat](../../knowledge/combat-vr.md#repeat), order A B B A, both sides
   from one DLL. A run takes about 4.5 minutes.
3. Compare with `vr_ab.py` (it tells the sides apart by the DLL, so not for two INIs
   of one DLL) or `vr_scene.py` (by package name).

**What went wrong before.**

- Two equal runs differ by up to 1.7 ms of work. A gain under about 0.5 ms shows
  only in the samples of the function itself.
- `run-with-windows-mods.py` swaps the mod list outside the harness's lock: no other
  run may start between two of a series. Agree on the order with the other sessions.
- A `=2` check mode needs `SummaryTimer=1`, otherwise it prints no count.
- The installed DLL and INI changed several times that day. Never compare a new run
  with one of an older state; make both sides again.

On Nadi's Linux PC the packages, run lists and one-off scripts are in
`artifacts/combat/spikes/` (`vr.sh` runs a list, `analysis/` holds the scripts), the
runs in `artifacts/combat/`. Neither is in Git.

## P0 Measure the whole frame

**Done.** The [Gold Road scenario](../../tools/viblivion/combat.py) and
[runner](../../tools/viblivion/combat-run.sh) cover both engines in flat
mode. [Classic 0.1.4 and native tests](../../knowledge/viblivion.md#gold-road-combat-2026-12-20)
preceded the [0.1.5 and Beta 1 comparison](../../knowledge/combat-beta1.md#reproduction).
The latter used packaged Classic DLLs and INIs, sound off and full
rendering. Flat runs reported missing simulated headset metadata.
The scripts finished. They provide no evidence for headset performance.

**Measured.** The [active-count study](../../knowledge/combat-fifty.md)
uses controller counts throughout the fight. In three seconds with 50
active, Classic 110030 averaged 24.490 ms (worst 36.426) and native
102729 averaged 9.843 ms (worst 11.329). Classic spent 14.080 ms per
step in the scene timer, 6.668 in process lists and 1.721 in cell
animation. Even at 180° with 52 active the later ten-second Classic
window averaged 20.073 ms, worst 28.674.

**Measured.** A separate interval in native run 102729 covered
445 consecutive updates at exactly 50, with 22,250 controller calls.
The 444 complete frame intervals averaged 9.002 ms, worst 12.034.
Render through present took 4.648 ms per step and the AI phase 3.793.
These are short instrumented samples with official data and sound off.
The longer 50–51 window included three frames above 16.67 ms.

**Measured.** Separate ten-second windows at 0° held 50 combatants in
Classic 113909 and native 115108. Classic averaged 21.370 ms per frame
(worst 29.690) with 6.164 ms in the partitioned skin path and 3.016
in the whole-geometry path per detailed step. Native averaged 9.132 ms
(worst 12.339) with 2.225 ms on the GPU. The two cameras showed
different geometry. The [breakdown](../../knowledge/combat-render.md)
cannot retroactively partition the 14.080 ms in run 110030.

**Measured.** [VolatilePack mode 2](../../knowledge/skinned-vertex-streams.md#comparing-the-two-modes)
reduced mean frame time by 6.20 ms at 0° and 4.13 ms at 180° in Classic
131914. All 32 complete groups with 50 targeting the player improved.
Worst frames were 33.70 → 28.91 and 30.09 → 28.38 ms respectively.
This tests one route with official data. Measure the combined package
and the player load separately.

| Scenario | Purpose | Status and next comparison |
|---|---|---|
| 10, 25, 50, 100, 150 cumulative spawns | Find the point where work grows rapidly | Implemented. Track the number targeting the player and the total in combat throughout each window. Checkpoint pictures alone are insufficient. |
| `idle` and `default` | Separate combat AI from the cost of the same crowd | Implemented. `tcai` disables combat decisions. Verify the actual state before calling an actor idle. |
| `stress` | Exercise large teams | Implemented. Test-only player combat limit of 200. Keep default-limit results separate. |
| `guards` and `exits` | Separate guard joins and mass cleanup | Implemented. Replace five bandits with guards in each of the last two waves. In `exits`, clear the alarm at +22 s after the last wave. |
| Official data, player load, add or remove Maskar or Walkers | Separate engine changes from encounter changes | Classic controls exist. Compare engines first with matching official data. Native parity with the player load remains open. |
| `fifty`, `fifty-hold` and `fifty-idle` | Separate 50 requested spawns from measured participation and change heading | Implemented. The two combat schedules have captures. A turn changes both view and simulation. Exact camera and actor matching, and an idle comparison, remain open. |
| 50 fighting actors, full and reduced resolution, sound on and off | Identify GPU and audio sensitivity | Open. Change one variable at a time. Repeat on each platform and use the same crowd without combat where possible. |

**Measured.** [Original stress comparison](../../knowledge/viblivion.md#frame-times),
official plugin list, 2560×1440, sound off. One run per engine.
The [native test build](../../knowledge/viblivion.md#gold-road-combat-2026-12-20)
used `bb00a7d` with a local console parsing fix and combat counters.

| Engine and capture | Requested | Total in combat at checks | Mean ms | Worst ms |
|---|---:|---:|---:|---:|
| Classic 0.1.4, 111456 | 50 | 40 | 13.577 | 21.663 |
| Native, 112019 | 50 | 37–43 | 7.343 | 14.317 |
| Classic 0.1.4, 111456 | 150 | 114 | 31.564 | 50.036 |
| Native, 112019 | 150 | 112–114 | 12.743 | 30.798 |

**Derived.** The workloads differ in rendering, DLLs, view and participation.
These results justify testing the fork. They cannot isolate the effect of
x64. At 150 spawns the Classic default run had just ten actors targeting
the player. Report default and stress separately.

### Next capture and decision

1. Hold save, scene, weather, settings, load order, commands and view
   constant. Pin the build, INI, harness and engine revision. Follow the
   [exclusive run rules](../../AGENTS.md). Compare flat to flat and VR
   to VR, with identical headset, rate and runtime. Repeat noisy pairs
   in both orders. Check the images. The 200–210 horizontal offset in
   [the view check](../../tools/viblivion/combat_release.py) is save-specific.
2. First establish the uninstrumented distribution. Report mean, p95,
   p99, worst frame, missed budgets and actual participation per window.
   Keep the +5 to +15 s early window separate from spawn, the debug
   display, the earlier +21 to +24 s late samples and the scripted exit.
   Record long frames crossing a boundary and apply the same rule to both
   builds. Retain the reason for every excluded run.
3. Repeat with timers. Partition the main thread into actor processing,
   detection, combat decisions, scripts, path queries, skeletons, animation,
   physics, audio, visibility, lights, draw preparation, submission and
   waits. Measure CPU use per thread, lock and worker waits, allocations,
   draw calls, GPU time and presentation. Separate child time from parent
   time and report unattributed time. A wait in Swap alone cannot identify
   which side limited throughput.
4. Rank by **recoverable milliseconds per frame** and frequency. Split
   normal steps from the worst spikes and quantify probe overhead. Follow
   the largest repeatable cost into P1 or promote a later item. Recheck
   the winning change without probes against stable and the beta.

## What changed and why

### From the gate horde to detection

- **Measured.** The [gate run](actor-frame-parallel.md) on 2026-11-14
  (`164228`, sound off, 175 high updates) spent 21.0 ms in process
  management in a 55 ms frame. Skeletons took 5.3 ms, controllers 4.9,
  timed systems 2.2, the animation update at 0x00471C00 1.2 and detection
  level calculations 1.0. These costs sit inside actor processing.
- **Measured.** [Gold Road 132208-player](../../knowledge/viblivion.md#classic-step-timings),
  150 requested, averaged 40.690 ms per step, 18.008 in Swap and 18.037
  in process lists. Skeletons took 6.183 and detection 1.388. A late
  158.668 ms step included 68.745 ms under detection. All detection level
  calculations together took 1.062 ms. The same step recorded 126,609
  calls to CheckAddAlly (0x00614F80) costing 9.924 ms.
- **Derived.** The [call tree](../../knowledge/actor-frame-map.md#detection-and-combat-events-2026-12-20)
  includes combat entry and team selection below detection. In the later
  `150229-player` peak at +21.987 s, 109.560 of 122.055 ms under detection
  went into combat entry. The earlier capture lacks that timer.
- **Measured.** The [detection cache](../../knowledge/viblivion.md#detection-cache-and-combat-bottlenecks-2026-12-20)
  and [light list index](../../knowledge/shadow-light-list-remove.md#gold-road-combat-2026-12-20)
  provided no reliable case for enabling them here. Keep scene node name
  searches and transform counts on the profiling list. Follow-up work
  moved to repeated ally searches, overlapping events and animation locks.

### Overlap, flight, guards and exit

- **Measured.** At [150 distinct registered actors](../../knowledge/combat-events.md#same-number-of-actors-in-the-event-registry),
  a Classic `160150-player` snapshot had 124 events, 12,842 memberships
  and 365,112 ally checks across 44 collections. In `165243-no-moo` the
  counts were 2, 270 and 2,973 across 13 collections. **Derived.** The
  Classic load can account for very different work at equal population.
  Maskar is the strongest lead. These snapshots cannot establish a native
  engine advantage or predict a frame gain.
- **Measured.** [172023-moo](../../knowledge/combat-events.md#script-and-actor-attribution)
  traced adventurers Saheh Ahir, Riagan Ivysky and Thraccenia Cedus to
  repeated entries. MOOGetAdventurerFunctionScript (0148D4F8) creates
  dynamic actors. MOOUpdateAttackersFunctionScript (011FDF63) issued
  154 of 165 StartCombat commands. Some orders followed the entries.
  Keep placement, explicit commands and autonomous reactions distinct.
- **Measured.** [190331-player](../../knowledge/combat-events.md#fallbacks-and-long-steps)
  rejected 352,135 of 1,648,355 visits. Flight accounted for 349,321
  rejections. In one step Renee Geonette alone forced 1,430 fallbacks
  in 1,450 visits. The near-99% fallback rate concerns episodes.
  [Later fighters and pending flight](../../knowledge/combat-events.md#when-a-fleeing-actor-is-safe-to-inspect)
  (`ea24c9b`, class A) remain diagnostic. Keep cleanup and player-specific
  behavior intact.
- **Unverified.** The [415.175 ms step](../../knowledge/combat-events.md#accounting-for-the-415-ms-step)
  in `180229-player` spent 70.689 ms in lookup. Its remaining 344.486 ms
  cannot be assigned retrospectively. **Measured.** Later traces found
  independent causes. In `193140-no-walkers`, [guard joins](../../knowledge/combat-exits.md#guards)
  dominated one spike. The Classic duplicate-only guard experiment
  (`f3d35ae`, class B) took 24.212 → 1.062 µs per attempt in
  `200228-no-walkers`. The worst step's guard work fell from 117.570 to
  3.917 ms. **Derived.** The 95.6% reduction applies to the mean cost per
  attempt. Keep this opt-in. Preserve pursuit and the original add call.
- **Read and measured.** [Marker moves](../../knowledge/combat-exits.md#moving-a-marker)
  from MOOAIScript (012A81EC) via MOOAIWantedFunctionScript (012A8FA2)
  can clear combat for an actor used as a marker. One MoveTo (0x00512870)
  in `193140-no-walkers` took 547.119 ms. That step had 767,228 ally
  removal checks. This led to the exit optimization.

### Implementation status

**Read.** [Ledger](../../re/ledger.md) and [package settings](../../knowledge/combat-beta1.md#release-inputs).
The first five routes are on together in Classic Beta 1. None shipped
in 0.1.5. Native results refer to separate experiments on `bb00a7d`.

| Route | Address and purpose | Evidence and scope |
|---|---|---|
| `PeriodicAllies` | 0x00624323 → 0x0067C880, compact repeated team candidates within one refresh | [Class A](../../knowledge/viblivion.md#periodic-combat-allies-on-classic-and-x64-2026-12-20), `bb3776a`, both engines. Native overlap check used synthetic input. |
| `CombatJoin` | 0x0064C230 → 0x0067CDB0, choose a team for an existing event | [Class B](../../knowledge/combat-events.md#classic-routes), `c87b583`, Classic. |
| `CombatActive` | 0x0067CD83 in 0x0067CC60, test for populated sides | [Class A](../../knowledge/combat-events.md#classic-routes), `c87b583`, Classic. |
| `CombatLookup` | 0x0067CF50, combine activity and target search when safe | [Class A](../../knowledge/combat-events.md#combined-active-and-target-lookup), `09641ad`, both engines. Classic default in `79685b6`. |
| `CombatStop` | 0x005F6330, collect teams and skip redundant removals at 0x00615010 in order | [Class A](../../knowledge/combat-exits.md#stopcombat-ally-route), `ee362f5`, both engines. |
| `DetectionCache` | 0x00631C50, reuse detection state within a valid lookup interval | Class A, `50719be`, verified on both, off. |

**Derived.** [Pooled ally-stage time per stop](../../knowledge/combat-exits.md#cost-under-load)
fell from 883.77 to 95.34 µs on Classic and 631.58 to 95.15 µs on native.
**Measured.** In Classic `204027`, the forced alarm step took 288.02
versus 26.93 ms in this stage across 77 calls per arm. See the
[separate whole-frame results](../master-roadmap.md#what-success-means)
for the remaining gap.

## P1 Detection and actor search

**Read.** Original decompilation targets for Classic 1.2.0.416. These
are proposed names from the [local symbol workflow](../../AGENTS.md).
The [actor map](../../knowledge/actor-frame-map.md) and ledger distinguish
mapped code from verified rebuilds. In particular, the old label
`UpdateVitals` misses the combat call inside the timed update.

| Address | Investigation point | Question |
|---|---|---|
| 0x00677EC0 | `ProcessLists::UpdateHighList` | Which actors run, how often and in what order? |
| 0x00605770 | `Actor::Process` | What is the inclusive and exclusive cost per actor? |
| 0x00603CA0 | `Actor::Update` | Which animation, movement and scene updates overlap? |
| 0x005FAAE0 | `Actor::UpdateTimedSystems` | Split combat, magic and actor values. |
| 0x005E61B0 | `Actor::UpdateCombat` | Which conditions trigger another decision? |
| 0x006245B0 | `CombatController::Update` | How much remains outside periodic team refresh? |
| 0x005F6540 | `Actor::GetDetectionLevelAgainstActor` | Count directional pairs, distance, angle, visibility and raycasts. |
| 0x006150E0 | `CombatController::CheckSwitchTarget` | Which targets are rescored? |
| 0x00614290 | `CombatController::CanReachTarget` | How many path requests repeat? |
| 0x006144D0 | `CombatController::GetHighestDispositionToTargets` | How often is the same list traversed? |

1. Trace RunDetection (0x006411E0), DetectActor (0x00640900), LineOfSight
   (0x005F2820) and EnterCombat (0x00633CB0) separately. Count calls,
   unique ordered pairs, misses, changed inputs and allocations by caller.
   **Unverified.** A complete directed pass over 50 actors would have
   2,450 pairs. At 150 it would have 22,350. Measure actual growth first.
2. Start with one decision's immutable inputs. Test reuse of distances,
   angles and disposition, then spatial filtering and stable candidate
   lists. Check movement, doors, occluders, faction and equipment changes,
   cell transitions and reused references. Keep world queries and side
   effects in engine order. Send only independent arithmetic to workers.
3. Separately profile the remaining ally stage during exits. Split ordered
   writes, collection, fallback reasons and teardown. Check duplicate and
   missing members, holes, capacity, reentry, flight, death and pursuit.
   Preserve cleanup, target order, alarm behavior and script callbacks.
   Revisit guard and flight experiments only with representative workloads.
4. Compare original and rebuilt outputs for both engines. Inspect target
   choice, aggression, stealth, friendly fire, allies, disengagement and
   re-entry. Repeat [the reload check](../../knowledge/combat-beta1.md#combat-and-reload-smoke-test)
   with verified actor references. Report the stage time and the frame
   distribution under the same load.

## P2 Navigation and combat audio

- **Navigation, open.** Build on [wander findings](../../knowledge/npc-wander.md)
  and the [thread inventory](../../knowledge/threading.md). Count paths
  requested, repeated targets, queue depth, latency and rejected results.
  Try reuse only while destination, obstacles, movement limits and world
  state remain valid. Test fleeing, blocked paths, pursuit and cell changes.
- **Audio, open.** [DirectSound observations](../../knowledge/voice-lines.md)
  vary across runs. Measure mixer waits, simultaneous hits, weapons, spells,
  voices and deaths separately on Windows and Proton. Try decoding WAVs off
  thread, preloading common effects and pooling buffers. Preserve start
  times, ownership, spatialization, interruption and stop behavior. Verify
  with sound enabled before claiming a combat gain.

## Mass entry with 50 and 64 active opponents on Deck, 2026-12-29

**Measured** [entry.py](../../tools/bench/frames/README.md#account-for-the-arena-entrance-separately)
e5b1759 on the saved desktop traces. All completed in exclusive slots
without SteamVR. All failed only the three inactive headset assertions.
Times in ms. Spawn includes the picture at wave50, the placement
commands and a single combat stimulus. It includes every interval
overlapping the first three seconds. The settled column uses complete
intervals inside seconds 3–9. No intervals span the two groups. Both
counts held at the requested value at every settled sample including
the boundary observations. The first full time comes from the first
Swap that observed both counts. Dispatch records the end of issuing
the commands.

| Run, slot 1 | Dispatch / first full | Spawn mean / maximum | Settled mean / p95 / p99 / maximum | Settled over 60 Hz budget |
| --- | ---: | ---: | ---: | ---: |
| 053812, direct graph diagnostic, 50 | 2146 / 2177 | 28.307 / 85.944 | 30.328 / 33.731 / 36.611 / 39.162 | 197/197 |
| 054119, graph worker, 50 | 2116 / 2145 | 25.278 / 33.615 | 27.202 / 29.863 / 32.173 / 33.411 | 219/219 |
| 055817, lookup fault, 50 | 2124 / 2177 | 28.747 / 84.498 | 30.067 / 34.493 / 37.842 / 42.311 | 199/199 |
| 060124, worker ready, 50 | 2109 / 2139 | 25.139 / 35.412 | 26.792 / 29.817 / 31.669 / 32.849 | 223/223 |
| 063744, original, 64 | 2141 / 2180 | 33.656 / 92.539 | 36.820 / 41.965 / 46.416 / 49.016 | 162/162 |
| 064051, full-rate OBNG, 64 | 2076 / 2111 | 26.827 / 40.889 | 28.345 / 30.185 / 33.757 / 35.441 | 210/210 |

**Measured** under the [two music configurations](../../knowledge/combat-fifty.md#two-music-transitions-inside-the-audio-update-2026-12-29)
on 1e33ee5. In 053812 the worst interval ended 198.464 ms after
wave50. Swap ended at tick 686286268863, 1.3 µs before
Main::OnIdle 0x0040D800 ended. AudioManager 0x006AE860 took 74.682
of that step's 84.552 ms. See the graph call and music selection
limits in the linked measurement. The worker build in 054119
did not report any step over 70 ms during this entrance.

**Measured** [with the worker startup check](../../knowledge/threading.md#music-worker-startup-and-graph-failure-2026-12-29)
on a1e7ca5. In 055817 the injected import lookup failure forced the
direct path. The worst interval ended at +195.659 ms, 11 active,
11 targeting. Swap took 5.692 ms and ended at tick 698328662029.
The timed 82.188 ms step ended 2.1 µs later at 698328662050.
Audio took 72.368 ms inside that step (72.367 in the summary).
No step over 70 ms was reported during entry in 060124. **Derived**
the worker can leave the expensive setup off the main thread.
The fault run confirms a cost of falling back. Different tracks and
fights prevent attributing the average frame difference to startup.

**Measured** [64 targets](../../knowledge/combat-fifty.md#a-larger-battle-with-64-player-targets-2026-12-29)
on the original and 1e33ee5. The original maximum ended at +197.665
ms with five active, five targeting and only 6.310 in Swap. In B the
maximum ended at +2110.588 ms, coinciding with the first full sample.
The two intervals containing the dispatch tick took 43.826 / 40.889
ms in total. **Unverified** individual causes of those intervals,
including whether the original stall was a music transition. The
64-target pair did not have the audio timer. Timing proximity alone
cannot identify the responsible call.
