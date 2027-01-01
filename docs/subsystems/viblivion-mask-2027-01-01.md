# Single-sample alpha coverage on vegetation, 2027-01-01

[Road GPU costs](viblivion-gpu-paired-2027-01-01.md) · [Coverage counters](viblivion-coverage-2027-01-01.md) · [Layout controls](viblivion-raster-2027-01-01.md)

**Read.** Class A trial `6ff1749`, private x64 executable SHA-256
`d70b3828a87a2aacba71ad4016621d4236c046f1603e07d449804202ab47e1f7`.
`[Display] bBenchSampleCoverage` defaults off. In six fingerprinted
fragment programs, run the exact alpha comparison after the original
texture reads. Write the [Vulkan sample mask](https://docs.vulkan.org/refpages/latest/refpages/source/SampleMask.html)
instead of executing the final discard. Initialize coverage before
the disabled and ALWAYS exits. Keep the original module for multisample
pipelines. No change to geometry, filtering, shader depth or drawing
order. No additional draw in timing runs. This tests scheduling cost.
It does not avoid executing the fragment shader.

## Output check

**Measured.** The private Python suite passed 268 tests. Shader selection
and the fallback ran in 32 and 64 bits and with ASan and UBSan. The
negative test of a missing reference deliberately aborts a child.
Package 017 matched exactly four grass and two leaf programs. In each
capture `spirv-val --target-env vulkan1.2` accepted all twelve cached
modules. The six pairs retained 1, 3, 3, 5, 1 and 1 static texture
sample instructions in GRASS2002 through 2005 and STLEAF2000 and 2001.
Only the candidates wrote coverage. Only the references retained a kill.

**Measured.** In `mk1xp` five of six sampled draws changed colour.
In `mk1dp` six of eleven did. All 17 comparisons read zero different
colour and depth bytes. Repeating A/B on the same saved input was
stable for a visible leaf, blended grass and unblended grass in each
resolution. The sampled bytecodes were 232, 652 and 452 bytes. This
does not exercise the other three programs on visible geometry.

## Within-process measurements

**Measured.** Road GPU ms per Present, both eyes together in XR.
Match four consecutive presentations by ordered shader, draw range
size and render states with no new pipeline, compilation, readback or
ring overflow. Presentation order A/B/B/A in phase 1 and B/A/A/B in
phase 2. A is the original module. The whole GPU timing below requires
a match on both vegetation passes. Mean / worst in milliseconds.

| Run | Blocks | Grass A | Grass B | Leaves A | Leaves B | Whole GPU A | Whole GPU B |
|---|---:|---|---|---|---|---|---|
| mk1ax XR | 24 | 43.472 / 43.561 | 43.558 / 43.655 | 25.879 / 26.005 | 25.896 / 26.043 | 121.355 / 122.260 | 121.408 / 121.890 |
| mk1bx XR | 25 | 35.740 / 35.796 | 35.799 / 35.842 | 26.139 / 26.361 | 26.153 / 26.322 | 113.528 / 114.169 | 113.635 / 114.702 |
| mk1ad desktop | 348 | 2.204 / 2.592 | 2.219 / 2.559 | 1.829 / 2.129 | 1.829 / 2.119 | 8.235 / 9.352 | 8.265 / 9.387 |
| mk1bd desktop | 343 | 2.421 / 10.680 | 2.428 / 4.683 | 1.732 / 12.366 | 1.721 / 3.623 | 8.312 / 40.213 | 8.312 / 15.394 |

**Derived.** The masked grass draw sequence was faster in 1/24 and
1/25 XR blocks. The difference in whole GPU means was +0.052 and
+0.107 ms. In both desktop phases the median paired time increased
for grass, leaves and total GPU. One desktop reference frame was a
large outlier. Retain the original path. No frame-rate saving.

## Separate launches

**Measured.** The [eight-arm comparison](viblivion-mask-2027-01-01.csv)
reuses the Classic and saved native controls from the
[placement checks](viblivion-grass-placement-2027-01-01.md#live-timing-with-the-observer-removed).
All arms used asset manifest `fe42a6bbb77d`, the same save, scripted
route, time, weather, unscaled HDR preset and exclusive slots. The
classic desktop runner still reported the three missing headset fields
when VR was disabled. The script, plugin and frame checks passed with
that specific exception. Native used the render thread. All experiments
apart from the named switch were off. No observer, queries or readbacks
in these runs. XR was simulated at 4036×3376 per eye and 90 Hz,
IPD 63 mm. Desktop was 1280×800. Mean and worst in ms.

| Run | Renderer | Market FPS / mean / worst | Road FPS / mean / worst |
|---|---|---:|---:|
| pc1cx | OBNG XR | 27.556 / 36.290 / 47.396 | 14.373 / 69.574 / 74.983 |
| pc1px | Previous XR | 17.288 / 57.842 / 64.946 | 7.856 / 127.287 / 132.839 |
| mk1ox | Off XR | 17.481 / 57.204 / 66.363 | 8.119 / 123.164 / 131.409 |
| mk1nx | Mask XR | 17.504 / 57.129 / 62.925 | 8.724 / 114.629 / 115.909 |
| pc1cd | OBNG desktop | 103.999 / 9.616 / 13.769 | 92.249 / 10.840 / 23.248 |
| pc1pd | Previous desktop | 156.857 / 6.375 / 14.923 | 122.427 / 8.168 / 16.258 |
| mk1od | Off desktop | 153.203 / 6.527 / 16.906 | 125.201 / 7.987 / 16.379 |
| mk1nd | Mask desktop | 152.684 / 6.549 / 15.784 | 122.247 / 8.180 / 19.528 |

**Derived.** The better isolated XR road time with the mask does not
survive the controlled pairs. The two measured reference grass means
alone differ by 7.733 ms between processes. Grass layout, timings,
driver and camera are not identical between engines. The live FPS
rank is not a causal estimate of the shader change.

**Unverified.** No new layer validation, MSAA timing, SteamVR compositor,
physical headset, other drivers or mod-specific shader variants tested.
No game installation or player settings changed.

## Reproduction

**Read.** Start with the [pre-survey control and private tree](viblivion-grass-placement-2027-01-01.md).
The [matched blocks](viblivion-mask-2027-01-01-within.csv) include
the total GPU row added by `ea80f6e`. See [replays](viblivion-mask-2027-01-01-proof.json)
and [conditions](viblivion-mask-2027-01-01-conditions.csv).
Use fresh names. Commands below omit the already recorded control
launches. The private compiler environment must already be in PATH.

```sh
q="$PWD/build-engine/xr31"
bash tools/viblivion/bench_build_placement.sh --no-observer
clang++ -O1 -std=c++17 -DBENCH_SHADER_KEYS -DBENCH_MASK_KEYS -I"$q/fork/src/RHI/Vulkan" \
    -I"$q/fork/src/ThirdParty/shaderc/include" tools/viblivion/test_vegetation.cpp \
    "$q/build/CMakeFiles/RHI.dir/src/RHI/Vulkan/DxsoTranslator.cpp.o" -ldl -o "$q/mask_key_test"
"$q/mask_key_test" "$q/input/Data/Shaders/shaderpackage017.sdp" > "$q/mask-module-keys.txt"
python3 -B tools/viblivion/paired_run.py --exclusive mk1xp:native:xr:mask-proof mk1dp:native:desktop:mask-proof
python3 -B tools/viblivion/mask_modules.py "$q/mask-module-keys.txt" mk1xp mk1dp
python3 -B tools/viblivion/paired_run.py --exclusive --shader-pairs 1 mk1ax:native:xr:mask mk1ad:native:desktop:mask
python3 -B tools/viblivion/paired_run.py --exclusive --shader-pairs 2 mk1bd:native:desktop:mask mk1bx:native:xr:mask
python3 -B tools/viblivion/shader_pair_report.py --whole mk1ax mk1ad mk1bd mk1bx
python3 -B tools/viblivion/paired_run.py --exclusive mk1nx:native:xr:mask mk1ox:native:xr mk1od:native:desktop mk1nd:native:desktop:mask
set -- pc1cd pc1pd mk1od mk1nd pc1cx pc1px mk1ox mk1nx mk1dp mk1xp
python3 -B tools/viblivion/vegetation_report.py --mask "$@"
```
