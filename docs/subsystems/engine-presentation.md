# Classic, Viblivion and optional Remastered presentation

Decision after 0.1.4, 2026-12-20. Keep shipping OBNG for the original game. Use the existing
private Viblivion fork for native x64 work. Keep its Vulkan renderer working throughout.
Investigate Remastered separately. No dependency on Remastered for Classic or native play.

## What to build first

1. Compare Classic 0.1.4 and the fork in the same fight before choosing the next expensive
   rebuild. Keep a second Classic run with the player's actual plugins to expose missing work.
   Record commits, saves, active plugins, equipment, camera, time of day, sound, resolution,
   VR path and refresh rate. Start with a small encounter, then 25, 50 and 100 actors as
   feasible. Count actual combatants. Compare idle and fighting at each size. Reject paused
   windows and mismatched encounters. Follow AGENTS.md for exclusive runs. Report mean, p99,
   worst frame, missed periods and time in simulation, animation, physics, audio and drawing.
   [Earlier measurements](../../knowledge/viblivion.md) cannot answer this comparison.
2. Share independently written, tested calculations where both callers have the same inputs.
   Keep Classic hooks and 32-bit handles in its adapter. Keep native types and ownership in
   the fork. Prove each route under its own A/B/C gate. Track OBVR hands, body, menus,
   real OpenXR pacing and Windows separately from stand-in stereo.
3. Before investing in a UE backend, test whether the installed game can accept an externally
   driven object without a second gameplay simulation. The [binary findings](../../knowledge/altar-pairing.md)
   make direct replacement of the original engine a poor first experiment.

## Proposed boundary for a one-cell experiment

Viblivion owns gameplay, saves and outcomes. A presentation backend consumes changes and can
return requests. Start with a recorded trace and a test consumer. Use an owned test scene.
Do not import reconstructed source or ship game assets. Check rights separately before any
distribution. These are design choices for the experiment. Retail ownership remains open.

| Event | Producer and payload | Acceptance check |
| --- | --- | --- |
| Load and spawn | Simulation sends cell generation, reference ID, instance generation, base asset key and initial pose | Repeated spawn creates one visible object. Two instances of a base remain distinct. |
| Move | Simulation sends changed transforms in batches with tick and coordinate convention | Known positions, facing, cell offsets and teleport match the trace. Reject stale generations. |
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
