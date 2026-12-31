# Terrain and grass in the Viblivion render thread, 2026-12-31

[Workload](viblivion-paired-2026-12-30.md) · [Timings and tails](viblivion-geometry-2026-12-31.csv) · [Submission counters, hashes and GPU checks](viblivion-geometry-2026-12-31.json)

## Scope

**Read.** Both filters are class A experiments, off by default. They run
in the Linux x64 Vulkan back end of the pinned render-thread merge
(fork `bb00a7d`, upstream `4b5297a`, LandFuse enabled). The baseline is the
pre-port binary from `dc395fc`. OBNG's kernels are shared via `38cce32`.
The adapter is `f6f3e4f`. The gates for matched runs are in `92e8342` and
`249a711`. The private source archive stays outside Git. There was no
deployment, upstream modification or change to the player's game.

**Measured, scan and lvx on December 30.** A separate probe recorded shader
byte lengths, FNV-1a fingerprints, declaration, strides, offsets, index
sizes and state before submission. The 289 terrain vertices used one
104-byte vertex stream with two float4 weights at offsets 72 and 88,
and 1,019 strip primitives. The single-layer pair matched OBNG's 828/844-byte
programs. The fused vertex shader was 528 bytes, fingerprint `5f833822`.
Grass matched the GRASS2030/2004 pair. Its 52-byte vertex stride included
a float4 colour and a float selector at byte 48. Instrumented builds,
interrupted runs and yesterday's timing data are excluded.

**Read.** Static buffer uploads supply the weights, group checks and
bounds. A partial write discards the proof. Metadata belongs to the
resource. A new strip generation invalidates cached face selections.
Each terrain buffer keeps up to three recent layer sets. The API thread
copies the selected indices into the command stream. The worker uses
its existing upload ring and emits one indexed triangle list, falling
back to the full strip on ring allocation failure. No extra timed draw,
persistent replacement Vulkan object or cross-thread reference to a
cache entry is required.

**Derived.** With the checked programs and blend state, zero weight at all
three vertices gives zero layer contribution throughout a triangle.
The original strip parity determines the order. The base, point lights,
separate alpha passes, unknown shaders and incompatible state stay on
their original paths. For generated LandFuse colour passes the adapter
tags the exact shader at creation with the union of layers selected by
`LandFuseShaderFor`. Using just c3/c4 here could discard contributions
from other layers.

**Read.** Grass uses the original conservative bounds, wind, projection,
alpha test and fade rules. Only complete independent groups at the
ends of the range may be trimmed. Interior gaps remain in the draw.
Each eye uses its own live constants. A fully empty range needs no draw.
The application keeps the original vertex range, base and index buffer.
Unsupported layouts and selectors fall back to the original range.

## Image checks

**Read.** The proof mode backs up the live target, submits the unmodified
range, reads it back, restores the initial target, submits the candidate
with the same constants and compares the two readbacks byte for byte.
Grass also backs up, restores and compares depth. The layer state
disallows depth and stencil writes. Different fill bytes catch unwritten
readbacks. These launches are excluded from timing. The JSON lists the
number of bytes changed by the original draw against the untouched
target under `painted`. These are bytes, not pixel counts.

**Measured.** The desktop pilot `m31pd` found no differences, but all
three sampled fused draws were occluded. The diagnostic in `7b381dc`
tries up to 48 early fused desktop draws and stops after two contribute
colour. It does not change the timed filter. Only final-build proofs
`m31pd2` and `m31px2` count. The check rejects a route with no contributing
draw, a mismatched byte, a failed snapshot or an unexpected resolution.

**Measured.** The native C++17 adapter tests passed with and without
ASan and UBSan. They cover both grass group sizes, invalid selectors,
shader creation failures, all 255 nonempty terrain masks, partial writes,
new strip generations and forced ring allocation failure. The original
32-bit tests `GrassTrimLogicTest` and `TerrainLayerLogicTest` passed.
The isolated `bench_test_with_fork.sh` run passed 187 tests after `29f4632`. The local
function and file size check found no violations.

**Measured.** The final build matched all 21 desktop and 13 stereo
draw comparisons. Seven samples in each mode changed the initial target,
including every path below. The remaining draws did not change colour.
No differing colour bytes were found. No grass depth bytes differed.

