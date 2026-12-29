# Removing hidden grass groups inside a draw

## Where the extra work is

**Read.** The previous [GrassTrim](grass-fade.md#trimming-grass-before-rasterization-on-deck-2026-12-29)
path removes a contiguous prefix and suffix before a whole indexed
draw at 0x007696A6 in 0x007694F0. Between the two endpoints it
retains every group. The [GPU pass checks](gpu-passes-2026-12-29.md)
found no repeatable benefit to moving the pixel shader's discard.

**Measured.** Desktop inspection 20261229-191751-slot1 (private
bebdf08e4dc7d828) found four distinct buffers in the stock forest.
All four repeated position, normal, color and UV bytes across
228 groups. The earlier index captures 150847 and 151227 also have
identical corners after subtracting the first vertex of each group.
In the last summary, 8,049,943 of 41,206,781 groups left in 275,181
nonempty draws passed the previous visibility rejection inside the
range, keeping selectors 0 through 2. That is 19.54% by group. The
count includes loading and other views. Groups have 10 or 20 triangles
each. This inspection gives no pixel or time savings by itself.

## Class A, same visible computation and order

**Read.** Enable GrassCompact only with GrassTrim=2 and the early
shader experiment off. The baseline already validates the two program
fingerprints, declaration, alpha test, stream, float selectors and
independent per-group indices. At buffer validation require all
non-selector attributes to be byte-identical across groups and each
index to have the same relative offset as one group earlier. These
are checks on the managed buffer's first use, cached on the resource.
The existing NiGeometryData layout (LodMerge.cpp, 0x0071FB40,
PackEntry 0x0076F590) supplies the streams. An incompatible group
retains the previous range. No write to a game vertex or index buffer.

**Read.** GRASS2030.vso in package 017, words 195 through 205 and
254, 306, 398, addresses one vector starting at c20 by the integral
selector. Words 303 through 319 use the signed scale
1 + 0.01 × position.w when c2.xyz is (1,1,1). The shader also defines
c22 locally. Leave selectors 0 through 2 and their registers untouched.
Read the projection, wind and instance constants anew for each eye.

**Derived.** The scale is nonnegative inside the accepted interval
[-100,100]. Add 0.001 to it and retain the existing extent, wind,
projection rounding and far-fade margins. Test four groups together
on SSE2 and use the scalar bound for the remainder. A group can
leave the draw only when the entire conservative bound is outside
one clip plane or beyond zero fade. Zero alpha cannot pass GREATER.
Keep invalid lanes. Stable compaction moves surviving vectors only
after the first gap, in original order. Because the corners and all
other inputs repeat, a selector addresses the original vector at
its new slot. Restore precisely the overwritten constants after
submission. A shortened tail requires no upload. The draw count
can only stay the same or fall. No extra production draw, shader
change, texture edit, density adjustment or distance reduction.

**Unverified.** As with GrassTrim, this assumes the engine's static
managed buffers retain their content for their lifetime. Pointer
changes invalidate the stream match. In-place mutation behind the
engine's back, unseen shader variants, drivers and mod combinations
are outside this verification.

## Differential check

**Read.** b89c917 plans the interval and stable constant stream.
fa47b0a shares the isolated HDR replay with the earlier experiment.
6065090 implements the route and its comparison. Mode 1 draws
the previous path in the game and performs diagnostic replays.
Mode 2 uses the packed draw once, with no comparison, readback or
occlusion queries. The switch defaults to 0.

**Read.** Every 127th eligible nonempty draw after trimming,
starting with the first, replay the previous and proposed ranges
in their original viewport with depth ALWAYS and color, depth and
stencil writes off. Count passing samples using paired occlusion
queries, first with the live alpha test and then with it off.
Check that the two alpha survivor counts are equal per pair,
that raw coverage never increases, and that restored registers
read back exactly. Count only complete asynchronous query sets.
Sampling includes unchanged draws. Raw coverage includes overdraw
and samples that fail scene depth or alpha in live rendering. It
measures actual raster coverage under the stated test conditions,
not unique screen pixels, shader invocations or frame time.

**Read.** On changed draws with shifted constants, replay both
paths to separate captures of a cleared private FP16 HDR surface
with a private depth surface. Compare all eight bytes per pixel
and check register restoration. Sample when the change counter
equals 1 modulo 997, capped at 96 pairs per process. Every eighth
pair starting at pair four uses the live viewport dimensions, the
rest 880×736. Pixel counts include background. A nonuniform pixel
differs from the reference corner. All diagnostics are excluded
from timed series.

**Measured.** IDs below are 20261229-HHMMSS-slot1. Last complete
summaries for desktop 192901 and VR 193047, same DLL as C, INI
65ad98f830aee7d3. These include loading and alignment. In VR 35
draws with 82,540 triangles did not reach the existing program
gate successfully. They bypassed both reductions. The additional
triangle and coverage denominators below exclude these fallback
draws. One VR query set was still pending at the last summary.

| Mode | Removed / eligible triangles | Query sets complete / issued | Raw before | Raw after | Alpha survivors in each | Mismatched pairs |
|---|---:|---:|---:|---:|---:|---:|
| Desktop | 154,005,120 / 652,004,970 | 2,160 / 2,160 | 1,116,202,187 | 1,100,417,544 | 303,698,034 | 0 |
| VR | 73,547,320 / 418,150,270 | 1,289 / 1,290 | 5,303,247,473 | 5,264,513,375 | 1,350,942,947 | 0 |

| Mode | HDR pairs | Native | Pixels | Nonuniform | Different | Device / restoration errors |
|---|---:|---:|---:|---:|---:|---:|
| Desktop | 96 | 12 | 66,693,120 | 2,098,789 | 0 | 0 |
| VR | 96 | 12 | 217,911,552 | 9,173,112 | 0 | 0 |

**Measured.** One full ten-second summary window fit between
forest + 3 seconds and finish in each proof. Desktop, 345 complete
sets, raw 164,839,089 to 162,025,436 (−1.71%), 44,234,606 passing
alpha either way. VR, 142 complete sets, 605,572,889 to 600,661,427
(−0.81%), 152,738,078 passing either way. Asynchronous readback
may straddle window edges. The desktop HDR limit was reached before
this window. The VR window included 13 HDR pairs. The raster counts
and byte comparisons answer different questions.

**Derived.** The new rejection removes many more triangles than
covered samples in percentage terms. Off-screen triangles would
have generated no samples. A group far enough to have zero fade
can still cover pixels. Do not equate the reduction in submitted
geometry with a reduction of the same size in GPU work.

## Timing controls

**Measured.** Deck on AC, 15 W cap, exclusive headless parallel
OBVR harness slots without SteamVR. Full rendering and timing are
the purpose of the runs, so no light preset. The game installations
were not deployed to. Same [forest setup](gpu-passes-2026-12-29.md#question-and-controls)
with clear noon, aligned camera, full mips, shadows, HDR, no MSAA,
grass fade from 7000 to 8000, same save and same 19 shader packages.
Take intervals between forest + 3 seconds and finish. A is the game
without OBNG. B is 0e54179 (744f5c4fb230438c, INI 575123355f165e0c),
the submission-only preset with GrassTrim=2, DrawReject=2 and
original shader. The candidate adds only GrassCompact=2
(d293ac043bf5a84f). No reduction in quality or simulation settings.

**Read.** Check with tools/bench/frames/grass_compact.py BASE_INI
PROOF A B C and optionally C B A. The checker from 284c57e validates
the candidate DLL against its proof, the exact INI insertion, camera
and grass counts, save, settings, plugin loading, power and shader
manifest. Use --allow-patch-variation only for complete series with
unequal counts across runs. Each slot still needs the same count at
both marks. Allow 0.2 game units per position axis and require the
same logged VR direction. Desktop logs eye height above the feet.
Equal patch counts cannot guarantee identical random grass placement.

**Measured.** Desktop uses 1280×800 with VSync off. The runner's
desktop verdict is FAIL solely for three missing stand-in headset
fields. Require the exact desktop-only reason, full trace, expected
size and script completion. VR uses dual 4036×3376 passes with a
90 Hz Dream Air stand-in at 63 mm IPD. No SteamVR presentation,
compositor, reprojection or headset FPS tested. VR GPU frame values
sum both scene passes before eye copies. FPS are reciprocal mean
main loop intervals on desktop and pose intervals in VR.

## First implementation without a decision cache

**Measured.** a7eebca6a7190454. The timing runs had no coverage
queries, extra draws, pixel readbacks or constant verification.
Time columns are mean / worst in milliseconds. C0 is the first
implementation. The A and B references also appear in the final
series. These six slots represent only one trial per arm and mode.

| Mode | Slot | Patches | FPS | Frame | GPU scenes |
|---|---|---:|---:|---|---|
| Desktop | A 191939 | 62 | 79.314 | 12.608 / 83.755 | — |
| Desktop | B 192130 | 59 | 86.084 | 11.617 / 19.032 | — |
| Desktop | C0 194020 | 60 | 80.317 | 12.451 / 82.918 | — |
| VR | A 192317 | 78 | 14.530 | 68.823 / 88.892 | 64.138 / 69.137 |
| VR | B 192538 | 78 | 14.904 | 67.094 / 79.822 | 62.376 / 67.010 |
| VR | C0 194208 | 77 | 15.636 | 63.957 / 77.782 | 59.207 / 64.165 |

**Read.** For pass isolation keep the same forest loaded, alternate
off, on, on, off in blocks of ten scene entries at 0x004073D0, sample
every fifth entry and tag each query slot at submission. Use the
[paired pass timer method](gpu-passes-2026-12-29.md#same-load-pass-isolation)
with two arms and time the host around pass 405. Every block samples
both parities. The diagnostic uses four-second summaries, INI
8ec3cc4a81a10193. Compare successful readbacks in complete windows.
A sample in stereo can cover one eye. Host time can include driver
waits and GPU stamps can include idle time.

**Measured.** Private diagnostic 548235b5b5828756. Desktop 193332
(60 patches, 164 samples in each arm, 5 windows), GPU grass mean /
worst 1.786 / 1.805 off and 1.741 / 1.759 on, lower in 5/5 windows.
CPU 405 rose from 0.224 / 0.321 to 0.305 / 0.410. VR 193519 went
off AC in the final two seconds of the window and was excluded.
VR 193803 repeated on AC (78 patches, 49/50 samples, 4 windows),
GPU 12.525 / 14.032 off vs 12.484 / 14.275 on, lower in 2/4.
CPU 405 rose from 0.366 / 0.877 to 0.497 / 0.898.

**Derived.** The extra host work was consistent in these windows.
The GPU result alone does not establish a frame rate gain. This
motivated checking whether the same decisions can be reused safely.

**Measured.** Two other desktop checks on a7eebca6a7190454.
194426 used GrassFade=1 with the replacement vertex program.
All 310,658 grass draws bypassed both reductions. No compaction
or error. 194613 used the GrassEarlyAlpha comparison with the
refactored HDR replay. 96 pairs including 12 native, 66,693,120
pixels, 1,666,285 nonuniform, none different, no device errors.

## Reusing decisions

**Read.** cfaaa2a adds a fixed cache allocated once at installation
(under 1,440 KiB). Four candidates per set, no engine resource
ownership. Check every position vector in order, group count,
triangles per group, projection rows, effective extent, wind bound
and fade limit. Recheck the live validity gates. The hash alone
cannot grant a hit. In mode 1 recompute every hit and compare the
range, change and every shifted register byte before use.

**Measured.** The exact projection key (7c44f7d138e90d7c) reused
42,708 of 302,928 decisions in desktop 194837, 1,212 of 178,767
in VR 195024. All matched on recomputation. 2,070 / 2,070 desktop
and 1,307 / 1,309 VR query sets completed. No coverage mismatches,
device errors or differences across 96 HDR pairs per mode.
Desktop diagnostic 195250 (7356a5e8b0990a75) compared 304,525
draws with a prior batch in the same bucket. In 216,639 the
positions matched, all of these had the same orientation and
216,516 differed by at most two clip units in each translation.
Only 29,928 matched all four rows. The wind bound matched 216,612.

**Measured.** The exact-key timer (acc06d038a224aaf) in dual VR
195637 recorded 52 / 49 samples in four windows with 78 patches.
GPU grass 12.027 / 13.248 off and 11.906 / 13.935 on, lower in
2/4. CPU 405 rose from 0.368 / 0.753 to 0.590 / 1.149. Exclude
desktop 195437 because the host trace ended after one row.

**Read.** 1618b1c computes the previous endpoint trim with the
exact projection on every draw. Reuse now requires the same
trimmed range too. Only the interior rejection rounds each clip
translation to the nearest multiple of 16. All other matrix
coefficients must match exactly. No camera, shader or rendered
position is rounded. The live draw uses the original constants
apart from the stable permutation of retained instance vectors.

**Derived.** The absolute change to each translation is at most
8 clip units. Increase each axis error by 12, from 32 to 44.
The remaining 4 units allow for rounding of the last addition
(even at a center magnitude of 16 million the float spacing is
one). This widens both the plane tests and the lower bound on
distance used to reject zero fade. At cell boundaries a new
entry is required. Invalid input still falls back. Directions,
translations for endpoint trimming and wind amplitude never
use a previous frame's values. For this version space out HDR
probes to 1 modulo 2,003 changes to include later draws.

## Final differential evidence

**Measured.** DLL 5c8c1f6619c15be1, INI 65ad98f830aee7d3.
Last summaries, including loading. The cache columns give
hits / lookups. Every hit agreed with fresh calculation.

| Mode | Slot | Cache | Triangles removed / eligible | Queries complete / issued | Raw before | Raw after | Alpha in each |
|---|---|---:|---:|---:|---:|---:|---:|
| Desktop | 195942 | 305,081 / 305,303 | 137,456,550 / 640,577,520 | 2,087 / 2,087 | 1,061,734,165 | 1,048,555,636 | 288,825,874 |
| VR | 200128 | 104,386 / 200,676 | 82,596,230 / 476,318,790 | 1,465 / 1,467 | 5,792,837,739 | 5,752,198,683 | 1,542,201,015 |

**Measured.** VR had 12,973 of 213,649 draws (33,735,150
triangles) outside the existing program gate, left alone and
excluded from these denominators. Two VR queries pending at
the last summary. No completed pair disagreed on alpha or
increased raw coverage. No device or restoration error.

| Mode | HDR pairs | Native | Pixels | Nonuniform | Different |
|---|---:|---:|---:|---:|---:|
| Desktop | 96 | 12 | 66,693,120 | 1,882,917 | 0 |
| VR | 65 | 8 | 145,922,048 | 1,830,312 | 0 |

**Measured.** Full ten-second summary windows inside the fixed
forest interval, one per proof. These are counts on the same
inputs before and after the proposed change. Two VR query sets
crossed into the window. HDR sampling included 16 desktop and 8
VR pairs within these windows, including 2 and 1 native pairs.

| Mode | Triangles before → after | Draws before → proposed | Completed sets | Raw before → after | Change | Alpha in each |
|---|---:|---:|---:|---:|---:|---:|
| Desktop | 100,661,760 → 78,287,040 | 41,616 → 41,616 | 328 | 154,774,790 → 152,422,139 | −1.52% | 41,575,738 |
| VR | 50,746,910 → 41,774,640 | 19,790 → 19,490 | 158 | 657,250,989 → 652,342,695 | −0.75% | 172,873,030 |

**Derived.** The sampled raster reduction is relative to B on
the same input draw. The timings against A below are separate.
No extrapolation to raw samples for the original executable.
The HDR captures are comparisons of individual draws on a
private surface. They cannot establish whole-frame identity
across independently randomized game loads.

## Timing and stopping point

**Measured.** Two runs per arm and mode, candidate 1618b1c,
5c8c1f6619c15be1. See [all intervals summarized per run](grass-compact-2026-12-29.tsv).
Pool frame intervals per arm, values below are FPS and mean / worst
milliseconds. Both endpoints had matching logged direction, including
desktop view angles. The second original desktop run was on AC through
finish, disconnected during shutdown. The batch stopped before the
next run. All included measurement windows passed the AC and cap checks.

| Mode | A original | B previous | C compact |
|---|---|---|---|
| Desktop | 80.234, 12.464 / 83.755 | 85.577, 11.685 / 20.948 | 83.057, 12.040 / 35.540 |
| VR | 14.717, 67.947 / 88.892 | 15.107, 66.193 / 79.822 | 14.665, 68.189 / 90.745 |
| VR GPU both scenes | 63.270 / 70.611 | 61.479 / 67.010 | 63.450 / 71.313 |

**Measured.** [Same-load windows](grass-compact-within-2026-12-29.tsv),
private 787811d6de9b4ed5, flags 0 off, 1 on.
Desktop 200400, 60 patches, 168 samples each. GPU grass
1.819 / 1.830 off and 1.785 / 3.664 on, lower in 4/5 windows.
CPU 405 rose from 0.221 / 0.308 to 0.310 / 0.440. VR 200547,
78 patches, 48 / 47 samples. GPU grass 14.308 / 15.703 off and
14.066 / 15.678 on, lower in 3/4. CPU 405 rose from 0.374 / 0.828
to 0.536 / 0.931. No lost or disjoint samples in either comparison.

**Derived.** Fewer raster samples, no extra live draws and no
sampled visual difference. The small GPU change comes with added
host work. The candidate had slower mean intervals and worse maxima
than B in both modes. Keep GrassCompact off by default. Per-load
variation (59–62 desktop patches and 77–78 VR) prevents attributing
the frame differences to the route alone. The planned equal-count
triples, repeated pass timings, turning tests and direct comparison
of cache cost remain **unverified**. Work stopped at user request.
