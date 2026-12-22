# After 0.1.0

What was found before the release and left for 0.1.1, largest gain first. Each row says what is known and what stands
in the way; the findings are in the knowledge files named.

| What | Gain | State | What stands in the way |
| --- | --- | --- | --- |
| A sequence's targets bound when it is first played, not at every reload | the other half: the 3.4 ms of the one reload left, a late frame on the same beat | not built | medium to large: the sequences' activation and destruction hooked, every reader of a sequence's targets outside activation found first |
| A cell's unload spread over frames for every cell, not only one with two or more actors | up to about 26 missed beats a flight (no stutters: those are at 0 to 1) | not built. Measured 2026-12-11: a single eviction costs 1.4 - 9.2 ms; `CellEvictSplit` split 5 of 347 | medium. A cell half unloaded across frames: `CellEvictSplit`'s open points B1 and B2 (`knowledge/remastered-perf-fix-prior-art.md`, the last section) |
| `AttachBoundBatch`: a cell's world bound merged once at the end of its update | up to 1.5 ms in a grid move's frame | built, off: 2 crashes in 5 flights with it | why a late bound crashes is not found (`knowledge/cell-change-hitches.md`) |
| The distant trees' walk at a grid move (behind `TreeLodKeyIndex`) | up to 1.5 ms in a grid move's frame | timed, not built | small to medium |
| `GrassChunkIndex`: the grass update's "is this patch planted" from the game's earlier answer | about 1 ms in ten frames a flight | built and verified (0 mismatches), out of 0.1.0: 2 crashes in 32 flights with it, none in 32 without | the crash is not explained |
| `ShadowListByDistance`: the shadow of the person beside you no longer goes to someone far off | a picture fault, no time | built, accepted, off. Looked at 2026-12-18 in the Market District (`artifacts/shadow/market-look/20261218-194345` without, `-194710` with; left eye at the mark `still`): with it the man nearest to the player has his shadow on the cobbles, without it the two women nearest have none; nothing wrong in either picture. 30 of 37 actors new on the list would have taken a nearer one's shadow | on in the players' INI when 0.1.0 is out |
| `LightListIndex`: a light's list of what it lights is no longer searched from the start for every moving thing | in a horde or when spells fly into a crowd: up to a quarter of the frame's samples, some runs nothing | built, verified (0 mismatches in 1.8 million), off. Looked at 2026-12-18 in the Market District (the same two runs): buildings and people lit the same with and without; 36,461 removes in the run with it, 0 kept nodes that were not the walk's | on in the players' INI since 2026-12-22, measured in [combat-tail.md](../knowledge/combat-tail.md) |
| `LodLists` + `LodListsMerged`: the distant view's placement lists worked out from the load order at the start, slowLODGen's merged cell file served where it still fits | no time gained: no LOD generator run needed for the distant view to be right after a change of the load order | built, checked (every comparable cell the same bytes as slowLODGen's files; 1872 of 1872 merged cells taken, 741 objects as with its files), off. Unmerged cells cost 2.9 ms more scene pass on a wide valley view (`knowledge/distant-view.md`) | on in the players' INI with 0.1.1 (Nadi, 2026-12-18: "mach 0.1.1") |
| `LodMerge`: a distant cell's copies merged into one shape per look while the game runs, like slowLODGen's merged meshes but for every cell and without the generator | about 2.5 ms of scene pass back on a wide valley view with unmerged lists (6.36 to 3.73 ms; slowLODGen's files 3.57) | built, checked once (503 cells merged, 5260 to 778 objects, the picture the same, a timing pair on a quiet machine), off | on in the players' INI with 0.1.1 (Nadi, 2026-12-18: "mach 0.1.1"); travelling flown 2026-12-19, one hang in a first load with its cause open (42 repeats with both on clean, `knowledge/distant-view.md`); with `Lighting30Kinds=1` (the players' INI) it merged nothing until the fix of 2026-12-22; JALOD without any generated file flown with it, about 0.2 ms over slowLODGen's files; not in any release up to 0.1.5; SteamVR and Windows not yet run |
| The body's normal maps made on the loading thread | instead of `BodyTexturePreload=3` | a first try crashed in Blockhead.dll | read that plugin's hooks first |

Looked at and dropped (2026-12-11, from the Remastered mod Unofficial Performance Patch): a lower rate for an actor's
perception (the game already checks every 0.3 s an actor; 0.094 ms a frame in the market) and one eviction a frame
(the second eviction of a frame costs 0.2 - 0.7 ms).

Moved into 0.1.0 on 2026-12-15 (Nadi): `EquipReloadOnce` - a switch away from a bow binds the actor's animation
sequences once, not twice (knowledge/equip-animation-reload.md). What is left of it is the row on binding a sequence
when it is first played.
