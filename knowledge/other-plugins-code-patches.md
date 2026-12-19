# Other plugins' code patches in Oblivion.exe: what already stands at an address

Status: knowledge, started 2026-12-03 from Oblivion Walkers' grip hook
(`~/Projects/OblivionWalkers`, spec 4.26, commit 783e136). A place for what
other OBSE plugins write into the EXE's code, found when a new hook met it.
One row per patch; add to it.

Marks: **read** = read in the running game or in the plugin's DLL (source
given), **derived** = follows from what was read, **unverified** = not
checked.

## Why this matters

A hook that checks "the EXE's bytes are here" before it writes refuses in a
modded game, because another plugin was there first. A hook that writes
without checking breaks the other plugin. Both happened to nobody here only
because Walkers' hook refused and logged the bytes (runs 2026-12-03 10:33,
10:39, 10:43, harness slot, the player's plugin folder mirrored).

Two rules followed from it (**derived**):

- At a call site, read what is there and chain to it. A thunk that keeps
  every register, the flags and the stack (pushad, pushfd, call, popfd,
  popad, jmp old target) stands before a `call rel32` and before a
  `jmp rel32` alike.
- Write the hook late (first use in the game), not at the plugin's load.
  Plugins load in the folder's order; one that loads later and writes the
  same five bytes with a hard-coded target drops the earlier hook without a
  word.

## Patches found

| Address | The EXE has | In the game | Who | Source |
| --- | --- | --- | --- | --- |
| 0x0040D658 (the ordinary world pass's call of `kRenderScene` 0x0040C830, in 0x0040D4D0) | `E8 D3 F1 FF FF` | `E9 A3 6B 96 79` - a jump to Blockhead.dll + 0x44200 | Blockhead (sha1 5c54c29eeb07...) | **read**: the slot's game, and the DLL: `pusha; call +0x1A (its handler); popa; call [ptr]; jmp [ptr -> 0x0040D65D]`; the DLL holds the literals 0x0040D658 and 0x0040D65D |
| 0x00707370 (the node update: thiscall, a float and an int) | `D9 44 24 04 56 8B F1 8B 4C 24 0C ...` | `E9 FB D0 A0 78 90 90`, then the EXE's `8B 4C 24 0C ...` - a jump and two nops over `fld [esp+4]; push esi; mov esi,ecx` | OBNG (OBVR's `TorchFire.cpp` and `OwnedNode.cpp` name it) | **read**: the slot's game, Walkers' log |

Blockhead's handler runs once per ordinary world pass, before the render it
then calls itself (**read** in the DLL). What the handler does was not read
(**unverified**).

## Oblivion Reloaded beside OBNG (source read 2026-12-19, never run together)

Asked by a player on the release page. **Read**: every engine address in Oblivion Reloaded's source
(github.com/llde/TESReloaded10, c98401c) and E3's (github.com/mcstfuerson/TES-Reloaded) against the addresses in OBNG's
source, 6 bytes apart or less. Where both write:

| Address | Oblivion Reloaded | OBNG |
| --- | --- | --- |
| 0x0040C919 (both forks) | jump: its own shadow maps in place of the game's step | `ActorShadowEvery`: the call at 0x0040C91B in the same bytes |
| 0x0077ACBF, 0x0077AD08 (TESReloaded10) | jumps past the texture manager's lock | `TextureLockSkip`: 0x0077ACB8, the same lock |

**Derived**: OBNG's two routes check the game's bytes and stay off with a line in OBNG.log when the other was there
first; when OBNG is first, the other overwrites it unasked. **Derived**, not seen: `[Probe] Lighting30Kinds=1` draws
many objects with the game's Lighting30 shader, so Reloaded's replaced SLS programs do not reach them. **Unverified**:
the picture with any of the three together, and Oblivion Reloaded Combined's hooks (no source).
Oblivion Display Tweaks is in the load order of every measurement and of both games: no conflict seen.

## Mod Organizer 2's virtual folders beside OBNG 0.1.0 (2026-12-19)

A player's report (Windows 10, GOG, MO2, about 45 plugin DLLs): crash at 0x00575BA9 at the first loading screen.

- **Read**: 0x00575BA9 is `fld [eax+0x850]` in Font::PrepText 0x00575B40 with EAX = the font's data (+0x38) = 0; Font::Load
  leaves it 0 when FileFinder does not find the .fnt.
- **Measured** (harness slot started through MO2's own usvfs 0.5.6.2, a font that only a mod's folder holds,
  `artifacts/mo2-test/`): with the player INI the game crashes at that address (one run); with `LooseFileList=0` and
  `ArchiveLooseCheck=0` the scenario passes, with `LooseFileList=1` alone it crashes, with `FileFindCache=0` alone it
  crashes. The check mode (`=2`) has one mismatch: the listing has no `Data\Fonts\MO2Test.fnt`, the original finds it.
- **Measured**: the same listing code in a small program in the same virtual file system lists every file (3,372 of
  3,372, and beside four busy threads).
