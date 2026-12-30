# Native Linux benchmark and technical audit, 2026-12-30

[Presentation roadmap](engine-presentation.md) · [Earlier combat evidence](../../knowledge/viblivion.md) · [Reproduction](#reproduction)

**Measured.** These are baseline costs on one Steam Deck. No engine speedup was tested.
The two completed scenes have no combat with the player. A separate combat diagnostic
failed qualification. Neither the old 32-bit process nor SteamVR ran as a comparison arm.

## Reference build

**Read.** The private Naragorn/viblivion branch `vr-openxr` at
`bb00a7d295f86ac406abb7b3680ed41965ed2f46` contains that remote's
`main` at `cc38aedf5de261db1cea0b82c0e176054c3993f0`. After deepening the fetch,
`git rev-list --left-right --count main...vr-openxr` gave 0 and 149.
The tree diff covers 560 files. The VR branch contains changes beyond stereo.
Both modes use one binary of this branch. This says nothing about other remotes.

**Measured.** OBNG harness commits `73131d0` and `2ae99cd`. The latter defines
the two-scene series. Fork source locations below refer to the unmodified commit above,
before adding the probe. Main.cpp denotes src/Oblivion/Misc/Main.cpp. The game and runtime were built from a private archive.
No files were deployed. Hashes of the reference artifacts are SHA-256.

| Input | Digest |
| --- | --- |
| Native executable | `913ccd95a074d6e15457f24fe8f0ca39bbd604564641d7135cc5609f1a464f12` |
| Test runtime | `f012f5086745c3fa17485e31dabaee6f0498522584459cda87cf4041e174d908` |
| assets.json, 51 files | `fe42a6bbb77d567a6d3f50b05870f74c9fb84e89fa47721bc217edd845ef980e` |
| OBVRHarnessTall.ess | `0fec42bd053fec13c49a42e59d00072b7aad65ea12a7504743229966b6f32fac` |

**Measured.** AMD Custom APU 0932, RADV VANGOGH 0x06801063, AC with a 15 W
power cap. Kernel `7.2.15-valve-stable3.9-3-1-neptune-72-g113d0e79f3b2`.
SteamOS packages include gamescope 3.16.30.2-2, bubblewrap 0.12.0-1.1,
vulkan-radeon 26.2.0_devel.222162.steamos_26.05.21.2-1, OpenXR 1.1.60-1,
shaderc 2026.2-2, SDL2 compatibility 2.32.70-1, FFmpeg 8.1.2-10, OpenAL 1.25.2-1.
Clang 23.1.7, CMake 4.5.1, Ninja 1.13.2, Python 3.14.11. Release -O2.
The precompiler reported 10,978 successful shader jobs and zero failures.
Runtime compilation of other variants remains possible.

## Protocol

**Read.** [Schedule and INI](../../tools/viblivion/bench_plan.py) and
[staging](../../tools/viblivion/bench_assets.py). Copy the pinned retail template,
the harness save without a co-save, the 11 official plugins and their stock
archives, TerrainNoise.dds and shader packages 001–019. No player INI, loose
mod tree, injected DLL or player caches. The INI requests HDR, no MSAA, 100%
scene scale, full texture mip chain, 1024 shadow maps, ten exterior and interior
actor shadows, 7000/8000 grass distances, water reflections and LOD multipliers
of 15. Audio is off for both, as in the earlier combat harness. This is a fixed
render workload, not a maximum-settings or audio benchmark.

* Native harness, always active, god mode, script menus dismissed, no manual input.
  Timings start at the harness's first world entry. At 5 s load ICMarketDistrict01.
  At 36 s move to Tamriel (-27,-3). Set noon, frozen time, weather 00038EEE and
  level pitch at each stop. Check time commands and two heading-zero position
  samples around each window. Require the exact cell and at most 96 game units
  per coordinate from the reference. This allows for ground settling and small
  movements. There is no deterministic AI or weather replay.
* Measure the market at (20,32] s and Gold Road at (52,64] s. Quit at 68 s.
  Require a loaded world, no menu and no player target throughout each sample.
  The two teleports are setup. These windows cannot quantify continuous travel,
  grid prefetch, cold disk loading or transitions.
* Headless gamescope, 1280×800 at a requested ceiling of 1000 Hz, immediate
  present. Desktop uses a 1280×800 back buffer. XR uses the system OpenXR loader,
  the fork's test runtime with static pose and 63 mm IPD at 90 Hz, two 4036×3376 eyes and a
  956×800 mirror. Require the focused session, both swapchains, valid projection
  submissions, matching wait/begin/end/shown counts and zero refused calls.
  Reject fallback. This measures accepted pairs, without physical optics,
  reprojection, motion-to-photon timing or SteamVR compositor work.
* [Runner](../../tools/viblivion/bench_native.py) holds both OBVR Linux harness
  locks exclusively and polls the game list and host once per second. Viblivion
  uses its own native INI runner. OBVR's Proton DLL loader is inapplicable here.
  Each child sees read-only inputs, a fresh writable home, its own runtime
  and caches, and no network. The OS page cache is shared, with no flush.
  The series with --check-inputs hashes all input files before and after timing.
* [Trace](../../tools/viblivion/BenchTrace.h) records CLOCK_MONOTONIC
  timestamps into separate fixed mappings, one producer each. Record the
  game loop at FrameStats, accepted pairs at the stand-in's projection
  layer check and, only in profile mode, Present identifiers. No screenshot
  capture. [Analysis](../../tools/viblivion/bench_frames.py) keeps the entire
  interval ending in each window, including a hitch across the start. FPS is
  1000 divided by mean interval in ms. Percentiles use nearest rank. Each
  display deadline miss counts once per interval, irrespective of how many
  refresh cycles it spans. Game loop intervals and eye pairs can differ near
  a window boundary because the worker runs asynchronously.
* Run the two modes in Desktop, XR, XR, Desktop order. Use two more independent
  runs for the phase and Vulkan profilers, which insert rendering boundaries
  and queries. Read CPU phases on the host clock and join delayed Vulkan rows
  by Present ID. CPU and GPU scopes overlap. Never add them or pool profiled
  frames with the ordinary series.

## Frame results

**Measured.** The desktop rows describe the game loop and the XR rows
describe accepted pairs of eyes. Time columns are ms. The two counts at right
are intervals longer than 16.67 and 11.11 ms respectively, using the exact
reciprocals of 60 and 90 Hz.

| Run | Scene | Samples | FPS | Mean | p95 | p99 | Worst | Over 60 Hz budget | Over 90 Hz budget |
| --- | --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| d1 | Market | 1707 | 142.20 | 7.03 | 8.80 | 11.17 | 23.84 | 6 | 19 |
| d2 | Market | 1716 | 143.01 | 6.99 | 8.46 | 9.49 | 16.24 | 0 | 9 |
| d1 | Road | 1349 | 112.44 | 8.89 | 9.60 | 11.69 | 20.11 | 4 | 18 |
| d2 | Road | 1304 | 108.67 | 9.20 | 9.73 | 10.79 | 17.39 | 4 | 10 |
| x1 | Market | 217 | 18.05 | 55.40 | 58.01 | 58.64 | 59.75 | 217 | 217 |
| x2 | Market | 218 | 18.12 | 55.20 | 57.35 | 59.11 | 60.11 | 218 | 218 |
| x1 | Road | 98 | 8.18 | 122.24 | 122.53 | 122.60 | 122.60 | 98 | 98 |
| x2 | Road | 103 | 8.60 | 116.32 | 116.61 | 116.80 | 116.93 | 103 | 103 |

**Measured.** x1 and x2 accepted 830 and 843 pairs across their whole
sessions with zero refusals. The two road means differ by 5.92 ms in XR and
0.31 ms on desktop. Treat small future deltas as inconclusive until repeated.
The XR road p99 is close to the maximum because each window has only about
100 samples.

**Derived.** The stereo request covers 27,251,072 eye pixels per pair versus
1,024,000 desktop pixels, before overdraw, reflections, resolve or post effects.
The ratio of the two FPS figures therefore cannot isolate the cost of the
second camera or runtime. Hardware, resolution and workload matter. No
quality reduction or optimization is part of this comparison.

### CPU and GPU profiles

**Measured.** Independent runs pd and px. Values in the first table show
mean / worst in milliseconds. Phase maxima need not coincide. The second
table has bucket means in ms and mean draws per Present. See the CSV for
each bucket's worst value and the CPU phase percentiles.

| Run | Scene | CPU AI phase | CPU animation | CPU render | GPU total |
| --- | --- | ---: | ---: | ---: | ---: |
| pd | Market | 2.75 / 4.26 | 0.14 / 0.27 | 4.84 / 36.62 | 5.24 / 23.51 |
| pd | Road | 3.12 / 5.31 | 0.65 / 1.20 | 5.98 / 9.40 | 9.03 / 32.03 |
| px | Market | 3.28 / 8.05 | 0.18 / 0.37 | 50.03 / 56.46 | 54.99 / 60.08 |
| px | Road | 4.73 / 7.71 | 0.72 / 1.10 | 111.25 / 112.84 | 118.03 / 118.78 |

| Run | Scene | Water | Offscreen | Scene | Post | Other | Draws |
| --- | --- | ---: | ---: | ---: | ---: | ---: | ---: |
| pd | Market | 1.48 | 0.12 | 1.74 | 1.79 | 0.12 | 1061 |
| pd | Road | 0.75 | 0.08 | 6.54 | 1.52 | 0.13 | 1461 |
| px | Market | 13.48 | 0.12 | 21.36 | 15.33 | 4.70 | 2386 |
| px | Road | 8.64 | 0.10 | 87.85 | 15.93 | 5.51 | 3425 |

**Measured.** The px road window delivered 101 pairs averaging 118.05 ms.
GPU utilization sampled at 1 Hz averaged 99.45% there and 93.25% on pd.
Neither profile recorded shader compilation, pipeline creation, readbacks
or ring overflow during the road window. At the market, both recorded some
pipeline creation. The highest sampled process high-water marks on the
road profiles were 566,208 KiB on pd and 537,416 KiB on px, with zero
sampled swap. The Deck shares memory. Device-wide VRAM and GTT counters
cannot be added to process RSS to obtain a game allocation total.

**Derived.** The road scene is the first GPU performance target. In
`src/Oblivion/Misc/Main.cpp` the scene marker spans lines 3111–3270,
including world, lighting and player work. The measurements do not separate
terrain, grass, other geometry, shading or overdraw. Split this scope with
timestamps and per-eye geometry counts before experimenting with shared
visibility. Test objects visible to only one eye and head rotation, compare
both rendered eyes at the same pose and keep water, foliage and detail settings
fixed. Even eliminating the entire scene bucket alone would leave the
measured XR road remainder above the 11.11 ms budget.

**Derived.** Desktop market has a smaller GPU cost and comparable water,
scene and post costs. Look at simulation, command submission and stalls
together. The earlier Classic grass or asset results do not establish which
material, mesh or actor dominates in this native build. No evidence supports
a deployment or a performance claim for changing them.

## Findings that change the next task

### P0. Handle device loss and diagnose the first failed submission

**Measured.** The earlier OBNG `73131d0` stress build in `dp1` requested
ten groups of five bandits at 68 s, after the two camera stops. The game read
back the raised participation setting of 200. It last reported 20 player
targets at 8108 game records. The GPU fault at 16:55:50 CET belongs to
Oblivion PID 300821, TID 300852 according to the host amdgpu log. The graphics
ring timed out and its reset succeeded at 16:55:57. RHI.log reports
`VK_ERROR_DEVICE_LOST` at queue submit, fence wait and present. The worker
kept reporting a stalled acquire, API frame 8129, executed 8126, nine chunks
queued. The isolated process was stopped, its launcher returned zero, and
its missing scheduled quit disqualified it. No performance result from this
run was accepted. No second attempt to trigger the fault was made.

**Read.** In `src/RHI/Vulkan`, VkInstance.cpp:46 only logs the first 50
errors. VkDevice.cpp:795–803 advances the serial even after reporting a failed
submission. Lines 814–832 can advance completion after a failed fence wait.
The acquire path at 1869–1884 can try another submission and return success
after an error. VkFront.cpp:902–911 waits again on a two-second timeout while
the queue stays full.

**Derived.** Treat a lost device as terminal for that device. In a fork change,
latch the first error, stop submitting, wake the API and worker waiters, and
keep a failed fence from releasing in-flight resources as completed. Test by
injecting failure on submit, wait and acquire with two pending frames, including
an XR frame holding images. Keep a recoverable out-of-date swapchain on its own
path. The external monitor now stops the series on a logged Vulkan error.
This prevents accepting subsequent measurements from a failed run. The underlying renderer issue remains open.

**Unverified.** Nothing here identifies the command that caused the page
fault. The logging and retirement behavior is a secondary issue. Avoid blaming
a specific shader, actor, memory capacity, driver or the probe. For root cause
use a dedicated test host with validation available. Start with a captured
sequence of resource lifetimes and independent core and synchronization
checks before another stress attempt. Keep validation outside timing runs.

### P0. Make profiling trustworthy

**Read and measured.** The uncorrected `pilot3` recorded 1,286 Presents and
only 265 Vulkan rows, with late rows showing no world-scene time. In
VkOpenXRFrame.cpp:160 the scene and XR copy go to a non-closing submit before
W_Present increments its counter (VkDevice.cpp:1832). VkProfile.cpp:153 used
the old index. This can attach work to a previous row that is already complete.
The [local overlay](../../tools/viblivion/bench_overlay.py) attributes these
submissions to the upcoming Present and preserves the closing submit's ID.
At the tested revision the closing submission is marked in W_Present. Audit
other flush sites again if that order changes. The analyzer rejects missing
profile rows and empty scene timings in either sampled window.

**Measured.** With the correction, `xp1` produced 1,322 rows, 1,067 accepted
pairs, no refusals and a Gold Road average of 113.42 ms GPU work versus
113.45 ms between pairs. Different script handling between pilots precludes
a performance comparison. This is a timing-integrity check. Initial menus,
loading and the unretired tail are outside both measurement windows.

**Read and measured.** An overlapping argument shift at
`src/TESShared/TESScriptCompiler.cpp:515` left the stress cap at 10 despite
the dispatched command in `pilot2` and `pilot3`. The latter also logged a
script compilation failure. Reusing the [existing guarded memmove change](../../tools/viblivion/combat_probe.py)
restored the readback to 200 in `xp1` and `dp1`. The cap is an admission
condition (MiddleHighProcess.cpp:2183), not a count. In `xp1` all 99 game
intervals of the stress window (78,90] s had 19 player targets. Its 99 accepted
pairs averaged 121.52 ms, worst 127.00 ms. **No 50-fighter result.** The
baseline runner cannot request this wave. The reader keeps the old diagnostic
separate and `--require-fifty` rejects it.

### Portability and compatibility

**Read** at the pinned revision unless otherwise marked.

| Area | Finding and transfer decision |
| --- | --- |
| Native architecture | Linux builds x86-64 with the SDL platform layer, Vulkan RHI and native OBSE code. Preserve the native object lifetime and calling convention. Bring across portable computations and typed adapters. Classic executable addresses, 32-bit hooks and D3D9 state interception have no role here. |
| Stereo | `src/VR/Stereo.cpp:145–185` places two cameras, draws the world per eye, restores the camera and submits both surfaces. Main.cpp:887,3102 and TESWater.cpp:1652 already gate fades, shadow maps and ripple work on the second view. Avoid counting these twice as opportunities. Reuse culling **tests** for asymmetric frusta, including items visible to one eye only. Preserve distinct eye-dependent reflections and clipping. |
| CPU and GPU | Main.cpp:2396–2671 brackets the frame. The AI phase includes calendar, faders, scripts and process lists. Animation includes Havok, cell updates and projectiles. Render includes waiting. VkFront queues the worker. **Measured.** RHI reports depth two, uploads on graphics queue family 0 queue 0. A high render phase on a blocked CPU cannot justify more simulation threads. |
| Landscape and assets | TES.cpp:3470–3611 already predicts a grid row with a default two-second lead. VkPrewarm.cpp:221–284 reads pipeline manifests and schedules workers. **Measured.** Startup had zero shipped manifest entries. **Unverified.** Asset throughput, modded textures, terrain transitions and continuous movement need a route with I/O bytes, queue depth, residency and worst interval at every boundary before changing prefetch. |
| Faces and meshes | `src/TESShared/FaceGen/BSFaceGenModel.cpp:1257–1265` already implements the OBNG VolatilePack idea for morphing heads. The preset leaves `VIBLIVION_FACE_VOLATILE` unset. Setting it even to 0 selects the old path. Compare actual dirty updates, expressions, skinning, save/reload and two-eye images before extending the cache to more meshes. |
| AI and ownership | [PeriodicAllies](../../src/engine/world/PeriodicAllies.h), [CombatLookup](../../src/engine/world/CombatLookup.h) and [CombatStop](../../src/engine/world/CombatStop.h) have prototype adapters for [allies](../../tools/viblivion/NativeAllies.h), [lookup](../../tools/viblivion/NativeCombatLookup.h) and [stop](../../tools/viblivion/NativeCombatStop.h). Preserve order, actor identity, event membership and unload invalidation. Do not retain actor references across a cell change. Compare outcomes per actor before routing a call. |
| Mods and saves | README and the OBSE code distinguish native script support from 32-bit DLL patching. **Measured.** The official list and harness save entered the world. The save has no supplied co-save. **Unverified.** Per-plugin record parity, external commands, co-save round trips, missing masters, custom meshes and textures, audio, exit with player mods and hardware VR. Recheck the [three earlier local fixes](../../knowledge/viblivion.md#three-faults-fixed-in-the-private-fork-not-sent-upstream) with independent fixtures. |
| Build | CMakeLists.txt:179–194 and 338–340 use pkg-config on Linux but glob an unset FFmpeg prefix at post-link. **Measured.** The first generated rule copied a large host library set from /lib. Supplying a private prefix constrained the regenerated Ninja command to the four FFmpeg libraries. Only the executable, glyphs and precompiled shaders are taken from the build directory for the game. |

**Measured.** On this host the x64 builds of PeriodicAlliesTest, CombatLookupTest,
CombatStopTest, VolatilePackLogicTest and VolatileLayoutTest exited successfully
with assertions enabled. The fork's EyeMathTest passed. These checks cover isolated
logic. They say nothing about whole-frame gains or in-game equivalence.
The benchmark itself reuses the OBVR lock protocol, OBNG host sampling,
the reviewed command sequence, official plugin order, compiler correction
and participation counters. It leaves the optional combat and mesh routes out.

## Reproduction

Use a private Linux worktree with the Deck toolchain and the matching runtime
libraries above. Require access to the private fork, the local GOTY files
and the exact harness save in the Steam prefix. The scripts intentionally
do not supply those files. The two lock files created by OBVR's harness
must already exist in `~/.local/share/obvr-harness`. Use a native Linux
filesystem. Reserve space for a full copy of the input set and the build.

From the worktree root on the reference Deck, put the wrapped compiler,
Nix tools and patchelf 0.19.3 on PATH. The script also recognizes a unique
0.19.3 installation in /nix/store. The setup script accepts only a fresh
`build-engine/native30`. Skip setup when reusing the reference build. It
fetches the pinned fork, checks the edited files by hash, downloads the
pinned minimp3 header and verified SteamOS development packages into the
worktree and links against host libraries. No package installation is needed.
The reference was built in stages, including an incremental re-link for
the two fixes. The helper consolidates those steps for a clean checkout.

```bash
export PATH="$HOME/tools/clang-multi/bin:$HOME/.nix-profile/bin:$PATH"
bash tools/viblivion/bench_build.sh
```

All names must be new. A completed series takes six private runs and two
full inventory scans, plus time waiting for the exclusive locks. Use the
same order for each subsequent build.

```bash
export TMPDIR="$PWD/build-engine"
python3 -B tools/viblivion/bench_native.py --exclusive --check-inputs \
    d1:desktop x1:xr x2:xr d2:desktop pd:desktop:profile px:xr:profile
python3 -B tools/viblivion/bench_report.py d1 x1 x2 d2 pd px
python3 -B tools/viblivion/bench_report.py --csv d1 x1 x2 d2 pd px > "$TMPDIR/native30/summary.csv"
python3 -B tools/viblivion/bench_report.py --json d1 x1 x2 d2 pd px > "$TMPDIR/native30/summary.json"
python3 -B -m unittest discover -s tools/viblivion -p 'test_bench_native.py'
```

The [committed CSV](viblivion-deck-2026-12-30.csv) records sample counts,
mean, p95, p99, worst and interval budget misses. The profile flag separates
the two instrumented passes. Phase and GPU category times are milliseconds.
Host RSS, high-water mark and swap are KiB, VRAM and GTT are device-wide
bytes, frequency Hz, temperature millidegrees Celsius and power microwatts.
`session_pairs` covers the whole run and repeats per metric. Never sum it.
Keep raw files in `build-engine/native30/runs/<name>`. Compare the INI, GPU,
host and manifest before drawing conclusions. The report rejects mixed
binaries, profiles masquerading as plain runs, launcher drift and different
inputs. Analyze different binaries in separate series.

To exercise the portable code without a game process, run outside a timed series.

```bash
p=build-engine/native30
export TMPDIR="$PWD/build-engine"
mkdir -p "$p/check"
for unit in PeriodicAllies CombatLookup CombatStop VolatilePackLogic VolatileLayout; do
    clang++ -std=c++20 -O2 -UNDEBUG -Isrc -Itests "tests/${unit}Test.cpp" -o "$p/check/$unit"
    "$p/check/$unit"
    file "$p/check/$unit" | cut -c1-90
done
clang++ -std=c++17 -O2 -I "$p/fork/src" "$p/fork/tests/vr/EyeMathTest.cpp" -o "$p/check/EyeMath"
"$p/check/EyeMath"
```

**Measured.** All 16 benchmark unit tests passed. The CLI accepted the six
reference runs, rejected `dp1` for Vulkan failure and rejected `xp1` under
`--require-fifty`. Full discovery in tools/viblivion ran 171 tests with 158
passes, 12 skips and one error in
`test_current_classic_draws_accept_both_measurements`. The legacy
render_probe allowlist does not recognize RouteStereoDraw.cpp. Its digest
starts with `d6fd3ed3642d`. The file, allowlist and test are unchanged from
the pre-audit commit `6d446fe`. The Classic guard remains in place.
