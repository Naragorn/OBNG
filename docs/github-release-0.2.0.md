# OBNG 0.2.0 draft

Draft of 2026-12-22, not published, no tag. The published stable release is
[0.1.5](https://github.com/Naragorn/OBNG/releases/tag/v0.1.5). 0.2.0 is built from `main`.
There is no Beta 1 any more: its combat changes are on `main`, its
[measurements](../knowledge/combat-beta1.md) stay as a record.

The packed ZIP (535f0582, code of 9069d95) flew against the 0.1.5 ZIP on Linux on 2026-12-22:
[the check](../knowledge/release-0.2.0-check.md). The fight's gain is confirmed (12 to 15 % less work a frame in stereo)
and nothing measured got slower. One of five flights crashed with each version: a fault of the game, fixed in EngineCrashFixes.
That ZIP is older than `main` (no `ArchiveInflate`, no `JoinBodies`): build it again before publishing. What is open: [handoff](handoff-0.2.0.md).

Before publishing: play it on Windows with JALOD, build with `bash tools/build-plugin.sh --no-deploy`
and `python3 -B tools/release/package.py --texconv <OBNG-texconv.exe>`, and record the checksums here.
Without `--texconv` the ZIP has no converter; then take the line about shimmering textures out.
From 0.2.0 on, publish on Nexus first and on GitHub last: the GitHub release is what makes players' games announce the new version.

## What is new since 0.1.5, and where each line comes from

Compared on 2026-12-22: the players' INI and the settings' built-in values of `v0.1.5` against `main` at bb2758c. The
fixes of 0.1.5 are on `main` too. All measurements are from Linux; Windows and SteamVR are open.

| Change | Settings | Evidence |
| --- | --- | --- |
| Large fights | `PeriodicAllies`, `CombatJoin`, `CombatActive`, `CombatLookup`, `CombatStop` | [Combat packages](../knowledge/combat-beta1.md), [fifty fighters](../knowledge/combat-tail.md#against-015-with-the-players-mod-list), [in stereo](../knowledge/combat-vr.md#015-against-the-current-state) |
| Fights near lamps, torches and spells | `LightListIndex` | [Light list](../knowledge/combat-tail.md) |
| Faces of named people | `VolatilePack=2` (was 1) | [Head layouts](../knowledge/skinned-vertex-streams.md) |
| Low FPS near people with Oblivion Reloaded E3 (added 2026-12-28; eyes, mouth and teeth 2026-12-31) | none, both `VolatilePack` modes and `GeometryPackSkip` | [Managed head buffers](../knowledge/other-plugins-code-patches.md#why-reloaded-e3-was-slow-near-people-the-managed-head-buffers-2026-12-28), [the parts of a face](../knowledge/skinned-vertex-streams.md#a-part-earns-its-buffers-as-a-head-does-2026-12-31) |
| Crash and cut-short save when the game saves while a cell is being unloaded (since 0.1.1, added 2026-12-31) | none, `CellEvictSplit=2` | [Held cells before a save](../knowledge/background-loading.md#2026-12-30-a-save-while-a-cell-is-held-crashed-the-held-cells-are-finished-before-a-save) |
| Models joined and cleaned up at load | `MeshMerge`, `MeshTidy`, `MeshCollision` | [Mesh merge and tidy](../knowledge/asset-optimizer.md#pyffis-optimize-at-load-for-every-mod-2026-12-22) |
| Crowds of zombies (added 2026-12-27) | `JoinBodies` | [Body parts joined](../knowledge/asset-optimizer.md#body-parts-joined-at-load-2026-12-27) |
| Distant view without a LOD generator | `LodLists`, `LodMerge` | [Distant view](../knowledge/distant-view.md) |
| Shorter start with many mods | `EnableChildIndex` | [Child index alone](../knowledge/asset-optimizer.md#enablechildindex-alone) |
| Packed archives and plugins | `ArchiveInflate` | [Archives](../knowledge/asset-optimizer.md#packed-archives-unpacked-in-one-go-2026-12-22) |
| Missing mipmaps | `AssetOptimizer` | [Mipmaps](../knowledge/asset-optimizer.md) |
| Notice about a new version | `CheckForUpdates` | plugin/src/UpdateNotice.cpp |

New on `main` but off for players, so not in the release text: `BetterCitiesShapes`, `HavokStripCache`, `StripJoin`,
`DetectionCache`, `DistantViewUnload`, `HeadTurnBounds`, `ShadowListByDistance`.

## Nexus changelog

> 0.2.0: large fights run smoother, and so do caves and rooms full of detailed mod models. Distant buildings from LOD
> packs such as JALOD work without a LOD generator. The game starts faster with many mods. Textures without mipmaps
> shimmer less in the distance. A message in the main menu tells you when a newer OBNG is out. Replace both OBNG.dll
> and OBNG.ini.

## Release text

## OBNG 0.2.0

**Smoother**

- Large fights run smoother, on a normal screen and in VR.
- Fights next to torches, lamps or glowing spells no longer slow down as much.
- Caves and rooms full of detailed mod models run smoother. OBNG cleans up models while the game loads them, as the
  PyFFI tool does. Your files stay as they are.
- Crowds of zombies run smoother, because OBNG joins the parts of their bodies while the game loads them. With 50
  zombies in view a frame took about 2 ms less on a Steam Deck.
- Many people close together run smoother, because their faces are prepared less often. In a fight with 50 people this
  alone saved 4 to 6 ms a frame.
- With Oblivion Reloaded E3, OBNG no longer prepares the faces of people near you again and again for every shadow. A
  player on Windows lost most of the frame rate to it. If you set `VolatilePack=0` because of it, set it to 2.

**Better to look at**

- Distant buildings from LOD packs such as JALOD work without a LOD generator.
- Trees and buildings in the distance now match the mods you have active, also without a LOD pack.
- Textures from mods that shimmer in the distance because they have no smaller versions (mipmaps) get them. OBNG makes
  them in the background and keeps them in a folder of its own. Your files stay as they are.

**Fixed**

- Fixed a rare crash while saving. It could happen when the game saved, for example with an autosave, just as OBNG was
  unloading an area with several people or creatures in it. The save being written was cut short. Older saves were not
  affected.

**Easier**

- The game starts faster with many mods: one step of the start took 2.6 instead of 7.9 seconds with 107 plugins.
- From now on a message box in the main menu tells you when a newer OBNG is out. OBNG asks GitHub once per game start
  and sends nothing about you or your game. To turn it off, set `CheckForUpdates=0` under `[Updates]` in `OBNG.ini`.

### Recommended extra mod: JALOD

[JALOD - Cyrodiil](https://www.nexusmods.com/oblivion/mods/56789) adds castles, forts and
ruins to the horizon. Install it like any other mod and play. You do not need a LOD generator:
OBNG works out from your active mods what stands where, and joins the buildings of each
area while you play. If you have used slowLODGen, keep its files and leave `MergedLOD.esm` active; OBNG uses them wherever
they still match your mods. After an update of JALOD itself, run slowLODGen again or remove its files.
To switch this part off, set `LodLists=0` and `LodMerge=0` in `OBNG.ini`. It is
tested on Linux; Windows and SteamVR are not tested yet.

### Large fights

- When several combat events include the same ally, the game does less repeat work.
- Combatants can skip a redundant team search when they already belong to an event.
- Checking whether combat is still active and finding a target need fewer list scans.
- Ending a fight avoids rebuilding temporary lists and repeating removals after the ally is gone.

OBNG keeps the game's combat limits. It does not change your ESP files or require a new game.

### What we measured

On the Gold Road with Maskar's Oblivion Overhaul enabled and Walkers disabled,
the last wave had 101–105 actors in combat at the checkpoints. Across two
runs per version, 0.1.5 averaged 12.9 FPS and a test build with the combat changes 16.6 FPS
(about 28% more). The worst frame in the fight was 271 ms on 0.1.5 and
278 ms with the changes. Large stalls can still happen. At 100 requested spawns
the difference was only about 2%.

This was a scripted 2560×1440 flat-screen test on Linux/Proton with a
Ryzen 7 7800X3D and RTX 4090. The test raised the combat cap and requested
150 spawns. Results depend on the fight, hardware and mods.

A fight with about 50 people is closer to what you meet in play. There a frame took 15.5 instead of 20.9 ms on a normal
screen (about 26 % less). With a simulated 90 Hz VR headset it took 16.2 instead of 18.7 ms of work. That is
still too much for 90 fps: such a fight runs at about 45 fps in VR. Two runs per version, with our own list of mods.

In VR, three caves with very many plants from mods needed up to 10 ms less for each frame. In two of them about a
quarter of the frames came late before, and under 1% after. We picked these caves because they gain the most; most places
gain far less. Linux, simulated 90 Hz headset, with our own list of about 100 plugins.

### Install or update

Use the original Oblivion 1.2.0.416 with [xOBSE](https://www.nexusmods.com/oblivion/mods/37952)
22.13 or newer. Back up `Data/OBSE/Plugins/OBNG.ini` and `OBNG.dll`, then install the ZIP like any other mod.
**Use both the new DLL and the new INI.** With an INI of your own, copy these lines into its `[Route]` section and
remove the old `VolatilePack=1`:

```ini
PeriodicAllies=1
CombatJoin=1
CombatActive=1
CombatLookup=1
CombatStop=1
LightListIndex=1
VolatilePack=2
EnableChildIndex=2
ArchiveInflate=2
AssetOptimizer=1
LodLists=1
LodMerge=1
MeshMerge=2
MeshTidy=2
MeshCollision=2
JoinBodies=2
```

If you also use Engine Refinements, set `bIndexEnableChildren` to 0 in its INI; OBNG does the same job.

OBNG 0.2.0 is tested on Linux. Windows and SteamVR are not tested yet.

For [reports](https://github.com/Naragorn/OBNG/issues), include your location, mod list, steps to
reproduce, and `OBNG.log` from the Oblivion folder. Say whether it also happens on 0.1.5.
