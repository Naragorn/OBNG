# GitHub release 0.1.3 - the text

Published 2026-12-19 on Nadi's yes ("ja bau 0.1.3 so"). Tag `v0.1.3` on b39f234 (branch `release-0.1.3`: (0.1.2 plus: beside
Oblivion Reloaded the draw instancing and the one-pass lighting stay off, 8f2941e; `MenuFileCache=0` in the players'
INI)). OBNG.dll md5 8d90c02eb8bf55dfda0485140f89fc3e, the INI md5 e55a88d7a5d0f91e9fb71be3683f1442. Files:
`artifacts/release/upload-0.1.3/OBNG-0.1.3.zip` (sha256
a2e8c4557c01ba3d064c71b3b7c068c72c5fecc5e4ccdb6fa3cfaea24fb733f5), `.map`, `.sha256`. Checked: one run with the
package's own files (artifacts/release/upload-0.1.3/check/run.log), one beside Reloaded E3 with the same DLL
(knowledge/other-plugins-code-patches.md). Open: the cause of the crash with the menu file cache; whether the
Reloaded player's picture fault is gone.

## The text

OBNG makes the original Oblivion (2006) run faster, on a normal screen and in VR with
[OBVR](https://github.com/Naragorn/OBVR).

**New in 0.1.3**

- Works beside Oblivion Reloaded: two parts of OBNG exchange the game's shaders, which could give picture faults
  when Reloaded has replaced them with its own. They now stay off by themselves while Reloaded is loaded.
- `MenuFileCache` is off for now. One player's game crashed at the first loading screen with it and the cause is not
  found yet. If your game never crashed there, `MenuFileCache=2` in `OBNG.ini` is fine.
- From 0.1.2: with HDR on, sunlit objects are no longer too dark; a horse and its rider no longer jump forward when
  the rider gets off; music starts when it should.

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
2. Unpack `OBNG-0.1.3.zip` into Oblivion's `Data` folder (or install it as a mod in Mod Organizer 2).
3. Start the game through xOBSE as always. There is nothing to set up. When you update, let the new `OBNG.ini`
   replace the old one.

For VR you need OBVR 0.3 or newer, which is not released yet; it will come with OBNG. On a normal screen OBNG works
today, without OBVR.

**Good to know**

- Every part has its own line in `OBNG.ini`. Set a line to 0 to switch that part off.
- The normal-screen numbers are from Linux with DXVK. Windows without DXVK is not measured yet.
- In VR an object can blink for a moment right after you enter a new area. `OcclusionCull=0` turns that part off.

Found a bug? Open an issue here and attach `OBNG.log` from the Oblivion folder.

The full description, the numbers and the videos are on the Nexus page: https://www.nexusmods.com/oblivion/mods/56922
