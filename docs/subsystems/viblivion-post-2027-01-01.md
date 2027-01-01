# Which native image-space draws cost time, 2027-01-01

[Pass profile](viblivion-gpu-paired-2027-01-01.md) · [Per-draw aggregates](viblivion-post-2027-01-01.csv)

**Read.** The private observer in `1416369` brackets each post and
other draw with two GPU timestamps. It submits the same indexed
or non-indexed command inside the existing rendering scope. Slots
use the native command buffer, query pool and submission serial.
Unlabelled intervals are preserved as residuals. The offline reader
requires the individual intervals to sum to the native post and other
columns within 0.00051 ms per frame, allowing for CSV rounding.
Active windows exclude their first partial interval. Profile
launches with a post trace are excluded from ordinary FPS reports.

**Read.** The CSV key is the renderer's 64-bit hash of the translated
pixel program, vertex or index count, flags, viewport and target format.
Flags from bit zero are indexed, blend, alpha test, depth test and
depth write. Inputs describe the most common first four bindings as
width × height × Vulkan format. A binding need not be sampled. The
private package reader translated 316 pixel programs. It lists all
matches because multiple names can have identical translations.

**Measured.** Renderer `ba0155e`, SHA-256
`5eb14f0a29e3c0cffe20bd1fbbf3c1065e692a1647b0e095aaab189b8e0d6f55`.
Standalone timestamps on the same renderer-thread, asset and camera
setup as the [eight-arm comparison](viblivion-order-2027-01-01.md).
The first desktop profile `ps1d` had a 3.0095017 s host sample gap.
The reader rejected it. The table uses a replacement `ps2d`.
Timing includes instrumentation. Figures are mean / worst ms per
frame summed across calls with the same key. XR covers both eyes.

| Draw or residual | XR road ps1x | XR market ps1x | Desktop road ps2d | Desktop market ps2d |
|---|---:|---:|---:|---:|
| HDR004 full viewport | 4.354 / 4.533 | 4.573 / 5.155 | 0.195 / 0.420 | 0.271 / 1.301 |
| ISBLUR2003 full viewport | 4.349 / 4.374 | 4.521 / 5.101 | 0.179 / 0.417 | 0.269 / 1.297 |
| HDR002 512×512 | 1.035 / 1.096 | 1.094 / 1.234 | 0.565 / 1.251 | 0.804 / 3.834 |
| Other post intervals outside draws | 3.136 / 3.465 | 2.846 / 3.151 | 0.159 / 0.224 | 0.174 / 0.590 |
| Full-size copy program in other | 2.175 / 2.180 | 2.238 / 2.588 | absent | absent |

**Measured.** The road post intervals totalled 16.009 ms per XR frame
and 1.387 ms on desktop. The first 1009×844 HDR000 reduction alone
took 2.601 / 2.965 ms in XR. The full-size copy used one 4036×3376
format 44 input and one such output once per stereo pair. COPY000,
ISBLUR2001, ISHIT2000 and SLS1003 all share that translation.

**Read.** In the pinned fork, `TESShared/Renderer.cpp` enables
the blur shader alongside HDR under the Viblivion compile switch.
Its alternate branch suppresses the blur shader under HDR.
`BSShader/HDRShader.cpp` and `BSShader/BlurShader_P20.cpp` both
request clears for the full-size targets before compositing.
`VR/Stereo.cpp` uses an image-space operation for the left-eye mirror.

**Derived.** The full-size copy is consistent with the mirror.
The two full-resolution composites account for 54.4% of the XR road
post region. Source and receipt data support looking at unnecessary
traffic around these draws. Removing either effect, the mirror or
a mip level would change the comparison. The residual includes all
work outside the timed draw calls. It does not isolate a particular
barrier or clear operation.

**Unverified.** Exact effect equivalence to the Classic executable
and a gain from any change to these draws remain open. No shader,
clear, resolution or quality option was removed. No physical headset
or SteamVR measurement.

## Reproduction

**Read.** Use the [placement build prerequisites](viblivion-grass-placement-2027-01-01.md#reproduction),
a new name for each launch and sufficient space for two sparse traces.

```sh
q="$PWD/build-engine/xr31"
bash tools/viblivion/bench_build_placement.sh --opaque --gradients --post-trace --no-observer
clang++ -O2 -std=c++17 -Wall -Wextra -Werror -I"$q/fork/src/RHI/Vulkan" tools/viblivion/post_names.cpp \
    "$q/build/CMakeFiles/RHI.dir/src/RHI/Vulkan/DxsoTranslator.cpp.o" -o "$q/post_names"
"$q/post_names" "$q/input/Data/Shaders/shaderpackage017.sdp" > "$q/post-names.csv"
python3 -B tools/viblivion/paired_run.py --exclusive ps1x:native:xr:post-trace ps2d:native:desktop:post-trace
python3 -B tools/viblivion/post_report.py ps1x ps2d
```
