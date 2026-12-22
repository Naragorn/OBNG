# OBNG 0.2.0 Beta 1 against 0.1.5 in combat

> Beta 1 was dropped on 2026-12-22 (Nadi). Its branch `codex/release-0.2.0-beta1`, build folder and packages are
> deleted; the combat changes are on `main` and go into 0.2.0. The numbers below stay as a record, the rebuild steps
> no longer work. `tools/viblivion/combat-census.sh` needs another base build before it runs again.

**Read.** The beta candidate `5bced45` starts at `v0.1.5` (`62f3728`)
and brings in the combat changes through `ee362f5`. It retains the stable
rendering and asset code. The only player settings added are
`PeriodicAllies`, `CombatJoin`, `CombatActive`, `CombatLookup` and
`CombatStop`, all 1 in [Route]. The optional DetectionCache and guard
experiment remain off. See the [event measurements](combat-events.md)
and [exit measurements](combat-exits.md#stopcombat-ally-route) for the
earlier component checks. The exit-stage reduction in those tests
cannot be used as a whole-frame speedup.

## Release inputs

**Measured.** The isolated candidate passed 107 engine and 75 plugin
tests with the 32-bit build and the package checks. Extract both ZIPs
and pass their DLL and INI unmodified. SHA-256 prefixes follow.

| Package | ZIP | DLL | INI |
|---|---|---|---|
| A, 0.1.5 | `5252f584e8ca58d5` | `75457489b06cf933` | `57f2f10b94718d7c` |
| B, 0.2.0 Beta 1 | `2acf20c397ec4a64` | `18666e95315c52bd` | `2f72a33ba485cb5d` |

**Measured.** 2026-12-20, Gold Road `exits` script `5b09a82f47a6b9fd`
and OBVR.dll `8bc039e9cb9f4050`, OBVRHarnessTall, Ryzen 7 7800X3D,
RTX 4090, Linux/Proton, 2560×1440, audio off, no SteamVR. All timings
exclusive, full settings without `--light` to preserve the rendering
load. Flat mode disables OBVR stereo. The runner returned 1 for the
missing simulated headset eye textures, refresh rate and IPD in the
flat logs. This was its only failure in each retained measurement.
The scripts finished. The two DLLs and INIs matched their respective
packages in the slot summaries. OBNG.log confirmed all five settings
active in B. No combat timing probes were used.

**Read.** Raise the player combat limit to 200 in the test session.
Use cumulative waves of 10, 25, 50, 100 and 150 spawns. The last two
batches each include five Legion guards. Sample MangoHud frames from
+5 to +15 s after each wave, before enabling the debug text. PC/total
is the last check picture's count fighting the player / in combat
overall. A checkpoint cannot establish the count throughout a window.
The exit column is the longest frame ending in the first two seconds
from the sweep mark at +22 s. It includes the console command
`player.StopCombatAlarmOnActor` and any other work including captures.
It is not a timer around the function. All timings in ms.

## Maskar enabled and Walkers disabled

**Measured.** Player mod list with OblivionWalkers.esp and the five
Walkers controls disabled only in the slot. Maskar at 24. ABBA, same
load, settings, save and commands. Capture IDs are the time part of
`combat-road-exits-20261220-HHMMSS-no-walkers`.

| Run | PC/total | Last wave frames | Mean | p99 | Worst | Exit max |
|---|---|---:|---:|---:|---:|---:|
| A 212337 | 95/102 | 113 | 87.804 | 190.697 | 271.292 | 591.137 |
| B 212644 | 95/101 | 168 | 59.326 | 174.227 | 277.707 | 109.507 |
| B 212951 | 96/105 | 163 | 61.218 | 193.031 | 261.872 | 108.836 |
| A 213741 | 94/101 | 145 | 69.185 | 188.354 | 194.378 | 91.938 |

**Derived.** Pool the two equal-duration windows for each version
by total frame time divided by total frames. FPS = 1,000 / mean ms.
Worst is the single longest measured frame in either window.

| Spawns | Mean A → B | Worst A → B | FPS A → B | FPS change |
|---:|---:|---:|---:|---:|
| 10 | 9.79 → 9.34 | 18.98 → 19.67 | 102.2 → 107.0 | +4.7% |
| 25 | 17.76 → 15.05 | 32.75 → 26.49 | 56.3 → 66.4 | +18.0% |
| 50 | 29.89 → 26.24 | 48.56 → 41.50 | 33.5 → 38.1 | +13.9% |
| 100 | 42.87 → 41.90 | 59.16 → 55.56 | 23.3 → 23.9 | +2.3% |
| 150 | 77.34 → 60.26 | 271.29 → 277.71 | 12.9 → 16.6 | +28.3% |

**Derived.** At 150 spawns both orders favored the beta on mean
frame time, with 22.1% less time per frame pooled. The worst frame
during the fight was 6.4 ms longer. The exit peak fell in one pair
and rose in the other. The 50-spawn means also changed direction.
A 2.3% difference at 100 spawns is small relative to run variation.
No consistent improvement in every wave or in the worst hitch follows.

## Full player load including Walkers

**Measured.** The player series kept Maskar at 24 and Walkers at 2C.
All retained timings and both discarded runs reported the same 30
successfully loaded xOBSE DLL names. Capture suffix `-player`.
Compare the five checkpoint pictures visually before comparing
the numbers. Leave settings and script unchanged across both arms.

**Measured.** Excluded 214309-player (A) from the comparison. A body
filled most of the view at the checkpoints from 10 through 150,
unlike the open view in 214827-player (B). The render load was not
matched. At the final check A reported 94/105. A frame ran from
+14.345 to +15.158 s, lasting 812.964 ms. The usual window check
rejected the capture because the last frame ending before +15 s
ended too early. The time gap agrees with that recorded frame.
Including the crossing frame gave 75.972 ms on average, 812.964 ms
worst, 340.237 ms exit max. Keep this as an observation only.

**Read.** For the full player comparison use `--cover` on both
packages. It counts every complete frame that overlaps [+5,+15) s,
including a long frame crossing the end. Require consecutive MangoHud
timestamps to agree with the reported duration within 1 ms, both
edges covered and the final frame complete before the debug mark.
Applying the same definition to the four runs without Walkers as a
sensitivity check gave 12.88 → 16.59 FPS (+28.8%) at 150 spawns,
with the same worst frames.

**Measured.** 215737-player (A) also had an obstructed view. At the
last checkpoint 95/100, 94.112 ms mean, 275.150 ms worst, 488.224 ms
exit max. Both excluded runs had a dialog before the first wave and
roughly 1–3 units of horizontal camera offset instead of about 206.
The view check requires 200–210 units at each wave and check mark.
Both excluded runs fail at wave10. This is a measurement criterion
for this save. The cause of the dialog was not established.

| Open view | PC/total | Last wave frames | Mean | p99 | Worst | Exit max |
|---|---|---:|---:|---:|---:|---:|
| B 214827 | 95/109 | 169 | 59.572 | 174.526 | 187.403 | 138.969 |
| B 220324 | 95/100 | 184 | 54.705 | 72.655 | 74.595 | 102.054 |
| A 220856 | 95/107 | 129 | 78.091 | 162.941 | 234.085 | 462.851 |

**Derived.** The same A window is compared separately against each B
window. There is only one matched baseline, so the two differences
are not independent. At 150 spawns the FPS gains were 31.1% and 42.8%.
Mean frame time fell by 23.7% and 29.9%. Small fights showed no
reliable gain. At 10 spawns both B runs were slower. At 100 the change
ranged from −0.5% to +4.8%.

| Spawns | Mean A / B1 / B2 | Worst A / B1 / B2 | FPS A / B1 / B2 |
|---:|---:|---:|---:|
| 10 | 11.48 / 12.17 / 11.80 | 14.26 / 15.89 / 21.86 | 87.1 / 82.2 / 84.8 |
| 25 | 18.10 / 18.33 / 15.76 | 31.20 / 32.13 / 31.63 | 55.2 / 54.6 / 63.4 |
| 50 | 28.71 / 27.33 / 26.72 | 45.25 / 48.70 / 40.42 | 34.8 / 36.6 / 37.4 |
| 100 | 43.43 / 43.67 / 41.45 | 60.55 / 57.35 / 53.09 | 23.0 / 22.9 / 24.1 |
| 150 | 78.09 / 59.57 / 54.71 | 234.09 / 187.40 / 74.60 | 12.8 / 16.8 / 18.3 |

## Combat and reload smoke test

**Measured.** The extracted B build passed
[obng-combat-reentry](../tools/hand-scripts/obng-combat-reentry.txt),
20261220-215311-slot1, full player load, OBVR stand-in Beyond profile,
light mode. This is a behavior check only. The harness resolved
`{actor}` to 240C7D8D for both start commands and the stop command.
This reference was present before the spawn. Do not assume the target
was the newly placed actor. OBVR recorded 7 blows at the player between
engage and clear, 0 between clear and restart (9 s) and 9 between
restart and reload. The log shows the load command, reference reset,
hands back in the world and script completion. No crash entry. The
test does not attribute every blow to a named NPC.

```sh
python3 ../OBVR/tools/hand-script-run.py tools/hand-scripts/obng-combat-reentry.txt \
    --artifact-root "$PWD/artifacts/release/beta1-ai-check" --save OBVRHarnessTall \
    --headless --parallel --no-steamvr --headset beyond --light \
    --plugin "$pair/OBNG.dll" --plugin "$pair/OBNG.ini" --run-timeout 240
```

Check the actual console references and count `Parry: a blow at the player`
by mark in OBVR.log in addition to the script's expectations.

**Unverified.** Native Windows, a physical headset, SteamVR frame
timing, long play sessions, all load orders, individual guard and ally
decisions and save compatibility beyond the tested reload. The large
fights still exceeded an 11 ms frame budget. There is no measured
guarantee of eliminating combat stalls.

## Reproduction

Run from the OBNG main checkout. Build the isolated release branch
at `5bced45` with `bash tools/build-plugin.sh --no-deploy` and
`python3 -B tools/release/package.py --tag -beta1`. Use the original
0.1.5 ZIP from [GitHub](https://github.com/Naragorn/OBNG/releases/tag/v0.1.5).
Set `stable` and `candidate` to the ZIP paths. Extract to separate
folders. Set `pair` to the extracted OBSE/Plugins directory of the
current arm. The wrapper supplies the exclusive slot, resolution,
uncapped presentation, save, player settings and MangoHud. Inspect
each summary for any failure beyond the expected missing headset
metadata. Never accept a missing checkpoint or a changed camera.

```sh
COMBAT_PLUGIN_DIR="$pair" tools/viblivion/combat-run.sh classic-no-walkers exits
COMBAT_PLUGIN_DIR="$pair" tools/viblivion/combat-run.sh classic-player exits
python3 -B tools/viblivion/combat_release.py exits "$stable" "$candidate" "$a1" "$b1" "$b2" "$a2"
python3 -B tools/viblivion/combat_release.py --cover exits "$stable" "$candidate" "$fullB" "$fullA"
```

Pass slot capture directories in execution order. Each comparison
requires matching scenario, settings and OBVR, known package hashes,
and the expected route log for each arm. Do not mix the two load lists.
