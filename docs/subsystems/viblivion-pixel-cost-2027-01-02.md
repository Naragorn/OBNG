# CPU world draws and per-pixel GPU work in native VR, 2027-01-02

[Roadmap](engine-presentation.md) · [Paired harness](viblivion-paired-2026-12-30.md) · [Stereo implementation](viblivion-multiview-2027-01-02.md)

[Per-eye CPU intervals](viblivion-pixel-cost-2027-01-02-eyes.csv) · [Paired GPU and CPU results](viblivion-pixel-cost-2027-01-02-paired.csv) · [Fragment counts](viblivion-pixel-cost-2027-01-02-fragments.csv) · [Unprofiled delivery](viblivion-pixel-cost-2027-01-02-delivery.csv)

## Which work matters

**Read.** The reference is the default renderer at `dc199c8`, SHA-256
`546475f1a2d31990877f4128ea338baf04d9f112aa5f587116e2b8b16a32a776`.
This retains the uniform rollover and teardown fixes. Vulkan multiview
remains off. The pinned VR archive and upstream, runtime controls, settings
and asset manifest are those of the stereo comparison above.

**Read.** At `ea95bb1`, the optional `eye-work` profile timestamps each
`DrawWorld` on its calling thread. It samples both the thread CPU clock
and monotonic time at entry, the water, offscreen, scene and post events
and exit. Camera placement, restoration, submit and mirror are outside
these brackets. The reader requires two ordered six-event sequences per
pair. Active time includes work by that thread only. It excludes most
waiting and does not include work on the Vulkan worker. Offscreen shadow
maps are already shared through the second-view guard in Main.cpp.

**Measured.** `px02eyes`, SHA-256 prefix `8f2963f60d44`, 213 market
and 103 road pairs. CPU time spent inside the two world calls, mean /
largest individual ms. Both-eye maxima are from complete pairs.

| Stop | Left | Right | Both | Both elapsed | Scene subset | Water subset |
|---|---:|---:|---:|---:|---:|---:|
| Market | 8.686 / 14.583 | 5.785 / 9.845 | 14.471 / 23.104 | 14.715 / 23.554 | 6.986 / 11.564 | 6.482 / 11.264 |
| Road | 9.296 / 16.218 | 8.673 / 13.622 | 17.970 / 29.841 | 18.214 / 30.491 | 15.982 / 27.072 | 1.110 / 1.622 |

**Measured.** Mean / worst GPU ms were 56.152 / 61.587 in the market
and 115.346 / 117.565 on the road in that same profile. The worker's
mean fence waits were 49.728 and 106.520 ms. These intervals overlap
the GPU. **Derived.** Dividing by 27,251,072 output pixels per stereo
pair gives 2.061 and 4.233 ns of total GPU time per output pixel. The
scene accounts for 0.800 and 3.106 ns, post for 0.569 and 0.585 ns.
This normalization includes fixed costs, helper work and overdraw.
It is not the latency of a fragment instruction.

**Measured.** The untouched binary in `px02base` recorded 113.081 /
115.570 ms on the road. Of 82.340 / 83.752 ms in the scene, pass 405
(grass) consumed 34.621 / 35.096 ms and pass 14 (leaves)
26.003 / 26.280 ms. Grass cost 17.242 and 17.378 ms per eye on
average. The second grass span accounted for 33.253 ms combined.
At the market the scene took 22.331 / 24.916 ms and the largest
individual scene pass was 132 at 7.932 / 8.710 ms.

**Measured.** In the separate `px02counts` road run, 219 grass draws
per stereo pair averaged 221.742 million fragment shader invocations
(maximum 226.793 million), 214.121 million with blending. Leaves
averaged 140.225 million (maximum 141.615 million). The sampled depth
function avoided 41.562% and 3.518% of invocations respectively against
ALWAYS. Both NEVER controls were zero. **Derived.** This is 8.14 and
5.15 invocations per full stereo output pixel respectively. Counts and
GPU timestamps are from separate launches with different placements.
The ratio between them cannot isolate the time of one invocation.
The large gap between GPU time and CPU submission supports targeting
grass first. Reusing the right camera's culling result would risk
eye-specific visibility and would leave the measured pixel cost intact.

