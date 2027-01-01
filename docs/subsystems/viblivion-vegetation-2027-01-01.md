# Earlier vegetation alpha testing on the Deck, 2027-01-01

[Invocation baseline](viblivion-fragments-2026-12-31.md) · [Timing CSV](viblivion-vegetation-2027-01-01.csv) · [Host and anchors](viblivion-vegetation-2027-01-01-conditions.csv) · [GPU](viblivion-vegetation-2027-01-01-gpu.csv) · [All passes](viblivion-vegetation-2027-01-01-passes.csv) · [Replays](viblivion-vegetation-2027-01-01-proof.json) · [Blended replays](viblivion-vegetation-2027-01-01-blended.json) · [Invocation controls](viblivion-vegetation-2027-01-01-fragments.csv)

## Hypothesis and scope

**Measured.** The [first counters](viblivion-fragments-2026-12-31.md)
found 240.023 million grass and 144.208 million leaf fragment shader
invocations per road stereo pair. Blending was on for 232.270 million
grass invocations. The sample suggested little depth rejection for
leaves. The driver exposed no direct early depth rejection counter.

**Derived.** Moving blended grass in front of other draws risks changing
their composition. An earlier alpha comparison inside the same program
could instead save work after the diffuse fetch. It cannot retroactively
prevent an invocation. The useful test is how much GPU time and complete
frame time change at the same quality.

