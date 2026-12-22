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

## Current main, and the scene pass by stage

**Measured.** Four runs, 2026-12-22, all PASS: `combat-road-fifty-hold-20261222-`
160409 and 164744 (main 594b3f2 with the census, DLL 528e68515236df49), 161226
(scene stages), 162126 (shader slots). All use the installed Linux INI
(65e2bb901d5bf5e9), LightListIndex=1 and AssetOptimizer=0 included, the two scene runs with timers added. The game
now loads about six seconds faster, so the capture began inside the early window. That window
is left out on both sides, and `combat-vr.txt` starts the capture ten seconds
earlier from now on.

Main against the state before it (135726, 140215), work of the four remaining
windows: 16.50 -> 16.74 ms, p99 20.34 -> 21.00, worst 23.54 -> 38.83, one frame in
160409's late window. The runs of one build differ by up to 1.7 ms in a
window, so no change is established. Every frame still misses the 90 Hz beat.

Run 161226, exclusive ms a frame, the mean of the four windows:

| Stage | ms | Calls |
|---|---:|---:|
| Whole-geometry draws (plain) | 2.51 | 889 |
| Lists | 1.32 | 831 |
| Partitioned skins (skin) | 0.96 | 249 |
| Records | 0.60 | 1 362 |
| Cull walk | 0.58 | 6 |
| Driver, alpha, finish, shape, other | 0.32 | |
| Scene | 6.29 | |

- Run 162126 splits the plain draws further (2.70 ms there): geometry 0.65,
  setup 0.30, programs 0.28, update 0.14, transforms 0.13, the other slots
  0.08. The remaining 1.1 ms are outside the shader slots, the device calls
  included. The packs of volatile geometry are down to 0.17 ms.
- The lists cost the same in every heading (1.31 to 1.33 ms). **Derived:** scenery,
  not fighters. RenderPassList holds the five batch renderers, and samples with
  one of them on the visible stack are 0.41 and 0.46 ms, a lower bound (grass,
  transforms, branches, shadow lights, alpha test). Instancing's flushes are 0.3 ms.
- Sampler, runs 160409 and 164744, `return50` to `check50`: of 6.94 and 6.57 ms in
  the pass D3D9.DLL has 1.64 and 1.60, OBNG.dll 1.36 and 1.30. OBNG's largest
  function is the eye switch (0.28), then the culler's `DecideDraw` (0.16) and
  `RouteDrawPrimitive` (0.12). No engine function reaches 0.2 ms.

**Derived.** Drawing is the largest part of the frame without a largest
function, as [in the harbour](render-thread-hardware-profile.md). A leaner draw
path was put at 0.5 to 1 ms there. Against a gap of 5.6 ms that is no lever by
itself, and at 45 fps it does not show. Fewer draws, or the preparation on
another thread, would be the structural changes.

## The head turn's bounds

**Read.** `BSFaceGenNiNode::UpdateDownwardPass 0x0055D4C0` turns the head bone
and has `BSBipNode::UpdateNodeButSkip 0x0047CA90` (its only call, at 0x0055D78B)
update the bone's other children. Each update ends in `NiNode::UpdateUpwardPass
0x00709EC0`, which merges the bounds of every node up to the scene's root again.
`[Route] HeadTurnBounds=1` runs that pass at most once, and not at all inside
OBNG's skeleton run, which rebuilds those bounds itself.

**Measured.** Four runs, 2026-12-22, all PASS: `combat-road-fifty-hold-20261222-`
174133 and 175436 (HeadTurnBounds=2, the game's own way), 174554 and 175015
(HeadTurnBounds=1); one DLL (46f443bfe96b1242, census build), the installed INI
otherwise. From the samples between `wave50` and `check50`, per frame:

| | the game's way | routed |
|---|---:|---:|
| merging bounds, all callers | 0.456, 0.495 ms | 0.237, 0.275 ms |
| of it under the head turn | 0.227, 0.261 ms | 0.030, 0.026 ms |

The whole frame does not show it: 15.71 -> 15.79 ms of work, p99 19.32 -> 19.71,
45 fps on both sides. The five windows go from -6.5 % to +6.2 %, the spread of
the fight. The longest frame is 45.4 ms routed and 41.3 ms the game's way, the
latter outside the windows; the 37 samples of the 45.4 ms frame lie in no one place.

**Measured.** Three flights over cell borders with the route on (runs
`obng-profile-ic-flight-quiet/20261222-175939`, `-180324`, `-180707`) reached
their end without a crash: 450 turns in the last five seconds, 0.76 us each, no
upward pass. That is a check because `AttachBoundBatch`, which also leaves
upward passes out, crashed in two of five such flights. Three flights do not
rule out a rare crash. The route is off in `plugin/OBNG.ini` and not in the
player INI.

## The search for a node by name

**Read.** `NiNode::GetObjectByName 0x0070AC00` compares its own name, then asks
each child through its vtable (+0x58); `NiAVObject::GetObjectByName 0x007073F0`
is the leaf's version. No other class has one of its own. `Actor::ProcessTracking
0x00603500` alone searches three bones per actor per frame, before it asks
whether the actor is visible. `[Route] NodeByName=1` does the same walk in one
function, without the virtual call per node, and remembers nothing between
searches.

**Measured.** With NodeByName=2 (the game decides, OBNG is compared), run
`combat-road-fifty-hold-20261222-190907`: 124,087,904 searches, 0 different. A
child node's own search counts as one, so this is not the number of callers.

**Measured.** Four runs, 2026-12-22, all PASS: `combat-road-fifty-hold-20261222-`
191539 and 210042 (NodeByName=0), 200947 and 205621 (NodeByName=1); one DLL
(f7c405c60e2ac41e, census build of 34a6b7c) and the installed INI otherwise. From
the samples between `wave50` and `check50`, per frame:

| | the game's way | routed |
|---|---:|---:|
| NiNode's search | 0.215, 0.255 ms | - |
| NiAVObject's search | 0.119, 0.134 ms | - |
| OBNG's walk | - | 0.258, 0.313 ms |
| together | 0.334, 0.389 ms | 0.258, 0.313 ms |

That is 0.08 ms less, a fifth of the search. The whole frame does not show it:
16.30 -> 16.71 ms of work, p99 20.87 -> 20.94, 45 fps on both sides. The two runs
of the game's way are 1.4 ms apart, and all five windows read 1.3 to 3.8 % more
with the route, so these runs show neither a gain nor rule out a small loss.
**Derived:** most of the cost is reading the nodes, which the route still does;
more needs fewer searches (keeping the bones found), not a faster one. The route
is off in `plugin/OBNG.ini` and not in the player INI.

## Repeat

    COMBAT_VR=1 COMBAT_PLUGIN_DIR=<package> python3 tools/run-with-windows-mods.py -- \
      bash tools/viblivion/combat-run.sh classic-no-walkers fifty-hold
    python3 tools/viblivion/vr_ab.py <A run> <B run> <B run> <A run>

The packages need the census (`step-tail.sh --census`). `COMBAT_EYES=1` adds
both eyes' pictures, not for timing.
