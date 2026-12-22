# The fifty-actor fight in stereo

The Gold Road fight of [combat-fifty.md](combat-fifty.md) in OBVR's single-pass
stereo, 2026-12-22. Linux/Proton, Ryzen 7 7800X3D, stand-in Dream Air
(4036x3376 an eye, 90 Hz), no SteamVR, player's mod list, no Walkers, sound
off, exclusive runs. **Unverified.** Windows, SteamVR and a real headset.

A frame's work is what lies between two of OBVR's pose waits. The budget at
90 Hz is 11.11 ms. Frames beside a burst of another process are left out
([combat-tail.md](combat-tail.md)).

## 0.1.5 against the current state

**Measured.** Order 0.1.5, current, current, 0.1.5, all four PASS. Runs
`combat-road-fifty-hold-20261222-` 135259, 135726, 140215, 140642. Both sides
are census builds: 0.1.5 with its player INI, main at 89c096d (DLL
aa484b0edbd39ac4) with the installed Linux INI: VolatilePack=2,
LightListIndex=1 and the five combat settings on. The DDS cache of the
installed DLL is not in it, and that INI has it off.

| Window | 0.1.5 work ms | Current work ms | Change | 0.1.5 fps | Current fps |
|---|---:|---:|---:|---:|---:|
| Early | 17.69 | 14.72 | -16.8% | 44.9 | 45.0 |
| Settled | 21.70 | 17.33 | -20.2% | 38.9 | 44.9 |
| Turned | 16.71 | 16.19 | -3.1% | 45.0 | 45.0 |
| Late | 20.03 | 16.20 | -19.1% | 42.8 | 45.0 |
| Reverse | 17.56 | 16.43 | -6.5% | 44.7 | 45.0 |
| All | 18.71 | 16.21 | -13.3% | 43.2 | 45.0 |

p99 25.57 -> 20.25, worst 31.03 -> 23.54 ms. Every frame of both sides missed
at least one beat, so the game runs at 45, and 0.1.5 below it in its heavy
windows (35.9 fps when settled in 140642). The two 0.1.5 runs differ by 3.2 and
3.7 ms in the turned and reverse windows; the change there is not established.

## Where the time goes

**Measured.** Run 143339, the current code with the step timers, mean of the
five windows, ms a step. The pose wait (6.78 ms) is taken out.

| Part | ms |
|---|---:|
| Drawing the scene | 6.55 |
| Present | 1.22 |
| Rest of the render frame | 0.76 |
| Actors: skeletons | 1.78 |
| Actors: detection, combat, movement and the rest | 3.20 |
| Cell animation, animation, scripts, rest of the step | 1.89 |
| All | 15.40 |

**Measured.** Sampler, runs 135726 and 140215 from `return50` to `check50`:
of 6.03 ms in the scene pass 2.26 are in the engine, 1.43 in D3D9.DLL (DXVK)
and 1.22 in OBNG.dll. In Present 1.30 of 1.81 ms are in OBVR.dll, spread over
many places (no 16 bytes hold more than 4%).

**Derived.** Present's share is OBVR's own work and not a spin on one
instruction. No single part closes the gap of about 5 ms. Skeletons on other
threads could take at most 1.8 ms off, and drawing is the largest part.
OBVR's 1.3 ms in Present is a finding for OBVR.

**Read.** Run 143807's eye pictures show the fighters in both eyes at
`return50`.

## Repeat

    COMBAT_VR=1 COMBAT_PLUGIN_DIR=<package> python3 tools/run-with-windows-mods.py -- \
      bash tools/viblivion/combat-run.sh classic-no-walkers fifty-hold
    python3 tools/viblivion/vr_ab.py <A run> <B run> <B run> <A run>

The packages need the census (`step-tail.sh --census`). `COMBAT_EYES=1` adds
both eyes' pictures, not for timing.
