# After 0.1.0

What was found before the release and left for 0.1.1, largest gain first. Each row says what is known and what stands
in the way; the findings are in the knowledge files named.

| What | Gain | State | What stands in the way |
| --- | --- | --- | --- |
| A cell's unload spread over frames for every cell, not only one with two or more actors | up to about 26 missed beats a flight (no stutters: those are at 0 to 1) | not built. Measured 2026-12-11: a single eviction costs 1.4 - 9.2 ms; `CellEvictSplit` split 5 of 347 | medium. A cell half unloaded across frames: `CellEvictSplit`'s open points B1 and B2 (`knowledge/remastered-perf-fix-prior-art.md`, the last section) |
| `AttachBoundBatch`: a cell's world bound merged once at the end of its update | up to 1.5 ms in a grid move's frame | built, off: 2 crashes in 5 flights with it | why a late bound crashes is not found (`knowledge/cell-change-hitches.md`) |
| The distant trees' walk at a grid move (behind `TreeLodKeyIndex`) | up to 1.5 ms in a grid move's frame | timed, not built | small to medium |
| `GrassChunkIndex`: the grass update's "is this patch planted" from the game's earlier answer | about 1 ms in ten frames a flight | built and verified (0 mismatches), out of 0.1.0: 2 crashes in 32 flights with it, none in 32 without | the crash is not explained |
| The body's normal maps made on the loading thread | instead of `BodyTexturePreload=3` | a first try crashed in Blockhead.dll | read that plugin's hooks first |

Looked at and dropped (2026-12-11, from the Remastered mod Unofficial Performance Patch): a lower rate for an actor's
perception (the game already checks every 0.3 s an actor; 0.094 ms a frame in the market) and one eviction a frame
(the second eviction of a frame costs 0.2 - 0.7 ms).
