# Grass locality with scissored Vulkan draws, 2027-01-01

[Roadmap](engine-presentation.md) · [Per-eye profile and concentration](viblivion-wave-2027-01-01.md#concentration) · [Paired inputs](viblivion-paired-2026-12-30.md#controls-and-exclusions)

**Derived.** The top ten blended grass draws accounted for 81.701%
of the measured XR invocation count within this class. Test the
hypothesis that processing smaller screen regions of a large draw
improves locality enough to offset repeated vertex processing.
Invocation count alone does not establish a bandwidth bottleneck.

**Read.** Class B experiment `5a96197`, private opt-in overlay
`--tiles`. Keep the original program, all indices, viewport and
attachments. Issue the indexed draw over disjoint rectangles in the
original scissor. Each pixel retains all primitives in the original
order. Boundaries align to 2 × 2 derivative groups, with any partial
tiles at the far edges. Restore the original scissor before returning
to the renderer. The original draw is the fallback. No change to
density, distance, wind, shadows, filtering, alpha, blending or samples.

**Read.** The worker only considers the reviewed GRASS2030 and GRASS2004
combination, single-sample depth-tested and depth-writing indexed
batches with blending and the GREATER alpha test, 6,840 or 13,680
indices, zero base and start, no active game query, no second colour
attachment or stencil test. The projection of every eighth instance is
a cost estimate using this eye's constants. A miss or unsupported size
keeps one draw. No visibility decision follows from this heuristic.
The option is `iBenchGrassTile` in Display, default zero. The normal
private build excludes this extra overlay.

**Read.** At 512-pixel edges a selected draw becomes 56 draws for a
4036 × 3376 eye or six for a 1280 × 800 desktop. At 1024 the counts
are sixteen and two. The worker counts extra calls and repeated
indices. In a separate picture launch the original and trial start
from the same backed-up colour and depth.
The worker receipts checked by `da6a9bd` require one original and the
full expected number of scissored draws, including the repeated pair.
The timing runs do no picture readbacks.

**Measured.** The tile coverage tests marked each pixel exactly once
at desktop, full eye, 4096 × 4096 and odd 2049 × 1537 sizes with 512
and 1024 edges. Worker stubs checked the real dispatch, scissor
restoration, physical counters, original indices and fallback paths.
Both tests passed under 32-bit and 64-bit Clang and ASan/UBSan.

## Same-draw colour and depth checks

**Measured.** The 512-pixel experiment covered three desktop samples
in `xr5dp` and four XR samples in `xr5xp`. The 1024-pixel experiment
covered three in `xr6dp` and four in `xr6xp`. All 14 comparisons had
zero differences in colour and depth. Three draws per launch changed
colour and one of those was repeated. All four repeats were stable.
The two samples with no visible contribution are included. These checks
cover the sampled draws on this GPU only.

## Matched road GPU work

**Read.** A denotes the same executable with the original draw and B
the trial. Alternate in groups of four in the same process, ABBA for
512 and BAAB for 1024. The timing report matches ordered grass program
hashes, index counts and the recorded render states, total index and
draw counts and the eligible draw count within each group. It rejects
groups with shader or pipeline creation, readbacks or ring overflows.
Every eligible B draw must split into the expected number of draws.
The grass intervals use pass 405 in both views in XR. GPU totals
cover a complete Present. The signature does not establish identical
wind, projected fragments or texture data across frames.

**Measured.** Mean / worst ms per frame or stereo pair in matched
groups. Extra draws are physical calls per candidate frame averaged
over both B frames in every group. The last column counts groups with
a smaller mean on B.

| ID | Mode | Edge | Extra draws | Metric | A | B | Mean change | Faster |
|---|---|---:|---:|---|---:|---:|---:|---:|
| `xr5gx` | XR | 512 | 1155 | Grass | 37.0519 / 37.0858 | 43.5605 / 43.6016 | +6.5086 | 0/24 |
| `xr5gx` | XR | 512 | 1155 | Total GPU | 115.5017 / 116.3020 | 122.0379 / 123.2830 | +6.5362 | 0/24 |
| `xr5gd` | Desktop | 512 | 15 | Grass | 2.1366 / 2.5541 | 2.2561 / 2.5803 | +0.1196 | 5/360 |
| `xr5gd` | Desktop | 512 | 15 | Total GPU | 7.9158 / 9.1650 | 8.0363 / 9.1880 | +0.1205 | 64/360 |
| `xr6hd` | Desktop | 1024 | 2 | Grass | 2.3733 / 2.8080 | 2.3955 / 2.8586 | +0.0222 | 70/356 |
| `xr6hd` | Desktop | 1024 | 2 | Total GPU | 8.2049 / 9.3640 | 8.2308 / 9.4090 | +0.0259 | 120/356 |
| `xr6hx` | XR | 1024 | 315 | Grass | 41.0068 / 41.0499 | 42.4744 / 42.5278 | +1.4676 | 0/24 |
| `xr6hx` | XR | 1024 | 315 | Total GPU | 119.6111 / 120.2870 | 121.0289 / 121.5710 | +1.4178 | 0/24 |

**Derived.** Splitting these draws did not improve locality enough to
reduce their measured cost. The 21 selected draws per stereo pair
cost 1,155 extra calls at 512, and 315 at 1024. The grass pass and
the total GPU interval each regressed in all 24 XR road groups at
each size. Desktop grass was slower on average at both sizes. No
market group issued a split. The smaller rectangles were rejected
after profiling. Only the less costly 1024 case continued to ordinary
frame timing. The two trials use different launches and phase orders.
Only compare A with B within each row to attribute the change.

## Full frame intervals

**Measured.** Reuse the fresh [OBNG and previous controls](viblivion-wave-2027-01-01.md#comparison-with-obng-and-the-previous-renderer)
from this investigation. These are separate exclusive launches with
the same save, noon, weather, camera commands and quality preset.
Desktop 1280 × 800, simulated Dream Air 4036 × 3376 per eye at 90 Hz
with 63 mm IPD. No SteamVR, compositor measurement or reprojection.
Each scene is a 12-second window after settling. The native controls
match each other's recorded positions per mode. Classic uses OpenVR
and native uses OpenXR, with the small recorded camera differences
and the known VR-off status on the OBNG desktop run documented above.
Independent launches can vary in grass placement and GPU clocks.

**Measured.** Off and 1024 use one executable with SHA-256
`29b94b664ce956a655e832cf7e99dd77e27211be023448c6202d23cf2e05d0de`.
The render thread was active for all native runs. The other
experimental switches were off. No GPU instrumentation, picture
replays or validation layers entered these timings. Each cell after
FPS gives mean / worst frame interval in ms.

| Mode and ID | Market FPS | Market ms | Road FPS | Road ms |
|---|---:|---:|---:|---:|
| Desktop OBNG `xr3cd` | 97.053 | 10.304 / 15.458 | 89.230 | 11.207 / 17.094 |
| Desktop previous `xr3pd` | 153.713 | 6.506 / 27.259 | 122.817 | 8.142 / 19.168 |
| Desktop off `xr5od` | 156.190 | 6.402 / 21.901 | 127.455 | 7.846 / 19.170 |
| Desktop 1024 `xr6bd` | 158.352 | 6.315 / 15.142 | 126.892 | 7.881 / 17.129 |
| XR OBNG `xr3cx` | 28.227 | 35.427 / 58.862 | 14.623 | 68.387 / 78.391 |
| XR previous `xr3px` | 17.686 | 56.543 / 59.980 | 8.935 | 111.922 / 112.623 |
| XR off `xr5ox` | 17.642 | 56.684 / 61.600 | 8.546 | 117.015 / 117.503 |
| XR 1024 `xr6bx` | 17.561 | 56.944 / 62.813 | 8.263 | 121.016 / 122.896 |

**Derived.** Compared with the same executable off, the 1024 trial
increased the road mean by 4.001 ms in XR and 0.035 ms on desktop.
The XR worst increased by 5.393 ms. The desktop worst fell by 2.041 ms.
The size of the XR regression between launches is larger than the
1.418 ms GPU difference within `xr6hx`. The latter controls the
recorded workload more closely. The higher desktop FPS relative to
the previous executable also occurred with the option off. Neither
size merits enabling. Keep the extra draws out of the default build.

**Measured.** The 32 launches in these two reports have disjoint time
intervals. Each recorded the same asset manifest. A fresh comparison
of all staged files against it passed. All 247 Python tests in the
private fork suite and all 170 CTest targets passed. The optional
TimeInfo check against `re/export/time-info/0x0047D150/bytes.bin`
was unavailable. The comparison tool rejects mixed sizes, duplicate
or missing controls, differing native positions, unexpected physical
draw totals and attempts to score a diagnostic run.

**Unverified.** These tests do not explain the full VR gap to OBNG.
A useful next control would replay a fixed grass distribution and
compare projected area, fragment invocations and passing samples for
the same material, camera and eye on both renderers. The vegetation counters
in this comparison cover only native. A shared preset does not
establish identical rasterized geometry across engines.

## Reproduction

**Read.** Follow the [previous and OBNG run instructions](viblivion-wave-2027-01-01.md#reproduction)
through the first six controls and keep the previous executable as
`build-engine/xr31/Oblivion.dual`. Apply the private build at `da6a9bd`.
Use fresh IDs for new runs. Run sequentially, with one exclusive
launch at a time. The reports below use the additional timing checks
at `c48515e`. The last two commands require both picture launches
and score only the eight ordinary launches.

```sh
set -e
bash tools/viblivion/bench_build_vegetation.sh --tiles --mixed-proof --repeat-proof
run() { python3 -B tools/viblivion/paired_run.py --exclusive "$@"; }
run xr5dp:native:desktop:tile512-proof xr5xp:native:xr:tile512-proof
python3 -B tools/viblivion/tile_report.py --proof xr5dp xr5xp
run --shader-pairs 1 xr5gx:native:xr:tile512 xr5gd:native:desktop:tile512
run xr6xp:native:xr:tile1024-proof xr6dp:native:desktop:tile1024-proof
python3 -B tools/viblivion/tile_report.py --proof xr5dp xr5xp xr6xp xr6dp
run --shader-pairs 2 xr6hd:native:desktop:tile1024 xr6hx:native:xr:tile1024
python3 -B tools/viblivion/tile_report.py xr5gx xr5gd xr6hd xr6hx
run xr6bx:native:xr:tile1024 xr5ox:native:xr xr5od:native:desktop xr6bd:native:desktop:tile1024
set -- xr3cd xr3pd xr5od xr6bd xr3cx xr3px xr5ox xr6bx xr6dp xr6xp
python3 -B tools/viblivion/tile_report.py --timings "$@"
python3 -B tools/viblivion/tile_report.py --conditions "$@"
```

[Intervals](viblivion-tiles-2027-01-01.csv) · [Conditions](viblivion-tiles-2027-01-01-conditions.csv) · [Matched groups](viblivion-tiles-2027-01-01-within.csv) · [Picture checks](viblivion-tiles-2027-01-01-proof.json)