## Reducing grass overdraw

**Read.** Class B with zero tolerance on each attachment in the
[existing grass replay](viblivion-opaque-2027-01-01.md). Try a
depth-only pass on each eligible patch. Reuse the vertex shader,
indices, viewport, coverage, texture, mip selection, interpolation and
the original alpha operations. Disable all colour writes. The first
trial also discards any sample whose blend weight is not exactly one.
It repeats the original draw with its original depth test and writes.
The second trial seeds all alpha survivors within the same conservative
non-fading gate. Run the unmodified colour shader on equal depth only,
with depth writes disabled. This preserves the ordering of ties and
retains the alpha test on pixels that already had the same depth.
Restore both dynamic states immediately after the draw.

**Read.** Only the fingerprinted GRASS2030/2004 pair and the original
RGB blend, layout, depth and opacity checks can enter. The worker also
requires indexed single-sample rendering, LESS_OR_EQUAL with depth
writes, no bias, no stencil, no active query and no multiview.
A missing module or unavailable pipeline retains the original draw.
Each selected draw incurs one extra indexed draw. No extra geometry
or quality settings are used in the control. All trials default off.

**Measured.** The first build (`34b8a2b3d580`, depth-grass) passed `px02zp` on
eight attachment pairs, three visibly changed by grass. There were
zero colour or depth byte differences and both repeat controls were
stable. In `px02za`, the trial added 2,068 depth draws across 9,460
candidate grass draws in the matched road blocks. Grass went from
43.477 / 43.578 to 55.333 / 55.455 ms, total GPU from 121.417 /
122.156 to 133.328 / 133.920 ms. Slower in all 22 blocks. Reject it.

**Measured.** On build `e750c8cc482c` the equal-depth replay
`px02ep` was exact but had only one visible sample (9,120 vertices).
The verifier rejected it for insufficient visible coverage. Repeat `px02ep2` had
three visible samples (6,840 vertices) out of eight. Zero differing
colour or depth bytes and stable repeat controls in both runs. The
worker recorded 2,376 and 3,166 seed and corresponding colour draws
respectively, zero rejections. These are sample checks on RADV.

**Measured.** The same-process comparisons use A/B/B/A and B/A/A/B
blocks of four complete stereo pairs. Both arms run the selection logic.
A uses the ordinary draw. Match the ordered draw shape, shader, index
count, state flags and eligibility. Reject any block containing a
pipeline or shader compile, readback or ring overflow. Animation and
simulation time still advance. These blocks control placement variation
better than separate launches. The CSV includes all blocks as well as
matched ones. Its draws and selected columns count logical inputs
on B frames. The draws metric counts physical draws across all passes.
Mean / worst values below are over the individual frames in matched
blocks, in ms. Votes count blocks where the mean improved.

| Road trial | Blocks | Grass A | Grass B | GPU A | GPU B | Faster grass |
|---|---:|---:|---:|---:|---:|---:|
| px02ea, equal ABBA | 25 | 40.012 / 40.078 | 30.745 / 30.816 | 118.342 / 118.905 | 109.077 / 109.591 | 25 |
| px02eb, equal BAAB | 27 | 33.000 / 33.050 | 26.363 / 26.680 | 111.597 / 112.863 | 105.021 / 106.120 | 27 |
| px02na, near ABBA | 27 | 32.559 / 32.598 | 25.659 / 25.775 | 110.095 / 110.682 | 103.229 / 103.800 | 27 |
| px02nb, near BAAB | 26 | 39.523 / 39.568 | 30.558 / 30.631 | 116.215 / 116.956 | 107.265 / 108.082 | 26 |

