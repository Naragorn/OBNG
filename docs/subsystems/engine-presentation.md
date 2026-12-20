# Classic, Viblivion and optional Remastered presentation

Decision after 0.1.4, 2026-12-20. Keep shipping OBNG for the original game. Use the existing
private Viblivion fork for native x64 work. Keep its Vulkan renderer working throughout.
Keep Remastered separate. Neither Classic nor native play depends on Remastered.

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

**Derived, 2026-12-20.** Stop the direct swap for Linux x64 fork bb00a7d. The installed
game stores the pair at reference +0x48 where the fork stores coordinates. A reverse
transform would overwrite two pointers in the fork. The host component also acknowledges
teleports against pending state on the original reference. See the [disassembly, REA
cross-check and independent layout](../../knowledge/altar-pairing.md). A Windows port
requires a separate check. This leaves an independent presentation experiment open.

**Unverified.** No external host has driven the installed renderer with the original
simulation disabled. Reopen that route only with evidence for a boundary that can
preserve the typed callbacks and pending state without maintaining two live worlds.

## What to build first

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
