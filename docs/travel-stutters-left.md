# Travel stutters: what is left

State of 2026-12-09 night, OBNG.dll 0f113f97 with Engine Crash Fixes ace040ec, on the flight round the Imperial
City (VR, 90 Hz, 109 plugins, 90 seconds). A stutter is a frame of 33.3 ms or more. Each row says how often it was
seen, what causes it, how it could be removed and what that would cost. The details and the runs are in
`knowledge/cell-change-hitches.md`.

## Where the flight stands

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
| A long script of Maskar's Oblivion Overhaul, 27 s (also 46 s, 62 s) | every flight with that mod; mostly no stutter any more: its 13 to 16 ms just fit beside the 6 ms the draw takes | The mod's loot script walks a cell's containers in one go. The time is spent in the script extender's functions and the game's script interpreter. | The mod's own setting `ini_loot_dynamic` chooses that loop: off costs nothing and loses the dynamic loot. Or make the script extender's functions faster. | Free for the setting. Large for faster scripts: a project of its own, and it belongs in Oblivion Frame Fixes, not in OBNG. |
| One frame of 56 to 78 ms, at changing places | 9 of 37 test flights, 8 of them with Maskar's Oblivion Overhaul; 1 of 3 with the build as shipped | The one that was caught: a script of that mod puts a new thing into a cell that the loader's thread is working on, and the game sleeps until the cell is free. | Not known yet. An idea: let the placing wait for a frame when the cell is busy. | Medium to large, and unverified. First catch two or three more, to see whether they are all this. |
| One frame of 78 ms without that mod, 67 s | 1 of 24 flights | Not caught. | Catch it first (the sampling probe is ready). | Small to find out, unknown to fix. |
| A single missed beat (a frame of 22 ms) | 56 to 106 in 90 s, with and without mods | A normal frame here takes about 3 ms of update and 6 ms of draw, of 11.1. Two milliseconds more of anything miss the beat: a cell crossing (about ten a flight), grass being planted, an actor coming in. No single cause is more than a fifth. | One small cause at a time (the grass's chunk search, the distant trees of a leaving cell), each worth about 1 ms in ten frames a flight. | Small each, small gain each. Not planned before the release. |
| A draw of 20 ms when the first figure comes into view, 18.5 s | about one flight in three | The graphics layer (DXVK) spends 8.5 ms in one call and then waits, the first time a skinned figure is drawn. Not the game's code. | A setting or a cache of the graphics layer, if there is one for it. | Small to look into; outside OBNG. Not looked into further. |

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
