# The Tab menus' open and close: what the frame pays for

Status: knowledge, written 2026-11-20 (backlog 12e, from OBVR's "the opening hitch", ../OBVR
docs/inventory-tablet-spec.md section 13). Marks: **read** = read in Oblivion.exe 1.2.0.416, **measured** = measured
in the game, **derived** = follows from the two, **unverified** = not checked.

Everything measured here: Linux, Proton, no SteamVR (the stand-in Dream Air at 72 Hz, a frame 13.9 ms), the plain
Linux game with OBVR's harness save (a small inventory, an idle world at timescale 0), OBNG.dll 4e8c2903 with the
routes as played, OBVR.dll efb31c39, `[Render] LatePoseWait=1` and `[Tablet] Enabled=1` as in Nadi's game unless
said. Scenario: OBVR's `tablet-open-hitch-late.txt` (the left B opens and closes the menus five times); measuring
INIs `tools/hand-scripts/obng-measure-menu-open.ini` (the spike watch on the interface's update) and
`-render.ini` (on the 2D render). Runs `artifacts/shadow/tablet-open-hitch-late/20261120-203805`, `-204037`,
`-204517`, `-204750`, and `obng-menu-open-quad-late/20261120-205021` (the tablet off).

## The path (read)

- **The open is 0x0057CAC0**, called from the interface's update 0x005821F0: with no menu made yet 0x0057E150 makes
  all four (stats 0x005DCB70, inventory 0x005AB5A0, magic 0x005B3760, map 0x005BB6C0, each `Tile::ReadXML`
  0x00590420 on its XML file) - once a session; then the sound (0x0057DE50 with 0x10, "UIInventoryOpen"), the last
  shown menu's show (0x0057C7C0 inventory, 0x0057A480 stats, 0x0057C5F0 magic, 0x0057C420 map; the inventory's
  refills its list each time, 0x0057A3B0 -> 0x005AADC0) and 0x0057D5B0, which gets the figure and hangs it into the
  interface's scene.
- **The close is 0x0057CC00**: the four hides, and 0x0057ECB0, which takes the figure out and destroys it
  (0x00668D00 with 0).
- **The figure is rebuilt at every open.** 0x00668D00 (the player's "PlayerInventoryPC", knowledge/menu-paperdoll.md)
  with 0 destroys the figure and returns; with 1 it builds it when there is none: a copy of the player's biped, the
  FaceGen nodes, an animation data of its own with a directory listing of its KF files (0x00434850 -> 0x00431970)
  and the animation set up 0x00475D80. The pseudocode reads as "destroy, then rebuild" for 0; the instructions say
  otherwise (`cmp byte ptr [esp+0x2AC], 0; je 0x006695FB` jumps to the destroy block and out).
- **A sound that is not an MP3 is read from its file every time it plays**: 0x0057DE50 -> the sound by path
  0x006AC610 -> for a folder the pick 0x006A9CD0 (a listing of `<folder>*.wav` through 0x00431970, one file by the
  game's random number 0x0047DF80), then the WAV reader 0x006AABD0 (mmioOpen with the game's procedure 0x006AAAA0,
  which opens the file through 0x00431130 and reads it through 0x0042C8E0; a DirectSound buffer made and filled
  byte by byte). `bUseSoundDebugInfo` 0x00B161C0 and `bSoundEnabled` 0x00B16178 are the only settings in the way;
  there is no cache.
- The 2D render is 0x0057F170: the tiles' update 0x005903E0 (-> 0x0058FBA0), then the menu scene's draw
  (0x0070C0B0, 0x0070E0A0). A tile value's change runs the trait network 0x0058BEE0 (0x0058CA00 sets a float,
  0x0058CEB0 by id).

## What an open and a close cost (measured)

The interface's update 0x005821F0, normally 0.01 ms:

| | ms | of it |
|---|---:|---|
| an open | 2.4 - 5.1 | the sound 0x006AC610 0.5 - 2.7 (the file's reads 0.3 - 2.2, the folder's listing 0.19 - 0.24); the figure 0x00668D00 1.0 - 1.2 (inside 0x0057D5B0, 1.1 - 1.3); the inventory's refill 0x005AADC0 0.7 - 1.2 (140 values set, the trait network 299 calls 1.5 - 2.0 ms across all of it) |
| a close | 1.4 - 6.6 | the sound 2.1 - 6.1 (25 - 37 reads of the file 1.9 - 5.4 ms); the figure's destroy 0.2 - 0.3 |
| the first hover after an open | 2.4 | the sound 2.3 |

- The sound is the largest part and the uneven one: the same file costs 0.3 ms one time and 5 ms another, all of
  it in the file's reads (0x0042C8E0). Why a read is slow some times is not known (the archive's lock held by the
  loader's thread is a candidate - knowledge/background-loading.md has a 13 ms wait of that kind; unverified here).
- One open's update took 14.5 ms (run `-204037`, the fourth open; the spike watch was on the render in that run,
  so its parts are not known).
- The inventory's refill grows with the inventory (derived: a tile and its values per item); Nadi's character
  carries far more than the harness save.

