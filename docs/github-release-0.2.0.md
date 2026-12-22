# OBNG 0.2.0 draft

Draft of 2026-12-22, not published, no tag. The published stable release is
[0.1.5](https://github.com/Naragorn/OBNG/releases/tag/v0.1.5). 0.2.0 is built from `main`.
There is no Beta 1 any more: its combat changes are on `main`, its
[measurements](../knowledge/combat-beta1.md) stay as a record.

Before publishing: play it on Windows with JALOD, build with `bash tools/build-plugin.sh --no-deploy`
and `python3 -B tools/release/package.py`, record the checksums here, and
complete the list of changes since 0.1.5 below. From 0.2.0 on, publish on Nexus first and on GitHub
last: the GitHub release is what makes players' games announce the new version.

## Release text

## OBNG 0.2.0

- Large fights run smoother.
- Caves and rooms full of detailed mod models run smoother. OBNG cleans up models while the game loads them, as the
  PyFFI tool does. Your files stay as they are.
- Distant buildings from LOD packs such as JALOD work without a LOD generator.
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
150 spawns. Results depend on the fight, hardware and mods. We have no
headset figures for fights in this release.

In VR, three caves with very many plants from mods needed up to 10 ms less for each frame. In two of them about a
quarter of the frames came late before, and under 1% after. We picked these caves because they gain the most; most places
gain far less. Linux, simulated 90 Hz headset, with our own list of about 100 plugins.

### Install or update

Use the original Oblivion 1.2.0.416 with [xOBSE](https://www.nexusmods.com/oblivion/mods/37952)
22.13 or newer. Back up `Data/OBSE/Plugins/OBNG.ini` and `OBNG.dll`, then install the ZIP like any other mod.
**Use both the new DLL and the new INI.** With an INI of your own, copy these lines into its `[Route]` section:

```ini
PeriodicAllies=1
CombatJoin=1
CombatActive=1
CombatLookup=1
CombatStop=1
LodLists=1
LodMerge=1
MeshMerge=2
MeshTidy=2
MeshCollision=2
```

For [reports](https://github.com/Naragorn/OBNG/issues), include your location, mod list, steps to
reproduce, and `OBNG.log` from the Oblivion folder. Say whether it also happens on 0.1.5.
