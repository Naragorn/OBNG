# Viblivion Vulkan scene breakdown, 2026-12-31

[Roadmap](engine-presentation.md) · [Geometry trials](viblivion-geometry-2026-12-31.md) · [All measured passes](viblivion-scene-2026-12-31.csv)

## Which work dominates the road?

**Measured.** The grass and leaf intervals together account for 59.976 ms
of the 81.452 ms VR road scene (73.63%) and 3.930 ms of the 5.799 ms
desktop road scene (67.77%). This excludes the separate simple-shadow
pass. The market has a different leader, pass 132. All times below
are mean / worst milliseconds per Present including both eyes in XR.
The maxima may be on different frames.

| Run | Window | Presents | Scene | Grass 405 | Leaves 14 | Grass shadow 407 | ADT_Shp 132 |
|---|---|---:|---:|---:|---:|---:|---:|
| s31x | Market | 210 | 21.773 / 25.813 | 0.211 / 0.249 | 1.687 / 1.921 | 0.036 / 0.044 | 7.879 / 8.930 |
| s31x | Road | 106 | 81.452 / 86.095 | 33.930 / 36.163 | 26.046 / 26.237 | 3.766 / 4.210 | 1.348 / 1.509 |
| s31d | Market | 1821 | 1.729 / 7.392 | 0.092 / 0.427 | 0.097 / 0.329 | 0.019 / 0.078 | 0.588 / 2.413 |
| s31d | Road | 1440 | 5.799 / 7.161 | 2.115 / 2.659 | 1.815 / 2.281 | 0.402 / 0.485 | 0.163 / 0.189 |

**Read.** The private overlay at `071d166` tags nonempty pass lists,
individual passes and the separate distant batch path on the API
thread. Pass numbers refer to the PC 1.2 enum in
`BSShader/BSShaderProperty.h`. The draw's tag travels in queue order to
the Vulkan worker. An input change in the scene uses the existing
`ProfMark` query pool directly, avoiding the rendering break in
`W_BeginEvent`. The previous tag owns the interval to the next marker.
Untagged work is -1. This includes setup, state changes, waits or work
until the next tag and does not isolate a single fragment shader.

**Read.** The worker writes a bounded private trace only with GPU profiling
enabled. `scene_report.py` joins by Present ID and checks every window
against the existing three-decimal `gpu_scene` values within 0.00051 ms.
It rejects missing frames, overflow, truncated records and invalid
durations. Inactive passes count as zero in the mean. The `active`
column counts frames containing at least one such interval.

**Measured.** All 3,577 measured Presents reconciled. The same
[paired controls](viblivion-paired-2026-12-30.md#controls-and-exclusions)
used Linux Vulkan, render thread on, mains power, 15 W, desktop
1280 × 800 and a fixed 4036 × 3376 per eye XR stand-in at 90 Hz,
IPD 63 mm. No SteamVR compositor or reprojection. Both geometry
filters and stereo release were off. The road position for `s31x`
was (-108136, -8619, 7110), within the existing tolerance of
(-108139, -8618, 7110). The scene binary SHA-256 was
`43cee9aed7f45383bd27d4a29c68406a464eebba7c5bcffc171ef8c3439c7f25`.

**Measured.** For context the earlier coarse VR road profile `v31rx`
recorded 113.319 / 124.066 ms total GPU and 82.355 / 90.891 ms scene.
The detailed `s31x` total was 112.819 / 118.567. Desktop `v31rd` had
7.958 / 9.328 ms total GPU and 5.788 / 6.887 ms scene. The detailed
`s31d` total was 8.030 / 9.694.

**Derived.** These profiles localize the work. Additional timestamps
can affect scheduling. The coarse and detailed binaries also differ
in the presence of the opt-in geometry code. These numbers establish
neither zero measurement overhead nor a rendering speedup.

## Reproduce

Use the [private geometry build](viblivion-geometry-2026-12-31.md#reproduce)
through `bench_build_geometry.sh` first. Use fresh run IDs and do not
compile or run another workload alongside a measurement.

```sh
bash tools/viblivion/bench_build_scene.sh
python3 -B tools/viblivion/paired_run.py --exclusive \
  s31x:native:xr:profile s31d:native:desktop:profile
python3 -B tools/viblivion/scene_report.py s31x s31d
```