| Program | Desktop contributing / tested | VR contributing / tested |
| --- | ---: | ---: |
| Single-layer terrain | 3 / 10 | 3 / 6 |
| Fused terrain colour | 2 / 5 | 2 / 2 |
| Grass | 2 / 6 | 2 / 5 |

**Unverified.** These samples do not certify every frame, modded shader
or eye. The combined diagnostic exercises both independent routes on
the actual Vulkan targets. Cross-engine image equivalence remains unverified.

## Controls and exclusions

**Measured.** The [paired workload](viblivion-paired-2026-12-30.md#controls-and-exclusions)
used the same stock save, load order, noon weather, stopped game clock,
headings and camera targets. The two 12-second windows start 22 and 56
seconds after the scripted origin. The road is a fixed stop after a
cell change. Scoring uses complete intervals only, with no screenshots
or GPU readbacks. All runs used the full preset because both rendering
quality and timing matter. The light preset would change both. The
classic slot and native launcher use the same exclusive locks.

**Measured.** The first December 31 controls with physical joystick
input enabled failed the camera check. In `g31cd` the X position
changed from 32322.0 to 32383.1 at the market and in `g31cx` from
32319.9 to 32381.2. The native diagnostic runs also drifted.
These controls, the interrupted `g31rd` and the preliminary `p31d`
and `p31x` comparisons are excluded.

**Read.** Since `a632133` both launchers use one INI preset with `bUse Joystick=0`
under Controls in the harness only. The Deck's game configuration
is untouched. The paired checker still requires a four-unit XY and
32-unit Z tolerance, the expected cell for native, and a level view
with heading zero.

**Read.** Desktop uses game-loop intervals at 1280 × 800. VR counts
complete stereo deliveries at 4036 × 3376 per eye with a 90 Hz
stand-in and 63 mm IPD. No SteamVR. The Classic desktop wrapper reports
a generic headset failure for the three absent VR-only fields.
The desktop checker separately validates the frame stream and
back buffer. The VR run must pass with two eye passes.

**Unverified.** Matching controls do not establish equal pixels across
the engines. Their renderer APIs, shaders and presentation boundaries
differ. The results do not cover headset compositing, reprojection,
a live mod collection, continuous travel, cell load latency or combat.

**Measured.** The desktop battery-only tests and the later AC tests
use separate cohorts. The earlier series ended before its combined
run completed. In its road window, `m31rd` averaged 1079.8 MHz on
the GPU and `m31ld` averaged 1528.3 MHz, both with a 15 W limit.
The gap from 92.8 to 124.9 FPS is confounded. No battery frame times
enter the AC comparison. The two completed, intrusive proofs above
served as image checks only and used the exact same binary, inputs
and render settings as the port in the AC series.

**Measured.** All scored runs used mains power and a sampled 15 W
cap on the Deck with RADV VANGOGH. The GPU clock was automatic. The
classic reference is the OBNG preset from `0bafa79` with its existing
optimizations enabled. On the native side the renderer thread and
LandFuse remained enabled. Both engines ran full-resolution HDR, the
same shadow settings, original mip levels, identical grass distances,
no FSR or MSAA, and no sound.

## Frame times

**Measured.** The CSV gives the full sample counts, tail percentiles,
number of intervals over budget, resident memory and sampled GPU load.
Each entry below gives FPS followed by mean and worst interval in ms.
The two stops were measured in one exclusive launch per variant and mode.
Mean interval determines FPS. Each VR interval covers both eyes.

| Desktop | Market FPS | Mean / worst ms | Road FPS | Mean / worst ms |
| --- | ---: | ---: | ---: | ---: |
| OBNG | 96.45 | 10.368 / 14.477 | 86.20 | 11.602 / 15.423 |
| Viblivion baseline | 159.69 | 6.262 / 14.659 | 124.68 | 8.021 / 17.802 |
| Landscape | 163.22 | 6.127 / 16.352 | 129.70 | 7.710 / 15.664 |
| Grass | 162.30 | 6.161 / 14.818 | 123.78 | 8.079 / 17.597 |
| Both | 162.95 | 6.137 / 14.854 | 126.39 | 7.912 / 17.644 |

| VR | Market pairs/s | Mean / worst ms | Road pairs/s | Mean / worst ms |
| --- | ---: | ---: | ---: | ---: |
| OBNG | 27.85 | 35.903 / 48.710 | 14.67 | 68.178 / 75.221 |
| Viblivion baseline | 17.52 | 57.075 / 62.717 | 8.52 | 117.415 / 130.600 |
| Landscape | 18.14 | 55.139 / 62.270 | 8.93 | 112.007 / 112.784 |
| Grass | 17.73 | 56.414 / 64.473 | 8.45 | 118.393 / 125.656 |
| Both | 17.72 | 56.428 / 65.557 | 8.33 | 119.984 / 120.687 |

**Measured.** The native road clock averaged 1544.8, 1552.8, 1546.5
and 1510.6 MHz on desktop for baseline, landscape, grass and both.
All four VR road runs averaged 1600 MHz. VR baseline, landscape and
combined road anchors were (−108136, −8619, 7110), while grass was
(−108139, −8618, 7110). Every native desktop stop matched the requested
integer position. Positions are in the JSON file.

**Derived.** The Landscape-only road mean fell by 0.311 ms on desktop
and 5.408 ms in VR. Desktop p95 rose from 9.413 to 9.660 ms, and
intervals longer than 11.11 ms rose from 15 / 1495 to 31 / 1556.
Grass and the combination did not show a consistent win. The grass
filter removes whole ranges the GPU could already reject cheaply.
A triangle count alone says little about fragment cost.

## Submitted geometry

**Measured.** Whole-launch counters from the unprofiled AC runs, including
load and transition frames. Percentages use only the eligible triangles
of that pass. The 512 nondegenerate faces of a landscape patch form the
denominator, excluding strip connectors. These are selection counts on
the API side. They do not measure screen coverage or GPU execution time.

| Run | Single-layer omitted | Fused colour omitted | Grass omitted | Empty grass draws |
| --- | ---: | ---: | ---: | ---: |
| Desktop Landscape `e31ld` | 70.31% | 34.03% | off | — |
| Desktop Grass `e31gd` | off | off | 20.96% | 16,178 |
| Desktop Both `e31bd` | 70.40% | 33.98% | 23.06% | 22,809 |
| VR Landscape `e31lx` | 71.76% | 36.33% | off | — |
| VR Grass `e31gx` | off | off | 37.29% | 4,645 |
| VR Both `e31bx` | 71.84% | 36.31% | 38.01% | 4,621 |

## Reproduce

Follow the [private build procedure](viblivion-paired-2026-12-30.md#reproduce)
through `bench_build_stereo.sh`. Keep that executable for the reference.
The geometry build copies it to `Oblivion.preport` once before modifying
the private tree. `bBenchLand` and `bBenchGrass` in Display activate the
two independent filters. `bBenchGeometryProof` enables intrusive
readbacks for diagnostics only. Use fresh run IDs and do not compile
or run another workload during a timed arm.

```sh
bash tools/viblivion/bench_build_geometry.sh
python3 -B tools/viblivion/paired_run.py --exclusive \
  m31pd2:native:desktop:proof m31px2:native:xr:proof \
  e31rx:native:xr:reference e31bx:native:xr:both \
  e31gx:native:xr:grass e31lx:native:xr:land \
  e31rd:native:desktop:reference e31bd:native:desktop:both \
  e31gd:native:desktop:grass e31ld:native:desktop:land \
  e31cd:classic:desktop e31cx:classic:xr
set -- m31pd2 m31px2 e31rx e31bx e31gx e31lx e31rd e31bd e31gd e31ld e31cd e31cx
python3 -B tools/viblivion/geometry_report.py "$@"
python3 -B tools/viblivion/geometry_report.py --details "$@"
python3 -B tools/viblivion/paired_run.py --exclusive --gpu-profile \
  v31lx:native:xr:land v31gx:native:xr:grass \
  v31bx:native:xr:both v31rx:native:xr:reference \
  v31ld:native:desktop:land v31gd:native:desktop:grass \
  v31bd:native:desktop:both v31rd:native:desktop:reference
python3 -B tools/viblivion/geometry_report.py --gpu-profile \
  v31lx v31gx v31bx v31rx v31ld v31gd v31bd v31rd
```
