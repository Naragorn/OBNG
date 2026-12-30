# Terrain layers and exterior cell changes on Deck

## Route and controls

**Measured.** 20261230-HHMMSS-slot1 throughout. The isolated OBVR
Deck runner, --parallel --exclusive --headless --no-steamvr, save
OBVRHarness, 15 W on AC. No --light because this measures rendering
at full settings. No deployment. Use the same [display and LOD settings
as the forest](gpu-passes-2026-12-29.md#question-and-controls), stock
19-program-package inventory in a private folder, clear noon, HDR,
no MSAA, grass shadows, full mip levels and grass 7000–8000. Desktop
1280×800 with VSync off. Stand-in Dream Air 4036×3376 **per eye**,
90 Hz, dual passes and 63 mm IPD. No real headset, SteamVR
composition, dropped frames or reprojection measured.

**Read.** The [desktop](../../tools/hand-scripts/obng-terrain-flat.txt)
and [dual](../../tools/hand-scripts/obng-terrain-vr.txt) trips use
the Kvatch to Anvil flight's forward input at speed 200 for 60 s,
without collision to avoid blockage and route divergence. Start at
(−135042, −12592, 11114), heading 258, pitch 0. Go west and slightly
south from the hilltop above the coast. The same game movement
and streaming code advances the player. This is a level flight.
It does not test a horse, a road path or terrain collision.

## CPU and GPU diagnosis

**Measured.** Previous OBNG fcfdbc0, DLL 5c8c1f6619c15be1. Probe
INI 1428a5cd2e4f0717 adds the 22 functions in the existing
[ride timers](../../tools/hand-scripts/obng-priory-gallop-timed.ini)
with an 11 ms UpdateStep spike threshold, GpuPasses=1, stride 5,
four-second summaries. Stereo profiler GPU timing disabled while
the pass timers run. Initial probes also marked every six seconds,
including the harness screenshot overhead. Desktop 102636 and VR
102858 covered 14 complete summary windows each inside ride to finish.
The desktop main-loop observer refused to load with the entry timer
on RenderFrame 0x0040D4D0, which it verifies before loading.
Only plugin function and pass timers are used in these profiles.
Separate frame runs omit entry probes and intermediate marks.

**Measured.** Elapsed inclusive wall time on the main thread.
RenderFrame includes possible GPU or driver waits. The functions
overlap and their totals must not be added. Times are milliseconds.

| Function | Desktop calls / total | VR calls / total |
|---|---:|---:|
| UpdateStep 0x0040D800 | 11,402 / 55,614.16 | 1,998 / 55,778.13 |
| RenderFrame 0x0040D4D0 | 11,402 / 32,032.04 | 1,998 / 48,814.41 |
| CellArray 0x004823D0 | 11,401 / 2,413.55 | 1,997 / 1,051.95 |
| ProcessManager 0x00678510 | 11,401 / 8,090.41 | 1,997 / 1,257.68 |
| GrassForCell 0x004EB3F0 | 4,149 / 344.12 | 3,771 / 553.44 |
| IO pump 0x00433590 | 11,401 / 190.79 | 1,998 / 209.04 |
| Exterior buffer 0x0043FED0 | 390 / 59.41 | 390 / 84.70 |
| GridArrayLoad 0x00444340 | 7 / 29.04 | 7 / 43.76 |
| LoadGridCell 0x004441A0 | 175 / 7.92 | 175 / 12.42 |
| AttachModels 0x004D5BD0 | 39 / 8.73 | 39 / 12.78 |
| DistantUpdate 0x00483D60 | 7 / 8.84 | 7 / 13.17 |

**Derived.** The recurring cell update at 0x004823D0 is
distinct from a grid load. It includes updates to the scene
graph (see [grid update](../../knowledge/render-thread-outside-the-pass.md#the-grid-update-split-2026-11-09-1831-run-obng-profile-gold-road-single20261109-183144)).
It averaged 0.212 and 0.527 ms per call. The grid loads were
rarer and more expensive individually.

**Measured.** At 35.3 s the grid load took 8.117 ms in a 25.951 ms
desktop update and 11.850 ms in a 49.434 ms VR update at 35.4 s.
A separate 85.727 ms desktop render at 34.21 s did not recur in
the second desktop probe 103329 (private bc259608388cb8a4,
12 ms spike threshold). There the grid load at 35.30 s took
7.730 ms in 21.073 ms. Its task-end probe counted 40 completed
exterior cell tasks (vtable 0x00A45BE8) taking 78.95 ms in all,
135 distant LOD completions taking 35.05 ms, in 14 full windows.
It also inspected the active draw states. The first attempt at
program fingerprints used the output buffer capacity and gave
inconsistent hashes. Those fingerprints were discarded.

**Read.** The [pass name table](../../tools/re/pass-names.py)
at 0x007B69D8 identifies the land lists in the slot's Steam
1.2.0416 EXE (MD5 cdd2f0c5eff198d4f26b7b5b54ce4930).

**Measured.** D3D9 timestamp time in ms per ready scene sample,
including possible idle time. GPU summary windows above, 2,280
desktop and 799 stereo samples, zero lost, disjoint or omitted spans.
A stereo sample is one scene pass. The three land lists were
reported in all windows. Other listed costs are context.

| GPU pass | Desktop | VR |
|---|---:|---:|
| 367 BSSM_LANDAD_AShp | 0.063 | 0.662 |
| 73 BSSM_LANDAD_Shp | 0.042 | 0.463 |
| 374 BSSM_LANDLO_A | 0.018 | 0.205 |
| 381 sky | 0.205 | 1.753 |
| Image space | 0.530 | 2.645 |
| Whole measured span | 2.059 | 11.095 |

**Derived.** Pass 367 was the costliest terrain list in both
modes. At a fixed mean its entire removal would cover about
3% of the desktop and 6% of the VR GPU span. That is a scale
estimate, not an achievable saving. Image processing and sky
cost more in VR. Separate the layer experiment from cell
scheduling so delays to world updates cannot count as a win.

## Why a triangle can be absent

**Measured.** The draw probe 103329 sampled 6,287 indexed draws
in 367. All used 1,019 strip primitives on 289 vertices with
zero base, minimum and start, depth writes off, source alpha
and inverse source alpha blending, RGB writes only. A second
private desktop probe 104759 (DLL 380b403ab1a75432) at the direct
record port of 0x00769700 queried the actual program length
before reading its bytes. All 1,793 samples in 367 matched
SLS2043.vso (828 bytes, FNV-1a BA551322) and SLS2049.pso
(844 bytes, 8E8634E2) in stock package 017. All eight one-hot
selectors occurred. The first five draws had a managed, write-only
30,056 byte vertex buffer with a 104 byte stride, two float4
attributes at 72 and 88 and a readable 2,042 byte managed
index buffer. Each strip had 512 faces with distinct indices.

**Read.** The EXE allocates 0x2420 bytes at 0x004C274F–0x004C275C.
0x007D7FF3–0x007D80D9 consumes the parent extra data, and
0x007D80E9–0x007D8126 uses 0x007260B0 and 0x007262A0 to attach
the two streams with stride 32 and offsets 0 and 16. The parent
entry is cleared at 0x007D8131. In 104759 the live NiGeometryData
at geometry +0xB4 had an extra stream table at +0x34 with these
attributes in entries 2 and 3, pointing at block 3. The vertex
program (words 106, 109, 200, 203) forwards those two texture
coordinates to colors. The pixel program takes their dot products
with c3 and c4, adds them and outputs the result as alpha
(words 191, 195, 203 and 207, zero-based DWORD indices).

**Derived.** Class A. For one-hot c3/c4 and a finite weight
in [0,1] at each vertex, three exact zeroes imply zero alpha
throughout the triangle. With source-alpha blending and no depth
or stencil writes the layer has no intended effect on those pixels.
The route keeps the base, the distant pass and every triangle with
even one nonzero corner. Convert the original strip, including
parity through degenerates, once per eligible managed buffer.
Preserve the order of the remaining faces. One packed index buffer
holds up to eight ranges. The live path uses zero or one draw per
input draw. No texture changes or shader substitutions.

**Unverified.** Mods rewriting static vertex or index contents in
place without changing their identities, wrapper shaders that
present the original bytecode, third-party visibility queries and
other driver implementations are outside the evidence. The
route assumes the managed block is immutable while bound to
that geometry and those streams. A changed binding, declaration,
program, stream layout or unsupported state uses the original
draw. Keep the route opt-in.

**Measured.** The first replay prototype (79201fe120827540,
105234 desktop and 105633 VR) prepared only 36 of 177 and 39
of 218 blocks. Its 77 and 48 HDR pairs had no differing pixels.
Discarded as a performance candidate. The VR replay ended 191
units short in x. GPU readbacks make this an unsuitable time trial.

**Read.** The array allocation at 0x00726BDA passes 0x0053D910
as the constructor for 28 byte records. Instruction 0x0053D926
stores 2 in a **byte** at offset 0. The next store location
in the record is +4. The getter at 0x00726320 uses +4 through
+24. In 104759 the upper bytes varied even for stock geometry.

**Derived.** The initial four-byte comparison rejected valid land
streams on the basis of padding. Check just the byte and six words.
Regression test with nonzero padding. GrassTrim has a similar
four-byte comparison. Changing it would confound this experiment
and needs its own evidence on grass.

## Differential and controls

**Measured.** d0a20d7 and d5a5bf8, DLL 745b347bed38bb63.
168 engine and 86 plugin tests passed on 32-bit clang, plus
the terrain test on 64-bit clang and 117 Python frame-tool tests.
The differential preset 7d6b63a6b936b208 uses [Route] TerrainLayer=1
with StereoDraw active. It draws the original and selected faces
separately, with the current shaders and textures, on cleared private
FP16 RGBA targets. Every eighth pair uses viewport dimensions,
the others 880×736. Compare all eight bytes of each pixel and
restore the original index buffer. Leave the live draw intact.

| Run | Prepared / refused blocks | Pairs (native) | Pixels | Painted control | Differing |
|---|---:|---:|---:|---:|---:|
| Desktop 105948 | 154 / 23 | 77 (10) | 53,634,560 | 91,088 | 0 |
| Dual 110807 | 190 / 28 | 96 (12) | 217,911,552 | 279,088 | 0 |

**Measured.** The last cumulative summaries counted 317,408,400
of 575,477,760 faces potentially omitted on desktop and
192,597,727 of 348,039,168 in dual. This includes warmup.
No proof-mode timing enters the speed comparison. Readback cost
left the VR endpoint 351 units short in x. These are isolated
draw differentials, not complete screenshots or a check on every
modded world.

**Read.** A omits OBNG. B uses fcfdbc0, 5c8c1f6619c15be1,
the previous submission preset 575123355f165e0c (DrawReject=2,
GrassTrim=2, TreeLodKeyIndex=2, CellEvictSplit=2, TaskEndBudget=0,
GrassCompact and GrassEarlyAlpha off). C uses d5a5bf8 with
the same preset plus TerrainLayer=2, digest 2aa95650719312da.
OBVR 16f19d0903a2b857 and preset 93178bc12b9f1cde in all slots.
Only the desktop time trials load OBNGFrames fda64c146b060421.
The desktop runner flags the three missing headset messages.
Accept only that exact exception with a complete script, correct
resolution and no menus in the frame window. Dual runs must pass.

**Measured.** The first original dual trace ended 3.16 seconds
before the finish mark because profiler and script starts are
independent. The first second of the mark includes a discontinuity
at the screenshot. Fixed a common [1,55] s window relative to ride
before building C. Keep every complete interval inside, including
long frames. Desktop uses consecutive end ticks. Dual uses successive
pose waits and requires consecutive IDs and paired GPU samples
for both eyes. The scene GPU column sums both passes per frame.
The comparison tool checks 60 s duration, the actual endpoints
and heading, shader inventory, scripts, save, settings, plugin
order, power and preset hashes. Run from the repository root with
the sha256sum listing of the 19 .sdp files beside each script directory.

```sh
python3 -B tools/bench/frames/terrain_ride.py --base "$B_INI" "$A1" "$B1" "$C1" "$C2" "$B2" "$A2"
```

## Matched pass profiles

**Measured.** Kept B/C probes separate from frame tests. Same
22 entry probes, no intermediate marks, no OBNGFrames, no OBVR
timestamp competition, only TerrainLayer=2 added to the earlier
probe INI for C (digest 1c1083aa17ae03e6). Desktop script
6262f18cdfcdee98, dual 189439a18be71a8c (GPU timing off).
Use `tools/re/gpu-summaries.py SLOT --pass-lists --from ride --to finish --settle 0`.
Pass 367 appeared in each of 14 complete windows in each run,
no lost, disjoint or omitted spans. Means weighted by ready samples.
The largest four-second window mean is **not** a single-frame
worst. GPU span includes possible idle time. Times in ms.

| Mode / arm | Slot | Ready | Pass 367 mean | Largest window | GPU span | 367 records |
|---|---|---:|---:|---:|---:|---:|
| Desktop B | 112859 | 2,389 | 0.0601 | 0.199 | 1.925 | 47.6 |
| Desktop C | 113119 | 2,385 | 0.0491 | 0.263 | 1.942 | 47.6 |
| Desktop C | 115402 | 2,368 | 0.0476 | 0.276 | 1.942 | 47.6 |
| Desktop B | 115725 | 2,394 | 0.0607 | 0.204 | 1.908 | 47.8 |
| Dual B | 113340 | 832 | 0.6097 | 1.500 | 10.629 | 80.0 |
| Dual C | 113616 | 843 | 0.3397 | 0.778 | 10.423 | 80.0 |
| Dual C | 115945 | 844 | 0.3494 | 0.833 | 10.364 | 80.3 |
| Dual B | 120222 | 778 | 0.6528 | 1.651 | 11.343 | 79.8 |

**Measured.** CPU inclusive wall times for the same windows,
ms. The spike column uses the per-step spike log at the crossing
near 35.3 s. The summary's lifetime longest includes loading.

| Mode / arm | RenderFrame calls / total | CellArray total | Grid loads / total | Grid load in spike / update |
|---|---:|---:|---:|---:|
| Desktop B | 11,946 / 31,823.79 | 2,443.75 | 8 / 29.12 | 7.781 / 21.026 |
| Desktop C | 11,924 / 32,138.91 | 2,433.98 | 8 / 28.68 | 7.360 / 22.904 |
| Desktop C | 11,842 / 31,858.73 | 2,400.89 | 8 / 28.83 | 7.373 / 23.569 |
| Desktop B | 11,971 / 31,521.41 | 2,449.33 | 8 / 28.52 | 7.529 / 18.526 |
| Dual B | 2,079 / 48,381.82 | 1,070.08 | 7 / 43.71 | 10.048 / 44.405 |
| Dual C | 2,107 / 48,525.67 | 1,074.22 | 7 / 45.75 | 11.332 / 52.249 |
| Dual C | 2,113 / 47,948.23 | 1,111.83 | 7 / 58.40 | 18.488 / 81.690 |
| Dual B | 1,946 / 47,952.62 | 1,064.50 | 7 / 50.91 | 10.531 / 45.051 |

**Measured.** The 81.690 ms update included RenderFrame
53.108 ms and GridArrayLoad 18.488 ms. The latter included nine
calls to 0x004D5BD0 (7.237 ms), DistantUpdate (4.430 ms) and
25 CellAttach calls (4.228 ms). In 120222 the largest captured
grid load was at 50.97 s (14.518 ms). These instrumented spikes
are distinct from the main frame trials.

**Derived.** Pass 367 cost 18–22% less on desktop and 44–46%
less per eye in dual in the two orders. The desktop GPU span
grew slightly both times and peak desktop window means rose.
In dual, 73 became the largest of the three terrain lists.
Measured host GPU frequency averaged 1325/1344 MHz in the
first dual B/C pair, 1358/1266 MHz in the reverse C/B pair
(seconds 1–55). The second B run was slower even in unrelated
passes. Same AC cap and settings do not lock GPU clocks.
Do not attribute the full difference in total GPU time to this change.

## Frame tests

**Measured.** For each arm, pool the two arrays of whole intervals.
Report FPS as 1000 / mean ms. P99 uses nearest rank. The absolute
worst is over both runs. VR scene timings in ms sum both eyes.

| Mode / arm | Slots in order | Mean by run | Worst by run | Frames | FPS | Mean | P99 | Worst | GPU mean / worst |
|---|---|---|---|---:|---:|---:|---:|---:|---:|
| Desktop A | 103550, 115124 | 5.072, 5.049 | 61.331, 49.693 | 21,339 | 197.602 | 5.061 | 8.926 | 61.331 | — |
| Desktop B | 103814, 114904 | 4.846, 4.813 | 23.239, 20.133 | 22,361 | 207.068 | 4.829 | 8.365 | 23.239 | — |
| Desktop C | 111727, 114644 | 4.764, 4.754 | 37.665, 21.156 | 22,692 | 210.130 | 4.759 | 8.106 | 37.665 | — |
| Dual A | 104156, 114404 | 27.786, 27.630 | 122.222, 133.332 | 3,897 | 36.091 | 27.708 | 55.554 | 133.332 | 23.048 / 54.005 |
| Dual B | 104512, 114128 | 27.317, 27.201 | 55.559, 55.561 | 3,960 | 36.686 | 27.259 | 44.460 | 55.561 | 22.660 / 49.606 |
| Dual C | 112621, 113851 | 26.648, 26.596 | 66.669, 66.674 | 4,056 | 37.563 | 26.622 | 44.448 | 66.674 | 21.977 / 43.520 |

**Measured.** In submission mode the last summaries including
warmup show 328,895,551 and 327,881,270 fewer faces out of
1,165,619 and 1,162,658 original desktop draws of 512 faces each.
In dual the respective figures were 203,987,395 and 203,687,274
out of 723,699 and 722,314 draws. Reduction across all four runs
ranged from 55.05% to 55.11% of pass 367 faces. The counts
include fallback draws in the denominator. No extra or empty
draws, readback pairs or reported errors in the timed path.

**Measured.** Over 16.67 ms on desktop there were 33 intervals
in A, 5 in B and 6 in C. The 37.665 ms C interval began at
2.177 s into 111727. At 35.28–35.29 s the two desktop A runs
reached 61.331 and 49.693 ms, B 21.047 and 20.133, and C
21.361 and 21.156. The desktop C mean was 0.070 ms lower
than B (1.5% more FPS) and 0.302 ms lower than A. The single
longest interval was 14.426 ms worse than B.

**Measured.** Counting intervals greater than 50 ms gives
48/3,897 original, 39/3,960 B and 12/4,056 C in dual.
Above 60 ms the counts are 17, 0 and 3. C's three longest
intervals began at 39.266 s (112621), 35.322 s and 35.389 s
(113851). The longest original interval in each run began
at 35.32 s too. The paired scene GPU time in the three long
C frames was 29.774, 34.640 and 37.511 ms. The times from
Present completion until the next pose wait started were
34.526, 30.156 and 14.589 ms, respectively. Timing on the
stand-in clusters at 11.11 ms multiples.

**Derived.** The dual mean improved by 0.637 ms against B
(2.4% more FPS) and 1.086 ms against A. The paired scene
GPU mean fell by 0.683 ms against B. The worst interval
increased by 11.113 ms against B. The data support a cheaper
land layer in VR. They do not prove a faster grid load, a
cause for each outlier or improved worst-case smoothness.

**Decision.** Leave TerrainLayer at 0 by default. StereoDraw=1
with TerrainLayer=1 replays a sample, 2 submits the filtered layer.
Do not combine a replay run with a frame test. No production
installation was changed. A follow-up should isolate the object
attachment and distant update work at 35 s and measure time to
first visible frame of the incoming cells alongside frame timing.
