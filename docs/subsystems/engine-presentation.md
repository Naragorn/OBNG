# Classic, Viblivion and optional Remastered presentation

Decision after 0.1.4, 2026-12-20. Keep shipping OBNG for the original game. Use the existing
private Viblivion fork for native x64 work. Keep its Vulkan renderer working throughout.
Keep Remastered separate. Neither Classic nor native play depends on Remastered.

[Master roadmap](../master-roadmap.md) · [Combat and actors](combat-and-actors.md) · [Engine jobs](engine-jobs.md)

## Viblivion roadmap

**Decision.** The [long-term engine](../master-roadmap.md#project-direction)
is native x64 based on the private fork. Continue supporting Classic in
parallel, with a possible transition to maintenance later. Review changes
from upstream and isolate generally useful fixes for possible upstream
submission. Keep OBVR a separate working product. The original suggested
effort split was 50% native development,
30% Classic and 20% shared research and rebuilds. It was a planning
estimate. No fixed allocation or retirement date for Classic was agreed.

**Read.** Local branch inventory on 2026-12-20. The [native notebook](../../knowledge/viblivion.md)
holds the run configurations, limitations and the fork's load fixes.

| Branch and revision | Purpose | Status |
|---|---|---|
| `main` · `cc38aed` | Fork baseline | Compare upstream changes against the branch being tested before integrating them. |
| `modlist-load` · `c71934e` | Plugin loading and save compatibility | Fixes exist. The complete player load still needs validation. |
| `vr-prototype` · `230a1f4` | Vulkan stereo and head pose | Prototype, with a stand-in runtime. |
| `vr-openxr` · `bb00a7d` | Native OpenXR | Linux reference for the combat builds. Head and image only. |
| `pr113-run` · `4e67e06` | Render thread and related changes | Experimental, separate from the reference build. |
| `pr115-local` · `dbea207` | Fixed simulation step and interpolation | Parked after poor results with the mod list. |

### Phase 1 — establish the comparison

[VR pixel cost, CPU work per eye and exact-depth grass](viblivion-pixel-cost-2027-01-02.md) · 2027-01-02

[Classic single-pass stereo and native Vulkan multiview](viblivion-multiview-2027-01-02.md) · 2027-01-02

[Third grass placement and indexed constant compatibility](viblivion-grass-placement-2027-01-01.md) · 2027-01-01

[Paired GPU profiles on desktop and XR](viblivion-gpu-paired-2027-01-01.md) · 2027-01-01

[Stereo views, grass raster controls and texture checks](viblivion-raster-2027-01-01.md) · 2027-01-01

[Grass scissor trials, matched draw costs and paired frame timings](viblivion-tiles-2027-01-01.md) · 2027-01-01

[Vegetation GPU costs per eye and 32-lane fragment groups](viblivion-wave-2027-01-01.md) · 2027-01-01

[Optional early and late fragment tests on the Deck](viblivion-depth-2027-01-01.md) · 2027-01-01

[Grass quad voting, leaf replays and four-frame GPU comparisons](viblivion-quads-2027-01-01.md) · 2027-01-01

[Precise sample counts, unchanged depth and the grass fog mismatch](viblivion-coverage-2027-01-01.md) · 2027-01-01

[Earlier grass and leaf alpha tests, image checks and invocation controls](viblivion-vegetation-2027-01-01.md) · 2027-01-01

[Fragment shader invocation counters and depth controls](viblivion-fragments-2026-12-31.md) · 2026-12-31

[Alpha comparison trial, colour and depth checks and reversed runs](viblivion-alpha-2026-12-31.md) · 2026-12-31

[Vulkan grass, leaf and scene pass measurements](viblivion-scene-2026-12-31.md) · 2026-12-31

[Native terrain and grass filters, GPU comparisons and paired timings](viblivion-geometry-2026-12-31.md) · 2026-12-31

[Merged render thread, paired OBNG comparisons and Vulkan diagnostics](viblivion-paired-2026-12-30.md) · 2026-12-30

[Deck Vulkan and OpenXR baseline, device loss and transfer audit](viblivion-audit-2026-12-30.md) · 2026-12-30

- **Done for flat play.** [Gold Road](../../knowledge/viblivion.md#gold-road-combat-2026-12-20)
  covers 0.1.4 and native idle, default and stress with 10–150 requested
  actors. The player load on Classic exposes additional work. Keep
  compatible data sets together and count actual participants. The
  [later package comparison](../../knowledge/combat-beta1.md) is Classic only.
- **Partial.** Record the fork and upstream revisions, review differences
  and retest after any integration. The combat overlay builder pins its
  inputs. Comparing branches or trying a PR does not complete synchronization.
- **Partial.** Audit ESP/ESM data, scripts, native DLLs and visual assets
  separately. **Read.** [Three local fixes](../../knowledge/viblivion.md#three-faults-fixed-in-the-private-fork-not-sent-upstream)
  cover plugin file line endings, missing spells on save load and an item
  removal event. Reproduce the exit crash and [mod failures](../../knowledge/viblivion.md#open-faults-with-the-mods)
  including script functions, repeated menus and pink skin. Record a
  representative save, load order and observable result per fix.
- **Open.** Repeat the native OpenXR check on real hardware. Confirm
  input, menu and load behavior, pacing, latency, session loss and exit.
  Track Windows separately. A simulated OBVR run exercises Classic.
  It cannot close this native milestone.

### Phase 2 — shared performance work

**In progress.** Continue independently testable work while Phase 1 hardware
and mod coverage remain open. The first targets were combat AI, skeletons,
animation and submission. Build shared C++ calculations for matching inputs
and separate adapters for object access. Classic retains xOBSE hooks, crash
fixes and compatible optimizations. Use the fork for changes to ownership,
data layout, memory management, worker scheduling and Vulkan.

- **Read.** [Local native overlays](../../tools/viblivion/combat_probe.py)
  exercise detection, periodic allies, event lookup, combat exits and
  animation experiments individually. A working overlay is evidence for its
  own build only. A combined native player build, integration in the fork
  and independent regression checks remain open. Preserve the Classic fallback.
- **Next.** Profile sight queries, isolate pose and bound calculations,
  then test worker batches, spatial indexing, animation evaluation and
  Havok ownership using the [job design](engine-jobs.md). Evaluate
  asynchronous streaming alongside memory use and loading stalls.
- **Measured.** The [render experiments](../../knowledge/viblivion.md#upstreams-open-pull-requests-113-and-115-2026-12-18-measured)
  support further testing of PR 113. In its market series the base ran at
  289–311 FPS and the experimental build at 392. PR 115 ran at 20 FPS
  with substantial node-state save cost. These were separate market tests.
  Repeat with matched camera, mod list, presented images, travel, combat
  and two eyes before promotion.
- **Deliverable.** For each candidate record the exact revision, ownership
  and fallback, correctness evidence and whole-frame result. Bring back
  portable wins that meet Classic's compatibility and verification rules.

### Phase 3 — a playable native VR platform

**Prototype only.** [OpenXR results](../../knowledge/viblivion.md#a-headset-through-openxr-2026-12-19-built-and-run-on-a-stand-in-runtime-not-in-a-headset-yet)
include 54,000 frames submitted to an unpaced stand-in. Real headset
operation and feature parity are open.

1. Complete runtime and platform handling, including tracking, input,
   controllers, hands, loading screens, menus, inventory and clean shutdown.
2. Port physical interaction, collision and full-body behavior. Exercise
   grabbing, combat and equipment through save/load and cell transitions.
3. [Vulkan multiview](viblivion-multiview-2027-01-02.md) now shares a
   world pass in the Linux harness. It remains optional. Verify the HUD,
   shadows, eye separation, frame tails and motion latency on hardware.
4. Inventory required OBSE scripts and native services. Port or replace
   required DLL functionality, including Oblivion Walkers, and compare
   gameplay on representative saves. An x86 DLL cannot run unchanged in
   this x64 process. Verify compatibility per feature and bug fix.
5. Before considering distribution, review reconstructed source and asset
   permissions separately. Public distribution of the fork is undecided.

## Presentation research

The Altar study has its own two phases. It is independent of the native
VR sequence above.

**Phase 1 — feasibility.** Investigate object creation and retirement,
FormID and asset mapping, ownership, movement and teleport callbacks,
animation, hits, cell streaming, Havok and Chaos responsibilities, and
direct accesses into game memory. **Read.** The [pairing study](../../knowledge/altar-pairing.md)
found enough evidence to stop a direct substitution on the tested fork.
**Measured, 2026-12-21.** A [recorded NPC](../../knowledge/altar-proxy.md)
appeared in Remastered through an existing retail reference. The
[live follow-up](../../knowledge/altar-live.md) moved that actor from
Viblivion combat while the retail clock held. Damage, physics, animation
and asset mapping remain open.

**Phase 2 — one-cell prototype.** Proposed. First replay a recorded
spawn, movement, teleport, equip, hit and unload trace in a test reader.
Then try an independent client with one interior, moving actor, sword,
door, pickup and ESP-added object. Apply the [decision tests](#decision-tests)
before extending to live world changes, weather, streaming or VR.

| Original option | Current decision |
|---|---|
| Replace the installed Remastered simulation through Altar | Direct substitution stopped. Live movement works for one existing pair. The retail game still resolves hits during freeze. Reopening conditions are below. |
| Build a separate UE5 client | Open research. Needs a scene and asset pipeline, materials, animation, landscapes and synchronization. Remastered asset support remains unverified. |
| Develop native Vulkan | Keep working throughout. Candidates include physically based materials, shadows, screen-space reflections, ambient occlusion, volumetric light and fog, vegetation, water, GPU-driven draws, GPU skinning and temporal upscaling. Measure quality and cost per eye. |

The [Maskar 5.0.7 Phase 0 study](../../knowledge/moo/README.md) concerns
the Remastered runtime specifically. Its proposed pilot tests two tile
queries (0151BF49 and 0151BF4A), original bytecode and quest data, then
a generated creature with gear, a visual update and save/load. Script
execution, asset pairing and native Viblivion support are separate tests.

## Proposed x64 architecture

Keep the gameplay, mod and simulation split. Choose one presentation path at startup.
The installed Remastered game is outside the proposed runtime. A new UE5 client would
need its own scene, animation and asset integration. Whether it could display any given
Remastered asset is a separate, unverified question.

```text
                 OBNG x64 on the Viblivion fork
  Gameplay               Mods                   Simulation
  quests, combat         ESP/ESM, scripts       AI, physics, paths
  saves, outcomes        native ports           gameplay animation
          |                     |                     |
          +------------- One world state -------------+
                           |          ^
             state changes v          | input and requests
                      Presentation interface
                      /                    \
      Existing native path              Proposed UE5 client
      Vulkan, native scene              scene and asset mapping
      and asset handling                visuals and animation
                |                                  |
       desktop or OpenXR                desktop first, XR untested
```

For example, the simulation starts a sword swing for a specific actor and resolves any
hit once. The selected client plays the animation, then shows the confirmed damage and
effects. An input or contact report can request a hit. It cannot change health directly.
Each client maps equipment and animation keys to its own assets. Report missing mod
assets explicitly. A working mod script alone cannot supply a compatible visual.

Keep the existing Vulkan path running while extracting the interface one event at a
time. Start with a trace and a test reader. Replay it in a small independent UE5 scene
before connecting a live simulation. The active client owns the display and, in VR,
the OpenXR session, pose sampling and frame submission. Send gameplay-relevant poses
back to the simulation. Keep the two renderers out of each other's frame loops.
Only the [native path](../../knowledge/viblivion.md) has stand-in OpenXR measurements.
The client boundary does not yet prescribe a separate process or a transport.

## What the installed renderer would require

Consider one NPC. The installed game pairs a gameplay object with its
visible counterpart. The link works in both directions. A request to
teleport can return to the original object to confirm completion. Sharing
an NPC identifier and its position would leave that return path unresolved.

**Read, 2026-12-20.** [Remastered disassembly and Viblivion layout](../../knowledge/altar-pairing.md#host-assignment-and-direct-writes-back-to-the-game-2026-12-20),
rechecked against the same shipping image and Linux x64 build `bb00a7d`.

| Operation in Remastered | What a direct handoff would do in this fork |
|---|---|
| At 0x146586AB3, registration stores an eight-byte link at +0x48. | Overwrite the NPC's Y and Z coordinates. |
| At 0x14658BE3C and 0x14658BE41, a return path writes twelve bytes starting at +0x58. | Overwrite the 3D object pointer and part of the parent cell pointer. |
| At 0x146554ED6, [teleport completion](../../knowledge/altar-pairing.md#following-a-transform-back-from-the-host) checks a pending flag at +0xE0. | The fork's 136-byte reference definition has no matching flag there. |

**Derived.** Stop direct object substitution on this build. Both builds
use 64-bit pointers, but the same bytes have different meanings. Changing
offsets alone would still leave callbacks, actor type checks and object
lifetime to implement. A Windows build needs its own layout check.

**Measured, 2026-12-21.** The [Valen Dreth test](../../knowledge/altar-proxy.md#replay-and-controls)
replayed three positions from Viblivion into the installed game through
console commands. The first two kept X/Y. The third moved 183.834 units.
A local attack changed health from 16 to 15 with AI off. The link was lost
on leaving the cell and restored on return. The games ran sequentially.

**Measured, 2026-12-21.** In [two live fights](../../knowledge/altar-live.md)
the original-side freeze callback held GameHour. With retail AI off,
the next retail actor reading matched 64/64 X/Y requests. Height and
pose remained local. The same eight waypoints produced 0/8 matches with
retail AI on and 8/8 with it off. A local attack still displaced the actor
and changed health from 16 to 15 during the hold.

**Derived.** Keep this as a research path. A proxy needs a per-instance ID,
ordered movement acknowledgements and a single authority for damage.
First isolate local motion and damage on one actor with a bystander control.
To reopen this route, demonstrate live creation, teleport and acknowledgement,
a hit resolved once, unload and safe ID reuse with only Viblivion advancing
gameplay. The independent UE5 experiment has a separate scope.

## What to build first

The original order below records the starting assumptions. Use the
[master roadmap](../master-roadmap.md#current-priorities) for current priorities.

1. Compare Classic 0.1.4 and the fork in the same fight before choosing the next expensive
   rebuild. Keep a second Classic run with the player's actual plugins to expose missing work.
   Record commits, saves, active plugins, equipment, camera, time of day, sound, resolution,
   VR path and refresh rate. Start with a small encounter, then 25, 50 and 100 actors as
   feasible. Count actual combatants. Compare idle and fighting at each size. Reject paused
   windows and mismatched encounters. Follow AGENTS.md for exclusive runs. Report mean, p99,
   worst frame, missed periods and time in simulation, animation, physics, audio and drawing.
   The [Gold Road runs](../../knowledge/viblivion.md#gold-road-combat-2026-12-20)
   cover the flat workload. Check actual player targets before interpreting a wave.
   The [light list test with the player's plugins](../../knowledge/shadow-light-list-remove.md#gold-road-combat-2026-12-20)
   gives no reason to switch the index on by default. The [detection cache](../../knowledge/viblivion.md#detection-cache-and-combat-bottlenecks-2026-12-20)
   matched both originals in the differential runs. Leave it off pending a measured gain.
   The [ally census and animation comparison](../../knowledge/viblivion.md#overlapping-combat-events-and-animation-locks-2026-12-20)
   put the Classic periodic ally list first. The [shared ally collector](../../knowledge/viblivion.md#periodic-combat-allies-on-classic-and-x64-2026-12-20)
   now preserves team writes and the first occurrence seen by this caller. Keep the
   native overlap experiment separate from regular combat measurements.
   The [nested detection timings](../../knowledge/actor-frame-map.md#detection-and-combat-events-2026-12-20)
   point to repeated team selection on Classic. The [live routes](../../knowledge/combat-events.md)
   retain cleanup and shorten team choice and counting. On native, profile
   sight queries and isolate read-only math before scheduling skeleton jobs.
   [Measured dependencies](../../knowledge/combat-events.md#native-skeleton-dependencies)
   include repeated writes to ancestor bounds during root traversal.
   Keep world mutations on the main thread.
2. Share independently written, tested calculations where both callers have the same inputs.
   Keep Classic hooks and 32-bit handles in its adapter. Keep native types and ownership in
   the fork. Prove each route under its own A/B/C gate. Track OBVR hands, body, menus,
   real OpenXR pacing and Windows separately from stand-in stereo.
3. Before investing in a UE backend, replay a recorded native trace with a test consumer.
   Use one authority for movement, inventory and damage.

## Proposed boundary for a one-cell experiment

Viblivion owns gameplay, saves and outcomes. A presentation backend consumes changes and can
return requests. Start with a recorded trace and a test consumer. Use an owned test scene.
Do not import reconstructed source or ship game assets. Check rights separately before any
distribution. These are design choices for the experiment. Retail ownership remains open.

| Event | Producer and payload | Acceptance check |
| --- | --- | --- |
| Load and spawn | Simulation sends cell generation, reference ID, instance generation, base asset key and initial pose | Repeated spawn creates one visible object. Two instances of a base remain distinct. |
| Move | Simulation sends changed transforms in batches with tick and coordinate convention | Known positions, facing, cell offsets and teleport match the trace. Reject stale generations. |
| Teleport | Simulation issues a request ID for one live instance. Presentation acknowledges that ID. | Only a matching, pending request completes. Ignore a duplicate, a superseded request or a response after unload. |
| Equip and animate | Simulation sends slots, equipment changes and action identifiers | Attach one sword once. Report missing assets or incompatible skeletons explicitly. |
| Interact and hit | Presentation returns a request with source, target, tick and event ID | Simulation validates the pair and resolves once. A duplicate hit, a deleted target or a late event after reload changes no health. |
| Unload | Simulation retires the generation before releasing references | Reload the same ID. An old callback cannot affect the replacement. |

No engine pointers across the boundary. Resolve assets at load or change. Preallocate bounded
buffers. Send only dirty transforms each tick. On overflow invalidate the trace and request
a full resync outside the frame loop. Record counts in memory and report after the run.

## Decision tests

- **Installed Remastered.** Trace one reference from registration through forward pose,
  reverse hit, unload and ID reuse. Identify thread, ownership and any reads of native objects
  on each side. Continue only if a narrow adapter can keep the required objects valid with
  one authority for movement and damage. Stop this route if it requires a second live world
  or reproducing the retail object hierarchy throughout the simulation.
- **Independent UE experiment.** If the installed route fails, use a small separate scene
  with original test assets. Replay the same trace. A working UE scene proves the interface
  only. It establishes no compatibility with cooked Remastered content.
- **Playable test.** One interior, moving NPC, sword, hit, door, pickup and a reference added
  by an ESP. Compare health, inventory, door state and save/reload against native Vulkan.
  Then measure both eyes, input latency and frame tails on a real headset before expanding.
  Keep Vulkan as the fallback if costs exceed the target refresh period.

Track data-only plugins, script commands, native DLLs and custom art separately. Test one
representative of each required class. A working ESP does not establish that a new mesh,
rig or animation can be presented. [Viblivion](https://github.com/new-coke/viblivion) explicitly
excludes classic OBSE DLLs. Each required native feature needs a port or equivalent test.
Keep a regression case for each engine bug claimed fixed.
