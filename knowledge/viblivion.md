# Viblivion (the 64-bit port built from tes4decomp) against OBNG

See the [engine strategy](../docs/subsystems/engine-presentation.md) and [Remastered pairing findings](altar-pairing.md).

## VR pixel cost and grass overdraw (2027-01-02)

**Measured.** The [CPU and GPU profiles](../docs/subsystems/viblivion-pixel-cost-2027-01-02.md)
at `ea95bb1` show 17.970 / 29.841 ms active CPU time for two world
calls against 115.346 / 117.565 ms GPU on the road. Near grass depth
and equal colour (`db95ecb`) reduced paired GPU mean / worst from
110.095 / 110.682 to 103.229 / 103.800 ms and 116.215 / 116.956 to
107.265 / 108.082 ms. Six visible replays matched colour and depth
in both eyes. The unprofiled road result was 9.214 FPS against 8.539
previously and 14.569 on OBNG SPS. No demonstrated market benefit.
The `depth-near` route is opt-in in the isolated renderer.

## Vulkan multiview and XR validation (2027-01-02)

**Measured.** The [paired VR comparison](../docs/subsystems/viblivion-multiview-2027-01-02.md)
at `baf36ae` and `74d9551` found exact scene color, depth and stencil
in eight eye samples with active multiview. The Deck did not gain frame
rate from fewer draws. Keep the switch off by default. The previous XR
binary also failed the dynamic offset and image lifetime checks. The new
build passed core and synchronization validation with zero errors.

## Gold Road combat (2026-12-20)

**Measured.** Flat Linux, sound off, 2560x1440 with no frame limit, Ryzen 7 7800X3D,
RTX 4090, performance power profile. Runs took the OBVR exclusive locks in sequence.
Classic used a parallel slot, Proton/DXVK, xOBSE 22 and OBVR 2f0344595d3ceebd with
its rendering and hands disabled, no SteamVR. Native used headless Vulkan with
no Classic DLLs. Both read the same loose files, [official plugin list](../tools/viblivion/official-plugins.txt)
and copies of OBVRHarnessTall (ESS SHA-256 `0fec42bd053fec13c49a42e59d00072b7aad65ea12a7504743229966b6f32fac`).
Classic still loads other DLLs including engine fixes, Blockhead and the Walkers DLL.
The Walkers ESP was absent and Rise, Replace, Horde, Guards and Safeguard were off.

**Read.** OBNG tools based on 8a0802b. Classic used the [released archive](../docs/github-release-0.1.4.md)
at tag v0.1.4 (4ad7183), DLL SHA-256 `cd20d1d6ca7edde5c6897827976926762ce65c085eefc0403efdf7377cf5f48e`,
INI `57f2f10b94718d7c0f6c90f78bb1a0467d3cc5d6c7bc0d78d582a46d820641d0`.
The slot's Oblivion.exe has MD5 `12ce4840e11c64820943925f932d488f`, different from
the reference hash in AGENTS.md. The following instructions were checked on the slot's
image with objdump and compared with the decomp's symbols.

- **Read.** MiddleHighProcess::EnterCombat (0x0064BBC0), normal player-target branch
  0x0064BDB4..0x0064BDDB, compares the count from 0x00660530 against
  iNumberActorsInCombatPlayer (0x00B36A78) at 0x0064BDCA. Forced combat can bypass
  the gate. CombatController::DisplayDebugText (0x0061EB80) reads total (0x00B3B914)
  and player targets (0x00B3B90C) at 0x0061EBF8 and 0x0061EBFE.
- **Read.** CombatController::Update (0x006245B0) checks bProcessCombat (0x00B14B74)
  at 0x006245C2 and branches away at 0x006245C9. In the fork see CombatController.cpp:1115
  and TESScriptFunctions.cpp:6270. **Derived.** The `idle` mode (`tcai`) suppresses
  combat decisions. It does not remove all combat memberships or stop world updates.
- **Measured.** Fork vr-openxr bb00a7d reported 10 in the loaded world. The first
  native stress run (110145) failed to change this. In combat-check-gs a numeric
  argument acquired trailing text. **Read.** TESScriptCompiler.cpp:515 copies an
  overlapping suffix with strcpy. **Measured.** A local build using memmove including
  the terminator read 170, 180, 190, 195 and 200 back correctly in combat-check-corrected.
  The probe adds player/total counters to the existing frame log. SHA-256
  `0bf793eed7da904d53c982470e9fb98bb6e653c6c6034fecf69b5e6016ec8177`.
  The fork, install and plugin directories were left unchanged.

### Procedure

**Measured.** Same starting save, god mode, no player attacks, `cow Tamriel -27 -3`,
noon, timescale zero, `fw 00038EEE`, initial heading zero, auto vanity delayed.
Request groups of five 00069AD1 bandits in alternating directions, 360 to 810 units
from the player. Add 10, 15, 25, 50 and 50 at 32, 54, 76, 98 and 120 s. Each wave
builds on the preceding one. Combat can move the player. Equipment, positions and
survivors were not synchronized. Count the frames ending in seconds [5,15) after
the wave, outside spawn and debug capture. SDT 6 pictures were taken later, around
+18 s. Classic counts are snapshots. Native counters span the timed window.

**Measured.** Classic harness verdict **FAIL** on the stand-in headset check alone.
With Render.Enabled=0 and Stereo=none it never announced eye textures, rate and IPD.
The script finished. Use only flat timings after checking that exact failure, commands,
menu states at both marks, no intervening menu pause and the pictures. Classic timing
uses MangoHud elapsed times plus the original log's creation timestamp against
the marked ticks and recorded clock offset. Native timing uses FPSFrames.csv with
in_world=1. There is no per-frame menu flag on Classic. **Unverified.** Real VR
deadlines, compositor drops, audio cost and identical rendering or mod workload.

To repeat on the measurement machine, place the release DLL and INI in
`artifacts/combat/` and build the pinned fork normally first. Keep each run separate.
Use `--plan` as a third argument to inspect the commands. Inspect the Classic summary
on nonzero exit. Do not ignore other failures.

```sh
python3 -B tools/viblivion/combat_probe.py
tools/viblivion/combat-run.sh classic stress
PERF=1 VIBLIVION_EXE="$PWD/artifacts/combat/OblivionProbe" tools/viblivion/combat-run.sh native stress
python3 -B tools/viblivion/combat_report.py "$run_folder" stress
```

For Classic, use the directory with OBVR.log under `artifacts/combat/`. For native,
use the directory with Harness.log under `artifacts/viblivion/`. Repeat with
`default` (normal limit) and `idle` (normal limit, combat decisions disabled).
Before starting the next native run, copy `~/.local/share/viblivion-run/bin/perf.data`
beside Harness.log. Add `--profile` to the report command with the matching executable
available to perf. `classic-player` leaves the Linux slot's entire plugin list and
Walkers settings in place.

### Frame times

**Measured.** Runs named `combat-road-MODE-20261220-HHMMSS`. In order idle, default,
stress, the Classic runs were 110453, 112801, 111456 (slot 1). The native runs
were 113104, 112253, 112019 (all exited 0). Excluded early camera tests, a failed
setting change, interrupted launchers and a run where editing the runner during
execution broke teardown. One complete run per cell in the table.

**Measured.** Times in ms. PC/total means actors targeting the player / all combatants.
Requested counts are cumulative spawn requests. The last column gives the percentage
of flat frames over 1000/90 ms, a reference budget only. Stress requests a cap of 200.
Native read that value back. Classic handed the command to the game and the count rose
above ten. Its precise setting after the write was not logged.

