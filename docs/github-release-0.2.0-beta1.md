# OBNG 0.2.0 Beta 1 release candidate

Prepared 2026-12-20. The published stable release remains
[0.1.5](https://github.com/Naragorn/OBNG/releases/tag/v0.1.5).
The beta is staged locally. No beta upload or tag.

## Publishing checklist

- Build source [5bced45](https://github.com/Naragorn/OBNG/commit/5bced453ed521517f8c2c655a1c7a1d5ac3b23c8)
  on `codex/release-0.2.0-beta1`, based directly on `v0.1.5`. For a
  rebuild run `bash tools/build-plugin.sh --no-deploy` and
  `python3 -B tools/release/package.py --tag -beta1` there.
- Use the tested files in `artifacts/release/upload-0.2.0-beta1/`.
  For Nexus, use the ZIP as an optional test file. Keep 0.1.5 as the
  main download. The map and checksum file go alongside the ZIP on
  GitHub. Keep the map with the exact DLL for crash reports.
- If approved for release, mark `v0.2.0-beta1` as a GitHub prerelease
  at `5bced45`. Do not tag the benchmark or documentation commit.
- [Package checks, frame times and limitations](../knowledge/combat-beta1.md)
  include the camera exclusions, command schedule and the AI smoke test.

| File | SHA-256 |
|---|---|
| OBNG-0.2.0-beta1.zip | `2acf20c397ec4a6480ce2e4b45d0e61f26a0dc84f985bb133040e4dbdf1d50fe` |
| OBNG.dll | `18666e95315c52bd0939115b9234fbcedf33480adb2aa888b9e4053610c6be08` |
| OBNG.ini | `2f72a33ba485cb5d26327e3a6edcf1950b3cd0ae64fd4b248f8d426ca8913e89` |
| OBNG-0.2.0-beta1.map | `c057b077e0564144df5508f64841abf87459b4ad952da9ba3b4ca209ff2387d9` |

## Nexus changelog

Reduces repeated ally checks, team searches and combat event scans in crowded fights. Speeds up combat cleanup. Includes the 0.1.5 fixes. Update both OBNG.dll and OBNG.ini. Please report problems with targeting, guards, companions, ending combat or reloading.

## Release text

## OBNG 0.2.0 Beta 1

This beta is for players who see slowdowns in large fights. It includes the four
0.1.5 fixes and changes how Oblivion handles combat groups.

- When several combat events include the same ally, the game does less repeat work.
- Combatants can skip a redundant team search when they already belong to an event.
- Checking whether combat is still active and finding a target need fewer list scans.
- Ending a fight avoids rebuilding temporary lists and repeating removals after the ally is gone.

The beta keeps the game's combat limits. It does not change your ESP files or require a new game.

### What we measured

On the Gold Road with Maskar's Oblivion Overhaul enabled and Walkers disabled,
the last wave had 101–105 actors in combat at the checkpoints. Across two
runs per version, 0.1.5 averaged 12.9 FPS and Beta 1 averaged 16.6 FPS
(about 28% more). The worst frame in the fight was 271 ms on 0.1.5 and
278 ms on the beta. Large stalls can still happen. At 100 requested spawns
the difference was only about 2%.

This was a scripted 2560×1440 flat-screen test on Linux/Proton with a
Ryzen 7 7800X3D and RTX 4090. The test raised the combat cap and requested
150 spawns. Results depend on the fight, hardware and mods. We have no
headset FPS figures for this beta.

### Install or update

Use the original Oblivion 1.2.0.416 with [xOBSE](https://www.nexusmods.com/oblivion/mods/37952)
22.13 or newer. Keep your 0.1.5 installation available for comparison.

1. Back up your current `Data/OBSE/Plugins/OBNG.ini` and `OBNG.dll`.
2. Install `OBNG-0.2.0-beta1.zip` as a separate mod and enable it in place of
   0.1.5. For a manual install, extract the ZIP into the game's `Data` folder.
3. **Use both the new DLL and the new INI.** If the older INI wins, the five
   combat changes stay off. With custom settings you can also copy the five
   lines below into your existing `[Route]` section.
4. Start the game through xOBSE and try a fight you can repeat from a save.

```ini
PeriodicAllies=1
CombatJoin=1
CombatActive=1
CombatLookup=1
CombatStop=1
```

### What to test

Try a large battle, especially with guards, allies, summons or an overhaul such as
Maskar's. Check whether enemies select targets, guards intervene, allies help,
fights end and combat can start again. Try reloading after the fight.

For [reports](https://github.com/Naragorn/OBNG/issues), include your location, mod list,
approximate number of actors, steps to reproduce, and `OBNG.log` from the Oblivion
folder. Say whether it also happens on 0.1.5. If you have frame times or a crash
log, please include them.

### Return to stable

Disable the beta and re-enable [0.1.5](https://github.com/Naragorn/OBNG/releases/tag/v0.1.5).
For a manual install, restore both backed-up files. To test only the combat changes
with the same DLL, set the five entries above to 0 and restart the game.
