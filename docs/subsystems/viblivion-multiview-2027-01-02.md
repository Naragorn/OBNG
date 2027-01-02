# Vulkan multiview in the native XR worker, 2027-01-02

[Roadmap](engine-presentation.md) · [Paired conditions](viblivion-paired-2026-12-30.md#controls-and-exclusions)

**Read.** Class B (two ordered streams interleaved), experimental and off by
default. Private Linux harness only. Renderer `baf36ae`, harness checks `74d9551`,
Classic SPS observer `5f9e8ff`. The reviewed native archive is the VR fork `bb00a7d2` plus
upstream `4b5297a4` with the benchmark overlays at `4564b24`. The frozen
binary `Oblivion.clear` has SHA-256
`f7cd40be90b12c1f50d7d78dd050672302d20816c1a1e5746c275ab2af49b567`.
The multiview build is
`546475f1a2d31990877f4128ea338baf04d9f112aa5f587116e2b8b16a32a776`.
Classic used OBNG.dll
`745b347bed38bb636a0967159aa5596ea96dcf6a223c99cc346e55aab8d34c51`.

## What runs once

**Read.** Set `[VR] bVulkanMultiview=1` for the native OpenXR worker.
The render thread tags each world event before enqueuing it. Both cameras
still traverse the scene independently and retain their original culling,
transforms, animations, texture choices, draw order and constants. In the
worker a fixed-size packet list spans the two scene events. A common
full-size color and depth clear plus stable inputs permits one dynamic
rendering pass with a matching Vulkan pipeline view mask of 3. Layer zero
keeps the right eye (the last writer in the old path), layer one the left.

The vertex shader selects the original uniform slices by `gl_ViewIndex`.
A bounded forward search pairs identical geometry, raster state and
textures without sorting either eye. A shared draw also requires equal
fragment inputs. The original fragment SPIR-V is reused byte for byte.
Literal registers are checked individually. Relative addressing or a
large register set requires the whole range. Eye-specific draws use a
uniform cull distance for the other view. There is no change to position,
LOD, resolution, shadows, alpha tests, texture precision or sampling.

**Read.** Keep offscreen work and post-processing per eye. A right-eye
sample crossing a write (including a reflection update) forbids moving
that segment. A missing feature, incompatible target, query, unhandled
copy or clear, unavailable module or exhausted budget keeps the normal
path or drains the recorded operations in order. A successful shared
pass can still have single-eye draws and separate tails. A camera
traversal, a GPU scene pass and the final two submissions are three
different quantities. There is no claim of a single CPU traversal.

## Correctness and stability

**Measured.** The old executable (`mv02precore`) and the first checked
prototype (`mv02finalcore`) each produced ten
`VUID-vkCmdBindDescriptorSets-pDescriptorSets-01979` errors and two
`VUID-vkDestroyImage-image-01000` errors. Both runs were rejected.
**Read.** Successive reservations could straddle different uniform
buffers. The four offsets now refer to one reservation on rollover.
Session shutdown waits for the last eye copy before releasing the XR
images. The wait runs on teardown only. Both fixes also apply with
multiview off. Outstanding auxiliary views are retired on device exit.

**Measured.** `mv02fixcore` finished with zero errors and ten
`WARNING-Shader-OutputNotConsumed` warnings, the same warning category
and count as the original. `mv02fixsync` finished with zero errors and
zero warnings. Both ran the fused path in both scenes and captured two
distinct 4036 × 3376 eye images at both stops.

**Measured.** A version selecting every fragment input in GLSL changed
one half-float step at up to one pixel per eye in `mv02aa`. Direct
addressing changed up to 7,103 pixels in `mv02addr`. Both were rejected.
A full-block equality check in `mv02ps` left one comparison with zero
shared draws. This is also a failed test. The accepted test requires
actual pairs and exact equality, including a separate repeat control.

**Measured.** In `mv02fixproof`, use one captured frame at a time.
Draw each eye twice through the ordinary pipelines, then draw both via
the multiview pass. Compare both controls and both layers at the same
boundary before downstream processing. Two stereo samples per stop gave
eight matching RGBA16F, D32 and S8 attachments per type (109,004,288
pixel positions, zero differing bytes). Paired draws were 689 and 90
in the market, 1,129 and 1,129 on the road. This diagnostic uses about
1.06 GB of cached readback storage per pending sample. A separate
unscored market frame drained without merging. No timing is taken from
this launch.

**Unverified.** This compares the shared pass with the ordinary draw
pipelines on the same captured inputs. It cannot catch a recording
mistake common to both replays. The final composited image, all possible
mod shaders and views in a physical headset have no bit-exact proof.
Distinct final eye captures check delivery only. The renderer remains
opt-in.

## Paired timing

**Measured.** Exclusive AC runs on the Steam Deck, RADV VANGOGH, sampled
15 W limit. Rechecked staged input manifest
`fe42a6bbb77d567a6d3f50b05870f74c9fb84e89fa47721bc217edd845ef980e`.
Same `OBVRHarnessTall`, official load list, noon, stopped clock, weather,
head pose, 63 mm IPD, 90 Hz request, full 4036 × 3376 per eye and
quality preset. Same nested Gamescope size. No SteamVR, resizing, FSR,
screenshots, GPU profiler or validation during timing. Score complete
stereo intervals at 22–34 s and 56–68 s after the start mark.

**Measured.** Classic logged an 8072 × 3376 single-pass target and
one world pass with two eye copies. The native programs ran the render
thread. Both native paths settled at (32309, 69784, 3512) and
(−108136, −8619, 7110). Classic settled at (32309, 69784, 3511.9) and
(−108139, −8618, 7109.9) with the same commands. These small differences
are inside the existing positional tolerances. The old Proton/DXVK
OpenVR stack and native Vulkan/OpenXR stack have different presentation
boundaries, scheduling and shadows. Matching inputs do not establish
identical pixels across engines. These rates count completed stereo
pairs at the respective API boundaries. They exclude headset
compositing, reprojection, physical motion and motion-to-photon timing.

| Renderer and run | Stop | n | FPS | Mean ms | p95 ms | Worst ms | GPU busy | RSS MiB |
|---|---|---:|---:|---:|---:|---:|---:|---:|
| OBNG SPS `mv02c` | market | 370 | 30.906 | 32.356 | 39.810 | 51.033 | 97.5% | 601.5 |
| OBNG SPS `mv02c` | road | 176 | 14.815 | 67.497 | 69.001 | 70.130 | 99.4% | 595.3 |
| Previous Viblivion `mv02b` | market | 211 | 17.677 | 56.570 | 59.144 | 64.375 | 99.4% | 572.0 |
| Previous Viblivion `mv02b` | road | 102 | 8.627 | 115.921 | 116.384 | 116.665 | 98.7% | 608.2 |
| Previous Viblivion `mv02pretime` | market | 212 | 17.710 | 56.464 | 59.222 | 63.161 | 99.6% | 606.9 |
| Previous Viblivion `mv02pretime` | road | 100 | 8.407 | 118.945 | 119.424 | 119.591 | 99.5% | 632.5 |
| New build, off `mv02offtime` | market | 211 | 17.707 | 56.476 | 59.369 | 62.826 | 99.6% | 598.7 |
| New build, off `mv02offtime` | road | 100 | 8.448 | 118.374 | 118.843 | 119.038 | 99.5% | 637.7 |
| Multiview `mv02fixtime` | market | 203 | 16.959 | 58.965 | 62.594 | 66.214 | 99.5% | 611.5 |
| Multiview `mv02fixtime` | road | 99 | 8.362 | 119.591 | 120.102 | 120.217 | 99.7% | 631.1 |
| Multiview `mv02repeat` | market | 204 | 17.041 | 58.681 | 62.240 | 63.820 | 99.4% | 612.1 |
| Multiview `mv02repeat` | road | 106 | 8.858 | 112.887 | 113.392 | 113.604 | 99.3% | 654.3 |

**Measured.** In `mv02fixtime`, the worker merged 654.44 of 2,034.20
recorded calls per market frame (32.17%) and 1,139.00 of 3,511.33 on
the road (32.44%). In `mv02repeat`, the figures were 681.44 of
2,011.48 (33.88%) and 1,097.73 of 3,558.06 (30.85%). Every scored
worker frame merged draws. The remainder includes both single-eye and
ordinary draws. These percentages apply only to the recorded section.
Clocks were free to vary. Native mean GPU frequency in the market was
1,570 and 1,564 MHz before, 1,549 MHz with the new switch off, and
1,519 and 1,470 MHz with it on. All native road windows averaged
1,600 MHz.

**Derived.** Pool the complete intervals of the two previous runs and
the two multiview runs separately. The market went from 56.517 to
58.823 ms (+4.1%), worst 64.375 to 66.214 ms. The road went from
117.418 to 116.124 ms (−1.1%), worst 119.591 to 120.217 ms. Road
results change direction between repeats. The new off control is close
to the old runs. Neither case establishes a speedup. This GPU was
busy almost continuously. Fewer submissions leave two full-resolution
images to shade and add vertex work for masked draws. The cost of
these contributors individually remains unverified. Keep multiview
off by default. A separate GPU timing experiment should distinguish
paired geometry, masked draws, barriers and post-processing.

**Measured.** Earlier candidates were excluded from the table. The first
readback (`mv02proof`) hit the watchdog on sequential host memory.
Cached random-access staging fixed that diagnostic. The first cold
timing launch (`mv02a`) missed the command deadline. The harness
still rejects late dispatch. An earlier shader experiment (`mv02d`)
took 60.065 ms on average, worst 68.462 ms at the market and 124.790 ms,
worst 126.626 ms on the road. It predates the exact fragment check.

## Reproduction

**Read.** Use the isolated `build-engine/xr31` archive after the
placement build with
`--opaque --gradients --post-trace --fold-clear --mirror-proof --no-observer`. Keep the unmodified binary as `Oblivion.clear`
before applying multiview. The builder freezes it on first install if
absent. It verifies source fingerprints and refuses external edits to
the generated files. The archive, game data and binaries stay private.
Use fresh run names. Run every comparison exclusively and sequentially.

```sh
bash tools/viblivion/bench_build_multiview.sh
cd tools/viblivion
python3 -B paired_run.py --exclusive auditcore:native:xr:mv-core auditsync:native:xr:mv-sync
python3 -B paired_run.py --exclusive auditproof:native:xr:mv-proof
python3 -B multiview_report.py auditcore
python3 -B multiview_report.py auditsync
python3 -B multiview_report.py auditproof
python3 -B paired_run.py --exclusive classic1:classic:xr:single old1:native:xr:pre-mv new1:native:xr:mv off1:native:xr
python3 -B paired_report.py --json classic1 old1 new1 off1
```

**Read.** The trace reports captured draws only. Each successful pair
removes one draw. The remainder includes masked objects and other
recorded work. The reporter rejects timing runs containing readbacks,
validation, changed settings, empty pairing or missing submissions.
`pre-mv-core` is a diagnostic for reproducing the old validation failure.
The fresh build's plain `native:xr` control keeps the two Vulkan safety
fixes with multiview off.

**Measured.** C++ tests passed for 32-bit and 64-bit builds and a
64-bit ASan/UBSan build. 170 existing CTest cases passed. Python
discovery ran 304 tests, with 292 passes and twelve skips for the
separate private combat checkout. No deployment.
