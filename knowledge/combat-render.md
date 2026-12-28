# Rendering a fight on the Gold Road

2026-12-21 · Follow-up to the [50-combatant frame budget](combat-fifty.md)
and [render preparation plan](../docs/subsystems/render-prep-parallel.md).
Diagnostic tools `798184d` on Beta 1 `5bced45` and Viblivion `bb00a7d`.

## Measurement boundaries

**Measured.** The original 14.080 ms was the inclusive NiDrawScene timer
in Classic 110030 over three seconds at a commanded heading of 0°, with
50 combat controllers. This log has no child timers for the drawing path.
The breakdown below uses new fights. The same spawn script can produce
different participants, positions and images.

**Read.** Both diagnostics limit the accounting to the main thread and
the outermost [NiDrawScene](../re/functions/0x0070C0B0.md) call
(0x0070C0B0 in Classic). They include every such call in a step. Each
time interval goes to its innermost measured function. Elapsed time on
a thread includes any waits and preemption. It cannot by itself identify
a GPU bottleneck.

| Output | Classic timer or counter | Meaning of the exclusive time |
|---|---|---|
| other | NiDrawScene 0x0070C0B0 | Scene work outside all measured children |
| driver | [ShadowSceneNode::OnVisible](../re/functions/0x007C78D0.md) 0x007C78D0 | Driver setup and remaining work, including unisolated lighting |
| walk | [NiCullingProcess visit](../re/functions/0x0070DFB0.md) 0x0070DFB0 under the driver | Outermost visit including descendants, registration and any work without a separate timer |
| finish | FinishAccumulating 0x007AE070 | Remaining accumulator work |
| alpha | RenderAlphaGeometry 0x007ACF40 | Alpha processing outside nested draws |
| list | [RenderPassList](../re/functions/0x007AC9A0.md) 0x007AC9A0 | Remaining list work |
| record | [DrawRenderPass](../re/functions/0x007A9820.md) 0x007A9820 | Per-record work including light setup outside the measured children |
| shape | [Do_RenderShape](../re/functions/0x007693E0.md) 0x007693E0 | Shape work outside primitive paths |
| plain | DrawPrimitive 0x007672F0 | Whole-geometry path, which can include a skin |
| skin | [DrawSkinnedPrimitive](../re/functions/0x00767520.md) 0x00767520 | Partitioned skin path |

**Read.** The [build overlay](../tools/viblivion/render_probe.py) adds
the timers to the existing Classic routes and to their counterparts
in the native build. No second detour or change to visibility decisions.
A visit counter counts all calls to the selected visit function inside
the scene. Only visits directly under the driver start a walk timer.
The total is broader than frustum testing. Some rendering can bypass
a measured route. Call counts are function visits, not unique objects
or GPU draw counts.

**Read.** Each [block](../tools/viblivion/RenderCost.h) covers 16
consecutive steps. In groups of four, steps one and four record the
full breakdown, steps two and three record just the scene. The reference
still pays for the instrumentation branches and any other active probes.
Their difference estimates the scale of probe effects and simulation
variation together. It is not a measured benefit from an optimization.
Convert counter ticks to milliseconds with the elapsed monotonic time
of each block. Reject broken or overlapping blocks. Keep only complete
blocks inside the stated interval. Report the two halves separately.

**Read.** [Slot timers](../tools/viblivion/RenderSlots.h) measure shader
calls inside each primitive path, slots 10 to 17. These cover pipeline
start and update, pass setup, transformations, shader programs, geometry
preparation, post-render and cleanup. The timer for shader programs
includes its constant work. The native [graphics call counters](../tools/viblivion/RenderStates.h)
sample the existing VkFront.cpp counters around each API_TIMER inside
the scene. VkDevice.cpp's StateCallTimer includes draw calls as well
as state changes. A counted skip means the engine already rejected
the request before forwarding it. These sub-timers overlap the stage
totals and must not be added to them.

