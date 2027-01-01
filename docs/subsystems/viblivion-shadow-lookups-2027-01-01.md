# Grass discard and shadow filtering, 2027-01-01

[Pass profile](viblivion-gpu-paired-2027-01-01.md) · [Earlier helper test](viblivion-vegetation-2027-01-01.md) · [Draw order](viblivion-order-2027-01-01.md)

## What changes

**Read.** Class C, zero tolerance for colour and depth byte differences
in replays. Disabled by default. Revision `4957106` adds two private
probes on the exact 652-byte GRASS2004.pso and its 3,128-byte translation.
Other programs are left alone. All tests are in the isolated renderer
thread build. No placement correction or other trial is enabled.

**Derived.** Alpha uses the diffuse texture, the original threshold
and the interpolated fade. It does not depend on either shadow lookup.
An implicit texture lookup after a divergent discard would be unsafe.
[GLSL texture and derivative functions](https://docs.vulkan.org/glsl/latest/chapters/builtinfunctions.html)
and [Vulkan derivative operations](https://docs.vulkan.org/spec/latest/chapters/shaders.html)
distinguish implicit derivatives from gradients supplied by the program.
Calculate both pairs of UV gradients in uniform control flow, retain
the implicit diffuse read and perform the same alpha test. After a
failed test discard the fragment. Otherwise use the captured gradients
for the two remaining texture lookups. The test compares fine and
coarse derivatives separately. Neither choice guarantees a match to
implicit filtering across hardware.

**Measured.** The private shader package test selected only the
reviewed program and rejected edited source. The compiler key was
recomputed from each translation. The captured SPIR-V files passed
`spirv-val --target-env vulkan1.2`. Disassembly showed three implicit
reads on the original. Each test had one implicit read, two derivatives
per axis at the requested rate, a kill instruction and two explicit
gradient reads. This is a check on the pinned compiler output.

## First readbacks

**Measured.** Executable
`c875e102d1958625d5623908d2fadfc13a12b1c81c50b084bcbc0d7ddd766abb`.
The original and test shared the draw input and a saved colour and
depth buffer. Repeat both after the first visible result and after
a difference. No reference or candidate changed on its own repeats.
The visible column counts nonzero writes to the colour buffer.

| Run | Setting | Draws | Visible | Different draws | Colour bytes | Depth bytes | Worker submissions |
|---|---|---:|---:|---:|---:|---:|---:|
| gr1fd | Fine desktop | 10 | 7 | 6 | 2,612 | 0 | 173,668 |
| gr1fx | Fine XR | 6 | 4 | 3 | 5,180 | 0 | 14,886 |
| gr1cx | Coarse XR | 8 | 6 | 0 | 0 | 0 | 15,379 |
| gr1cd | Coarse desktop | 16 | 3 | 0 | 0 | 0 | 182,289 |

**Measured.** The fine runs failed the image gate. No speed measurement
of that variant. The full set of worker submissions with this grass
tag had one shape and filter state for the two shadow resources
including repeats. Stage 1 was 512×512, format 133 and ten mip
levels with linear minification, magnification and mip filtering.
Stage 2 was 256×256, format 44 and one mip level with linear
minification and magnification and no mip filtering. Both had zero
mip bias, base level zero, maximum anisotropy one and forced override
zero. These are binding properties. They do not prove texture identity.

## Second controls

**Read.** `ba0155e` adds a third route called canopy. Leave the first
shadow lookup and the diffuse lookup implicit, before the discard.
Only the second shadow lookup uses explicit LOD zero after it.
Require the measured 256×256 one-level format 44 shape, a 2D
single-sampled input, linear minification and magnification, no mip
filtering or base-level offset and no forced anisotropy. A different
binding or multisampling takes the original path. This tests single
level sampling without changing a filter, texture or resolution.

**Measured.** Executable
`5eb14f0a29e3c0cffe20bd1fbbf3c1065e692a1647b0e095aaab189b8e0d6f55`.
Same settings, fresh processes, two more coarse launches and the first
two canopy controls. Identical shadow binding properties in all four.
All four original and candidate SPIR-V pairs passed validation.
In canopy, disassembly confirmed the two implicit reads before the
kill and the single explicit LOD read afterwards. The worker checked
module selection on both paths during each canopy replay.

| Run | Setting | Draws | Visible | Different draws | Colour bytes | Depth bytes | Worker submissions |
|---|---|---:|---:|---:|---:|---:|---:|
| gr2cd | Coarse desktop | 9 | 7 | 0 | 0 | 0 | 188,011 |
| gr2cx | Coarse XR | 8 | 5 | 0 | 0 | 0 | 15,427 |
| gr2md | Canopy desktop | 8 | 7 | 0 | 0 | 0 | 189,923 |
| gr2mx | Canopy XR | 8 | 6 | 0 | 0 | 0 | 15,272 |

**Unverified.** These 57 comparisons of the two remaining routes
include 34 with visible writes. They are samples on one device and
driver. They cannot establish equivalence for all camera positions,
texture contents, derivatives or hardware.

## Timings

**Measured.** Switches in `f739b5f`, renderer
`20ccd1514bcfc50ab5668a5e89c5c3977b0a4bf86929ed7e45cbea70590cd40d`.
Saved reference and test modules were both available in-process.
The worker recorded actual module identity, the state key, command
order and draw size. A is original and B is the named trial. Both
eyes share one choice per Present. ABBA and BAAB launches start
with different grass layouts. Each four-frame block controls the
order-sensitive draw signature of the affected grass program only.
Other passes and the wind can vary. Blocks with pipeline creation,
shader compilation, readback or a ring overflow are excluded from
the matched table. All blocks, medians and market windows are in the
[coarse](viblivion-shadow-lookups-2027-01-01-coarse-within.csv) and
[canopy](viblivion-shadow-lookups-2027-01-01-canopy-within.csv) exports.

Road in ms, mean / worst individual frame. The final column counts
blocks where the test mean was lower than the original.

| Run | Trial | Mode | Order | Blocks | A grass | B grass | A GPU | B GPU | Faster grass / GPU |
|---|---|---|---|---:|---:|---:|---:|---:|---:|
| gl1cx | coarse | xr | ABBA | 25 | 37.987 / 38.100 | 38.020 / 38.096 | 115.302 / 117.797 | 115.250 / 116.669 | 4 / 15 |
| gl1cd | coarse | desktop | ABBA | 363 | 2.052 / 2.447 | 2.042 / 2.464 | 7.940 / 9.171 | 7.922 / 9.303 | 218 / 186 |
| gl1bd | coarse | desktop | BAAB | 357 | 2.148 / 8.053 | 2.133 / 5.494 | 8.110 / 34.508 | 8.057 / 19.249 | 210 / 203 |
| gl1bx | coarse | xr | BAAB | 25 | 38.985 / 39.052 | 38.996 / 39.047 | 116.215 / 117.972 | 116.209 / 118.177 | 6 / 15 |
| gl1mx | canopy | xr | ABBA | 24 | 40.066 / 40.127 | 40.075 / 40.141 | 118.814 / 119.643 | 118.784 / 119.798 | 10 / 12 |
| gl1md | canopy | desktop | ABBA | 352 | 2.589 / 4.993 | 2.577 / 4.757 | 8.299 / 15.639 | 8.275 / 14.508 | 228 / 206 |
| gl1nd | canopy | desktop | BAAB | 359 | 2.099 / 3.825 | 2.100 / 5.904 | 8.069 / 14.167 | 8.074 / 22.342 | 195 / 202 |
| gl1nx | canopy | xr | BAAB | 23 | 43.663 / 43.743 | 43.679 / 43.768 | 121.782 / 123.356 | 121.774 / 123.643 | 7 / 10 |

**Derived.** The grass pass was faster in just 10/50 matched XR
groups for coarse and 17/47 for canopy. Both replicated slight
regressions on that pass. The small negative whole-frame means are
not supported by a corresponding improvement on the altered pass.
Desktop coarse improved the grass median by 0.00388 and 0.00518 ms
per group. The second launch of that test had a 34.508 ms whole
GPU maximum on the reference. Canopy's desktop grass median fell
by about 0.0048 ms in each launch. Its second mean did not improve and
the longest GPU frame grew from 14.167 to 22.342 ms.
Keep both opt-in. The rejected fine path remains proof-only.

## Unprofiled runs

**Measured.** The two [coarse](viblivion-shadow-lookups-2027-01-01-coarse.csv)
and [canopy](viblivion-shadow-lookups-2027-01-01-canopy.csv)
matrices share the four earlier OBNG and Viblivion controls and
two new off controls. [Coarse conditions](viblivion-shadow-lookups-2027-01-01-coarse-conditions.csv)
and [canopy conditions](viblivion-shadow-lookups-2027-01-01-canopy-conditions.csv)
list the anchors, clocks and temperatures. The OBNG desktop runner
reported the [known missing headset fields](viblivion-paired-2026-12-30.md#controls-and-exclusions)
with VR off. OBNG XR used dual stereo. Same resolution, nominal rate,
IPD, save, settings, asset manifest and exclusive harness. XR uses OpenVR on OBNG and OpenXR on Viblivion. No SteamVR.
FPS and mean / worst complete interval in ms.

| Run | Renderer | Market FPS / mean / worst | Road FPS / mean / worst |
|---|---|---:|---:|
| pc1cd | OBNG desktop | 103.999 / 9.616 / 13.769 | 92.249 / 10.840 / 23.248 |
| pc1pd | Previous desktop | 156.857 / 6.375 / 14.923 | 122.427 / 8.168 / 16.258 |
| gl1od | Off desktop | 156.920 / 6.373 / 15.121 | 126.106 / 7.930 / 19.089 |
| gl1yd | Coarse desktop | 156.612 / 6.385 / 14.225 | 128.159 / 7.803 / 16.983 |
| gl1td | Canopy desktop | 151.958 / 6.581 / 23.415 | 124.235 / 8.049 / 18.883 |
| pc1cx | OBNG XR | 27.556 / 36.290 / 47.396 | 14.373 / 69.574 / 74.983 |
| pc1px | Previous XR | 17.288 / 57.842 / 64.946 | 7.856 / 127.287 / 132.839 |
| gl1ox | Off XR | 17.628 / 56.728 / 63.957 | 8.034 / 124.478 / 125.039 |
| gl1yx | Coarse XR | 17.188 / 58.179 / 70.971 | 8.422 / 118.732 / 120.054 |
| gl1tx | Canopy XR | 17.418 / 57.411 / 62.543 | 8.811 / 113.500 / 118.661 |

**Measured.** Both modules were identical across all six launches of
each family. Each cached module passed validation and the instruction
check. Actual worker selections matched the requested schedule, with
zero fallbacks. 289 tests passed in the private suite for this build.

**Derived.** The 10.978 ms gap between off and canopy in the
independently launched XR road scenes is not a measured saving from
this shader. The matched GPU comparison shows the affected pass
slightly slower in both orders. Different placement, boost frequency
and host conditions limit comparisons between processes.

**Unverified.** No Vulkan layer or physical headset check of either
timing switch. No default change or deployment.

## Reproduction

**Read.** Use the [private placement setup](viblivion-grass-placement-2027-01-01.md#reproduction),
the same four `pc1` controls and new names for reruns.
The fine diagnostic is expected to fail the colour gate on the
measured machine. It has no timing switch. Keep all probes exclusive
and separate from normal frame-rate checks.

```sh
q="$PWD/build-engine/xr31"
bash tools/viblivion/bench_build_placement.sh --opaque --gradients --post-trace --no-observer
clang++ -O1 -std=c++17 -DBENCH_GRAD_KEYS -I"$q/fork/src/RHI/Vulkan" \
    -I"$q/fork/src/ThirdParty/shaderc/include" tools/viblivion/test_grass_gradient.cpp \
    "$q/build/CMakeFiles/RHI.dir/src/RHI/Vulkan/DxsoTranslator.cpp.o" -ldl -o "$q/gradient_key_test"
"$q/gradient_key_test" "$q/input/Data/Shaders/shaderpackage017.sdp" > "$q/canopy-keys.txt"
python3 -B tools/viblivion/paired_run.py --exclusive gr1fd:native:desktop:fine-proof gr1fx:native:xr:fine-proof gr1cx:native:xr:coarse-proof gr1cd:native:desktop:coarse-proof
python3 -B tools/viblivion/gradient_report.py "$q/canopy-keys.txt" gr1cx gr1cd
python3 -B tools/viblivion/paired_run.py --exclusive gr2mx:native:xr:canopy-proof gr2md:native:desktop:canopy-proof gr2cd:native:desktop:coarse-proof gr2cx:native:xr:coarse-proof
python3 -B tools/viblivion/gradient_report.py "$q/canopy-keys.txt" gr2mx gr2md gr2cd gr2cx
python3 -B tools/viblivion/paired_run.py --exclusive --shader-pairs 1 gl1cx:native:xr:coarse gl1mx:native:xr:canopy
python3 -B tools/viblivion/paired_run.py --exclusive --shader-pairs 1 gl1md:native:desktop:canopy gl1cd:native:desktop:coarse
python3 -B tools/viblivion/paired_run.py --exclusive --shader-pairs 2 gl1bd:native:desktop:coarse gl1nd:native:desktop:canopy gl1nx:native:xr:canopy gl1bx:native:xr:coarse
python3 -B tools/viblivion/shader_pair_report.py --whole gl1cx gl1cd gl1bd gl1bx
python3 -B tools/viblivion/shader_pair_report.py --whole gl1mx gl1md gl1nd gl1nx
python3 -B tools/viblivion/paired_run.py --exclusive gl1yx:native:xr:coarse gl1ox:native:xr gl1tx:native:xr:canopy gl1td:native:desktop:canopy gl1od:native:desktop gl1yd:native:desktop:coarse
python3 -B tools/viblivion/trial_matrix.py coarse pc1cd pc1pd gl1od gl1yd pc1cx pc1px gl1ox gl1yx
python3 -B tools/viblivion/trial_matrix.py canopy pc1cd pc1pd gl1od gl1td pc1cx pc1px gl1ox gl1tx
```

**Read.** To reproduce the rejected fine control separately,
`python3 -B tools/viblivion/gradient_report.py "$q/canopy-keys.txt" gr1fd gr1fx`
prints the measured byte counts before rejecting the comparison.
