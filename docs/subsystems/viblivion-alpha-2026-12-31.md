# Vulkan alpha comparison trial, 2026-12-31

[Pass breakdown](viblivion-scene-2026-12-31.md) · [Timings](viblivion-alpha-2026-12-31.csv) · [GPU](viblivion-alpha-2026-12-31-gpu.csv) · [Pass details](viblivion-alpha-2026-12-31-passes.csv) · [Draw checks](viblivion-alpha-2026-12-31-proof.json)

## Scope and hypothesis

**Read.** Class A, same comparison, default off. The candidate in
`d1080e9` targets the common alpha test at the end of generated Vulkan
fragment programs. The existing specialization constant and fragment
library key already separate disabled (0) and dynamic (1) testing.
For GREATER (5) or GREATER_EQUAL (7) the candidate uses the comparison
itself as that key. The intent is to let the driver remove the dynamic
function selection. The threshold stays in the uniform block. Other
functions and unknown states retain the dynamic path. Disabling the
test and ALWAYS keep key 0. No texture, mip, sampler, discard position,
rounding, Z, wind, geometry or draw order change is requested. The
timed path adds no draw. No change was made to either installed game.

**Read.** This is a separate private overlay after the scene build.
`[Display] bBenchAlpha=1` selects the candidate. Start a fresh process
to switch. The renderer caches the switch at first use. Both arms of
this build compile the same new GLSL helper, so the off arm and the
previous executable are distinct controls. The latter predates both
the geometry filters and the pass markers. All optional geometry and
stereo release paths stayed off. The renderer thread was on.

