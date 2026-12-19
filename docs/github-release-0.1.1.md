# GitHub release 0.1.1 - the text

Published 2026-12-19 on Nadi's yes. Tag `v0.1.1` on `3b5e5f3` (branch `release-0.1.1`: 0.1.0's commit c96f9a7 plus the
Mod Organizer 2 fix; OBNG.dll md5 c8488f8e2c8918045d78c8e4d74b31c2). Files: `artifacts/release/dist/OBNG-0.1.1.zip`,
`.map`, `.sha256`. 0.1.0 has no GitHub release; it is on Nexus only.

## The text

OBNG makes the original Oblivion (2006) run faster, on a normal screen and in VR with
[OBVR](https://github.com/Naragorn/OBVR).

**New in 0.1.1**

- Fixes a crash at the first loading screen with Mod Organizer 2, when OBNG is installed in the game's own `Data`
  folder and a font comes from a mod in MO2.
- `OBNG.log` now names a font the game cannot find.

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
2. Unpack `OBNG-0.1.1.zip` into Oblivion's `Data` folder (or install it as a mod in Mod Organizer 2).
3. Start the game through xOBSE as always. There is nothing to set up.

For VR you need OBVR 0.3 or newer, which is not released yet; it will come with OBNG. On a normal screen OBNG works
today, without OBVR.

**Good to know**

- Every part has its own line in `OBNG.ini`. Set a line to 0 to switch that part off.
- The normal-screen numbers are from Linux with DXVK. Windows without DXVK is not measured yet.
- In VR an object can blink for a moment right after you enter a new area. `OcclusionCull=0` turns that part off.

Found a bug? Open an issue here and attach `OBNG.log` from the Oblivion folder.

The full description, the numbers and the videos are on the Nexus page: https://www.nexusmods.com/oblivion/mods/56922
