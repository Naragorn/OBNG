# Gold Road with 50 active combatants

2026-12-21 · OBNG tools `6bf54ab` and clock alignment `ebb5ee3` · private
Classic diagnostic built against `5bced45` · native Viblivion fork `bb00a7d`.
See [P0](../docs/subsystems/combat-and-actors.md#p0-measure-the-whole-frame)
and the [older package comparison](combat-beta1.md).
The [follow-up scene profiles](combat-render.md) split rendering in new
fights holding 50 active for ten seconds at each heading.

## Where the frame went

**Measured.** The two completed timed runs shared three seconds after
the second turn with 50 active combat controllers, 48 targeting the player.
Times are milliseconds. These are flat, sound-off tests with official data.

| Run | Full frames | Mean | p95 | p99 | Worst | Above 16.67 ms |
|---|---:|---:|---:|---:|---:|---:|
| Classic 110030 | 122 | 24.490 | 31.065 | 33.805 | 36.426 | 122 |
| Viblivion 102729 | 304 | 9.843 | 10.554 | 10.862 | 11.329 | 0 |

**Measured.** We selected the overlap after inspecting participation.
For each run, take 3.1–6.1 s after the `return50` heading command (0°).
The controller count was 50 from +1.843 to +6.217 in Classic and about
+3.061 to +9.788 in Viblivion. Round the common range inward to tenths.
The images around this interval show different crowd positions. The
heading command does not ensure identical geometry, camera or simulation.

| Classic 110030 | ms per step | Inside the timer |
|---|---:|---|
| Swap | 14.562 | Scene 14.080, display 0.072, rest 0.410 |
| Process lists | 6.668 | High actors 6.580, including skeleton 2.284, detection 0.584 and combat updates 0.284 |
| Cell animation | 1.721 | |
| RunAnimations | 0.648 | |
| Scripts | 0.270 | |
| Temporary effects | 0.099 | |
| Rest of step including muted audio | 0.436 | |
| Whole step | 24.404 | 123 steps, 6,150 controller updates |

**Measured.** Classic ticks 9935.1006995–9938.1006995 s. The longest step
was 37.926 ms, including 19.022 in the scene timer and 12.472 in process
lists. The step timer ends on the game thread. MangoHud uses its own
frame boundaries, so individual durations differ.

**Measured.** Native ticks 7983.791–7986.791 s. Across 305 phase rows,
render through present averaged 5.539 ms, AI and world update 3.686 and
the animation group 0.574. GPU time averaged 3.008 ms. Two complete
component buckets inside this interval (7984.049–7986.066) had 206 steps
and 10,300 controller updates. Process lists took 3.269 ms per step,
skeleton 0.973, detection 0.445 and controller updates 0.145.

**Derived.** The Classic gap to 60 FPS here was **7.82 ms at the mean**
and **17.14 ms at p99**. Even the whole 6.668 ms process-list cost is
smaller than the mean gap. Swap and cell animation alone consumed
16.283 ms. Start with the scene path. The whole scene timer is an upper
bound on the time a scene optimization could save in that path.
**Unverified.** This short overlap cannot prove sustained 60 FPS,
an x64 speedup or a particular gain from worker threads.

## What counts

**Read.** In this installed Classic image (MD5 `12ce4840e11c64820943925f932d488f`),
the debug display at 0x0061EB80 reads the total at 0x0061EBF8 from
0x00B3B914 and the player target count at 0x0061EBFE from 0x00B3B90C.
The matching decompilation identifies both globals in CombatController.cpp
at lines 748 and 751. The constructor at 0x0061BB60 increments the total.
Viblivion exposes both getters in CombatController.h and adjusts its total
in CombatController.cpp at lines 3310 and 6438.

**Derived.** Count active combat controllers, including actors fighting
someone other than the player. A target count of 49 and a total of 50
is possible. The counters cannot prove a particular attack animation,
identity, a type such as NPC versus creature, or that all 50 original
bandits are still present. Neither number is the spawn command count.

**Read.** [The private Classic overlay](../tools/viblivion/CombatCensus.inc)
reads both counters after every update via the existing StepHooks.cpp
call to 0x0040D800 at 0x0040F270. It records consecutive identical readings
as one span with the first and last tick and step, renewing at one second.
Native logs them directly in FPSFrames.csv. The [report](../tools/viblivion/combat_fifty.py)
checks the command sequence, play state, time coverage and step continuity.
The default summaries include all complete frames inside the window.
The separate 50-only result keeps frames bracketed by consecutive readings
of exactly 50. Adjacent spans join only across gaps up to 50 ms with
no intervening count change. This restriction applies only to the 50-only
result. Its longest continuous duration matters. Pooling short
intervals can hide the cost of joining, leaving or a long stall.

## Conditions and controls

**Measured.** Linux, flat 2560×1440, Gold Road, OBVRHarnessTall,
no SteamVR, audio off, iPresentInterval=0, time of day fixed at noon. Full settings
without the light preset to preserve the measured render load. The runs
take the OBVR exclusive locks in sequence. Classic uses a private slot
with the official plugin list, Walkers features off and the installed DLL
environment. Native uses the same official list with its own renderer.
These are different software stacks. Keep the results separate from the
Maskar and Walkers package comparison and from real VR.

**Read.** OBVR checkout at review `a905a7ff`. SHA-256 prefixes of
hand-script-run.py and hand_script_runner.py are `43a1aac81a72b84c`
and `2c34eec36ef038a2`. The [official plugin list](../tools/viblivion/official-plugins.txt)
is `45279405127a6861`. The control builds use OblivionSettings
`0bf793eed7da904d` and the Classic census INI `2f72a33ba485cb5d`.

**Read.** Set the test-session player target limit to 200. Spawn ten groups
of five BanditMeleeMale4B (00069AD1) at 32 s, cycling through four directions.
The early sample at +5 to +15 s captures a fight still growing. Further
samples run at +44 to +54 s and 4–14 s after changing player heading to
180 degrees at 88 s. In the extended scenario reset heading to 0 at 122 s,
measure at 127–137 s, turn at 139 s and measure at 143–153 s. Enable
debug text only after measurements. Turning the player can also change
position and simulation. The opposite view still contains some attackers.

**Measured.** The first native pilot 101326 placed every group ahead and
ended with 46 active. It used a different script and is excluded. The first
Classic attempt 102106 found all four slots taken and started no game.
The first complete captures on the four-direction script show why a
checkpoint is insufficient. Times are milliseconds. Miss is the percentage
above 16.67 ms using the exact 60 Hz interval.

| Run | View | Targeting player | Total | Frames | Mean | p95 | p99 | Worst | Miss |
|---|---|---:|---:|---:|---:|---:|---:|---:|---:|
| Native 101646 | Early | 23–35 | 23–37 | 1624 | 6.153 | 7.446 | 8.469 | 23.623 | 0.06% |
| Native 101646 | 0° | 49 | 50–51 | 1257 | 7.949 | 10.089 | 15.501 | 26.145 | 0.64% |
| Native 101646 | 180° | 49 | 50–51 | 1929 | 5.182 | 5.723 | 6.153 | 8.119 | 0% |
| Classic 102326 | Early | 20–24 | 20–24 | 673 | 14.838 | 19.078 | 21.482 | 22.376 | 14.56% |
| Classic 102326 | 0° | 39–44 | 39–44 | 456 | 21.862 | 26.253 | 27.692 | 30.330 | 100% |
| Classic 102326 | 180° | 44–45 | 44–45 | 533 | 18.720 | 22.226 | 24.921 | 29.936 | 92.31% |

**Measured.** In native 101646 the render phase changed from 3.974 to
1.572 ms, the AI phase from 3.663 to 3.395 ms. Of those two windows,
213 and 1679 complete frames respectively were bracketed at exactly 50,
averaging 7.583 and 5.183 ms. Their longest uninterrupted spans were just
0.838 and 0.758 s. Classic 102326 reached 49 only after the measured windows.

## Repeat the experiment

**Read.** Use the [harness rules](../AGENTS.md). Each run measures alone.
The private [Classic build helper](../tools/viblivion/combat-census.sh) consumes
the existing Beta 1 build tree and ZIP. It links a replacement StepHooks
object into a separate DLL. The census-only version keeps the packaged
INI. The timed version adds function timers. Never install either DLL.
The [native build procedure](viblivion.md#repeating-the-checks) produces
the probe binary. Run from the Linux checkout.

```bash
diagnostic="$PWD/artifacts/combat/p0/experiment-$(date +%s)"
bash tools/viblivion/combat-census.sh "$diagnostic"
COMBAT_PLUGIN_DIR="$diagnostic/census" bash tools/viblivion/combat-run.sh classic fifty-hold
COMBAT_PLUGIN_DIR="$diagnostic/timed" bash tools/viblivion/combat-run.sh classic fifty-hold
VIBLIVION_EXE="$PWD/artifacts/combat/OblivionSettings" bash tools/viblivion/combat-run.sh native fifty-hold
VIBLIVION_EXE="$PWD/artifacts/combat/OblivionBreakdown" VK_RHI_PROFILE=1 bash tools/viblivion/combat-run.sh native fifty-hold
python3 -B tools/viblivion/combat_fifty.py "$capture_directory"
```

**Read.** The short script is `fifty`. Its same-spawn control is `fifty-idle`
with `--idle` on the reporting command. For Classic point the report at
the inner slot directory. For native use the directory with FPSFrames.csv.
Only the known flat-mode failure for absent stand-in eye textures, rate and
IPD is accepted by the report. Investigate every other harness failure.
Check the images separately. The display is outside the measurement windows.

**Read.** All timings include callees. Classic Main::Swap (0x0040D4D0)
includes Main::DrawWorld (0x0040C830). The latter calls
[NiDrawScene](../re/functions/0x0070C0B0.md) (0x0070C0B0). Its timer
covers visibility as well as drawing and combines all callers.
Do_DisplayFrame (0x00769340) is the display timer.
ProcessLists::UpdateProcessLists (0x00678510) includes
UpdateHighList (0x00677EC0). The actor timers cover
Animation::UpdateSceneGraphNoController (0x00471F20, labelled skeleton),
Animation::UpdateMovementNoWorldUpdate (0x00471C00), HighProcess::RunDetection
(0x006411E0) and CombatController::Update (0x006245B0). These individual
timers do not cover every cost of fighting or animating an actor.
The [update step](../re/functions/0x0040D800.md)
calls TES::RunAnimations (0x00440400), RunScripts (0x004402F0), process
lists, UpdateTempEffects (0x0067ACA0), UpdateCellAnimations (0x004424D0)
and Swap in separate places. Native ProfMark 2–3 includes scripts and
process lists in its AI phase. ProfMark 7–8 includes drawing and present.
Component totals are inclusive. GPU time can overlap the CPU.

## Native timings and GPU check

**Read.** Main.cpp calls FrameStats before HarnessTick. The first
in-world frame interval ends after the first in-world ProfMark(8).
Align the first in-world rows in both CSVs and take the median difference
between phase end time and relative frame time. Reject an unpaired row
except the final phase without a following FrameStats, or more than 2 ms
of drift. **Measured.** This moves the estimated clock origin in 102729
by 3.330 ms compared with anchoring to the in-world message. The median
offset was 7,856,401.893 ms and the maximum deviation was 1.072 ms.

**Measured.** Native 102729 (`fifty-hold`, OblivionBreakdown SHA-256 prefix
`0a06decd2c64c78a`, VK_RHI_PROFILE=1) reached exactly 50 from about
125.07 to 131.79 s. At about 131.80 s the count reached 51. The preset 127–137 s
window had 1017 complete frames, 9.819 ms mean, 12.201 p95, 14.782 p99,
18.706 worst and 0.295% over budget. It included 525 complete frames
bracketed by exactly 50, mean 9.106 ms, worst 12.034 ms. The longest
continuous part of those frames was 4.781 s.

**Measured.** Take complete one-second timing buckets within that window
and wholly inside the 50-controller span. Ticks 7986066–7990072 ms on
the harness clock gave 445 steps, **22,250 CombatController::Update calls**
and 48 targets on the player. The phase log has 445 rows. The frame log
has 444 full frame intervals inside those boundaries, mean 9.002 ms,
p95 10.876, p99 11.757, worst 12.034 and zero over 16.67 ms.

| Main-thread phase | ms per step | Included cost |
|---|---:|---|
| Render through present | 4.648 | 1.580 CPU draw time, 1.160 state, 0.125 present, 0.017 submit, 0.001 fence |
| AI and world update | 3.793 | 3.355 process lists, 0.148 scripts |
| Temporary effects, cell animation and physics | 0.507 | Combined timer |
| Interface | 0.035 | |
| I/O, pre-update, trees and grid | 0.006 | |
| Outside the phase sum | about 0.013 | Boundary and rounding differences included |

**Measured.** Inside process lists, the high actor list consumed 3.258 ms.
The skeleton timer accounted for 1.040 ms, detection 0.414 and combat
controller updates 0.158. The 0.381 ms detection-pair time is nested.
The separate RunAnimations timer averaged 0.198 ms. Never add nested
measurements to the phase table.

**Measured.** In that same interval Vulkan averaged 2,638 draws and 1.900 ms
of GPU time, including 1.435 ms of scene work. The profiler recorded 47,103
state calls and 19,553 deduplicated calls per frame on average. No new
pipelines or shader compilations appeared. The Vulkan rows lack absolute
time. Match CPU frame durations by a unique index offset, reject nonconsecutive
frame IDs and check each window. For 102729 the Vulkan row index is the
FPSFrames row index plus 14 in the fight. Mean absolute duration difference,
clipped to 3 ms per row, was 0.054 ms for the four buckets. Use the alignment
for interval averages only. It does not apply to the loading screen.

**Measured.** All three over-budget frames in the 127–137 s window
occurred with 51 active. The worst frame at 7993.907 s included 8.303 ms
in the AI phase, 1.390 in the animation group and 8.839 in render.
**Unverified.** Whether the extra actor contributed to this spike is open.

**Derived.** Native has CPU room in this short official-data sample.
The renderer and actor update warrant more investigation than individual
team queries. Comparing a different fight with different probes cannot
establish a performance improvement. The GPU profile and the lock census
add work. Lock entries alone do not measure contention.

## Classic timings

**Measured.** The private timed Classic DLL and INI have SHA-256 prefixes
`4d5f5f89b09e51fc` and `8cbde141002c955a`. Run 110030 used slot 2,
held the exclusive lock, and finished the script at 160.02 s. The runner
reported only the expected flat-mode headset failure. Both Classic
captures with a summary are usable for flat timing alone.

| Window | Targeting player | Total | Frames | Mean | p95 | p99 | Worst | Miss | Scene | Process lists |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| Early | 20–21 | 20–21 | 696 | 14.349 | 16.553 | 18.282 | 20.034 | 4.17% | 8.757 | 3.665 |
| First 0° | 37–43 | 39–45 | 403 | 24.741 | 29.269 | 36.303 | 46.058 | 100% | 14.256 | 6.680 |
| First 180° | 44–45 | 46–47 | 531 | 18.810 | 22.765 | 27.346 | 28.274 | 95.10% | 9.826 | 5.739 |
| Late 0° | 48–49 | 50–52 | 435 | 22.937 | 27.514 | 31.065 | 33.805 | 100% | 13.052 | 6.394 |
| Late 180° | 49 | 52 | 498 | 20.073 | 23.491 | 26.346 | 28.674 | 100% | 10.769 | 6.005 |

**Measured.** Inside the preset late 0° window exactly 50 lasted only
1.193 s of complete frames, 46 frames averaging 25.927 ms, worst 33.805.
Extending to the full 50 interval after the turn and rounding inward to
9933.9–9938.2 gave 178 frames averaging 24.043 ms, p95 30.732, p99 33.805,
worst 36.426, all over budget. The 179 steps had 8,950 controller updates.
Scene time was 13.844 ms and process lists 6.531. A later 50 interval
after script completion is excluded.

**Derived.** The two late windows differed by 2.864 ms on the mean.
Scene time alone differed by 2.283 ms. This supports investigating
visibility and drawing. The change in heading is no measure of savings
at equal image quality.

### Incomplete runs

**Measured.** Run 103422 finished the
script at 160.01 s. The runner was terminated before producing its final
summary (exit 143). Exclude this capture from runner-validated results.
The retry 104350 also exited 143, after the first turn. Its headless
game outlived the exclusive lock and was stopped. Discard 104350 entirely.

**Measured.** Replaying the saved script and OBVR.log through the
OBVR harness's own parse_scenario, evaluate and stand_in_loaded_problem
returned no errors for 103422. The headset check reported only the same
missing flat eye textures, rate and IPD as 102326. The separate schedule,
frame and counter checks passed. The final counter and frame data extend
15.6 and 16.6 s past script completion. These offline checks cannot
recover the runner's final exclusivity or shutdown verdict.

**Measured, exploratory only.** In 103422, 127–137 s had 48–51 active
and averaged 24.026 ms, worst 40.401. The last 180° window had 50–51
and averaged 19.702 ms, worst 24.920. Within that window take the longest
continuous stretch of at least a second with exactly 50, rounding both
ends inward to 0.1 s. For harness ticks 8553.2–8558.8 s the count was
48 targeting the player and 50 total. There were 14,700 controller updates
in 294 steps. The 293 full frames averaged 19.048 ms, p95 21.203,
p99 22.808, worst 23.749. The scene timer took 9.830 ms per step and
process lists 5.886, including skeleton 1.949, detection 0.531 and
combat updates 0.211. The separate cell-animation branch took 1.810 ms.
Of the 293 frames, 291 exceeded 16.67 ms.

**Measured, exploratory only.** At the other heading the 48–51
sample's longest step lasted 40.308 ms, including 22.675 in the
scene timer and 11.009 in process lists. The two views differ in
simulation and elapsed time as well as what is visible.

**Derived, exploratory only.** At 180° Classic would need to save
2.38 ms per frame on average and 6.14 ms at p99 with exactly 50.
Even eliminating the entire 0.211 ms combat controller and 0.531 ms
detection costs would fall short. At 0° the 48–51 sample needed 7.36 ms
on average.

## What to measure next

**Measured.** In Classic 103422 and 110030 the extra timers for
NiCullingProcess::Cull (0x0070DFB0) and FinishAccumulating (0x007AE070)
refused a second patch. Both entries already had jumps installed by
[OBNG's occlusion routes](../plugin/src/OcclusionCull.cpp). Treat both
times as unknown. Do_DisplayFrame alone cannot exclude a driver or GPU
wait earlier in the scene.

**Derived.** Prioritize these tests before choosing a rebuild.

1. In a private Classic build, record the outer pass at 0x007C78D0 and
   the finish at 0x007AE070 from inside those routes. Count visits, passes
   (0x007A9820) and shapes (0x007693E0). Keep nested calls separate.
   Avoid a clock read for every object. Compare the same camera and fight
   with and without counters, then vary just the resolution and measure
   GPU work. A view change alone also changes the load on actors.
2. In both engines, split high actor updates into skeleton, pose and other
   work. Check which outputs the main thread needs immediately before
   moving any work to a worker. For native, attribute the cost of state
   calls by caller and verify redundant calls before changing submission.
3. Repeat with the player load, then sound and VR separately. Match
   participants and scene content as well as requested spawns. Keep the
   entry and exit spikes from the [combat event study](combat-events.md)
   separate from the steady-state budget.

**Unverified.** Recoverable milliseconds, the contribution of the
profilers, sustained throughput in VR, the effect of x64 alone and
the corresponding cost with Maskar remain open. No player settings or
shipped game paths changed in this study.

## Desktop frame observer on Deck, 2026-12-28

**Measured** Steam 1.2.0416 cdd2f0c5eff198d4f26b7b5b54ce4930,
stock ESM plus ten official plugins, sound on, OBVRHarnessTall,
OBVR 16f19d0903a2b857 in exclusive headless slots, no SteamVR,
Render.Enabled=0, Stereo=none. Every flat run below finished its
script. The harness verdict was **FAIL** for the three absent eye,
rate and IPD lines only. It tests for them even in flat mode. Use
[frames.py](../tools/bench/frames/README.md) with
`--allow-missing-eyes` only for this case.

**Measured** The first market and combat pilots, 215951-slot1
and 220225-slot1 on 866c552, produced no MangoHud CSV. The Proton
log reported a missing libxkbcommon.so.0 for the 32-bit overlay.
The market had an actual 1280 by 800 back buffer. The fight requested
the same in Oblivion.ini but OBVR set 1536 by 1536. The game window
image was 1536 by 864. Set both GameResolution dimensions explicitly
in a flat script and require the logged back buffer via `--size`.

**Measured** 222002-slot1, first observer b2bb8a3934f7c175.
Zero rows, invalid flag set. This observer accepted only the xOBSE
load thread. No timing used. During the second turn the independent
census reached 53 active after a period at 50. Spawning 50 does
not guarantee the same active total throughout the fight.

**Measured** 222400-slot1, [observer](../tools/bench/frames) a148a14,
DLL ea3a743c68de1b75. Claim the first actual OnIdle thread. The
private census relink of 866c552 (DLL d6f72b9c67e3443f, OBNG.ini
32ac86b1df7b19b8) ran alongside the observer. Use the classic
`fifty-hold` script with the wait before return50 extended from 34
to 48 seconds. For each complete census record from wave50 to
check50, take the latest Swap end at or before each endpoint.
All 4,543 steps matched the compressed record's player-target and
total counts. All interval lengths in steps agreed. Delay from Swap
end to the census sample at the endpoints averaged 1.97 µs, max
55.7 µs. This checks alignment, not instrumentation overhead.

**Measured** Both return50 to reverse50 and reverse50 to check50
held 48 active, 48 targeting the player. After removing three
seconds after each mark the first had 369 intervals, mean / p95 /
p99 / worst 37.907 / 43.835 / 45.121 / 46.013 ms. The second had
369 at 35.052 / 40.417 / 43.802 / 44.502 ms. All exceeded 16.67 ms.
Keep this diagnostic at 1536 by 1536 separate from the 50-active
target and later runs with the [full-rate preset](../tools/bench/full_rate.py)
in 2e468a3. The latter restores the original update frequencies in
place of the player's reduced rates.

## Four alternating views on Deck, 2026-12-28

**Measured** Same flat harness and [full-rate B profile](menu-open.md#market-return-with-a-full-rate-desktop-profile-on-deck-2026-12-28)
as the market returns, OBVRHarnessTall and [one wave of fifty](../tools/hand-scripts/obng-fifty-loop.txt)
from 5a4d326. Each run had AI and sound, weather 00038EEE at noon,
ten groups of five, player invulnerable and the test-session target
limit at 200. No actor, shadow, sight or animation rate reductions.
All four late windows exclude three seconds after the initial
turn. They run from return50 to reverse50, then front, rear and
check50. Treat 0° and 180° separately. A total of 50 combat
controllers need not all be bandits, or all target the player.

**Measured** 224133-slot1, 737940a, private census DLL
d038b6bc634a9ff7, INI c6059cabb03328bf, no separate flat
observer. Script f5ee4002fa30d995 differs from the checked-in
89fd1db7d94696fa only by a final blank line. The script finished
at 1280 × 800. The harness failed only the three VR display strings
in flat mode. This diagnostic uses the 15 [step timers](../tools/viblivion/step-tail.sh)
with a 2 s summary. Select complete Main::OnIdle (0x0040D800)
steps fully contained in a census span of at least one second,
combining consecutive reports of 50 with no intervening other
count and at most 50 ms between them.

| First mark | Count range | Steps | Mean / p95 / p99 / worst ms | Steps at 50 |
|---|---:|---:|---|---:|
| return50 | 47–48 | 400 | 34.716 / 39.473 / 42.718 / 44.393 | 0 |
| reverse50 | 47–50 | 452 | 35.124 / 40.883 / 43.279 / 55.263 | 73 |
| front | 46–47 | 473 | 33.564 / 39.121 / 42.252 / 45.057 | 0 |
| rear | 46–48 | 493 | 32.256 / 37.157 / 39.383 / 41.682 | 0 |

**Measured** All 1,818 diagnostic steps exceeded 16.67 ms.
The 73 at exactly 50 took 33.817 / 39.721 / 43.420 / 43.420 ms
(mean / nearest-rank p95 / p99 / worst). Swap (0x0040D4D0)
averaged 15.264 ms including 14.163 ms in NiDrawScene (0x0070C0B0).
Process lists (0x00678510) averaged 10.919 ms including skeleton
application (0x00471F20) 2.500, movement (0x00471C00) 1.372,
detection (0x006411E0) 1.082 and combat (0x006245B0) 0.968.
Outside those two groups, updating cells (0x004424D0) cost 3.317,
running reference animations (0x00440400) 1.722, sound (0x006AE860)
0.678 and scripts (0x004402F0) 0.669 ms.

**Derived** The 17.15 ms mean gap to a 60 Hz step in this short
profile exceeds the entire scene draw. Across all four windows,
high actor work outside its timed children averaged 4.466 ms,
rising to 7.344 in the slowest 5% of steps. Keep the two cell
passes separate when investigating physics and animation.
**Unverified** Sustained throughput at 50 cannot be inferred
from 73 instrumented steps.

**Measured** [The render and cell follow-up](combat-render.md#full-rate-deck-render-and-cell-costs-2026-12-28)
separates the two cell passes, with 44–48 active in the render blocks.

### Original and full rate without step timers

**Measured.** Runs 231550-slot1 (A, no OBNG) and 232001-slot1
(B, 737940a, DLL c6a6d980f39e8a4f, INI a41094df7af7635d)
used the same script and settings above with the
[frame observer](../tools/bench/frames/README.md) ea3a743c68de1b75.
Both finished at 1280 × 800. Each harness result failed only the
three missing VR display lines. Intervals below are between successive
ends of Swap (0x0040D4D0). A count must hold at both ends. All rows
missed the 16.67 ms budget on every interval.

| Run and selection | Fighting | Targeting player | Intervals | Mean | p95 | p99 | Worst | Swap | Outside Swap |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| A, all four late views | 51–53 | 48–49 | 1,587 | 38.915 | 47.384 | 52.056 | 103.869 | 17.247 | 21.668 |
| B, all four late views | 49–51 | 46 | 1,771 | 34.891 | 40.628 | 43.313 | 46.512 | 16.404 | 18.487 |
| B, return50 | 50 | 46 | 377 | 36.883 | 42.137 | 43.913 | 46.122 | 17.594 | 19.290 |
| B, reverse50 | 50 | 46 | 455 | 35.085 | 40.080 | 42.445 | 45.441 | 15.939 | 19.145 |
| B, front at 50 only | 50 | 46 | 196 | 32.922 | 37.099 | 39.698 | 43.313 | 16.091 | 16.831 |
| B, late views at 50 pooled | 50 | 46 | 1,028 | 35.332 | 40.974 | 43.579 | 46.122 | 16.575 | 18.757 |
| A, turn to return50 at 50 | 50 | 44–47 | 114 | 37.577 | 44.015 | 49.975 | 54.023 | 16.428 | 21.149 |
| A, same with 45 targeting | 50 | 45 | 41 | 36.823 | 42.068 | 45.190 | 45.190 | 16.317 | 20.507 |
| B, same with 45 targeting | 50 | 45 | 24 | 38.308 | 42.056 | 42.535 | 42.535 | 17.083 | 21.225 |

**Derived.** The observer correctly failed its all-four-views test
for 50. A had no such late interval, B none in rear. The first
two complete B windows at exactly 50 lasted 13.90 and 15.96 seconds.
The pooled 36.32 seconds at 50 average 28.30 FPS. The mean is
18.665 ms above budget and work outside Swap alone exceeds 16.67 ms.
The late A/B difference cannot establish a speedup. Even the
post-selected same-count samples from the earlier turn cover different
seconds (A +48.00–49.51, B +51.04–51.96) and are too short.
**Unverified.** Stable 60 at 50 and performance with a modded crowd
remain open.

### Slow AI packages in four late views, 2026-12-29

**Measured.** Two diagnostic runs with the private step timer build
of 737940a (d038b6bc634a9ff7), full-rate workload, same exclusive
1280x800 desktop slot, OBVRHarnessTall and [four turns](../tools/hand-scripts/obng-fifty-loop.txt).
Both completed, with only the missing headset lines flagged by the
harness. Start three seconds after each of return50, reverse50,
front and rear. End at the next mark, last at check50. Times are
inclusive, nested and from instrumented runs.

**Measured.** 20261228-235220-slot1, INI 4b0aabfb61e3ce3e,
step 0x0040D800 over 1 ms. 18 timers accepted. 1,798 complete
steps, 45–47 fighting, all above budget. Mean / p95 / p99 / worst
34.254 / 39.815 / 42.513 / 48.136 ms. Middle half and slowest 90
by whole step duration (`tools/viblivion/step_tail.py`).

| Timer | All | Middle half | Slowest 5% | Max |
|---|---:|---:|---:|---:|
| Swap 0x0040D4D0 | 15.993 | 16.039 | 17.127 | 22.519 |
| ProcessLists 0x00678510 | 10.620 | 10.506 | 14.357 | 20.716 |
| High list 0x00677EC0 | 10.468 | 10.349 | 14.161 | 19.958 |
| Actor::Process 0x00605770 | 9.338 | 9.219 | 12.893 | 18.668 |
| HighProcess::Update 0x0063A210 | 2.459 | 2.397 | 4.990 | 10.358 |
| Actor::UpdateTimedSystems 0x005FAAE0 | 1.045 | 1.007 | 1.612 | 5.855 |
| Combat 0x006245B0 | 0.886 | 0.849 | 1.430 | 5.675 |
| Actor::Update 0x00603CA0 | 6.229 | 6.213 | 6.707 | 8.797 |
| Skeleton 0x00471F20 | 2.377 | 2.376 | 2.586 | 3.406 |
| Actor::Move 0x005EFAE0 | 2.040 | 2.029 | 2.159 | 3.113 |
| Detection 0x006411E0 | 1.114 | 1.114 | 1.255 | 4.461 |
| Audio 0x006AE860 | 0.659 | 0.577 | 1.601 | 4.906 |

**Measured.** 20261229-000403-slot1, INI 70f31c956d438f74,
spike on 0x0063A210 over 0.25 ms. Of 22 timers, 21 installed.
VoiceDecode already owned 0x006A9E00. Profiler 1 exported 4,031
frames but no samples.csv. OBVR's NoteRenderThread is in the VR
scene hook. The desktop timings below come only from the spike
records, with no stack or instruction pointer inference.

**Measured.** 48–50 fighting, 47–49 targeting the player. The
four guarded views contained 485 / 321 / 298 / 313 slow package
calls. Of their 2,228.807 ms (max 6.237), Actor::PickAnimations
0x005FCAB0 ran in all 1,417, summing to 2,112.359 ms (max 6.231).
AudioManager::FillBufferFromWavFile 0x006AABD0 ran 1,488 times
in 787 of them, 542.044 ms, maximum combined 3.454 ms per slow
package. **Derived.** Animation selection covers 94.8% of the
selected package time, but this includes attack handling and its
effects. The WAV reader accounts for 24.3% of the same total.
Do not add those percentages or apply them to all packages.
**Unverified.** Benefit of any scheduling change. No combat or
animation work was delayed.

## A full player-targeted interior fight on Deck, 2026-12-29

**Read** in the isolated stock Oblivion.esm. ICArena is CELL 00037867,
the placed NPC is BanditMeleeMale4B 00069AD1. **Read** in Steam 1.2.416
and PC1.2.1, the cell reference list and lock at 0x004CB8C8..0x004CB964,
type and parent at 0x004D71AF / 0x004D7222, ID at 0x0046B2CD, base at
0x004D9B40, lookup 0x0046B250, StartCombat 0x00514660 and the debug
counter pair at 0x0061EBF8 / 0x0061EBFE. The counter observer is
independent of the xOBSE task that issues commands.

**Measured** on Steam Deck, exclusive desktop, OBVR 16f19d0903a2b857,
OBVRHarnessTall, 1280×800, VSync off, no SteamVR, stock game plus the
same ten official plugins. Noon. Player invulnerable, allowed combat
targets set to 200 in the test session. No lowered actor, script,
animation, audio or shadow frequency. Every script completed. The
desktop harness verdict failed only for three absent eye/display lines.
Control means no OBNG engine plugin, retaining identical test observers.

**Measured** without an extra stimulus, arena50 a91a32bfd4dfb0ad.
At the same starting feet and spawn, the original 033553-slot1 had
37–41 active and the full-rate build 033902-slot1 (aa06a5a, DLL
118ed0cf38f3f754, INI 71e5cabd9321a055) 37–46. Over the same 48 s,
mean / p95 / p99 / worst intervals were 36.378 / 45.726 / 50.780 /
110.477 and 27.801 / 33.131 / 36.068 / 43.843 ms. Zero matched seconds
at 50. **Derived** the number of placements alone cannot specify active load.

**Measured** with [one test event](../tools/bench/frames/README.md#one-combat-stimulus-in-the-arena)
from 2acbc6b, script 606185d3e086c3fc, OBNGArena 9763a484cf6d0480 and
OBNGFrames fda64c146b060421 on both sides. A 20261229-041056-slot1.
B 20261229-041403-slot1, 1e33ee5, DLL 2c2a49dad7f08aeb, same full-rate
INI plus PathPoll=2. The task observed 284 list entries, identified
exactly 50 dynamic references, sorted IDs and invoked the game's
`StartCombat player` once per actor outside the cell lock. No commands
to hold them there. The xOBSE callback returned false for all 50 on
each side, even as the counters changed from 22 and 24 to 50.
`matched.py --allow-missing-eyes --actors 50 --all-targeting --by-view`
(99cfdeb) found 48 complete common seconds after guarding both sides
of each turn. Both counters stayed at exactly 50 throughout these
seconds, including the bracketing observations.

| Mark / seconds | A / B intervals | A mean / p95 / p99 / worst ms | B mean / p95 / p99 / worst ms |
| --- | ---: | ---: | ---: |
| return50 / 11 | 298 / 381 | 36.901 / 45.099 / 48.598 / 53.222 | 28.859 / 35.644 / 39.967 / 56.495 |
| reverse50 / 12 | 351 / 408 | 34.126 / 41.495 / 46.406 / 104.837 | 29.438 / 34.773 / 37.343 / 39.627 |
| front / 13 | 283 / 394 | 45.982 / 56.157 / 60.799 / 67.275 | 32.960 / 39.803 / 41.872 / 43.930 |
| rear / 12 | 303 / 396 | 39.615 / 47.702 / 57.663 / 62.910 | 30.279 / 35.375 / 38.207 / 41.084 |
| pooled / 48 | 1235 / 1579 | 38.859 / 50.933 / 57.663 / 104.837 | 30.388 / 37.567 / 40.742 / 56.495 |

**Measured** 25.73 to 32.91 FPS. All 2814 intervals missed 60 Hz. The
first view's worst frame was higher on B. Feet matched at the spawn,
then differed by 15.05, 15.01, 14.70, 11.29 and 17.85 game units at
the four turns and final check. **Derived** this comparison controls
the number and target of combatants, elapsed seconds, settings and
turn sequence, with different evolving fights. It measures the entire
plugin stack. **Unverified** individual attribution, the same result
outdoors, with a large mod list or with a headset.

### Both orders with 50 active and targeting, 2026-12-29

**Measured** same two builds, observers and scripts as 041056 and
041403 above. Reversed the order, B 045233 then A 045538. Both
completed the script, with only the missing headset lines in the
desktop verdict. The one stimulus saw 284 references and 50 candidates
on each side and the counters went from 24 and 23 to 50 respectively.
The command callbacks again returned false. Spawn matched. At turns
the reversed pair differed by 6.08, 1.92, 5.20, 3.44 and 2.56 units.
Use [matched.py](../tools/bench/frames/matched.py) at 0356651 with
`A1 B1 --allow-missing-eyes --actors 50 --all-targeting --by-view --abba B2 A2`.
Across all four, the common length was 47 seconds (11 / 12 / 12 / 12).
All 47 qualified. The first pair below also uses that intersection.

| Slot 1 | Intervals | FPS | Mean / p95 / p99 / worst interval ms | Swap mean / worst ms |
| --- | ---: | ---: | ---: | ---: |
| A1 original 041056 | 1214 | 25.85 | 38.691 / 50.343 / 57.610 / 104.837 | 16.572 / 29.987 |
| B1 OBNG 041403 | 1546 | 32.90 | 30.400 / 37.613 / 40.742 / 56.495 | 13.396 / 24.145 |
| B2 OBNG 045233 | 1592 | 33.88 | 29.520 / 36.709 / 40.773 / 43.526 | 12.960 / 20.901 |
| A2 original 045538 | 1256 | 26.73 | 37.413 / 48.640 / 53.437 / 102.583 | 16.277 / 25.770 |
| A combined | 2470 | 26.29 | 38.041 / 49.230 / 56.503 / 104.837 | 16.422 / 29.987 |
| B combined | 3138 | 33.39 | 29.953 / 37.225 / 40.753 / 56.495 | 13.175 / 24.145 |

**Measured** [host.py](../tools/bench/frames/host.py) rows with a sample
tick inside those seconds, in order A1, B1, B2, A2. 46, 47, 46, 47 samples.
Mean game RSS 545.33, 585.86, 585.46, 547.16 MiB. No process swap.
Mean CPU time divided by wall time between successive samples 1.58,
1.63, 1.64, 1.58 cores. Mean device busy 24.78, 24.55, 25.43, 21.53%.
AC with 15 W limit, die reading at most 59 °C. These are sparse
device samples. Swap time includes a wait and is not GPU execution time.

**Derived** the combined OBNG configuration including PathPoll=2 averaged
21.3% shorter intervals on these fights, at about 39 MiB more RSS.
The worst interval fell in both orders. All 5608 intervals exceeded
16.667 ms. The B mean alone still needs 13.29 ms removed for 60 Hz.
**Unverified** individual route contributions, equal choices by the AI,
exact visibility, and how much of the result carries to other mods.

### Regression against the starting branch in two orders, 2026-12-29

**Measured** same exclusive 1280×800 desktop setup and view cuts as
[above](#both-orders-with-50-active-and-targeting-2026-12-29), script
606185d3e086c3fc, observer fda64c146b060421 and the updated count
guard in OBNGArena dcb7b098fd14fe93 (b6f5df9). A is OBNG 866c552
2371a47939016370, B is 1e33ee5 2c2a49dad7f08aeb. Both got the
same `full_rate.py --checked --quiet` INI 71e5cabd9321a055, no
PathPoll override. The older DLL ignores the added switches.
All four completed with only the missing headset lines in the verdict.
The observer found 50 of 284 each time. The counters went from
24, 25, 23 and 25 to 50. Again zero affirmative script responses.
Same spawn, player positions differed by 3.42 to 14.84 units on
the five later marks in the first pair and 14.99 to 16.34 in the second.

**Measured** all 46 common seconds qualified at both counts, 10 /
12 / 12 / 12 by view. The four-run intersection trims one more
second than either two-run intersection. All 5951 intervals missed
16.667 ms. The two middle lines do not use the same fight replay.

| Slot 1 | Intervals | FPS | Mean / p95 / p99 / worst interval ms | Swap mean / worst ms |
| --- | ---: | ---: | ---: | ---: |
| A1 050703 | 1526 | 33.18 | 30.143 / 36.453 / 39.717 / 43.074 | 13.387 / 20.713 |
| B1 051008 | 1463 | 31.84 | 31.404 / 37.131 / 40.365 / 47.035 | 14.550 / 22.160 |
| B2 051313 | 1441 | 31.34 | 31.904 / 39.325 / 42.085 / 47.394 | 14.986 / 24.428 |
| A2 051620 | 1521 | 33.05 | 30.258 / 36.001 / 38.401 / 41.562 | 13.191 / 22.032 |
| A combined | 3047 | 33.11 | 30.200 / 36.216 / 39.292 / 43.074 | 13.289 / 22.032 |
| B combined | 2904 | 31.59 | 31.652 / 38.386 / 41.488 / 47.394 | 14.766 / 24.428 |

**Measured** 46 host samples per run at AC, 15 W, at most 59 °C,
no swap space used. In order, CPU 1.63 / 1.64 / 1.66 / 1.63 cores,
mean process RSS 584.55 / 585.83 / 587.50 / 586.31 MiB. At the nearest
sample to `ready`, anonymous RSS rounded down to 275 MiB all four
times. In the previous comparison the corresponding values were
248 / 275 / 276 / 250 MiB. Some of the footprint predates combat.

**Derived** intervals regressed by 4.8% in aggregate. The change
inside Main::Swap 0x0040D4D0 was +1.477 ms and outside it about
−0.025 ms. The largest differences moved from return50 and reverse50
in the first pair (+3.51 and +3.45 ms) to front in the second
(+5.22 ms). **Unverified** cause. Swap includes rendering and waiting.
Neither the speedup against the original nor shorter individual loops
proves an improvement over the existing plugin. Check work submitted
per view and alternate the new code within a single fight.

### Which operation occupied the long frame, 2026-12-29

**Measured** same 1280×800 desktop script 606185d3e086c3fc, exclusive
slot, 50-target fixture dcb7b098fd14fe93, timer DLL 1e33ee5
2c2a49dad7f08aeb. In 053133-slot1 all routes and fixes were off.
INI faf308f3cd3b17e0 with the 48 entry timers from
obng-measure-crossing-step.ini, F2 replaced by
`00677EC0 83EC24558BE9 high` to leave Main::Swap 0x0040D4D0
available to the frame observer. All 48 installed. Watched
frame:UpdateStep at 0x0040D800 above 45 ms. This instrumented run
counts no speedup. It reached all marks and failed only on the absent
headset lines.

**Measured** in the two earlier originals 041056 and 045538 the
worst intervals at 50 came 75.635 and 69.650 seconds after wave50,
104.837 and 102.583 ms respectively. The enclosing host samples
recorded no physical reads by the process. In 053133 the longest
interval between return50 and check50 was 108.577 ms at 75.670 s
after wave50, 14.661 s into reverse50. The timed step ended at tick
683045505853 within 0.002 ms after its Swap. Both counters were 50.

| Elapsed time in that step | ms |
| --- | ---: |
| Main::OnIdle 0x0040D800 | 108.561 |
| AudioManager::UpdateAudio 0x006AE860 | 65.444 |
| ProcessLists update 0x00678510 | 18.014 |
| Of which UpdateHighList 0x00677EC0 | 17.614 |
| Swap 0x0040D4D0 from the frame observer | 16.303 |

**Measured** an earlier 87.820 ms interval at wave50 +0.198 s spent
75.681 ms in the audio update. At that moment only seven actors
were counted. **Derived** a long individual audio update can dominate
a fight even if audio is small on average. **Unverified** the exact
work in the long intervals from the two runs without timing hooks.

### Switching the palette and reference loops in the same fight, 2026-12-29

**Measured** 053440-slot1, same exclusive desktop fight, script,
1e33ee5 build and observers as 051008. On top of 71e5cabd9321a055,
set ActorUpdateStats=0, PaletteRowsAlternate=1, CellAnimPrefetchAlternate=1
and one-second timer summaries. No Timed functions. Completed with
only the desktop headset check missing. Active and player-target
counts stayed at 50 throughout return50 to check50. The 174 boundaries
reported for both routes had identical states and were at most
0.0368 ms apart. Cutting by either route gave identical endpoints.

**Measured** use pairs.py with `return50:reverse50 PaletteRows -
--also reverse50:front --also front:rear --also rear:check50
--skip-after 3 --allow-missing-eyes`. 27 adjacent pairs, one unpaired
period dropped at the end of each view.

| Joint mode | Intervals | Mean / p95 / p99 / worst interval ms | Missed 60 Hz |
| --- | ---: | ---: | ---: |
| Off | 830 | 30.0520 / 37.2771 / 40.0931 / 44.1747 | 830 |
| On | 835 | 29.7204 / 36.4279 / 38.8358 / 61.0625 | 835 |

**Measured** equal weight per pair, 30.3235 to 29.9322 ms, difference
−0.3913 ms with standard error 0.2372, 19 of 27 lower. Swap changed
by −0.2071 ms (SE 0.1411), outside by −0.1842 (SE 0.1541).
The 61.0625 ms interval was 4.566 s into return50, 27.0542 ms in
Swap, 34.0083 ms outside. **Derived** this comparison fails to
reproduce the average slowdown in the branch comparison. The
variation and worse maximum preclude a frame time claim.
**Unverified** the effect of other differences between the builds
and the influence of scene variation.

### Two music transitions inside the audio update, 2026-12-29

**Read** 1.2.0416, independently AudioManager.cpp PC1.2.1.
MediaUpdate 0x006AD030 builds graphs at 0x006ADD56 and 0x006AD806
among other paths. Both call the import at 0x00A283C8 with context
1 and then the graph's vtable slot +0x34 (0x006ADD91 and 0x006AD836).
The event poll at 0x006AD999 stops a track for codes 1 through 3 at
0x006AD9AF and releases the event parameters at 0x006AD9CD.

**Measured** same 1e33ee5 build and arena conditions as 053133.
Ten-second summaries. Kept only the main step and audio update
timers with a 70 ms step threshold. A 053812-slot1 used MusicGraph=1
with all routes off (c524fc614cd1aeb0). B 054119-slot1 used only
MusicAsync=1 (07bdcf3c6aca40cb). The graph diagnostic and the
existing worker route use the same seven sites and are mutually
exclusive. Both completed, only the headset lines absent. The
counters rose from 24 / 23 to 50. Identical spawn, separation
14.94 to 16.77 game units across later marks.

| Original operation inside A | First battle track | Next battle track |
| --- | ---: | ---: |
| Time from wave50 to step end, seconds | 0.198 | 68.154 |
| Site | 0x006ADD56 | 0x006AD806 |
| Graph creation / RenderFile, ms | 1.295 / 66.540 | 0.386 / 61.353 |
| RenderFile end tick | 686286158383 | 686965458709 |
| Audio 0x006AE860 / step 0x0040D800, ms | 74.682 / 84.552 | 65.490 / 100.822 |
| Interval / Swap, ms | 85.944 / 6.035 | 100.842 / 14.127 |
| Active and targeting | 6 | 50 |

**Measured** both graph calls ran on thread 372. The second returned
36.412 ms before the long interval ended. In B both battle graphs
reported successful builds on the worker, 80.3 / 65.1 ms, state
running after 81.2 / 66.5 ms. Five worker builds, no failures or
worker waits. Different tracks in the two runs. Across all complete
timer summaries A observed 10558 audio updates, mean / maximum
0.2136 / 74.683 ms, B 10707 at 0.1913 / 6.908 ms. This includes
startup and lighter sections. In A another 79.099 ms interval at
wave50 +74.450 s contained only 3.262 ms of audio.

**Measured** matched.py, all 48 common seconds at 50 active and
targeting. A 1196 intervals, mean / p95 / p99 / worst
40.089 / 53.865 / 61.271 / 100.842 ms. B 1171 intervals,
40.901 / 53.435 / 59.848 / 69.757 ms. Every interval missed 60 Hz.

**Derived** DirectShow graph setup accounted for most of the
largest observed audio updates. The worker removed the corresponding
main-thread spike here. It delays actual playback. No gain in mean
frame time and no credit to a new route. **Unverified** perceptual
timing, the exact source of the other long intervals, or how often
a change of track explains them on Windows.

### Rechecking the comparison inputs, 2026-12-29

**Measured** on the saved controls of the original and 1e33ee5
using the [comparison check](../tools/bench/frames/README.md#check-a-comparison-against-the-original).
The original and OBNG pair 041056 / 041403 passed without the
optional arena check. This fixture predates b6f5df9 and lacks
the later dispatch tick and expected count fields. Their absence
prevents an independent dispatch check with the new reader.

**Measured** the four runs including 045233 / 045538 failed the
new host continuity test. In 045538 there was a 2.309328 s gap
from tick 660692328475 to 660715421755 in the one-second Linux
host samples, starting 1.633 s after there and ending 49.143 s
before return50. The longest gap touching return50 through check50
was 1.004 s. **Derived** continuous power and memory telemetry
over the full script is unavailable. The gap is outside the 47
seconds used above and does not change the separate frame trace.

## A larger battle with 64 player targets, 2026-12-29

**Measured** on Steam Deck, [same interior fixture](#a-full-player-targeted-interior-fight-on-deck-2026-12-29)
and control settings as the 50-actor comparison, OBVRHarnessTall,
1280×800 desktop, sound on, both exclusive, no SteamVR.
The [64-actor script](../tools/bench/frames/README.md#require-an-exact-player-target-count)
5f4b0714b3173210 adds two groups of seven at distance 380. The
turn names still end in 50. OBNGArena dcb7b098fd14fe93 at b6f5df9,
`OBNG_ARENA_WAKE=64`. One prompt per actor. No later correction.
Both use [OBNGFrames FR02](../tools/bench/frames/README.md#compare-submitted-scene-load-during-a-desktop-fight)
077f4a50416a0941 at 9162801. This records four additional
accumulator fields for the ending Swap.

- A 063744, no OBNG.
- B 064051, 1e33ee5, DLL 2c2a49dad7f08aeb, checked full-rate
  INI 71e5cabd9321a055, no PathPoll override. This is separate
  from the earlier 50-target series and from the final DLL.

**Measured** [controls.py](../tools/bench/frames/controls.py)
0b0c8cd, AC and 15 W in both. Each script finished, with only
the absent headset assertion failing. Each event visited 298
references, found 64 and sent all 64 commands between wave50
and opening50. The console acknowledged none. Counts before
and after were 30 → 64 and 28 → 64. Both counters stayed
at 64 including the bracketing samples of all **47** common
whole seconds, 10 / 12 / 13 / 12 by turn. Run A alone had
one more second. Use matched.py with `--actors 64 --all-targeting
--by-view --allow-missing-eyes` and geometry.py with
`--actors 64 --within 5 --allow-missing-eyes` (2cd4099).

| Exposure | Arm | Frames | FPS | Mean | p95 | p99 | Worst | Mean Swap | Mean outside |
| --- | --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| All 47 s | A | 1167 | 24.85 | 40.249 | 51.864 | 58.304 | 63.102 | 16.478 | 23.771 |
| All 47 s | B | 1394 | 29.65 | 33.728 | 43.556 | 46.490 | 62.428 | 15.000 | 18.728 |
| Similar 2 s | A | 47 | 23.55 | 42.461 | 51.875 | 55.246 | 55.246 | 15.747 | 26.714 |
| Similar 2 s | B | 59 | 29.27 | 34.168 | 38.930 | 42.878 | 42.878 | 12.570 | 21.598 |

**Measured** all 2,561 intervals exceeded 16.67 ms. Both longest
intervals ended in front, at +13.241 s in A (19.345 in Swap and
43.757 outside) and +4.623 s in B (22.198 and 40.230). The longest
Swap took 27.476 / 27.544 ms. Sampled process CPU use averaged
1.57 / 1.63 cores, device busy 17.66 / 29.28%, RSS 553.12 / 606.99
MiB over 47 / 46 host observations. No process swap observed.

| Per-Swap mean | A | B | A similar | B similar |
| --- | ---: | ---: | ---: | ---: |
| Objects | 747 | 916 | 667 | 652 |
| Triangles | 643351 | 750492 | 556843 | 534536 |
| Batches | 1372 | 1601 | 1285 | 1259 |
| Triangles across passes | 1344211 | 1510010 | 1205885 | 1179059 |

**Derived** matching the opponent count and target does not fix
rendering work. Feet coincided at wave50, then diverged by 16.10
to 22.06 game units at the cuts. Only rear +3 and +5 s had positive
means within 5% of the smaller mean on every counter. Even the
time outside Swap alone averaged more than one 60 Hz frame for
each arm overall. These are elapsed times on the game thread.
**Unverified** CPU execution time inside each interval, equal
AI decisions, pixel cost, run-to-run variance and attribution
to any individual route. This larger fight has one order only.

### Where the 60 Hz budget went, 2026-12-29

**Measured** [geometry.py --budget](../tools/bench/frames/README.md#which-part-already-exceeds-1667-ms)
at b3c00e1, same 47 seconds and 64 opponents as above.
The unextended command reproduced the original report byte for byte.

| Run | Met | Sum only | Swap only | Outside only | Each part over |
| --- | ---: | ---: | ---: | ---: | ---: |
| 063744 original | 0 | 31 | 50 | 531 | 555 |
| 064051 OBNG 1e33ee5 | 0 | 227 | 215 | 566 | 386 |

**Derived** even holding just the time outside Swap fixed, 1,086
of 1,167 original intervals (93.06%) and 952 of 1,394 with OBNG
(68.29%) exceed a full 60 Hz budget. Inside alone, 605 and 601 do.
The two similar seconds included 47/47 and 58/59 outside misses.
A fight needs attention on both sides of that boundary. These are
bounds on the observed intervals, not a model of parallel execution.

## Checking the original, branch start and release candidate together, 2026-12-29

**Measured** [final matrix, configuration and build identities](../docs/engine-results-2026-12-29.md#reproduce-the-final-comparisons).
Six exclusive desktop runs in A B C C B A order. A is the game
without OBNG. B is 866c552, C is c735047. No PathPoll override,
no periodic OBNG summary. One arena stimulus, OBVRHarnessTall,
OBNGArena dcb7b098fd14fe93, OBNGFrames 077f4a50416a0941 and
script 606185d3e086c3fc. Same four turns as the earlier series.
Use [controls.py](../tools/bench/frames/controls.py) with
`--allow-missing-eyes --actors 50` then [geometry.py](../tools/bench/frames/geometry.py)
with the same options and `--paired --within 5`. Require both
counts to equal 50 across all six runs for the same whole second,
including both adjacent observations. Leave three seconds clear of
each turn. The tighter subset also requires the largest per-Swap mean
of each of four accumulator counts to be at most 1.05 times the
smallest across all runs. All four must be positive.

**Measured** all six scripts finished with only the three desktop
headset messages missing. The comparison check ba2cc3f exits 2.
In B2 the host sampler went 4.1759349 seconds without a reading,
ticks 745675653091 to 745717412440. That gap ends 0.689 s before
ready, 64.691 s before return50. The recorded inputs agree between
the first and last marks, with AC and 15 W in every sample there.
The longest spacing including both bracketing samples was 1.0222 s.
No claim of continuous startup coverage. The interrupted C run
071250 had no report and was replaced by 071427 with the same inputs.

**Measured** 46/46 common whole seconds at 50 active and 50 targeting
in all six runs. Assign intervals by the ending Swap in each open-left,
closed-right second, retaining the preceding Swap. Pool intervals
by build across the two orders. The last two columns before FPS
are averages over the time inside and outside the ending Swap.

| Run CET 20261229 slot 1 | Intervals | Mean / p95 / p99 / worst ms | Swap ms | Outside ms | FPS |
| --- | ---: | --- | ---: | ---: | ---: |
| A1 070333 | 1197 | 38.408 / 48.810 / 55.065 / 103.722 | 16.215 | 22.193 | 26.04 |
| B1 070640 | 1483 | 31.038 / 37.075 / 39.760 / 42.638 | 13.995 | 17.043 | 32.22 |
| C1 070945 | 1557 | 29.559 / 36.738 / 39.664 / 43.774 | 12.670 | 16.889 | 33.83 |
| C2 071427 | 1549 | 29.710 / 35.956 / 38.452 / 42.049 | 13.313 | 16.397 | 33.66 |
| B2 071733 | 1545 | 29.771 / 36.509 / 40.185 / 42.388 | 13.596 | 16.175 | 33.59 |
| A2 072043 | 1110 | 41.429 / 52.870 / 58.785 / 108.990 | 17.769 | 23.659 | 24.14 |
| A | 2307 | 39.861 / 51.098 / 57.425 / 108.990 | 16.963 | 22.899 | 25.09 |
| B | 3028 | 30.392 / 36.862 / 39.993 / 42.638 | 13.792 | 16.600 | 32.90 |
| C | 3106 | 29.634 / 36.409 / 39.227 / 43.774 | 12.991 | 16.643 | 33.74 |

**Measured** restricting the entire comparison to A1 C1 C2 A2
passes the full host check. Recompute the intersection, 47/47
seconds. A 2361 intervals, 39.806 / 50.967 / 57.425 / 108.990 ms
and 25.12 FPS. C 3175 intervals, 29.617 / 36.403 / 39.227 /
43.774 ms and 33.76 FPS. No 60 Hz hits.

**Measured** zero seconds pass the additional four-field 5% cut
in either comparison. Both return 2 from geometry.py. Even the
two runs of C alone matched just four of 47 seconds. The widest
separation between logged feet positions in the six runs rose
from zero units at wave50 to 10.82 at return50, 22.29 at front
and 26.67 at rear. The front screenshots in A1 and C1 also show
different actor positions and blood effects. Per-Swap averages
in the six-run intersection appear beside disjoint 60 Hz misses
from `--budget` below.

| Arm | Objects | Triangles | Batches | Pass triangles | Sum only | Swap only | Outside only | Both |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| A | 750.70 | 640160 | 1388.46 | 1347708 | 97 | 172 | 990 | 1048 |
| B | 789.30 | 657647 | 1421.29 | 1368298 | 1521 | 165 | 1179 | 163 |
| C | 726.55 | 618362 | 1331.57 | 1292607 | 1665 | 65 | 1279 | 97 |

**Measured** all 8441 intervals missed. The worst A1 and A2 intervals
were in reverse50 with 89.290 and 92.766 ms outside Swap. Across
the same combat seconds host samples numbered 92 / 92 / 91.
Mean process CPU usage in cores 1.587 / 1.643 / 1.638 and mean
RSS 551.81 / 589.56 / 586.36 MiB. Peak RSS 569.85 / 597.70 /
597.44 MiB. Mean device busy 15.92 / 24.12 / 25.23%. Zero VmSwap.

**Measured** entry.py separately recorded first full counts 2.084
to 2.169 seconds after wave50. Counts then held through the opening.
Worst intervals in the first three seconds in order were 87.384 /
31.972 / 31.719 / 28.783 / 32.611 / 91.023 ms. Across seconds 3–9,
worst by arm 36.926 / 29.529 / 27.550 ms. Keep these out of the
turns above.

**Derived** C was faster on average than A in both orders. Relative
to B it had 6.3% fewer batches, 6.0% fewer triangles per Swap,
a 0.758 ms shorter mean and a 1.136 ms longer worst frame. The B/C
difference is not attributable to the new code on this evidence.
Retain the earlier 1e33ee5 regression as a separate observation.
C exceeded 16.67 ms outside Swap alone on 1376/3106 intervals
(44.30%). Optimizing only Swap cannot bring this workload to 60 FPS.
**Unverified** the cause of the two long A stalls in this series.