**Measured.** The previous Viblivion binary SHA-256 was
`686dad101c672fa2dc46c80e11ca744e0f2b1b9c2a1ea13a6b21d2d480523f95`.
All candidate, off, accepted proof and paired profile launches used
`6734504634b48a2d0b9d98e7de2ec7edcbe2da50a73fcd3098362b3216e880f3`
from `608979f`. The builds use the reviewed Linux x64 merge from the
[paired benchmark](viblivion-paired-2026-12-30.md#controls-and-exclusions).

## Colour and depth

**Read.** With `bBenchAlphaProof=1` the adapter selects an indexed draw,
backs up both targets, emits the dynamic-key draw, reads back both
results, restores both inputs, then issues the same draw with the
candidate key. Only the worker switches between keys, in queue order.
The test compares every returned byte. A painted sample must change
the colour target relative to the backup. No readbacks run during
measurement.

**Measured.** On the first diagnostic build, `a31pd` matched 30 pairs
(16 painted). The first VR attempt `a31px` hit the 20 s render-thread
watchdog while replaying many full-resolution readbacks in a single
frame. The wrapper returned zero, but the scripted quit was missing.
This is a failed run. Exclude both pilots from the final matrix.
`608979f` limits concurrent readbacks to one sampled draw every three
API frames at most, stops after two painted draws per target pass and
rejects watchdog output or a missing quit. The watchdog itself and
rendering resolution were unchanged.

**Measured.** Final full-resolution draw comparisons with GREATER:

| Run | Target | Grass painted / compared | Leaves painted / compared | Different colour / depth bytes |
|---|---|---:|---:|---:|
| a31pd2 | 1280 × 800 | 2 / 2 | 2 / 2 | 0 / 0 |
| a31px2 | 4036 × 3376 | 2 / 3 | 2 / 2 | 0 / 0 |

**Unverified.** These are selected draws on the real render targets.
No claim of whole-frame, every-eye, GREATER_EQUAL or modded shader
equivalence follows. The C++ test checks key selection for both
comparisons, other states, disabled testing and forced dynamic replay.

## Paired GPU profiles

**Measured.** Mean / worst ms per Present, both eyes together in XR.
Only the two alpha modes were profiled in this matrix. The road
breakdown includes the original pass IDs 405 and 14. See the linked
CSVs for all passes, counts and GPU clocks.

| Run | Mode | Switch | Road GPU | Road scene | Grass | Leaves | Market GPU |
|---|---|---|---:|---:|---:|---:|---:|
| g31ox | XR | off | 115.428 / 116.685 | 84.459 / 85.194 | 36.965 / 37.110 | 26.364 / 26.630 | 56.604 / 64.551 |
| g31ax | XR | on | 115.845 / 117.933 | 84.817 / 85.895 | 38.046 / 38.213 | 25.779 / 26.062 | 57.230 / 61.654 |
| g31od | Desktop | off | 7.928 / 9.113 | 5.736 / 6.652 | 2.224 / 2.668 | 1.687 / 1.981 | 5.194 / 23.036 |
| g31ad | Desktop | on | 8.000 / 9.403 | 5.843 / 7.005 | 2.314 / 2.873 | 1.683 / 2.010 | 5.452 / 15.756 |

**Measured.** The VR road controls shared the same logged anchor
(-108136, -8619, 7110) and 1600 MHz sampled GPU frequency. Road
draws per Present were 3684.962 / 3709 worst and 3688.606 / 3694.
The market counts differed more (2451.651 and 2666.440 on average).
Desktop road clocks averaged 1439.8 MHz off and 1504.9 MHz on.
Matching the preset and script does not ensure identical world state.

**Derived.** The 0.585 ms lower mean leaf interval in XR came with
1.081 ms more in grass. Neither platform showed a lower mean total
GPU time. Do not assign these small differences to the key alone.
Subtracting the two entire intervals from the off VR road total
still leaves about 52.1 ms of measured GPU time against an 11.1 ms
90 Hz budget. This arithmetic describes the captured work. The intervals can change
if other work is removed.

## Timings without profiling

**Measured.** The same save, controls, frozen world clock, weather,
headings, quality preset and two 12 s windows were used on AC at
a sampled 15 W cap. Exclusive headless runs. No change to render
resolution or quality. Desktop uses 1280 × 800 game-loop intervals.
XR uses complete stereo intervals at 4036 × 3376 per eye with a
90 Hz stand-in, 63 mm IPD, no SteamVR compositor or reprojection.
The road is a fixed observation after a cell change. See the
[measured anchors, clocks and memory](viblivion-alpha-2026-12-31-conditions.csv).
The two engines have different graphics APIs, observers and scheduling.
The harness matches the requested controls. Live headset behaviour
remains untested.

**Measured.** FPS followed by mean / worst frame interval in ms.
All off and on trials used the same executable. The second pair
in each mode reversed the order. The timing CSV also contains the
number of complete intervals, p95, p99 and frame budget misses.

| Run | Build | Market | Road |
|---|---|---:|---:|
| a31cd | Desktop OBNG | 95.06 · 10.520 / 14.520 | 85.32 · 11.721 / 17.399 |
| a31rd | Desktop previous | 162.53 · 6.153 / 14.747 | 122.45 · 8.167 / 16.492 |
| a31od | Desktop off | 159.49 · 6.270 / 15.451 | 128.25 · 7.797 / 18.316 |
| a31ad | Desktop on | 163.02 · 6.134 / 15.181 | 128.60 · 7.776 / 16.589 |
| r31ad | Desktop on | 162.99 · 6.135 / 17.412 | 131.51 · 7.604 / 17.274 |
| r31od | Desktop off | 165.26 · 6.051 / 19.592 | 129.98 · 7.693 / 16.531 |
| a31cx | XR OBNG | 18.49 · 54.073 / 426.313 | 12.11 · 82.553 / 174.423 |
| r31cx | XR OBNG | 20.59 · 48.579 / 91.239 | 13.44 · 74.405 / 147.602 |
| a31rx | XR previous | 17.49 · 57.192 / 64.708 | 8.61 · 116.198 / 118.852 |
| a31ax | XR on | 17.64 · 56.701 / 62.347 | 8.26 · 121.092 / 121.868 |
| a31ox | XR off | 17.81 · 56.159 / 61.222 | 8.64 · 115.686 / 116.381 |
| r31ox | XR off | 17.93 · 55.761 / 58.327 | 9.02 · 110.906 / 120.854 |
| r31ax | XR on | 18.08 · 55.311 / 62.475 | 8.45 · 118.352 / 118.993 |

**Measured.** The OBNG desktop harness reported FAIL (exit 1).
The only problem was the expected absence of eye textures, headset
rate and IPD with VR rendering disabled. The existing desktop validator
accepted precisely that exception after verifying the script, render
mode, back buffer and observer. VR required a clean pass.

**Measured.** The first OBNG VR run had a long market hitch.
In the older `e31cx` control the market and road GPU clocks averaged
1254 / 1477 MHz, with zero sampled process swap. In `a31cx` they were
814 / 1151 MHz with 4.85 / 5.31 MiB mean swap. System memory pressure
was also observed after that run. The repeat
`r31cx` recorded 846 / 1224 MHz and 0.11 / 0.49 MiB mean swap.
Both VR controls passed. Keep the 426.313 ms hitch in the record.
The OBNG road anchors differed slightly between runs, within the
existing tolerance. The native XR anchors matched across controls.

**Unverified.** Neither the clock samples nor memory usage identify
the cause of an individual hitch. The native trials did not replay
a deterministic animation or identical grass placement.

## Decision

**Derived.** Keep the specialization off. The XR road means were
5.406 and 7.446 ms higher with it enabled. The native road anchors
and the 1600 MHz sampled XR road GPU clock matched in all four trials.
The gap between just the off runs was 4.780 ms. The two desktop
road means were 0.021 and 0.089 ms lower, with higher sampled GPU clocks
in both enabled runs. The worst desktop road frame improved once
and regressed once. Market means changed direction on both platforms.
The profiles provide no evidence of a general reduction in GPU cost.
The experiment does not justify a player-facing change.

**Derived.** Next, measure shaded fragments and early depth rejection
per vegetation pass before trying another change to grass geometry.
A separate XR post-processing measurement is also justified. Post alone
took over 15 ms per road Present in both detailed profiles. Do not
reduce texture quality, density, eye resolution or view distance to
meet a frame target.

## Checks

**Measured.** The private fork fixture passed 195 Python tests. The
C++14 nested-pass test, C++17 alpha-key test, existing geometry adapter
and its sanitizer executable, and both 32-bit GrassTrimLogic and
TerrainLayerLogic tests passed. The repository size check found no
violations. After shortening the three oversized private functions
and keeping the Vulkan diagnostic line numbers stable, the rebuilt
executable matched the timed binary byte for byte. `dee2736` adds
the per-window conditions export.

## Reproduction

Follow the [scene build](viblivion-scene-2026-12-31.md#reproduce) first.
Use fresh run IDs. Run each line in order, alone, with no build,
other game or other benchmark during measurement. Both switches are
confined to the optional private build. The standard geometry build
does not apply this overlay. No deploy.

```sh
bash tools/viblivion/bench_build_alpha.sh
python3 -B tools/viblivion/paired_run.py --exclusive \
  a31px2:native:xr:alpha-proof a31pd2:native:desktop:alpha-proof
python3 -B tools/viblivion/paired_run.py --exclusive g31ox:native:xr:profile
python3 -B tools/viblivion/paired_run.py --exclusive --gpu-profile \
  g31ax:native:xr:alpha g31ad:native:desktop:alpha
python3 -B tools/viblivion/paired_run.py --exclusive g31od:native:desktop:profile
set -- g31ox g31ax g31ad g31od
python3 -B tools/viblivion/alpha_report.py --gpu-profile "$@"
python3 -B tools/viblivion/scene_report.py "$@"
python3 -B tools/viblivion/paired_run.py --exclusive \
  a31rx:native:xr:reference a31ax:native:xr:alpha a31ox:native:xr \
  a31od:native:desktop a31ad:native:desktop:alpha a31rd:native:desktop:reference \
  a31cd:classic:desktop a31cx:classic:xr \
  r31ad:native:desktop:alpha r31od:native:desktop \
  r31ox:native:xr r31ax:native:xr:alpha r31cx:classic:xr
set -- a31pd2 a31px2 a31rx a31ax a31ox a31od a31ad a31rd a31cd a31cx \
  r31ad r31od r31ox r31ax r31cx
python3 -B tools/viblivion/alpha_report.py "$@"
python3 -B tools/viblivion/alpha_report.py --conditions "$@"
python3 -B tools/viblivion/alpha_report.py --details "$@"
```
