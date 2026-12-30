# Exterior model attachment on the coastal ride

## Question and setup

**Read.** Start at 0bafa79. Same [60 s course and controls as the terrain
test](terrain-ride-2026-12-30.md#route-and-controls). B here is the
previous experiment's C, DLL 745b347bed38bb63 and preset
2aa95650719312da, including TerrainLayer=2, AttachBoundReuse=2,
AttachBoundBatch=0 and TreeLodKeyIndex=2. Slot-only settings.
Use the isolated OBVR Deck harness, --parallel --exclusive
--headless --no-steamvr. No --light because this measures world
rendering and timing. Desktop 1280×800. Dual Dream Air stand-in at
4036×3376 per eye, 90 Hz, IPD 63 mm. No compositor or physical
headset. No deployment. All slot names use 20261230-HHMMSS.
Use the same [1,55] s window, with seven crossings. The reference
flight is level with collision off. A delayed or missing object
cannot be counted as an improvement.

## Split the 35 s crossing

**Measured.** B with diagnostic preset f6a059a31d338b7f,
the [attachment timers](../../tools/hand-scripts/obng-priory-gallop-attach.ini)
F1–18 with distant queue, shift, removal, buffer, request and purge
timers. The tree LOD index already owned 0x007B3A40, so its
removal timer refused the entry. 23 active timers. Use the
Scoped lines for grid:Load, total ticks divided by ticks per ms.
Costs are inclusive, nested and affected by the timer overhead.
The two traces show 39/39 incoming cells taking the buffered
path. Nine entered at the diagonal move. All 25 grid slots were
visited at **each** crossing.

| Function / scope | Calls at 35 s | Desktop 121023 slot 2 | Dual 121422 slot 2 | Desktop total / dual total |
|---|---:|---:|---:|---:|
| GridArrayLoad 0x00444340 | 1 | 8.056 | 21.860 | 29.160 / 56.670 |
| LoadGridCell 0x004441A0 | 25 | 2.261 | 5.376 | 7.674 / 14.235 |
| Distant grid 0x00483D60 | 1 | 1.734 | 4.810 | 9.109 / 16.294 |
| Distant queue 0x004BD430 | 78 | 0.434 | 1.181 | 1.848 / 3.465 |
| AttachModels 0x004D5BD0 | 9 | 3.073 | 8.817 | 8.955 / 19.275 |
| Buffered references 0x004CB790 | 9 | 1.966 | 5.639 | 5.868 / 12.021 |
| UpdateReference3D 0x004DC100 | 825 | 1.905 | 5.432 | 5.662 / 11.568 |
| QueueReference 0x00438060 | 5 | 0.416 | 1.084 | 0.685 / 1.656 |
| InitHavok 0x004E1FD0 | 702 | 0.482 | 1.233 | 1.724 / 3.113 |

**Measured.** A second split (122350 and 123236 slot 2, private
0b6b059377c86520) timed 21 functions with LoadGridCell as the
inner scope. At 35 s all 25 cell lookups at 0x004F1630 took
0.003 and 0.006 ms in total. The 1,649 LOD presence tests at
0x004F0DA0 took 0.083 and 0.143 ms. The grid's 3,000 inside
tests at 0x004837C0 took 0.107 and 0.319 ms. These are small
relative to model attachment (3.265 and 5.927 ms).
A private draw probe filtered on the plugin startup thread
and recorded **no** attachments. Discard its draw data. This
is the same distinction between threads as in the
[earlier bounds test](scene-update.md#deck-verification-on-2026-12-28).

**Read.** Steam EXE cdd2f0c5eff198d4f26b7b5b54ce4930.
The call at 0x00444283 leads through 0x00482390 and 0x004D63A0
to 0x004D643E. 0x0044463F calls 0x004D5BD0. On a buffer hit the
latter updates the cell root at 0x004D5C1D before the reference
loop at 0x004CB7D6. A reference with a model can request another
update at 0x004DC207. Each of these three calls to 0x00707370
uses zero time with controllers off. See also
[LightAttachSpreadLogic.h](../../src/engine/world/LightAttachSpreadLogic.h)
and [the reference walk](scene-update.md#bounds-when-riding-into-a-buffered-cell).

**Measured.** The third split (123632 and 124524 slot 2, private
8a1c790622f04f1a, 35/35 timers) recorded the game thread on
the first AttachModels through 0x0044463F. At 35 s the first
cell-root updates at 0x004D643E took 0.709 / 1.994 ms (desktop /
dual), the buffered root updates at 0x004D5C1D took 1.096 /
2.391 ms. Downward reference updates at 0x004DC207 took
0.448 / 1.136 ms, the existing upward path including bound
reuse 0.315 / 0.818 ms. These are elapsed TSC intervals divided
by 2.8 million ticks/ms, including instrumentation. Grid load
9.520 / 22.189 ms. The 28 property updates through 0x00707610
took 2.361 / 5.723 ms and can change object state. No property
updates are skipped here.

**Measured.** The probe matched direct geometry to cell roots
returned at 0x004D5BD5 through at most 16 parent links. It
issued D3D9 occlusion queries on existing FP16 draws with the
camera viewport. No extra draws or blocking reads. For six
of the nine cells in both modes a query later returned samples
for a draw submitted 9.049–9.393 / 31.673–32.330 ms after
the first AttachModels. The 256-query ring dropped 98 probes
at that crossing in dual and 32 at the preceding one. Treat
positive results only as evidence of early coverage. Neither
a zero nor an unobserved draw establishes invisibility. The
timestamp is CPU submission time, not display time.

**Derived.** The three update sites above account for about
2.25 / 5.52 ms together in this instrumented sample. Part of
that time is callbacks, bounds and parent work that must still
run. Delaying whole cells across frames risks changing visible
objects. Target the controller-free transforms synchronously.

## Class A experiment

**Read.** AttachWorld=1 compares each eligible transform against
the live engine call and keeps the original result. Mode 2
writes the computed transform instead. Zero disables both.
The root call sites must both match, and the reference site
participates only through AttachBoundReuse. Refuse delayed
bounds, changed entry bytes, nonzero flags and nonzero time.
Unknown virtual implementations and deep subtrees stay
native. Walk live children in order, even after callbacks.
Keep collision work, geometry bounds, merges and the parent
pass in place. Compare all 52 bytes per eligible object.
Mode 1 counts both root and reference walks. To avoid shared
counter traffic on the reference path, mode 2 reports only
root walks. Its mismatch field does not measure equivalence.

**Derived.** Reuse the operation order of [SceneUpdate](scene-update.md).
Require masked single-precision x87, masked SSE, match rounding,
restore MXCSR before callbacks and reject values outside the
safe input range. This test concerns resulting transforms and
bounds. It does not check x87 sticky flags.

**Measured.** The isolated 32-bit EXE test used 80 pairs of
synthetic trees per rounding direction. Across four directions,
3,840 object visits, 2,396 compositions, no differing transforms
or bounds. Leaves have test stubs. The portable traversal test
also ran as a native 64-bit executable. No game installation
was changed.

**Measured.** Code ef78fac and 9f5e908, DLL a3c1c9e3c2408ed6,
shadow INI 9f44790a5972c7fe. Eight function timers active,
AttachBoundReuse=2, all seven loads with the original buffer
hit counts on each ride. Cumulative last summary per run.

| Run | Root calls | Compared | Collision | Input or FP fallback | Other subtree | Different |
|---|---:|---:|---:|---:|---:|---:|
| Desktop 130223 slot 3 | 114 | 24,475 | 11,817 | 142 | 2,358 | 0 |
| Dual 130937 slot 3 | 114 | 24,271 | 11,726 | 141 | 2,358 | 0 |

**Derived.** Class A verified for the compared transforms. This
is a comparison with the engine in place, not a second traversal
of a live world. It cannot certify every collision, callback
or mod. The controller-free walk itself is checked separately
by the EXE test above.

## Reproducing the measurements

**Read.** Use the [terrain controls](terrain-ride-2026-12-30.md#route-and-controls).
For the CPU profiles append [this timer section](../../tools/hand-scripts/obng-terrain-crossing.ini)
to the previous preset, disable OBVR GPU timing in the stereo
script and omit OBNGFrames on desktop. For C add only
`AttachWorld=2` just below `[Route]`. Use 1 for the comparison
runs above. Omit the timer section for frame comparisons, with
OBNGFrames on desktop and stereo GPU timing on. A has no OBNG.
Use slot folders in the indicated order, placing B first in
the profile tool even if C ran first.

```sh
python3 tools/bench/frames/cell_crossing.py --profile --base B-timed.ini B1 C1 C2 B2
python3 tools/bench/frames/cell_crossing.py --base B.ini A1 B1 C1 C2 B2 A2
```

**Read.** Reject a changed course, settings, shader inventory,
load order or power cap. Check activation and no recorded errors.
Desktop reports the expected harness FAIL for the absent eye
textures, frequency and IPD. Only that exception is accepted.
For frame traces use the largest interval overlapping each
fixed ±350 ms band around 4.2, 12.0, 19.8, 27.5, 35.35, 43.1
and 50.9 s. These centres come from the first two reference
profiles. Adjacent work can dominate a band. The uninstrumented
frame runs do not say how many cells loaded.

## Timed grid loads

**Measured.** B preset 99857d74ddae82bd, C 086b105c716a4e41.
Both include the same eight timers. Desktop ran B C C B and
dual ran C B B C. Every load visited 25 slots with 39 incoming
cells per ride, including nine at the diagonal move. Totals
in ms over seven transitions per ride. Attach is the sum
of the two disjoint scopes AttachToWorld (0x004D63A0) and
AttachModels (0x004D5BD0), including native work. Buffered
is inside AttachModels. Do not add these to the outer grid.

| Mode | Run / slot | Arm | Grid | Attach | Buffered | Distant | Grid at 35 s |
|---|---|---|---:|---:|---:|---:|---:|
| Desktop | 131213 / 3 | B | 26.184 | 14.128 | 4.709 | 8.549 | 7.733 |
| Desktop | 131434 / 3 | C | 27.018 | 14.914 | 4.879 | 8.453 | 8.123 |
| Desktop | 132517 / 1 | C | 27.121 | 14.919 | 4.875 | 8.396 | 7.579 |
| Desktop | 132937 / 1 | B | 26.154 | 14.180 | 4.503 | 8.412 | 7.498 |
| Dual | 131654 / 3 | C | 48.176 | 25.872 | 7.911 | 15.873 | 9.950 |
| Dual | 132146 / 1 | B | 43.506 | 24.472 | 7.957 | 12.843 | 9.968 |
| Dual | 133158 / 1 | B | 46.451 | 25.091 | 7.318 | 14.926 | 10.544 |
| Dual | 133539 / 1 | C | 44.378 | 24.635 | 8.067 | 13.560 | 10.553 |

**Measured.** Mean / worst ms over 14 transitions per arm.

| Mode | Grid B | Grid C | Attach B | Attach C | Mean diagonal grid B → C |
|---|---:|---:|---:|---:|---:|
| Desktop | 3.738 / 7.733 | 3.867 / 8.123 | 2.022 / 4.765 | 2.131 / 5.122 | 7.615 → 7.851 |
| Dual | 6.426 / 10.544 | 6.611 / 10.812 | 3.540 / 6.724 | 3.608 / 6.847 | 10.256 → 10.251 |

**Derived.** No grid speedup established. Desktop attachment
regressed in both orders. The dual diagonal means were within
0.005 ms. The longest C dual grid call was at 43 s. Distant
work varied even though its code did not change.

**Measured.** A separate private 32-bit synthetic test at 13:24
used the EXE test trees above, stock and two implementations in
forward then reverse order, 170 sweeps per block. Mean / max of
16 paired block averages in µs per 960 visits, four per x87
rounding direction. Stock 56.89 / 58.92, 9f5e908 arithmetic
51.31 / 61.97, explicit four-column SSE2 51.46 / 65.02.
These are warm synthetic timings, not frames. The explicit
variant was discarded.

## Early cell coverage

**Measured.** Private diagnostic 18664445ce301977 built from
9f5e908 with the two settings 2aa95650719312da (off) and
ebf394ba01a59660 (on). Same diagnostic DLL for both so off
uses the previous update path. Slot 1. No frame or function
timers. The probe described above now held 2,048 queries.
It sampled up to 192 draws per cell for about 1.6 s after a
transition. No errors, dropped or pending queries in the
seven measured groups. Exclude the initial world placement.

| Mode | Run | AttachWorld | Cells with positive samples | Time to first positive submission, mean / max ms | Diagonal range ms |
|---|---|---:|---:|---:|---:|
| Desktop | 133815 | 0 | 32/39 | 4.997 / 8.252 | 7.864–8.252 |
| Desktop | 134035 | 2 | 32/39 | 5.155 / 8.059 | 7.726–8.059 |
| Dual | 134257 | 0 | 36/39 | 18.751 / 26.956 | 23.104–24.186 |
| Dual | 134534 | 2 | 36/39 | 15.727 / 20.138 | 17.209–17.714 |

**Measured.** The sets of positive (crossing, cell ID) pairs
were equal within each mode. At 35 s all four runs had AB6F,
AB8F, ABAF, ABCF, ABEF and ABF0. Delays start at the first
AttachModels of the group and cover positive cells only.

**Unverified.** Equal final eye images, exact presentation
latency, visibility for the remaining cells and any speedup
from this instrumented single pair. No visibility decision
uses the probe in the plugin.

## Frame results and decision

**Measured.** A original without OBNG, B previous OBNG, C
AttachWorld=2. A B C C B A. Slot 1 unless indicated.
Desktop 134810, 135033, 135557 slot 4, 141820, 143706,
150632 slot 2. Dual 135515, 135756, 140032, 140308, 141304,
141540. The run IDs include waiting for the exclusive lock.
Use only intervals in [1,55] s from the ride mark.

**Measured.** Desktop exclusions. C 135254 had a 2.548 s
host sampling gap inside the scenario before the ride.
B 142041 and A 143926 had gaps of 2.814 and 3.980 s before
the first mark. Retain the strict trace check. Repeated the
affected arms. Omit otherwise valid A 142308 to keep the
reverse order after replacing B. Other exclusive rides
intervened. The repeats were not back to back.

**Measured.** Pooled intervals. All times in ms. Peak mean
averages the maxima from 14 bands. Diagonal lists both peaks
at 35 s. GPU columns cover both scene passes together.

| Mode | Arm | Frames | FPS | Mean | p99 | Worst | Peak mean | Diagonal | GPU mean / worst |
|---|---|---:|---:|---:|---:|---:|---:|---|---:|
| Desktop | A | 21,213 | 196.45 | 5.090 | 9.001 | 50.035 | 25.787 | 50.035 / 40.454 | — |
| Desktop | B | 22,392 | 207.35 | 4.823 | 8.212 | 22.264 | 15.321 | 22.155 / 22.264 | — |
| Desktop | C | 22,135 | 204.98 | 4.879 | 8.415 | 24.329 | 15.653 | 24.329 / 22.709 | — |
| Dual | A | 3,894 | 36.07 | 27.724 | 55.554 | 122.213 | 60.315 | 88.887 / 122.213 | 23.140 / 60.843 |
| Dual | B | 4,043 | 37.45 | 26.702 | 44.448 | 66.670 | 40.483 | 55.560 / 66.670 | 22.016 / 44.745 |
| Dual | C | 4,037 | 37.40 | 26.739 | 44.448 | 66.674 | 43.652 | 66.670 / 66.674 | 22.053 / 45.558 |

**Derived.** Keep AttachWorld disabled. The faster frames
relative to A were already present in B. Relative to B,
desktop mean and worst grew by 0.056 and 2.065 ms. The
dual mean changed by 0.037 ms and the worst by 0.004 ms.
Neither crossing peak mean improved. A subsequent
[property array experiment](property-array-2026-12-30.md)
starts from B again.