**Read.** Class A experiment `ff4b45f`, private overlay, default off.
At shader build time, the code checks generated GLSL length, 64-bit FNV
fingerprint and operation count for four grass and two leaf programs
from package 017. All other programs retain the generic path. The
existing alpha computation and test move just after the diffuse fetch.
Where grass reuses the register for shadows, the code restores the
diffuse value at its original site. Grass requires
[demotion to a helper invocation](https://docs.vulkan.org/refpages/latest/refpages/source/VK_EXT_shader_demote_to_helper_invocation.html)
to preserve neighboring derivatives for subsequent implicit-LOD reads.
If unavailable the grass path stays off. The two leaf programs have no
subsequent texture fetch and keep discard. Shader compilation failure
selects the original program and invalidates the run for comparison.
There is no change to depth state, blending, alpha reference, wind,
geometry, draw order, textures, resolution or number of submissions per
draw in the measured path.

## Same-draw checks

**Read.** Under `bBenchEarlyProof`, the worker first uses the original
module on the same indexed draw, with colour and depth backed up. It
restores both inputs, submits the candidate draw and compares every
returned byte. A visible draw changes at least one colour byte compared
with the backup. A second diagnostic in `a7dc536` changes the sample
filter to require blending on grass. It leaves the shader code alone.
Timing and GPU pass measurements use neither replay nor readback.

**Measured.** The initial restricted diagnostic `z31pd` did not reach
a clean quit. The reason remains unverified. The expanded build verifies
the presence of both modules before sampling. The earlier aborted timing
run `z31bx` and its unpaired reference `z31rx` contribute no timing here.

| Run | Target | Draw pairs | Visible leaves | Visible grass | Grass blending | Different colour / depth bytes |
|---|---|---:|---:|---:|---|---:|
| z31pd2 | Desktop | 6 | 3 | 3 | Off | 0 / 0 |
| z31px2 | XR | 7 | 3 | 1 | Off | 0 / 0 |
| j01bdp | Desktop | 6 | 3 | 3 | On | 0 / 0 |
| j01bxp | XR | 6 | 3 | 3 | On | 0 / 0 |

**Measured.** The two blended diagnostics used binary SHA-256
`c840a0ddc209c15f8b9ffa9fade938821848d3ae86522774c1c2f1683c81c1cb`.
Rebuilding with the regular sample filter reproduced the exact bytes
of the original diagnostic binary in `z31pd2`.

**Unverified.** These samples cover particular shader variants, masks
and views. They do not prove equality for every shader, weather, mod or
headset. No deployment was performed.

## Conditions

**Read.** The [paired controls](viblivion-paired-2026-12-30.md#controls-and-exclusions)
fix save, content, weather, time, viewpoint targets, FOV, quality
settings and 12-second windows on the market and road. Full 1280 × 800
desktop, 4036 × 3376 per eye for a 90 Hz Dream Air profile, 63 mm IPD.
Desktop uses main-loop intervals. XR counts completed eye pairs. Classic
uses an OpenVR stand-in with two world passes, native uses a local OpenXR
stand-in. No SteamVR compositor, reprojection or headset latency is
measured. These are matched requested inputs. The engines take different
paths and their outputs are not proven identical.

**Measured.** OBNG `0bafa79` used the same DLL and INI hashes as the
[paired comparison](viblivion-paired-2026-12-30.md#what-ran). The native
controls run the [pinned merge](viblivion-paired-2026-12-30.md#what-ran)
with `RenderThread=1`. The previous executable is the pre-counter,
[alpha trial build](viblivion-alpha-2026-12-31.md) with its optional
paths off, SHA-256
`6734504634b48a2d0b9d98e7de2ec7edcbe2da50a73fcd3098362b3216e880f3`.
The switch-off control, single switches and combined variant use
`2cd38254786bd0a07e283a91c46db667f2dda1a9b0d5a2bb0e1f8f7d9f4bb4d7`.
The within-build on/off contrast isolates the shader change. The
previous executable also differs in instrumentation and code layout.

**Measured.** The OBNG desktop harness `j01cd` exited 1 solely because
the generic headset check expected eye textures, rate and IPD while VR
was disabled. The script finished, the observer verified a 1280 × 800
back buffer, and the reporter accepted that exact desktop exception.
OBNG XR `j01cx` passed. Both showed the plugin, terrain mode 2, asset
startup and AttachBoundReuse. In these VR launches OBNG's road position
was (−108139, −8618, 7109.9) and the main Viblivion comparisons used
(−108136, −8619, 7110), within the existing tolerance. All launches ran
exclusively on AC with a 15 W limit. GPU clocks and actual scene contents
could still vary. See the [per-window conditions](viblivion-vegetation-2027-01-01-conditions.csv).

## Complete intervals without diagnostic queries

**Measured.** Frames or stereo pairs per second · mean / worst ms.
The first XR run with both switches preceded the off control. Desktop
ran off first. The repeated trials reverse both orders. These are
independent launches, with no interpolation or removal of bad frames.

| Run | Mode | Path | Market | Road |
|---|---|---|---:|---:|
| j01cd | Desktop | OBNG | 105.62 · 9.468 / 25.637 | 92.61 · 10.798 / 14.681 |
| j01rd | Desktop | Previous | 156.65 · 6.384 / 18.453 | 123.79 · 8.078 / 17.166 |
| j01od | Desktop | Off | 159.40 · 6.274 / 14.630 | 123.51 · 8.096 / 23.890 |
| j01gd | Desktop | Grass | 153.40 · 6.519 / 21.977 | 126.79 · 7.887 / 19.252 |
| j01ld | Desktop | Leaves | 153.74 · 6.505 / 23.317 | 121.60 · 8.224 / 19.239 |
| j01bd | Desktop | Both | 159.25 · 6.279 / 14.651 | 129.44 · 7.726 / 16.385 |
| r01od | Desktop | Off, repeat | 156.77 · 6.379 / 14.519 | 120.58 · 8.293 / 19.175 |
| r01bd | Desktop | Both, repeat | 155.85 · 6.417 / 16.959 | 125.86 · 7.945 / 23.914 |
| j01cx | XR | OBNG | 28.54 · 35.037 / 44.590 | 15.23 · 65.667 / 74.929 |
| j01rx | XR | Previous | 17.71 · 56.457 / 67.889 | 8.55 · 116.929 / 117.828 |
| j01ox | XR | Off | 17.96 · 55.664 / 61.245 | 8.52 · 117.435 / 121.439 |
| j01gx | XR | Grass | 17.80 · 56.185 / 63.032 | 8.60 · 116.338 / 117.029 |
| j01lx | XR | Leaves | 18.14 · 55.111 / 60.018 | 8.28 · 120.783 / 122.085 |
| j01bx | XR | Both | 17.64 · 56.693 / 63.177 | 8.48 · 117.880 / 119.922 |
| r01ox | XR | Off, repeat | 17.36 · 57.591 / 69.001 | 8.23 · 121.511 / 123.305 |
| r01bx | XR | Both, repeat | 17.37 · 57.569 / 69.094 | 8.45 · 118.347 / 120.438 |

**Derived.** On desktop the two within-build road comparisons favored
the candidate by 0.370 and 0.348 ms on average, with opposite movements
in the worst interval. Market means rose slightly in both. On the XR
road the candidate cost 0.445 ms more in the first pair and 3.164 ms
less in the reverse pair. The two off means alone differed by 4.076 ms.
Neither the cross-engine gap nor these run-level differences can be
assigned to the shader without controlling draw variation.

## Separate GPU timestamps on the road

**Measured.** Mean / worst ms per Present, both eyes together in XR.
Draws are the mean for the full frame. The pass attribution and total
checks follow the [scene breakdown](viblivion-scene-2026-12-31.md).
These launches have no invocation queries, depth replays or image reads.

| Run | Mode | Path | Mean MHz | GPU | Scene | Grass | Leaves | Draws |
|---|---|---|---:|---:|---:|---:|---:|---:|
| u01od | Desktop | Off | 1445.2 | 8.048 / 9.311 | 5.835 / 6.822 | 2.100 / 2.517 | 1.810 / 2.126 | 1575.1 |
| u01bd | Desktop | Both | 1431.0 | 8.054 / 9.310 | 5.848 / 6.962 | 2.157 / 2.574 | 1.814 / 2.288 | 1587.1 |
| v01od | Desktop | Off, repeat | 1449.5 | 8.254 / 10.856 | 6.037 / 8.093 | 2.404 / 3.289 | 1.738 / 2.387 | 1604.9 |
| v01bd | Desktop | Both, repeat | 1427.3 | 7.990 / 9.797 | 5.781 / 7.234 | 2.143 / 2.715 | 1.790 / 2.300 | 1579.9 |
| u01ox | XR | Off | 1572.8 | 116.402 / 124.719 | 85.533 / 92.610 | 38.025 / 42.119 | 26.283 / 26.923 | 3726.3 |
| u01bx | XR | Both | 1600.0 | 114.994 / 115.458 | 84.172 / 84.546 | 36.749 / 36.790 | 25.863 / 26.021 | 3679.6 |
| v01ox | XR | Off, repeat | 1600.0 | 117.966 / 119.081 | 87.207 / 87.874 | 39.585 / 39.784 | 26.825 / 27.028 | 3775.3 |
| v01bx | XR | Both, repeat | 1600.0 | 120.279 / 122.868 | 89.396 / 90.155 | 42.057 / 42.126 | 26.044 / 26.299 | 3718.2 |

**Derived.** The sign of the grass interval change reverses in both
modes. Even with the same scene request the first XR profile pair
differed in mean GPU frequency and draw count. Leaf GPU means fell
in both XR trials but rose on desktop. A matching isolated frame-level
win did not follow.

## Invocation and depth controls

**Read.** The diagnostic option in `5fecb31` runs the existing
[three-draw depth control](viblivion-fragments-2026-12-31.md#what-the-counters-measure)
on the same executable with both options either off or on. The
normal timing report refuses both the diagnostic INI and a counter
trace. The comparison checks the binary, runtime, content, runner
and non-overlap across all four launches. Only live draws enter the
per-Present means. An ALWAYS count above zero marks a covered pair.
The estimate is one minus summed live invocations divided by summed
ALWAYS invocations on the same sampled draws.

**Measured.** Road only below. IDs ending in `x` mean XR, `d` desktop.
The `o` arm is off, the `b` arm has both changes. See the
[raw totals](viblivion-vegetation-2027-01-01-fragments.csv) for the
market, primitive counts, individual denominators and NEVER controls.

| Run | Pass | Draws / Present | Invocations, M mean / worst | With blending, M mean | Covered / sampled | Depth estimate |
|---|---|---:|---:|---:|---:|---:|
| f01ox | Grass | 216.0 | 236.480 / 241.405 | 228.937 | 24 / 24 | 40.206% |
| f01ox | Leaves | 554.0 | 140.972 / 142.776 | 0.000 | 24 / 24 | 3.033% |
| f01bx | Grass | 221.0 | 222.787 / 229.599 | 215.574 | 25 / 25 | 40.832% |
| f01bx | Leaves | 552.0 | 139.068 / 140.790 | 0.000 | 24 / 24 | 2.771% |
| f01bd | Grass | 97.0 | 12.098 / 13.237 | 11.573 | 54 / 60 | 32.448% |
| f01bd | Leaves | 220.0 | 8.534 / 8.657 | 0.000 | 60 / 60 | 3.54% |
| f01od | Grass | 94.0 | 11.214 / 12.260 | 10.638 | 55 / 60 | 28.467% |
| f01od | Leaves | 220.0 | 7.968 / 8.215 | 0.000 | 58 / 59 | 1.976% |

**Measured.** The NEVER control returned zero invocations in every group.

**Derived.** The controls can estimate suppression from the live depth
function on the sampled draws. They do not measure an exact hardware
Early-Z percentage. The ordinal and covered area vary across launches.
For instance the two stereo road grass controls see different ALWAYS
denominators and different draw and primitive counts. Moving work inside
a shader does not eliminate its initial invocation. There is no evidence
here that the change itself reduced the number of shader invocations.

## Decision and checks

**Derived.** Leave `bBenchEarlyGrass` and `bBenchEarlyLeaves` off by
default. The image checks passed, but the road results do not establish
a consistent gain for both targets. The next comparison alternates the
original and candidate modules in the same process, checks the bound
module per Present and groups equal draw signatures. Measure the effect
of the final alpha test separately from the depth-function controls.

**Measured.** The private fork suite passed 204 Python tests at
`5fecb31`. The two 32-bit GrassTrimLogic and TerrainLayerLogic tests,
native geometry tests with and without ASan and UBSan, alpha and scene
fixtures, and the six reviewed private shader translations passed. The
local function and file size check reported zero violations. Raw readbacks, private traces and image files stayed in the worktree. Only the aggregate results and tools are shared.

## Reproduce

Use the [invocation setup](viblivion-fragments-2026-12-31.md#reproduce)
through `bench_build_fragments.sh`. Use the source at `5fecb31`, fresh run
names and one exclusive launch at a time. The `previous` option requires
the saved pre-counter `Oblivion.alpha`. The two regular replay IDs below
come from the earlier proof session. Those proofs used the binary
reproduced by the second build command. Do not mix the blended-only
diagnostic binary into the timing matrix.

```sh
bash tools/viblivion/bench_build_vegetation.sh --blended-proof
python3 -B tools/viblivion/paired_run.py --exclusive j01bdp:native:desktop:early-proof j01bxp:native:xr:early-proof
python3 -B tools/viblivion/blend_report.py j01bdp j01bxp
bash tools/viblivion/bench_build_vegetation.sh
python3 -B tools/viblivion/paired_run.py --exclusive z31pd2:native:desktop:early-proof z31px2:native:xr:early-proof
python3 -B tools/viblivion/paired_run.py --exclusive j01rx:native:xr:previous j01bx:native:xr:early j01ox:native:xr j01od:native:desktop j01bd:native:desktop:early j01rd:native:desktop:previous
python3 -B tools/viblivion/paired_run.py --exclusive j01cd:classic:desktop j01cx:classic:xr
python3 -B tools/viblivion/paired_run.py --exclusive j01gx:native:xr:early-grass j01lx:native:xr:early-leaves j01ld:native:desktop:early-leaves j01gd:native:desktop:early-grass
python3 -B tools/viblivion/paired_run.py --exclusive u01ox:native:xr:profile
python3 -B tools/viblivion/paired_run.py --exclusive --gpu-profile u01bx:native:xr:early u01bd:native:desktop:early
python3 -B tools/viblivion/paired_run.py --exclusive u01od:native:desktop:profile
python3 -B tools/viblivion/paired_run.py --exclusive r01bd:native:desktop:early r01od:native:desktop r01ox:native:xr r01bx:native:xr:early
python3 -B tools/viblivion/paired_run.py --exclusive v01od:native:desktop:profile
python3 -B tools/viblivion/paired_run.py --exclusive --gpu-profile v01bd:native:desktop:early v01bx:native:xr:early
python3 -B tools/viblivion/paired_run.py --exclusive v01ox:native:xr:profile
python3 -B tools/viblivion/paired_run.py --exclusive --fragment-probe f01ox:native:xr f01bx:native:xr:early f01bd:native:desktop:early f01od:native:desktop
timed="z31pd2 z31px2 j01rx j01bx j01ox j01od j01bd j01rd j01gx j01lx j01ld j01gd j01cd j01cx r01bd r01od r01ox r01bx"
gpu="u01ox u01bx u01bd u01od v01od v01bd v01bx v01ox"
python3 -B tools/viblivion/vegetation_report.py $timed
python3 -B tools/viblivion/vegetation_report.py --details $timed
python3 -B tools/viblivion/vegetation_report.py --conditions $timed
python3 -B tools/viblivion/vegetation_report.py --gpu-profile $gpu
python3 -B tools/viblivion/scene_report.py $gpu
python3 -B tools/viblivion/fragment_report.py --compare f01ox f01bx f01bd f01od
bash tools/viblivion/bench_test_with_fork.sh
```
