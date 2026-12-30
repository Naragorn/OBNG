# OpenXR merge and matched Deck workloads, 2026-12-30

[Roadmap](engine-presentation.md) · [Earlier fork audit](viblivion-audit-2026-12-30.md) · [Measurements](viblivion-paired-2026-12-30.csv)

## What ran

**Read.** The private build recipe in `6e5ae50` joins Naragorn/viblivion
`vr-openxr` at `bb00a7d295f86ac406abb7b3680ed41965ed2f46` to new-coke/viblivion
`main` at `4b5297a474e3f48083fb0e938f528284327e5999`. Remote refs were rechecked at 19:20 CET. The two sides had six
and 57 distinct commits respectively. The latter includes `94508f4` (#113)
and `a07e2a1` (#150, SpeedTree). The recipe checks the seven conflicting
paths, retains the headset calls, resolves the async logging and keeps
upstream fixes. It runs in an ignored archive. No change was sent to either
Viblivion repository. This is a pinned integration build hosted here.

**Measured.** The Linux x64 build linked and compiled 10,978 shaders with
zero failures. SHA-256 values for the executable and stand-in runtime were
`5f7dc586f0c7ef4c4b43b9bcb890a36bfd7662be44c51fde0a4bd626b58b49af` and
`f012f5086745c3fa17485e31dabaee6f0498522584459cda87cf4041e174d908`.
The Classic arm used OBNG at `0bafa79` from the
[cell benchmark](cell-attachment-2026-12-30.md), DLL
`745b347bed38bb636a0967159aa5596ea96dcf6a223c99cc346e55aab8d34c51`,
INI `2aa95650719312daf2ac779b77216481c8050e103d252c9ac34025d1f693f8f8`
and OBVR controls `16f19d0903a2b857`. Both Classic logs show the plugin,
TerrainLayer mode 2, AttachBoundReuse and asset startup. This contrasts
two engines with stock content. Enabled optimizations in the OBNG plugin
do not imply that each one had useful work on that content.

## Controls and exclusions

**Measured.** The paired harness in `f74a19e` ran on the Deck's AMD 0932,
RADV VANGOGH, Linux 7.2.15 Valve, AC, sampled 15 W cap. Both arms used
headless Gamescope at the same nested size and nominal 1,000 Hz to leave
headroom, with the same clear cursor. Exclusive OBVR slot or both native
locks, no parallel load. No run used SteamVR. Desktop was 1280 × 800.
VR requested Dream Air optics, stationary pose, 63 mm IPD, 90 Hz,
4036 × 3376 per eye. The native mirror also used 4036 × 3376. The first
four pilots `cd1 vd1 cv1 vx1` had different Gamescope configurations and
screenshot overhead. They are excluded. Screenshots and validation were
off for scored runs.

**Read and measured.** The same save `OBVRHarnessTall`, official load
list, archives and retail INI template came from one staged input set,
manifest SHA-256 `fe42a6bbb77d567a6d3f50b05870f74c9fb84e89fa47721bc217edd845ef980e`.
The Classic slot retains OBVR support assets. The two paths request full
resolution, HDR, actor, canopy and grass shadows, reflections, original
mip levels, the same grass distances and LOD, no MSAA, no FSR and no
sound. Both run the same weather, noon, stopped clock, positions and
headings. The road is a fixed stop after a cell change. Only complete
intervals inside each 12-second window, four seconds after a settled
mark, enter the scores. No cell loading, driving or 50-actor result follows.

**Measured.** Player positions were checked at each end against
(32309, 69784, 3512) and (−108139, −8618, 7110), with a four-unit XY and
32-unit Z tolerance. The largest measured difference between the two VR
road anchors was three units in X and one in Y, with both stable within
each timed window. The desktop pilot screenshots at market and road
(`cd1`, `valD`) have the same third-person composition and matching
landmarks. The native screenshots have brighter highlights, especially
the paving and sky. Capture paths differ. The harness has no proof of
pixel identity across engines. **Read.** At the merge, Renderer.cpp:1409–1414
allows bloom with HDR, with bUseBlurShader defaulting on at line 1749.
**Unverified.** Whether that accounts for the brightness difference.
No effects were disabled to improve a score.

**Measured.** The Desktop Classic wrapper reports FAIL solely because the
generic headset check expects three VR fields even with Render.Enabled=0.
The reporter allows only that exact exception and verifies the desktop
back buffer and frame observer. The VR run must pass with two successful
world passes and full delivery. Desktop intervals use main-loop end ticks.
VR uses consecutive completed Classic Presents or accepted OpenXR eye
pairs. These are comparable cadence observations at different API
boundaries. The 32-bit Proton/DXVK/OpenVR and 64-bit Linux Vulkan/OpenXR
stacks, their observers, asset caches and asynchronous scheduling differ.
Neither the compositor cost nor live headset latency is covered.

## Timing

**Measured.** FPS is 1000 divided by mean interval in ms. The CSV includes
sample counts, p95, p99, worst, budget misses, GPU busy and RSS per run.
See `build-engine/xr31/runs/<id>` for local artifacts. Review commits
`36a85f8` and `f4dcc52` add plugin, validation and delivery checks. Startup
logs for the on arm contain both `opt RenderThread 1: set` and
`RT: render thread start 0`. The off arm logged the option as zero and
no render-thread start. Both use the same executable and Vulkan worker.

| Mode and ID | Market FPS | Mean ms | Worst ms | Road FPS | Mean ms | Worst ms |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| Desktop OBNG cd2 | 98.96 | 10.11 | 16.60 | 88.77 | 11.27 | 19.00 |
| Desktop threaded vd2 | 166.87 | 5.99 | 20.93 | 124.81 | 8.01 | 20.96 |
| Desktop serial sd2 | 156.92 | 6.37 | 15.08 | 117.04 | 8.54 | 16.77 |
| VR OBNG cv2 | 28.07 | 35.62 | 48.62 | 15.18 | 65.88 | 68.98 |
| VR threaded vx2 | 18.03 | 55.47 | 58.21 | 8.44 | 118.55 | 118.88 |
| VR serial sx2 | 18.04 | 55.45 | 57.80 | 8.95 | 111.67 | 112.44 |
| VR serial sx3 | 18.03 | 55.46 | 57.17 | 8.25 | 121.27 | 122.09 |
| VR threaded vx3 | 18.22 | 54.90 | 55.57 | 8.07 | 123.94 | 124.36 |

**Derived.** In this single desktop on/off pair the thread improved mean
FPS by 6.3% at the market and 6.6% on the road. Both worst intervals
increased to about 21 ms. The two opposite-order VR pairs give no
consistent market win. Road time was higher with the thread both times,
but within-mode road spread exceeds the smaller gap. The VR samples
were GPU-bound (native busy averages 99.2–99.6%). No general rule to
disable the thread follows. Retain the runtime switch. OBNG leads in
both VR scenes. None of the VR intervals met 11.11 ms.

**Measured.** The threaded OpenXR runs completed 893 and 887 accepted
pairs over their full lifetimes with zero refusals. The scored windows
are subsets. Classic delivered 336 and 181 complete intervals for the
two scenes. The gate checks both endpoints and consecutive IDs, as well
as waits and both world passes. Host samples are device-wide and cannot
be summed with process memory.

## Render costs

**Measured.** Separate full timestamp profiles `pd3` and `px3`, render
thread enabled. Event boundaries can change render-pass behavior. The
GPU report assigns each full Present cost to its ending timestamp. An
eye submission and the closing mirror submission share the Present ID.
Counts can differ by one from the complete-interval series.

| Run | Scene | Presents | GPU mean / worst ms | Water | Offscreen | Scene mean / worst | Post | Other | Draws / frame |
| --- | --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| pd3 | Market | 1909 | 5.145 / 6.235 | 1.435 | 0.104 | 1.706 / 1.899 | 1.784 | 0.117 | 1090 |
| pd3 | Road | 1503 | 7.745 / 8.992 | 0.628 | 0.068 | 5.580 / 6.573 | 1.346 | 0.122 | 1578 |
| px3 | Market | 216 | 55.420 / 56.966 | 13.614 | 0.171 | 21.340 / 22.027 | 15.218 | 5.077 | 2675 |
| px3 | Road | 107 | 112.324 / 112.617 | 8.649 | 0.096 | 81.729 / 81.963 | 15.868 | 5.981 | 3729 |

**Derived.** The road scene is 72.8% of the measured XR GPU time. It
spans Main.cpp:3537–3772 and includes more than vegetation. A separate
breakdown is needed before attributing the cost to grass, shadows, terrain
or specific shaders. Even subtracting the entire bucket would leave
30.595 ms on this hardware. Mean fence wait on the XR road was 103.875 ms
and the worker used 8.429 ms of CPU time. These overlap other work.
Adding these quantities would double-count the bottleneck.

### Transfer experiment, class A

**Measured.** Standalone test `713f631`, same RADV device, two optimal
BGRA8 UNORM images, equal dimensions, no gamma or scaling, alternating
order. Each pass measures 100 transfers per path after 16 warmup pairs.
Both readbacks in all three trials match all 4,096,000 and 54,502,144
input bytes respectively. Below are GPU means and maxima in ms for one
transfer. No game code changed for this test.

| Extent | Trial | Nearest blit mean / worst | Direct copy mean / worst |
| --- | ---: | ---: | ---: |
| 1280 × 800 | 1 | 0.10530 / 0.36174 | 0.10278 / 0.12340 |
| 1280 × 800 | 2 | 0.10059 / 0.10560 | 0.10027 / 0.10472 |
| 1280 × 800 | 3 | 0.10071 / 0.10980 | 0.10037 / 0.10720 |
| 4036 × 3376 | 1 | 1.34223 / 1.37352 | 1.34623 / 2.25616 |
| 4036 × 3376 | 2 | 1.34116 / 1.37756 | 1.33729 / 1.36812 |
| 4036 × 3376 | 3 | 1.34981 / 1.45372 | 1.34589 / 1.43844 |

**Derived.** The difference is too small to warrant a new render path.
The guarded variant only avoids a driver filter-capability query on an
unscaled Present. The unit test covers filtered and unsupported formats
with and without scaling. No FPS improvement is claimed for that change.

## Device loss and diagnostics

**Read and measured.** The [old GPU incident](viblivion-audit-2026-12-30.md)
was a kernel-reported page fault and a secondary endless wait. In the
merged source VkDevice.cpp:797–805 and 822–831 can still grant progress
after a failed submit or fence wait. The first core diagnostic `valD`
logged warnings *after* a zero-count summary. In VkInstance.cpp:108–127
and 174–177 an adapter probe had already consumed the one-shot summary.
The new guard marks it dirty under the existing lock on each new message.
The reporter checks the last summary, all logged errors and any late text.

**Read.** In the separate Linux harness build, a reported device loss
now emits the failing operation and exits the isolated process with
status 86 before returning to the caller. The path precedes the backend's
message limit and never drains an unsignalable queue in exit handlers.
Idle, semaphore-counter and fence-poll paths that discarded results also
check for device loss. Other results, including recoverable swapchain
statuses, keep their existing handling. This is containment for a test
process. It does not attempt to save the game, recover the device or
continue in a headset.

**Measured.** The guarded binary from `0e5f8d6` has SHA-256
`01896170c1270746d996179e523aae5c82c5a39eedc0df3cd6dd6dd4c6de6293`.
Two injected return codes in standalone child processes exited 86 both
before and after the logging limit. No driver failure was injected into
a running game. With the private Vulkan validation layer 1.4.350.1-1,
`syncD` and `syncX` reported zero synchronization errors or warnings.
`syncX` delivered 362 of 362 pairs and captured both eyes at both stops.
`coreD` reported zero errors and ten WARNING-Shader-OutputNotConsumed
warnings. The initial `valD` also had a late pipeline cache warning.
These are diagnostic runs with screenshots and profiling. They are
excluded from timing. No core validation run in XR is implied.

**Unverified.** The failing GPU command in the old actor stress case
remains unknown. The hazardous 50-spawn stimulus was excluded on the
shared Deck. Neither a normal exit nor clean validation on the paired
route proves that the page fault is fixed. Reproduce on a dedicated
diagnostic host with a resource-lifetime capture before shipping a
renderer fix. No production installation or save was modified.

## Stereo release experiment, class B

**Read.** Starting a render thread is distinct from overlapping its work
with gameplay. In the merged Main.cpp:3636, a destination texture prevents
the normal scene-cull release. VR/Stereo.cpp:147–181 uses a destination
texture for each eye. ShadowSceneNode.cpp:653–657 then cannot wake the
waiting main thread at the normal point. Main.cpp:845–878 and 1138–1151
also allow the main thread through when the entire swap has completed.

**Derived.** Waking main at the left eye risks changing scene data before
the right eye. The experiment in `c1e5848` calls the existing snapshot and
release mechanism after stereo drawing, camera restoration, submission
and mirror. Only the worker may signal. Fallback, main-thread rendering
and a prior release remain untouched. The existing final synchronization
and all image operations stay in place. The flag is
`[VR] bBenchStereoRelease=1`, default off.

**Measured.** The C++ fixture compared both simulated eye values, camera
and submission count to direct invocation in all 32 combinations of
enabled, started, worker, previously released and completed. Only one
combination signalled. No live pixel-equivalence or full thread safety
proof follows from this fixture. SHA-256 of both arms was
`686dad101c672fa2dc46c80e11ca744e0f2b1b9c2a1ea13a6b21d2d480523f95`.

| VR ID | Release | Market mean / worst ms | Road mean / worst ms | Pairs accepted |
| --- | --- | ---: | ---: | ---: |
| r0 | Off | 55.415 / 57.992 | 114.108 / 115.527 | 903 |
| rr1 | On | 54.877 / 56.841 | 111.931 / 112.434 | 911 |
| rr2 | On | 54.806 / 55.898 | 114.515 / 115.020 | 910 |
| r3 | Off | 55.432 / 58.104 | 123.293 / 123.704 | 891 |

**Derived.** Mean of the two per-run means on the market moved from
55.424 to 54.841 ms, a 1.05% reduction. The worst interval across the
two runs moved from 58.104 to 56.841 ms. The road means were 118.700
and 113.223 ms. The worst intervals were 123.704 and 115.020 ms.
The two road controls alone differ by 9.185 ms. The experiment is
inconclusive for the road and too small to justify a new default on the
market. Retain the off setting. A stronger test would replay deterministic
world and wind state and compare both eyes and frame pacing across more
pairs. The next GPU investigation should time the individual scene stages
within the 81.729 ms road bucket before changing shader or visibility work.

## Reproduce

Use the Deck toolchain and staging steps in the [baseline](viblivion-audit-2026-12-30.md).
Start with the unmodified reference archive in `build-engine/native30`.
The Classic arm needs the existing Deck test game, the OBVR harness,
controls, texture tool, OBNG preset and frame observer in the locations
in `paired_run.py`. Use a fresh `build-engine/xr31` and a unique ID per
run. Allow no other game, build, probe or benchmark during a measurement.

```bash
export PYTHONDONTWRITEBYTECODE=1
export TMPDIR="$PWD/build-engine"
t=tools/viblivion
bash "$t/bench_build_merged.sh"
bash "$t/bench_validation.sh"
bash "$t/bench_test_with_fork.sh"
python3 -B "$t/paired_run.py" --exclusive vx2:native:xr cv2:classic:xr cd2:classic:desktop vd2:native:desktop sx2:native:xr:serial sd2:native:desktop:serial
python3 -B "$t/present_probe.py" --exclusive
python3 -B "$t/paired_run.py" --exclusive sx3:native:xr:serial vx3:native:xr px3:native:xr:profile pd3:native:desktop:profile
python3 -B "$t/paired_report.py" cd2 vd2 sd2 cv2 vx2 sx2 sx3 vx3
python3 -B "$t/paired_report.py" --json px3 pd3
bash "$t/bench_build_guarded.sh"
python3 -B "$t/paired_run.py" --exclusive syncD:native:desktop:sync coreD:native:desktop:core syncX:native:xr:sync
bash "$t/bench_build_stereo.sh"
python3 -B "$t/paired_run.py" --exclusive r0:native:xr rr1:native:xr:release rr2:native:xr:release r3:native:xr
python3 -B "$t/paired_report.py" cd2 vd2 sd2 cv2 vx2 sx2 sx3 vx3 pd3 px3 r0 rr1 rr2 r3
```

The two follow-up builds preserve `xr31/Oblivion.reference` and `xr31/Oblivion.guarded`.
Validation mode has an independent screenshot schedule and cannot enter
the performance report. Keep failed IDs for diagnosis. Inspect the final
validation totals and trailing messages, the scheduled quit, the completed
eye counts and the kernel log before scheduling new GPU work after a fault.

**Measured.** After the final run, the asset inventory hash matched the
input manifest again. The 14 recorded timing and profile lifetimes had
no overlap. All 181 Python tests passed with the unmodified private source
fixture supplied by `dbdd0c0`. The standalone C++ release and device-loss
fixtures also passed. The fork-fixture test stages its own copy and uses
the reviewed sibling-relative paths without a sibling checkout. The older
comparison probe accepts the reviewed draw source hashes from this branch
and exercises both timer modes. These are source-instrumentation tests.
No player install or Classic engine source was touched.
