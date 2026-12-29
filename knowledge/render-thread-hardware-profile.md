# The render thread under a hardware profiler

**Measured** [Grass compaction and raster coverage, 2026-12-29](../docs/subsystems/grass-compact-2026-12-29.md). Fewer samples before alpha, higher host cost and no demonstrated FPS gain.

What `perf` says about the render thread in a heavy indoor scene: how the cycles split between waiting for
instructions, waiting for data and real work, which module holds them inside the scene pass, and which single
instructions are slow. The instrument, what it found, and what was changed on it.

See the [2026-12-29 forest GPU profiles and frame comparisons](../docs/subsystems/gpu-passes-2026-12-29.md) for passes 132 and 405.

## The instrument (2026-11-24)

`perf` works on the game under Proton without root (`perf_event_paranoid` 2): `cycles:u`, AMD's IBS samples with
the software filter (`ibs_op/swfilt=1/u`, `ibs_fetch/swfilt=1/u`; plain `ibs_op//u` and `cycles:upp` are refused)
and the core's counters, the pipeline metrics among them (`perf stat -M PipelineL1,PipelineL2`). The machine is a
Ryzen 7 7800X3D (Zen 4: 32 KiB first-level caches, 1 MiB second level a core, 96 MiB third level).

- `tools/perf-record-run.sh <folder>` waits for the game of a harness run and for a mark of its hand script, then
  records the process for 42 s: the three sample kinds at 5 kHz each, and the render thread's counters. The render
  thread is the process's main thread.
- The recording's clock is CLOCK_MONOTONIC_RAW (`-k raw`), which is Wine's QueryPerformanceCounter in 100 ns
  ticks: a sample's time is a tick of OBVR's capture, so `tools/re/perf-pass.py <run> <perf folder>` keeps the
  render thread's samples that lie inside a `scene_pass` row of the capture's cpu_events.csv. Modules come from
  the capture's samples-modules.csv (Wine does not map a plugin's file, perf sees anonymous memory there), then
  from the process's maps; a module's functions from its link map (`--map`, `--module`, `--function`).
- `tools/measure-fight.sh <name> [keys]` is one such run of the tutorial's fight held still as Nadi plays it
  (`PERF=1` records it, `OBNG_DLL=<file>` runs another build without a deploy); `tools/machine-busy.py` is its
  test for a free machine.
- What an IBS operation sample is good for: its address is exact (cycles:u points at the instruction after the
  slow one), and it carries whether the operation is a load or store, whether it missed the data cache or the
  TLB and for how long, whether a branch was mispredicted, whether the instruction is microcoded, and two
  counts of cycles - from the operation's tag to its completion (its own delay) and from completion to retire
  (waiting behind older operations). A stalled instruction does not get more operation samples: where
  retirement waits is read from cycles:u, why from the operation samples around it.
- Two runs of the fight are not the same load (1 824 against 2 036 second-eye draws a frame in the two runs
  below). Compared per draw they agree: D3D9.DLL took 1.174 and 1.173 us a second-eye draw. So a module's time
  is compared per draw, with D3D9.DLL as the control.

## The tutorial's fight, the routes as played (measured 2026-11-24)

Run obng-profile-prison-fight-hold/20261124-151755 (OBNG.dll 7a21897b, OBVR.dll md5 d5dad000, Linux, the stand-in
headset at 72 Hz), 42 s from the mark h01, 3 012 scene passes of 7.00 ms.

**The render thread, the whole frame** (user mode, of its cycles): 38.8 % retiring, 22.6 % waiting for the front
end (14.0 % latency - instructions not there - and 8.6 % bandwidth), 32.2 % waiting for the back end (25.6 %
memory, 6.6 % CPU), 4.7 % bad speculation. 2.12 instructions a cycle. A frame is 81 million instructions and 38
million cycles, with 2.3 million first-level instruction cache misses, 342 000 second-level misses (123 000 of
them code), 126 000 mispredicted branches, 26 500 data TLB misses and 1.09 million loads that an older store
blocked (`ls_bad_status2.stli_other`).

**Inside the scene pass, by module** (ms a frame by the cycles): D3D9.DLL (DXVK) 2.39, Oblivion.exe 2.08, OBNG.dll
1.29, OBVR.dll 0.34, d3dx9_27.dll 0.21, ntdll.dll 0.20, FoliageAA.dll 0.14, kernel32.dll 0.14,
OblivionFrameFixes.dll 0.09, msvcrt.dll 0.08. DXVK is the largest, before the game's own code (OBVR's sampler,
at 1 kHz with a thread suspended, had them the other way round).

**Instruction fetch** (IBS fetch samples; of 1 000 fetches those that miss the first-level cache, and the mean
fetch latency in cycles): OBNG.dll 228 and 4.9, Oblivion.exe 153 and 2.6, D3D9.DLL 107 and 2.4, OBVR.dll 99 and
1.9, FoliageAA.dll 41 and 0.7. OBNG.dll has 18 % of the pass's cycles and 27 % of its fetch latency: its per-draw
code is visited between long stays in other modules and is cold each time. Second-level misses of code are rare
in the samples (1 - 2 of 1 000); the instruction TLB's first level misses for 40 - 50 of 1 000.

**Data** is not what the pass waits for: 50 - 80 of 1 000 loads miss the first-level cache, 15 - 20 the second,
and the miss latency is 0.4 - 0.8 cycles a tagged operation against 17 - 26 cycles from tag to completion.

**The slow single instructions** (IBS, tag to completion, summed; share of all modules' in the pass):
- Oblivion.exe 0x0098131A, a microcoded string copy with cache misses, 91 cycles, 1.9 %;
- `rdtsc` in OBNG.dll, microcoded, 73 - 79 cycles each: draw instancing's `DecideRecord` (every record of a pass
  list, 1.8 %) and the occlusion culler's `DecideDraw` (every draw decision, 1.1 %) - the routes time themselves
  for their summary lines, in play too; the whole draw reads the clock once more (RouteStereoDraw.cpp);
- the walk up a geometry's parents for the camera followers (`RouteDrawPrimitive`, the branch at +0x370): 140
  cycles of dependent loads, a draw;
- locked operations in D3D9.DLL on lines that miss the second-level cache (73 - 105 cycles).

## Wide loads over narrow stores: three thin wrappers inlined (class A, measured 2026-11-24)

In OBNG.dll the instruction after three loads held 22 % of the module's cycles in the pass:
`RoutedDevice::DrawIndexedPrimitive` +0x24 (10.5 %: `movups xmm0, [the draw's arguments]`), `IssueDraws` +0x35
(6.4 %: `movsd xmm0, [the record's fields]`), `EnginePorts::Slot` +0x33 / +0x7a / +0xb6 (5.6 %: `movups xmm0,
[the shader call's arguments]`). Each was a small function of its own that read, four or two fields at a time,
what its caller had just written field by field: a wide load over narrow stores, which the processor cannot
forward from the store buffer and which waits for the stores to reach the cache. With the three always inlined
(`[[clang::always_inline]]`: `IssueDraws`, `RoutedDevice::DrawIndexedPrimitive`, both `Slot`s) the values stay in
registers; same calls, same values.

| run | OBNG.dll | pass ms | second-eye draws a frame | OBNG.dll ms | us a draw | D3D9.DLL us a draw |
|---|---|---:|---:|---:|---:|---:|
| 20261124-151755 | 7a21897b | 7.00 | 2 036 | 1.29 | 0.634 | 1.174 |
| 20261124-152414 | d2ac0027 | 6.25 | 1 824 | 0.99 | 0.543 | 1.173 |

**14 % less of OBNG.dll's time a draw, 0.19 ms a frame at the first run's load** (not the 0.29 ms the three
places held: part of the wait was not theirs). The blocked loads fell from 13.4 to 11.6 a thousand instructions
over the thread. After it OBNG.dll's 0.99 ms are the eye switch 0.27, `RouteDrawPrimitive` (the whole draw, now
with its parts) 0.24, the culler's `CullDrawRenderPass` 0.07, `DecideDraw` 0.07, instancing's `DecideRecord` 0.05
and `RouteIndexedDraw` 0.04.

