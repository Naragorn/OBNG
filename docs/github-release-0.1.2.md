# GitHub release 0.1.2 - the text

**Not published** (state 2026-12-19): the text for when Nadi says yes. Branch `release-0.1.2` at f1f39b4 (0.1.1 plus the
title music fix; OBNG.dll md5 46d320a05fdc4e185c74988a4af995b7). Files: `artifacts/release/upload-0.1.2/OBNG-0.1.2.zip`
(sha256 d52719c92a59d60293037c74fd1021a79b1916df8556ec2c2de94c8d46db303e), `.map`, `.sha256`. If the fix for the
crash a player reported with `FileFindCache` and `MenuFileCache` (knowledge/other-plugins-code-patches.md) goes into the
same version, the build, the hashes and one line under "New in 0.1.2" change.

## The text

OBNG makes the original Oblivion (2006) run faster, on a normal screen and in VR with
[OBVR](https://github.com/Naragorn/OBVR).

**New in 0.1.2**

- The title music plays again while the logo video runs. In 0.1.0 and 0.1.1 it only started in the main menu.
- Music after a loading screen starts about a second earlier.

**What you get**

- In VR: Anvil's harbour and the Imperial City market at 89 - 90 fps instead of 45 - 81 (Pimax Dream Air picture
  size, 90 Hz).
- On a normal screen: 33 to 48 % more frames in busy towns.
- Smooth travel, on a fast flight of 90 seconds round the Imperial City: 0 stutters on a normal screen (35 to 43
  without OBNG), and 99 % fewer in VR (usually 1, about 110 without).
  Most stutters came from the game stopping to load. OBNG cuts that work into small steps and gets files, faces and
  voices ready before they are needed.
- No graphics setting is lowered. Oblivion.exe and your saves stay untouched.

Measured with 108 plugins (Better Cities, Unique Landscapes and more), view distances at the top, Ryzen 7 7800X3D and
RTX 4090, in scripted runs on Linux. Your PC and mods will give other numbers.

**Installing**

1. You need Oblivion 1.2.0.416 and [xOBSE](https://www.nexusmods.com/oblivion/mods/37952) 22.13 or newer.
2. Unpack `OBNG-0.1.2.zip` into Oblivion's `Data` folder (or install it as a mod in Mod Organizer 2).
3. Start the game through xOBSE as always. There is nothing to set up.

For VR you need OBVR 0.3 or newer, which is not released yet; it will come with OBNG. On a normal screen OBNG works
today, without OBVR.

**Good to know**

- Every part has its own line in `OBNG.ini`. Set a line to 0 to switch that part off.
- The normal-screen numbers are from Linux with DXVK. Windows without DXVK is not measured yet.
- In VR an object can blink for a moment right after you enter a new area. `OcclusionCull=0` turns that part off.

Found a bug? Open an issue here and attach `OBNG.log` from the Oblivion folder.

The full description, the numbers and the videos are on the Nexus page: https://www.nexusmods.com/oblivion/mods/56922
