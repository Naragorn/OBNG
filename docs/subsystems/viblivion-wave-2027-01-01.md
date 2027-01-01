# Vegetation cost per eye and 32-lane Vulkan fragment groups, 2027-01-01

[Roadmap](engine-presentation.md) · [Paired inputs and API differences](viblivion-paired-2026-12-30.md#controls-and-exclusions) · [Earlier depth result](viblivion-depth-2027-01-01.md)

## What the two eyes cost

**Read.** In the pinned x64 merge (fork `bb00a7d`, upstream `4b5297a`),
`VR/Stereo.cpp` places the left and right cameras in that order. Each
calls `DrawWorld` on its own target. `Main.cpp` shares shadow maps via
`SecondView`. After both eyes, the restored game camera and left-eye
mirror are separate from the two main scenes. The OpenXR stand-in uses
the same view tangents as the OBVR mock, including horizontal asymmetry.

**Measured.** The previous build at `5ec5426` used the render thread,
original shaders and all experimental switches off. In XR trace `xr3ox`,
the road averaged 113.610 ms of GPU work per Present, worst 120.309.
Scene 82.767 / 87.053, post 16.020 / 17.717, water 8.686 / 8.854,
offscreen 0.098 / 0.158 and other 6.038 / 6.588 ms. Mean fence wait
104.874 ms overlaps that GPU work. Desktop trace `xr3od` recorded
8.040 / 10.507 ms GPU and 5.859 / 7.843 ms scene on the road.
The market was different. XR post was 15.766 / 17.839 ms and the
largest individual scene pass was number 132, 8.050 / 8.842 ms.

**Measured.** In all 210 market and 106 road Presents in XR and 1,757
market and 1,438 road Presents on desktop the ordered subset of tags
14, 405, 400, 407 was exactly 14 → 405 → 400 → 405 → 407 per view.
The offline parser at `b5f359c` rejects any other sequence. It checks
the sum of all intervals against each native scene time. This uses
existing timestamps and adds no rendering work.

**Derived.** Assign the first and second sequences to left and right
by the draw loop above. There was no separate eye identifier on the
timestamps. Each number is the mean / worst GPU interval in ms on the
road. The two 405 columns exclude 407. The interval ends at the next
marker and includes intervening work.

| View | Leaves 14 | First grass 405 | Second grass 405 | Grass shadow 407 |
|---|---:|---:|---:|---:|
| Desktop | 1.768 / 2.439 | 0.116 / 0.158 | 2.141 / 2.917 | 0.386 / 0.503 |
| Left | 13.372 / 13.502 | 0.555 / 0.567 | 16.513 / 16.570 | 1.958 / 2.113 |
| Right | 13.413 / 13.533 | 0.546 / 0.597 | 17.272 / 19.717 | 1.490 / 1.775 |

**Derived.** Grass 405 (34.886 ms) and leaves 14 (26.785 ms) account
for 74.51% of the road scene and 54.28% of the total measured GPU time in XR.
The second 405 accounts for 96.85%
of both grass intervals. Both views are expensive. This makes the work
inside the vegetation passes a higher priority than reducing CPU draw
submission. It does not by itself identify why Classic costs less.

## Class A experiment

**Read.** `de36d8d` requests a required subgroup size of 32 for the
fragment stage of six reviewed programs. This tests whether the device
can execute the same vegetation workload more efficiently with smaller
groups. The Deck reports a default of 64, a minimum of 32 and a maximum
of 64 with the fragment stage allowed. A reported default does not
establish which hardware wave size the unmodified driver picked.

**Read.** The opt-in private adapter checks extension, feature, range
and stage support at device creation. It leaves unsupported devices,
unrecognized programs and multisampled draws on their existing paths.
The [Vulkan stage requirements](https://docs.vulkan.org/refpages/latest/refpages/source/VkPipelineShaderStageCreateInfo.html)
apply at pipeline creation. The key bit differentiates the combined
pipeline and the fragment library. The adapter removes it before passing
the original alpha constant to the shader or persisting a manifest.
The candidate and control use one module, with no change to draw order,
draw count per input, textures, depth mode, samples or shader arithmetic.
The INI switches `bBenchWaveGrass` and `bBenchWaveLeaves` in Display
default to zero. The controls in `6c6648a` check key selection separately
from shader identity.

## Comparison with OBNG and the previous renderer

**Measured.** The Deck was on AC at the 15 W cap. These are fresh,
exclusive, headless harness launches. Same staged save, original plugins,
textures, meshes and shader packages. The full input tree matched
`fe42a6bbb77d567a6d3f50b05870f74c9fb84e89fa47721bc217edd845ef980e`.
The paired preset requested 1280 × 800 desktop or 4036 × 3376 per eye,
90 Hz and 63 mm IPD, original mips, HDR, grass, canopy and actor shadows,
reflections, no MSAA, no FSR and no sound. No light preset because
these are rendering tests. Both scenes use the same commands, noon,
weather, viewing direction and 12-second settled windows. No SteamVR,
reprojection or physical headset. No changes to either installed game.

**Measured.** The settled XR road positions differed by 3 units in X,
1 in Y and 0.1 in Z between OBNG and native. The desktop difference
was 0.5 in X and 1.3 in Y. Each native arm matched the other native
anchors in the same mode. The reported frames use completed game
intervals on desktop and completed stereo pairs in VR. The OpenVR
and OpenXR paths and camera implementations differ. The OBNG desktop
wrapper caught only the [known missing headset fields](viblivion-paired-2026-12-30.md#controls-and-exclusions)
with VR off. The complete script, observer, back buffer and plugin
checks passed. The OBNG XR scenario passed directly.

**Measured.** OBNG is the paired DLL at `0bafa79`. Previous means
`536930b05e3d3227add4b81dacf6dcef8f243b4bc413607b2a4d657e767315be`
with its experiments off. Off and Wave use the same new executable
`6b8910c04506d06da32bf85e239df25c8861232769bc3b4631965d89eb156fc7`.
Each cell after FPS is mean / worst frame interval in ms.

| Mode and ID | Market FPS | Market ms | Road FPS | Road ms |
|---|---:|---:|---:|---:|
| Desktop OBNG `xr3cd` | 97.053 | 10.304 / 15.458 | 89.230 | 11.207 / 17.094 |
| Desktop previous `xr3pd` | 153.713 | 6.506 / 27.259 | 122.817 | 8.142 / 19.168 |
| Desktop off `xr4od` | 153.855 | 6.500 / 16.012 | 123.253 | 8.113 / 18.495 |
| Desktop Wave `xr4bd` | 164.107 | 6.094 / 15.472 | 121.292 | 8.245 / 17.105 |
| XR OBNG `xr3cx` | 28.227 | 35.427 / 58.862 | 14.623 | 68.387 / 78.391 |
| XR previous `xr3px` | 17.686 | 56.543 / 59.980 | 8.935 | 111.922 / 112.623 |
| XR off `xr4ox` | 17.780 | 56.244 / 62.456 | 8.484 | 117.869 / 118.845 |
| XR Wave `xr4bx` | 17.900 | 55.865 / 61.369 | 8.365 | 119.541 / 121.192 |

**Measured.** The separate road profiles show different workloads.
XR mean draw counts were 3,732.8 vs 3,679.7 per Present. Grass 405
rose from 34.886 / 37.444 to 42.727 / 42.862 ms while leaves fell
from 26.785 / 26.936 to 26.216 / 26.403. Total GPU rose from
113.610 / 120.309 to 120.811 / 121.505. On desktop GPU totals were
8.040 / 10.507 and 8.111 / 9.255 with mean sampled clocks of
1,488 and 1,327 MHz. A shared preset does not guarantee identical
random grass placement or clocks. The market FPS difference also
cannot be assigned to this option from isolated runs.

## Within-run checks

**Measured.** ABBA and BAAB groups each contain two original and
two candidate Presents. Both eyes use the same setting per Present.
A matched group requires the same ordered shader, draw size and state
signature, element counts and draw counts per pass, no compile, readback
or ring overflow. This does not compare the underlying vertices, wind
or texture bytes across frames. All matched road blocks are included.
Values are reference and candidate mean / worst GPU milliseconds.

| Run | Pass | Reference | Wave | Faster blocks |
|---|---|---:|---:|---:|
| `xr4gx` XR ABBA | Grass | 37.7057 / 37.7510 | 37.6877 / 37.7252 | 20/25 |
| `xr4hx` XR BAAB | Grass | 39.3814 / 39.4330 | 39.3581 / 39.4289 | 19/24 |
| `xr4gx` XR ABBA | Leaves | 26.5655 / 26.7091 | 26.5307 / 26.7502 | 22/25 |
| `xr4hx` XR BAAB | Leaves | 26.6734 / 26.8006 | 26.6266 / 26.7791 | 21/24 |
| `xr4gd` desktop ABBA | Grass | 2.4305 / 10.6894 | 2.4339 / 6.3672 | 137/332 |
| `xr4hd` desktop BAAB | Grass | 2.2250 / 3.2542 | 2.2423 / 3.6269 | 145/353 |
| `xr4gd` desktop ABBA | Leaves | 1.8630 / 12.8088 | 1.8534 / 5.2945 | 159/332 |
| `xr4hd` desktop BAAB | Leaves | 1.7404 / 2.5575 | 1.7441 / 2.7148 | 163/353 |

**Derived.** The two XR pass means together decreased by 0.053 and
0.070 ms per pair. This is a small local difference. Desktop grass
went the other way in both orders. The full runs provide no evidence
of a net speedup. Leave the option off.

**Measured.** Replaying the same draw with the original attachments
restored found zero differing colour or depth bytes in eight desktop
and six XR comparisons. Six and five respectively wrote visible colour.
Each mode repeated one visible leaf, blended grass and unblended grass
comparison. All six repeats were stable. The captured keys were 1 and
129, both feeding alpha mode 1 to the same module. All six original
programs were byte-identical across the two reference timings and both
proof caches, with successful SPIR-V validation. This is sampled proof
for the reviewed content and device only.

## Concentration

**Measured.** Reusing the earlier controls `z01ox` and `z01od` with
the same previous executable, the offline ranking sums the largest
ten live draws in each frame and divides by all live invocations for
the same pass and blend state. Across 99 XR road frames 92 blended
grass draws per pair averaged 196.730 million invocations. The top
ten accounted for 81.701%. The corresponding desktop share was
89.786% of 10.730 million across 1,432 frames. XR leaves had
44.753% of 142.626 million in their top ten. The ranking excludes
depth controls. It measures neither unique pixels nor GPU time.

## Validation

**Measured.** The desktop core check `xr4vd` reported zero errors and
ten warnings for unconsumed shader inputs. XR synchronization validation
`xr4vx` reported zero errors and zero warnings. Neither run was scored.
The diagnostic XR road position was (-108145, -8627, 7110), outside
the paired timing tolerance. Validation launches include extra
screenshots. No timing conclusions use this launch.
The private fork suite passed 241 tests at the wave step. Device
negotiation and worker selection passed under 32-bit and 64-bit Clang
and under ASan and UBSan, including negative paths. All 170 CTest
targets passed. An optional binary comparison in TimeInfo did not run
because its local export was absent. The unmodified shader cache files
were checked with `spirv-val --target-env vulkan1.2` and the reference
keys in the [depth cache map](viblivion-depth-2027-01-01-keys.txt).

## Reproduction

**Read.** Start at `5ec5426` with the [existing private build and
paired inputs](viblivion-depth-2027-01-01.md#reproduce). Save the
executable as `build-engine/xr31/Oblivion.dual` before rebuilding.
Use fresh IDs. For the new path apply the adapter through `6c6648a`.
The original scene and quality script is unchanged. Run each line
only after the previous one ends. The concentration report reads the
previous [depth controls](viblivion-depth-2027-01-01.md).

```sh
set -e
run() { python3 -B tools/viblivion/paired_run.py --exclusive "$@"; }
run xr3ox:native:xr:profile xr3od:native:desktop:profile xr3pd:native:desktop \
    xr3px:native:xr xr3cx:classic:xr xr3cd:classic:desktop
bash tools/viblivion/bench_build_vegetation.sh --mixed-proof --repeat-proof
run xr4dp:native:desktop:wave-proof xr4xp:native:xr:wave-proof
PYTHONPATH=tools/viblivion python3 -B -c 'import json,sys
from vegetation_report import ROOT,proof
for name in sys.argv[1:]:
 p=ROOT/"runs"/name
 print(name,proof(p,json.loads((p/"meta.json").read_text())))' xr4dp xr4xp
run --shader-pairs 1 xr4gx:native:xr:wave xr4gd:native:desktop:wave
run --shader-pairs 2 xr4hd:native:desktop:wave xr4hx:native:xr:wave
run xr4bx:native:xr:wave xr4ox:native:xr xr4od:native:desktop xr4bd:native:desktop:wave
run --gpu-profile xr4ud:native:desktop:wave xr4ux:native:xr:wave
run --shader-validation core xr4vd:native:desktop:wave
run --shader-validation sync xr4vx:native:xr:wave
set -- xr3cd xr3pd xr4od xr4bd xr3cx xr3px xr4ox xr4bx xr4dp xr4xp
python3 -B tools/viblivion/vegetation_report.py --wave "$@"
python3 -B tools/viblivion/vegetation_report.py --wave --conditions "$@"
python3 -B tools/viblivion/vegetation_report.py --wave --details "$@"
set -- xr3ox xr4ux xr3od xr4ud
python3 -B tools/viblivion/vegetation_report.py --wave --gpu-profile "$@"
python3 -B tools/viblivion/eye_report.py "$@"
python3 -B tools/viblivion/scene_report.py "$@"
python3 -B tools/viblivion/shader_pair_report.py xr4gx xr4gd xr4hd xr4hx
python3 -B tools/viblivion/fragment_concentration.py z01ox z01od
python3 -B tools/viblivion/replay_report.py xr4dp xr4xp
```

[Intervals](viblivion-wave-2027-01-01.csv) · [Conditions](viblivion-wave-2027-01-01-conditions.csv) · [Profiles](viblivion-wave-2027-01-01-gpu.csv) · [Passes](viblivion-wave-2027-01-01-passes.csv) · [Views](viblivion-wave-2027-01-01-eyes.csv) · [Matched groups](viblivion-wave-2027-01-01-within.csv) · [Proof](viblivion-wave-2027-01-01-proof.json) · [Draws](viblivion-wave-2027-01-01-replays.csv) · [Concentration](viblivion-wave-2027-01-01-concentration.csv)