**Measured.** Equal depth (`c7a8e30`) still added two draws per
market stereo pair (204/102). Grass increased from 0.209 / 0.249 to 0.223 /
0.283 ms and from 0.209 / 0.233 to 0.221 / 0.254 ms. The main
benefit is on the road. Core validation `px02ec` ran with 16,583
equal draws and returned zero errors and ten warnings.

## Spend the additional draw only on large nearby patches

**Read.** Reuse the [tile trial's](viblivion-tiles-2027-01-01.md)
per-eye proximity estimate. Sample every eighth position of a full
228-group batch. Require positive clip W under 1050 and X and Y
within W + 128 for at least one sample. A missed patch draws once
with the stock pipeline. No position, primitive or texel is removed.

**Measured.** On the first complete road frame of the previous
[grass surveys](viblivion-raster-2027-01-01.md), the estimate picked
22/92 blended draws in each. The sums of raw samples were
387,518,117 of 460,333,074 in `sg1nx` and 421,295,606 of 494,372,033
in `sg3nx`. No draws selected among 18 market draws in either first
frame. This is the estimate alone before the safety tests. The survey
measures overlapping samples without scene occlusion.

**Measured.** The near build (`db95ecb`), SHA-256
`913728008f0a2c04a0e9718c3e6352c5ac825871bee17f770883ce5f5b16e4f4`,
passed `px02np`. Six draws with visible writes at full size, three
per eye including both mesh sizes for each eye. Zero differing colour
or depth bytes, zero A/A or B/B differences. All 1,224 expected depth
draws were followed by the equal-depth colour draw. There were no
state or pipeline refusals. Proof selection uses eye tags and the
scripted position only during readback.

**Measured.** On the road in `px02na` and `px02nb`, respectively,
the near route added 16 and 15 extra indexed draws per stereo pair
(864/54 and 780/52). Mean / largest total physical draws changed from
3750.65 / 3756 to 3766.59 / 3771 and 3751.60 / 3756 to 3766.63 /
3772. The worker's CPU time changed from 8.749 / 9.847 to 8.862 /
9.993 ms and 8.784 / 10.190 to 8.829 / 10.296 ms. Main CPU time
was 18.299 / 20.783 against 18.129 / 22.046 ms and 18.246 / 22.916
against 18.296 / 21.270 ms. No consistent main-thread gain.

**Derived.** The grass pass saved 21.2% and 22.7% in these samples,
including the seed. Total GPU cost changed from 4.040 to 3.788 and
4.265 to 3.936 ns per stereo output pixel. Mean total GPU time fell
6.2% and 7.7%, with better maxima and all 53 matched blocks faster.
The stock controls vary by several ms between launches despite the
identical preset. Do not rank the broad and selective paths by their
absolute road times across runs.

**Measured.** Neither market window selected a single patch. Across
the two sets of 52 matched blocks the grass pass changed from 0.206 /
0.235 to 0.207 / 0.231 and 0.210 / 0.241 to 0.210 / 0.240 ms.
GPU time changed from 56.035 / 60.782 to 56.077 / 61.078 and
55.054 / 60.063 to 55.113 / 60.190 ms. No market speedup.

## What changes per pixel

**Read.** The separate query build (`a326183`, SHA-256 prefix `9c2d8bf9318b`) counts each
physical draw with Vulkan pipeline statistics. Mode 5 is the ordinary
selected draw, modes 3 then 4 its depth and equal-colour replacement.
Unselected draws use mode 0. Check the actual command sequence,
frame, blend and depth flags, equal primitive counts and agreement
with the logical worker trace. Keep the two stereo views in the same
phase. Exclude these runs from timing. The counter build has a separate
digest check so it cannot silently enter the normal comparison.

**Measured.** Mean / largest fragment shader invocations, millions
per stereo pair. Road only. The last two columns include all patches
and all stages of grass, excluding the separate leaf pass.

| Run | Matched blocks | Selected colour A | Selected colour B | New depth only | All A | All B |
|---|---:|---:|---:|---:|---:|---:|
| px02da ABBA | 26 | 158.458 / 158.636 | 10.498 / 10.499 | 160.149 / 160.261 | 211.001 / 211.183 | 223.251 / 223.365 |
| px02db BAAB | 26 | 171.167 / 171.361 | 11.872 / 11.877 | 173.094 / 173.361 | 200.980 / 201.213 | 214.810 / 215.093 |

**Derived.** The selected patches ran the expensive colour program
93.4% and 93.1% fewer times. The additional pass uses a single texture
lookup and the original alpha operations. Including that pass increased
total grass invocations by 5.8% and 6.9%. This shifts work from the
colour program to the simpler program. Only the separate timestamps
establish a time saving. Pipeline statistics include helper invocations.
They cannot determine the count of distinct visible pixels.

## Unprofiled delivery

**Measured.** Four exclusive runs on the AC-powered Deck with RADV
VANGOGH, sampled 15 W limit and the same controls as the [stereo test](viblivion-multiview-2027-01-02.md#paired-timing).
`OBVRHarnessTall`, official load list, stopped clock at noon, same
weather, pose and quality settings. Both stand-ins requested 90 Hz,
63 mm IPD and 4036 × 3376 per eye. No FSR or resolution change.
Road GPU clock samples averaged 1600 MHz in all three native runs
and 1484.5 MHz in the Classic run. The GPU clock was not locked.
No timing screenshots, GPU profile, extra queries or validation.
Complete stereo intervals in the 22–34 s market and 56–68 s road
windows. OBNG SPS used one 8072 × 3376 world pass and two eye
copies. Native used the render thread with two world calls. No
SteamVR, physical headset or compositor here.

| VR run | Stop | Pairs | FPS | Mean ms | p95 ms | Worst ms | GPU busy |
|---|---|---:|---:|---:|---:|---:|---:|
| px02classic | market | 368 | 30.788 | 32.480 | 39.161 | 47.570 | 96.5% |
| px02classic | road | 174 | 14.569 | 68.637 | 70.964 | 73.721 | 99.5% |
| px02old | market | 213 | 17.792 | 56.206 | 60.806 | 66.150 | 99.8% |
| px02old | road | 102 | 8.539 | 117.115 | 117.755 | 117.927 | 99.5% |
| px02new | market | 215 | 17.981 | 55.615 | 59.310 | 63.676 | 99.5% |
| px02new | road | 110 | 9.214 | 108.533 | 109.074 | 109.379 | 99.2% |
| px02off | market | 212 | 17.751 | 56.333 | 58.942 | 62.007 | 99.3% |
| px02off | road | 102 | 8.550 | 116.957 | 117.468 | 117.773 | 99.4% |

**Measured.** `px02classic` was OBNG SPS, `px02old` the frozen native
reference, `px02new` the near path and `px02off` the same new
binary with the switches off. The new executable reported 5,344 new
depth draws with 5,344 corresponding equal draws in `px02new`, no
fallback. Prior and disabled controls produced no depth receipts.
All three native runs agreed on the settled anchors (32309, 69784,
3512) and (−108136, −8619, 7110), at both ends of each window.
Classic reached (32309, 69784, 3511.9) and (−108139, −8618, 7109.9)
under the same commands. All runs used asset manifest
`fe42a6bbb77d567a6d3f50b05870f74c9fb84e89fa47721bc217edd845ef980e`
and non-overlapping launch intervals. OBNG.dll was
`745b347bed38bb636a0967159aa5596ea96dcf6a223c99cc346e55aab8d34c51`.

**Derived.** The road rate in the selected run was 7.9% above the
previous binary and 7.8% above the disabled control. The mean stereo
interval decreased by 8.582 and 8.424 ms. The two near GPU tests
support the direction of the road result. Procedural placement and
clocks still vary across launches. The small city differences give
no evidence of an improvement there. OBNG SPS remains faster at
both stops. The [view matrices](viblivion-raster-2027-01-01.md#which-grass-reaches-the-rasterizer),
API delivery boundaries (Proton/DXVK/OpenVR versus Vulkan/OpenXR)
and engine implementations differ across the two engines.

## Validation and limits

**Measured.** The same executable as the off/on timing runs passed
Vulkan core (`px02nc`, 4,849 additional draws, zero errors, ten
warnings) and synchronization validation (`px02ns`, 1,900 draws,
zero errors or warnings). Both layers were confirmed in the log.
The recorded core warnings concerned unused vertex input, with the
same total as the previous build. Both diagnostics wrote two distinct
4036 × 3376 eye captures at each of the 18 s and 52 s marks.
File differences check delivery only. The restored-input attachment
replays above are the fidelity test.

**Measured.** The shader translation test used the private package
fixture. The depth command test runs the actual submission code against
Vulkan stubs, including unavailable pipelines, cache hits at capacity,
query refusal, alternate shader refusal, draw accounting and dynamic
state restoration. Both passed in 32 and 64 bits and with ASan and
UBSan, along with the tile selection, multiview and phase tests.
The 32-bit CTest suite passed 170/170. The Python suite passed 299,
skipping 12 combat tests that require a separate private fork.

**Measured.** Rebuilding without counters reproduced the timed binary
byte for byte. Staged data passed the full manifest check after testing.

**Decision.** Accept the near path as an opt-in Class B result for this
private renderer. Keep the two broader variants as diagnostic controls.
No deployment or edits to installed assets.
The stock path stays available, including for multiview and unknown
shader packages.
Avoid reusing whole eye visibility lists without both frustum tests.
A separate CPU experiment would need a submission-limited workload.

**Unverified.** Exact equality outside the sampled patches, other
hardware or mod combinations, moving-head behaviour, frame delivery
through a real runtime and performance with multiview enabled. These
numbers do not establish headset frame rates or a 90 Hz solution.

## Reproduction

**Read.** Use the [prior multiview recipe](viblivion-multiview-2027-01-02.md)
through `dc199c8` in the private tree. Freeze that built executable
as `build-engine/xr31/Oblivion.before-pixels` before rebuilding.
Capture `px02base` with `paired_run.py --exclusive base:native:xr:profile`
and `px02counts` with `paired_run.py --exclusive --fragment-probe counts:native:xr`
on this initial executable. The invocation report is
`fragment_report.py --states counts`. Use fresh run names and the
staged private data. No copies to game directories. The runner uses the same
exclusive gate for each process. The first two depth variants remain
available for controls. `depth-near` selects the measured route with
four Display switches `bBenchOpaqueGrass`, `bBenchDepthGrass`,
`bBenchEqualGrass` and `bBenchNearGrass` set to 1. The counter build
is for `depth-near-count` alone. Rebuild normally before further timings.

```sh
cd tools/viblivion
bash bench_build_multiview.sh
python3 -B paired_run.py --exclusive eyes:native:xr:eye-work
python3 -B eye_work.py eyes
python3 -B paired_run.py --exclusive picture:native:xr:depth-near-proof
python3 -B opaque_report.py picture
python3 -B paired_run.py --exclusive --shader-pairs 1 na:native:xr:depth-near
python3 -B paired_run.py --exclusive --shader-pairs 2 nb:native:xr:depth-near
python3 -B opaque_report.py --pairs na nb
python3 -B paired_run.py --exclusive sps:classic:xr:single old:native:xr:before-pixels new:native:xr:depth-near off:native:xr
python3 -B paired_report.py sps old new off
python3 -B paired_run.py --exclusive --shader-validation core coretest:native:xr:depth-near
python3 -B paired_run.py --exclusive --shader-validation sync synctest:native:xr:depth-near
bash bench_build_multiview.sh --depth-count
python3 -B paired_run.py --exclusive --shader-pairs 1 ca:native:xr:depth-near-count
python3 -B paired_run.py --exclusive --shader-pairs 2 cb:native:xr:depth-near-count
python3 -B order_counts.py --depth ca cb
bash bench_build_multiview.sh
```
