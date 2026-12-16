# Viblivion (the 64-bit port built from tes4decomp) against OBNG

Status: measured 2026-12-16, upstream 30628bd6 (2026-12-14), built on Linux with clang from the local clone
`../viblivion`. Asked by Nadi: is it a base for OBNG and OBVR? `tools/viblivion-run.sh` runs it by itself, shut off from
the network and the home folder, with its own INI and saves.

## The Market District, flat

Both engines at 2560x1440, uncapped, the Windows view distances, at noon where `coc ICMarketDistrict01` puts the
player, standing, 38 s, power profile performance, the Walkers DLL held out. Viblivion with the two local fixes below.

| | the game without OBNG | with OBNG 0.1.0 (21498992) | Viblivion |
|---|---|---|---|
| official add-ons only | 266 fps (median 3.81 ms) | 369 (2.58) | 464 (2.13) |
| Nadi's mods, with Better Cities | 158 (6.33) | 206 and 215 (4.95, 4.66) | 160 and 168 (6.21, 5.93) |

- Nadi's mods: the Windows list without Basic Primary Needs and Maskar's Oblivion Overhaul, as in the release's flat
  runs. The buildings are the same in both engines' pictures; the people standing about are not.
- Both modded runs with OBNG had other programs beside them (evince, soffice), which can only have cost them frames.
- One run a cell, two where two numbers stand. The 32-bit runs carry the OBSE plugins, OBVR without drawing and
  MangoHud, under Proton; Viblivion runs natively without any of them.
- The other place of the runs (cow Tamriel 15 2) does not count: the cameras looked different ways, once under water.
- **Corrected**: the first numbers of the day (405 and 444 fps "with the official add-ons") were Viblivion with
  Oblivion.esm alone - it had read none of the plugin list (below).

## What holds Viblivion back in the modded market (measured 2026-12-16, perf, the profiled run at 140 fps)

The frame is 99 % render on the main thread (its own phase log, medians 7.66 of 7.75 ms in a profiled run; the GPU
1.9 ms, 2 200 draws). The samples: PACKING of vertices into the dynamic buffers, done again every frame, and libc's
block copy. That is the work `[Route] VolatilePack` takes out of the 32-bit game (the heads of named
characters are VOLATILE data, packed anew every frame though nothing changed). Viblivion has its own cure for one
still morph only (NiGeomMorpherController, its commit d183592). Derived: with that route there the market would gain most.

Packing functions 24 %, libc block copy 29 % (no call stacks: that the copies belong to the packing is derived).

## Two faults that kept the mods out (fixed in the local clone, branch modlist-load, not sent upstream)

1. **The Linux build reads no plugin from a Plugins.txt with Windows line ends** (Main::LoadPluginsFromFile,
   src/Oblivion/Misc/Main.cpp): the line keeps its CR, no file has that name, and with none found the game loads
   Oblivion.esm alone and says nothing. Measured: 3 682 "Plugin ... does not exist" warnings for the save, 5 without.
2. **An endless loop in loading a save** (TESSpellList::InitItem 0x0046FC10): the spell list of a character the save
   made, whose last spell comes from a mod that is gone. The spell's number converts to 0, Remove looks for 0 instead
   of the entry, finds nothing, and the loop goes round for ever. Read in the shipped game too (0x0046FC94 -
   0x0046FCA0: the removal takes the converted number). Engine Bug Fixes has a `LoadCreatedBaseObjectsFix` that may be
   the same fault; not checked, and the 32-bit game was not run without it. The same removal stands in PackageList,
   TESTopicInfo, TESLandTexture and TESObjectDOOR.

With both fixed the save loads and the market runs. OBSE plugin DLLs do not load there; that was not what stopped
it. On quitting it crashed once in ~TESObjectREFR under TESDataHandler::CleanUpBadForms.

## Open

- **Built, not measured** (stopped by Nadi 2026-12-16, to be measured later): heads with a vertex buffer of their own,
  packed only when the face moves - one line in BSFaceGenModel::LoadModelMesh, `../viblivion` branch modlist-load; and
  upstream's pull request 113 (a render thread, which holds the same change for heads; its authors say 445 to 630 fps
  in Bravil) with the two fixes, `../viblivion-pr113` branch pr113-local. `tools/viblivion/heads.sh` runs the five
  runs, about 20 minutes: the heads twice, retail's way once, the pull request twice. To beat: 206 and 215 fps with
  OBNG; before the change it was 160 and 168.
- No VR code of any kind is in it.
