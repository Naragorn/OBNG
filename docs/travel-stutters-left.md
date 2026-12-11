# Travel stutters: what is left

State of 2026-12-10 midday (the rows) and 2026-12-09 night (the flights' table), OBNG.dll 0f113f97 with Engine Crash Fixes ace040ec, on the flight round the Imperial
City (VR, 90 Hz, 109 plugins, 90 seconds). A stutter is a frame of 33.3 ms or more. Each row says how often it was
seen, what causes it, how it could be removed and what that would cost. The details and the runs are in
`knowledge/cell-change-hitches.md`.

## Where the flight stands

The release measurement of 2026-12-11 (OBNG.dll 40845074, two flights a side), with the whole load order: 99 and
140 stutters without OBNG, 1 and 3 with it; about 125 frames of 20 ms or more (missed beats) are left in a flight
with OBNG, against 610 to 680 without.

The same that evening without Maskar's Oblivion Overhaul, which the release's numbers are from: 114 and 108
stutters without OBNG, 1 and 0 with it; 94 and 102 frames of 20 ms or more with OBNG, against 560 and 557 without.
On a normal screen: 43 and 35 stutters without, none with, and 0 and 2 frames of 20 ms or more with OBNG.

The table above has the release build's own flights. On the way there, the same day:

| Flight | Stutters in 90 s |
| --- | --- |
| Without OBNG | 106 to 124, one of them about 870 ms long |
| With OBNG in the morning | 5 to 8 |
| With OBNG in the evening, whole load order | 0, 2, 0 and 3 in four flights |
| With OBNG in the evening, without Maskar's Oblivion Overhaul | 0 in five flights of seven, 1 and 2 in the others |

## What is left

| What | How often | Cause | How to remove it | Cost |
| --- | --- | --- | --- | --- |
| The harbour crossing, 22 s | 4 of 17 test flights; 1 of 11 since the evening's build | Nine cells come in at once: 7 to 8 ms to attach them, then 12 to 14 ms for their first draw, and the frame after that is busy too. Two heavy frames in a row. Since tonight the cells' lanterns are switched on a few frames later (1.1 to 1.4 ms less in the crossing's frame). | What is left is the cells' models and collision and their first draw. Attaching the cells over several frames was read through and dropped: the game has no such path, and the distant land and trees are swapped for the whole grid at once, so late cells would stand in a hole. | Large and risky for about ten frames a flight. Not planned. |
| A cell with many actors leaves memory, 23 s and 81 s | once each in 24 test flights | An actor's body and its animations are freed block by block, 5 to 9 ms an actor. OBNG already spreads the actors over frames; one actor cannot be cut. | Hand the freeing of the animation data to another thread, or free it a part a frame. | Medium. The risk is something still pointing at data freed late. |
| The loot script of Maskar's Oblivion Overhaul, 27 s (smaller ones every few seconds) | every flight with that mod; one missed beat, and a stutter of 33 ms in about one flight in four, when anything else is busy in that frame | The mod fills the containers of newly loaded cells with loot, once for each container. A flight meets it every time only because it starts from the same save. The time is spread over the script extender, the system's memory functions and the game's script interpreter; no single place holds much of it. | The mod's own setting `ini_loot_dynamic` chooses that loop: off costs nothing and loses the dynamic loot. | Free for the setting. Spreading the script over several frames was tried on 2026-12-10 and given up: two crashes, no stutter fewer (`docs/subsystems/script-spread.md`). It would have to be done inside the script extender or the mod. |
| One frame of 30 to 78 ms, at changing places | 9 of 37 test flights on 2026-12-09, 8 of them with Maskar's Oblivion Overhaul; none in the 12 flights of 2026-12-10 | The mod turns a rock into the entrance of a dungeon and builds the whole dungeon in one frame (its "outpost" scripts). Once for each dungeon; which rock and when is random. A quarter of that frame is the game searching the mod's 3532 script variables from the start for each one it reads. In one of the two caught, the game also waited 10 ms for a cell the loader's thread was working on. | The variable search is answered from an index now: Oblivion Frame Fixes, `FastEngineVariableLookup` (2026-12-10; checked on 5.2 million lookups, its gain in a dungeon's frame not measured, no dungeon came in the test flights). The rest is the mod's own work. | Done for the search. The frame stays a stutter, about a quarter shorter (derived, not measured). |
| One frame of 56 to 78 ms without that mod, at 11.8 s or 67 s | 2 of about 10 flights on 2026-12-10, 1 of 24 the day before | Caught on 2026-12-10: a spell effect shows for the first time and needs a texture that is not loaded. The game reads it on the main thread and first waits until the loading thread has finished what it is doing - 36 ms behind a head being built. | Done: OBNG remembers every texture the game had to read in the middle of play and loads it at the next start (`MenuTextureKeepPlay`, list `OBNG-textures.txt`). The first time a texture is met, the frame is still long. | Done (in the build after 0.1.0). That it removes this frame is derived: the case did not come again in the three test flights. |
| A single missed beat (a frame of 22 ms) | 56 to 106 in 90 s, with and without mods | A normal frame here takes about 3 ms of update and 6 ms of draw, of 11.1. Two milliseconds more of anything miss the beat: a cell crossing (about ten a flight), grass being planted, an actor coming in. No single cause is more than a fifth. | One small cause at a time (the grass's chunk search, the distant trees of a leaving cell), each worth about 1 ms in ten frames a flight. | Small each, small gain each. Not planned before the release. |
| A draw of 20 ms when the first figure comes into view, 18.5 s | about one flight in three | The graphics layer (DXVK) spends 8.5 ms in one call and then waits, the first time a skinned figure is drawn. Not the game's code. | A setting or a cache of the graphics layer, if there is one for it. | Small to look into; outside OBNG. Not looked into further. |
| A draw of 15 to 20 ms at 54.6 s | about one flight in three on 2026-12-10 | The frame's update is short; the draw takes three times as long as usual, inside the graphics layer (DXVK and the driver), where the distant trees' billboards and the grass are drawn. The same kind as the one at 18.5 s. | Not known. It would have to be looked for in the graphics layer, and it may not exist on Windows. | Small to look into; outside OBNG. |

## Done today, for the record

- The stutter at 89 s was another plugin, Modern Engine Fixes 29: it writes log lines from the game's save paths
  and has each one written to the disk at once, while it holds a lock the game needs. OBNG now answers those disk
  writes at once (`PluginFlushSkip`). The cause sits in that plugin; its author could fix it there.
- The measuring tool's own screenshots fell into the measured 90 seconds. The measuring flight no longer takes one
  there.
- The lanterns of new cells are switched on a few frames after the crossing (`LightAttachSpread`).
- A crash in the game's walk over a cell's scripts is fixed in Engine Crash Fixes (`CellScriptWalk`).
- OBVR's own log is written to the disk at once on the main thread now and then. That is for OBVR to change; OBNG
  answers it at once too while both are loaded.
