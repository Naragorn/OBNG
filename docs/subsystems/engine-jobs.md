# Engine jobs, animation, physics and rendering

[Master roadmap](../master-roadmap.md) · [Combat and actors](combat-and-actors.md) · [Native platform](engine-presentation.md)

Updated 2026-12-21. The [actor frame](actor-frame-parallel.md),
[actor batch](actor-batch.md) and [render preparation](render-prep-parallel.md)
specs hold the original designs, measurements and reasons for stopping.
This page tracks what to try next. Use [P0](combat-and-actors.md#p0-measure-the-whole-frame)
to check the cost on current builds before investing in any of these paths.

## P1 Skeletons

### Classic

**Read.** The [worker prototype](../../plugin/src/ActorThreads.cpp) and
[downward traversal split](../../src/engine/scene/ActorDownSplitLogic.h)
exist. The [development INI](../../plugin/OBNG.ini) leaves `ActorBatch`,
`ActorThreads` and `ScaledTime` at zero. The first two form a class B
experiment. The class A scaled-time calculation at 0x007155A0 passed
30,466,285 main-thread comparisons in the [November check](actor-batch.md).
That result covers the calculation only.

**Measured.** [2026-11-27](actor-batch.md#measured-so-far), three workers.
Run `103259` saw 0.744 → 0.513 ms for the downward phase at 24.9 skeletons
per batch with competing load. Run `104953` saw 1.70 → 1.49 ms for the
whole actor update at 27 high updates, in one alternating run. FaceGen
took 56–60% of the remaining serial sweep. **Unverified.** Benefit in
a large fight and effect on worst frames.

1. Reproduce the Market arrival failure on the current build. Compare
   original, batch only and workers. Trace the inventory list, script owner
   and first free. **Read.** `ActorBatchProcessGone` flushes pending work
   before destruction at 0x00634A30. [Crashes](actor-batch.md) occurred
   with the batch on and off. Their cause and any change in rate remain open.
2. Keep collision callbacks, dependent transforms, unsupported controllers
   and FaceGen on the owner thread. Verify the split synchronously first.
   Check outputs, invalidation and lifetimes through demotion, destruction,
   equipment changes, cell unload, save/load and shutdown.
3. At 25, 50, 100 and 150 actors compare original, synchronous batch and
   1, 2, 3, 4 and 6 workers. Count actual skeletons. Time preparation,
   worker work, joins, serial repair, FaceGen, full actor update and the
   whole frame. Repeat at the gate and in the Market. Use exclusive runs.
4. Isolate FaceGen if it still dominates the serial work. Keep workers
   off pending lifetime evidence, class B checks and a repeatable gain.

### Native

**Measured.** [161109, official data](../../knowledge/combat-events.md#native-skeleton-dependencies),
150 requested. Skeleton updates took 3.328 ms per main-thread step,
including 51,939 transform visits and 3,047 with collision objects.
There were 802 upward visits following another root. **Derived.** Treat
shared ancestors as dependencies. Repeated visits alone cannot prove a
race. Keep traversal, collision, callbacks and upward writes serial.

**Next experiment.** Isolate model-bound math for skinned meshes
(0x0072BB30 in Classic). Copy posed transforms, bind bounds and parent
input in bone order. Merge in that order and publish before the first
consumer. Fall back on changed poses or an early consumer. Compare
results bit for bit before timing. The measured 0.265 ms per step in
that run bounds the direct saving before copying or waiting. Use this
to test ownership and look for a larger independent pose batch.

## P1 Contact matching

**Read.** The [original T3 proposal](actor-frame-parallel.md) targets
the character proxy's contact manifold update (0x008AD150) and contact
score (0x008ABF70). Matching compares old and new contacts and duplicate
removal scans pairs again. See the [contact path](../../knowledge/character-controller-contacts.md).
**Measured.** About 18% of the earlier controller samples were in this
work. **Derived.** The original estimate was at most 0.5–0.8 ms per
horde frame. **Unverified.** Current cost and achievable gain.

**Open, class A.** Map the exact comparison and tie order, removals and
listener calls. Record contact counts and test empty, duplicate, tied,
reordered, nearly touching and overflow cases. Reduce redundant scoring
and duplicate searches on one thread. Shadow the original and compare
the ordered result and effects without firing callbacks twice. Measure
with identical actor density before considering a scheduling change.

## P2 Shared job system

**Design only.** Extract a common scheduler when a second substantial
independent workload joins skeletons. Inventory [existing workers](../../knowledge/threading.md)
first. Budget threads across animation, streaming and rendering.

| Stage | Owner | Contract |
|---|---|---|
| Capture | Engine thread | Choose independent work and the first consumer. Copy immutable inputs into preallocated contiguous arrays. Pin lifetimes or record a generation to check before use. |
| Compute | Persistent workers | Process bounded ranges with local scratch space and SIMD where it preserves results. Write to disjoint slots. Avoid heap allocation, shared hot locks, file I/O and engine callbacks. |
| Publish | Engine thread | Check validity and merge in stable order. Apply writes, events and reference changes once. Run synchronously for small loads, reentry, exhausted capacity or invalid inputs. |

Keep portable logic 64-bit clean. Classic ports own 32-bit handles and
layout checks. Native adapters own references and storage. Share tests
and calculations for pose interpolation, bone transforms, skinning,
bounds, combat distances, angles, candidate scoring, culling, lights
and sorting. Keep the synchronous path as a reference and an INI switch
for each route.

Test empty and partial batches, capacity limits, cancellation, stale
results, worker startup failure, shutdown and repeatability across
worker counts. Measure queue depth, copy and merge time, worker use,
waits, total critical path and VR frame tails. Stop if scheduling and
synchronization consume the gain.

## P2 Animation and character movement

### Controller time and poses

**Measured.** [Native animation experiment](../../knowledge/viblivion.md#native-animation-time)
on `bb00a7d`. Run `140601` averaged 34,916 lock pairs per step in the
last window. All combat calls observed there were on the main thread.
Runs `141150` and `141506` at 150 spawns compared a shared last result
with a local one.

| Run | Mean step ms | Worst step ms |
|---|---:|---:|
| 141150 | 16.3559 → 16.0716 | 23.721 → 26.141 |
| 141506 | 17.2459 → 16.8468 | 32.991 → 28.251 |

**Derived.** The average saving was 0.28–0.40 ms. The worst steps moved
in opposite directions. A lock count alone cannot establish contention.
Keep the native change experimental. Check playback direction, reverse
cycles, precision and cross-thread reuse. Then split key sampling,
interpolation, pose blending, transforms and bounds. Preserve event
order, root motion, attachment updates and collision. Compare each
stage against serial execution before combining it with skeleton jobs.

### Havok controllers

**Parked on Classic since 2026-11-14.** The [T1 study](actor-frame-parallel.md)
identified eight interventions around the update at 0x00896000.
The [actor map](../../knowledge/actor-frame-map.md) covers shared
allocation, query budgets, writes to the broad phase and dependencies
between actors. **Measured.** Earlier horde controller costs were
3.5–4.6 ms per frame in that study. **Derived.** The historical estimate
of 2.5–3 ms saved on four threads remains untested.

Revisit if controllers dominate or crowds above 100 require it. Start
in the native fork. Capture actor state and prepare collision inputs on
the engine thread. Compute independent movement proposals on workers.
Resolve contacts, apply movement and impulses, wake bodies and dispatch
events in a defined order on the owner thread. Keep live Havok queries
serial until their writes are understood.

Preserving each unit bit for bit with a changed schedule is class B.
Freezing overlaps, changing which actor position is read or delaying
impulses can change physics. Treat that design as class C and specify
tolerances against an exact reference before testing. Cover stairs,
walls, piles, pushing, waking, knockdown and high-speed contacts.

## P3 Render preparation

**Measured.** The [Gold Road profiles](../../knowledge/combat-render.md)
put 75.5% of the detailed Classic scene time in the two primitive paths
at 0°. A second capture measured 3.90 ms packing streams on returns to
the previous declaration. Native already rejected 63.2% of the vertex
and pixel constant requests before forwarding.

**Measured.** [Classic stream reuse](../../knowledge/skinned-vertex-streams.md#reusing-an-equivalent-head-declaration)
passed the Vilverin and crowd comparisons for the 88-byte head layout.
The E3 shadow layout still repacks on a change.

**Derived.** Identify repeated work before the native API. Isolate the native
constant map's mutable state and shared temporary arrays before using
workers. Keep the [render specification](render-prep-parallel.md)
and [single-pass design](single-pass-stereo.md) for the VR tests.

1. Measure culling, visibility, light selection, sorting, material and
   shader setup, bone palettes, draw count and device time. Map writes to
   the scene, fade state and shared accumulator.
2. Try class B preparation by subtree or draw range. Record draw entries,
   prepare palettes and constants on workers, merge visible lists and
   replay calls in original order on the render thread. Compare device
   arguments and images in both eyes, including alpha, shadows and water.
3. Evaluate combining compatible skinned parts into fewer draws as a
   separate project. Check mod meshes, materials, bone limits and fallback
   before changing shaders or vertex buffers.
4. Keep [native render-thread and interpolation experiments](engine-presentation.md#phase-2--shared-performance-work)
   separate. Compare GPU stalls, presented frames, VR latency and visual
   correctness before combining them with the worker pool.