**Read.** The [layout counter](../tools/viblivion/RenderPacks.h) times
volatile calls to [PackSkinnedGeometryBuffer](../re/functions/0x00763130.md)
(0x00763130) from just after the volatility check to return. It groups
them by the [existing verdict](../src/engine/render/VolatilePackLogic.h).
For a declaration change, count an observed return A → B → A if record,
data, old and new declaration handles match the previous change in
reverse. The history covers both types of frame. An intervening different
verdict clears that history item. Direct-mapped collisions can lose
observations. Handle reuse or intervening writes can invalidate the
contents. This is a signal for testing reuse, never permission to skip.

## Classic scene breakdown

**Measured.** Run 113909, slot 2, diagnostic DLL SHA-256 prefix
`ff1d4b9049f3a4b1`, timed INI `8cbde141002c955a`. The two late
ten-second windows held exactly 50 combat controllers throughout.
In the first, 48 targeted the player. In the second, all 50 did.
The images show a different arrangement and background after the turn.
The script finished under the exclusive lock. The only runner failure
was the known missing eye textures, rate and IPD in flat mode.

| Heading | Frames | Mean ms | p95 | p99 | Worst | Above 16.67 ms |
|---|---:|---:|---:|---:|---:|---:|
| 0° | 466 | 21.370 | 25.041 | 27.569 | 29.690 | 100% |
| 180° | 537 | 18.592 | 21.248 | 23.197 | 33.770 | 97.58% |

**Measured.** Complete blocks inside those windows covered
12634.130807–12643.708637 s and 12650.273563–12659.736211 s.
Of 448 and 512 steps, 224 and 256 provided detailed timings. Costs
below are ms per detailed step. Counts are means per detailed step.

| Stage | 0° ms | 0° calls | 180° ms | 180° calls |
|---|---:|---:|---:|---:|
| Skin | 6.164 | 979 | 4.443 | 782 |
| Plain | 3.016 | 1,216 | 2.168 | 961 |
| Alpha | 0.910 | 3 | 0.984 | 3 |
| Lists | 0.794 | 421 | 0.907 | 415 |
| Walk | 0.677 | 6 | 0.590 | 6 |
| Records | 0.431 | 2,529 | 0.325 | 2,037 |
| Shape | 0.074 | 2,194 | 0.058 | 1,743 |
| Finish | 0.070 | 2.5 | 0.060 | 2.5 |
| Driver and other | 0.016 | | 0.014 | |
| Detailed total | 12.153 | | 9.547 | |
| Scene-only reference | 12.069 | | 9.379 | |
| Both halves, old NiDrawScene timer | 12.111 | | 9.463 | |

**Measured.** The two-half means match the old timer to 0.001 ms.
There were 9,988 and 9,285 visits per detailed step. With 20–23 active
early, the two primitive paths took 4.162 and 2.511 of 8.490 ms.
At 36–40 active they took 5.394 and 3.312 of 11.604 ms.

**Derived.** At 0° the two primitive paths account for 75.5% of
12.153 ms. They also account for 2.569 ms of the 2.606 ms difference
between the two detailed scene times. This comparison changes the view
and fight together. The measured walk alone is too small to close
the 4.70 ms mean gap to 60 FPS in the 0° window. A visibility change
could also save downstream draws, provided it preserves the image.

**Measured.** The longest Classic steps were 29.680 and 33.587 ms.
They spent 16.866 and 16.984 ms in the scene, 8.300 and 9.847 in process
lists and 0.109 and 0.106 in display. Game steps and the reported frame
boundaries differ. At 0° the fastest and slowest complete blocks were
adjacent, at 12636.099114–12636.417875 and 12636.417875–12636.813372 s.
Mean step rose from 19.923 to 24.719 ms. Each block had eight detailed
steps and eight references. The slower block is an example of a
14 ms scene with child timings in this new capture.

| 0° detailed steps | Fastest block | Slowest block | Change |
|---|---:|---:|---:|
| Scene ms | 11.585 | 14.110 | +2.525 |
| Skin ms | 5.853 | 7.189 | +1.336 |
| Plain ms | 2.868 | 3.492 | +0.624 |
| Walk ms | 0.623 | 0.927 | +0.304 |
| Remaining ms | 2.241 | 2.502 | +0.261 |
| Skin calls | 985.5 | 1,000.5 | +1.5% |
| Plain calls | 1,202.4 | 1,241.6 | +3.3% |
| Separate scene-only reference ms | 11.328 | 14.504 | +3.176 |

