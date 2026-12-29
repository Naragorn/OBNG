# Forest GPU passes on the Deck, 2026-12-29

## Question and controls

**Measured.** Which pass costs the most at desktop resolution and at
full stereo resolution? Profile the existing build first. Compare a
candidate against both that build and the original in separate runs
with the pass timers off. All run IDs below are 20261229-HHMMSS-slot1.
Hashes are the first 16 hex digits of SHA-256 unless marked FNV.

* A runs without OBNG. B is branch point 70f229a, DLL from 0ee2209
  (d8f0ed276dc78a04), [asset and grass trim preset](grass-fade.md#three-way-measurements)
  465acd5d8768987c. It includes DrawInstancing=2 and GrassTrim=2.
* C adds 312348b and da293a4 (744f5c4fb230438c). Insert only
  DrawReject=2 and GrassEarlyAlpha=2 after [Route] (b8d486dce8a7016a).
  The previous preset had neither override. Both switches default
  to zero. The timing comparison includes enabling the existing
  exclusion route as well as its new fast path.
* Same game save OBVRHarness, clear noon, camera realigned twice,
  position (-108139, -8618, 7110), heading 258, full mip levels, HDR,
  grass shadows, grass fade 7000 to 8000, no MSAA. Same 19 stock shader
  packages in a private shader directory. Same game and OBVR settings
  within each mode. Exclusive, headless, parallel OBVR harness slots,
  AC and 15 W limit. No deployment. No change to visibility settings,
  simulation, density, LOD or resolution between arms.
* Desktop 1280×800, VSync off, frame observer fda64c146b060421.
  The runner labels desktop FAIL for three missing headset fields.
  The desktop checker admits only that reason, a complete script,
  correct dimensions and continuous frame records.
* VR uses two 4036×3376 passes and a Dream Air stand-in at 90 Hz,
  IPD 63 mm. OBVR 16f19d0903a2b857 in both modes. No SteamVR
  compositor, headset presentation, reprojection or headset FPS.
* Measure 21 seconds after dropping the first three seconds between
  forest and finish. Main loop completions on desktop and pose
  intervals in VR. Timed VR GPU figures sum both scene passes and
  exclude eye copies. Scripts 3ba7edd4ce04321d and 4c8f7ea585d96a2a.
  Host readings sample the same interval, including dynamic clocks.
  The 15 W limit does not fix GPU frequency.

## Probe and implementation

**Read.** GpuPasses=1, GpuPassesEvery=5, four-second summaries.
The odd stride avoids consistently selecting the same eye when the
two alternate. Disable OBVR GPU timing in both VR profiles
(script fc651e1b225f7d9a). B/C profile INIs b6cca5d1b688e30d and
45c070d00c35dfaf. Read complete windows only with
`tools/re/gpu-summaries.py SLOT --pass-lists --from forest --to finish --settle 3`.
Weight pass means by ready samples, summing visible lists across
finishes. Stamps can include idle time and readback can lag. Each VR
sample may cover just one eye. A maximum window mean is distinct
from a slowest frame. A has no OBNG probes by construction.

**Measured.** Desktop B 173818 ranked 132 ShadowLightShader at
1.961 ms, 405 TallGrassShader at 1.905 and 14 SpeedTreeLeafShader
at 0.894. The span was 7.405, including 0.585 for image space.
VR B 174005 ranked grass at 13.291, leaves at 4.774 and 367
ShadowLightShader at 2.271. The span was 29.531 with 3.095 for
image space. Actor shadows were 0.001 in each. Pass 132 took 0.566
in VR. It is a lit geometry list, separate from actor shadow maps.

**Measured.** Diagnostic desktop 174235 (64bfc347ee3684ee, excluded
from timings) sampled 6,606 pass 132 learning calls. All gave FNV
55A67685 and DFDD2462. Grass used the stock 652-byte pixel program
with alpha test GREATER, reference 10, c3.x approximately 0.25098,
and a diffuse sampler followed logically by two shadow inputs.

**Read.** In package 017 the 880-byte HDR SLS2003 pixel program
saturates the lighting dot product before scaling. The instancing
implementation for the 864-byte C39FE354 program clamps RGB at
different points (plugin/shaders/SLS2003Instanced.hlsl).
**Derived.** Treating the two as interchangeable could change HDR
colors. Keep the existing refusal. On desktop target submission cost
at DrawRenderPass 0x007A983B. Reuse an exact shader/pass/flags match
only for a terminal exclusion and an empty pending queue. Construct
the large grouping key only for a candidate. This class A change
preserves the original GPU program, record order and draw count.

**Read.** The class A grass experiment at 0x007696A6 acts after
GrassTrim validation of whole draws, programs, streams, indices and
alpha test. Restrict it to a single-sample FP16 HDR surface. On the
stock GRASS2004 program (FNV F0AA0186), move the original diffuse
fetch and cutoff subtraction before both shadow reads. Use
[CMP](https://learn.microsoft.com/en-us/windows/win32/direct3dhlsl/cmp---ps)
and [TEXKILL](https://learn.microsoft.com/en-us/windows/win32/direct3dhlsl/texkill---ps)
to discard if cutoff minus alpha is nonnegative, including equality.
The old alpha would be zero and fail GREATER. Retain the fade for
survivors, original UVs, sampler states, implicit gradients, RGB
operations and final hardware alpha test. The managed buffer holds
the replacement shader reference. Restore the original shader
after the single submission. No new draw in timing mode. No changed
shader package on disk.

## Differential runs

**Measured.** Same DLL as C, both switches at 1 (fe7c48efd10cdf27).
The comparison samples every 2,039th eligible draw starting with
the first, at most 96 pairs. Replay both programs separately on
a cleared private RGBA16F surface with private depth. Compare all
eight bytes per pixel. One in eight pairs uses the live viewport
dimensions, the rest 880×736. Nonuniform counts pixels different
from the first pixel of the reference. These counts include
background in the pixel denominator. No replay timings enter FPS.

| Mode and ID | Pairs | Native | Pixels | Nonuniform | Different | Checked exclusions | Reused key | Mismatches |
|---|---:|---:|---:|---:|---:|---:|---:|---:|
| Desktop 175317 | 96 | 12 | 66,693,120 | 1,456,398 | 0 | 4,197,271 | 3,837,807 | 0 |
| VR 175503 | 80 | 10 | 181,592,960 | 1,439,946 | 0 | 2,103,148 | 1,885,943 | 0 |

**Measured.** Both checks reported zero device errors. DrawReject
compared the decision against the full prediction table and queue
checks. Counters cover the process through its last summary,
including other views. **Unverified.** This does not cover every
possible texture, driver, overlap with scene depth or modded shader.
No claim of a universal frame or depth-buffer match.

## Whole-process GPU profiles

**Measured.** Each pass entry is mean / largest four-second window mean
in ms per ready sample. Zero lost, disjoint or omitted spans. The
listed passes appeared in every complete window. The desktop pair
had 60 grass patches at both marks. The VR pair had 78. Within
each pair the resolution, pose controls and shader packages matched.

| Mode | Arm and ID | Windows / samples | GPU MHz | Span | 132 | 405 | 14 |
|---|---|---:|---:|---:|---:|---:|---:|
| Desktop | B 173818 | 5 / 331 | 960.0 | 7.405 | 1.961 / 2.069 | 1.905 / 1.915 | 0.894 / 0.908 |
| Desktop | C 175735 | 5 / 321 | 859.6 | 7.425 | 1.930 / 1.977 | 1.738 / 1.745 | 0.892 / 0.901 |
| VR | B 174005 | 4 / 98 | 1267.3 | 29.531 | 0.566 / 0.569 | 13.291 / 13.413 | 4.774 / 4.859 |
| VR | C 175922 | 4 / 98 | 1258.5 | 29.591 | 0.558 / 0.564 | 12.828 / 12.986 | 5.333 / 5.391 |

**Measured.** In C, 292,168 desktop and 192,971 VR eligible draws
reached the new shader, with no error or replay. The mean grass
record count differed despite the matched patch count (60 vs 59
desktop, 70 vs 71 VR). The corresponding 132 counts were 442.9 vs
446.8 and 538.0 vs 535.0.

**Derived.** The grass span fell in both profile pairs, but total
stamped time did not improve in either. The unchanged leaf pass
moved by 0.559 ms in VR. Comparing those two processes alone cannot
isolate the shader effect from variation in vegetation, scheduling
or clock speed.

## Frames with pass and comparison probes off

**Measured.** A B C C B A within each mode. Pool all intervals
per arm, counting both sequences including the runs with more or
fewer grass patches. No swap in the measurement windows. No test
draw or readback by GrassEarlyAlpha during these timings. All C
summaries reported drawn equal to eligible and zero errors. See
[per-run frametimes, patch counts and host readings](gpu-passes-2026-12-29.tsv).
The first twelve rows are the principal series. Times in ms are
mean / p99 / slowest. The interval budgets use 60 Hz desktop and
90 Hz VR.

| Mode | Arm | Frames | FPS | Interval | Over budget | GPU scenes |
|---|---|---:|---:|---|---:|---|
| Desktop | A | 3306 | 78.779 | 12.694 / 16.554 / 22.887 | 29 | — |
| Desktop | B | 3460 | 82.436 | 12.131 / 15.581 / 24.170 | 13 | — |
| Desktop | C | 3570 | 85.067 | 11.755 / 15.187 / 22.700 | 12 | — |
| VR | A | 650 | 15.509 | 64.479 / 77.782 / 100.000 | 650 | 59.800 / 64.633 / 65.921 |
| VR | B | 637 | 15.183 | 65.864 / 77.783 / 100.001 | 637 | 61.188 / 69.778 / 71.470 |
| VR | C | 648 | 15.478 | 64.609 / 77.780 / 77.882 | 648 | 59.866 / 64.449 / 65.310 |

**Derived.** Desktop C had a lower mean in both orders than either
reference. Against B the pooled difference was 0.376 ms per frame
(3.2% higher FPS). The two C runs at 60 patches gave 86.008 and
84.126 FPS, versus 83.444 and 81.427 for B. C gained less than one
millisecond. The worst intervals are individual observations.

**Measured.** The VR result reversed across orders. The B runs
differed by 7.677 ms, larger than the pooled B to C difference of
1.255 ms. At 79 patches B 180802 beat C 180543 in both mean frame
time (62.249 vs 63.982) and mean GPU scene time (57.559 vs 59.321).
At 77 patches original 181021 also beat C 180327 (64.678 vs 65.247,
60.016 vs 60.421 GPU). VR GPU busy averaged 99.1 to 99.5 percent.
**Derived.** No reliable overall VR speedup in this series. The
full-resolution dual render is far beyond the 11.11 ms budget.

### Equal patch count checks

**Read.** Recheck with `tools/bench/frames/grass_alpha.py BASE_INI PROOF A B C`
using slot directories and each run's package hashes in shaders.sha256
beside host.csv. Append the reverse C B A and use
`--allow-patch-variation` only for the full series. Tool c81859d
checks DLL, settings, plugin load order, save, game state, power,
camera, shader inventory, proof counts and timing counters. Both
marks must agree on patch count within every run. Positions may
differ by at most 0.2 per logged axis, with identical logged VR
directions. Desktop logs only eye height above the feet. The engine
generates some vegetation randomly. Equal counts cannot prove equal
geometry. For each count take the first run per arm, independently
of elapsed time. Additional slots never contribute to the main means.

**Measured.** Desktop at 60 patches, A/B/C 174421/181431/180139
gave 80.039/81.427/86.008 FPS. Mean / worst ms were
12.494 / 22.113, 12.281 / 24.170 and 11.627 / 19.214.

**Measured.** VR supplemental slots C 181822, B 182037, C 182253
were requested in response to patch counts alone. C 181822 gave
15.104 FPS at 77 patches. At 78 patches the first matching A/B/C
174800/175022/182253 gave 15.557/14.301/15.414 FPS. Mean / worst
ms were 64.281 / 100.000, 69.926 / 100.001 and 64.878 / 77.782.
Using the second matched B 182037 instead gives B 15.327 FPS,
65.243 / 77.782 ms. B and C in these last two consecutive slots
differ by just 0.365 ms in mean interval.

## Same-load pass isolation

**Read.** A separate diagnostic DLL 5f4dcdab856ddd50 built on
da293a4 uses the C probe preset. Keep one forest loaded for each
trial. Independently switch DrawReject (bit 0) and GrassEarlyAlpha
(bit 1) at the actor-shadow entry 0x004073D0, every ten scene
entries. Cycle 0, 1, 3, 2, 2, 3, 1, 0 to reverse the order. The
deferred key construction remains common to all arms. Sample every
fifth scene as before, yielding two samples per ten entries and
covering both parities. Save the two-bit tag with the query ring
record at issue. Accumulate only on a successful, non-disjoint
readback, using the saved tag. Sum all lists for each of 132,
405 and 14 per sampled scene, and also track earliest to latest
stamp. Time host work between list begin and end for 132 with the
performance counter. Accumulate into fixed storage, log at the
usual summaries. No per-draw log or forced synchronization.

**Measured.** Rejected 96-second diagnostics 182509 desktop
(script e7527298f321cbae, Y moved 4.2 units) and 182809 VR
(7259fe7cd2820cf9, Y moved 0.3). Both failed the 0.2 position
limit. Repeated twice in each mode with the original 24-second
profile scripts. No widened tolerance or partial use of the long runs.

**Read.**
Check complete four-second windows inside forest + 3 s to finish
and require a valid sample for every variant in each window.
Compare pooled sums divided by sample counts. For a switch effect,
group both arms with that bit clear and both arms with it set.
Window wins compare the two means within the same window. Individual
samples are serially correlated. The diagnostic estimates pass costs,
not end-to-end delivered frames.

**Measured.** All four repeats passed pose and patch checks. No
lost or disjoint GPU queries, missing lists or omitted spans.
[Window totals and maxima](gpu-passes-within-2026-12-29.tsv) use
one row per flag combination per window. Each cell below shows
mean / worst sampled scene in ms. The two 132 columns switch
DrawReject, the 405 column switches GrassEarlyAlpha. CPU time
includes driver or queue waits.

| Slot | State | CPU 132 | GPU 132 | GPU 405 |
|---|---|---|---|---|
| Desktop 183132 | Off | 1.828 / 2.446 | 1.861 / 2.883 | 1.723 / 1.736 |
| | On | 1.772 / 2.329 | 1.829 / 3.895 | 1.731 / 2.218 |
| Desktop 183753 | Off | 1.700 / 2.163 | 1.766 / 3.850 | 1.751 / 1.767 |
| | On | 1.692 / 2.275 | 1.789 / 4.151 | 1.755 / 1.776 |
| VR 183320 | Off | 3.138 / 5.449 | 0.549 / 0.608 | 12.903 / 14.534 |
| | On | 2.923 / 5.803 | 0.561 / 1.166 | 12.972 / 14.659 |
| VR 183537 | Off | 2.977 / 5.150 | 0.554 / 0.667 | 13.397 / 15.547 |
| | On | 2.729 / 5.106 | 0.560 / 0.613 | 13.546 / 14.995 |

**Measured.** Pooled host 132 fell from 1.763 to 1.731 desktop
and 3.057 to 2.828 VR, lower in 7/10 and 7/8 windows respectively.
GPU 132 went from 1.813 to 1.809 and 0.552 to 0.561. Grass went
from 1.737 to 1.743 desktop and 13.148 to 13.259 VR. The early
discard was slower on average within each load. Grass records per
sample stayed fixed across all four arms within each run.

**Derived.** The isolated measurements support a modest reduction
in average host submission time for 132. GPU time and worst samples
do not consistently improve. The change in grass cost across separate
processes did not survive the same-load check. This agrees with the
[earlier discard experiment](../../knowledge/render-thread-hardware-profile.md#moving-a-grass-discard-before-shadow-reads-2026-12-29).
The new variant also drops the alpha multiply on surviving pixels,
uses the existing trim guard and compares at native resolution.
Keep GrassEarlyAlpha off. Reordering the shader does not establish
that this GPU skips either shadow lookup.

## Submission only, with the original grass program

**Read.** Arm D keeps the same candidate DLL and adds only
DrawReject=2 to the B preset (575123355f165e0c). Use the same
checker with `--draw-only` from 029b9c3. It checks the combined
proof and refuses any early alpha or comparison activity in D.
The timed D runs followed the initial series, desktop, VR, VR,
desktop. They reuse the A and B references. This is a follow-up
comparison with the same settings, without a new interleaved
baseline. Per-run results follow the three extra VR slots in the TSV.

**Measured.** D desktop 183951 and 184615, VR 184139 and 184358.
Mean / p99 / slowest in ms, using all intervals as above.

| Mode | Frames | FPS | Interval | Over budget | GPU scenes |
|---|---:|---:|---|---:|---|
| Desktop | 3524 | 83.971 | 11.909 / 15.232 / 44.457 | 8 | — |
| VR | 631 | 15.072 | 66.350 / 77.781 / 77.784 | 631 | 61.698 / 67.782 / 68.621 |

**Measured.** At 59 patches on desktop B 174612 and D 183951 had
83.444 vs 85.100 FPS, mean / worst 11.984 / 22.853 vs 11.751 /
19.636 ms. At 60 patches A 174421, B 181431 and D 184615 gave
80.039, 81.427 and 82.841 FPS. The latter D took 12.071 ms mean
and 44.457 ms worst. This slowest frame ended 14.4535 seconds after
forest, tick 1159323306888. The observer saw 7.3221 ms in Swap and
37.1351 ms outside. The next slowest interval was 19.124 ms.
**Unverified.** The trace cannot attribute the outlier to a specific
engine call. Keep it in the results.

**Measured.** The alternative shader control, desktop 184802
(candidate DLL, C plus GrassFade=1, INI 5504f8e0f64e9e71),
created a GrassFade twin. All 308,283 observed grass draws failed
the stock program check. Zero trimmed, zero early shader submissions,
zero reported device errors. Excluded from timings. This tests one
replacement path, with no claim for arbitrary mods.

**Measured.** The extra VR D slot 185002 matched the 78 patches
of both initial references. It gave 14.801 FPS, 67.563 / 77.788 ms
mean / worst, both GPU scenes 62.883 / 70.769 ms. Original 174800
gave 15.557 FPS. B 175022 and 182037 gave 14.301 and 15.327 FPS.
The D follow-up is between these two B runs.

## Decision

**Derived.** Keep both switches opt-in. The desktop submission
change lowered mean CPU time in the isolated test. With the original
grass program the mean desktop FPS advantage over the previous
build was 1.9% across the two runs. The 44.457 ms frame precludes
claiming a reliable improvement to worst-case latency. In VR neither
candidate showed a repeatable overall gain. Retain the original
grass shader. The paired measurements do not support another
reordering of the same three fetches as a performance strategy.

**Measured.** Release build without deployment, 165 engine and
86 plugin tests passed, including refusal and queue cases. The
shader transform test also passed natively at 64 bits. All 106
frame-tool tests passed. No changes were made to either game
installation. The diagnostic builds, shader packages and raw
game data remain private to the harness.