What stays odd, and is not explained: the first SSE instruction with a memory operand after a call into the
device returns still holds the cycles in the eye switch (+0x3a, +0xbf) and in the draw loop (+0xba2, +0xe02).
By the operation samples those loads miss neither cache nor TLB and complete in 7 - 25 cycles, but wait 130 - 200
cycles to retire: something older, in the device call's tail, is not done. No module of the game uses AVX on
that path (DXVK and Wine's DLLs have no VEX instruction at all), so it is not the SSE / AVX state change.

## Clock reads sampled, and the instancing asked only when it has something to do (measured 2026-11-24)

Two things the operation samples named, changed together (OBNG.dll f323e009, md5 1d49cae7):

- **`rdtsc` in every decision.** The occlusion culler's `DecideDraw` and draw instancing's `DecideRecord` read the
  clock twice a call for their summary lines (and the culler for its stand-down's account), the whole draw once
  more for a timer that is off in play: about 10 000 reads a frame in the fight, each microcoded. Now the whole
  draw reads the clock only with `[Route] StereoDrawTimer` on, and the two decisions read it in one frame (eye
  pass) of four, a timed frame's ticks counting for four (plugin/src/SampledTimerLogic.h, tests in
  plugin/tests/SampledTimerLogicTest.cpp). The sums are estimates from a quarter of the frames: the same over a
  summary's hundreds of frames; the stand-down judges its window of 32 passes on eight timed ones.
- **An argument block nobody read.** Every indexed device draw called `draw_instancing::RouteIndexedDraw` with the
  draw's six values as a struct - built in memory by the caller with a 16-byte load over fields written one by
  one - and the function returned at once unless a flush was replaying records or this draw was the one to learn
  a prediction from. The device port now reads two plain values itself (`DrawPathOf`, DrawInstancingLogic.h:
  replaying, the geometry to learn from) and calls `LearnDraw` or `RouteReplayedDraw` only then; the block is
  built for the replay alone. The same decisions (the learning's own tests stay in it).

Four runs of the fight in turn, the old build (A, d2ac0027) and the new (B), `tools/measure-fight.sh` with
`PERF=1`, the new build swapped in per run (`OBNG_DLL`); OBVR.dll md5 fa14e359 in all four:

| run (obng-profile-prison-fight-hold/) | build | pass ms | second-eye draws a frame | OBNG.dll | D3D9.DLL | Oblivion.exe | OBVR.dll |
|---|---|---:|---:|---:|---:|---:|---:|
| 20261124-201042 | A | 6.57 | 1 942 | 1.04 | 2.23 | 2.08 | 0.35 |
| 20261124-201335 | B | 6.58 | 2 094 | 0.87 | 2.25 | 2.09 | 0.42 |
| 20261124-201627 | A | 7.11 | 2 172 | 1.05 | 2.53 | 2.14 | 0.41 |
| 20261124-201920 | B | 6.59 | 2 065 | 0.81 | 2.23 | 2.15 | 0.44 |

A draw (us, the mean of the two runs): OBNG.dll 0.509 -> 0.404 (-21 %), D3D9.DLL 1.157 -> 1.077 (-7 %), OBVR.dll
0.184 -> 0.207 (+12 %), Oblivion.exe 1.028 -> 1.020 (the control), **the pass 3.33 -> 3.17 (-4.8 %): about 0.3 ms
a frame at 2 100 draws** (0.27 - 0.35 against a line through the two A runs; two runs a side).

**Time moves across the module borders.** cycles:u charges a wait to the instruction after the slow one. OBNG.dll's
last instructions before a device call are followed by OBVR's hook and then DXVK, so a wait OBNG.dll caused was
partly booked there: with the change D3D9.DLL fell and OBVR.dll rose although neither was touched. A module's own
column is not the measure of a change in it; the sum over the modules on the call path (OBNG + OBVR + D3D9: 1.850
-> 1.688 us a draw) or the pass per draw is. The 0.19 ms of the inlining above were OBNG.dll's column alone and may
understate it the same way.

OBNG.dll's 0.81 ms after it (run -201920): the eye switch 0.27, the whole draw 0.10 (0.24 before), the culler's
`CullDrawRenderPass` 0.07 and `DecideDraw` 0.03 (0.07 before), instancing's `ReadFactsUnguarded` 0.05 and
`DecideRecord` 0.02 (0.05 before), the skinned draw 0.03.

The instancing's replay path does not run in the fight (nothing is grouped indoors). Checked on the Gold Road with
the new build (obng-profile-gold-road-single-dreamair/20261124-202353): every group of two or more drawn instanced
in every window (4 332 of 4 332 in the busiest), no fallback of any kind, as with the build before (-141901).

## Anvil's harbour, where a draw's time goes (measured 2026-12-01)

Run obng-profile-anvil-harbour/20261201-112010 (OBNG.dll e43ba707, as played: culler mode 2, draw instancing 2, the
one pass; Linux, the stand-in Dream Air at 90 Hz), perf from the mark `stood` for 27 s: the eight headings, 2 327 scene
passes of 3.82 ms (the capture: scene pass 3.80 ms median, the pose wait 3.9 ms mean - about 7.2 ms of work a frame of
11.1). About 1 200 engine draws a frame (the stereo draw's line: ~950 whole, ~170 strips, ~50 skinned, ~25 particles),
each two device draws, plus ~350 instanced device draws.

Oblivion.exe's functions are named by a link map made from `re/symbols/tes4decomp.csv` and rea-all's function starts
(`--map`; the map stays out of Git like the csv).

**By module inside the scene pass** (ms a frame): Oblivion.exe 1.47, D3D9.DLL (DXVK) 1.07, OBNG.dll 0.59, kernel32 0.17,
OBVR.dll 0.15, ntdll 0.11, the rest 0.26. A draw: about 1.2 us in the engine, 0.9 us in DXVK, 0.5 us in OBNG.

**The engine's 1.47 ms has no hot spot**: the largest function is NiBound::WhichSide at 0.087 ms. Grouped (derived from
the top 40): Gamebryo's state handling (NiD3DRenderState / NiD3DTextureStage(Group) / NiDX9RenderState, set and
compare render, stage and sampler states, textures) about 0.30 ms; the one pass's setup (SetupTransformations,
UpdatePipeline, SetLight3x, EnableConstantsForPass, PreProcessPipeline, NiD3DSCM_Vertex::SetDefinedConstant,
SetShaderConstants, SetupShaderPrograms) about 0.15 ms; culling and accumulating (WhichSide, Cull, OnVisible,
GetProperty, RegisterObject, water culling) about 0.2 ms; RenderAlphaGeometry 0.05; a microcoded string copy
(0x009812C0, 0x0098131A, seen in the fight too) 0.03. Gamebryo's state layer already compares each state with the
one set, so the redundant calls are filtered before DXVK - its cost is the filtering itself.

Derived: a rebuilt draw path (one lean submission with its own state cache, the engine's layers and OBNG's hooks in
one) could at best take the engine's state and setup share (about 0.45 ms) and a part of DXVK's - in the order of
0.5 - 1 ms a frame here, for a large rebuild. Not the structural win hoped for; the per-draw cost is spread thin.

**OBNG.dll's 0.59 ms**: the eye switch 0.10, the stereo draw 0.04 + 0.035, the occlusion culler's rectangles and
decision about 0.12, draw instancing's waiting and key about 0.09 - and its splits line 0.024 (counted in every frame;
since build 585dcda4 one frame in four).

## The harbour's device calls, counted (measured 2026-12-01, `[Probe] DeviceCallCensus`)

Runs obng-profile-anvil-harbour/20261201-115651 and -120104 (OBNG.dll 6fa0b0a9 / 48e30a70, as played, Linux, 90 Hz;
eight steady five-second windows). Every IDirect3DDevice9 method and the buffers', textures', surfaces' and queries'
Lock / GetData wrapped (DeviceCallCensus.cpp, a thunk a slot), sorted by what a device thread of its own would do with
the call (DeviceCallCensusLogic.h).

**A frame on the render thread** (the steady windows): about 26 000 calls queued, 4 400 Get*s of the state, 560 - 600
objects handed out, 100 locks with DISCARD / NOOVERWRITE, 75 - 78 locks in place, about 620 reads. Other threads: none
(0.0 a frame). Of the reads 590 are the culler's `Query::GetData` (OBNG) - polled from a ring of batches, a "not yet"
is accepted, so a queue need not drain for them - and 28 - 31 `TestCooperativeLevel` (Oblivion.exe, answerable without
the device). What would really wait: 101 - 107 `VB::Lock` and 73 - 78 `IB::Lock` without DISCARD / NOOVERWRITE from
Oblivion.exe.

