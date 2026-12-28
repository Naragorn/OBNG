# OBNG - Oblivion Next Generation

OBNG makes the original Oblivion (2006) run faster, on a normal screen and in VR with
[OBVR](https://github.com/Naragorn/OBVR). It is an [xOBSE](https://www.nexusmods.com/oblivion/mods/37952) plugin:
copy it in and play, there is nothing to set up.

**Download:** [Nexus Mods](https://www.nexusmods.com/oblivion/mods/56922) or
[GitHub releases](https://github.com/Naragorn/OBNG/releases). The current stable version is [0.1.5](https://github.com/Naragorn/OBNG/releases/tag/v0.1.5).

## What you get

- On a normal screen: 33 to 48 % more frames in busy towns (Anvil harbour 126 - 150 fps without OBNG, 182 - 214
  with it; Imperial City market 175 - 203 without, 249 - 296 with).
- In VR: Anvil's harbour and the Imperial City market at 89 - 90 fps instead of 45 - 81, at a Pimax Dream Air's
  picture size and 90 Hz.
- Smooth travel, on a fast flight of 90 seconds round the Imperial City: 0 stutters on a normal screen (35 to 43
  without OBNG), and 99 % fewer in VR (usually 1, about 110 without).
- [Lighting 3.0](#lighting-30) is on by default. You can keep Oblivion's original lighting and the other optimizations.
- More to see in the distance with [JALOD](#recommended-extra-mod-jalod), without a LOD generator (from 0.2.0 on).
- No graphics setting is lowered. Oblivion.exe and your saves stay untouched.

Measured with 108 plugins (Better Cities, Unique Landscapes and more), view distances at the top, Ryzen 7 7800X3D and
RTX 4090, in scripted runs on Linux, where the game runs through DXVK. Windows without DXVK is not measured yet.
Your PC and mods will give other numbers. See [how we measured the full plugin](docs/nexusmods-page.md).

## Lighting 3.0

**Prefer Oblivion's original lighting?** In `Data/OBSE/Plugins/OBNG.ini`, find `[Probe]`, change
`Lighting30Kinds=1` to `Lighting30Kinds=0` and restart the game. The other optimizations stay on.
Set it back to `1` and restart to compare the same save. With Oblivion Reloaded, OBNG automatically
leaves shader selection to the game.

With `1`, OBNG uses Oblivion's own Lighting 3.0 shader on more objects. It handles several lights in one
pass and calculates the direction to a lamp or torch per pixel. The original shader blends directions
from the corners of each triangle. This can change how light falls across a floor, making some tiles
brighter and others darker. Skin, parallax surfaces and terrain keep their usual lighting.

| Original lighting · `0` | Lighting 3.0 · `1` (default) |
| --- | --- |
| ![Prison floor in front of the guard with original lighting](docs/lighting-30/prison-0.png) | ![Prison floor with Lighting 3.0, darker on the left and brighter on the right](docs/lighting-30/prison-1.png) |
| ![Gold Road camp with original lighting and HDR](docs/lighting-30/camp-0.png) | ![Gold Road camp with Lighting 3.0 and HDR, showing the tent and foreground rock](docs/lighting-30/camp-1.png) |

- **Prison, four extra lights for the test.** Look at the floor in front of the guard. With Lighting 3.0,
  the sampled tile on the left was 9.5% darker and the one on the right 8.5% brighter across 12 pairs (median).
- **Gold Road camp, HDR on.** The side of the foreground rock was 0.6% darker and the tent roof 1.0% brighter
  across six pairs (median). Grass placement varies between loads.

**How much time does it save?** In separate tests with OBNG running on both sides, the prison fight took
less CPU time with Lighting 3.0. On the Gold Road the average barely changed.

| CPU time per frame (lower is better) | Original · mean / worst | Lighting 3.0 · mean / worst |
| --- | ---: | ---: |
| Prison fight | 7.08 / 30.44 ms | 4.65 / 29.13 ms |
| Looking around on the Gold Road | 5.06 / 28.31 ms | 4.98 / 22.67 ms |

We ran each scene twice per setting on November 25–26, 2026, using development builds on Linux with
bloom and a simulated 90 Hz headset, without SteamVR. These times exclude the wait for the headset.
[See the capture details and measurements](knowledge/lighting-passes.md#lighting-30-comparison).

## Recommended extra mod: JALOD

Oblivion shows few buildings in the distance. [JALOD - Cyrodiil](https://www.nexusmods.com/oblivion/mods/56789) adds
castles, forts, ruins and more to the horizon. From OBNG 0.2.0 on, download it, install it like any other mod and play.
**You do not need an object LOD generator.** [JALOD – Oblivion Realm](https://www.nexusmods.com/oblivion/mods/56951)
adds distant towers and bridges to the Oblivion planes. For terrain changed by mods, see the
[optional landscape generator](docs/subsystems/landscape-lod.md), a separate pre-launch tool.

- **What OBNG does:** when the game starts, it works out from your active mods what stands where in the distance (about
  half a second). While you play, it joins the buildings and rocks of each area so they draw faster. Added or removed a
  mod? Nothing to do.
- **Already used slowLODGen?** Keep its files and leave `MergedLOD.esm` active. OBNG uses them wherever they still match your mods and fills in the rest,
  which saves about 0.2 ms more a frame. After an update of JALOD itself, run slowLODGen again or remove its files.
- **No JALOD?** It still helps with mods: the trees and buildings in the distance then match the mods you have active.
- **Switch it off:** set `LodLists=0` and `LodMerge=0` in `Data/OBSE/Plugins/OBNG.ini`.

Tested on Linux; Windows and SteamVR are not tested yet.

| Wide view over a valley, CPU time to draw a frame (lower is better) | Looking ahead | Turning around |
| --- | ---: | ---: |
| JALOD + OBNG, nothing generated | 4.06 ms | 3.81 ms |
| JALOD + slowLODGen's files + OBNG | 3.87 ms | 3.58 ms |
| JALOD + slowLODGen's files, OBNG's part switched off | 3.85 ms | 3.55 ms |

Averages of two to four runs each, December 22, 2026, on Linux with a simulated 90 Hz headset, without SteamVR. All three
held 90 fps. Working out the distant view adds about half a second to the start of the game.
[See the measurements](knowledge/distant-view.md).

## Installing

1. You need Oblivion 1.2.0.416 and xOBSE 22.13 or newer.
2. Unpack the archive into Oblivion's `Data` folder, or install it as a mod in Mod Organizer 2.
3. Start the game through xOBSE as always.

`Data/OBSE/Plugins` then holds `OBNG.dll` and `OBNG.ini`. Every part of OBNG has its own line in `OBNG.ini`; 0
switches that part off. To remove OBNG, delete those two files and `OBNG-LICENSE.txt`.

When a newer OBNG is out, a message box in the main menu says so. For that OBNG asks GitHub once per game start; nothing
about you or your game is sent. "Skip this version" keeps the box away until the next release. To turn the check off, set
`CheckForUpdates=0` under `[Updates]` in `OBNG.ini`.

For VR you need OBVR 0.3 or newer, which is not released yet; it will come with OBNG. On a normal screen OBNG does
not need OBVR.

Found a bug? Open an [issue](https://github.com/Naragorn/OBNG/issues) and attach `OBNG.log` from the Oblivion folder.

## How it works

OBNG reads the code of Oblivion.exe 1.2.0.416 (the Steam GOTY build, md5 `cdd2f0c5eff198d4f26b7b5b54ce4930`,
ImageBase 0x00400000), rebuilds its slow parts in C++, tests each rebuild against the original and routes the running
game through it. Nothing modifies the EXE on disk. OBVR is the VR mod and stays a separate project.

## What is here

- [Master roadmap](docs/master-roadmap.md) — current priorities, release history and the plans for
  Classic, Viblivion, combat, engine threading and VR.
- `knowledge/` - one file per engine topic: what was read in the EXE
  (addresses), what was measured in the game, and what a modern engine does
  instead, with sources. The long-lived findings; most come from OBVR's work.
- `re/` - the reverse-engineering work in progress: seed symbols, slices,
  one file per analysed function, the ledger. See `re/README.md`.
- `src/engine/` - the rebuilt code, by subsystem.
- `tests/` - its tests, one executable per `*Test.cpp`, built 32-bit with
  clang:

  ```
  cmake -B build-tests tests -DCMAKE_CXX_COMPILER=clang++ -DCMAKE_CXX_FLAGS=-m32 -G Ninja
  cmake --build build-tests
  ctest --test-dir build-tests --output-on-failure
  ```

- `tools/ghidra/` - headless Ghidra scripts: `import.sh` creates the project
  once, `apply-symbols.sh` seeds the names from `re/symbols/`, `export.sh`
  writes a slice's functions to `re/export/` (ignored by Git),
  `headless.sh ReferencesTo.java <addr>` finds who uses an address,
  `headless.sh CreateFunction.java <addr>` defines a function Ghidra missed.
  Needs Ghidra 12.1.4 and a JDK 21; paths in `tools/ghidra/headless.sh`.
- `tools/workflows/re-slice.js` - the agent workflow that works one slice;
  `docs/re-workflow.md` is its contract.
- `tools/difftest/` - the emulator side of the differential test: the
  original's exported bytes run in Unicorn on the image's constants, the
  results become the rebuild's expected bit patterns.
- `plugin/` - `OBNG.dll`, the [xOBSE](https://github.com/llde/xOBSE) plugin for shadow mode: the original and
  the rebuild run side by side in the game, compared bit for bit, the game
  keeps the original's result. `tools/build-plugin.sh` builds, tests and
  deploys it; `tools/shadow-run.sh` runs the scenario through OBVR's
  harness and reads `OBNG.log`. Needs clang-cl with an xwin winsysroot
  (`plugin/cmake/toolchain-linux-clang-cl.cmake`).
- `tools/release/` - a release: `measure.sh` runs the places without and with OBNG.dll, `charts.py` makes the
  numbers and charts, `make-video.py` the side-by-side films, `package.py` the archive `dist/OBNG-<version>.zip`
  (`plugin/OBNG-player.ini` shipped as `OBNG.ini`). `docs/nexusmods-page.md` is the release page's text and checklist.
- `AGENTS.md` - the rules: evidence marks, two sources per address, what
  stays out of Git.

## How a slice gets worked

The architect picks the slice and exports it, workers map each function,
three skeptics try to refute each mapping, confirmed functions are rebuilt
tests first, two reviewers try to reject each rebuild, one build runs
everything. A rebuilt function is *reconstructed* when its tests are green
and *verified* only after the in-game differential check. Details in
`docs/re-workflow.md`.

## Supporting the work

OBNG is free and stays free forever. If you want to buy me a coffee (Ko-fi) or a Lamborghini (Crypto) or become a
sponsor (Patreon):

- **Ko-fi:** https://ko-fi.com/somadb (the name is from another project of mine,
  but the money goes to me, the maker of OBNG).
- **Patreon:** https://www.patreon.com/naragorn

Sponsors/Patrons get new OBNG builds early and can vote on the next game to bring to VR or modernize.

Crypto:

| Coin | Address |
| --- | --- |
| BTC | `bc1q78akvct56ctrgcz0ahzthm3sjayu96tl8fdhc4` |
| ETH (Ethereum network) | `0x94c3Ec9707a1ac383F40Bb55Bff63d37175AC666` |
| SOL | `5GYdnxLnKByKuptpHtqkcmCx8LTjaMm5BtkoFN4jvCEU` |

## Credits

- The [xOBSE](https://github.com/llde/xOBSE) team, for the script extender OBNG plugs into.
- LTSharpe, for [OblivionPerfFix](https://github.com/LTSharpe/OblivionRemasteredPerformanceFix) (MIT): several of OBNG's fixes follow ideas from it, and the test flight is its benchmark route.
- lieff, for [minimp3](https://github.com/lieff/minimp3) (CC0), the voice decoder.
- surdno, for [tes4decomp](https://github.com/surdno/tes4decomp-public), a reference for the engine's names and layouts.
- Everyone who tested OBVR's betas and sent logs.

## License

OBNG is licensed under the GNU General Public License v3.0 (`LICENSE`). You may use, modify, redistribute and build on
it under the terms of that license: keep the license and the copyright notice, publish the source of any modified
version you distribute under the same license, and say what you changed. No further permission is needed and none will
be refused.