**The frame.** With the late pose wait the update runs before the wait and is taken up by it: the open's frame is
14.6 - 15.2 ms against 13.9 (the wait ends 0.7 ms later than usual on those frames - the stand-in's sleep, derived -
and the 2D render takes 0.9 - 1.3 ms against 0.7). The session's first open is 18.0 - 18.9 ms: its 2D render is
4.6 - 5.1 ms once (the new tiles' first update 1.4 - 1.9 ms and first draw 2.6 - 3.2 ms). Without the late wait the
whole update lands behind the wait (OBVR's captures: 17 - 28 ms frames at every open). In a world with a busy
update the late wait has less room; that is derived, not measured.

**After the open, with the tablet** (OBVR's side): one to three more frames of 15 - 21 ms 80 - 380 ms after the
open's frame - the scene pass 2.0 - 4.6 ms against 0.9 - 1.3, the engine's 2D render 1.9 - 5.2 against 0.7, in
them the tiles' update 1.6 - 4.0 ms and single draws 0x007693E0 of 1 - 3.9 ms. With the tablet off: one such frame
in two of five opens. The trigger is not found; a hover's focus change is a guess (a UI sound plays 250 ms after
the open).

## `[Route] SoundFileCache` (class A, verified, on in both games since 2026-11-22)

plugin/src/SoundFileCache.cpp, src/engine/sound/SoundFileCacheLogic.h, tests/SoundFileCacheLogicTest.cpp. The WAV
reader keeps its own code; the four bytes of its mmio procedure's address at 0x006AAC4A are replaced by OBNG's
procedure, which reads a file whole through the game's procedure at its first open and serves every later open
from memory (files up to 1 MiB, 24 MiB in all, the least recently played dropped first). The folder's pick
0x006A9CD0 is replaced at its entry: the listing kept by its pattern, the pick by the game's random number drawn
as the game draws it. 1 routes, 2 checks (the game's file open beside the kept bytes, every answer of the
procedure compared; every folder listed again and compared).

- **Verified** (the check, `obng-check-sound-names.ini`, OBNG.dll fea5b1e9): the ride towards Anvil
  (`obng-profile-ride-anvil-late/20261122-203824`) 1 796 opens, 40 272 answers and 1 756 listings compared; the
  arrivals scenario (`obng-npc-arrivals/20261122-203519`) 365 opens, 10 842 answers, 345 listings; the menus
  (`obng-menu-open-check/20261120-205752-slot3`) 836 answers, 10 listings. 0 mismatches in all.
- **Measured** (the route, `obng-measure-menu-open-cache.ini`, runs `tablet-open-hitch-late/20261122-204150`,
  `-204422`): a sound served from memory costs 0.28 - 0.53 ms (the DirectSound buffer's making is what is left)
  against 0.5 - 2.7 ms; **a file's first play costs as before** (2.0 - 3.1 ms, its whole read). The menus' sounds
  have several files a folder, so in a run of five opens 9 - 10 of 17 plays were first plays; in the ride 1 638 of
  1 796 plays came from memory. The ride plays about nine WAV files a second.
- The budget is reached in a ride: 149 files, 23.8 MiB, 6 dropped.
- **Not done**: a long session with it; the first plays (lever below). Both harness runs of the menu scenario are
  marked FAIL for OBVR's own expectation "Tablet: the Inventory page read" (not looked into; OBVR told).

### Mounted ambient birds on Deck, 2026-12-28

**Read** in Steam 1.2.0416, checked against AudioManager.cpp and LoadingMenu.cpp.
Sound creation 0x006AC610 from 0x006AE26A can pick a WAV at 0x006A9CD0 before the WAV reader
0x006AABD0 opens it. The game procedure 0x006AAAA0 calls 0x00431130 at 0x006AAAC3 and
0x0042C8E0 at 0x006AAB3C. The DirectSound creation call at 0x006AAF26 uses slot 3, then the
reader locks the buffer at 0x006AAF96 and fills it at 0x006AAFB2. LoadingMenu 0x005AD980 pauses
the loader at 0x005ADADC and resumes it at 0x005ADB0D.

**Derived** The existing cache still pays to open and read the first time a sound plays.
`[Route] BirdPreload=2` uses that loader pause once to prepare the forest and generic WAVs under
`Data/Sound/FX/Ambient/Regions/Birds`. The game still chooses the file and makes the buffer
at playback. We assume sound files stay fixed until exit, as for SoundFileCache. No random draws
at load time. The game lists names and resolves each path, including loose overrides.
With the alternate folder search, a refused loading hook, or SoundFileCache off there is no preload.
Up to 48 listed entries, 1 MiB per file and 8 MiB of payload within the existing 24 MiB cache.
Skip nonmatching RIFF lengths, duplicates and over-budget files. A preparation never displaces a
played sound. Unplayed entries go first when playback needs space. Zero or an absent key disables
the pass. Mode 1 compares, as does SoundFileCache=2 with either enabled preload mode.

**Measured** Class A check at code edb4250, OBNG.dll 1047c0cbb4bda4b5, `211902-slot1`.
37 complete files, 8,294,086 bytes, independently reopened and compared at load in 20.593 ms
including both reads. Playback used the game's answers alongside the prepared ones. 32 prepared
opens, 956 read and seek comparisons through the last summary, zero differences at either stage.
BirdPreloadTest, SoundFileCacheLogicTest, WavFillLogicTest and BodyTexturePreloadLogicTest passed
on 32-bit clang. BirdPreloadTest also passed with 64-bit GCC and address and undefined behavior
sanitizers.

**Measured** Comparison identifiers are `obng-priory-gallop/20261228-HHMMSS-slot1`. Same code,
OBVR 16f19d0903a2b857, OBNG.ini e0e906629c7ffa60 before overrides, isolated exclusive runs with
the Dream Air stand-in at 72 Hz, 1536 x 1536 per eye, Proton, no SteamVR.
Use the long-range settings and interval exclusions in [the mounted ride](cell-change-hitches.md#2026-12-28--mounted-ride-east-from-weynon-priory).
GrassTerrain, GrassEmpty, AttachBoundReuse and WavFill at 2, SoundFileCache at 1.
`[Probe] SlowCalls=1` plus `BirdSounds=1` records both bird folders including calls below 3 ms.
The optional probe checks the five bytes at 0x006AAF23 before timing the original buffer call.
It buffers records per summary. Pick covers 0x006A9CD0, open includes a cache fill on first use,
create covers the DirectSound call and copy covers WavFill. These parts leave some of the outer
call unaccounted for. Keep calls ending during work in retained intervals from gallop to finish.
Means and maxima are in ms. The two conditions differ only in BirdPreload. The game randomizes calls.

```sh
python3 tools/re/ride-frame-split.py RUN --hz 72 --skip-after 3 --from gallop --to finish --birds --lines 0
```

| Run | Preload | Distances | Late / total | Work mean / max | Interval mean / max | Bird calls | Total per call mean / max | Load pass |
|---|---|---|---|---|---|---|---|---|
| 212151 | off | 6429, 6164 | 285 / 1439 | 12.74 / 34.80 | 16.66 / 41.67 | 7 | 0.5703 / 1.3024 | — |
| 212413 | on | 6390, 6108 | 314 / 1408 | 12.82 / 38.30 | 17.04 / 41.67 | 11 | 0.1522 / 0.2983 | 12.847 |
| 212931 | on | 6420, 6086 | 293 / 1432 | 12.83 / 33.17 | 16.74 / 41.67 | 0 | — | 11.902 |
| 213153 | off | 6410, 6111 | 306 / 1419 | 12.78 / 31.14 | 16.89 / 41.67 | 11 | 0.4509 / 0.8953 | — |

**Measured** 212644 failed the course check (heading −84.8°, distances 40.3 and 0) and was
excluded. All four retained runs started at 93°. No cache evictions through the last summary.
At the last summary the cache held 13.9 and 16.6 MiB off, 19.9 MiB in each enabled run.
Across all summaries, including the time outside the gallop, the 51 control calls averaged
0.4713 ms with a maximum of 1.3437 ms. The 38 prepared calls averaged 0.2093 ms with a
maximum of 0.8891 ms. The pilot 211047 (40bd5ec) also had no bird call over 3 ms.

**Measured** Pooled retained gallop calls, mean / maximum in ms.

| Mode | Calls | Total | Pick | Open | Create | Copy |
|---|---|---|---|---|---|---|
| Off | 18 | 0.4973 / 1.3024 | 0.0067 / 0.0132 | 0.3115 / 0.9504 | 0.1147 / 0.4320 | 0.0218 / 0.0450 |
| On | 11 | 0.1522 / 0.2983 | 0.0073 / 0.0132 | 0.0025 / 0.0049 | 0.0829 / 0.2213 | 0.0333 / 0.0438 |

**Derived** The 15 control fills took 0.3733 / 0.9504 ms to open. The three ordinary cache hits
took 0.0028 / 0.0038 ms, close to the prepared hits. Preloading moves the first read to the
loading screen. All 11 retained prepared hits came from one ride. The paired work means were
12.76 ms off and 12.83 ms on, maxima 34.80 and 38.30. The late shares were 591/2858 (20.68%)
and 607/2840 (21.37%). No consistent frame improvement. The largest work interval in each run
was at 28.92–29.19 s. In 212931 no bird call occurred during the entire gallop.

**Measured** Separate diagnostic `20261228-213215-slot2` with preload, 6,378 and 6,084 units.
Added F1–F22 from `tools/hand-scripts/obng-priory-gallop-timed.ini`, PauseWaits and LoaderWaits
(OBNG.ini 6d2a228df539c424). Excluded from the paired comparison. As in the previous mounted
profile, align each UpdateStep 0x0040D800 by subtracting its duration from its end tick.
Each start below falls inside the listed update, within 0.37 ms of the preceding present end.
UpdateStep also covers the following render and wait. Nested times must not be added again.

| Seconds after gallop | Interval | Render | Update | Timed work during update |
|---:|---:|---:|---:|---|
| 9.51 | 27.76 | 11.14 | 15.53 | 12.55 in nine grass updates 0x004EB3F0 |
| 18.73 | 27.78 | 6.81 | 11.98 | 8.93 in nine grass updates |
| 18.80 | 27.78 | 8.20 | 10.76 | 8.17 in IOManager 0x00433590 |
| 23.48 | 41.66 | 11.15 | 21.31 | 13.36 in GridArrayLoad 0x00444340, including 6.06 in five AttachModels 0x004D5BD0, 3.04 in 25 cell attaches 0x004441A0 and 2.39 in the distant update 0x00483D60 |
| 29.33 | 41.67 | 8.82 | 23.21 | 18.11 in nine grass updates, longest 6.59, plus 1.78 in IOManager |

**Derived** No bird call overlapped those five updates. At 29.33 s grass alone exceeded the
13.89 ms period. The next useful split is the cost per cell inside that nine-call burst, including
the amount of actual grass built. **Unverified** The specific stage responsible for the older 20.54 and 20.23 ms
bird calls remains unknown. Neither returned in the controls. Performance with SteamVR, long rides or other
sound packs remains untested. No deployment.

## Levers left (not built)

- A sound's first play: the folder's other files read on a worker when its listing is first kept (the menus'
  sounds are a handful of files), or the UI folders at the loading screen. The game's file open on another thread
  is what the loader's thread does already; not read through for the sound files.

- The figure kept between opens instead of destroyed at the close: 1.0 - 1.2 ms an open. It needs a rule for when
  the kept figure is stale (equipment changed while the menu was shut); class B.
- The inventory's refill: only what changed, or the tiles kept; not read further.
- The first open's 4.6 - 5.1 ms of 2D render: once a session.

## The close's fade keeps menu mode on (2026-11-27, from OBVR's tablet: the world froze after each close)

- **Menu mode is a state byte (read).** IsMenuMode 0x00578F60 is "the interface manager (0x00B3A6E0) has +0x1C and
  its byte +0x08 is not 1". +0x08: 1 the game; 3 the menus opening (set by 0x0057D640), 5 then 2 menu mode
  (0x00583E60); 4 leaving, set by 0x0057CEE0 (which runs the Tab menus' close 0x0057CC00) and 0x0057CFE0 when the
  last menu closes. 0x00583F40 walks the menus' fades and sets 1 again only when none still fades (+0x09 clear) or
  one of two flags at 0x00B333A0 +0x51/+0x52 is set - then the cursor and the HUD come back (0x0057D940(1)).
- **During those frames the stack is empty but the HUD's (measured in OBVR's harness 2026-11-26, about 17 frames at
  72 Hz; in Nadi's Windows game 22 frames at 90 Hz, 0.24 s, OBVR.log 2026-11-27).** Every subsystem that asks
  IsMenuMode pauses as in any menu, so the world stands still for the fade after the menus are already gone.
- **The mouse click is the release (read).** The interface's update 0x005821F0 reads button 0 through 0x004031E0:
  kind 0 held, 1 went down this frame, 2 came up this frame. The menu's click (vtable +0x0C) and the click sound run
  on kind 2, on the tile hovered (+0x98/+0x9C), when the tile the button went down over (+0xA0) is none or that one.
  While the button is held the hover does not move. A press cannot be taken back: any release clicks.
- OBVR's answer: the world that ran behind its tablet's menus runs on through that fade (its redirected IsMenuMode
  sites answer "no pause" while the stack holds only the HUD's menus after them); the engine's state is left alone.
- **A modern engine:** a menu's fade-out is presentation only - the simulation's pause follows the menu's logical
  close, not the end of its animation; and a pointer's press and release are separate events a widget can cancel
  (pointer-cancel), so a touch UI can show the press at once and still turn it into a scroll.


## Menu XML: read, stripped and scanned at every open - `[Route] MenuFileCache` (2026-12-07)

Status: class A, check and served paths exercised on Windows below. Prior art in `remastered-perf-fix-prior-art.md` section 3.

- **Read** (Oblivion.exe.Backup, md5 cdd2f0c5eff198d4f26b7b5b54ce4930; tes4decomp `Oblivion/Interface/Menu.cpp`:380,
  `Tile.cpp`:410 and :2388): `Tile::ParseFile` 0x0058DBD0 -> `Menu::GetXML(name, abAdd)` 0x00585220 (cdecl, `push esi; push
  edi; mov edi,[esp+0Ch]`) -> `CompressAndStoreXML` 0x00584F10 (opens the file through 0x00431130 = the file finder, reads
  it whole, strips it). GetXML looks the name's last path part up in `Menu::XMLHash` (0x00B13948, `FUN_0055E000`) and fills it
  through 0x00412D30 only when `abAdd` is set. **Read** (rea-all, a grep for the two call forms): the only callers of GetXML
  are ParseFile and AddIncludeDirectives, both with `abAdd = 0`, so the hash is never filled.
- **Read, ownership:** the result is a new `XMLStorage { UInt32 size; char* bytes }` - 8 bytes from the game's heap
  (0x00401F00, `FUN_00401F00(8)`) and the bytes from the same heap (`FUN_00401F00(size)`); ParseFile deletes the storage and
  its bytes at its end (tes4decomp `Tile.cpp`:2671 - 2674), AddIncludeDirectives deletes an included storage when its
  `abDelete` is set (always, from ParseFile). So a cache must hand out a copy from the game's own heap.
- **Read, the include scan** (0x00589110, cdecl(storage, abDelete), `sub esp,238h`): per byte a window of eight, a byte above
  0x60 lowered by 0x20, `__stricmp(window, "<INCLUDE")`. **Derived:** a match is "<include" in any ASCII case (a byte above
  0x60 that is no letter becomes no letter of the word); the function returns its input when nothing matched and a new storage
  when something did, even if the tag was malformed. So a fast scan (memchr for `<`, then seven bytes) answers the same, and
  on "none" the input can be returned without calling the function. Tested against a model of the window with 6000 random
  inputs (`MenuFileCacheLogicTest`).
- **Derived, can a file change in a session:** the path is read through the file finder at every open, so a loose file edited
  (or added, or removed) under a running game is read anew at the next open; an archive entry cannot change. The route keeps
  the loose file's size and write time (`GetFileAttributesEx` on the game's relative path, `Data\Menus\...`) with each
  entry, takes both again at every open and drops the entry on any difference. **Unverified:** that a path given to the finder
  is always relative to the game's folder (every path read in rea-all starts with `Data\Menus\`); a path outside it would
  show "no loose file" and a loose edit would go unseen.
- **Measured here (files, not the game):** the vanilla `Oblivion - Misc.bsa` holds 89 `menus\*.xml` files, 1 220 804 bytes
  raw (stored sizes read from the archive's directory); Nadi's `Data\Menus` holds 22 loose ones, 377 948 bytes (a mod's
  config pages up to 49 KB). The cache is bounded at 32 MB (4 MB a file); all of them together would be about 1.6 MB.
- **Not built:** the Xbox's parsed-template cache (`Menu::XMLParsedHash`); the open of a menu still parses its text.
- **Gate:** `MenuFileCache=1` at a dialogue open, a container open and the Alchemy make (`alchemy-menu.md`: 59 ms the first
  time, 3.9 - 5.2 ms warm): the summary line gives ParseFile, read-and-strip and include-scan time per file. If read + scan
  together are under about 0.3 ms an open, stop there. Then `=3` through a play session: it must show 0 different, then `=2`
  and the same summary, and the open time against the `=1` run.

### Failed reads and copies (2026-12-20, 19a47bd)

- **Read.** In 0.1.4, a hit in check mode followed by no XML storage or a null
  data pointer returned before the comparison in `plugin/src/MenuFileCache.cpp`.
  This missed a difference between the cache predicting success and the game
  returning no data. In mode 2 a failed allocation for the text leaked the
  8-byte storage block before falling back to the original read. In the Steam
  1.2.0.416 EXE both 0x0058E22A (ParseFile) and 0x00589349 (AddIncludeDirectives)
  call 0x00401F20 to release that block.
- **Derived.** The copy now releases its unfinished block. The check counts
  failed reads on hits as differences, reports them by path, drops entries
  it cannot refresh and returns the game's result. A miss has no prediction
  to compare. The player default remains 0. No work was added to the frame loop.
- **Measured, tests.** `MenuFileCacheLogicTest` passed on Windows x86, including
  failures of either allocation, a complete copy with an embedded zero, both
  missing results on hits and misses, changed, empty and matching reads,
  invalidation and counter checks.
- **Measured, Windows Steam.** DLL MD5 c8e0f80969a5e515db7f2f5ad482e730 from
  19a47bd, `artifacts/evidence/menu-check-20261220-090820/`, OBVRHarness,
  Dream Air stand-in at 72 Hz. Two inventory opens and closes per start
  (first two cycles of `tools/hand-scripts/obng-menu-open-check.txt` with
  a five-second tail). Player INI with `SummaryTimer=1`, five-second
  summaries and the indicated cache mode. The local Windows PowerShell copy
  of the runner changed only the headset error text at line 841 to parse.
  - Mode 3, 20261220-090821, PASS. 57 reads, 33 comparisons with zero
    differences, 16 include checks with zero differences.
  - Mode 2, 20261220-090946, PASS. 33 copies (66,750 bytes), 24 original
    reads, nine scans skipped and seven performed. Both runs held 24 files
    totaling 267,916 bytes.
- **Unverified.** The failure inputs occurred only in unit tests. No evidence
  ties them to the reported GOG/MO2 startup crash (`other-plugins-code-patches.md`).
  No timing comparison, SteamVR, GOG or MO2 in these runs.

## A conversation over open menus (2026-12-22, from OBVR's tablet)

- **Read.** Every conversation's menu is made in DialogMenu::Create 0x0059ED30 (cdecl, speaker and greet topic),
  called from the NPC's activation for the player's own talk and for an actor's forced greeting alike. It adds the
  dialogue to the interface manager's stack (+0xE0) and closes nothing below it: vanilla pauses the world behind its
  menus, so no actor can greet there.
- **Measured.** With the world running behind the inventory (OBVR), a guard's arrest left the stack at pages + Dialog:
  both drawn, and the inventory back after the goodbye (OBVR `tablet-guard-arrest.txt`, 20261222-081133-slot1/2).
- **Read.** Dropping a fading menu's timer (0x00583CF0) makes the fade walk 0x00583F40 hide it in the same pass
  (0x00583D50 answers 1 for a menu without a timer).
- **Derived.** An engine that lets the world run behind menus has to close or suspend them when a conversation starts.
  OBVR closes them at the entry of 0x0059ED30.

## Market return with a full-rate desktop profile on Deck, 2026-12-28

**Measured** Steam 1.2.0416, Deck on AC, headless exclusive OBVR
slots with no SteamVR, 1280 × 800 back buffer, presentation interval
zero. Script [obng-market-return](../tools/hand-scripts/obng-market-return.txt)
c2e02ebd45fe2fc2, OBVRHarness, game base with Oblivion.esm and ten
official plugins, AI and sound on, grass end 8000, fade start 7000,
density setting 80. OBVR 16f19d0903a2b857 and base INI
93178bc12b9f1cde, [flat observer](../tools/bench/frames) a148a14
(ea3a743c68de1b75) in all four runs. Each script finished. All
four runner summaries are FAIL solely for missing eye textures,
display rate and IPD in desktop mode. The reader explicitly allowed
only that failure. No player game or save changes.

**Measured** A omits OBNG. B and C use 737940a, DLL c6a6d980f39e8a4f
and INI a41094df7af7635d. Reproduce the INI by applying
[full_rate.profile](../tools/bench/full_rate.py) at 2e468a3 to
the [grass control](../docs/subsystems/grass-fade.md#one-index-per-camera-update)
32ac86b1df7b19b8 then setting GrassSweep=2. GrassBound remains absent.
B uses LoadingBarWait=2 and C overrides just this key to 0.
The game's own update rates, assets and grass coverage apply to all
four. Keep the two OBNG settings separate when comparing loads.

**Read** LoadingMenu::WaitForBar (0x005ADB40) drives the bar at
0x005ADBA4. [LoadingBarWait](../plugin/src/LoadingBarWait.cpp)
mode 2 lets the bar catch up in one step after the real work.
This visibly changes progress. See [the wait](background-loading.md#loadingbarwait-class-b-visible).

**Measured** OBVR LoadTrace event durations in ms. The two events
before ready are separate. No filesystem cache flush between runs.
Read is MiB charged to the game by Linux, not total asset bytes.

| Slot 1 | Setting | Startup | Save | Market | Woods | Return | Loop passes on return | Read |
|---|---|---:|---:|---:|---:|---:|---:|---:|
| 224604 | A | 2057.2 | 2688.4 | 2653.8 | 2879.7 | 2463.5 | 6,627,299 | 48.3 |
| 224843 | B | 507.8 | 1586.0 | 1216.1 | 1486.6 | 1274.4 | 244 | 3.6 |
| 225131 | C | 487.0 | 2610.1 | 2213.7 | 2368.4 | 2236.8 | 6,642,124 | 5.0 |
| 225408 | A | 2107.6 | 2669.2 | 2539.4 | 2850.1 | 2434.8 | 6,495,010 | 1.4 |

**Derived** Against the second A with warm filesystem caches, C
saved 325.7, 481.7 and 198.0 ms across the three moves. B against
C saved another 997.6, 881.8 and 962.4 ms with the visible change.
These are whole-profile differences with a single run of each B
and C. Startup is a load event, not time since the process started.

**Measured** Main-loop intervals from market to out, woods to back
and repeat to done excluding the first three seconds and any menu
endpoints. The player faced −153.7°, 0° and −153.7° at the stops,
within 5 world units of the requested market coordinates. No active
combatants at either end of any reported interval. Time in ms, over
1/60 s counted before rounding. Linux process memory sampled at 1 Hz
with a precursor to [host.py](../tools/bench/frames/host.py) in
5a4d326. Rechecked with returns.py from that commit. The final row
of 225408 lost its process memory fields about 18 s after done as
the game exited. Discard only that row.

| Run | Stop | Mean | p95 | p99 | Worst | Over / total | Mean RSS / anonymous MiB |
|---|---|---:|---:|---:|---:|---:|---:|
| 224604 A | Market | 9.724 | 11.242 | 13.769 | 23.358 | 3 / 1747 | 450.2 / 307.0 |
| | Woods | 7.307 | 8.284 | 10.674 | 15.750 | 0 / 2325 | 449.5 / 297.1 |
| | Return | 8.361 | 9.444 | 13.035 | 30.862 | 5 / 2032 | 477.0 / 328.6 |
| 224843 B | Market | 10.036 | 11.388 | 15.082 | 19.722 | 9 / 1692 | 472.7 / 335.0 |
| | Woods | 7.103 | 8.227 | 10.301 | 14.538 | 0 / 2391 | 459.6 / 328.6 |
| | Return | 6.754 | 8.370 | 10.300 | 13.788 | 0 / 2515 | 512.5 / 369.6 |
| 225131 C | Market | 8.867 | 10.045 | 12.500 | 16.228 | 0 / 1916 | 473.9 / 330.7 |
| | Woods | 7.224 | 8.075 | 10.130 | 13.757 | 0 / 2352 | 478.7 / 325.8 |
| | Return | 6.079 | 7.038 | 9.782 | 14.212 | 0 / 2795 | 520.0 / 371.1 |
| 225408 A | Market | 7.917 | 10.147 | 11.803 | 38.286 | 2 / 2145 | 441.7 / 303.4 |
| | Woods | 7.271 | 8.471 | 10.617 | 15.476 | 0 / 2336 | 441.0 / 291.6 |
| | Return | 6.331 | 7.287 | 10.246 | 18.190 | 2 / 2684 | 460.0 / 325.3 |

**Measured** Peak RSS in run order was 478.7, 513.8, 521.4 and
473.4 MiB. No sampled process swap.

**Derived** The two controls differ by 1.807 ms on first arrival
and 2.030 ms on return. World simulation continued and bystanders
could move. There is no reliable market FPS change here. On return
B held 41.0 MiB more anonymous memory than the first A and C held
45.8 MiB more than the second A. Repeated visits are needed to
separate startup and cache costs from continuing growth.

**Unverified** A leak, cold-storage benefit, performance on modded
saves, Windows, SteamVR or a real headset.

## WAV cache allocation and failed reads on Deck, 2026-12-28

**Read.** MMIOReadBSFileProc at 0x006AAAA0 reads the BSFile handle
at MMIOINFO +0x30 (0x006AAB22). Without it, 0x006AAB29 returns
0x105. With a handle, 0x006AAB3C calls 0x0042C8E0 and 0x006AAB41
adds the returned count to the disk offset. The independent BSFile
and NiBinaryStream declarations agree with this path. A valid read
can return 261 bytes. The old OBNG fill treated negative or oversized
counts as EOF and could keep the valid prefix of a failed read.

**Derived.** Class A, 4ee22ba. [ReadContents](../src/engine/sound/SoundReadLogic.h)
keeps the original 64 KiB requests and first checks the handle.
A failed allocation in the scratch or payload buffer or an invalid
count now leaves the path eligible for retry. The playback fill
reopens the original file and never publishes partial data. Crossing
1 MiB bypasses another fill as before, without appending the oversized
suffix. [Route] SoundReserve=1 asks for a bounded RIFF/WAVE length
after a full first chunk. Only the original read counts decide
the bytes and EOF, including trailing bytes in loose mod files.
Zero or absent leaves the previous growth strategy. Eviction still
uses the same 24 MiB logical budget and LRU order. Capacity is
tracked separately, excluding maps, allocator overhead, scratch
buffers and data still pinned by a reader after eviction.

**Measured.** The 32-bit suite and the 64-bit address and undefined
behavior sanitizer test exercised short and invalid reads, headers
up to UINT32_MAX, trailing data, limits, retries, duplicates and
evictions. [Forest check](../docs/subsystems/scene-update.md#request-child-flags-and-bounds-at-the-selected-loop-entry-2026-12-28)
234417-slot1 used SoundReserve=1, SoundFileCache=2 and BirdPreload=2
(in compare mode). 12,428 answer checks and 37 complete preload
re-reads (8,294,086 bytes), zero answer, folder or preload
mismatches. Last summary 105 cached files, 20,929,942 payload bytes
and the same capacity. **Unverified.** A read failure was not seen
in play. The allocation counter alone cannot explain process RSS.

**Measured.** [Six return trips](memory-and-address-space.md#six-market-returns-with-full-update-rates-on-deck-2026-12-29)
on 4ee22ba, 20261229-011626 and 012523-slot1. All 52 summaries in
the control had excess capacity, up to 4.66 MiB. The last had
24,869,842 payload bytes and 29,738,682 bytes of capacity in 123
files. With SoundReserve=1, capacity equalled payload in all 52,
ending at 24,895,028 bytes in 124 files. Neither reported a failed
read. **Derived.** Enable reservation in the player example for
the observed reduction in unused capacity. No change to logical
limits or the loading bar. Files and cache timing varied between runs.
**Unverified.** A frame, load time or process memory saving from this
single setting.

## PCM duration and DirectSound failure cleanup, 2026-12-29

**Read.** AudioManager::FillBufferFromWavFile at 0x006AABD0 in the Steam
image. The 16-byte mmioRead at 0x006AAD66 (WINMM import at 0x00A282DC)
feeds the PCM tag check at 0x006AAD6C without checking the returned count.
0x006AAEE9 and 0x006AAF03 divide by the sample width in bytes and the
sample rate in kHz. Integer truncation makes the divisors zero below
8 bits or 1,000 Hz. See Microsoft's [mmioRead return value](https://learn.microsoft.com/en-us/windows/win32/api/mmiscapi/nf-mmiscapi-mmioread)
and [WAVEFORMATEX fields](https://learn.microsoft.com/en-us/windows/win32/api/mmreg/ns-mmreg-waveformatex).
These limits follow from the EXE's arithmetic and do not define every
valid WAV format.

**Read.** The DirectSound buffer created through the slot at 0x006AAF05
is in EBP by 0x006AAF28. Failed Lock at 0x006AAF9C goes to 0x006AB11A,
which closes the file without freeing the format or releasing the
buffer. On a failed mmioAdvance, 0x006AB0F1 frees the format and
0x006AB116 unlocks the buffer. This path also leaves the new buffer
in the slot. The two pairs of calls at 0x006AC826 / 0x006AC855 and
0x006AC8D5 / 0x006AC900 can retry with the same slot.

**Derived.** Class A failure fix, 2bcab56. [Route] WavGuard=1
counts the decisions, 2 omits header counters, 0 leaves the reader
alone. The existing mmioRead import stays in use. A failed or short
read, or a zero divisor in PCM, selects the existing non-PCM exit via
the tag in the local copy. The two failure handlers clear the slot
before releasing the exact buffer if still owned. Failed Lock resumes
at 0x006AAF57 to free the format. Failed fill resumes at 0x006AAF67
to close without another unlock or free. Neither alters files, the
successful sample bytes or the original duration computation.

**Measured.** The 32-bit WavGuardOracleTest called the mapped original
0x006AABD0 with test ports for MMIO, allocation and DirectSound. It
reproduced both ownership failures. With the guards the same errors
left a null buffer, one release, one format free and one file close.
Only a successful lock had an unlock. Successful PCM returned 4 ms
with identical bytes. Further checks covered failed creation, short
reads, width and rate boundaries, a changed patch site, failed writes
and rollback. The pure logic tests also ran under 64-bit ASan and
UBSan.

**Measured.** 20261229-013421-slot1, 2bcab56 DLL 70ead291a5ba7493,
checked full-rate profile 9c49edddf44c41ad plus WavGuard=1,
SoundReserve=1 and DecalTriangle=2. The exclusive desktop fifty-fighter
script finished at 219.01 s with WavFill=2, all marks at 1280×800.
Harness FAIL solely for three absent headset lines. Last summary
11,496 headers passed, 11,496 fills, 854.3 MiB. No rejection, failed
advance, short file, discard or changed slot occurred. **Unverified.**
The fault cases were not seen in play. This is a crash-free scenario
and an injected failure test. It does not measure sound quality or
prove an improvement in frame time.

## WAV cache ownership when an allocation fails, 2026-12-29

**Read.** The previous open route allocated its reader in Serve,
potentially after closing the file that the original MMIO procedure
0x006AAAA0 would have kept. A failed unordered map allocation in Keep
or Prepare could leave the critical section held and the capacity
charged before insertion succeeded. In check mode a read allocated a
temporary copy as large as the request even at EOF.

**Derived.** Class A maintenance of SoundFileCache (aff06a3). Allocate
the reader and optional payload before opening the game file. A refused
fill releases the temporary storage and reopens from the beginning.
Leave a successful check's original alongside its reader. Charge only
a successful insertion. Release locks by scope and give the game's
folder list back on a failed name copy. A fallback to 0x006A9CD0
happens before the random draw. Check bytes directly in the immutable
payload using the same bounded cursor advance as the served read.

**Measured.** SoundOpenLogicTest, 32-bit and 64-bit ASan/UBSan,
injected failures in the reader, payload, table keys, nodes and bucket
storage. It covered a missing initial file, failed reopen, refused
insert, retry, preserved counters and a UINT32_MAX read with four bytes
left. No new INI switch. SoundFileCache=0 keeps the game procedure,
1 serves the bytes and 2 compares.


**Measured.** In the last summary of pal_gate 20261229-025409-slot1
(2d2c25d, DLL 23c71941ed33d5ea, full-rate checked INI 73d83567723b3444,
PaletteRows=1, SoundFileCache=2, BirdPreload=1) 11,345 opens included
144 whole reads into the cache and 11,201 opens from memory. No byte
or operation differences in 122,050 comparisons, no listing differences
in 11,303 picks, 15 prepared opens. The 147 retained files charged
25,147,066 bytes with zero excess capacity. No read failures returned
to the game. The exclusive desktop script finished after 219 s at
1280x800. The harness failed only its headset check with VR disabled.

**Unverified.** No game allocation fault was observed. The controlled
faults above are unit tests. No frame rate claim.

## Load timer and return to world rendering over twelve trips, 2026-12-29

**Measured** [the same three 962-second runs as the memory study](deletion-queue.md#twelve-returns-with-the-same-observer-2026-12-29).
The local labels here refer to those builds. A is original 060431,
B is aa06a5a 064434, Q is that build with only the external queue fix,
062111. Actual order A Q B. The two instrumented builds have
three-second summaries. Do not mix with the quiet c735047 comparison.

**Read** [returns.py](../tools/bench/frames/returns.py) 31d54fd
`--run RUN --allow-missing-eyes --all-transitions` takes the two
startup loads out before pairing by mark. Require one move, one load,
one transition into menu and one out in the same segment. The first
menu gap is the interval ending in the first menu Swap, the tail goes
from that Swap through the next non-menu Swap. Mark to resume starts
at the command mark. The difference is mark to resume minus the
internal OBVR load timer. It can span work on either side of that
timer. These clocks overlap. Maxima may come from different trips.

**Measured** all 75 segments met the menu test. First market, single
observations A / B / Q. Internal 2523.6 / 2255.7 / 2229.0 ms.
Mark to resume 3396.21 / 3055.57 / 3025.09 ms.
Each row below measures twelve trips, mean / maximum in ms.

| Leg | Arm | Internal load | First menu gap | Menu tail | Mark to resume | Difference |
| --- | --- | --- | --- | --- | --- | --- |
| Out | A | 2654.28 / 2731.20 | 2974.15 / 3121.44 | 240.55 / 298.93 | 3234.70 / 3321.12 | 580.41 / 629.12 |
| Out | B | 2503.11 / 2560.60 | 2574.71 / 2649.47 | 333.29 / 368.51 | 2930.71 / 3020.82 | 427.60 / 473.12 |
| Out | Q | 2488.12 / 2530.20 | 2554.15 / 2608.02 | 326.17 / 361.72 | 2900.13 / 2951.94 | 412.02 / 445.19 |
| Back | A | 2365.67 / 2467.50 | 2743.32 / 2833.42 | 231.98 / 288.91 | 2997.85 / 3072.86 | 632.18 / 700.35 |
| Back | B | 2165.96 / 2245.90 | 2334.88 / 2421.82 | 345.04 / 371.55 | 2701.26 / 2746.42 | 535.30 / 566.56 |
| Back | Q | 2116.22 / 2293.80 | 2297.48 / 2486.56 | 327.00 / 365.90 | 2645.13 / 2700.43 | 528.92 / 561.96 |

**Derived** compared with A, B took 304.0 ms less from mark to
resume on the way out and 296.6 ms less on return on average.
The shorter first gap more than covered the longer mean menu tail
(+92.74 and +113.06 ms). Q's worst internal return load was longer
than B's despite its shorter worst mark-to-resume measurement.
**Unverified** a queue-specific speedup, when a fade actually cleared,
input responsiveness, or cold-cache behavior. Repeated visits share
one process per build.

## Three desktop visits with the release builds, 2026-12-29

**Measured** [final matrix](../docs/engine-results-2026-12-29.md#reproduce-the-final-comparisons)
A original 073108, B 866c552 073346, C c735047 073823. Slot 1,
one round trip each in that order. Same observer and script
c2e02ebd45fe2fc2. All three scripts completed with only the
desktop headset messages missing. The full host, power and load-order
checks passed. The interrupted trial 073622 had no report and
contributed no measurements.

**Measured** use the same `--all-transitions` check as above.
The next table gives internal load / first menu gap / menu tail /
mark to first non-menu Swap in ms. Single observations.

| Arm | First market | Woods | Market return |
| --- | --- | --- | --- |
| A | 2631.4 / 3308.9 / 175.7 / 3497.1 | 2765.8 / 3145.6 / 142.6 / 3311.8 | 2455.5 / 2839.0 / 135.3 / 2996.1 |
| B | 2254.9 / 2860.5 / 315.5 / 3190.7 | 2452.7 / 2744.5 / 339.8 / 3113.1 | 2236.2 / 2481.1 / 349.2 / 2851.4 |
| C | 2245.1 / 2859.7 / 172.7 / 3045.8 | 2460.2 / 2534.2 / 203.6 / 2766.4 | 2230.7 / 2418.0 / 192.7 / 2630.7 |

**Measured** each visit from its mark +3 s to the next mark, retaining
complete desktop frame intervals outside menus. Timer and frame
clocks are separate. RSS is the process mean inside each window.

| Visit | Arm | Frames | Mean / p95 / p99 / worst ms | FPS | Over 60 Hz budget | Swap / rest mean ms | RSS MiB |
| --- | --- | ---: | --- | ---: | ---: | --- | ---: |
| market | A | 2187 | 7.767 / 9.071 / 13.163 / 47.954 | 128.76 | 7 | 4.561 / 3.205 | 444.79 |
| market | B | 1726 | 9.840 / 10.964 / 13.428 / 17.925 | 101.62 | 1 | 6.362 / 3.478 | 466.78 |
| market | C | 1872 | 9.071 / 10.288 / 12.709 / 19.311 | 110.24 | 3 | 5.915 / 3.156 | 467.09 |
| woods | A | 2334 | 7.278 / 8.422 / 11.748 / 22.238 | 137.39 | 1 | 3.607 / 3.672 | 432.68 |
| woods | B | 2382 | 7.131 / 7.842 / 10.596 / 14.409 | 140.23 | 0 | 3.526 / 3.605 | 458.33 |
| woods | C | 2457 | 6.915 / 7.832 / 10.128 / 15.061 | 144.61 | 0 | 3.653 / 3.262 | 469.87 |
| repeat | A | 2652 | 6.409 / 7.515 / 9.945 / 14.897 | 156.03 | 0 | 3.618 / 2.791 | 473.77 |
| repeat | B | 2765 | 6.147 / 7.030 / 9.038 / 14.141 | 162.69 | 0 | 3.573 / 2.573 | 507.61 |
| repeat | C | 2320 | 7.323 / 8.316 / 11.169 / 15.503 | 136.56 | 0 | 4.740 / 2.583 | 498.69 |

**Measured** the first market screenshots (04-market-game.png)
show two NPCs in the near foreground in B and neither in A.
The logged positions at market were 32296.6 69784.9 3511.9 in A
and 32300.0 69785.0 3511.3 in B. The two foreground NPCs were
absent on both return shots. In C the first shot also has two close NPCs,
in different positions. For repeat, all three first shots show
open foreground. At done in C a face covers much of the lower
right corner. The three logged positions differ by at most 0.1
unit at repeat and done. No player targets in these windows. The
woods had 0–2 active combatants in A and C, zero in B. Peak VmHWM
was 475.23 / 509.63 / 509.89 MiB. No VmSwap.

**Measured** comparing five-second slices at 3–8 and 13–18 seconds
after repeat, B had Swap means of 3.681 and 3.414 ms, C 4.692 and
4.737. The difference is already present in the first slice.
A separate check of the twelve visits above, same three-second
guard, showed the original's mean interval ranging 5.939–7.878 ms
across visits (worst individual interval 25.986 ms), aa06a5a
5.746–7.916 ms (35.058 ms). These are different runs and builds.

**Derived** the mark-to-resume measurements favor C, though the
internal woods load was 7.5 ms longer than B. C's second market
visit was 1.176 ms slower per frame than B, with 1.167 ms more in
Swap. Retain that observation. Changes in view and the variation
between visits prevent attributing it to a route. Neither the
first nor second market view establishes an FPS improvement.
**Unverified** a cold load, a specific cause for the extra Swap
time or sustained effects over other saves.
