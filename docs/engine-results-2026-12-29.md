# Engine modernization on Steam Deck, 2026-12-29

This is the evidence index for the [engine objective](engine-objective.md).
The working branch is `codex/obng-engine-modernization`. Its starting
point 866c552 adds the objective to b3ad056. The detailed findings,
including negative results, addresses, switches, test inputs and run
IDs, live in the links below and the [function ledger](../re/ledger.md).
Times are milliseconds unless a row says otherwise. Maxima are observations. Future frames may be longer.

## Distance to the targets

**Measured** the [50-attacker battle](#desktop-battle-with-exactly-50-attackers)
on Deck, 1280×800 desktop. Across six runs with a common 46 seconds,
the original averaged 25.09 FPS, the starting branch 32.90 and the
candidate 33.74. The candidate missed the 60 Hz budget on all 3,106
intervals. The camera and geometry counts differed. The comparison
without the one host gap gave 25.12 and 33.76 FPS for original and
candidate. In the [90 Hz stand-in forest](#native-resolution-with-dual-stereo)
the candidate averaged 16.13 pose intervals per second. Every
interval missed 90 Hz.

**Derived** the candidate's desktop combat mean would need to fall by
12.97 ms and the worst observed interval by 27.11 ms to meet 16.67 ms.
The two GPU scene passes alone averaged 46.23 ms over the 11.11 ms
VR budget. These are measured workloads on Deck.
**Unverified** both goals on the target PC and an actual headset,
the performance of a complete 64-bit engine and parity across user
mod lists. See [settings](#reproduce-the-final-comparisons),
[verification](#verification-and-coverage) and the [run index](#run-index).

## What changed

**Measured** in separate, focused comparisons. Read each line within
its own experiment. The individual savings cannot be added to predict FPS.

| Work and implementation | Local result | Effect outside the operation |
| --- | --- | --- |
| [Grass patch search](subsystems/grass-fade.md#one-index-per-camera-update), a901ecf | 524,718 + 46,507 answers checked, no differences. One index per camera update. Mean cost per build 2.635 → 1.122. No isolated maximum for that operation. | Four mounted runs. Work mean / maximum 12.554 / 35.338 → 12.560 / 32.818. |
| [Full-rate reference animation](../knowledge/cell-script-pass.md#full-rate-animation-lookahead-on-deck-2026-12-28), 038778e | 3,409,675 block heads agreed. Mean cost 1.0712 → 0.5635 in 31 adjacent pairs. | Four separate desktop runs. Interval mean / maximum 7.795 / 17.034 → 7.491 / 20.568. Worse peak. |
| [Actor skeleton statistics](subsystems/scene-update.md#leave-actor-statistics-dormant-when-there-is-no-consumer-2026-12-28), 255cefe | Skip optional counting with no summary consumer. 213,739 calls checked, no differences. 2.5255 → 2.1499 in 25 pairs. | 16 of 25 pairs improved the frame. Pooled mean / maximum 34.149 / 45.631 → 33.744 / 45.109. |
| [Bone palettes](../knowledge/bone-palettes.md#four-lanes-for-three-register-bone-palettes-2026-12-29), 2d2c25d | SIMD on three-register palettes. 3,009,511 palettes and 28,956,557 bones checked, no mismatches. Mean 0.7966 → 0.5983 per step. | In the same fight, frame mean / maximum 34.5592 / 44.4074 → 34.7528 / 76.7978. |
| [Free block order](../knowledge/memory-and-address-space.md#ordering-free-blocks-before-decommit-2026-12-29), 05bc28c | Release mean / maximum 20.412 / 205.622 → 7.125 / 68.618. | A shorter release did not establish faster steady play. |
| [Batch adjacent pages](../knowledge/memory-and-address-space.md#batching-adjacent-pool-pages-2026-12-29), e361922 | With ordered blocks, 32,991 pages in 1,401 calls. Separate comparison 7.293 / 67.193 → 2.102 / 14.941 per release. | Move to resumed frame mean / maximum 2781.23 / 2967.92 → 2784.50 / 3000.38. |
| [Completed paths](../knowledge/threading.md#a-second-opportunity-for-completed-paths-2026-12-29), 1e33ee5 | A bounded extra check cut the time from a path request to its first successful check from 154.53 / 4830.78 to 81.41 / 2512.74. | Frame mean / maximum 8.653 / 26.923 → 8.890 / 26.921. PathPoll stays opt-in. |

**Derived** a pass that costs one millisecond can matter for a VR
frame, yet the measured saving can fall outside the limiting part
of the frame. For whole-game tests, separate the original engine,
the starting plugin and the changed plugin.

## Failure handling and compatibility

**Measured** on mapped original instructions or isolated game runs,
as indicated in the linked evidence. A successful scenario does not
establish that a rare fault occurred naturally.

- [Missing skeleton and face bones](../knowledge/actor-head-tracking.md#missing-tracking-bones-2026-12-29).
  Nine failure cases faulted in the original oracle. The guarded
  cases returned safely and valid outputs matched. The battle did
  not reproduce the missing bone condition.
- [Sound buffer ownership and PCM duration](../knowledge/menu-open.md#pcm-duration-and-directsound-failure-cleanup-2026-12-29)
  and [cache allocation failure](../knowledge/menu-open.md#wav-cache-ownership-when-an-allocation-fails-2026-12-29).
  The guards preserve the owner's file on refusal and release failed
  buffers. The existing background music route removed two large
  main-thread graph builds in the [timer experiment](../knowledge/combat-fifty.md#two-music-transitions-inside-the-audio-update-2026-12-29).
  [Worker startup](../knowledge/threading.md#music-worker-startup-and-graph-failure-2026-12-29)
  now fails back to the original factory. An isolated lookup failure
  sent all four requests directly to it.
- [Archive reads](subsystems/mod-assets.md#validate-the-archive-buffers-before-decode-2026-12-29).
  Reject invalid ranges, overlap and wrapping capacity before fast
  decode. 5,008 in-game outputs agreed with zlib. Most measured
  large map reads were at startup or a menu boundary, so an extra
  decoded texture cache did not merit its memory cost here.
- [Cell unloading](../knowledge/threading.md#thread-ownership-during-a-split-cell-eviction-2026-12-29).
  Only the owner thread reads or changes the live held list and
  budget. Workers see a diagnostic copy. A matching worker lookup
  did not occur on the flight. The concurrent reader test covers
  publication independently.
- [Model lifetime](../knowledge/deletion-queue.md#count-the-references-from-sound-registration-to-the-old-model-2026-12-29).
  Sound registrations explained the outstanding counts on two traced
  models. The existing Engine Crash Fixes route owns the queue fix.
  OBNG now leaves its frame call intact, with a conservative fallback
  for a returning wrapper. The two projects remain separate.

**Derived** keep the harness observers OBNGFrames, OBNGHeap and the
one-time arena fixture OBNGArena out of player installations.
No changes to actual game folders, saves, the Windows checkout,
OBVR or Engine Crash Fixes are part of this branch.

## Results that did not justify enabling a route

- **Measured** the [grass pixel shader trial](../knowledge/render-thread-hardware-profile.md#moving-a-grass-discard-before-shadow-reads-2026-12-29)
  matched the isolated pixel comparisons. The closer pose pair gave
  mean GPU scene time 57.603 → 57.577 and worst frame work
  69.329 → 76.115. No shader substitution ships from that experiment.
- **Measured** selected scene lookahead, a second grass boundary
  check and the rebuilt decal classification each had a narrower
  local result than the frame comparison. See [scene updates](subsystems/scene-update.md),
  [grass](subsystems/grass-fade.md) and the [ledger](../re/ledger.md).
  They remain optional.
- **Measured** [Havok contact matching](../knowledge/character-controller-contacts.md#contact-matching-at-full-actor-rates-2026-12-29)
  accounted for about 0.11 ms per frame in the 50-actor sample.
  The controller and scene were much larger. No contact was removed
  to buy frame time.

## Which changes are in the player example

**Read** against 866c552, the only new settings in
[OBNG-player.ini](../plugin/OBNG-player.ini) are the seven below.
The DLL reads zero for each missing key. Each can also be disabled
explicitly with zero. These are repository defaults for that
example. No installed INI was updated.

| Section | Key | Value | What it controls |
| --- | --- | ---: | --- |
| Route | GrassSweep | 2 | Per-camera patch index |
| Route | PaletteRows | 2 | Three-register skin matrices |
| Route | WavGuard | 2 | Invalid PCM and failed sound buffers |
| Route | SoundReserve | 1 | Bounded first reservation in the WAV cache |
| Route | PoolOrder | 2 | Free block ordering before releasing pages |
| Route | PoolBatch | 2 | Adjacent pages from the same pool |
| Fix | TrackingBones | 2 | Missing nodes in actor tracking |

**Derived** use [the ledger](../re/ledger.md) for individual gates.
A passing original-output comparison on supported data and an injected
fault test answer different questions. Verify any mod-specific skeleton,
sound, asset or loader interaction on a private copy of that load order.
In particular, the page release tests used PoolPageRelease=1,
and SoundReserve only applies with SoundFileCache. No second copy of
the sound model queue fix is installed by OBNG.

## Reproduce the final comparisons

**Measured** on Steam Deck, AMD Custom APU 0932 (4 cores, 8 threads).
The Deck wrapper in OBVR's artifacts/deck-test imports
`tools/hand-script-run.py`, selects an isolated game tree and
Proton 11.0, restores the default game INI in the slot, skips the
intro movies and enables Oblivion.esm and all ten official ESPs.
Steam 1.2.0416, MD5 cdd2f0c5eff198d4f26b7b5b54ce4930.
OBVR DLL 16f19d0903a2b857 and INI 93178bc12b9f1cde were common
to all arms. Hashes below are SHA-256 prefixes. Run identifiers
are local time on 20261229, slot 1.

| Arm | OBNG | INI |
| --- | --- | --- |
| A | Absent | Absent |
| B | Branch start 866c552, DLL 2371a47939016370 | fe84cb481590d2aa |
| C | c735047, DLL 1cbd16157c8cd585 | fe84cb481590d2aa |

**Read** the [profile generator](../tools/bench/full_rate.py)
starts from the repository player example. B ignores unsupported
keys. No slow update schedules for actors, scripts, reference animation,
trees, water or shadows. Asset conversion, grass replacement, range
cuts, visibility shortcuts and deferred quest targets are disabled.
Grass end and start of fade are 8000 and 7000. AI and audio run during
measurement. The ride pauses AI for positioning and resumes it at
mount. No extra PathPoll setting. Use the same INI for B and C.
The checked preset is for the harness. All 170 keys and values
match the earlier 71e5cabd9321a055 full-rate test file. Commit
d95181f changes the order in the player example. The profile does not establish visual equivalence.

From the repository root, use a private build directory and generate
the inputs. The arena uses [the original 50-actor script](../tools/hand-scripts/obng-armed-arena.txt)
606185d3e086c3fc. The market uses [one complete trip](../tools/hand-scripts/obng-market-return.txt)
c2e02ebd45fe2fc2.

```sh
python3 -B tools/bench/full_rate.py --checked --quiet > build-engine/OBNG.ini
python3 -B tools/bench/fixed_view.py --flat | sed 's/^wait 70$/wait 24/' > build-engine/station-flat24.txt
python3 -B tools/bench/fixed_view.py | sed '$s/^wait 20$/wait 4/' > build-engine/station-dual4.txt
sed '/^ini Render GrassAllAround=0$/a ini Render Stereo=dual\nini Render SinglePassStereo=0' \
    tools/hand-scripts/obng-priory-gallop.txt > build-engine/priory-dual.txt
```

- **Read** isolate all runs with `--headless --no-steamvr --parallel --exclusive`.
  Use [host.py and controls.py](../tools/bench/frames/README.md#check-a-comparison-against-the-original)
  to record power, process and display settings and check the summaries
  and plugin order. OBVRHarness for all but the arena, OBVRHarnessTall
  there. Use `--plugin` for each DLL and INI. Check for AC and a 15 W cap.
- **Read** desktop uses 1280×800, iPresentInterval=0, Render.Enabled=0
  and Stereo=none. Keep the 1536×1536 72 Hz stand-in arguments even
  though the game does not create eyes. A reported desktop FAIL is
  usable only for the three absent headset lines after checking
  completion and the back buffer. Require PASS for stereo.
  Desktop timing comes from [OBNGFrames](../tools/bench/frames/README.md)
  fda64c146b060421 and `OBNG_FRAME_TRACE=1`. Arena uses the
  [scene-count build](../tools/bench/frames/README.md#compare-submitted-scene-load-during-a-desktop-fight)
  077f4a50416a0941 instead, with OBNGArena dcb7b098fd14fe93
  and `OBNG_ARENA_WAKE=1`.
- **Read** simulated VR uses OBVR's profiler with Dream Air, IPD 63 mm,
  dual stereo and late pose wait. The ride (22a06214338e5ceb)
  requests 1536×1536 at 72 Hz. Native forest (c64b79384b0024dc)
  requests 4036×3376 **per eye** at 90 Hz with [these high-detail
  settings](../knowledge/render-thread-hardware-profile.md#dream-air-stand-in-at-90-hz-on-steam-deck-2026-12-29).
  The desktop version 9fcfa68dcd23481b
  uses its own settings. The sole change from cb513f589eff732c is
  the hold between forest and finish, from 70 to 24 seconds on all
  three arms. After repeating an interrupted market run, this leaves
  about 21 seconds per desktop sample after the guard and preserves
  both stereo orders for the original and the candidate. Keep the
  desktop and stereo results separate.
- **Measured** all eight prior 4036×3376 scripts using profiler
  start 38 and duration 52 exported before the finish mark.
  For both stereo orders the only edit to cba8baf0b91366e6 is
  the wait **after** finish, from 20 to 4 seconds. The capture,
  measured window and all graphics settings remain unchanged.
- **Unverified** a physical headset, real compositor pacing,
  reprojection, other mod lists, the target PC and sustained
  maximum detail in arbitrary play. Keep these workloads separate.

## Findings outside the final matrix

**Measured** [twelve visits back to the market](../knowledge/deletion-queue.md#twelve-returns-with-the-same-observer-2026-12-29).
The two controls each added 42 MiB of anonymous memory inside the same
256 MiB address range. With the external queue fix the range stayed
at 137.56 MiB of anonymous pages on all twelve returns. The growth
outside the range was 3.14 / 7.93 / 1.76 MiB, respectively.

| Build for this memory test | Change in anonymous MiB | Peak process VmHWM, MiB | Change in non-free heap blocks |
| --- | ---: | ---: | ---: |
| Original | +45.14 | 510.25 | no internal probe |
| OBNG aa06a5a | +49.93 | 563.38 | +51,269 |
| Same OBNG with Engine Crash Fixes 45e23d8, queue only | +1.76 | 507.26 | −984 |

**Derived** queue service is a separate fix. Earlier OBNG overhead
remains visible in the absolute memory numbers. No exact ownership
of all resident pages or forecast for a large mod list follows.

**Measured** [the same long runs with the menu boundaries checked](../knowledge/menu-open.md#load-timer-and-return-to-world-rendering-over-twelve-trips-2026-12-29).
Mean / maximum command mark to first non-menu Swap, twelve trips
each. From the market to the woods, original 3234.70 / 3321.12 ms
and aa06a5a 2930.71 / 3020.82 ms. Returning, 2997.85 / 3072.86
and 2701.26 / 2746.42 ms. The menu tail itself was longer with
OBNG. **Unverified** time until input or a clear view.

**Measured** [the separate 64-target battle](../knowledge/combat-fifty.md#a-larger-battle-with-64-player-targets-2026-12-29).
The original and OBNG 1e33ee5 ran at 24.85 and 29.65 FPS over 47
common seconds. Mean / worst intervals were 40.249 / 63.102 and
33.728 / 62.428 ms. All 2,561 missed 60 Hz. Just two seconds also
matched the four scene counters within 5%. See the [mass entry
study](subsystems/combat-and-actors.md#mass-entry-with-50-and-64-active-opponents-on-deck-2026-12-29)
for the first few seconds and two audio stalls timed independently
in separate 50-target fights.

**Measured** [single-pass diagnostics](../knowledge/render-thread-hardware-profile.md#keep-disabled-eye-tracing-out-of-the-draw-2026-12-29)
in 070108. Plan 2, two eye draws in one scene pass, 4036×3376 each.
All twelve reported shader-class/pass entries changed registers for
the second eye and restored the first values. The [watchdog
check](../knowledge/threading.md#step-timing-for-the-hang-and-hitch-observers-2026-12-29)
matched 644 sample lines to 14 steps and verified the duration of
six consecutive step pairs. This run had diagnostic readbacks and
sampling. Do not mix it with the dual-pass timing results.

## Final comparisons

### Desktop battle with exactly 50 attackers

**Measured** [six runs in both orders](../knowledge/combat-fifty.md#checking-the-original-branch-start-and-release-candidate-together-2026-12-29).
The table uses all 46 seconds with both counts at 50 throughout all
six recordings, pooled by build. Every interval missed 60 Hz.

| Build | Intervals | FPS | Mean / p95 / p99 / worst interval ms | Swap / rest mean ms | Mean RSS MiB |
| --- | ---: | ---: | --- | --- | ---: |
| A, original | 2,307 | 25.09 | 39.861 / 51.098 / 57.425 / 108.990 | 16.963 / 22.899 | 551.81 |
| B, 866c552 | 3,028 | 32.90 | 30.392 / 36.862 / 39.993 / 42.638 | 13.792 / 16.600 | 589.56 |
| C, c735047 | 3,106 | 33.74 | 29.634 / 36.409 / 39.227 / 43.774 | 12.991 / 16.643 | 586.36 |

**Measured** the full host check fails. A 4.176 s gap in the Linux
sampler in B2 ended 0.689 s before the first script mark. No gaps
during the scenario. Comparing only the four runs with A and C
passes the host check. On their 47 common seconds the mean / worst
was 39.806 / 108.990 vs 29.617 / 43.774 ms, 25.12 vs 33.76 FPS.

**Derived** A to C includes all gains already on the starting branch.
The mean with C was 0.758 ms shorter than B, the worst 1.136 ms
longer. C submitted fewer batches and triangles. No second across
all six met the additional 5% scene criterion. Even C versus itself
matched it for just four seconds out of 47. No incremental FPS claim.
The time outside Swap alone exceeded the entire 60 Hz interval in
44.30% of C's frames. A faster draw path alone cannot close this gap.

**Measured** [an earlier comparison against the same starting branch](../knowledge/combat-fifty.md#regression-against-the-starting-branch-in-two-orders-2026-12-29)
gave the opposite sign. On 46 common seconds at 50 targets, 866c552
and 1e33ee5 took 30.200 / 43.074 and 31.652 / 47.394 ms mean /
worst. The 4.8% mean regression was largely in Swap. Both had the
older observer without the four scene counters. In [a separate
original comparison](../knowledge/combat-fifty.md#both-orders-with-50-active-and-targeting-2026-12-29)
with a different fixture version and path setting, 26.29 to 33.39
FPS included existing OBNG effects. **Derived** retain both records.
The later measurements do not identify a fix for the earlier
regression.

### Mounted travel with dual stereo

**Measured** [three 72 Hz stand-in rides](subsystems/grass-fade.md#a-mounted-dual-pass-comparison-on-deck-2026-12-29).
A / B / C did 179 grass builds each. Mean cost per build 3.424 /
2.254 / 2.315 ms. Mean / worst work between pose waits 18.438 /
51.343, 17.752 / 38.674 and 17.643 / 36.876 ms. Mean / worst pose
interval 26.680 / 55.556, 26.501 / 41.668 and 26.813 / 41.669 ms.
Over 1.5 periods on 803/898, 813/903 and 825/893 intervals.
**Derived** no FPS gain. The number of patches already differed at
mounting. This test kept the original cone across all three builds.

### Market, woods and return on desktop

**Measured** [one trip per build](../knowledge/menu-open.md#three-desktop-visits-with-the-release-builds-2026-12-29).
Time in ms from the command mark to the first non-menu Swap.
The internal load timer, first menu gap and tail are listed separately
in the linked results.

| Arm | First market | Woods | Market return | Frame mean / worst ms on return |
| --- | ---: | ---: | ---: | --- |
| A | 3497.1 | 3311.8 | 2996.1 | 6.409 / 14.897 |
| B | 3190.7 | 3113.1 | 2851.4 | 6.147 / 14.141 |
| C | 3045.8 | 2766.4 | 2630.7 | 7.323 / 15.503 |

**Derived** C returned to a non-menu frame earlier but subsequent
intervals on that visit averaged 1.176 ms longer than B. Almost
all of the difference was inside Swap. The pictures show different
NPCs in the foreground. In the older twelve-trip run even the
original varied by 1.939 ms in the per-visit mean. No causal claim.

### Native resolution with dual stereo

**Measured** [five exclusive high-detail forest runs](../knowledge/render-thread-hardware-profile.md#native-dual-stereo-on-three-builds-2026-12-29).
4036×3376 pixels per eye. The table uses the same 28-second window per run. A and C each
pool two orders, B is a single run. The rate uses the mean
interval between completed pose waits on the 90 Hz stand-in.

| Arm | Beats | Beats/s | Work mean / worst ms | Interval mean / worst ms | Two GPU scene passes mean / worst ms |
| --- | ---: | ---: | --- | --- | --- |
| A | 894 | 15.98 | 57.295 / 211.262 | 62.578 / 222.220 | 57.891 / 71.177 |
| B | 434 | 15.52 | 58.598 / 72.101 | 64.439 / 77.860 | 59.877 / 66.619 |
| C | 901 | 16.13 | 56.470 / 101.123 | 62.005 / 111.110 | 57.344 / 65.049 |

**Derived** every individual scene pass for one eye exceeded the
90 Hz budget for both eyes. The five-way pose check fails, with
0.8 units of separation between the first original and starting
plugin along one axis alone. The B and C positions pass, though
the second C run reported one fewer grass patch. The C peaks
of 100.939 and 101.123 ms occurred in different phases. This does
not establish an FPS improvement. No SteamVR compositor ran.

### Desktop forest

**Measured** [three desktop holds](../knowledge/render-thread-hardware-profile.md#desktop-forest-with-three-builds-2026-12-29) at 1280×800.
A / B / C mean and worst intervals were 8.034 / 15.017, 7.862 / 15.522, 7.522 / 13.663 ms.
0/2612, 0/2669, 0/2790 intervals exceeded the 60 Hz budget.
**Derived** The pose check passed. A and C had zero active combatants,
B had up to two. One observation per build cannot isolate a route effect
or establish performance in an outdoor battle.

## Verification and coverage

**Measured** on the c735047 release source. The 32-bit Clang
projects passed 162 engine and 86 plugin tests. The original-function
tests used `OBNG_ORACLE_EXE` pointing at the isolated Steam EXE.
The Windows release DLL was built with clang-cl without deployment.
The candidate in all final runs uses that same file. Later commits
add evidence and tests outside production code.

**Measured** the [standalone 64-bit tests](../tests/host64/README.md)
ran at e99bea9 with GCC 16.2.0. All 30 cases passed. A Clang -m32 configuration correctly
failed the 64-bit pointer-size gate. The 10 changed tests that execute
original instructions remain in the 32-bit projects. Native 64-bit
test programs also exercised 28 selected cases with GCC ASan/UBSan
during development. CellPlaces and StepProgress passed separate
TSan runs. **Unverified** a complete 64-bit engine, a Windows build
of the host suite, or sanitizer coverage of the game process.

**Measured** offline checks and command lines. From the repository
root, supply the isolated original path and configure the normal
32-bit Clang test builds as in their CMake files.

```sh
ctest --test-dir build-tests --output-on-failure
ctest --test-dir build-plugin-tests --output-on-failure
python3 -B -m unittest discover -s tools/bench/frames
python3 -B -m unittest discover -s tools/bench
python3 -B -m unittest discover -s tools/viblivion -p 'test_render_probe.py'
python3 -B tools/re/ride-frame-split-test.py
```

**Measured** 84 frame-tool tests, 10 other benchmark tests,
7 render-probe tests and 6 mounted-reader tests passed. The line
limits were checked against 866c552 for changed files, including
C++ functions using OBVR's size reader and Python functions via AST.
A text merge check against the separate local 1a758c4 from merge
base 27376cd reported no conflicting hunk. **Unverified** the two
branches running together. The Windows checkout and installed plugin
directories were left alone.

### Run index

**Measured** the [portable run index](engine-runs-2026-12-29.tsv) covers
162 isolated reports including pilots.
52 stand-in stereo runs passed. 108 desktop runs had only
the three absent headset lines. These are counts of harness verdicts.
Use the tighter scene, timing and actor checks for each comparison.
The script SHA-256 matched the input on every completed report.
The desktop subset also passed the 1280×800 back-buffer and flat
rendering checks. The first 215444 ride has a complete PASS and
no separate launcher finish flag. Count the harness report.

**Read** the launch revision column describes the working repository
at launch. It need not be the DLL revision. Use the plugin file
hashes (first 16 SHA-256 digits), individual evidence sections and
run IDs for build attribution and overrides. Blanks in plugin
columns on unfinished runs mean that the final report was missing.

- Excluded the [short ride](subsystems/grass-fade.md#reusing-ordered-grass-bounds)
  and the [missing profiler export](../knowledge/threading.md#thread-ownership-during-a-split-cell-eviction-2026-12-29).
- Six other started runs had no final report and supplied no
  measurements. Grass node probe 20261228 22:27:22, script hint
  20261228 23:48:43, model roots 20261229 04:47:27, the second C
  fight 20261229 07:12:50, C market 20261229 07:36:22 and stereo
  A 20261229 07:40:58. The last three drivers exited with status 143.
  Each time the matching
  PID and harness token identified the remaining process in the private
  slot. It was stopped before repeating the same inputs at 07:14:27,
  07:38:22 and 07:42:15 respectively.
  Startup times here are local CET. No diagnosis from those stops.

## What to try next

1. **Derived** from the combat counts and [earlier actor
   measurements](../knowledge/combat-render.md#full-rate-deck-render-and-cell-costs-2026-12-28).
   Repeat the arena comparison with one change at a time for the
   separate sight-candidate work 04ad422 and face packing 1422bd5
   on local 1a758c4. Neither change is present in C. Record update,
   draw and wall time in the same actor-count windows. Compare
   visibility decisions and pose outputs before considering a merge.
   [Skeleton jobs](subsystems/engine-jobs.md#p1-skeletons) still need
   a lifetime proof. Pass workers immutable inputs and keep changes to
   the live scene on its owner thread.
2. **Measured** in the [pass profiler](../knowledge/render-thread-hardware-profile.md#which-passes-consumed-device-time-in-the-native-forest),
   004310, the full-width single pass took 57.425 device ms per ready
   sample. Grass and leaves accounted for at least 25.083 and 9.797.
   **Derived** profile overlapping foliage and early depth rejection
   next, preserving alpha, shadows and the same geometry. Check
   both eyes against a repeated reference before timing a candidate.
   A dual eye and a full-width single pass cover different work.
3. **Derived** repeat the model-lifetime experiment with a representative
   mod list and both load orders of the two plugins, tracking live
   blocks, peak residency, late frames and audio behavior together.
   For cells, prioritize the mark-to-resume tail. The shorter
   decommit phase alone did not establish a shorter transition.

**Unverified** all three follow-up experiments. These are engineering
priorities for the next comparisons, with no change to default quality,
combat rules or the installed load order.