**Derived.** The two primitive paths explain 1.960 of the 2.525 ms
increase (77.6%). A nearly unchanged count can accompany a much more
expensive draw path. Timing individual calls, the amount of data and
any waits matters for the tail. The longest steps also need work outside
rendering.

## What survives from the original capture

**Measured.** Classic 110030 logged two whole-route summaries around
the 9935.100700–9938.100700 s sample. Adjacent step timestamps put their
combined coverage at about 9934.194–9938.194 s. They recorded 6,378 +
6,049 declaration changes, 304 + 262 source changes and 96 + 94 skips.
Declaration changes account for 12,427 of 13,183 volatile checks (94.3%).
These counters cover more than the scene and a wider interval. They
give no time share for the original 14.080 ms.

**Measured.** The same summaries reported 1,790 and 1,796 pass-list
records per frame. The instancing route drew 895 and 896 immediately
because they were skinned. The actor-shadow step took 0.100 and
0.104 ms. The two cumulative Lighting30 summaries reported zero
fallbacks for excess lights on converted geometry.

**Read.** [The instancing decision](../plugin/src/DrawInstancingLogic.h)
excludes skinned geometry. The [actor-shadow timer](../plugin/src/ActorShadowRest.cpp)
wraps 0x004073D0 at 0x0040C91B. It does not measure receivers, all
light selection or per-material shading. **Derived.** Increasing the
existing instance batch size would leave about half of those records
untouched. Lowering shadow detail on the strength of the small step
timer is unjustified.