- **Measured**, the cause (a build that listed `Data` twelve times, run 20261219-152911): the first listing, made as the
  plugin loads, has no `Fonts` and the font's attributes cannot be read; 20 ms later both are there. usvfs reaches the
  process after OBSE's plugins do, here where the plugins lie in the real `Data`. **Derived**: with OBNG itself in an MO2
  mod, as the player has it, usvfs is there before OBNG is, so this is not their crash.
- **Fixed** in 0.1.1 (branch `release-0.1.1`, 3b5e5f3): the listing starts at the game's first file question; FileFinder is
  made in WinMain. **Measured**: the font scenario passes with the player INI and in check mode (no mismatch), and
  without MO2 in check mode (no mismatch); one run each. The listing took 915 ms with usvfs, 531 ms without.
- **Open**: the player's game still crashed at the same address with both lines at 0 (their second log shows the two routes
  off), so their font is lost another way. `FileFindCache` keeps a "not found" for good, but FileFinder
  and the archives exist before the fonts are asked for (read in the decompilation), so it is a weak candidate. 0.1.1
  writes "Font file not found" with the path into OBNG.log.

## What a modern engine does instead

Per-frame extension points are named events with an order (before
animation, after animation, before render), and plugins subscribe to them.
No plugin has to find five bytes in the frame loop, and two plugins on one
event do not have to know of each other.

### The player's crash after 0.1.1 (2026-12-19, open)

The player (GOG, Mod Organizer 2, DarNified UI with three add-ons, MenuQue, about 45 plugin DLLs; `[Fonts]` is the
game's own five fonts) reports for 0.1.1: the crash at the first loading screen is there with `FileFindCache` and
`MenuFileCache` at their defaults and gone with both at 0. They were asked to turn both off together, so which one it
is is not known. Read so far, none of it shown to be the cause:

- MenuQue (Submodule.Game.dll, scanned for game addresses) patches inside Tile::ParseFile right after its call of
  Menu::GetXML (0x0058DC7C, the returned storage in ebp), at 0x00585190 and 0x00585330 beside GetXML, and in the font
  manager (0x00576567 - 0x00576570); its XML insert writes `Data\obse\plugins\MenuQue_Dummy.xml`, has the game parse
  it and deletes it. Nadi's games have MenuQue too, with the game's own menus.
- MenuFileCache takes a loose file as unchanged when its size and write time are the same. A file written twice with
  the same size inside one tick of the file time (MenuQue's dummy file) would be served stale. Derived, not seen.
- FileFindCache does not keep `.xml`; it keeps `.fnt` and `.tex`, and a "not found" stays for the session.

The next step is one run by the player in the check modes (`MenuFileCache=3`, `FileFindCache=2`): the game's own
answers are used, and OBNG.log names every file whose kept answer differs.

**The check run's log (2026-12-19 19:08, artifacts/reports/2026-12-19-falloutnut/third/OBNG.log)**: with
`MenuFileCache=3` and `FileFindCache=2` the game loaded and played (four music tracks, a town) and the log holds no
"MISMATCH" and no "the kept bytes differ" line, and no include disagreement. So in that session neither cache would
have answered differently from the game: the stale `MenuQue_Dummy.xml` (the hole derived above) did not happen, or
it would show. What is left: something that depends on the cached answer being handed out instead of the game's
function running - a plugin's code inside the skipped function (53 plugin DLLs there, SkyBSA and MenuQue among
them), or the block the menu text comes in (the game's is the file's size, OBNG's copy the stripped text's plus
one; MenuQue patches Tile::ParseFile right behind the read - unread whether it writes there). Which of the two
switches it is, is still not known; asked next: each switch alone, and the crash log of the one that crashes.

### A crash at every fast travel, reported for 0.1.1 (2026-12-19, not reproduced)

A second player (no logs yet, setup unknown): "a CTD any time I fast travel". No scenario of OBNG's or OBVR's had
ever fast travelled (498 travel lines, all coc, cow, fw or player.moveto). OBVR has a hand-script line for it since
that day (`console-at <mark> fast-travel <marker>`, PlayerCharacter::FastTravel 0x0066F420 on the game's loop; OBVR
main 227e300b, tools/hand-scripts/fast-travel.txt: Waterfront, Anvil Lighthouse, Castle Skingrad, Weynon Priory).
Run with OBNG 0.1.2 (7a574594), one run each, both PASS, four travels returned, no crash:
- OBVR artifacts/hand-script/fast-travel/20261219-195455-slot1: a parallel slot, the Linux mod list, the as-played
  OBNG.ini (ActorFarWhole on).
- artifacts/shadow/fast-travel/20261219-195820: the Windows mod list, HDR on, `bSaveOnTravel=0`
  (`SCENARIO=<OBVR>/tools/hand-scripts/fast-travel.txt SAVE=OBVRHarness tools/measure-fight.sh`).
Not covered: the map menu itself (opened, clicked, closed), a travel on a horse, the travel's autosave, 0.1.1's
own DLL, Windows, the player's mods.
