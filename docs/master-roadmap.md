# OBNG master roadmap

Updated 2026-12-21 against OBNG `32bdfe2` and the local Viblivion
`vr-openxr` checkout `bb00a7d`.

## Project direction

**Confirmed on 2026-12-20.** Our long-term goal is a modernized x64
Oblivion engine based on the private Viblivion fork. Keep the original
gameplay and mod ecosystem usable on desktop and in VR. Use the extra
capacity for larger battles, busier cities and more active NPCs.

- **Classic stays supported.** Continue improving the xOBSE plugin in
  parallel. A later move to maintenance is acceptable. No date is set.
- **Mod compatibility has high priority.** Consider exceptions individually.
  Describe which mods or features would break, the alternatives for players
  and the concrete benefit before accepting a trade-off.
- **Simulation can grow.** Validate existing behavior at equal load first.
  Test higher populations separately so a larger encounter does not obscure
  a performance regression.
- **Open question.** The relative priority of graphics modernization is
  undecided. Keep Vulkan working. Distinguish the [installed Remastered
  bridge](subsystems/engine-presentation.md#what-the-installed-renderer-would-require)
  from a possible independent UE5 client.

## Current work

**Measured.** [The three-second overlap](../knowledge/combat-fifty.md#where-the-frame-went)
had 50 active combatants in each engine, 48 targeting the player. Classic
averaged 24.49 ms per frame (worst 36.43) with 14.08 ms per step in the
scene timer and 6.67 ms in process lists. Native averaged 9.84 ms
(worst 11.33). These short flat runs used official data with sound off.
The images and profilers differ. A sustained 60 FPS test remains open.

**Measured.** The [scene profiles](../knowledge/combat-render.md)
held 50 active for ten seconds at each heading. At 0° the two primitive
paths took 9.18 of 12.15 ms in Classic. The walk took 0.68 ms. A
[separate Classic capture](../knowledge/combat-render.md#classic-geometry-and-shader-costs)
held 50 for 7.9 seconds at 0°. Repacking on returns to the previous
vertex declaration took 3.90 of 14.39 ms. Native spent 1.59 of
4.95 ms on shader program setup including constants.

**Measured.** [Equivalent head layouts in Classic](../knowledge/skinned-vertex-streams.md#reusing-an-equivalent-head-declaration)
passed the Gold Road and E3 checks. With all 50 targeting the player
in 131914, mean frame time was 22.92 → 16.71 ms at 0° and 20.71 →
16.58 ms at 180°. Worst frames were 33.70 → 28.91 and 30.09 → 28.38 ms.
33.8% and 38.6% of candidate frames still missed 60 FPS. The player INI
selects mode 2. Existing installations with mode 1 keep the old rule.

**Long frames rechecked 2026-12-22.** Part of them came from other
processes on the machine, part from the light lists' walk, now replaced
in the player INI (`LightListIndex=1`). With the player's mod list main
took 15.45 ms a frame against 20.85 ms for 0.1.5, before that switch.
See [combat-tail.md](../knowledge/combat-tail.md).

**Measured in stereo 2026-12-22.** At 90 Hz against a stand-in Dream Air the
fight takes 16.21 ms of work a frame, 18.71 with 0.1.5. Both miss the
11.11 ms budget on every frame and run at 45 fps or less. Drawing takes
6.6 ms, the actors 5.0. See [combat-vr.md](../knowledge/combat-vr.md).
Free drawing would still leave 13 to 28 % of the frames too long. Stopped
here on 2026-12-22, the open points are in the
[handoff](subsystems/combat-and-actors.md#where-the-vr-fight-stands-2026-12-22-handoff).
Windows and a real headset are open.

**Mod files at load.** Meshes, mipmaps and archives are improved while loading,
for every mod. Hiding deleted objects and compressing large textures are
built on a branch and wait for their first run in the game. Stopped here on
2026-12-22, see the [handoff](subsystems/mod-assets.md#where-it-stands-2026-12-22-handoff).

**Next decision.** Identify repeated constant computations before Vulkan filters
the writes in Viblivion. Track skeleton updates and actor processing
separately in both engines.
Keep [0.1.5](github-release-0.1.5.md) as the stable download. The next version is
[0.2.0](github-release-0.2.0.md) ([what is open](handoff-0.2.0.md)), built from `main`, with the distant view
without a LOD generator. Beta 1 is dropped (Nadi, 2026-12-22). The release date
is undecided.

| Workstream | Where we are | Working spec |
|---|---|---|
| OBNG Classic | Maintaining the original 32-bit game, xOBSE and OBVR compatibility. Five combat settings tested together. | [Combat and actors](subsystems/combat-and-actors.md) |
| Viblivion x64 | Phase 2 has started. Phase 1 still has hardware and compatibility work. | [Three phases and fork strategy](subsystems/engine-presentation.md#viblivion-roadmap) |
| Shared engine work | Portable calculations run in both test environments. Skeleton workers remain experimental. | [Jobs, animation, physics and rendering](subsystems/engine-jobs.md) |
| Presentation research | **Measured.** [One NPC moved live](../knowledge/altar-live.md) during a retail clock freeze. With retail AI off, 64/64 combat X/Y samples matched. A local hit still moved and damaged him. Keep Vulkan working. | [Renderer options](subsystems/engine-presentation.md#presentation-research) |

## What success means

**Proposed targets.** The original post-0.1.4 goal was 30% less **CPU frame
time** at 50 fighting actors. The current gameplay target is **60 FPS**
(16.67 ms per frame) at 50 actual combatants on the test PC. Keep the two
measurements separate. The longer-term [VR goal](performance-backlog.md)
remains 90 Hz (11.11 ms) at full detail. Record the headset, resolution and
refresh rate for every VR comparison.

Preserve game speed, combatant limits, decisions, collision and hit behavior.
Do not count lowered detail or less frequent combat updates as an engine win.
Measure mean, p95, p99, worst frame and missed budgets. An average above
60 FPS can still hide visible stalls.

**Measured.** [Packaged builds, 2026-12-20](../knowledge/combat-beta1.md).
Gold Road, Linux/Proton, 2560×1440, sound off, Maskar enabled and Walkers
disabled. Two runs per package in A/B/B/A order. These are whole frames in
the fight. Wave labels count cumulative spawns.

| Wave | Mean ms, stable → beta | FPS, stable → beta | Worst ms, stable → beta |
|---:|---:|---:|---:|
| 10 | 9.79 → 9.34 | 102.2 → 107.0 | 18.98 → 19.67 |
| 25 | 17.76 → 15.05 | 56.3 → 66.4 | 32.75 → 26.49 |
| 50 | 29.89 → 26.24 | 33.5 → 38.1 | 48.56 → 41.50 |
| 100 | 42.87 → 41.90 | 23.3 → 23.9 | 59.16 → 55.56 |
| 150 | 77.34 → 60.26 | 12.9 → 16.6 | 271.29 → 277.71 |

**Derived.** The 50-spawn mean needs roughly another 9.57 ms per frame
to reach 60 FPS. This is a planning estimate. That wave changed direction
between pairs. The 150-spawn gain of 28.3% in FPS came with a longer worst
frame and only 101–105 combatants at the checkpoints. With Walkers enabled,
the [separate comparison](../knowledge/combat-beta1.md#full-player-load-including-walkers)
had one matched stable run and two beta runs. Keep their 31–43% gains
separate. **Unverified.** Neither the CPU target nor sustained 60 FPS at
50 actual combatants has been demonstrated.

## Current priorities

The priorities below order investigations. They carry no release assignment.
The P1 experiments can proceed independently once P0 identifies their cost.

| Priority | Work and current state | Decision or deliverable |
|---|---|---|
| P0 | [Account for the frame](subsystems/combat-and-actors.md#p0-measure-the-whole-frame). Package comparison, active-count and scene profiles complete. | Draw preparation is measured in stereo ([combat-vr.md](../knowledge/combat-vr.md)): spread thin, no single target. Track mass entry, flight, exits and isolated stalls separately. |
| P1 | [Skeleton workers](subsystems/engine-jobs.md#p1-skeletons). Classic prototype off. Native dependencies mapped. | Resolve the lifetime risk and measure isolated work against synchronous execution. |
| P1 | [Detection and actor search](subsystems/combat-and-actors.md#p1-detection-and-actor-search). Event work partly optimized. Sight and candidate selection open. | Compare candidates, visibility, decisions and frame cost on each engine. |
| P1 | [Havok manifold](subsystems/engine-jobs.md#p1-contact-matching). Mapped, rebuild open. | Verify faster single-thread contact matching before changing the physics schedule. |
| P2 | [Shared jobs](subsystems/engine-jobs.md#p2-shared-job-system). Design only. | Extract a reusable scheduler when two substantial independent workloads justify it. |
| P2 | [Animation and movement](subsystems/engine-jobs.md#p2-animation-and-character-movement). Native lock experiment measured. Whole controllers parked. | Try pose evaluation and staged movement on x64 first. Revisit the Classic cost and safety case. |
| P2 | [Navigation and combat audio](subsystems/combat-and-actors.md#p2-navigation-and-combat-audio). Original items still open for this workload. | Measure repeated paths and mixer waits separately. Reorder if P0 finds a larger cost. |
| P3 | [Parallel render preparation](subsystems/engine-jobs.md#p3-render-preparation). Classic plan and native render-thread experiments exist. | Verify draw order and images, then measure submission, latency and frame tails. |

## How the plan evolved

### Starting point

- The [reverse-engineering workflow](re-workflow.md) and [function ledger](../re/ledger.md)
  track each original function from mapping to verification. The
  [decompilation plan](decomp-levers-spec.md) and [audit](decomp-audit-2026-12-03.md)
  cover the earlier rebuilds. Keep engine facts in [knowledge](../knowledge/).
- The first two large threading projects were the [actor frame](subsystems/actor-frame-parallel.md)
  and [render preparation](subsystems/render-prep-parallel.md). The
  [performance backlog](performance-backlog.md), [post-0.1.0 list](after-0.1.0.md)
  and [travel stutters](travel-stutters-left.md) retain the smaller items
  and earlier measurements.
- **Read.** [0.1.0 and 0.1.1](github-release-0.1.1.md) established the Nexus
  baseline and Mod Organizer 2 fix. [0.1.2](github-release-0.1.2.md) corrected
  music, HDR and dismount behavior. [0.1.3](github-release-0.1.3.md) addressed
  Reloaded compatibility. [0.1.4](github-release-0.1.4.md) fixed fast travel.

### Original post-0.1.4 release proposal

The proposal followed the release of `v0.1.4` (`4ad7183`) and a review of
`main` at `1a111e1`. The actual release history diverged when compatibility
fixes took precedence.

| Original milestone | Intended work | Status now |
|---|---|---|
| 0.1.5 | Combat benchmark, AI and detection decompilation, skeleton multithreading | Benchmarks and several routes complete. Skeletons open. The actual 0.1.5 shipped four fixes only. |
| 0.1.6 | Animation pipeline, Havok and character movement | Lock and dependency studies complete. Contact matching moved forward to P1. |
| 0.1.7 | Common job system and more work off the main thread | General scheduler open. Existing subsystem workers are inputs to the design. |
| 0.1.8 | Multithreaded render preparation | P3. Native render submission has separate experiments. |

The original estimates below explain the order. Reassess effort and risk
after profiling. The current P2 adds shared jobs and advances **controller
investigation**. Enabling threaded physics in Classic remains a separate
decision.

| Original priority | Project | Estimated effort | Risk |
|---|---|---|---|
| P0 | Reproducible combat benchmark | Small | Low |
| P1 | Combat AI and detection decompilation | Medium | Medium |
| P1 | Skeleton workers | Medium | Medium |
| P1 | Havok contact matching | Medium | Low |
| P2 | Animation pipeline | Large | Medium |
| P2 | Pathfinding and navigation | Large | Medium |
| P2 | Combat audio | Medium | Medium |
| P3 | Parallel character controllers | Very large | High |
| P3 | Parallel render preparation | Very large | High |

### Viblivion and the turn to combat

1. **Phase 1 – establish the comparison.** Keep Classic supported while
   testing the private x64 fork. Investigate Altar and build the common
   benchmark. The renderer decision and flat benchmarks are recorded.
2. **Phase 2 – develop together.** The first shared work followed the data
   from detection to repeated combat membership, ally lists, guards and
   cleanup. Continue with steady costs and safe parallel work. The
   [combat history](subsystems/combat-and-actors.md#what-changed-and-why)
   separates enabled code from probes and rejected ideas.
3. **Phase 3 – native VR platform.** OpenXR has a prototype. Full input,
   interaction, rendering and plugin compatibility remain future work.
   The optional UE investigation is independent of all three phases.

## Release and handoff

**Read.** Stable `v0.1.5` is `62f3728`. Beta 1 was `5bced45`, built from
stable with the combat changes through `ee362f5`; it was dropped on 2026-12-22. The report and comparison tooling are in `d377691`.
Use the recorded package hashes when reproducing those numbers. Changes
on `main` and experimental native overlays do not identify a released DLL.

At the next review, compare the new build to stable.
Record whether the target was reached, what happened to the worst frames
and what still needs player testing. Keep a working fallback for every
route. Apply the [project verification classes](../AGENTS.md) to each
rebuild. Document the build, run, engine, configuration and limitations
with the result. Update this page when a priority, release decision or
phase changes. Preserve earlier proposals here so a new session can tell
which work moved and why.
