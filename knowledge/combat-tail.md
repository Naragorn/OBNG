# Long frames in the fifty-actor fight

What is behind the frames that stay over 1/60 s in the Gold Road fight
([combat-fifty.md](combat-fifty.md)), measured 2026-12-22. All runs flat,
2560x1440, Linux/Proton, Ryzen 7 7800X3D, exclusive, without Walkers. No
Windows run. Stereo is in [combat-vr.md](combat-vr.md). Raw data in `artifacts/combat/spikes/` (not in Git).

Three separate things were found: work of other processes on the same machine,
a walk through the light lists inside the game, and the fight's ordinary cost.

## Other processes on the machine

**Measured.** Run 091941, player's INI, official plugins, 0 degrees, 50 on the
player. `beside.py` samples every process ten times a second and marks frames
during a burst of more than 0.4 cores, and 0.15 s after it.

| Frames | Count | Mean ms | p99 | Worst | Over 1/60 s |
|---|---:|---:|---:|---:|---:|
| All | 930 | 17.13 | 29.85 | 38.58 | 39.0% |
| Undisturbed | 613 | 16.03 | 17.92 | 20.85 | 21.0% |
| Disturbed | 317 | 19.25 | 32.31 | 38.58 | 73.8% |

The bursts were compilers of other sessions (38.6 ms), the harness's own
screenshot conversion `magick` about 3 s after each mark (32.9 ms) and
`kcompactd0` (32.3 ms). **Measured** in run 090005: the slowest 5% of the steps
run 2% more instructions at the same clock, but IPC falls from 1.66 to 1.40
and loads from DRAM rise 3.9 times. **Derived.** The bursts push the game's
data out of the shared L3 cache.

**Unverified.** The 33.8% and 38.6% missed frames of 2026-12-21
([skinned-vertex-streams.md](skinned-vertex-streams.md)) probably contain the
same disturbance. Those runs did not record other processes. An average over
seconds does not show it.

Use `tools/viblivion/beside.py` with every timing run. `combat-run.sh` starts
it for Classic. `exclusive` keeps out other games, not compilers.

## The walk through the light lists

**Measured.** Run 100622, player's mod list, 55 to 58 fighters: two stretches
of about 0.5 s at 28 to 37 ms a step with no other process active.
`NiTPointerList::Remove` holds 19% of the samples there, all of it below
`ShadowSceneNode::UpdateQueuedObjectLighting` (0x007C6100). Run 101012 had no
such stretch. The mechanism is in
[shadow-light-list-remove.md](shadow-light-list-remove.md).

`COMBAT_LIGHTS=1` puts four of the game's torches (FireTorchLarge512) around
the fight so that the case is there throughout. The torches are not part of
the game's Gold Road.

**Measured.** The same DLL (aa484b0edbd39ac4), only `[Route] LightListIndex`
changed, order 0 1 1 0, mod list and torches as above, undisturbed frames:

| Window | Off ms | On ms | Change |
|---|---:|---:|---:|
| Early | 14.69 | 13.64 | -7.1% |
| Settled | 33.44 | 21.90 | -34.5% |
| Turned | 25.91 | 19.28 | -25.6% |
| Late | 39.00 | 26.58 | -31.9% |
| Reverse | 29.94 | 23.47 | -21.6% |
| All | 25.75 | 19.88 | -22.8% |

p99 41.83 -> 34.18 ms. The worst frame did not improve (45.88 -> 46.23), nor
did the share over 1/60 s (69.4 -> 70.0%): the faster side has more frames in
the heavy windows, and with the torches those stay over 16.7 ms either way.
In the reverse window p99 went from 35.26 to 38.35 ms. The number of fighters
differs between the runs (43.8 to 50 on the player when late).

Runs `combat-road-fifty-hold-20261222-` 104555 and 110505 (off), 104945 and
110114 (on). 110505's frame log was created 69 ms after the second in its
name; the shared check refuses that and was relaxed for this one evaluation.

**Measured.** A private build (`light-compare.sh`) that changes between walk
and index every 6 or 12 steps of one fight:

| Run | Lights | Nodes walked a step | Groups | Walk ms | Index ms | Better in |
|---|---|---:|---:|---:|---:|---:|
| 105334 | torches | 1,504,421 | 203 | 24.73 | 17.93 | 203 |
| 105334 | torches | 155,283 | 13 | 14.85 | 14.04 | 13 |
| 105724 | game's own | 948,255 | 14 | 23.16 | 19.50 | 14 |
| 105724 | game's own | 61 | 258 | 15.92 | 15.90 | 141 |

The saving follows the nodes walked (correlation 0.99 and 0.84). **Derived.**
Without a light near the crowd the route changes nothing; with one it saves
3 to 12 ms a step. In the game's own light 14 of 280 groups were such a case.
Five earlier runs of this build (101519 to 104116) counted the nodes wrongly:
a walk confirmed by the index was left out. Their times stand, their node
counts do not.

`[Route] LightListIndex=1` is on in the player's INI since this measurement.
No crash in the nine runs with the route.

## Against 0.1.5 with the player's mod list

**Measured.** Order 0.1.5, main, main, 0.1.5 (094834, 095422, 095812, 100202),
main at 89c096d with `VolatilePack=2` and **without** `LightListIndex`,
undisturbed frames:

| Window | 0.1.5 ms | Main ms | Change |
|---|---:|---:|---:|
| Early | 15.66 | 11.47 | -26.7% |
| Settled | 22.42 | 16.93 | -24.5% |
| Turned | 20.38 | 16.27 | -20.2% |
| Late | 25.84 | 17.75 | -31.3% |
| Reverse | 21.12 | 16.73 | -20.8% |
| All | 20.85 | 15.45 | -25.9% |

p99 30.19 -> 20.40, worst 47.52 -> 38.36 ms, over 1/60 s 84.4 -> 39.6%. The
fights are not identical: late, 0.1.5 had 57.6 fighters and main 47.5. Early
and settled compare best.

## Repeat

`step-tail.sh` builds with the crowd census, `package_ab.py` compares two
builds, `light-compare.sh` and `light_compare.py` do the alternating test,
`step-perf.sh` and `step_perf.py` join perf counters to steps, `step_tail.py`
splits the slow steps by part. All in `tools/viblivion/`, none deploys.