| Build | Mode | Requested | PC/total | Frames | Mean | p95 | p99 | Worst | Over budget % |
|---|---|---:|---:|---:|---:|---:|---:|---:|---:|
| Classic | idle | 10 | 5/5 | 2300 | 4.348 | 4.615 | 4.819 | 5.240 | 0.000 |
| Classic | idle | 25 | 10/10 | 1678 | 5.959 | 6.460 | 7.360 | 15.109 | 0.119 |
| Classic | idle | 50 | 10/10 | 1181 | 8.463 | 9.051 | 10.888 | 20.567 | 0.677 |
| Classic | idle | 100 | 10/10 | 787 | 12.713 | 14.110 | 18.640 | 23.963 | 100.000 |
| Classic | idle | 150 | 10/10 | 525 | 19.061 | 20.692 | 24.895 | 32.814 | 100.000 |
| Classic | default | 10 | 9/9 | 1744 | 5.736 | 6.346 | 6.783 | 7.582 | 0.000 |
| Classic | default | 25 | 10/10 | 1380 | 7.246 | 8.025 | 8.783 | 16.487 | 0.217 |
| Classic | default | 50 | 10/10 | 999 | 10.011 | 11.248 | 13.492 | 19.910 | 6.006 |
| Classic | default | 100 | 10/10 | 665 | 15.027 | 16.543 | 19.968 | 28.870 | 100.000 |
| Classic | default | 150 | 10/12 | 466 | 21.465 | 24.417 | 28.890 | 37.474 | 100.000 |
| Classic | stress | 10 | 8/8 | 1772 | 5.641 | 6.133 | 6.667 | 7.305 | 0.000 |
| Classic | stress | 25 | 22/22 | 1092 | 9.159 | 10.812 | 12.381 | 20.237 | 3.571 |
| Classic | stress | 50 | 40/40 | 736 | 13.577 | 15.556 | 18.322 | 21.663 | 99.592 |
| Classic | stress | 100 | 76/76 | 455 | 21.979 | 27.817 | 30.727 | 37.374 | 100.000 |
| Classic | stress | 150 | 109/114 | 317 | 31.564 | 34.401 | 41.440 | 50.036 | 100.000 |
| Native | idle | 10 | 9–10/9–10 | 3766 | 2.656 | 2.726 | 2.772 | 3.434 | 0.000 |
| Native | idle | 25 | 10/10 | 3064 | 3.264 | 3.431 | 3.502 | 3.589 | 0.000 |
| Native | idle | 50 | 10/10 | 2102 | 4.759 | 5.197 | 5.412 | 9.127 | 0.000 |
| Native | idle | 100 | 10/10 | 1340 | 7.462 | 7.820 | 8.150 | 9.714 | 0.000 |
| Native | idle | 150 | 10/13–36 | 973 | 10.276 | 10.966 | 11.792 | 14.910 | 3.597 |
| Native | default | 10 | 8/8 | 3081 | 3.246 | 3.387 | 3.647 | 5.520 | 0.000 |
| Native | default | 25 | 10/10 | 2326 | 4.299 | 4.636 | 4.939 | 6.528 | 0.000 |
| Native | default | 50 | 10/10 | 1617 | 6.183 | 6.653 | 7.649 | 9.004 | 0.000 |
| Native | default | 100 | 10/10 | 1170 | 8.545 | 9.136 | 9.630 | 11.131 | 0.085 |
| Native | default | 150 | 10/10–17 | 827 | 12.098 | 13.320 | 14.897 | 17.405 | 99.154 |
| Native | stress | 10 | 7–9/7–9 | 3224 | 3.102 | 3.322 | 3.699 | 6.292 | 0.000 |
| Native | stress | 25 | 24/24–26 | 2105 | 4.750 | 5.279 | 5.558 | 7.227 | 0.000 |
| Native | stress | 50 | 33–41/37–43 | 1362 | 7.343 | 9.639 | 11.888 | 14.317 | 2.423 |
| Native | stress | 100 | 61–71/63–73 | 1071 | 9.335 | 10.809 | 11.969 | 14.618 | 2.894 |
| Native | stress | 150 | 110–112/112–114 | 785 | 12.743 | 16.267 | 19.756 | 30.798 | 94.268 |

**Derived.** The default gate hides the load of mass combat. At 150 requested the
Classic snapshot shows ten player targets with the default limit and 109 with the
raised one. Even the control with combat decisions off exceeds 11.11 ms throughout
the last two Classic windows. The native control reaches 10.276 ms at 150. Look at
work done for all actors as well as work done for attackers. Different stacks,
camera displacement and unequal counts preclude an isolated x64 speedup estimate.

### Classic 0.1.4 with the player's Linux plugins

**Measured.** `combat-road-default-20261220-113347-player`, slot 1, same release
and commands, Linux Plugins.txt SHA-256
`8453df5cb5f561473f592941230f326dc64b4ad102239219fa227c53644079b9`.
Walkers active. This run also sampled main-thread user cycles with perf. Same
flat-only headset diagnostic. The later checkpoints show more than ten player
targets and up to 50 combatants. **Unverified.** Which settings, scripts or forced
targets explain the difference. Comparing the two load orders mixes different fights
and cannot measure the isolated cost of a particular mod.

| Build | Mode | Requested | PC/total | Frames | Mean | p95 | p99 | Worst | Over budget % |
|---|---|---:|---:|---:|---:|---:|---:|---:|---:|
| Player | default | 10 | 10/13 | 947 | 10.557 | 12.686 | 13.453 | 14.683 | 34.424 |
| Player | default | 25 | 24/26 | 695 | 14.388 | 16.474 | 18.122 | 26.265 | 100.000 |
| Player | default | 50 | 24/26 | 469 | 21.327 | 24.812 | 29.809 | 36.876 | 100.000 |
| Player | default | 100 | 30/50 | 324 | 30.972 | 35.389 | 41.843 | 47.015 | 100.000 |
| Player | default | 150 | 30/49 | 198 | 50.486 | 60.330 | 79.781 | 81.305 | 100.000 |

