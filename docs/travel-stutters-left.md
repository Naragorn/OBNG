# Travel stutters: what is left

State of 2026-12-09 evening, OBNG.dll da33b644 with Engine Crash Fixes ace040ec, on the flight round the Imperial
City (VR, 90 Hz, 109 plugins, 90 seconds). A stutter is a frame of 33.3 ms or more. Each row says how often it was
seen, what causes it, how it could be removed and what that would cost. The details and the runs are in
`knowledge/cell-change-hitches.md`.

## Where the flight stands

| Flight | Stutters in 90 s |
| --- | --- |
| Without OBNG | 106 to 110, one of them 870 ms long |
| With OBNG this morning | 5 to 8 |
| With OBNG now, whole load order | 0, 2, 0 in the three flights with the build as shipped |
| With OBNG now, without Maskar's Oblivion Overhaul | 0, 0 in the two flights with the build as shipped; 0 to 2 in the eleven test flights before |

## What is left

| What | How often | Cause | How to remove it | Cost |
| --- | --- | --- | --- | --- |
| The harbour crossing, 22 s | 4 of 17 test flights; 0 of 5 with the build as shipped | Nine cells come in at once: 12 ms to attach them, then 12 to 14 ms for their first draw, and the frame after that is busy too. Two heavy frames in a row. | Attach the cells of one crossing over two or three frames; or build their vertex buffers on the loader's thread before the first draw. | Large. Both change the order the engine does things in; the first needs every user of the cell grid checked. Gain: one stutter in about four flights. |
| A cell with many actors leaves memory, 23 s and 81 s | once each in 24 test flights | An actor's body and its animations are freed block by block, 5 to 9 ms an actor. OBNG already spreads the actors over frames; one actor cannot be cut. | Hand the freeing of the animation data to another thread, or free it a part a frame. | Medium. The risk is something still pointing at data freed late. |
| A long script of Maskar's Oblivion Overhaul, 27 s (also 46 s, 62 s) | every flight with that mod; mostly no stutter any more: its 13 to 16 ms just fit beside the 6 ms the draw takes | The mod's loot script walks a cell's containers in one go. The time is spent in the script extender's functions and the game's script interpreter. | The mod's own setting `ini_loot_dynamic` chooses that loop: off costs nothing and loses the dynamic loot. Or make the script extender's functions faster. | Free for the setting. Large for faster scripts: a project of its own, and it belongs in Oblivion Frame Fixes, not in OBNG. |
| One frame of 56 to 78 ms, at changing places | 9 of 37 test flights, 8 of them with Maskar's Oblivion Overhaul; 1 of 3 with the build as shipped | The one that was caught: a script of that mod puts a new thing into a cell that the loader's thread is working on, and the game sleeps until the cell is free. | Not known yet. An idea: let the placing wait for a frame when the cell is busy. | Medium to large, and unverified. First catch two or three more, to see whether they are all this. |
| One frame of 78 ms without that mod, 67 s | 1 of 24 flights | Not caught. | Catch it first (the sampling probe is ready). | Small to find out, unknown to fix. |
| A single missed beat (a frame of 22 ms) | about 100 in 90 s, with and without mods | Many updates of 12 to 16 ms at cell borders. The picture stands for one beat more; this is not counted as a stutter here. | The same work as the rows above, one cause at a time. | Large in sum. |

## Done today, for the record

- The stutter at 89 s was another plugin, Modern Engine Fixes 29: it writes log lines from the game's save paths
  and has each one written to the disk at once, while it holds a lock the game needs. OBNG now answers those disk
  writes at once (`PluginFlushSkip`). The cause sits in that plugin; its author could fix it there.
- The stutter at 18.5 s was the measuring tool's own screenshot. The measuring flight no longer takes one inside
  its 90 seconds.
- A crash in the game's walk over a cell's scripts is fixed in Engine Crash Fixes (`CellScriptWalk`).
- OBVR's own log is written to the disk at once on the main thread now and then. That is for OBVR to change; OBNG
  answers it at once too while both are loaded.
