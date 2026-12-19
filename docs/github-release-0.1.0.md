# GitHub release 0.1.0 - the text and how to make it

Not published. The tag goes on the commit the release DLL was built from, not on `main`'s head: `main` has routes
since then that are off and were not in the measured build.

- Tag: `v0.1.0` on `c96f9a7` (EquipReloadOnce on in the player INI; OBNG.dll md5 21498992a9daae1d1a04236d4c31b681).
- Title: `OBNG 0.1.0`
- Files: `artifacts/release/dist/OBNG-0.1.0.zip` (sha256 in `OBNG-0.1.0.sha256` beside it) and `OBNG-0.1.0.map`.
- Command, once Nadi says yes:
  `gh release create v0.1.0 --target c96f9a7 --title "OBNG 0.1.0" --notes-file <the text below> artifacts/release/dist/OBNG-0.1.0.zip artifacts/release/dist/OBNG-0.1.0.map artifacts/release/dist/OBNG-0.1.0.sha256`

## The text

OBNG makes the original Oblivion (2006) run faster, on a normal screen and in VR with
[OBVR](https://github.com/Naragorn/OBVR). This is the first release.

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
2. Unpack `OBNG-0.1.0.zip` into Oblivion's `Data` folder.
3. Start the game through xOBSE as always. There is nothing to set up.

For VR you need OBVR 0.3 or newer. OBVR 0.3 already comes with OBNG; take this file only when it is newer.

**Good to know**

- Every part has its own line in `OBNG.ini`. Set a line to 0 to switch that part off.
- The normal-screen numbers are from Linux with DXVK. Windows without DXVK is not measured yet.
- In VR an object can blink for a moment right after you enter a new area. `OcclusionCull=0` turns that part off.

Found a bug? Open an issue here and attach `OBNG.log` from the Oblivion folder.

The full description, the numbers and the videos are on the Nexus page: https://www.nexusmods.com/oblivion/mods/56922