**The commonest calls and who makes them** (a frame): SetVertexShaderConstantF 6 615 (engine 83 %), DrawIndexedPrimitive
2 571 (OBNG: the stereo draw's two a draw), **GetViewport 2 549 (OBNG 100 %)**, **SetTransform 2 188 (OBNG 88 %)**,
SetTexture 2 164, SetPixelShaderConstantF 2 061, **SetViewport 2 008 (OBNG 98 %)**, **GetVertexShaderConstantF 1 895
(OBNG 100 %)**, SetStreamSource 1 571, Query::Issue 1 174 (OBNG), SetIndices 1 158, **SetStreamSourceFreq 826 (OBNG)**,
SetRenderState 823, DrawPrimitiveUP 582 (OBNG, the culler's rectangles), SetVertexShader 538.

Derived:
- **A device thread in front of DXVK (backlog lever a1) is not worth it.** The waits are few, so it could be built,
  but DXVK's d3d9 side already is a recorder in front of its own `dxvk-cs` thread: its 1.07 ms in the harbour are
  about 35 ns a call over some 30 000 calls. A queue of OBNG's in front would record the same calls at a cost of
  the same order and save the difference only.
- **About half the device calls are OBNG's own**: the stereo draw's eye switch (two viewports, the view constants
  read and written, the transforms, two draws a draw), the culler's queries, the instancing's frequencies - some
  13 000 a frame besides the draws. One draw for both eyes (lever b) takes most of them; the cheap part without it:
  GetViewport answered from OBNG's own copy, SetStreamSourceFreq only when it changes, SetTransform only where a
  fixed-function draw reads it - about 5 000 calls, at 35 ns about 0.2 ms (a pea).

## Dream Air stand-in at 90 Hz on Steam Deck (2026-12-29)

**Measured.** AMD Custom APU 0932. Exclusive headless slots, no SteamVR,
OBVR 16f19d0903a2b857, OBVR.ini 93178bc12b9f1cde, OBVRHarness,
4036x3376 **per eye**, IPD 63 mm. All three passed. A has no OBNG.
B and C use 4ee22ba b1e9f0df4362a550 with the checked full-rate
profile 9c49edddf44c41ad, with the original loading animation.
[The script](../tools/hand-scripts/obng-woods-native.txt) cb0cf43a1b55fa17
sets a noon exterior view, dual every frame, late wait. C differs
only in SinglePassStereo=1 (c8f2939cb416db0a). No lowered scene options
between runs. These are **requested** high-detail settings, not proof
of every slider or of the pixels. Grass end/fade/size in the log were
8000/7000/80. The other game INI overrides for reproduction

- LOD fLODFadeOutMultActors/Items/Objects 15, fLODMultTrees 2.
- Display shadows, actor and self shadows, shadows on grass, equipped
  torches and canopy pass on, 10 actor shadows inside and out,
  shadow filter 2 and map resolution 1024, iTexMipMapSkip 0,
  fSpecularLOD1/2 1000/1300, iMultiSample 0. BlurShaderHDR HDR on.
- Water hi-res and reflections on including actors, misc, statics and trees.

**Measured.** [Stereo reader](../tools/bench/frames/stereo.py) 264e4c0
`forest:finish --duration 28`, all whole beats in seconds 3–31.
Profiler starts before the script and the first capture ended before
finish. No extrapolation. Each beat includes two ready eye copies.
Table times are ms. Work excludes the next simulated pose wait.
Intervals include it. All beats exceeded 11.111 ms, with or without wait.

| Run (slot 1) | Passes | Beats | Work mean / p95 / p99 / worst | Interval mean / worst | Scene CPU mean / worst | Scene GPU mean / worst | Copies GPU mean / worst |
|---|---:|---:|---|---|---|---|---|
| A 20261228-235627 | 2 | 443 | 57.945 / 66.151 / 70.606 / 219.923 | 63.030 / 222.217 | 31.347 / 115.220 | 58.076 / 70.929 | 2.108 / 2.429 |
| B 20261228-235904 | 2 | 424 | 60.393 / 69.926 / 74.301 / 80.481 | 65.933 / 88.892 | 31.379 / 48.915 | 61.255 / 72.160 | 2.060 / 2.383 |
| C 20261229-000130 | 1 | 430 | 59.457 / 67.955 / 69.937 / 70.662 | 64.987 / 77.786 | 21.553 / 36.227 | 59.591 / 70.898 | 1.944 / 2.110 |

**Measured.** Grass node patches 76 / 77 / 77 at the view marks.
Outside the selected window GPU queries still pending at capture end
16 / 16 / 12. B's final instancing summary reported 1,274.1 records
and 0.690 ms per frame with zero groups drawn. These counters cover
their own summary window. **Derived.** The one-pass path cut the CPU
span for the scene against B, but device time still exceeded the budget
by a factor of five. Neither mean beat improved on A. GPU timestamps
measure elapsed time and can include queue gaps. CPU and GPU overlap.
**Unverified.** Cause of the one-patch difference, temperature drift,
pixel equivalence, compositor performance and generality beyond this
device. Do not select a default on these three single runs.

### Which passes consumed device time in the native forest

**Measured.** Four more exclusive slot 1 runs, 2026-12-29 local,
same native script and quality as above (see the position check below). All passed. To reproduce,
change GpuTiming to 0 and CaptureSeconds to 63 in obng-woods-native,
SinglePassStereo 0 / 1 (scripts ece3ba123e0c69c3 / c2734d3cfe0988f9).
Checked profile 9c49edddf44c41ad plus Route DrawReject=1,
Probe GpuPasses=1, GpuPassesEvery=4, Log SummaryEverySeconds=5.
Before 098b3cf af01d2454b0ed388, after 7232f67 bdba586930f8102f.
Reader 305ac3f, `tools/re/gpu-summaries.py RUN --pass-lists --from
forest --to finish --settle 3`. Six whole windows per run.

**Read.** GpuPassTimer samples the actor shadow step 0x004073D0.
The next step closes the current span. The old six-slot ring aged
pending answers on every step, even when no new query was needed.
7232f67 polls with GetData flags 0 on each step but expires a slot
only after six more sample opportunities. No extra queries, GPU
flush or waiting loop. Summary ticks delimit readback windows.
Submissions can precede them. 54abbc8 also suppresses draw timings
before calibration, previously seen as 423,162.407 ms for a record
step in the first summary of 235904. Exclude that summary.

**Measured.** Device ms per ready sample, weighted by readbacks.
Pass columns sum the reported top 20 entries across finishes by ID
and class. These are lower bounds if a smaller entry falls out of the
list. No disjoint answers or table overflow. Each dual sample has a
4036x3376 main target, single-pass 8072x3376. The four-step cadence
can favor one eye. These are not whole desktop or VR frame times.

| Slot 1 | Mode | Ready / lost | Span | Grass 405 | Leaves 14 | Image space | Grass records |
| --- | --- | ---: | ---: | ---: | ---: | ---: | ---: |
| 003103 | dual before | 130 / 111 | rejected | — | — | — | — |
| 003329 | single before | 119 / 0 | 56.878 | 23.598 | 10.871 | 5.156 | 73 |
| 004044 | dual after | 232 / 0 | 29.645 | 13.671 | 4.725 | 3.163 | 73 |
| 004310 | single after | 119 / 0 | 57.425 | 25.083 | 9.797 | 5.106 | 68 |

**Measured.** Host counters at 1 Hz, 35 readings per run from
forest + 3 s through finish. Means except for the temperature peak.
No process swap. GPU memory and utilization are system-wide.

| Slot 1 | GPU busy % | MHz | Peak °C | RssAnon MiB | VRAM MiB | GTT MiB |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| 003103 | 99.6 | 1352 | 69 | 359.5 | 1015.3 | 2021.0 |
| 003329 | 99.4 | 1361 | 69 | 372.1 | 1015.7 | 2416.6 |
| 004044 | 99.4 | 1364 | 69 | 362.5 | 1015.3 | 2030.1 |
| 004310 | 99.5 | 1378 | 70 | 355.3 | 1015.7 | 2424.9 |

**Derived.** The ring change recovered samples. This is a profiler
fix. TallGrassShader 405 and SpeedTreeLeafShader 14 led the
weighted totals and appeared in all six windows of each complete run.
Together their single-pass entries account for about 61% of the
stamped span. Paired GTT differences +395.6 / +394.8 MiB agree with
+393.1 MiB (1993.6 to 2386.7) in 235904 / 000130 above.
**Unverified.** Attribution of memory to particular surfaces, which
eye the cadence favors, and the reason for the different grass counts.
No pixel equivalence, FPS improvement or leak follows from these means.

### Missing device summaries with all draws routed

**Read.** The UnroutedDraws diagnostic classifies device calls at
D3D9 slots 81–84. Before 9ba9e6d, Note returned on any routed call
before servicing pending summary requests. The timer only sets one
request bit. A second request before the first was consumed therefore
lost a window. Now the next top-level device call services it before
counting the new draw. No callback is installed for this probe when off.

**Measured.** 2026-12-29, forest script ece3ba123e0c69c3 and checked
profile from above, UnroutedDraws=1, SummaryEverySeconds=5,
GpuPasses off. Two exclusive native dual runs, no SteamVR, both
passed. Private diagnostics 4a60bb84668a5c45 (010117-slot1) and
50e12e115e65dcfd (011355-slot1) sampled shader state for two
image-space intervals at a summary. Both identified zero known
foliage programs, so shader identity was **unverified**. No timings
from these diagnostic DLLs. Device summaries per timer tick changed
from 3/27 to 28/28. Between forest + 3 s and finish, from 0/7 to
7/7. All seven had zero draws outside the route and 322,976–364,533
routed calls per summary. **Derived.** The recovered output answers
the coverage question for this view. It does not show whether an eye
was shaded correctly.

### The forest cell does not fix a camera pose

**Measured.** The marks of native runs 20261228-235627, 235904 and
20261229-000130 (above) have the same heading and different settled
positions. `cow Tamriel -27 -3` alone also landed at different positions
in the eye dumps. The table shows RoomFollow coordinates from the
forest and finish marks, identical within each run. All slot 1.

| Capture | Original | Dual with OBNG | Single pass with OBNG |
|---|---|---|---|
| Time | -108036.5 -8508.0 7158.5 | -108016.8 -8483.3 7107.9 | -108021.6 -8489.5 7112.5 |
| Eye pictures | -108037.0 -8513.2 7159.5 | -107966.7 -8423.2 7159.6 | -108016.4 -8481.9 7107.8 |

**Measured.** Picture runs 20261229-013829 / 014045 / 014302, same
settings and DLL as the timing trio, scripts 642a0c946dc130f7
and ed5436af9c285043, no profiler, EyeDump=1 and EyeDumpDivisor=2.
All PASS. Inspected both 2018×1688 forest eye images in each pair.
The road, central tree, distant hillside and near flowers appear in
both eyes. The foreground log moved substantially. The three end
counts were 76 / 80 / 80 grass patches. GPU samples 004044 / 004310
ended at -108014.6 -8495.1 7115.4 and -108016.8 -8483.0 7108.5.

**Derived.** Treat the earlier native costs as workload sizes. The
different views preclude attributing their differences to OBNG or to
single pass. [Check both marks](../tools/bench/frames/pose.py) before
comparing runs. **Unverified.** Exact pixel or depth equivalence.
Neither a headset inspection nor a compositing test ran.

### Foliage programs and blend order at native resolution

**Measured.** 20261229-014616-slot1, 05bc28c with a private variant
of UnroutedDrawProbe, DLL 41e16a820945bd98, INI 9c49edddf44c41ad,
UnroutedDraws=1 and a five-second summary. Same native quality and
stand-in, GPU timing off. Script a425b924e515efc8 added setpos
-108037 -8513 7180 and setangle x 0 at placed. PASS. The feet
settled at -108065.8 -8504.5 7109.2, 79 patches at both marks.

**Read.** Package 017 in the isolated game. Count texld instructions
in the pixel programs. Identify live shader objects by FNV-1a of
exactly GetFunction's byte count. Ask for the length first. Two
earlier private captures with a fixed capacity did not establish the
byte count and cannot identify the programs.

**Measured.** Two image-space intervals after each summary request,
27 reports including startup, no overflow or failed render-state
read. The intervals can split a pair of views. The final window
contained 4,671 inspected draws. These are counts, without timings.

| Program | Pixel / vertex hash | Texture reads | Last window draws / primitives | Alpha, blend and depth |
|---|---|---:|---|---|
| GRASS2004 | F0AA0186 / 63FE1FDC | 3 | 146 / 428,440 | greater than 10, source alpha and inverse source alpha, write, less or equal |
| GRASS2002 or DISTLOD2001 | A52CA0FD / 81F99A35 | 1 | 102 / 28,668 | greater than 10, blend off, write, less or equal |
| STLEAF2001 | 065ECAFC / A5CFC642 | 1 | 566 / 176,336 | greater than varying reference, blend off, write, less or equal |
| GRASS2006/7/8 | DC4EE346 / 32B29F33 | 10 | absent | greater than 10, destination colour and zero, no write, less or equal |

**Measured.** The ten-read program occurred in windows 23 and 24
only, 47 and 46 draws. All 22 state rows for GRASS2004 showed
blending and depth writes. **Derived.** Reordering blended draws
can change the result. A depth prepass can also suppress a colour
already contributing behind the front fragment. Preserve both the
draw order and the shadow draws. **Unverified.** Exact attribution
of pass time to any one program. The program and GPU query probes
did not run together.

### Moving a grass discard before shadow reads, 2026-12-29

**Read.** The stock GRASS2004 program (652 bytes, FNV-1a F0AA0186
above) selects 0 or 1 using the sign of c3.x minus the diffuse alpha
and then applies a fade. Its two shadow texture reads precede this
diffuse read with independent coordinates. The [D3D9 texkill rule](https://learn.microsoft.com/en-us/windows/win32/direct3dhlsl/texkill---ps)
discards negative tested components. The
[fixed alpha test](https://learn.microsoft.com/en-us/windows/win32/direct3d9/alpha-testing-state)
with GREATER rejects a final alpha of zero at any reference.

**Derived.** Class A experiment on e361922. At an indexed draw in
the unrouted draw probe match this shader and require enabled alpha
test with GREATER. Move the same diffuse lookup first. Compute the
sign test in free r1 with the same subtraction and compare, kill on
the zero branch, and preserve the original instructions computing
all surviving pixels. No change to the threshold, fade, texture
inputs, geometry, draw order or sample count. This saves work only
if the GPU can actually skip the dependent work. The probe checks
the bound shader on every indexed draw in both arms. It holds a
shader reference through exit and is unsuitable for release.

**Measured.** clip_verify 20261229-021318-slot1, 2a30d248b6c4f717,
clear-gpu 6432a8c7caa8be74, headset check passed. Of 223,553 eligible
draws in completed summaries the first 64 were drawn twice against
the same clear colour with blending in an isolated 880x736 HDR
target (format 113, eight bytes per pixel), no depth, stencil or
scissor. State restored before the real draw. All 41,451,520 pixel
pairs compared byte equal. 48 draws had pixels differing from the
corner, 1,021,749 such pixels in total. No refusal or API failure
reported. The sample starts before the timed forest mark. It does
not verify arbitrary other drivers, assets or alpha-state combinations.

**Measured.** Exclusive paired order ABBA, A = matched and drew the
original (6660b4016ea55a29), B = substituted then restored at every
eligible draw (dc11adb600237e27). Checked INI 9c49edddf44c41ad,
UnroutedDraws=1, summary every 5 s, clear-dual eab259f617c97848. As above, Dream Air
stand-in 4036x3376 per eye, dual at 90 Hz, without SteamVR. After
the cell transfer the script also set player position to
(-108145, -8610, 7210) at placed and X angle to zero.
`stereo.py RUN forest:finish --duration 28`, first three seconds
excluded. Slot 1 on 2026-12-29. Times in ms, mean / p95 / p99 / max.

| Mode and start | Patches | Eligible draws in log | Frames | GPU scene | Work | Interval |
| --- | ---: | ---: | ---: | --- | --- | --- |
| A 025818 | 77 | 222734 | 450 | 57.575 / 63.421 / 64.982 / 67.424 | 56.987 / 65.470 / 68.144 / 70.886 | 62.148 / 66.673 / 77.778 / 77.781 |
| B 030043 | 79 | 228011 | 433 | 59.982 / 66.125 / 67.843 / 70.222 | 58.949 / 68.190 / 70.815 / 72.682 | 64.537 / 77.779 / 77.784 / 77.797 |
| B 030309 | 79 | 227023 | 449 | 57.577 / 62.555 / 63.773 / 64.585 | 56.684 / 65.127 / 67.616 / 76.115 | 62.212 / 66.673 / 77.780 / 77.783 |
| A 030534 | 78 | 234820 | 449 | 57.603 / 62.259 / 63.927 / 66.217 | 56.734 / 64.777 / 67.738 / 69.329 | 62.262 / 66.671 / 77.779 / 77.779 |

**Measured.** Four headset checks passed. All 1,781 intervals and all
1,781 work samples missed 90 Hz. Substitutions matched the eligibility
counts in both B runs. Zero refusals or errors reported. The A1 to B1
pair failed the 0.2 position tolerance, by 0.4 in X and 0.5 in Y.
B2 and A2 passed the pose check, both at (-108136.6, -8619.7, 7110.4)
on the ground, direction (-0.978, -0.208, 0). One patch difference
remained. No equal-patch, equal-pose control here.

**Derived.** The closer pair changed mean GPU scene time by 0.026 ms.
B2 and B1 differed by 2.405 ms themselves. No demonstrated gain.
Keep the shader unchanged. **Unverified.** Whether the compiler
or hardware executed both shadow lookups on discarded pixels.

### Full resolution eye images with a stock repeat, 2026-12-29

**Measured** using [fixed_view.py](../tools/bench/fixed_view.py) e879d30
with `--eyes` (8971aee3b1c90944) or `--eyes --single` (e6ac6cb8fb15c8e2).
Isolated exclusive slot 1, same high detail forest as above, stand-in
4036×3376 per eye, 90 Hz, IPD 63, no SteamVR. All four passed. OBVR
16f19d0903a2b857, OBNG aa06a5a DLL 118ed0cf38f3f754 with full-rate
INI 71e5cabd9321a055 in B and C only. C reported the single-pass route
taking the two eyes. A and D have no OBNG. Dump divisor 1, both PNGs
at the forest mark checked at 4036×3376. No timing data used.

| Run | Path | Foot Y | Eye Y | Grass patches |
| --- | --- | ---: | ---: | ---: |
| A 043556 | Original dual | -8618.7 | -8618.0 | 77 |
| B 043844 | OBNG dual | -8619.6 | -8618.8 | 77 |
| C 044120 | OBNG single pass | -8619.3 | -8618.5 | 79 |
| D 044355 | Original dual | -8619.4 | -8618.6 | 77 |

**Measured** all directions (-0.978, -0.208, 0). B and D pass the
0.2 position gate with equal patch counts. The four together fail it.
Both eyes show the near tree, rocks, red tree, mountain outline and
dense foreground at preview scale. The nearest grass differs even
across A and D. SSIM below uses FFmpeg `format=gbrp` on each original
file, then `ssim` (All), and repeats with `crop=iw:ih/2:0:0` or
`crop=iw:ih/2:0:ih/2` on both inputs before comparison. No scale,
image registration, eye mixing or masks.

| Pair | Left, full / top / bottom | Right, full / top / bottom |
| --- | ---: | ---: |
| A-D | .401 / .656 / .146 | .387 / .631 / .144 |
| A-B | .404 / .665 / .142 | .390 / .638 / .142 |
| A-C | .428 / .690 / .165 | .422 / .676 / .168 |
| D-B | .454 / .753 / .155 | .449 / .737 / .160 |
| D-C | .447 / .738 / .155 | .438 / .717 / .159 |
| B-C | .424 / .693 / .155 | .415 / .670 / .160 |

**Derived** the foreground dominates the discrepancy even in the stock
repeat. Camera drift and [random draws in grass generation](../docs/subsystems/grass-fade.md#preparing-the-terrain-for-grass)
at 0x004EABD4 and 0x007C5000 confound an across-process pixel check.
**Unverified** pixel equivalence, stereo comfort, other weather, custom
shaders and other mods. These pictures rule out a missing eye or an
entirely absent foreground here. They cannot certify the renderer.

## Keep disabled eye tracing out of the draw, 2026-12-29

**Read** 1.2.0416, independently NiDX9Renderer.h at PC1.2.1.
DrawPrimitive 0x007672F0 reads the shader candidate at geometry
+0xBC at 0x007672FF. DrawSkinnedPrimitive 0x00767520 does so at
0x0076755A. The direct entries Do_OnlyRenderShape 0x007694F0 and
Do_OnlyRenderTristrips 0x00769700 read it at 0x00769542 and
0x00769766. The direct names correspond to the earlier OBNG
DrawShapeDirect and DrawTriStripsDirect labels.

**Read** OBNG before c735047. In the 32-bit release object for
RouteStereoDraw, RouteDrawPrimitive +0x1F26 and RouteDrawSkinned
+0xA54 read geometry +0xBC again when geometry was non-null.
These post-draw reads preceded the call to FinishTrace, even for
a disabled or incomplete register trace. Only inside that call
did the trace test its four flags. Both direct entries already
had the candidate and also entered FinishTrace.

**Measured** desktop actor statistics experiment 20261228-233916-slot1
(255cefe, 47ed6febfd13ba28, b0c4a9f95b29ebcc). StereoTraceConstants=0.
Sum of the 232 intervals between stereo draw counter resets,
6,130,503 whole draws, 3,980,530 skinned draws, 3,154,608 direct
shapes, 2,692,140 direct strips and no eye switch. **Derived**
15,957,781 calls to the finishing helper with no possible trace,
10,111,033 cases with the conditional candidate read. This is a
count of opportunities. It does not show the cost of each load
or a stale geometry pointer in play.

**Derived** c735047, class A observer change. The draw's settings,
eye data and camera-follower check now guard the frame query. Wait
for all three register snapshots before accessing the shader or
calling the finishing helper. No draw or switch is skipped.

**Read** c735047 Release object. A single comparison with 0x01010101
checks the four flags. For a disabled or incomplete trace, whole
+0x1F46 jumps past both the load at +0x1F4F and the helper.
Skinned +0xA85 skips +0xA8E and its call. Direct shape +0xAEE and
direct strips +0xB2E skip their respective calls.

**Measured** EyeConstantsTraceLogicTest, Clang -m32 and x64 GCC
ASan/UBSan, covered all 128 combinations of configuration, eye
data, follower, scheduled frame and snapshot flags. The insertion
tests for render_probe.py found both measurement scopes and all
nine slot sites after the change.

**Measured** on c735047, 20261229-070108-slot1 PASS, exclusive
Deck run, no SteamVR. [Final C inputs](../docs/engine-results-2026-12-29.md#reproduce-the-final-comparisons)
with `fixed_view.py --single` (1a1523351ffadce2). Dream Air
stand-in, 4036×3376 per eye, 90 Hz, IPD 63 mm. DLL
1cbd16157c8cd585, INI fe84cb481590d2aa, StereoTraceConstants=1,
HitchWatch=95, HitchWatchFrom=75, SummaryTimer=1 and
SummaryEverySeconds=10. A functional run only.

**Measured** OBVR reported a side-by-side 8072×3376 frame, plan
2 and a successful handoff of the eyes. Thirteen summary windows
counted 3,325,255 eye switches. There were twelve distinct
shader-class/pass records, five whole, five direct and two skinned.
This includes the zero class field on areaEffectFlat02:0.
Each record showed at least one changed register in c0..c47,
then no difference after switching back. Direct terrain
0x00A90634 pass 0, Block (3, 0), changed c0. Skinned arms
0x00A941AC pass 1 changed c1. No unchanged-register warning.

**Derived** these observations exercise the enabled path, including
the [earlier terrain issue](../docs/subsystems/single-pass-stereo.md#the-second-headset-look-and-the-carried-registers-2026-11-06).
The trace samples every sixteenth single-pass frame and limits
its messages by class and pass. Twelve lines do not account for
every draw. **Unverified** equivalence of final pixels, custom
shaders, physical headset performance or a frame-time change
caused by this guard.

## Native dual stereo on three builds, 2026-12-29

**Measured** [release matrix and exact settings](../docs/engine-results-2026-12-29.md#reproduce-the-final-comparisons)
on Steam Deck, slot 1, high-detail overrides, 4036×3376 per eye,
90 Hz and 63 mm IPD. Dream Air stand-in, no SteamVR. One game at
a time, with sound. Dual pass, late pose wait. The script sets the
player position, angle, weather and in-game hour after the cell load.
Keep these results separate from the single-pass device breakdown.

**Read** [stereo.py](../tools/bench/frames/stereo.py) 5901065
`RUN forest:finish --duration 28` starts three seconds after forest.
Require both ends of a pose interval inside the window, consecutive
IDs, two scene passes with a copy per eye, world submission and
valid paired device queries. CPU work goes from pose wait end until
the next wait starts. It includes driver stalls. The pose interval
extends through the next wait. GPU scene time sums the two passes.
The CPU and GPU clocks overlap. Do not add them together.

**Measured** A1 B1 C1 C2 A2. A is the game without OBNG, B is
866c552, C is c735047. After losing the driver of the first A run
at 074058, excluded that attempt and retained reverse order for A
and C. B is a single observation. All five passed. The recorded controls agree
for A1 B1 C1 and for the reversed series A1 C1 C2 A2. Export completed before
finish in every run. Each capture had 16 GPU samples pending at
stop, all outside the selected beats. All 2229 work samples and all
2229 intervals exceeded 11.11 ms. Every interval exceeded 1.5 periods.
Pool complete intervals within each build. Rates use the reciprocal
mean pose interval and describe only the stand-in.

| Arm and CET | Beats | Work mean / p95 / p99 / max ms | Interval mean / p95 / p99 / max ms | Beats/s |
| --- | ---: | --- | --- | ---: |
| A1 074215 | 443 | 57.684 / 67.099 / 70.600 / 75.471 | 63.105 / 77.777 / 77.781 / 77.803 | 15.85 |
| B1 074438 | 434 | 58.598 / 67.275 / 70.439 / 72.101 | 64.439 / 77.779 / 77.784 / 77.860 | 15.52 |
| C1 074659 | 448 | 56.663 / 65.290 / 68.012 / 100.939 | 62.326 / 66.674 / 77.778 / 109.347 | 16.05 |
| C2 074920 | 453 | 56.279 / 64.800 / 67.542 / 101.123 | 61.688 / 66.672 / 77.781 / 111.110 | 16.21 |
| A2 075141 | 451 | 56.912 / 65.301 / 70.291 / 211.262 | 62.060 / 66.674 / 77.780 / 222.220 | 16.11 |
| A pooled | 894 | 57.295 / 66.569 / 70.600 / 211.262 | 62.578 / 66.754 / 77.781 / 222.220 | 15.98 |
| C pooled | 901 | 56.470 / 65.009 / 67.854 / 101.123 | 62.005 / 66.674 / 77.780 / 111.110 | 16.13 |

**Measured** each scene pass on its own exceeded an entire 90 Hz
budget even before the two copies. Minimum individual pass 25.765 ms.
The first scene pass is followed by the eye 0 copy, the next by
eye 1. The logged device interval can include queue gaps.

| Arm and CET | Both scene passes GPU mean / p95 / p99 / max ms | Left / right GPU means | Copies GPU mean / max | Both scenes CPU mean |
| --- | --- | --- | --- | ---: |
| A1 074215 | 58.477 / 63.805 / 65.243 / 66.562 | 29.393 / 29.084 | 2.038 / 2.292 | 32.666 |
| B1 074438 | 59.877 / 65.196 / 66.348 / 66.619 | 30.146 / 29.730 | 1.963 / 2.316 | 29.468 |
| C1 074659 | 57.671 / 62.591 / 64.146 / 65.049 | 29.003 / 28.668 | 2.011 / 2.432 | 30.536 |
| C2 074920 | 57.020 / 61.441 / 62.798 / 64.583 | 28.728 / 28.292 | 2.030 / 2.341 | 30.284 |
| A2 075141 | 57.316 / 63.004 / 64.833 / 71.177 | 28.794 / 28.522 | 2.001 / 2.178 | 32.583 |
| A pooled | 57.891 / 63.323 / 65.243 / 71.177 | 29.091 / 28.801 | 2.019 / 2.292 | 32.624 |
| C pooled | 57.344 / 62.049 / 63.884 / 65.049 | 28.865 / 28.479 | 2.020 / 2.432 | 30.409 |

**Measured** eye positions at both bounding marks, number of patches
below the Grass node and host data from the same 28-second window.
VRAM is the sampled device total. The five-run pose check
fails its 0.2 unit limit. The largest spread along the first axis
at the feet is 2.2 units, from −108139.0 to −108136.8. Neither
original run passes the position check against C. B1 and C1 agree to the recorded tolerance and
both show 78 patches at the marks. C2 passes the position check
against B1 and C1 but shows 77 patches. Matching the pose alone
does not establish identical draw lists.

| Arm | Eye at forest | Eye at finish | Patches | Host samples | Busy mean % | Peak RSS / VRAM MiB |
| --- | --- | --- | --- | ---: | ---: | ---: |
| A1 | -108133.9 -8618.3 7221.4 | -108133.9 -8618.3 7221.4 | 78 / 78 | 28 | 99.39 | 472.79 / 1013.86 |
| B1 | -108133.2 -8618.6 7221.5 | -108133.1 -8618.6 7221.6 | 78 / 78 | 28 | 99.43 | 484.94 / 1013.87 |
| C1 | -108133.2 -8618.6 7221.5 | -108133.1 -8618.6 7221.5 | 78 / 78 | 28 | 99.46 | 488.91 / 1015.50 |
| C2 | -108133.2 -8618.6 7221.5 | -108133.1 -8618.6 7221.5 | 77 / 77 | 28 | 99.50 | 502.91 / 1015.49 |
| A2 | -108135.4 -8617.2 7221.2 | -108135.3 -8617.2 7221.2 | 78 / 78 | 28 | 99.61 | 466.08 / 1013.66 |

**Derived** the stand-in was device limited in this view. The C
scene mean alone was 57.344 ms, 5.16 times the 90 Hz period,
with 46.23 ms above budget before eye copies. Across the two C
runs the time after Present averaged 8.125 ms and exceeded 11.11
ms by itself on 67/901 beats. The two 101 ms work peaks occurred
in different phases. B1 to C1 improved mean work by 1.935 ms
while the worst increased by 28.838 ms. Only one B observation
and no identical five-way pose. Keep this as a workload profile.
**Unverified** an OBNG FPS gain, the cause of the two peaks and
performance on an actual headset or with reprojection.

**Measured** [profiler span check](../tools/bench/frames/stereo.py).
In C1 the longest work was at forest +26.9689 s, ending Present
ID 652. QPC 763925740653 through 763926750040. The two scene
CPU spans were 40.664 and 30.997 ms. Present took 4.375 ms.
Time through its end was 78.801 ms, with 22.138 ms more until
the next pose wait. The device reported 63.476 ms for both scenes
and 2.252 ms for the copies. All selected GPU queries were ready.
Adjacent work samples were 81.800 and 58.166 ms. The two enclosing
one-second host samples had the same process read counter, 671744
bytes. The longest work samples of A1 and B1 had
23.928 and 25.592 ms in the two CPU scene spans and 33.883 and
35.082 ms in Present (IDs 504 and 430). These are different
distributions of time on the calling thread.

**Measured** C2's longest work interval was at forest +5.4227 s,
ID 311, QPC 765119604350 through 765120615579. Of 101.123 ms,
47.740 were through Present and 53.383 followed it. Scene CPU
spans summed to 27.194 ms. Present took 19.695 ms. Scene queries
totaled 58.674 ms on device, copies 2.079 ms. Adjacent work
samples were 69.614 and 34.876 ms. The two surrounding host
samples again had the same process read counter, 753664 bytes.

**Derived** a long CPU scene span can include waiting for the
device. The extra C1 time cannot be assigned to scene traversal,
a shader or disk access from these measurements. The per-second
host observations cannot resolve a single 101 ms frame.

**Measured** A2's longest work interval was at forest +27.2335 s,
ID 706, QPC 766772216539 through 766774329158. Of 211.262 ms,
94.059 were through Present and 117.203 followed it. Scene CPU
spans summed to 90.861 ms, the two GPU passes to 55.366 ms. The
next device sum was 71.177 ms. Host read bytes changed by 24576
across the two sample intervals touching this beat. The capture
ended 7.497 s after this work. The separate original pilot
20261228-235627 with script cb0cf43a1b55fa17 had its longest work
at forest +26.2759 s, ID 672, 219.923 ms, with 96.182 ms after
Present. That capture ended 8.454 s after this work. Its position
differs and it contributes no beats to the tables.

**Derived** the recorder's final export occurred too late to explain
these two stalls. Check the update and scene calls around the same
time in a new run with stacks. **Unverified** a common cause.

## Desktop forest with three builds, 2026-12-29

**Measured** [release controls](../docs/engine-results-2026-12-29.md#reproduce-the-final-comparisons)
A original, B 866c552 and C c735047. One 1280×800 desktop run
each in that order. Script 9fcfa68dcd23481b, observer fda64c146b060421,
24-second hold. Keep complete non-menu intervals from three seconds
after forest up to finish. Use `frames.py RUN forest:finish --size
1280x800 --allow-missing-eyes`. This is a desktop workload with its
own INI and resolution. Do not mix with the stereo measurements.

**Measured** Recorded input and host controls agree. All three scripts
completed with only the three missing desktop headset messages.
Each row reports one location and one run.

| Arm and CET | Frames | Mean / p95 / p99 / worst ms | FPS | Over 60 Hz | Swap / rest mean ms | Active / targeting | RSS mean MiB |
| --- | ---: | --- | ---: | ---: | --- | --- | ---: |
| A 075405 | 2612 | 8.034 / 9.113 / 11.382 / 15.017 | 124.47 | 0 | 4.329 / 3.705 | 0..0 / 0..0 | 414.95 |
| B 075536 | 2669 | 7.862 / 8.866 / 11.198 / 15.522 | 127.19 | 0 | 4.255 / 3.608 | 0..2 / 0..0 | 440.64 |
| C 075705 | 2790 | 7.522 / 8.292 / 10.132 / 13.663 | 132.95 | 0 | 4.264 / 3.257 | 0..0 / 0..0 | 471.62 |

**Measured** At forest and finish all three arms reported feet at
−108139.0 −8618.0 7109.9, standing eye height 111.5 units
and 62 patches. No player targets. A and C recorded zero active
combatants, B recorded zero to two. The three mean device busy
samples were 70.57%, 60.86% and 55.38%. No process swap observed.

**Derived** All 8071 retained intervals met the 60 Hz budget. C had
a 0.512 ms lower mean and 1.354 ms lower maximum than A, with
56.67 MiB higher mean RSS. The active combatant counts in A and B already differ.
For a result on identical simulation inputs, check this variable
along with the view. A single pass per build gives no estimate of
run-to-run variation here. **Unverified** an isolated gain from the
new code or identical visible geometry.

### A per-draw depth prepass for opaque foliage, 2026-12-29

**Read.** The state capture above identifies STLEAF2001
(296 bytes, 065ECAFC), the shared GRASS2002 / DISTLOD2001 program
(452 bytes, A52CA0FD) and
GRASS2004 (652 bytes, F0AA0186). The last one blends, including
the render which has the two shadow lookups. Its draw stays
unchanged. This experiment targets the first two programs.

**Derived.** Class A hypothesis. On an indexed draw with the original
program, require alpha test GREATER, no blending, no stencil, normal
depth with writes and LESS_EQUAL, zero constant and slope depth bias
and RGB writes. Render once with colour writes disabled. Restore the
RGB mask and issue the original draw, keeping every alpha test.
The first pass finds the least passing depth for each sample.
The surviving tied samples still arrive in their original order.
No change to the vertex path, diffuse lookup, alpha reference,
texture filtering, shadows, wind, submission order or draw distance.
This can only help if avoided colour work exceeds the added draw,
state changes, transforms and alpha test.

**Derived.** For two overlapping fragments, opaque white at the back
followed by half-transparent black in front over black, the ordinary
blend produces half white. Prewriting the front depth would suppress
the white and produce black. Strict LESS can reject a fragment against
its own depth in the second pass. Reject both states. The offline
single-channel model exercised 37,050 combinations, all equal for
unblended LESS_EQUAL. Three starting depths, two background colours
and zero through three fragments, each with three depths, two colours
and three alpha values, zero failing. Both counterexamples reproduced.

**Measured.** Private diagnostic linked to the c735047 objects using
the unrouted draw probe, no installation. Verify build 7159b13f3c3539a5
in 20261229-114757-slot1 passed with dual 4036×3376 eyes, stand-in at
90 Hz and the combined asset profile. Compare one ordinary render and
one prepass plus ordinary render into an isolated 880×736 HDR target
with a cleared private depth surface. Read back 8 bytes per colour
pixel, format 113. Across 64 leaf and 64 shared-program draws there were zero
differences in 82,903,040 pixel pairs. 40 leaf and 60 shared-program draws had
pixels different from the first pixel, 178,138 and 121,978 such pixels.
No error reported. Audit draws were sampled from startup onwards.
**Unverified.** Depth-buffer bytes, complete eye equivalence, other
shaders, other drivers and all alpha-state combinations.

**Measured.** The [offline raster model](../tools/bench/test_foliage_depth.py)
passes its three tests. The performance pair used the same private
probe and state checks, INI 5ea380b3815ddfd2, program substitution
off in both, same quality settings as the [asset comparison](../docs/subsystems/mod-assets.md#combined-asset-work-at-full-simulation-rates-on-deck-2026-12-29).
The timed script 4c8f7ea585d96a2a included the second placement, no
spawn, 24 s forest to finish with the first 3 s excluded. Exclusive
slots, AC 15 W, two scene passes, no SteamVR or light mode. Same
logged feet (-108139, -8618, 7109.9), eyes (-108135.4, -8617.2, 7221.2)
and direction (-0.978, -0.208, 0), 79 grass patches at both marks.
Both harness runs passed. Values in ms, mean / p99 / worst.

| Slot 1 and DLL | Frames | GPU scene | CPU scene | Pose interval |
|---|---:|---|---|---|
| 115012 f387dc100da92b20 observe | 330 | 58.787 / 65.774 / 67.441 | 25.018 / 46.260 / 54.058 | 63.535 / 77.778 / 77.937 |
| 115230 65cfff1ed96bd922 prepass | 297 | 65.711 / 75.015 / 77.343 | 26.237 / 45.710 / 55.345 | 70.408 / 77.786 / 88.892 |

**Measured.** Cumulative counters in the last summary of the second
run showed 768,773 leaf and 152,428 A52CA0FD prepasses. All 182,718
observed GRASS2004 draws stayed unchanged. No reported API errors.
These counters include time outside the marked window.

**Derived.** Reject this per-draw prepass. GPU scene time increased
by 6.924 ms and the worst interval by 10.955 ms. The two measurements
do not isolate the cost of each program. The diagnostic held shader
references for the run and checked the device on each indexed draw.
It remains outside the player build. This test gives no support for
reducing foliage density or disabling the two shadow samples.

### Avoiding colour and shadow work at zero alpha, 2026-12-29

**Read.** Correction to the program census and depth trial above.
In the local shader package 017, GRASS2002.pso and DISTLOD2001.pso
have identical 452-byte programs. A52CA0FD alone cannot assign a
draw to either material. GRASS2004.pso and STLEAF2001.pso each
have a unique byte sequence among the 653 entries.

**Measured.** In an initial three-program test, 20261229-133642-slot1,
there were zero hits for the modified GRASS2002 (5D13AEC1), despite
176,976 hits for the original A52CA0FD up to the last summary.
The use check failed. Exclude that trial and leave both ambiguous
entries alone. **Unverified.** Which draws used which name.

**Derived.** Class A hypothesis. Keep the original draw, alpha math,
alpha test, blend, depth writes, wind, texture filtering and distance
settings. Only a final alpha of exactly zero can bypass RGB work
here. Every such fragment fails an enabled GREATER alpha test, even
with reference zero. No new threshold. No extra pass. See the
[slot package builder](../tools/bench/foliage_package.py) at 88b2171.
SHA-256 of package 017 changed from
`50d24b5b63d6b7b7b0381c4eebd8da11b467f38201dbf88d504fa8cc8e3e72cc`
to `e08b3fcd3c27910cd82ac9c49a9f702fe54878dd9fb8b5f14e58d1992bc4fadb`.
Only two entries differ.

* GRASS2004 (652 bytes F0AA0186 to 732 bytes 5D34C0AA). Move the
  diffuse read and the original add, compare and fade up. Compute
  both shadow UV gradients before [divergence](https://learn.microsoft.com/en-us/windows/win32/direct3dhlsl/dx9-graphics-reference-asm-ps-instructions-flow-control).
  Use [if_ne](https://learn.microsoft.com/en-us/windows/win32/direct3dhlsl/if-comp---ps)
  on the result to gate the two shadow reads with
  [explicit gradients](https://learn.microsoft.com/en-us/windows/win32/direct3dhlsl/texldd---ps)
  and all RGB operations. Keep original UVs, samplers and precisions.
* STLEAF2001 (296 bytes 065ECAFC to 336 bytes 6B758F1D). Preserve the
  diffuse lookup and its alpha. Gate the RGB operations only.

**Measured.** Private draw replay on c735047 objects, diagnostic DLL
e3867aab38b0ea3d, INI e9a0b156c22f141e. These are separate runs from
timings. Compare bound program bytes, count GREATER with alpha test on
and replay the first 15 eligible draws and then every 257th up to 64
per program from startup. Same draw inputs and blending, scissor off,
private cleared depth and colour, 8 bytes per pixel, format 113.
Per row below, 60 comparisons at 880×736 and four at the viewport
size, 1280×800 desktop or 4036×3376 VR. All observed hits in the
summaries qualified. No reported API errors. Of 272,639,488 pixel
pairs, zero differed. In 189 of 256 draws, at least one pixel differed
from the first pixel of its target, 5,236,864 such pixels in total.

**Measured.** On the same sampled draws a marker wrote alpha one
inside the branch. Count samples by occlusion query with alpha test
off, then GREATER zero, depth, stencil and colour writes disabled
for both counts. Counts include overlap.

| Slot 1 | Program | Hits | Pixel pairs | Nonuniform draws | Samples | Branch taken | Zero alpha |
|---|---|---:|---:|---:|---:|---:|---:|
| 133837 desktop | GRASS2004 | 162216 | 42956800 | 54 | 32157464 | 9233531 | 71.29% |
| 133837 desktop | STLEAF2001 | 671889 | 42956800 | 50 | 1712622 | 1136296 | 33.65% |
| 134008 VR | GRASS2004 | 177610 | 93362944 | 50 | 31582450 | 9146749 | 71.04% |
| 134008 VR | STLEAF2001 | 730942 | 93362944 | 35 | 498146 | 379123 | 23.89% |

**Unverified.** The fraction of GPU instructions actually skipped,
depth bytes, whole-eye equality, arbitrary drivers, mods and render
states. The diffuse lookup and grass gradients remain unconditional.
Mixed groups of pixels can still require work. A static package has
no state guard. RGB for alpha zero could become visible if a mod
disabled alpha testing. Keep this experiment confined to the harness.

#### Stock, previous OBNG and the zero-alpha branch

**Measured.** The [three-way checker](../tools/bench/frames/shader_trials.py)
and forest scripts at 8ba589e use the same
[combined asset settings](../docs/subsystems/mod-assets.md#combined-asset-work-at-full-simulation-rates-on-deck-2026-12-29).
A is the game without OBNG, B uses c735047 DLL 1cbd16157c8cd585
and all 34 asset routes in INI 801599053141a83e, C keeps B's exact
DLL and INI. No shader instrumentation in those timed runs. A and B
used a private stock copy, C changed just package 017 as above.
The comparison checked all 19 package hashes, xOBSE load order, the
other plugins and the game and render settings within each mode.

**Measured.** Steam Deck on AC, 15 W cap, exclusive parallel slots,
no SteamVR, OBVR 16f19d0903a2b857 and INI 93178bc12b9f1cde, same
DDS helper 0b45ededa2cd2ef9. Save OBVRHarness, clear noon, second
camera alignment, 8000 grass distance with fade starting at 7000,
HDR, shadows on grass and full mip chain. From forest to finish,
24 seconds less a 3 s screenshot guard. Check feet and recorded eye
coordinates within 0.2 per axis, exact logged VR direction at both
marks. The desktop trace reports eye height. Direction on desktop
is set by script. Random plant placement and actor activity can vary.

**Measured.** Desktop 1280×800 VSync off, observer fda64c146b060421,
script 3ba7edd4ce04321d. Raw harness FAIL on desktop solely for three
missing headset observations with VR rendering off. Each accepted
trace passed the desktop checks. VR 4036×3376 per eye, dual scene
passes, Dream Air stand-in at 90 Hz, IPD 63 mm, script 4c8f7ea585d96a2a,
headset checks passed. GPU time sums both scene passes excluding
the eye copies. Intervals use main loop completions on desktop and
successive pose waits in VR. No compositor or reprojection measured.

**Measured.** Pool every complete interval across one forward and one
reverse series per mode. [Individual runs](../docs/subsystems/foliage-series-2026-12-29.tsv)
include host samples. Values in ms, mean / p99 / worst. Over budget
uses 60 Hz desktop and 90 Hz VR.

| Mode | Arm | Frames | FPS | Interval | Over budget | GPU scene |
|---|---|---:|---:|---|---:|---|
| Desktop | A | 3250 | 77.450 | 12.911 / 17.320 / 80.915 | 48 | — |
| Desktop | B | 3565 | 84.978 | 11.768 / 15.165 / 20.762 | 6 | — |
| Desktop | C | 3448 | 82.160 | 12.171 / 16.258 / 24.150 | 29 | — |
| VR | A | 640 | 15.283 | 65.434 / 77.781 / 77.797 | 640 | 60.709 / 66.670 / 67.740 |
| VR | B | 644 | 15.378 | 65.028 / 77.781 / 111.110 | 644 | 60.314 / 65.382 / 67.135 |
| VR | C | 630 | 15.056 | 66.420 / 77.782 / 77.796 | 630 | 61.679 / 68.028 / 69.992 |

**Measured.** An earlier reverse desktop series lost the host trace
after one sample in C 135352. Its timing alone was 85.68 FPS,
11.672 ms mean, 32.144 worst. Exclude that whole reverse series and
repeat all three arms. Its B 135545 and A 135732 are retained in
the table as extra runs. On the repeated reverse triple, all at
60 patches, A/B/C were 76.84 / 84.51 / 82.60 FPS. Both first B and
first C also had 60 patches. First A had 61.

**Measured.** VR patch counts in ABCCBA order were 79, 77, 79, 78,
78, 77. In the 78-patch pair B and C had mean GPU scene times of
60.237 and 62.829 ms. Across the six runs the sampled device was
99.4–99.6% busy on average with mean clocks of 1249–1300 MHz.
**Derived.** The observed C minus B pooled changes are +0.403 ms
desktop and +1.392 ms VR per frame, +1.365 ms GPU scene in VR.
The slowest VR interval occurred in B, with nearly identical p99
across arms. Neither clock variation nor scene variation is removed
by matching settings. There is no demonstrated gain in either mode.

**Measured.** Extra A 140519 had 78 patches at both marks. The strict
three-way camera and patch check passed with B 134907 and C 134647.
A/B/C reached 15.056 / 15.390 / 14.801 FPS. GPU means were
61.691 / 60.237 / 62.829 ms and maxima 67.295 / 67.135 / 69.992.
This sensitivity check reuses B and C. Only the six VR runs marked
series enter the pooled results.

#### Within-scene shader changes

**Measured.** The [block probe](../tools/bench/frames/README.md#compare-both-shaders-within-one-forest)
at 31baef9 used the same 24 s scene, stock package, diagnostic DLL
abe16ac63248a325 and INI e9a0b156c22f141e. It checks shader bytes
and alpha state, sets a shader and restores it on every eligible
draw, including the control. This cost is absent from the main
series. Two complete cycles of four balanced groups per run, four
500 ms blocks per group. Trim 125 ms and 25 ms from opposite ends.
Each retained block saw both programs, no device error or refusal.
Compare each block mean to the stock block in its own group.

**Measured.** Desktop 141444 and 141859 had 59 patches. VR 141632
and 142319 had 78. All four passed the camera and power checks.
Reject the longer pilots 140743 desktop and 141053 VR for horizontal
movement of up to 0.9 and 4.1 units respectively. Exclude VR 142047
for an 8.498 s gap in host samples between ready and align.
[All 128 retained blocks](../docs/subsystems/foliage-blocks-2026-12-29.tsv)
are grouped by slot. Pooled mean / worst in ms, then the equally
weighted paired change against stock and number of faster blocks.

| Measure | Stock | Grass | Leaves | Both |
|---|---|---|---|---|
| Desktop interval | 12.344 / 19.177 | 12.187 / 19.756 | 12.247 / 19.145 | 12.264 / 18.417 |
| Paired change | — | −0.161, 14/16 | −0.088, 11/16 | −0.072, 9/16 |
| VR interval | 64.374 / 77.779 | 64.751 / 77.843 | 66.130 / 77.781 | 66.302 / 77.782 |
| Paired change | — | +0.452, 8/16 | +1.714, 4/16 | +2.107, 6/16 |
| VR GPU scene | 60.450 / 64.250 | 59.662 / 64.676 | 61.544 / 65.816 | 61.749 / 65.687 |
| Paired change | — | −0.865, 7/16 | +0.923, 6/16 | +1.052, 6/16 |

**Derived.** The grass-only desktop signal warrants an uninstrumented
check. VR has just 58–63 complete intervals per arm in these short
blocks. The lower grass GPU mean did not carry over to the frame
interval. Adding leaves with or without the grass change increased
VR GPU time on average. Keep the two programs independently selectable
for research. This evidence does not justify a player route.

**Measured.** G in the individual runs table is the unchanged B build
and profile with just GRASS2004 modified by 88b2171, package 017
`5c1a7c1bf26fcd95e2b121c10ad1be115b01c1c6b532b7314e9c0d04abf483f7`.
The original and OBNG controls are reused. Strict patch and camera
checks passed for each triple. Mean / worst ms.

| Mode | A / B / G slots | Patches | A interval | B interval | G interval |
|---|---|---:|---|---|---|
| Desktop | 140328 / 140141 / 142538 | 60 | 13.014 / 80.915 | 11.833 / 20.762 | 12.831 / 20.173 |
| VR | 140519 / 134907 / 142726 | 78 | 66.420 / 77.787 | 64.976 / 111.110 | 64.941 / 77.810 |

**Measured.** GPU scene times for the VR triple were 61.691 / 67.295,
60.237 / 67.135 and 60.241 / 65.774 ms. **Derived.** The desktop
signal from the probe did not reproduce. The 0.004 ms GPU difference
is within the observed variation. No release or quality change.
