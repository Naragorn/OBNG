# The distant view (object and tree LOD)

What the game shows beyond the loaded cells: low-poly buildings (`_far.nif`), tree billboards, and the land LOD. LOD mods (JALOD's meshes, TES4LODGen's or slowLODGen's placement lists) feed this system; they do not change it.

## How the engine holds it

Read (re/tes4decomp-public `TESShared/GridDistant.cpp`, `DistantLODLoader.cpp`, `BSShader/DistantLODShaderProperty.cpp`; the two called functions checked against the shipped bytes in re/export/rea-all):

- `TES` (pointer 0x00B333A0) keeps a `GridDistantArray` at +0x04: a square of slots, side `uGridsToLoad + 2 * uGridDistantCount` (+0x0C), slots at +0x10, a slot 0x10 bytes (attached +0x00, has trees +0x01, its `NiNode` +0x04, cell x +0x08, y +0x0C).
- `GridDistantArray::UpdateDistant3DForWorld` 0x00483D60, called from `TES::GridArrayLoad` 0x00444340 at every exterior grid load, walks all slots and queues one background load a slot that has no node (`DistantLODLoader::QueueCellLoad`, the task reads `DistantLOD\<world>_<x>_<y>.lod`: `DistantLODLoader.cpp:982`, `GridDistant.cpp:370` (pre-1.2 only), `TESObjectCELL.cpp:6475`). Tree range and object range are separate (`uGridDistantTreeRange`, `uGridDistantCount`, the City pair for child worldspaces).
- The distant shader keeps two caches: placed copies 0x00B2C33C (`g_kCachedDistantLODMap`) and loaded shapes 0x00B2C34C (`g_kCachedDistantLODGeometryMap`), a `NiTPointerMap` each (count +0x0C); a geometry count at 0x00B42D5C.
- `GridDistantArray::UnloadAll` (0x0060D0A0 on the PC, an empty function shared by folding) is the Xbox build's drop of the distant view in an interior: `DistantLODShaderProperty::RemoveAllDistantLOD` 0x007B3DB0, `GridArray::DetachAll` 0x00481E20, the terrain LOD hidden. On the PC its body is compiled out; the out-of-memory passes in Main.cpp still call it.

## In a building the PC keeps all of it (measured 2026-12-18)

Measured (OBVR harness, Linux, slot runs without SteamVR, Dream Air stand-in, Nadi's mod list with JALOD - Cyrodiil + slowLODGen's merged LOD, uGridDistantCount 25, OBNG `[Probe] DistantLod=1`, working tree on 8440698): after `cow Tamriel 7 3` 2817 of 3025 slots carry a node, 124 placed copies, 124 shapes. After `coc WeynonPrioryHouse` the numbers are the same: 2817 nodes, 124 copies, 124 shapes. Three runs, the same each time.

## Dropping it inside: `[Route] DistantViewUnload=1`

OBNG calls the Xbox sequence (RemoveAllDistantLOD, then DetachAll on the distant grid; not the terrain LOD) from a step hook on the first update step in an interior. Measured, one twelve-load run of OBVR's `jalod-in-out.txt` with it and one without:

- The drop takes 5.7 to 7.3 ms and leaves 0 nodes and 0 placed copies; the shapes cache stays (135).
- Outside the game builds it again by itself: 2817 or 2820 nodes and 124 copies after every exterior load, five times in a row.
- The loads take the same: 1.8 to 3.4 s a load in both runs, each load within 0.15 s of its twin.
- Free address space inside (VirtualQuery, every 4 s): 126 to 172 MB with it, 105 to 141 MB without. One run each, and the numbers move by 30 MB within a run; a gain of about 20 to 40 MB is derived, not secured. The game's heap is one 1024 MB block (MoreHeap), so freed nodes return room to the heap, not to the address space.
- Not a fix for the game ending at loads with JALOD: of four runs with the probe build (unload off) three ended early, and of two with the unload one ended at the first exterior load, before any interior. The picture was not looked at (a headless run's frame is black); that the view is back rests on the node counts.

Off by default until a gain is shown.

## What a modern engine does instead

Builds the placement of distant objects from the loaded plugins at run time (no generated `.lod` files, no merged-mesh plugin), draws equal distant meshes instanced, and streams the distant view by need instead of holding one fixed square of 55 x 55 cells. Planned for OBNG in that order after the unload (Nadi, 2026-12-18): run-time placement lists, then instanced drawing. The low-poly meshes themselves stay art (JALOD).