**Measured.** At 150, the detection lookup 0x00631C50..0x00631C7B accounts for
0.90% of weighted user cycles, the node-name lookup 0x0070AC00..0x0070AC52
for 1.76%. Two [light-list walks](shadow-light-list-remove.md#gold-road-combat-2026-12-20)
account for 9.92% together. They were nearly absent at 100. This changes the
priority for Classic and also makes a repeated measurement important.

### Main-thread work

**Measured.** The instrumented fork sampled user-space cycles at 999 Hz. Count only
the main thread (PID equals TID), weight by sample period, include unresolved samples
in the denominator and use the same ten seconds as the frames. These are self shares
of sampled cycles. They do not measure waiting time. The `ai` phase in Main.cpp:2534–2608
includes scripts, calendar, faders and process lists. The `anim` phase includes cell
animation, physics, effects and projectiles. Rendering includes presentation.

**Measured.** With 150 requested in stress, the native process-list phase averaged
9.115 ms, the animation group 0.220 ms and rendering 3.352 ms. With the default limit
these were 7.148, 0.240 and 4.656 ms. The camera and visible crowd differ in the
checkpoint pictures, including close-ups of the player. **Derived.** Treat these as
workload observations. Subtraction cannot isolate the cost of each extra attacker.

**Measured.** Of 9,976 main-thread samples in the last stress window, 6.16% of
weighted cycles were unresolved and 5.43% attributed to pthread_mutex_lock.
The same shares for 9,990 samples at the default limit were 7.52% and 5.67%.
See the sampled native functions below. Addresses are ELF symbol values in the probe,
before relocation. The Classic addresses identify candidates for a separate measurement.

| Function | Native | Classic | Idle % | Default % | Stress % |
|---|---|---|---:|---:|---:|
| HighProcess::GetDetectionState | 0x007AE700 | 0x00631C50 | 2.81 | 2.71 | 3.21 |
| NiNode::GetObjectByName | 0x009EF0D0 | 0x0070AC00 | 3.73 | 3.34 | 3.19 |
| NiAVObject::UpdateWorldData | 0x00A25BA0 | 0x0070C120 | 3.73 | 2.54 | 3.33 |
| NiNode::UpdateDownwardPass | 0x009EDE40 | 0x0070A0D0 | 2.10 | 2.70 | 2.52 |
| hkConvexVerticesShape::getSupportingVertex | 0x00C1C320 | 0x00916C00 | 3.16 | 2.01 | 3.60 |

**Read.** HighProcess::GetDetectionState (Classic 0x00631C50, native ELF 0x007AE700)
walks a linked list comparing actor identities. The back edges are at 0x00631C76
and 0x007AE72E. Both stop at a null item or after a match. See the fork's
HighProcess.cpp:504, insertion at 1180, removal at 527 and clear/reload at 4678–4705.
Classic HighProcess::InsertIntoDetectionList is at 0x00631BE0 and
HighProcess::RemoveDetectionActor at 0x00631C80.

### Detection lookup (2026-12-20)

**Measured.** Recounted the earlier main-thread perf recordings without the new lookup
probe. At 150 requested, these are percentages of weighted user cycles in the five
function bodies only. The last column sums the unrounded shares. Work in other callees,
including ray casts, is outside that sum. Small shares carry very few samples.

| Run | Samples | Lookup | Insert | DetectActor | RunDetection | GetDetectionLevelAgainstActor | Sum |
|---|---:|---:|---:|---:|---:|---:|---:|
| Classic player default 113347 | 9973 | 0.90 | 0.00 | 0.01 | 0.03 | 0.02 | 0.96 |
| Native idle 113104 | 9990 | 2.81 | 0.02 | 0.05 | 0.03 | 0.18 | 3.09 |
| Native default 112253 | 9990 | 2.71 | 0.02 | 0.07 | 0.05 | 0.15 | 2.99 |
| Native stress 112019 | 9976 | 3.21 | 0.02 | 0.07 | 0.03 | 0.13 | 3.46 |

**Read.** IP ranges in column order (hex start + size, exclusive end), from objdump
and native `nm -CS`. For ELF build ID `f5e420a34c61f02a3253792c00be5e78693f8443`
subtract the executable mapping start and add 0x42A000. Keep unsymbolized samples.

- Classic 631C50+2C, 631BE0+65, 640900+8CA, 6411E0+1674, 5F6540+BA6.
- Native 7AE700+34, 7AF760+AB, 7CBCD0+A80, 7AFEF0+1B64, 76BB40+E94.

**Measured.** Separate instrumented Gold Road runs, OBNG e850ef3 based on 97d415e,
fork bb00a7d. Classic used the player's Linux plugins and Walkers, slot 1 and the
0.1.4 INI with `[Probe] DetectionLookup=1`. Native used the official list. Same flat
protocol and exclusive runs as above. Classic reported only the headset metadata
failure on each run, native exited 0. In the table, append `-player` to Classic
run names. PC/total on Classic is from the later check picture. Native counts span
the ten-second window. The fights differ. Use these numbers to locate repeated work
within a run. The counters add a second walk and never return a predicted result.

**Measured.** The first two runs used the initial counter on 97d415e. The last four
also tested the three-entry prediction. SHA-256 prefixes for the first and second
builds respectively are Classic `5ee45576f8cead7a`, `65c5733bc128dbcb` (INI
`2e01cdfdc25cc34e`) and native `5e3f4f9ce4ddb18e`, `5fc2eab3a48a4caa`.

**Measured.** At 150 requested, aggregate complete, contiguous, roughly one-second
intervals wholly inside seconds 5–15. Steps start at the Classic update hook
0x0040F270 or the fork's ProfMark(0). Comparisons count non-null states checked for
actor equality. Max is the deepest search. Reusable counts comparisons on a correct
three-entry prediction, including misses. No search was actually skipped.

| Run | PC/total | Steps | Calls | Misses | Comparisons | Max | Correct predictions | Reusable | Share |
|---|---|---:|---:|---:|---:|---:|---:|---:|---:|
| Classic default 120906 | 41/111 | 272 | 338146 | 82386 | 49702975 | 233 | – | – | – |
| Native default 121218 | 10/10 | 945 | 1102282 | 303409 | 134406862 | 175 | – | – | – |
| Classic default 121504 | 45/161 | 210 | 255297 | 68026 | 39902017 | 238 | 124619 | 22474428 | 56.32% |
| Native default 121815 | 10/10–25 | 766 | 917707 | 254467 | 107063901 | 167 | 503808 | 63872376 | 59.66% |
| Classic stress 122423 | 99/109 | 152 | 202446 | 59237 | 30764105 | 243 | 100541 | 17281467 | 56.17% |
| Native stress 122139 | 120–128/123–129 | 598 | 712946 | 206954 | 83402266 | 170 | 410931 | 53180211 | 63.76% |

**Measured.** At 10, 25, 50, 100 and 150 requested in stress, comparisons per step
rose from 14851 through 26124, 51621 and 126043 to 202395 on Classic, and from 376
through 1632, 9992 and 54355 to 139469 on native. In all six captures the independent
walk always agreed with the original and the logged skipped count stayed zero.
Across the four complete prediction logs, 7,087,105 predictions matched the original
state address or null and zero differed. Equality says nothing about object lifetime.

**Read and measured.** The [call sequence](actor-frame-map.md#detection-list-on-a-high-process-2026-12-20)
often looks up the target, then the observer, then the target again. The observer
lookup missed 2,296,384 times in as many calls across the five windows of all six
runs. At 150 in stress the four busiest return sites were as follows. Native PCs
are ELF offsets in the second detection probe, where GetDetectionState is 0x007AE8C0.

| Caller and key | Classic return | Native return | Classic calls / comparisons | Native calls / comparisons |
|---|---|---|---:|---:|
| DetectActor, observer | 0x006409C7 | 0x007CC04C | 50825 / 11029800 | 205400 / 34907442 |
| GetDetectionLevelAgainstActor, target | 0x005F658F | 0x0076BD56 | 71460 / 10228040 | 257689 / 27003370 |
| InsertIntoDetectionList, target | 0x00631BF4 | 0x007AFA12 | 52108 / 6620602 | 205651 / 18416074 |
| RunDetection, distant actor | 0x0064279E | 0x007B1A55 | 26565 / 2722638 | 41678 / 2722194 |

**Measured.** A separate 16384-slot table remembers the last result for each
process/target pair until collision. At 150 in Classic stress, nine results changed
within a step, eight on return to 0x006285BF (sight) and one to 0x006285DF (level).
The small model forgets its three most recent distinct keys on a change of observer,
first state address or simulation step. Neither model dereferences saved results.

**Derived next test, class A** (followed by the [cache checks](#detection-cache-and-combat-bottlenecks-2026-12-20) below).
Reject unconditional per-step reuse. Start with the
two repeat sites, DetectActor's observer miss and InsertIntoDetectionList's target.
Preserve the first match, current sight and level, and the original writes. Scope
reuse to one observer's pass. In the fork guard entries with a list revision.
Check HighProcess.cpp:426,520–528,1180,1660,1969–1997,4678–4705,7795–7804 for creation,
removal, head insertion, copy, remapping, load and teardown. In Classic, use the
original on any path where lifetime or intervening calls cannot be accounted for,
including external edits. An interior removal leaves the head unchanged, as the unit
test demonstrates. Check stale misses, duplicate targets, process replacement and
address reuse before comparing a guarded version against the live original.

**Unverified.** Real frame savings, mod coverage and safety of returning any cached
state. Compare mean, p99 and worst frame on the same load with the counter disabled
before enabling anything for players. Measure lock callers separately before moving
work off the main thread.

To repeat, stage the test DLL and INI in `artifacts/combat/detection/`. Run separately
and validate the flat verdict as above. Repeat with `default`. The report takes
the folder containing OBVR.log or Harness.log.

```sh
python3 -B tools/viblivion/combat_probe.py --detection
COMBAT_PLUGIN_DIR="$PWD/artifacts/combat/detection" tools/viblivion/combat-run.sh classic-player stress
VIBLIVION_EXE="$PWD/artifacts/combat/OblivionDetection" tools/viblivion/combat-run.sh native stress
python3 -B tools/viblivion/combat_detection.py "$run_folder" stress
```

### Detection cache and combat bottlenecks (2026-12-20)

**Measured.** OBNG 50719be on the [Gold Road protocol](#procedure), stress setting
200. Runs below use the prefix `combat-road-stress-20261220-`. Classic used the
player load order in slot 1 except for 132545. All Classic scripts finished with
the same flat-only headset metadata failure described above. Native used the
official list on bb00a7d. The runs were exclusive, flat and silent. Counts at
150 requested are player targets / total combatants. Classic shows the later
debug snapshot, native the range during the timed window. Each fight evolved
independently. No VR or isolated mod cost follows from these runs.

#### Cache check and frame times

**Read.** Class A. [Three identities](../src/engine/world/DetectionCache.h) per
observer pass, including misses. Sight and level remain live. A different list or
first state clears the entries. Re-entry drops the outer pass. The [Classic
adapter](../plugin/src/DetectionCache.cpp) restricts reuse to the
[checked sites](actor-frame-map.md#detection-list-on-a-high-process-2026-12-20),
falls back on unknown calls and installs the lookup last. A conflicting hook on
a required entry prevents routing. The native adapter invalidates on edits in
HighProcess.cpp:519,1178,1648,1962,4600,7782 and permits reuse for the current
owner within the pass. Direct edits inside a list by third-party DLLs remain
**unverified**. Neither installed game nor the fork checkout changed.

**Measured.** Through the last periodic log in compare mode, Classic 130059-player
(145/151) checked 1,496,287 hits in 2,370,588 eligible queries. Native 125743
(107–115/108–117) checked 2,088,395 in 3,846,302. Zero differences in 3,584,682
comparisons with the original address or null. Compare mode always returned the
original. In route mode the logs counted 1,206,954 of 1,976,832 queries served
from cache on Classic and 2,063,911 of 3,757,049 on native across the runs.

**Measured.** Frame times in ms for seconds [5,15) after the last wave, with
999 Hz main-thread profiling. Same build within each pair, mode 0 or 1.

| Engine | Run | Cache | PC/total | Frames | Mean | p99 | Worst |
|---|---|---|---|---:|---:|---:|---:|
| Classic | 130959-player | off | 100/100 | 199 | 50.168 | 85.150 | 116.510 |
| Classic | 131315-player | on | 97/100 | 205 | 48.769 | 72.014 | 119.824 |
| Native | 130411 | off | 109–126/118–130 | 620 | 16.150 | 20.945 | 22.669 |
| Native | 130652 | on | 112–115/112–115 | 598 | 16.724 | 19.372 | 21.814 |

**Measured.** Weighted user cycles in the original Classic 0x00631C50 bucket
fell from 0.77% to 0.54%, excluding the DLL detour. The native GetDetectionState
symbol including inline cache work went from 2.50% to 2.37%. **Derived.** Small
shares, changing combatants and opposing mean/worst movements leave the frame
benefit unresolved. Keep both switches off by default.

#### Classic step timings

**Measured.** Separate runs with the cache off. Timers include callees and add
overhead, especially in the inner loops. Do not sum overlapping times. In
132208-player (89/89), Main::OnIdle (0x0040D800) averaged 10.002 ms at 10
requested and 40.690 ms at 150. Means in ms per step in the standard window
and an exploratory window [+21,+24) after the last wave follow. The debug
picture preceded this late window.

| Run | Window | Steps | Step | Swap | Process lists | Skeleton | RunDetection | GetActorsOnTeam |
|---|---|---:|---:|---:|---:|---:|---:|---:|
| 132208-player | 10 requested | 992 | 10.002 | 6.125 | 2.341 | 0.662 | 0.163 | 0.001 |
| 132208-player | 150 requested | 245 | 40.690 | 18.008 | 18.037 | 6.183 | 1.388 | 0.100 |
| 132208-player | late | 33 | 86.958 | 21.220 | 60.343 | 6.480 | 16.678 | 21.471 |
| 132545 | 150 requested | 322 | 30.97 | 13.73 | 14.30 | 5.40 | 1.31 | 0.10 |
| 132545 | late | 72 | 41.15 | 18.37 | 18.96 | 6.56 | 1.36 | 0.41 |

**Measured.** 132208-player spent 17.910 ms in UpdateHighList at 150 during the
standard window. UpdatePeriodicItems averaged 0.264 ms then and 31.491 ms late.
The late window contained 2,905,707 CheckAddAlly calls. In the **158.668 ms**
step at +23.65 s, ProcessLists took 127.994 ms and Main::Swap 25.376 ms.
These inclusive totals cover all calls in that step, including nested work.

| Function | Calls | ms |
|---|---:|---:|
| RunDetection 0x006411E0 | 5 | 68.745 |
| DetectActor 0x00640900 | 622 | 68.119 |
| GetDetectionLevelAgainstActor 0x005F6540 | 765 | 1.062 |
| UpdatePeriodicItems 0x00624030 | 151 | 61.980 |
| GetActorsOnTeam 0x0067C880 | 22 | 47.166 |
| CheckAddAlly 0x00614F80 | 126609 | 9.924 |
| IsEventinSpectatorList 0x0067CF50 | 179 | 21.311 |
| IsEventStillActive 0x0067CC60 | 14678 | 18.096 |

**Measured.** 131743-player (92/96, fewer inner timers) averaged 40.51 ms in
246 standard steps and 82.05 ms in 36 late steps. The worst late step took
154.443 ms, including 82.193 in RunDetection and 24.239 in GetActorsOnTeam.
In 132545 (official list, Walkers features off, other DLLs still present, 79/79)
the worst late step took 55.780 ms with 7,263 ally checks. **Derived.** The
steady cost includes drawing and skeleton updates. During the spikes, investigate
the [event and ally loops](actor-frame-map.md#periodic-ally-checks-2026-12-20)
and work triggered inside DetectActor beyond the level calculation. Count unique
controller/event/candidate combinations before indexing membership. Neither the
number of duplicates nor a particular mod as the cause is established.

#### Native step timings and lock callers

**Measured.** In 130411 the broad AI phase including scripts and calendar grew
from 1.054 to 9.839 ms per frame and rendering from 1.852 to 5.621. In the
separate main-thread timer build 133410 (99–103/102–108), AI averaged 11.172 ms
and rendering 5.669 over the full last window. Complete one-second intervals
within each window gave these inclusive means in ms per step.

| Function | 10 requested, 2494 steps | 150 requested, 509 steps |
|---|---:|---:|
| UpdateProcessLists | 0.715 | 10.379 |
| UpdateHighList | 0.638 | 10.245 |
| Animation::UpdateSceneGraphNoController | 0.286 | 3.589 |
| RunDetection | 0.008 | 1.168 |
| CombatController::Update | 0.014 | 0.469 |
| TES::RunScripts | 0.128 | 0.198 |

**Measured.** At 150, UpdatePeriodicItems and GetActorsOnTeam averaged 0.172 and
0.035 ms. Main-thread EnterCriticalSection calls per step grew from 9,906 to
51,138. Of those at 150, 34,935 (68.31%) returned to ELF offset 0xA21749 in
this build, 5,521 to 0x63489D (allocation) and 3,087 to 0x9F3741 (GetExtraData).
**Read.** The first caller is NiFastCriticalSection::Lock inlined into
NiTimeController::ComputeScaledTime (NiTimeController.cpp:159, shared memo,
Win32Posix.cpp:839). **Unverified.** Time waiting for other threads. The call
count alone cannot show contention. The earlier stack runs were unsuitable.
132852 had no capture and 132933 lacked callers on 223 of 231 lock samples.

**Measured.** In 130411, pthread_mutex_lock held 4.80% of sampled self cycles,
NiBound::Merge 3.18%, NiMatrix3::operator* 2.95%, Havok supporting vertex 2.60%,
NiAVObject::UpdateWorldData 2.57% and NiNode::GetObjectByName 2.40%. In
130959-player the approximate Classic buckets included GetActorValue 0x00643340
at 2.56%, Merge 0x0072A6B0 at 2.39%, CheckAddAlly 0x00614F80 at 2.23% and the
two name searches 0x0070AC00 and 0x007073F0 at 1.72% each. Unresolved samples
accounted for 7.51% native and 30.42% Classic. **Derived.** Profile transforms,
bounds and node lookups in both. On native, compare a thread-local time memo
with the shared one first (Classic reference [ScaledTime.cpp](../plugin/src/ScaledTime.cpp),
0x007155A0). Keep actor decisions and event writes on the main thread.

#### Repeating the checks

**Read.** Classic DLL SHA-256 prefix `bac09c3b10e98337`. Stage it with the release
INI and `[Route] DetectionCache=N` under `artifacts/combat/cache-N`. Disable
`[Probe] DetectionLookup`, which takes priority. Native reads `[General] iDetectionCache`.
Use 0 for original, 1 for reuse and 2 for comparison. The native build options
produce OblivionCacheProbe (`15dd0229a8626c15`), OblivionBreakdown
(`0a06decd2c64c78a`, timers only) and OblivionCache (`154c5db61516b31b`,
standalone, build checked only). Validate each flat run as above before continuing.

```sh
python3 -B tools/viblivion/combat_probe.py --cache
python3 -B tools/viblivion/combat_probe.py --breakdown
python3 -B tools/viblivion/combat_probe.py --game-cache
N=0
COMBAT_PLUGIN_DIR="$PWD/artifacts/combat/cache-$N" tools/viblivion/combat-run.sh classic-player stress
DETECTION_CACHE=$N PERF=1 VIBLIVION_EXE="$PWD/artifacts/combat/OblivionCacheProbe" tools/viblivion/combat-run.sh native stress
VIBLIVION_EXE="$PWD/artifacts/combat/OblivionBreakdown" tools/viblivion/combat-run.sh native stress
python3 -B tools/viblivion/combat_report.py "$run_folder" stress
python3 -B tools/viblivion/combat_cost.py "$perf_folder" stress
python3 -B tools/viblivion/combat_breakdown.py "$timed_folder"
```

For 132208-player and 132545 use mode 0 with `[Log]` SummaryEverySeconds=2 and
SummaryTimer=1. In `[Timed]` set SpikeName=step, SpikeMs=1, SpikeLines=1000,
SpikeLeastPercent=0 and add the entries produced by this command.

```sh
python3 tools/re/timed-spec.py "$exe" \
    0040D800=step 0040D4D0=swap 00678510=process 00677EC0=high 006245B0=combat \
    00624030=periodic 006411E0=detect 0067C880=team 00440400=anim 00471F20=skeleton \
    00640900=pair 00614F80=ally 005F6540=level 0067CF50=events 0067CC60=active
```

### Overlapping combat events and animation locks (2026-12-20)

**Measured.** OBNG 9e3fb31, native fork bb00a7d. Same [Gold Road stress
protocol](#procedure), 200 player-target limit, flat 2560×1440, sound off,
exclusive, no SteamVR, full settings for timings. Names below omit
`combat-road-stress-20261220-`. These are separate fights. Classic uses the
player load order and slot 1, native the official list. Neither installed game
nor the fork checkout changed. Run 132208-player recorded 126,609 checks in one
step without identity information. The new capture tests how that can happen.
The exact split for that earlier step is **unverified**.

#### Classic ally queries

**Measured.** 140839-player, DLL SHA-256 prefix `1266d418a715299e`, INI
`8b1a5db510f0309c`. Completed with only the known flat headset metadata failure.
The debug picture at the last checkpoint shows 100 player targets and 103
combatants. Combat event membership can include additional actors. No unknown
caller, lost key or off-thread call was logged. The [observer](../plugin/src/AllyProbe.cpp)
starts a new set after each periodic GetActorsOnTeam return (0x00624328).
It counts CheckAddAlly returns at 0x00624343 by actor identity in that collection.
The game always executes the original. A snapshot of active records is taken
before the first periodic collection of the step. It describes the lists at
that instant only. Identities from a previous step never count as hits.

**Measured.** Complete one-second intervals wholly in [5,15) after each wave.
The peak is the busiest individual step in those intervals. Additions count
successful checks across collections. The same candidate can legitimately be
added by several controllers.

| Requested | Steps | Collections | Checks | Repeats | Added | Peak checks |
|---:|---:|---:|---:|---:|---:|---:|
| 10 | 1011 | 187 | 18269 | 16335 | 1934 | 520 |
| 25 | 738 | 314 | 5605 | 3217 | 2388 | 117 |
| 50 | 480 | 333 | 7664 | 144 | 7520 | 100 |
| 100 | 359 | 849 | 40675 | 2097 | 38578 | 592 |
| 150 | 114 | 1697 | 5923016 | 5725137 | 197879 | 226378 |

**Measured.** In the step ending +14.729 s, 34 collections produced 226,378
checks, 221,831 repeats (97.99%) and 4,547 additions. One list alone supplied
8,093 checks. All 63 events at the snapshot were combat events. 8,470 member
records referred to 166 distinct actors. One actor belonged to 62 events.
No actor appeared twice inside a single event in that snapshot. At +5.909 s
the corresponding snapshot already had 63 events and 166 actors but only
4,282 memberships. At +23.861 s, outside the standard window and after debug
text was switched off, 202,259 of 205,760 checks were repeats. Exclude the
+18.475 s peak of 254,844 during debug display from normal play comparisons.

**Measured.** Across all logged intervals, including setup, debug and teardown,
zero of 32,868,802 repeated checks returned true. There were 863,784 additions
in 33,732,586 checks. The first member call of a new event came from EnterCombat
150 times and RunDetection four times. The existing-target-event loop made
48,492 AddActorToEvent calls. 13,056 changed the list head's member. In the
last standard window alone the loop made 19,652 calls with 4,256 such changes
and no new events. Head changes are an insertion indicator, not a history of
all deletions. The diagnostic has its own cost. The frame mean and maximum
for the full ten-second window were 77.394 and 285.587 ms.

**Derived.** The [event and team loops](actor-frame-map.md#periodic-ally-checks-2026-12-20)
explain the amplification. Joining combat can add an actor to many existing
events. Each controller rebuilds its allies from all relevant memberships.
The temporary list can contain one actor many times. The final linear search
only rejects the extras after team tests and list construction have run.
Neither a specific mod nor a fixed number of actors alone explains these data.

**Derived next steps, class A candidates.**

1. Keep the candidate order seen by the consumer. Use a bounded set local to
   one controller refresh, recording successful additions. Skip a later check only when the
   actor demonstrably remains a member. Fall back to the original on overflow, re-entry, a list
   change or an unknown caller. Compare the ordered allies, count, ranged
   strategy and area-spell flags against the original before routing. This
   addresses the last search, which took 9.924 ms in the older 158.668 ms step.
2. Target the larger upstream cost (47.166 ms in GetActorsOnTeam in that step).
   In the periodic caller only, model a compact list with one slot per actor.
   A later qualifying record moves that actor to the front, matching the first
   occurrence in the engine's reversed output. Preserve every event's team
   write. Measure repeated disposition and aggression decisions separately
   before sharing their results. Other callers consume the full list.
3. Keep distinct combat events and the active-event cleanup. Merging events
   or skipping updates can change sides, command relationships or removals.
   The observed duplicate percentage is a count, not a frame-time prediction.
   No gameplay shortcut was enabled.

#### Native animation time

**Read.** NiTimeController.cpp:110–259 in bb00a7d updates each controller
before taking the lock. Only the last result and its four lookup keys are
shared. Win32Posix.cpp:839–851 locks and unlocks a pthread mutex. The
[experiment](../tools/viblivion/combat_probe.py) changes only the memoized tail
in a local build. Its comparison mode executes both tails after a single state
update, compares float bits and always returns the shared result. The original
key omits playback direction. Preserve this behavior during comparison.
**Unverified.** Thread interleavings with different playback directions or
rounding modes could produce a different hit sequence.

**Measured.** 140601, comparison build `344f1a9857193c1d`. Zero differences
in 197,020,454 main-thread calls and 40 calls outside the identified main
thread, all 40 in a startup interval. In the last window (97–99/100–105)
327 steps in complete intervals averaged 34,916 lock pairs each, 88.77% memo
hits. All observed calls in all five combat windows ran on the main thread.
The probe samples about one call in 64. In 179,028 samples, mean entry and
exit were 22.89 and 23.12 ns including the clock. Back-to-back clock reads
averaged 19.21 ns. Four entries took at least 1 µs, maximum 3.236 µs.
**Derived.** Subtracting the clock twice gives a rough 0.265 ms per step for
the pair across calls. Preemption and timer bias are possible. There is no
evidence of routine contention here.

**Measured.** Two further runs switched between the shared and local memo in
balanced groups of four consecutive main-thread steps. 141150 used shared,
local, local, shared (ABBA). 141506 reversed the order (BAAB). Timings span
successive ProfMark(0) calls, including any waits. Only groups fully inside
[5,15) count. The other threads retain the original. No per-call timers or
shadow comparisons in these two builds. The table gives mean and maximum
ms per step for each arm.

| Run | Requested | Steps per arm | Shared mean | Local mean | Shared worst | Local worst | Groups faster locally |
|---|---:|---:|---:|---:|---:|---:|---:|
| 141150 | 10 | 1608 | 3.1191 | 3.0896 | 4.831 | 5.845 | 621/804 |
| 141150 | 25 | 1344 | 3.7421 | 3.6890 | 6.237 | 6.275 | 492/672 |
| 141150 | 50 | 846 | 5.9399 | 5.8424 | 10.685 | 10.152 | 293/423 |
| 141150 | 100 | 482 | 10.4556 | 10.2224 | 16.138 | 16.082 | 179/241 |
| 141150 | 150 | 306 | 16.3559 | 16.0716 | 23.721 | 26.141 | 106/153 |
| 141506 | 10 | 1610 | 3.1150 | 3.0861 | 6.057 | 5.134 | 638/805 |
| 141506 | 25 | 1044 | 4.8023 | 4.7441 | 7.013 | 7.048 | 331/522 |
| 141506 | 50 | 626 | 7.9822 | 7.9211 | 18.014 | 16.570 | 178/313 |
| 141506 | 100 | 466 | 10.7711 | 10.6279 | 16.448 | 20.492 | 161/233 |
| 141506 | 150 | 292 | 17.2459 | 16.8468 | 32.991 | 28.251 | 103/146 |

**Measured.** Last windows had 111–117/114–119 and 105–110/109–113
player targets/total. As a sensitivity check, discard the first group in each
batch to exclude logging overhead. Means were 16.3620 and 16.0766 (288 each)
and 17.2433 and 16.8382 (272 each), with the same maxima. Measured build
SHA-256 prefixes were `722e44907c38012a` (ABBA) and `36b317f09ef40322` (BAAB).
After adding reverse order, the comparison and ABBA builds were
`cd5550ab6a24e0d9` and `cd0f75f5cc9f0728`. Disassembly of ComputeScaledTime
matched the respective measured build. BAAB rebuilt byte for byte.

**Derived.** The local memo lowered mean step time at 150 by 0.2843 and
0.3991 ms. The two worst-step comparisons disagree in direction. Adjacent steps
share a fight but perform different work. This supports a modest average gain,
with no demonstrated cure for long frames. Keep the experiment in the test
builds. Verify cross-thread behavior before using it with parallel animation.

#### Repeating the census and animation experiments

Use the stress runner and validation checks above. Stage the DLL and release
INI with `[Probe] CombatAllies=1` under `artifacts/combat/allies` for Classic.
Keep the cache and overlapping `[Timed]` entries off. The census is disabled
when the key is absent. Native builds require the pinned local checkout and
its matching build. Run one at a time and inspect the logs after each run.

```sh
COMBAT_PLUGIN_DIR="$PWD/artifacts/combat/allies" tools/viblivion/combat-run.sh classic-player stress
python3 -B tools/viblivion/combat_allies.py "$classic_slot_folder"
python3 -B tools/viblivion/combat_probe.py --animation check
python3 -B tools/viblivion/combat_probe.py --animation alternate
python3 -B tools/viblivion/combat_probe.py --animation reverse
VIBLIVION_EXE="$PWD/artifacts/combat/OblivionAnimationCheck" tools/viblivion/combat-run.sh native stress
VIBLIVION_EXE="$PWD/artifacts/combat/OblivionAnimationAB" tools/viblivion/combat-run.sh native stress
VIBLIVION_EXE="$PWD/artifacts/combat/OblivionAnimationBA" tools/viblivion/combat-run.sh native stress
python3 -B tools/viblivion/combat_animation.py "$native_run_folder"
```

### Periodic combat allies on Classic and x64 (2026-12-20)

**Read.** OBNG bb3776a, reporting tools e20a63c, Viblivion bb00a7d.
Class A, restricted to the periodic refresh. [Original call sequence](actor-frame-map.md#periodic-ally-checks-2026-12-20).
[Shared collector](../src/engine/world/PeriodicAllies.h),
[Classic call adapter](../plugin/src/PeriodicAllies.cpp) and
[native adapter](../tools/viblivion/NativeAllies.h). The game still clears and
populates its own current allies, updates area and ranged flags and owns the
returned nodes. Other callers of GetActorsOnTeam are untouched.

- One refresh of one attacker owns the table. The decision is keyed by actor
  and whether the attacker belongs to the event. In shared events the side
  filter runs for each record before consulting the table. Outside the event,
  direct command relationships can qualify even at a lower process level.
- Record each qualifying member in visit order, including each team assignment.
  Only the last qualifying member per actor is prepended to the result. In
  the list read by CheckAddAlly this is the first occurrence. Deferred writes
  preserve all eligible members' team fields, including those omitted from the
  temporary list. Nothing merges events or changes their lifetimes.
- Use the original on fewer than two events, re-entry, missing keys, table
  exhaustion (1,024 actor keys), or more than 32,768 hits. No team field has
  changed when the route falls back. Classic checks the caller and consumer
  bytes and yields to CombatAllies. No deployment.

**Unverified.** Plugins can override a virtual getter with side effects or
change dispositions within one synchronous query. The shared decision assumes
query inputs stay stable during that call. Such overrides, Windows/GOG and VR remain untested.

**Read.** Check mode compares the full sequence of qualifying member
identities in reverse order and their assigned
teams before returning the original list. The [previous census](#overlapping-combat-events-and-animation-locks-2026-12-20)
checked ignored repeats. The C++ tests compare the surviving member and
all writes on 46,656 generated sequences against a first-occurrence oracle.

**Measured.** Exclusive Gold Road flat Linux stress runs,
without sound or SteamVR. Same protocol as [above](#procedure), Classic player
plugins in a slot, native official list. Run names omit
`combat-road-stress-20261220-`. Classic's harness reported FAIL solely on
stand-in headset metadata with stereo disabled. The script finished, console
commands matched and all reported Classic timing windows passed playable mark
and screenshot checks. Native counts use the frame log. No VR performance conclusions.

#### Validation and timings

**Measured.** Classic DLL SHA-256 prefix `cd66139ffbe1bfcd`. Run 142951-player
compared 6,665 of 9,057 calls with zero mismatches (144,837 qualifying records,
119,487 after compaction). The later picture showed 149 targeting the player
out of 158 in combat. Native overlap build `dcb967a11c1b6e5a` in 143926 matched
on all 5,194 calls (11,603,488 records, 274,880 after compaction).
**Unverified.** Neither check independently compared the final controller's
area or ranged flags. The game computed them with its original consumer.

**Measured.** 143323 (normal registry) and 144629 (overlap) with the
Vulkan worker enabled and 145401 (overlap) with the worker disabled
reported VK_ERROR_DEVICE_LOST and driver Xid 31. Discarded all three.
All 1,431 logged calls in 143323 had used the original.
144629 returned status 0 despite the error. The updated runner rejected
145401 despite a normal exit. **Unverified.** Cause of device loss.

**Read.** A and B alternate within one fight. A calls the original. B attempts
compaction and otherwise calls the original. Retain complete groups of four
consecutive steps within [5,15) seconds of each wave. At least 90% of this
window must be covered. Step time includes the rest of the game. The timed
collection alone excludes CheckAddAlly and freeing the list. Times are in
ms per step unless marked µs per call. Call counts include bypasses.
In all paired columns the original is first.

**Measured.** Classic 143553-player ABBA started with another Gamescope session active.
The last picture showed 98/100. Omit the 25-actor wave because
the check picture lacks combat counts. Treat this run as secondary. Classic
144246-player BAAB had no such warning. Later pictures showed 10/14,
23/35, 47/47, 100/100 and 100/101 targeting the player / in combat. Combat loads
differ even in adjacent steps. Compare within each row only.

| Run | Requested | Steps each | Mean | p99 | Worst | Collection µs/call | Calls | Faster groups |
|---|---:|---:|---|---|---|---|---|---|
| 143553-player | 10 | 430 | 11.6919 → 11.4750 | 22.500 → 23.493 | 26.449 → 27.296 | 3.12 → 2.69 | 50 → 62 | 133/215 |
| 143553-player | 50 | 170 | 29.1894 → 29.1700 | 49.197 → 45.678 | 49.356 → 46.154 | 0.95 → 0.88 | 209 → 205 | 41/85 |
| 143553-player | 100 | 96 | 51.6661 → 51.1750 | 77.055 → 80.377 | 77.055 → 80.377 | 10.55 → 10.07 | 444 → 378 | 27/48 |
| 143553-player | 150 | 70 | 71.6442 → 67.4884 | 154.555 → 110.883 | 154.555 → 110.883 | 135.36 → 46.03 | 1245 → 890 | 24/35 |
| 144246-player | 10 | 566 | 9.0564 → 8.5535 | 11.871 → 11.210 | 13.967 → 14.799 | 1.72 → 1.76 | 58 → 58 | 248/283 |
| 144246-player | 25 | 374 | 13.5987 → 12.9100 | 21.872 → 20.149 | 28.221 → 25.797 | 4.59 → 3.14 | 194 → 222 | 145/187 |
| 144246-player | 50 | 266 | 18.6632 → 18.7259 | 28.106 → 29.669 | 30.646 → 34.847 | 0.81 → 1.15 | 193 → 213 | 64/133 |
| 144246-player | 100 | 150 | 32.9351 → 32.7731 | 41.783 → 42.371 | 42.700 → 48.563 | 1.68 → 2.15 | 457 → 452 | 40/75 |
| 144246-player | 150 | 102 | 49.1764 → 48.5755 | 63.927 → 60.421 | 73.034 → 64.653 | 112.67 → 24.39 | 864 → 833 | 30/51 |

**Measured.** At 150 requested, 143553-player compacted 336,527 qualifying
records to 55,603. In 144246-player 378,064 became 25,098. Collection time
per step fell from 2.4075 to 0.5853 ms and from 0.9544 to 0.1991 ms.
Discarding the entire group containing the slowest step in each run, the
mean step differences were 3.5920 and 0.4441 ms. The latter run's first
25 groups averaged a 0.9831 ms regression and its last 26 a 2.1241 ms gain.
Only 0.067 ms of its worst original step went into collecting allies.

**Derived.** The optimized query is cheaper under heavy duplication. The
whole-step improvement is variable. A shorter maximum alone does not establish
a fix for stalls. Even the smaller waves can show differences larger than
all time spent collecting allies. No stable FPS uplift follows from this test.

#### Late Classic spikes

**Measured.** The earlier [126,609 checks](#classic-step-timings) were in
[+21,+24) s after the last wave. Inspect this separately with `--late`.
Use only complete groups even when they cover less than 90% of these three
seconds. Exclude the earlier debug display. This is a small exploratory sample.

| Run | Seconds covered | Steps each | Mean | Worst | Collection ms/step | Calls | Faster groups |
|---|---:|---:|---|---|---|---|---|
| 143553-player | 2.293 | 8 | 156.3067 → 130.3305 | 193.794 → 174.873 | 28.2060 → 3.8857 | 143 → 184 | 4/4 |
| 144246-player | 2.829 | 14 | 104.5777 → 97.4932 | 292.351 → 247.424 | 22.0326 → 2.9155 | 325 → 530 | 4/7 |

**Measured.** On compact steps, 857,973 qualifying records yielded 23,839
candidates in the first run, 1,217,734 yielded 28,366 in the second.
On the step with the most qualifying records in each compact arm, 246,440
yielded 6,397 candidates across 48 collections and 202,363 yielded 4,562
across 33. These counts come from the same input on each optimized step.
They describe work prevented in that step. The earlier 126,609-check step
was a different fight.

#### Native Linux x64

**Read.** The synthetic probe builds a temporary event registry for each
collection. With 1–31 active events each appears floor(63 / count) times,
adjacent, in the same relative order. Both arms pay for that setup outside
the collection timer. Only this test binary repeats references. It models
extreme duplication, without creating new combat events in the game.

**Measured.** The live timing run used ABBA with `[Display] iRHIWorkerThreads=0`
in the test copy. The log confirmed inline commands. Do not compare its
absolute times to earlier runs with the Vulkan worker. SHA-256 prefixes
`3e13198668fd3dd4` for the live probe and `dcb967a11c1b6e5a` for the overlap probe.
The separate game build `c1821e570a3b2a1e` compiled without the harness edits.
**Unverified.** No run of that uninstrumented executable.

| Run | Requested | Steps each | Mean | p99 | Worst | Collection µs/call | Calls | Faster groups |
|---|---:|---:|---|---|---|---|---|---|
| 145125 live | 10 | 762 | 6.5567 → 6.5500 | 12.812 → 11.907 | 15.598 → 12.730 | 2.62 → 2.70 | 26 → 30 | 200/381 |
| 145125 live | 25 | 594 | 8.4292 → 8.3603 | 16.970 → 16.041 | 20.707 → 17.592 | 6.84 → 9.08 | 101 → 95 | 151/297 |
| 145125 live | 50 | 398 | 12.4572 → 12.5516 | 25.434 → 23.371 | 27.215 → 28.708 | 11.58 → 11.85 | 159 → 150 | 88/199 |
| 145125 live | 100 | 296 | 16.7002 → 16.7032 | 27.280 → 28.169 | 29.552 → 30.232 | 16.32 → 16.59 | 256 → 271 | 79/148 |
| 145125 live | 150 | 238 | 20.9209 → 20.8656 | 35.968 → 32.114 | 36.621 → 37.991 | 20.55 → 20.91 | 326 → 371 | 71/119 |

**Measured.** 145125 had 83–91 targeting the player out of 83–92 in combat
in the last window. On 59 of 371 B calls the route built the list, retaining
all 5,204 records. All other B calls used the original. The collection averaged
0.0281 → 0.0326 ms per step. No qualifying repetition was removed in any
standard window. The full last window averaged 11.609 ms in the AI phase
and 8.078 ms in rendering, both arms together.

**Derived.** No demonstrated improvement for native live combat. Keep this
route opt-in on native. The synthetic shadow established matching results
under repeated membership. Neither synthetic timing run was valid. No speed
claim for such a native fight. Investigate the renderer faults separately.
For the next regular combat measurement, separate skeleton transforms and
bounds from the [time memo](#native-animation-time). On Classic, measure the
remaining detection and active event work during the late spikes.

#### Repeating the periodic ally runs

**Read.** Use a copy of the player INI and matching DLL in a test directory.
Classic reads `[Route] PeriodicAllies`, native reads `[General] iPeriodicAllies`.
Missing or 0 selects the original. Mode 1 compacts lists with no trace. The
Classic player preset sets 1. The native game build only recognizes 1 and
defaults to 0. Comparison (2), ABBA (3) and BAAB (4) are diagnostic modes.
Build the fork at the pinned revision before building the variants below.
They are local executables built by substituting checked translation units
in the existing native link. The sibling checkout stays unchanged.

```sh
tools/build-plugin.sh --no-deploy
# Put OBNG.dll and OBNG.ini with the selected mode in "$stage".
COMBAT_PLUGIN_DIR="$stage" tools/viblivion/combat-run.sh classic-player stress
python3 -B tools/viblivion/combat_probe.py --game-allies
python3 -B tools/viblivion/combat_probe.py --allies
python3 -B tools/viblivion/combat_probe.py --allies-overlap
COMBAT_RHI_WORKERS=0 PERIODIC_ALLIES=3 VIBLIVION_EXE="$PWD/artifacts/combat/OblivionAlliesProbe" tools/viblivion/combat-run.sh native stress
# 143926 used OblivionAlliesOverlap in mode 2 without the RHI override.
# Synthetic timing in mode 3 lost the Vulkan device on both worker settings.
# Add --late for the extra Classic alternating sample.
python3 -B tools/viblivion/combat_periodic.py "$run_folder"
python3 -B tools/viblivion/combat_report.py "$run_folder" stress
```

### Detection and active events (2026-12-20)

See the follow-up [event census and skeleton dependencies](combat-events.md#where-overlapping-events-start)
for the two creation paths, shared ancestor visits and model-bound cost.

**Measured.** The [nested timings and event trials](actor-frame-map.md#detection-and-combat-events-2026-12-20)
split combat entry from perception in both engines. In Classic 150229-player
the largest late detection step spent 84.923 of 122.055 ms joining events.
In native 152116 the largest late detection step took 2.533 ms. These
instrumented runs had different event populations. **Unverified.** Whether
the same burst occurs in native combat with many overlapping events.

## Earlier comparisons

Status: measured 2026-12-16, upstream 30628bd6 (2026-12-14), built on Linux with clang from the local clone
`../viblivion`. Asked by Nadi: is it a base for OBNG and OBVR? `tools/viblivion-run.sh` runs it by itself, shut off from
the network and the home folder, with its own INI and saves.

## Every Viblivion number from before 2026-12-16 17:22 was of a paused game

A mod's script opens a message box after the load (0x3E9; later 0x3F3, the generic menu), and an open menu stops the
world: no people, no animation, no scripts. The 32-bit scenarios close it (`CloseAllMenus` at their marks), the Viblivion
runs did not, with the official add-ons neither. Found at Anvil's harbour: both engines stood on the same spot and showed
different pictures - the camera and the sky had stayed where they were at the box. Seen in the phase log as well: "ai"
0.045 ms, "anim" 0.0 in the paused run, 1.9 and 0.06 when it runs. **Withdrawn**: 464 fps with the official add-ons,
160 / 168 and 138 with the mods, 540 - 609 with the heads changed, 233 - 242 in VR. The runs now say `KeepRunning 1`
(the fork's harness closes every menu a script opens) and `stats.py` prints PAUSED. The boxes come back two to five times a
second with the mods (339 - 756 closed a run), which costs the Viblivion side a little.

## Flat, the game running (2026-12-16, 17:26 - 17:46)

2560x1440, uncapped, the Windows view distances, noon, where `coc ICMarketDistrict01` puts the player, standing, 38 s,
power profile performance, the Walkers DLL held out. Viblivion with the local fixes below and the heads' own buffers.

| | the game without OBNG | with OBNG 0.1.0 (21498992) | Viblivion |
|---|---|---|---|
| official add-ons only | 266 fps (median 3.81 ms) | 369 (2.58) | 583 (1.69) |
| Nadi's mods, with Better Cities | 158 (6.33) | 206 and 215 (4.95, 4.66) | 281 and 278 (3.52, 3.53) |

- Nadi's mods: the Windows list without Basic Primary Needs and Maskar's Oblivion Overhaul, as in the release's flat runs.
- Both modded runs with OBNG had other programs beside them (evince, soffice), which can only have cost them frames.
- The 32-bit runs carry the OBSE plugins, OBVR without drawing and MangoHud, under Proton; Viblivion none of them.
- Viblivion's frame in the modded market, means: update 1.93 ms, drawing 1.52.

## The VR prototype (private fork Naragorn/viblivion, branch vr-prototype, `[VR] bEnabled`, off)

`src/VR/`: the world drawn once for each eye into a texture of its own, by the game's DrawWorld with the camera and the
lens of the eye; the game camera's pitch taken off, the head's put on; shadow maps, water ripples and fades once a frame.
A stand-in headset (OBVR's Dream Air: 4036x3376 an eye, its raw projection, 63 mm), still or swinging. No real headset, no
hands, no menus in the headset. Checked on pictures: 164 and 239 patches matched between the eyes, every one shifted
by more than the lenses' own 291 px (nothing behind infinity), far things by 3 - 10 px more, a head close by 330; seven
each 2 - 6 px off in height, where the match is loose.

The same two places, the same mods, the game running, both with the stand-in headset:

| work in a frame | OBVR with OBNG, one pass | Viblivion, two passes |
|---|---|---|
| Market District, noon | 5.2 ms (frame 8.13 less 2.91 waiting) | 5.35 and 5.0 ms (187 and 200 fps) |
| Anvil's harbour with Better Cities, 22:00 | 7.1 ms (8.55 less 1.46) | 6.1 ms (164 fps) |

- OBVR's frames end on a beat of the stand-in (240 Hz, its most), so its work is the frame less the pose wait, from its
  own capture (`tools/viblivion/vr32.sh`); Viblivion runs free (`mods.sh`, `harbour.sh`). One run each but for Viblivion's
  market. OBVR's hands were off; its body and its own frame work are in its number, Viblivion has none of that.
- Viblivion's frame in the market, means: update 1.95 ms, drawing 3.15 for both eyes (1.52 flat). The GPU took 3.1 ms for both
  eyes (a paused run with the GPU's clock on). One pass for both eyes could save at most the second eye's 1.6 ms.

So in VR Viblivion gives no gain in the market and about 1 ms in the harbour.

## Upstream's open pull requests 113 and 115 (2026-12-18, measured)

`tools/viblivion/prs.sh`: the modded market and wild of `mods.sh`, flat 2560x1440, performance profile, the game running
(`KeepRunning 1`), one run each, runs in `artifacts/viblivion/pr-*`. Local merge branches on top of `vr-prototype`
(230a1f4, VR off): `../viblivion-pr113` branch `pr113-run` (4e67e06 = upstream perf60-main c1ae0e3) and
`../viblivion-pr115` branch `pr115-local` (dbea207 = pull/115 head 00ae070). Not comparable with the numbers of
2026-12-16: the Linux game's Data has JALOD's files since 2026-12-17.

| build | market fps (median ms) | wild fps (median ms) | frames >= 33.3 ms market / wild |
|---|---|---|---|
| base, first run | 311 (3.14) | 573 (1.70) | 1 / 1 |
| base, last run | 289 (3.38) | 567 (1.72) | 1 / 1 |
| 113, all switches on | 392 (2.51) | 961 (1.02) | 3 / 1 |
| 113, `VIBLIVION_OPT=RenderThread=0` | 278 (3.54) | 649 (1.48) | 1 / 1 |
| 115 | 20 (51.3) | 370 (2.59) | 740 / 1 |

- **113 (render thread, LandFuse, PassCache, SndPf, FaceMut):** +26 to +36 % in the market, +68 % in the wild
  (a second run with the picture taken from the presented image: wild 822). The gain is the render thread: without it
  the market is no faster than the base (the base has the head fix already, which is 113's FaceMut) and the wild +14 %.
  With the render thread the game's own .bmp screenshot is wrong (a plain blue picture, a picture without sky);
  `iHarnessShotMethod=1` shows the market drawn as in the base. In the wild 113 stood in first person where the other
  builds showed the player from behind - cause not looked for, the player's body is missing from its wild number.
  Not measured: VR (two eyes), stutters on a flight, the official add-ons.
- **115 (the whole game stepped at 60 Hz, poses interpolated):** broken with this mod list in this state - 12 to 25 fps
  in the market, paused or running, and 35 % slower than the base in the wild. perf (run `pr-pr115-perf`): 72 % of
  the market's CPU time is `SimInterp::ScopedPresentation::SaveNode`, 36 % in the wild. Derived: the per-frame save of
  every node's transform for the interpolation is far too expensive with many actors; nothing about the idea's worth
  follows from this run. Not sent upstream.

### The VR prototype on pull request 113 (2026-12-18, measured)

`artifacts/viblivion/vr113.sh`, runs `v113-*` and `vbase-*`: the stand-in Dream Air (4036x3376 an eye), the same mods,
the game running, one run each (113's market twice). The eye pictures of both builds show the same scene.

| place | vr-prototype | with 113's render thread |
|---|---|---|
| market | 198 fps (median 4.83 ms) | 210 and 207 fps (4.55, 4.68 ms) |
| wild | 336 fps (2.74 ms) | 386 and 375 fps (2.53, 2.60 ms) |
| Anvil harbour, 22:00 | 163 fps (6.05 ms) | 169 fps (5.90 ms) |

+5 % in the market, +3 % in the harbour, +13 % in the wild, against +26 to +68 % flat. The VR frame is drawn from
`Main::Swap`, which 113 moves to the render thread, so the thread is in use (read). Unverified why so little arrives:
a guess is that at this resolution the frame waits for the GPU (3.1 ms for both eyes on 2026-12-16), which a second
CPU thread does not shorten; a run with `bVkProfile` would say.

## A headset through OpenXR (2026-12-19, built and run on a stand-in runtime; not in a headset yet)

Fork branch `vr-openxr` (8efe5a3, bb00a7d; off `vr-prototype` 230a1f4, private). `[VR] bEnabled=1` with `[VR] iHeadset=1`
asks the system's OpenXR runtime instead of the fork's own stand-in headset; 0 is the default. Picture and head only:
no controllers, no menus in the headset, no depth or motion vectors.

- **How** (`src/RHI/Vulkan/VkOpenXR.cpp`, `VkOpenXRFrame.cpp`, `src/VR/OpenXRHeadset.cpp`): the loader is opened at
  run time (`libopenxr_loader.so.1`, `openxr_loader.dll`), the headers are vendored (1.1.60). `XR_KHR_vulkan_enable`:
  the game makes its own Vulkan instance and device and adds the extensions the runtime names, and takes the GPU the
  runtime names. The eye pictures are the runtime's recommended size (the back buffer too). The game's thread waits
  (`xrWaitFrame`) and asks where the eyes will be at the start of the world's draw; `xrBeginFrame`, the copies into
  the runtime's pictures, one queue submit and `xrEndFrame` run on the device's worker, the queue's only user (read
  in the extension's text: a runtime may use the queue in xrBeginFrame, xrEndFrame, xrAcquireSwapchainImage and
  xrReleaseSwapchainImage). The eye's 8-bit picture is copied byte for byte into an sRGB swapchain; a runtime that
  only has the other order of red and blue gets it through one blit. Space: LOCAL, so the game's camera stands where
  the headset was centred. If no runtime or headset answers, RHI.log says why and the fork's stand-in headset runs.
- **Tested against** the fork's own stand-in OpenXR runtime (`tests/vr/standin-runtime`, found through
  `XR_RUNTIME_JSON`): it owns the pictures on the game's device, refuses calls out of the specification's order and
  can write what it was handed; the Khronos core validation layer (installed with the system's OpenXR) sat between
  the game and it. **Monado was not used**: auto mode refused to configure and build it (the clone lies unbuilt in
  `~/tools/monado`), so no independent runtime has run this code yet.
- **Runs** (`tools/viblivion/xr.sh`, the modded market and wild of `mods.sh`, stand-in Dream Air 4036x3376 an eye,
  performance profile, one run each, `artifacts/viblivion/xr-*`; measured):

| run | what | result |
|---|---|---|
| `xr-check` (8efe5a3) | runtime paced at 90 Hz, validation layer, pictures every 10 s | session idle - ready - synchronized - visible - focused; swapchains B8G8R8A8_SRGB; 0 calls refused, 0 validation messages; the runtime's pictures against the game's own eye pictures a second apart: 1.3 % and 1.2 % RMS apart (left with right: 28.5 %) |
| `xr-turned` (bb00a7d) | the same, the runtime offering red-first formats only | swapchains R8G8B8A8_SRGB "red and blue turned on the way"; 14 000 frames shown, 0 refused, 0 validation messages; pictures 0.33 % and 0.35 % apart; median frame 11.15 ms = the runtime's 90 Hz, p99 12.6 ms |
| `xr-free` (bb00a7d) | OpenXR, runtime without a pace | market 207.7 fps (median 4.71 ms), wild 344.9 fps (2.65 ms); 54 000 frames shown, 0 refused |
| `xr-standin` (bb00a7d) | the fork's own stand-in headset, no OpenXR | market 205.4 fps (4.53 ms; some of its frames were of a paused game, a box was open), wild 340.0 fps (2.71 ms) |

  So the OpenXR path (two full-size copies and one more queue submit a frame) costs nothing that one run each shows.
  The frames of 1 s in the checked runs are the stand-in runtime writing pictures, not the game.
- **Not checked**: a real runtime (SteamVR, Monado) and a real headset - picture, lenses, head movement, latency
  (the worker may be two frames behind the game's thread, `[Display] iRHIQueueDepth`), the pace against a real
  compositor, what the headset shows in menus and loading screens (the game hands over no frame there); the session's
  stop and loss states; the exit (`xrDestroySession`, `xrDestroyInstance` - the harness quits without the game's
  shutdown); the stand-in fallback when no runtime answers; Windows (not built; `toolchain/build_x64.py` lacks
  `src/VR` and the OpenXR include path).
- **In the real headset** (Linux, SteamVR): `tools/viblivion/headset.sh` - not run yet. It starts the game outside
  gamescope with `HEADSET=1` of `tools/viblivion-run.sh`: the network, the session's sockets and the home folder
  (read only but for Steam's folder) become visible to the game so that SteamVR's client can reach its server.

## Open faults with the mods

- **The skin of some people is pink** (neck, hands) in Viblivion's pictures with the mods. Cause not looked into.
- Scripts of mods fail (Enhanced Grabbing.esp's arrays, "Unknown variable or function 'ini_...'"), and one keeps opening
  a menu. Not looked into.

## Three faults fixed in the private fork (not sent upstream)

1. **The Linux build reads no plugin from a Plugins.txt with Windows line ends** (Main::LoadPluginsFromFile,
   src/Oblivion/Misc/Main.cpp): the line keeps its CR, no file has that name, and with none found the game loads
   Oblivion.esm alone and says nothing. Measured: 3 682 "Plugin ... does not exist" warnings for the save, 5 without.
2. **An endless loop in loading a save** (TESSpellList::InitItem 0x0046FC10): the spell list of a character the save
   made, whose last spell comes from a mod that is gone. The spell's number converts to 0, Remove looks for 0 instead
   of the entry, finds nothing, and the loop goes round for ever. Read in the shipped game too (0x0046FC94 -
   0x0046FCA0: the removal takes the converted number). Engine Bug Fixes has a `LoadCreatedBaseObjectsFix` that may be
   the same fault; not checked, and the 32-bit game was not run without it. The same removal stands in PackageList,
   TESTopicInfo, TESLandTexture and TESObjectDOOR.

3. **A crash when an item is taken off** (OBSE's events, src/OBSE/EventManager.cpp TryGetReference): the event takes the
   item's extra data for a reference's and asks its type through a vtable that is not there. Windows catches it, Linux
   does not. The form's number is asked first now.

With them the save loads and the market runs. OBSE plugin DLLs do not load there. On quitting it crashes in
~TESObjectREFR under TESDataHandler::CleanUpBadForms (seen three times).

## Found beside it: the crash at 0x007D22D5

The harbour's save without Maskar's Oblivion Overhaul crashes the 32-bit game in ShadowSceneLight::ComputeWeightedShadowLight
(reading 0000001C, eax 0). Read in the source: an actor picked for a shadow has no bounding box record (BSBound extra
data) and the function reads its centre without asking. Derived, not checked in the shipped bytes: that record is the null
pointer. A candidate for Engine Crash Fixes.