**Read.** [The route](../plugin/src/FastVolatilePack.cpp) compares source
identity, count, positions and normals. Even with matching source,
[Decide](../src/engine/render/VolatilePackLogic.h) rejects a changed or
unknown declaration before considering buffer ownership. Different
passes can require different layouts in the same record. The previous
layout was overwritten. See the [Vilverin regression](other-plugins-code-patches.md#stretched-faces-at-the-vilverin-fire-with-reloaded-e3-2026-12-20)
for the consequence of ignoring that check.

## Classic geometry and shader costs

**Measured.** Run 120106, slot 2, diagnostic DLL SHA-256 prefix
`7f5f91e7a387f277`, same timed INI as 113909. Exclusive, script finished.
The runner again flagged only the missing flat headset metadata.
The fixed late 0° window had **50–52** active, averaging 24.547 ms
per frame (worst 31.590). Use the longest continuous set of complete
blocks at exactly 50 between each pair of heading and check marks
instead. These are the last two sections printed by render_report.py.
The checkpoint pictures show the crowd with different backgrounds.

| Heading | Interval in seconds | Targeting player | Steps / detailed | Full frames | Mean ms | p95 | p99 | Worst | Above 16.67 ms |
|---|---|---:|---:|---:|---:|---:|---:|---:|---:|
| 0° | 14033.269736–14041.170398 | 48 | 320 / 160 | 320 | 24.621 | 28.753 | 32.616 | 36.816 | 97.81% |
| 180° | 14050.116961–14065.868995 | 50 | 784 / 392 | 783 | 20.098 | 23.079 | 25.449 | 33.802 | 98.72% |

**Measured.** The detailed breakdown below is per step in milliseconds.
The first seven rows sum to the detailed scene time before rounding.
The remaining rows provide comparisons. The unassigned primitive
time includes device work outside slots 10–17 and timer overhead.

| Component | 0° | 180° |
|---|---:|---:|
| Prepare geometry, slot 15 | 6.265 | 3.960 |
| Programs and constants, slot 14 | 0.732 | 0.548 |
| Pass setup, slot 12 | 0.718 | 0.544 |
| Transforms, slot 13 | 0.682 | 0.519 |
| Other timed slots | 0.494 | 0.364 |
| Unassigned inside the two primitive paths | 2.089 | 1.487 |
| Outside the two primitive paths | 3.407 | 3.119 |
| Detailed scene total | 14.388 | 10.541 |
| Scene-only reference | 14.240 | 10.293 |
| Both halves, old NiDrawScene timer | 14.314 | 10.417 |
| Process lists outside the scene, both halves | 6.462 | 6.038 |

**Measured.** Of the 6.265 ms at 0°, 4.537 were inside the partitioned
skin path and 1.728 in the whole-geometry path. Their respective totals
across all slots and other work were 7.328 and 3.652 ms. The walk took
0.800 ms. The longest step took 38.327 ms with 19.884 in the scene and
10.869 in process lists. At 180° those three times were 32.118, 20.469
and 6.784 ms.

**Read.** Geometry preparation at 0x0077A310 can call the skinned packer
at 0x0077A35F. Another call site exists at 0x007692BA. The following
timings are for volatile packs throughout the scene, including the
route's checks, ownership, original pack when needed and bookkeeping.
Do not add these to the table above or assign all of them to slot 15.

| Volatile pack verdict | 0° ms | 0° calls | 180° ms | 180° calls |
|---|---:|---:|---:|---:|
| Declaration changed, observed A → B → A | 3.900 | 71.44 | 2.547 | 49.01 |
| Other declaration changes | 0.287 | 5.34 | 0.142 | 2.80 |
| Already skipped | 0.017 | 4.41 | 0.001 | 0.23 |
| Other verdicts | 0.198 | 3.28 | 0.146 | 2.57 |
| Total | 4.402 | 84.46 | 2.836 | 54.61 |

**Measured.** At 0° there were 11,430 observed returns in 12,284
declaration changes (93.0%). They averaged 54.6 µs each and accounted
for 27.1% of the detailed scene. At 180° the corresponding figures
were 94.6%, 52.0 µs and 24.2%. Restricting the first window to whole
blocks inside the original +3.1 to +6.1 s after return50 gives 96
steps with 50 active and 48 targeting the player. There, observed
returns took 4.085 of 15.052 detailed scene ms (27.1%).

**Derived.** Prioritize the repeated packing. The 0° mean gap to 60 FPS
is 7.95 ms in this diagnostic. Even eliminating the entire 3.90 ms
would leave about 4.05 ms at equal load. Real reuse still requires
checks and binding. These profiling runs alone measure no speedup.

**Measured follow-up.** The [class A implementation](skinned-vertex-streams.md#reusing-an-equivalent-head-declaration)
found equivalent layouts on the Gold Road and reused one stream. The
second buffer for incompatible layouts remains an untested alternative.
The original experiment plan follows.

1. Compare full stream descriptors and written bytes on observed
   returns. The [November head](skinned-vertex-streams.md) had two
   declarations with the same layout. Vilverin had strides 72 and 88.
   The handles alone cannot distinguish the two cases. Preserve the
   declaration guard from `cb56145`.
2. Where the layouts differ, try two independent owned stream sets
   for a frequently alternating record, with a hard memory cap. Track
   source and partition changes, declaration contents, strides, offsets
   and the last writer per buffer. Retain the original path for a
   forced pack, an uncertain source, a third layout or exhausted memory.
   Invalidate on failure, external writes, record recycling, reload
   and device reset. Check actual retained bytes in the 32-bit process.
3. Shadow against full packs, compare the written bytes and draw
   arguments, and require zero mismatches. Check crowd and Vilverin
   images with and without E3. Then time original and candidate alone
   without diagnostic timers. Match active counts, camera and load.
   Report mean, p95, p99, worst frame, misses and peak memory.
4. Separately attribute the remaining primitive cost to stream work,
   calls and waits. Keep skeletons and the process-list tail in scope.
   Combining skinned draws requires compatible materials, palettes
   and order. The existing instancing route does not establish that.

## Viblivion with the Vulkan worker

**Measured.** Native 115108, diagnostic SHA-256 prefix `609a1309819ec5b4`,
`VK_RHI_PROFILE=1`, worker on with depth two. Both ten-second windows
held 50 active throughout, 48 targeting the player. No full frame in
either exceeded 16.67 ms. Frame-wide means below include work outside
the scene. GPU time overlaps CPU work.

| Heading | Frames | Mean ms | p95 | p99 | Worst | Render through present | GPU | GPU scene | Draws |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| 0° | 1,094 | 9.132 | 9.880 | 10.544 | 12.339 | 5.116 | 2.225 | 1.704 | 2,874 |
| 180° | 1,432 | 6.981 | 7.735 | 8.485 | 9.646 | 3.096 | 1.692 | 1.261 | 1,961 |

**Measured.** At 0° the frame-wide profiler reported 1.347 ms for API
calls, 0.126 for present, 0.000 for fence waits and zero new pipelines
or shaders. Complete blocks covered 13247.570240–13257.507374 s and
13263.604912–13273.447656 s. Of 1,088 and 1,408 steps, 544 and 704
provided detailed timings.

| Inside the scene | 0° ms | 0° calls | 180° ms | 180° calls |
|---|---:|---:|---:|---:|
| Plain | 1.894 | 1,278 | 1.216 | 841 |
| Skin | 1.571 | 665 | 0.414 | 160 |
| Lists | 0.540 | 421 | 0.647 | 420 |
| Walk | 0.357 | 6 | 0.263 | 6 |
| Alpha | 0.280 | 3 | 0.263 | 3 |
| Records | 0.143 | 1,943 | 0.072 | 1,000 |
| Finish, shape, driver and other | 0.162 | | 0.073 | |
| Detailed total | 4.948 | | 2.948 | |
| Scene-only reference | 4.757 | | 2.843 | |
| Inside plain and skin, programs | 1.589 | 2,023 | 0.689 | 1,032 |
| Inside plain and skin, pass setup | 0.758 | 1,943 | 0.330 | 1,001 |
| Inside plain and skin, geometry | 0.427 | 2,023 | 0.208 | 1,032 |
| Inside plain and skin, transforms | 0.197 | 2,023 | 0.080 | 1,032 |

**Measured.** At 0° the scene averaged 2,753 draw API calls taking
0.063 ms on the calling thread. There were 26,147 vertex constant
requests (0.653 ms) and 6,726 pixel constant requests (0.153 ms).
The existing front end discarded 14,788 and 5,976 respectively, or
63.2% combined. These API times are across the scene. The clock
does not isolate the cost of the discarded subset.

**Read.** In the local fork, NiD3DShader.cpp at SetupShaderPrograms
([Classic slot 14](../re/functions/0x0077A1F0.md), 0x0077A1F0) sets up
the pass and applies constant maps. In NiD3DShaderConstantMap.cpp,
SetShaderConstants ([Classic map](../re/functions/0x009A8E30.md),
0x009A8E30) walks the active entries and dispatches by mapping.
It writes the last program on the map. The operator path can read
MapConstantValue and MapAttributeValue (Classic 0x009A92E0 and
0x009A9040), both of which reuse writable static arrays in the fork.

**Read.** In the same fork, the Vulkan worker receives filtered updates.
In src/RHI/Vulkan/VkFront.cpp, ApiConsts trims equal registers from
both ends before forwarding data. An empty change or an out-of-range
start can increment the skip counter. This check occurs after the
caller has already prepared its input.

**Derived.** The game thread spent more elapsed time in rendering than
the GPU spent on the full frame. Start with per-draw CPU preparation.
Native already draws a different scene in this encounter, with 665
skin calls against 979 in Classic at 0°. Neither the time difference
nor the draw-count difference isolates a benefit from x64 or Vulkan.

**Unverified.** Count time and register ranges by constant producer
before adding a cache. Start with values that can be proved immutable
within one view and pass. Keep object transforms, bones, material,
lights and fog dynamic until their dependencies are tracked. Invalidate
on overlapping register writes, pass, camera or device changes. Compare
the final registers at every draw and preserve error paths. A 63% skip
rate at the API gives no estimate of the saving upstream.

**Derived.** Do this first on the owner thread. Running the existing
constant-map functions on multiple workers would share mutable state.
A later class B experiment can compute independent values into private
storage from snapshots and replay device calls in original order.

## Reproduction

**Read.** Follow the [exclusive harness rules](../AGENTS.md). Use the
same flat 2560×1440 save, official data, sound off and 200 target limit
as [P0](combat-fifty.md#conditions-and-controls). Keep full graphics
because the light preset would change what is measured. Neither game
receives a deployment. The Classic build needs the existing Beta 1 build
tree and package. The native builder reuses the built fork's objects.
Each diagnostic directory must be new.

```bash
root="$PWD/artifacts/combat/render-$(date +%s)"
bash tools/viblivion/combat-census.sh "$root/stages" --render
bash tools/viblivion/combat-census.sh "$root/slots" --slots
python3 -B tools/viblivion/render_probe.py "$root/native"
COMBAT_PLUGIN_DIR="$root/stages/timed" bash tools/viblivion/combat-run.sh classic fifty-hold
COMBAT_PLUGIN_DIR="$root/slots/timed" bash tools/viblivion/combat-run.sh classic fifty-hold
VIBLIVION_EXE="$root/native/OblivionRender" VK_RHI_PROFILE=1 bash tools/viblivion/combat-run.sh native fifty-hold
python3 -B tools/viblivion/combat_fifty.py "$capture_directory"
python3 -B tools/viblivion/render_report.py "$capture_directory"
```

**Read.** For Classic pass the inner slot directory. Inspect the runner's
summary even on status 1. Only the known missing flat headset metadata
is acceptable for timing. For native pass the directory with FPSFrames.csv.
Review the images separately.

## Full-rate Deck render and cell costs, 2026-12-28

**Measured.** Run 231143-slot1 used [the four views](combat-fifty.md#four-alternating-views-on-deck-2026-12-28)
on the same flat setup, with 038778e and c1656a9, private
[slot probe](../tools/viblivion/render_probe.py) DLL aa04fc7db0199e2a,
INI a4a649614b938f1b, census and step timers. The script finished
at 1280 × 800. The harness failed only the three VR display strings.
This profile had **no** qualifying 50-combatant window. Across the
four windows after the three-second guards, the 1,887 steps took
32.613 / 37.657 / 40.476 / 44.751 ms (mean / p95 / p99 / worst).
All exceeded 16.67 ms. The top 94 by duration spent 13.480 ms in
process lists (0x00678510) against 9.809 for all steps. The scene
draw (0x0070C0B0) grew from 14.514 to 15.290 ms.

**Measured.** Use only whole render blocks inside each window below.
The slot times are children of their respective primitive times,
in ms per step. The two primitive paths are 0x007672F0 and
0x00767520. With OcclusionCull off the intermediate walk, driver,
finish, record and shape counters are unavailable. Their work stays
in the enclosing times.

| View | Fighting | Steps | Plain | Plain geometry | Skin | Skin geometry | Skin transform | Packs skipped / step |
|---|---:|---:|---:|---:|---:|---:|---:|---:|
| return50 | 44–47 | 416 | 4.796 | 2.612 | 3.598 | 0.876 | 0.859 | 63.5 |
| reverse50 | 47–48 | 464 | 4.329 | 2.091 | 3.102 | 0.755 | 0.754 | 54.6 |
| front | 48 | 464 | 4.655 | 2.498 | 3.762 | 0.926 | 0.899 | 64.6 |
| rear | 48 | 464 | 4.294 | 2.083 | 3.285 | 0.774 | 0.803 | 54.9 |

**Measured.** No declaration changes remained in the volatile pack
counter. The already skipped calls still cost 0.348–0.435 ms a step.
**Derived.** The next plain geometry comparison at 0x0077A310 should
include the existing face pack work in 1422bd5 on the other branch.
These measurements alone cannot attribute the geometry totals to faces.

**Read.** TES::UpdateCellAnimations (0x004424D0) calls
0x004823D0 at 0x00442563, with calls to 0x004CCCE0 at 0x004823DD
and 0x004D4970 at 0x00482451. The latter includes 0x00563F20.
The reference pass at 0x00440400 calls 0x004CCC50 separately.
**Measured.** The 1,887 steps averaged 2.863 ms in 0x004424D0,
including 2.838 in 0x004823D0, 0.057 in 0x004CCCE0 and 2.777 in
0x004D4970 including 0.676 in 0x00563F20. The separate reference
pass averaged 1.748 ms including 1.743 in 0x004CCC50. The script pass
at 0x004402F0 averaged 0.689 including 0.348 in 0x004CB8C0.
**Derived.** Prioritize the node work and the reference walk over
0x004CCCE0. The latter is only one part of physics in the game.
