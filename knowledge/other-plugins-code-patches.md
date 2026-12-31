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

## Oblivion Reloaded beside OBNG (source read 2026-12-19; run together the same evening, below)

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

**Measured, Windows Steam, 2026-12-20.** The two menu runs of 19a47bd in
`menu-open.md` passed. The second run's xOBSE log (lines 26, 28, 56, 163, 174,
176 and 178) reports AveSithisEngineFixes, BA_EngineFixes, EngineBugFixes,
Modern Engine Fixes, OblivionPerformanceRuntime, oblivion_display_tweaks and
OBNG loaded correctly. **Unverified.** Other mod versions, the exact INI tweaks
in the Nexus question and play beyond this scenario.

### Run together: Oblivion Reloaded E3 3.6.0mc beside OBNG 0.1.2 (2026-12-19 evening, measured and read)

A player's report for 0.1.x (Reloaded E3 and ENB/SweetFX): "randomly a weird texture/artifact, which may come from
my character and disappears when I move/change direction". Reloaded's archive (Nexus 51032) laid over the Linux
game's Data for a parallel slot with `tools/slot-overlay.py` and the runner's `--data-from` / `--plugin`, the flat
game (OBVR drawing nothing), HDR on and bloom off as its readme asks, the players' OBNG.ini
(`artifacts/reports/2026-12-19-bevilex/run.sh`, scenarios tools/hand-scripts/obng-reloaded-flat.txt and
-still.txt; runs in OBVR artifacts/hand-script/obng-reloaded-flat/ and -still/).

- **No crash** in eight runs through Weynon Priory outside, its house, the Market District and Talos Plaza
  (20261219-200722-slot1, -201159-slot1/2, -201954-slot1..4, the fix's run).
- **Measured, OBNG.log**: "actor shadows at rest - ... at 0040C91B reads A5 65 79 FF FF A1 CC 33, not the game's own
  bytes; nothing installed" - Reloaded is loaded first (its name sorts before OBNG's) and `ActorShadowEvery` stays
  off by itself. `TextureLockSkip` installs (E3 has no patch there). A first guess given to the player, a kept
  shadow map, is therefore wrong.
- **Measured, OblivionReloaded.log**: it loads 245 programs of its own, the multi-pass path's (SLS, SKIN, PAR) and
  the one-pass path's (SM3000 .. , SM3LL...) among them.
- **Read** (vkd3d-compiler on its compiled programs, its .hlsl beside them): its SLS2003.pso reads TEXCOORD0, 1, 4,
  6, 7, 8, 9, colour and specular and samples its sun shadow maps at s8 .. s10 (the game's: t0, t1, t7, v0, v1); its
  SM3000.pso reads TEXCOORD8 more than the game's and samples twelve cube maps (point light shadows) and no sun
  shadow map. So with OBNG 0.1.0 .. 0.1.2 beside it: `DrawInstancing` draws a group with OBNG's own vertex program,
  which writes the game's interpolators only - Reloaded's pixel program reads four (or one) nobody wrote, for every
  object that has copies in view; and `Lighting30Kinds` moves geometry from Reloaded's multi-pass programs to its
  one-pass ones, which have no sun shadows.
- **Not shown in a picture**: the harness's gamescope pictures of the flat game ran up to a place behind their marks
  and the weather differed between runs side by side (rain in one of four), so no pair of pictures of the same view
  with and without a route came out of these runs. The fault is read, not seen. Also in every run, OBNG idle
  included: the player's body pale pink outdoors (Reloaded's skin programs with this body mod, or DXVK) - not OBNG's.
- **The fix** (release-0.1.3 8f2941e, main 0296698; plugin/src/ShaderReplacer.{h,cpp}): with OblivionReloaded.dll
  loaded both routes stay off, asked at their install and once more at their first work (a plugin loaded after
  OBNG); a line each in OBNG.log. Run obng-reloaded-still/20261219-202750-slot2 beside Reloaded: both "off: OblivionReloaded.dll is loaded";
  a run without it (idle-play): both on as before. What a Reloaded player loses is these two routes' gain; no
  number of OBNG's was ever measured beside Reloaded.
- **The player's own OBNG.log** (artifacts/reports/2026-12-19-bevilex/log/paste.txt, 0.1.2, 64 plugin DLLs, NorthernUI):
  the draw instancing and the one-pass lighting both on, "actor shadows at rest ... not the game's own bytes; nothing
  installed" as in the runs here, and `Menu::GetXML` left alone (its entry reads E9 .. CC E9 ..: two jumps of other
  plugins). The title music there: built in 66.2 ms, given 77.2 ms after its RenderFile - 0.1.2's music fix measured
  on a player's Windows (0.1.1 on another player's: 3.0 s).
- **Read, follow-up on 2026-12-20.** The [screenshot](https://www.pasteboard.co/cclyaCymxK1b.jpg)
  shows broad diagonal brown bands across the view with fine bright streaks still visible.
  The player [reported the artifact again](https://www.nexusmods.com/oblivion/mods/56922?tab=posts&BH=0#comment-182077206)
  after being asked to switch both routes off. The [available log](https://pastebin.com/Lg7xp1NS)
  shows both on (lines 25 and 84) and predates that reply. A second player reports the same
  picture with ENB and Reloaded. **Unverified.** Which settings were active for the screenshot
  and what drew it. The two shader conflicts
  above do not establish its cause. A separate report of red and white flashing rectangles
  has no picture or log yet. Keep the two reports separate.
- **Unverified player report, Nexus 2026-12-20 10:31.** The first player could not
  reproduce the intermittent streaks with OBNG disabled. They appeared in both views
  and seemed to originate at the player's or an NPC's head. A nearby save and a log
  from an affected session would help isolate the responsible route.
- **Open**: ENB, Oblivion Reloaded Combined (same DLL name assumed, not checked), and a
  general test instead of a name (compare the bound pixel program's inputs with the vertex outputs).

### Oblivion Reloaded E3 Extended 1.0.0-beta beside OBNG (2026-12-31, measured and read)

[Nexus 56962](https://www.nexusmods.com/oblivion/mods/56962), by the author of Engine Refinements. It goes over E3
3.6.0mc and replaces OblivionReloaded.dll (`c449cc9848056332`, 869,888 bytes), its INI and its shaders. New for
OBNG: an occlusion culler of its own (`OcclusionCulling=1`).

**Measured.** Proton on the Steam Deck, flat 1280x800, HDR on, the players' INIs with a 5 s summary, one run each, runs
of 2026-12-31 in `artifacts/er-110-check`. OBNG 0.1.6 is `bf1960906bf0639f`, main is `f3aec95955e59274`.

| Beside E3 Extended | Weynon Priory, Market, Talos Plaza | Vilverin fire, third person |
| --- | --- | --- |
| nothing | 090829-slot2 | 091053-slot1 |
| OBNG 0.1.6 | 091137-slot2 | 091323-slot1 |
| OBNG main | 091446-slot2 | 091544-slot1 |
| OBNG main and Engine Refinements 1.1.0-beta | 091756-slot2 | not run |

All scripts ran to their end without a crash. The pictures show no missing or wrong surfaces and no streaks at the 26
marks of each orbit. Weather and heading differ between runs, so this is no pixel comparison. The runner's FAIL is the
missing eye textures and IPD of a flat run, nothing else.

OBNG leaves E3's places alone, as with 3.6.0mc: 0x007C78D0 (the culler's node walk), 0x007ACF40 (the alpha geometry
index) and 0x0040C91B (actor shadows at rest) are E3's, and draw instancing and the one-pass lighting are off
because OblivionReloaded.dll is loaded. AssetOptimizer installs on `main` and gets no texture to complete: E3 creates
them itself (`MemoryManagement=1`). With Engine Refinements as well, its ResampleCache chains to E3's function.

**Unverified.** Windows, frame times, long play, HDR10 output and E3 Extended's other presets.

### Stretched faces at the Vilverin fire with Reloaded E3 (2026-12-20)

**Read, Oblivion.esm.** The player described the fire before Vilverin Canosel.
Door 00049424 in Vilverin (0001663A) links to 00049B4A in Vilverin02 (000463F5,
Vilverin Canosel). Flame 00049253 and light 00066E50 are on the Vilverin side.

**Measured.** `tools/hand-scripts/obng-vilverin-faces.txt` on OBVRHarness, Linux
Proton, OBVR runner 63dc7d72, OBVR.dll 8bc039e9cb9f4050. With AI stopped, the
player stood at (-3260, -5710, about -2026) facing 190 degrees. R switched to third
person. The game's own vanity camera circled the player with the fire in front
of the player and a bandit nearby. Large dark and orange triangles crossed the
screen on the turn and cleared on the way round. The HUD remained intact.

| OBNG | E3 | Run under `artifacts/reports/vilverin/` | Orbit pictures with stretching |
|---|---|---|---|
| 0.1.3 b39f234 | Off | plain/obng-vilverin-faces/20261220-174321-slot1 | 0 of 26 |
| DLL absent | On | e3only/obng-vilverin-faces/20261220-175019-slot1 | 0 of 26 |
| 0.1.3 b39f234 | On | pilot/scout/20261220-173412-slot4 | 11 of 26 (02–04, 10–13, 18–21) |
| 0.1.4 4ad7183 | On | current-on/obng-vilverin-faces/20261220-180756-slot2 | 14 of 26 (02–05, 10–14, 18–22) |
| 0.1.4 VolatilePack off | On | current-off/obng-vilverin-faces/20261220-180913-slot1 | 0 of 26 |
| 0.1.4 VolatilePack shadow | On | current-shadow/obng-vilverin-faces/20261220-181149-slot3 | 0 of 26 |
| cb56145 VolatilePack shadow | On | fixed-shadow/obng-vilverin-faces/20261220-185817-slot1 | 0 of 26 |
| cb56145 VolatilePack on | On | fixed-route/obng-vilverin-faces/20261220-190044-slot1 | 0 of 26 |

**Measured, controls.** The script was the same throughout (SHA-256 prefix
055ffac1e30953ee). The E3-only and 0.1.3 + E3 slots matched on save, game INI,
load order and every OBSE DLL except OBNG.dll. Both E3 logs show VolumetricLight.fx
and 21 SkinVanilla programs loaded. With E3, OBNG.log shows draw instancing and
Lighting30 kinds off, the actor shadow patch refused at 0x0040C91B and
VolatilePack on. Local film `Vilverin-OBNG-comparison.mp4` pairs the E3-only
and 0.1.3 + E3 captures by scene, with an approximate 3.5 s offset.

**Measured, 0.1.4.** Both slots loaded the Windows release (4ad7183, DLL
SHA-256 prefix cd20d1d6ca7edde5). The plugin DLLs, save, game INI, load order,
E3 INI and Skin.ini matched. Only line 100 of OBNG.ini differed, via
`--plugin-set OBNG.ini:Route:VolatilePack=0` on the second run. OBNG.log
confirmed the hook at 0x00763130 on the first run only. The local side-by-side
film `Vilverin-0.1.4-VolatilePack.mp4` shows the distortion appearing and
clearing on the left while the same turn stays clean on the right.

**Measured, 0.1.4 shadow.** Starting from the off run, add `--exclusive` and
three `--plugin-set` overrides, `OBNG.ini:Shadow:VolatilePack=1`,
`OBNG.ini:Log:SummaryTimer=1` and `OBNG.ini:Log:SummaryEverySeconds=10`.
Between the first and last summaries inside the turn (ticks 114771226407 to
115271748125, between marks third and orbit-26), the cumulative counts rose
from 5,142 checks and 10 mismatches to 97,608 and 17,591. Of 92,466 packs
that OBNG would have skipped, **17,581 differed** outside the unwritten
colour entry. In OBNG.log the same record 5B0AC0A0, data 1D1B2F60, 3,515
vertices, appears with declaration 11001038 (stride 72), then 110007E0
(stride 88), then 11001038 again. These handles belong to this run only.

**Read.** E3's [actor shadow draw](https://github.com/mcstfuerson/TES-Reloaded/blob/09af875ec77a8a3f64fc46faa44efe10bfe0c589/TESReloaded/Core/ShadowManager.cpp#L567-L586)
packs each skin partition before binding its streams. Its [Oblivion wrapper](https://github.com/mcstfuerson/TES-Reloaded/blob/09af875ec77a8a3f64fc46faa44efe10bfe0c589/TESReloaded/Framework/GameNi.h#L3053)
calls NiDX9Renderer::PackSkinnedGeometryBuffer (0x00763130) with force off.
OBNG's `plugin/src/FastVolatilePack.cpp` hooks that same entry. Both modes
move volatile records to unshared buffers. Shadow always repacks and checks
the staging bytes on a proposed skip. Route takes the static early return
on a skip. In 0.1.4 the decision in `src/engine/render/VolatilePackLogic.h`
checked the source, allocation and last buffer writer but omitted the vertex
declaration. The early return at 0x0076317C bypasses both the stream pack
and the stride store at 0x0076FEB8 (see `re/functions/0x0076FE20.md`).
See `knowledge/skinned-vertex-streams.md` for the original test without E3.

**Derived.** The same positions and normals can require a different byte
layout on the next draw. Each record holds only its most recent pack, so
switching back to the first declaration must also repack.

**Fixed, class A, cb56145.** Reuse requires the same nonzero declaration
as the last successful pack for the record. A failed pack (AL zero), missing
declaration or unreadable source invalidates that layout. A change of
declaration alone leaves the saved positions and normals intact.

**Measured, cb56145.** Both reruns used `--exclusive`, the 0.1.4 player INI
with `[Route] VolatilePack=1` and the two log overrides above. Only the
diagnostic added `[Shadow] VolatilePack=1`, which takes precedence. The save,
game INI, load order, E3 settings, script and other OBSE DLLs matched the
0.1.4 on run. The two fixed DLLs (SHA-256 prefixes f5e0b58e47033870 and
583e15b7156fbc39) differed only in the PE timestamp.

- Shadow compared **90,478 proposed skips with zero mismatches** by the
  last summary. Between the first and last summaries inside the turn
  (ticks 139437915350–139838317115), 42,816 comparisons, zero mismatches.
- Route at 0x00763130 skipped **22,236** packs and repacked **33,110**
  for declaration changes between ticks 140915131941 and 141315533616
  inside the turn. No stretching in 26 pictures, down from 14 in 0.1.4.
  The local film `Vilverin-VolatilePack-fix.mp4` pairs those two runs
  with the optimization enabled on both sides.

**Unverified.** Which actor's geometry stretched, whether an NPC alone
would reproduce it and the reporter's exact OBNG version.

**Replay.** Use `../OBVR/tools/hand-script-run.py` with the scenario above and
`--headless --no-steamvr --parallel --shot-width 1920 --run-timeout 240`. Leave out `--light` to
preserve the game's lighting. Use the release DLL and INI via `--plugin`.
For E3, unpack the [3.6.0mc Volume Light Preset](https://github.com/mcstfuerson/TES-Reloaded/releases/tag/v3.6.0mc)
into a private folder and change only `Shaders/OblivionReloaded/Skin/Skin.ini`
to `UseVanillaShaders = 1`. Pass the `--data-from` arguments printed by
`tools/slot-overlay.py` and the three OblivionReloaded files (.dll, .ini, .Weather.ini) via
`--plugin`. To omit OBNG, use `--data-from OBSE=...` with a private copy of
OBSE containing the E3 files and no OBNG.dll. Keep the same game settings on
every side (one `--game-ini` per entry).

```text
BlurShaderHDR:bDoHighDynamicRange=1   BlurShader:bUseBlurShader=0
Display:iMultiSample=0               Display:bShadowsOnGrass=1
Display:bDoCanopyShadowPass=1        Display:bDynamicWindowReflections=1
Water:bUseWaterReflections=1         Water:bUseWaterDisplacements=1
```

**Measured, verdicts.** The flat runs completed the script, including the
third-person and orbit checks, with 0.0 units moved. The runner reports FAIL
for missing eye textures and IPD with headset rendering disabled. Read the
Problems section for any further failures. Inspect the `*-orbit-*-game.png`
pictures in sequence. Gamescope captures can lag the marks and the orbit
continues while the queue drains, so picture numbers do not identify angles.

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

## Engine Refinements alongside OBNG, 2026-12-20

**Measured.** The functional run `proto-counter-check/20261220-184329-slot1` used
the 107-entry Better Cities and Unique Landscapes profile from `ef7ac44`,
OBNG 0.1.4 (`4ad7183`) and [Engine Refinements 1.0.0-beta](https://www.nexusmods.com/oblivion/mods/56849?tab=description)
(`128053d80e989c2e`, repack INI with exit, grass and ready-lock counts and
strip, cell and grass snapshot verification). No Engine Tweaks. Linux with
Proton, OBVR stand-in at 90 Hz, full Dream Air resolution for texture testing.
The Market District and Anvil camera positions appear in OBVR.log before
console exit. The exit counters cover startup, travel and both scenes combined.
The harness recorded PASS before the supervising process exited with status
143. The data below comes from the plugin's own completed counter lines.

| Mechanism | Measured activity | Derived interpretation |
|---|---|---|
| HavokStripCache, 0x00915D3F | 218,875 cached lookups compared with a walk, zero differences, 1,630,950 other walks | Strong candidate for a separate collision lookup experiment. Verification also ran the original search. |
| EnableChildIndex, 0x0042657D | 140,025 inserts, 3,955 parents, 100,921 children on one parent, no duplicates | Repeated membership checks on a long list merit an isolated startup test. Verification was off. |
| StripJoin, 0x00A7F29C | 6,721 strips became 15 on 15 objects. Index count grew from 29,333 to 45,144 | Test draw calls, geometry and index cost together. Strip count alone gives no frame-time saving. |
| BillboardBatch and LODRootRefresh | 1,686 billboard and 795 distant updates deferred, six flushes. One partial and one full root refresh | Test LOD-heavy transitions and invalidation next. |
| CellPropsOnce | 50 repeat rebuilds skipped, zero geometries compared | The verification had no geometry coverage. |
| GrassRetain | Four snapshots, 16 destroys skipped, zero mismatches, 337 empty builds, zero cache hits and deferrals | A grass-heavy route would test reuse and its time budget. |
| Equipment cleanup | 84 nodes cleared across 33 actor releases, zero outside the root | A lifetime safeguard. No prevented crash established. |
| LODFileIndex | 123 folders listed, 529 loose checks passed to the OS, no negative answers served | Limited opportunity on this route. Compare with OBNG's existing loose file listing before adding an index. |
| SceneGraphMath and corpse settling | Morph and four scene graph operations installed. No corpses processed | Isolate the arithmetic with stepped comparisons. This run cannot evaluate sleeping bodies. |
| TopicSort, VoiceCache, loader and resampling | 6,634 topics sorted. No voice lines, zero grid crossings recorded, 19 actor finishes, zero qualifying resamples | OBNG already routes topic sorting and voice decoding. This sample gives no evidence for additional voice or resample reuse. |

**Read.** [The source at tag 1.0.0b](https://gitlab.com/arafuse/protopluginobse/-/tree/1.0.0b/ProtoPlugin/Refinements)
uses a table on the main thread for eligible collision data with at least
16 strips. Its ResampleCache considers textures with a non-power-of-two
dimension and a default 20 ms build threshold. OBNG's [DDS route](asset-optimizer.md)
accepts only powers of two. Both patch the same 2D call.

**Measured.** In `obng-dds-bc-both/20261220-185251-slot1` with `9dd1bf2`,
Engine Refinements identified OBNG at 0x007610D3 and declined its ResampleCache.
OBNG logged 113 cached uploads, zero retries and zero preparation errors.
Other overlaps include the ready-texture site A (0x0077ACB8), the grid
crossing (0x00444FB0) and the stream cleanup area (0x00713CC2). The governor
failed its cycle calibration under Proton. **Derived.** Keep OBNG as the base
and test the two indices independently. **Unverified.** Isolated FPS effects,
native Windows behavior, long play and alternative plugin load orders.

### Shared texture creation with Engine Refinements 1.0.0-beta

**Read, `e90ed6e`.** The only caller at 0x007610D3 reaches the game's
0x009A1AC8 thunk. Its operand and the PE import directory both identify
0x00A28364 as the D3DXCreateTextureFromFileInMemory slot. The beta's
[ResampleCache](https://gitlab.com/arafuse/protopluginobse/-/blob/1.0.0b/ProtoPlugin/Refinements/ResampleCache.cpp)
forwards to that thunk. Its non-power-of-two candidates and OBNG's power-of-two
inputs are disjoint. With the verified 718,848-byte companion (SHA-256
`128053d80e989c2e12014a4a40fe962d88f0f4bb1096f8edbfe595aeb480dda3`),
OBNG leaves the call to the companion and uses a checked compare-and-exchange
on the game's import. It forwards directly to the original export. This avoids
recursion and never changes the companion's executable or INI. With no peer,
OBNG uses its original call patch. A different peer build, an unknown owner
or a changed thunk or import disables the DDS route. All decisions happen
at installation. `[Route] AssetOptimizer=0` disables the entire path.

**Measured, OBVR stand-in 90 Hz, Proton, 20261220-195335-slot1, 107 entries,
OBNG DLL `70b0da4967e6825d`.** The camera reached the Market District and
Anvil. Both plugins installed. Engine Refinements logged the chain from
0x007610D3 to 0x009A1AC8. OBNG logged 115 cached uploads, zero D3DX retries
and zero preparation errors. The worker reused 346 loose entries and 107
stream entries. Engine Refinements also installed StripJoin and HavokStripCache,
reported 140,025 EnableChildIndex inserts, and left 0x0077ACB8, 0x00444FB0
and 0x00713CC2 alone. A repeat Windows test under Wine checked the original
top level on 371 of 371 loose files. A second scan reused all 346 unique
entries with no new conversions. The relinked preview `bd5697a8dd33fe94`
differs only in the PE timestamp (two bytes).

**Measured, standalone, 20261220-200659-slot4.** The relinked preview also
passed both camera checks with no Engine Refinements DLL. A fresh worker
built all 346 loose entries, with 18 logged cached uploads, no retries and
no preparation errors. The previous standalone attempt ended in the queue
before the game started. Both reported scenario runs reached the end.
The paired run had a pre-existing cache, so its upload count cannot serve
as a speed comparison.

**Unverified.** A cache hit for a qualifying non-power-of-two texture in
Engine Refinements, alternative load order in the game and native Windows.
The other three overlaps retain a single owner. This test establishes the
shared installation and OBNG cache use in these scenes.

### Engine Refinements 1.0.1-beta, 2026-12-22

**Read.** The [1.0.1b tag](https://gitlab.com/arafuse/protopluginobse/-/tree/1.0.1b)
(DLL `2f01fdf39f191fc7`, 720,384 bytes) leaves ResampleCache as it was in 1.0.0b.
It changes what the peer notices: BudgetGovernor now claims the drain's budget
read at 0x004335D4, where OBNG's TaskEndBudget sits, and stays off when that is
taken. VoiceCache and LODFileIndex log a hook at the enclosing function's entry
(0x006A9E00, 0x0042C1D0, 0x00431800). Its INI advises `bCacheVoiceAudio=0`
beside VoiceDecode. TopicSort still redirects 0x0044F8F6.

OBNG's shared texture route accepted listed DLLs only, by length and SHA-256,
until [2026-12-31](#engine-refinements-110-beta-2026-12-31).

**Measured, OBVR stand-in 90 Hz, Proton, single pass, the 107-entry profile,
Market District then Anvil, OBNG-player.ini and the peer's packaged INI.** All
runs PASS (`artifacts/er-101-check/runs`). OBNG build `6a466978f5658737` on
`594b3f2` unless noted. The last two rows ran with `SummaryTimer=1`,
`SummaryEverySeconds=10`. The player INI alone writes no summary lines here.

| OBNG | Peer | Run | AssetOptimizer |
| --- | --- | --- | --- |
| `c457c824bdd44bb0`, before the change | 1.0.1 | old-101, 145420-slot1 | off, unknown companion |
| new | 1.0.1 | new-101, 145423-slot2 | shared, 346 eligible, 0 failed |
| new | 1.0.0 | new-100, 145426-slot3 | shared, 346 eligible, 0 failed |
| new | 1.0.1 | new-101-uploads, 145827-slot1 | 127 cached uploads, 0 retries, 0 errors |
| new | 1.0.0 | new-100-uploads, 145830-slot2 | 126 cached uploads, 0 retries, 0 errors |

**Measured, pictures.** Repeats with `MonitorMenusOnly=0` (150023-slot1 with
1.0.1, 150026-slot2 with 1.0.0) also PASS. With 1.0.1 the Market District and
Anvil show no missing or wrong textures in the monitor picture. With 1.0.0 the
market picture was taken during loading, so only Anvil was seen. Weather and
actors differ between runs, so this is no pixel comparison.

With both at their defaults, EnableChildIndex installs twice at 0x0042657D. The
peer answers 140,025 adds and passes 3,955 on to OBNG, with no errors on either
side. Redundant, not harmful in these runs. The peer's crossing pair, texture
site A and stream cleanup still yield to OBNG.

**Unverified.** The BudgetGovernor claim: its cycle calibration fails under
Proton before it matters. Native Windows, a reversed load order, long play, and
frame times with 1.0.1 (these runs shared the machine and were not timed).

### Engine Refinements 1.1.0-beta, 2026-12-31

**Read.** The release/1.1.0b source (DLL `c23d33f14e4d6f38`, 728,576 bytes)
leaves ResampleCache as it was in 1.0.1b and adds five fixes, all on by
default: `bStopActorListSpin`, `bAttachCreaturePartsOnce`, `bClimbShortStairs`,
`bGetUpWhereBodyLies` and `bFindGroundUnderHugeActors`. None of them changes a
frame time on purpose. `bAttachCreaturePartsOnce` patches 0x004E1734, the
instruction after JoinBodies' call at 0x004E172F; no byte is shared.

**OBNG's version list is gone.** Until this day `kCompanions` named the DLLs
with which OBNG shared the texture path, and every new release switched
AssetOptimizer off until OBNG had an update of its own (measured with 1.1.0:
"unknown companion", base-er110-dds). The route now takes only the import
0x00A28364, with or without a peer, and never the call at 0x007610D3. It checks
what it depends on: the thunk's bytes and the import's original value.

- **Derived.** A peer that forwards to the thunk reaches OBNG, in either load
  order. One that creates the texture itself does not, and OBNG then adds
  nothing there. Reloaded E3 is such a peer: its MemoryManagement hook
  replaces the call with D3DXCreateTextureFromFileInMemoryEx (read).
- **Read.** A peer that makes mipmaps of its own gets no second set:
  `Candidate` refuses a source with more than one level.

**Measured, OBVR stand-in 90 Hz, Proton, single pass, the players' INI with a
5 s summary, the peer's packaged INI, runs of 2026-12-31**
(`artifacts/er-110-check`, `obng-dds-cache.txt`: Market District, then Anvil).
All PASS. The scene's textures come from a DDS cache that was already warm.

| OBNG | Peer | Run | AssetOptimizer |
| --- | --- | --- | --- |
| `9611453a`, before the change | 1.1.0 | 085034-slot1 | off, unknown companion |
| `f3aec95955e59274`, import alone | 1.1.0 | 090528-slot2 | 102 cached uploads in the first window, 0 retries, 0 errors |
| `f3aec95955e59274`, import alone | none | 090658-slot2 | 103 cached uploads in the first window, 0 retries, 0 errors |

The peer logged "texture create 007610D3 chained to 009A1AC8" beside the new
route. It still yields 0x0066C162 (GrassRetain) and 0x0077ACB8 to OBNG.

**Measured, JoinBodies beside `bAttachCreaturePartsOnce`**
(`obng-engine-refinements-fish-zombies.txt`, a build of 685c9c3 that took the
texture call as before). Five slaughterfish and four zombies, saved, another save
loaded, the first loaded again. The peer skipped five second bodies, all fish,
none of a joined model. OBNG joined the same 68 shapes to 12 with the peer
(085747-slot1) and without (085521-slot1). No crash.

**Unverified.** A build of the peer that creates textures another way, a load
order with the peer first, native Windows, long play and frame times.

### Flight over cell borders with and without Engine Refinements 1.0.1-beta, 2026-12-22

**Measured.** OBNG `6a466978f5658737` with OBNG-player.ini on both sides, the
peer with its packaged INI. OBVR stand-in, single pass, 90 Hz, 4036x3376 an eye,
Proton, the 107-entry profile, `--exclusive`. 60 s of level flight from Tamriel
-33 -4 on heading 258 at about 580 units a second (33,000 units, eight cell
widths), noon, clear weather. Beats from OBVR's capture, 0.8-2.6 s after each mark
left out. Work is render plus update. Every valid run, no frame filtered:

| Run (`artifacts/er-101-ride`) | Side | Frames | Mean ms | p99 ms | > 11.1 ms | Longest ms | Late beats |
| --- | --- | ---: | ---: | ---: | ---: | ---: | ---: |
| runs/obng-1 | OBNG | 4957 | 3.25 | 5.33 | 7 | 17.2 | 7 |
| runs/obng-2 | OBNG | 4955 | 3.32 | 5.69 | 7 | 14.1 | 7 |
| runs/both-2 | both | 4960 | 3.29 | 5.56 | 3 | 13.0 | 3 |
| runs2/obng-1 | OBNG | 4956 | 3.36 | 5.73 | 6 | 15.4 | 6 |
| runs2/both-1 | both | 4959 | 3.19 | 5.39 | 4 | 15.9 | 4 |
| runs2/obng-2 | OBNG | 4955 | 3.35 | 5.87 | 7 | 16.1 | 7 |
| runs2/both-2 | both | 4960 | 3.20 | 5.48 | 2 | 15.0 | 2 |

runs/both-1 is void: the player flew at 355 units a second instead of 580, cause
unknown. The second series sets the speed again at the start and records foreign
load, which was the harness's own `magick` at the marks and little else. The first
series has no load record (the sampler failed to start).

**Derived.** With the peer 2-4 frames a minute miss the period instead of 6-7. The
longest frame and the mean differ little, and both sides deliver 89.9-90 a second.
Which of the peer's features does it is not isolated.

**Unverified: grass.** The flight says nothing about it, and the ground part of
runs2 stood on a path beside a wall at Tamriel -13 21 with no grass in view and
hardly moved (its capture ended early too). OBVR hands the grass build a cone all
around the eyes (`GrassAllAround`), so the peer's `bKeepOffConeGrass` should have
little to keep in VR. Flat play has the game's own cone. Settled corpses were not
tested either.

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
"MISMATCH" and no "the kept bytes differ" line, and no include disagreement. This covers successful reads only.
The check at that time silently skipped a missing XML result after a hit (fixed in 19a47bd, `menu-open.md`).
One possibility is something that depends on the cached answer being handed out instead of the game's
function running - a plugin's code inside the skipped function (53 plugin DLLs there, SkyBSA and MenuQue among
them), or the block the menu text comes in (the game's is the file's size, OBNG's copy the stripped text's plus
one; MenuQue patches Tile::ParseFile right behind the read - unread whether it writes there). Which of the two
switches it is, is still not known; asked next: each switch alone, and the crash log of the one that crashes.

**Option A's log (2026-12-19 20:33, artifacts/reports/2026-12-19-falloutnut/fourth/OBNG.log)**: `FileFindCache=1`,
`MenuFileCache=0`, 0.1.1 - the session runs through the title, a dungeon, the open world and a town (five music
tracks) and the log has no fault. This one session suggested `MenuFileCache=2` as a candidate.
The next log below shows why that inference was too strong. Read the same evening and ruled out: MenuQue's
patch behind the read in Tile::ParseFile (0x0058DC7C: a jump to its 0x10010220, which only takes the storage's size
and bytes or, for a null storage, sets the byte 0x00B3B0A0 - it writes nothing into the text); a patch of MenuQue's
inside AddIncludeDirectives (0x005895E0 is Tile::FadeControl::Terminate, another function);
OblivionPerformanceRuntime.dll (it is in Nadi's games too and only sets the low-fragmentation heap). A blind spot of
the check mode, noted: it compares the include function's answer by pointer (a new storage or the input), so a
plugin's change of the input storage in place would not show. Still open, a guess: the block OBNG hands out is
allocated by OBNG through the game's allocator's address and freed by the game's code - a plugin that redirects the
game's allocation at its call sites instead of its entry would free it into another heap; only the served path
allocates.

**Measured, [the player's next OBNG.log](https://pastebin.com/xPi3zGv5) (19 Dec 2026, 21:36).**
Lines 42–43, 117–119 show both routes running, matching the reported `FileFindCache=1` and
`MenuFileCache=2`. This was not B (0/2). Title, dungeon and exploration tracks start (169–172).
The watchdog reports ten seconds without an update at step 256 (173). The session then continues
with dungeon and town music, a menu texture and a grass shader (208–211). No missing-font line,
exception report or indication of how the session ended. **Derived.** Both caches active is
insufficient to reproduce a startup crash. Neither cache has been isolated as the cause.

**Read.** Line 174 places a thread in d3dx9_27.dll. One stack word, 0x007610D8, immediately
follows the call at 0x007610D3 to the texture creation import via 0x009A1AC8 (IAT 0x00A28364).
**Unverified.** A scan can include stale words. It cannot attribute the whole pause to texture
creation or identify the cause of the earlier crash. The next useful evidence is a crash report
paired with OBNG.log from the same failed start. The 0.1.4 player INI ships 1/0.

**Unverified player report, Nexus 2026-12-20 12:37.** The GOG/MO2 player could no
longer reproduce the startup crash with both the 0.1.4 DLL and its default INI.
The cause of the earlier crash remains open.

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

2026-12-20: a fast travel that hangs in its Loading menu (no crash) is found and fixed - GridMovePauseAhead held the
travel's own grid move when the loader was in a task (`cell-change-hitches.md`, the section of that day). The two
runs above would have passed with the menu up: `fast-travel.txt` asks only that the travel returned.

**Unverified player report, Nexus 2026-12-20 10:46.** After the 0.1.4 retest request
the player reported fast travel working again on the latest release. No crash log
connects the original crash to the loading menu hang.

## Proto Engine Refinements with OBNG 0.1.4 (2026-12-20)

**Read.** OBNG v0.1.4 (`4ad7183`, DLL SHA-256 prefix `cd20d1d6ca7edde5`) and
[Nexus 56849](https://www.nexusmods.com/oblivion/mods/56849?tab=description)
1.0.0-beta (`ProtoEngineRefinements.dll`, `128053d80e989c2e`,
[source tag 1.0.0b](https://gitlab.com/arafuse/protopluginobse/-/tree/1.0.0b)
`9b84efd`), each with its packaged INI. No Proto Engine Tweaks or asset conversion.
“Neither” keeps the rest of the benchmark setup, including the other OBSE fixes.

**Measured.** The two DLLs loaded together, OBNG first in obse.log. Compare
`flat-proto-1` and `flat-both-1` below, ProtoEngineRefinements.log and OBNG.log.

| Site | Proto alone | With OBNG |
| --- | --- | --- |
| Ready texture, 0x0077ACB8 / 0x0077AE23 | Both installed | A declined (OBNG.dll), B installed |
| Grid crossing, 0x00445200 / 0x00444FB0 | Both installed | Crossing pair declined (OBNG.dll at 0x00444FB0). Actor load hooks still installed |
| Empty stream, 0x00713CBD | Installed | Declined after a hook at 0x00713CC2, reported outside any DLL |
| Stale object deletion, 0x0047C8EB | Declined (AveSithisEngineFixes.dll) | Same |
| BudgetGovernor | Cycle rate calibration failed | Same. OBNG reported its own 1 ms budget |

**Read and derived.** `plugin/src/StreamCleanupNoWait.cpp` uses 0x00713CC2
as kDestructorEnter. Its active route and the change between these runs point
to OBNG for the third overlap. Proto's log alone does not identify that owner.
**Unverified.** Loading and surviving two scenes cannot establish compatibility
for long sessions, travel or a native Windows game.

### Test conditions

**Measured.** Linux/Proton, Ryzen 7 7800X3D, RTX 4090, isolated OBVR harness
slots with `--headless --parallel --exclusive --no-steamvr --hz 90 --no-jalod`.
Full settings for timing, no light mode. OBVR DLL SHA-256 prefix
`8bc039e9cb9f4050`, save OBVRHarnessMOO `de7b950395d8c7de`. The 107-entry
Plugins.txt (`cbab68611e861f53`) combines Windows then Linux, masters first.
Linux loose files win, Windows fills gaps. Cell Lookup Robustness logged
Better Cities Full, Better Imperial City and Unique Landscapes. Maskar's
Oblivion Overhaul, Basic Primary Needs, MergedLOD and FringeLOD left out.
Pre-JALOD DistantLOD. Walkers ESP kept, DLL left out. View distances from
`tools/as-played-game-ini.py`, specular on. Per-run `files.json` includes the
save, game, load order and OBSE DLL/INI hashes.

One fresh launch per run. Standing in clear weather, time stopped, AI active.
Anvil pier at 22:00 (Tamriel -47 -9, position -192218.8 -33365.6 229.2,
heading 310.1, the no-Maskar harbour scenario), then `coc ICMarketDistrict01`
at noon. Measure seconds 40–58 and 84–102. Exclude 0.8–2.6 s after a mark
for screenshots using `tools/release/mangohud.py` and `tools/release/beats.py`.
About 16.2 s per scene per run. Excludes travel and load screens. NPC traffic
varies. Raw runs under `artifacts/proto-compare-20261220/runs/<case>/<id>`,
with the script and logs in each run. Each row reports one scene in one run.

### First complete series

**Measured.** The short ID is the run directory after `20261220-`. The
case is `flat-<key>-1` or `vr-<key>-1`. The two entries for each case
are Anvil and the Imperial City Market District in that order. All times
are milliseconds. Both configurations with Proto use Engine Refinements only
from that suite.

**Measured, monitor resolution correction, 2026-12-20.** All nine flat
OBVR.log files show a request for 2560×1440 fullscreen and an actual
4036×3376 windowed D3D9 back buffer with two samples. OBVR rendering was
disabled, but the resolution override was still active. The previous label
used the requested dimensions. All flat runs used the same actual size and
immediate presentation. These numbers do not describe native 1440p.
MangoHUD sampled every
frame. The 1% low is 1000 divided by the mean duration of the slowest
1% of frames. The harness flags a missing headset on every flat launch
because OBVR rendering is off. That is the only failed check. All marks,
the completed script, screenshots at both sites and frame coverage were
checked separately.

| Key | Run | Scene | FPS | 1% low | Mean | p99 | Worst |
| --- | --- | --- | ---: | ---: | ---: | ---: | ---: |
| base | 163047-slot4 | Anvil | 134.7 | 78.4 | 7.43 | 10.24 | 20.28 |
| obng | 164125-slot1 | Anvil | 197.0 | 132.6 | 5.08 | 6.45 | 17.96 |
| proto | 164752-slot1 | Anvil | 149.3 | 96.7 | 6.70 | 8.61 | 21.84 |
| both | 164532-slot1 | Anvil | 186.3 | 115.4 | 5.37 | 6.87 | 13.29 |
| base | 163047-slot4 | Market | 112.6 | 57.0 | 8.88 | 13.32 | 28.34 |
| obng | 164125-slot1 | Market | 154.9 | 106.5 | 6.46 | 8.27 | 16.46 |
| proto | 164752-slot1 | Market | 109.9 | 55.9 | 9.10 | 13.64 | 26.73 |
| both | 164532-slot1 | Market | 151.5 | 107.2 | 6.60 | 8.39 | 15.23 |

**Measured timing check.** MangoHud logs start time to whole seconds.
The project alignment search reached its −1.20 s limit for flat-obng-1.
Rechecking seconds 4–16 inside each window with no shift gave 137.9 /
113.8 FPS for base, 198.7 / 157.2 for OBNG, 153.2 / 109.1 for Proto
and 185.9 / 150.3 for both. The ranking held for each scene.

VR, OBVR Dream Air stand-in, 4036×3376 per eye, 90 Hz. Standard OBVR
separate passes without OBNG, single-pass stereo with OBNG as confirmed
by OBVR.log. OBVR captured an 87 s window, GPU timing on, sampler off.
All four passed. Camera position and heading, zero screen fades, window
coverage and the absence of menus were checked against OBVR.log and the
capture. The monitor is black in the world by design (`MonitorMenusOnly=1`).
Each start had one extra present marked unknown in the first 0.1 s.
The analysis uses pose waits as usual. A late beat exceeds 16.67 ms.
Work is render plus update excluding the wait. FPS and interval include
the wait. There is no SteamVR compositor or reprojection in this test.

| Key | Run | Scene | FPS | Late % | Mean interval | Worst interval | Mean work | p99 work | Worst work |
| --- | --- | --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| base | 171316-slot1 | Anvil | 44.5 | 100 | 22.47 | 33.33 | 16.55 | 24.78 | 31.20 |
| obng | 171040-slot1 | Anvil | 89.7 | 0.28 | 11.15 | 33.33 | 6.56 | 8.47 | 27.24 |
| proto | 165707-slot2 | Anvil | 44.9 | 100 | 22.28 | 33.33 | 15.34 | 20.46 | 24.89 |
| both | 170217-slot1 | Anvil | 89.9 | 0.07 | 11.12 | 22.22 | 6.67 | 8.51 | 11.35 |
| base | 171316-slot1 | Market | 43.1 | 100 | 23.21 | 144.44 | 16.84 | 31.37 | 134.19 |
| obng | 171040-slot1 | Market | 88.5 | 1.67 | 11.30 | 22.23 | 8.04 | 12.36 | 20.23 |
| proto | 165707-slot2 | Market | 44.7 | 100 | 22.39 | 33.33 | 15.85 | 24.04 | 31.25 |
| both | 170217-slot1 | Market | 89.4 | 0.69 | 11.19 | 22.22 | 7.81 | 10.50 | 20.10 |

**Derived.** OBNG alone gained 46.3% and 37.6% in monitor FPS over the
matched base runs. In VR the large step in delivered FPS includes the change
in stereo method and crossing the 11.11 ms budget. Proto alone reduced
average work but still missed that budget. Adding Proto to OBNG cost
0.12 ms of mean work in Anvil and saved 0.23 ms in the market in this
series. The combination had fewer late beats in both places. These small
differences and the single longest intervals are sensitive to run variation.

### Repacked downloads and repeat checks

**Read.** Both December 20 downloads labelled 1.0.0-beta (12:50/12:51
and 15:14/15:15 UTC in their names) contain byte-identical DLLs and PDBs
for each plugin. The new Refinements INI (SHA-256 prefix `a7b2ef07426102fe`)
matches [User/ProtoEngineRefinements.ini](https://gitlab.com/arafuse/protopluginobse/-/blob/1.0.0b/User/ProtoEngineRefinements.ini).
All 56 remaining values match the original `8f8eaca1308b6757`. All 82
omitted keys matched the defaults in Refinements and Shared/ExitCounters.h.
In the separate Engine Tweaks INI, bProtectCitizens changed from 1 to 0
and iDieOnKill from 5 to 3. That threshold requires protection enabled.

**Measured.** With the repack, all 42 configuration lines printed by
Refinements, ignoring the path to its INI, matched the initial ones.
`flat-proto-2` (171607-slot1) did 144.5 / 115.5 FPS under the powersave
governor. `flat-both-2` (171830-slot1) did 194.4 / 166.2 FPS. The latter
market result exceeds OBNG alone in the first run. A consistent monitor
win for either OBNG configuration over the other is unproven.

**Measured.** The initial series used the Oblivion harness's exclusion
and a check for other games at batch start. External game sampling began
during `flat-base-2`. Exclude `flat-obng-2` (172621-slot1, 153.0 / 96.7
FPS, mean system CPU 37.8 / 49.3% against 12–19% in the first set).
The source of the CPU load is unknown. Also exclude `flat-base-2`
(173604-slot1, 115.3 / 83.8) and `flat-obng-3` (175318-slot3, 140.7 /
136.2). Blade & Sorcery ran during those windows despite the Oblivion
harness lock. Keep these records separate from comparative numbers.
The second complete series was abandoned because the other game kept
launching. The VR comparison has one launch per configuration.

### Feasibility of a startup asset cache

**Read.** `plugin/src/LooseListing.cpp` already enumerates paths on a
below-normal-priority thread after the first file query. The enumeration
returns size and write time along with the name. The listing currently
keeps paths. [Asset Optimizer](https://gitlab.com/arafuse/protopluginobse/-/tree/1.0.0b/tools/optimizer)
enumerates loose NIF and DDS files. Its separate output mode still visits
the inputs again (`target.py` and `optimize.py`, method `jobs`).

**Measured.** The first flat OBNG run logged 26,873 files and folders
in 602 ms on the worker. That is enumeration alone. On this test tree
371 of 7,578 loose DDS headers passed the optimizer's missing-mipmap
selection and format checks. There were 10,866 loose NIFs. Better Cities
archives held another 4,912 NIF and 5,755 DDS entries by filename table.
Archive counts include entries which may be overridden or unused.

**Derived design, unverified performance.** Use the enumeration to queue
changes in a separate worker. Resolve the winning source in the game's
view of files, including virtualized paths. Include the source identity,
content digest, options and converter version in the cache key. Recheck
ambiguous size/time matches, record unchanged or ineligible inputs, and
retire removed or overridden mappings. Write validated copies outside Data
and publish them atomically for the next launch. Fall back to the original
on any miss or failure. Start with DDS mipmaps. Test NIF merging, collision
changes and archive entry resolution independently. No assets were converted
in these runs. Their timings do not measure Asset Optimizer.

### OBNG-first profile for Engine Refinements 1.0.0-beta

**Read.** An installer yielding at the same address does not guarantee
precedence at a different call site. In Oblivion.exe 1.2.0416 the
instruction at 0x0044F8F6 (`E8 D5 FD 0D 00`) calls TESTopic::SortTopics at
0x0052F6D0. See the startup routine at 0x0044F3D0 and
[startup data load](start-up-data-load.md). OBNG replaces the callee in
`plugin/src/TopicSort.cpp`. A peer redirecting this call can bypass OBNG
for the startup list even when the OBNG route is on. The OBNG MP3 player
at 0x006A9E00 separately replaces the usual path through 0x006AA0A2,
with a fallback to the original in `plugin/src/VoiceDecode.cpp`.

**Measured, baseline 20261220-211721-slot2.** With the companion defaults
the peer installed TopicSort at 0x0044F8F6 and reported sorting 6,634
topics. OBNG reported only 672 topics across 21 sorts by the last summary.
The peer also installed VoiceCache within the original decoder. Its reach
on fallback calls is unverified.

**Derived.** For a profile where OBNG owns these features, change the
following keys in a separate copy of the peer INI. The test used the
unmodified companion DLL `128053d80e989c2e` and copied INI
`a7b2ef07426102fe`. The resulting private INI is `551a43ade35d944a`.
No peer DLL, installed INI or plugin load order is rewritten by OBNG.

| Peer section | Peer setting | OBNG route in this profile |
| --- | --- | --- |
| Startup | `bFastTopicSort=0` | `TopicSort=2` |
| IO | `bGovernDrainBudget=0` | `TaskEndBudget=1` |
| IO | `bSkipEmptyStreamLock=0` | `StreamCleanupNoWait=2` |
| IO | `bPrefetchLoaderPause=0` | `GridMovePauseAhead=2` |
| IO | `bIndexLooseFiles=0` | `LooseFileList=1` |
| IO | `bCacheVoiceAudio=0` | `VoiceDecode=2` |

**Derived.** This deliberately forgoes the peer's optional cache on
original voice fallback calls. Keep the peer's texture lock option at 1
with OBNG loaded first so it can fill site B while leaving site A to OBNG.
The peer's StripJoin operates on strip data beyond the selected Better
Cities groups. The OBNG merger already emits one strip per joined strip
group. The peer's resampling route covers a separate input class. No
forced overrides are used. Reassess the profile when changing either
plugin, its active routes or load order.

**Measured, 20261220-223059-slot1.** With OBNG `bfe32f3` loaded first,
the private profile changed exactly six of 56 settings. OBNG reported
the startup sort of 6,634 topics (2.65 ms), then 7,223 topics over 20
sorts by the last summary. The peer reported TopicSort and VoiceCache
off. Its actor loader hooks, distant LOD file index, texture site B,
EnableChildIndex, StripJoin and HavokStripCache still installed. Texture
site A stayed with OBNG. The resampling chain remained installed. OBNG
handled single-pass stereo, five model merges, nine unchanged records
and 120 cached DDS uploads with no reported errors or retries. Both
views completed. This run is outside the timing table.

**Unverified.** This is an explicit profile for one pair of builds and
one load order. There is no global priority mechanism. Hook installation
alone cannot establish which inputs every route will handle in play.

### Native strip and child routes with Engine Refinements

**Read.** OBNG `d193b4e` can own all three additional routes. The
private companion profile for Engine Refinements 1.0.0-beta retains
the six earlier settings and changes exactly three more in a copy
of `551a43ade35d944a`. Its new SHA-256 prefix is `cf2ecf683cecae94`.
The original DLL (`128053d80e989c2e`) is unchanged. Set these options
explicitly in the companion profile when using the corresponding
OBNG routes. OBNG does not rewrite another plugin's settings.

| Peer section | Peer setting | OBNG [Route] setting |
| --- | --- | --- |
| Startup | `bIndexEnableChildren=0` | `EnableChildIndex=2` |
| Havok | `bCacheStripLookups=0` | `HavokStripCache=2` |
| Render | `bJoinTriangleStrips=0` | `StripJoin=2` |

**Measured, 20261221-092047-slot1.** xOBSE loaded OBNG first. All three
peer options logged zero. OBNG reported 140,025 child adds without
errors, 1,792,892 resolved collision offsets and 74 strips joined into
two on two meshes. OBNG sorted 6,634 topics at startup. The peer kept
its distant LOD file index, texture lock site B and resampling chain.
Site A remained with OBNG. With a warm DDS cache and BetterCitiesShapes
also active, OBNG recorded 121 cached uploads without retries or
preparation errors and five merges out of 14 matches without errors.
Single-pass VR completed Anvil and the Market District. This was
a coexistence check outside the [timing series](asset-optimizer.md#native-strip-and-child-routes).

**Unverified.** This result does not cover a reversed load order,
other versions or an unmodified companion INI. An input skipped by
one of the three native routes follows the game's fallback. The peer
does not get a second attempt at that input with the settings above.

### Reloaded E3 and the 10 FPS report on Nexus (2026-12-26)

**Measured.** [Three fixed views](../tools/hand-scripts/obng-reloaded-fps.txt)
on Steam Deck (AMD Custom GPU 0932, RADV, Proton 11.0), stock GOTY data and
OBVRHarness, xOBSE 22, no ENB. The [E3 3.6.0mc base package](https://github.com/mcstfuerson/TES-Reloaded/releases/tag/v3.6.0mc)
was present throughout (DLL d312e404f763a936, INI 16291ec669857149).
[OBNG 0.1.5](https://github.com/Naragorn/OBNG/releases/tag/v0.1.5)
(62f3728, release DLL 75457489b06cf933 and INI 57f2f10b94718d7c)
was tested against removing its DLL and INI. OBVR 622233d0
(Deck runner, DLL 16f19d0903a2b857) ran headless, parallel slot 1,
exclusive, no SteamVR, flat 1280 × 800, HDR on, bloom and VSync off.
No `--light` because it changes rendering settings. All four scripts completed.
The runner flagged only missing VR eye textures and IPD with VR rendering disabled.

**Measured.** MangoHud logged each frame. For each 20 s hold, take seconds
[4, 18) after its opening mark to exclude screenshots and loads. Align the
CSV elapsed time to the midpoint of the filename second (±0.5 s) and the
mark ticks to wall time via the monotonic clock offset. Minimum FPS counts
the fewest frames in any of the 14 consecutive one-second bins per view.

| View | OBNG | Mean FPS | Minimum FPS | Mean ms | Worst ms |
|---|---|---:|---:|---:|---:|
| Weynon Priory outside | absent | 41.5 | 36 | 24.11 | 39.6 |
| Weynon Priory outside | present | 43.4 | 43 | 23.06 | 37.4 |
| Weynon Priory House | absent | 58.0 | 57 | 17.25 | 31.3 |
| Weynon Priory House | present | 57.9 | 56 | 17.26 | 32.5 |
| Market District | absent | 48.7 | 48 | 20.54 | 35.0 |
| Market District | present | 48.4 | 47 | 20.66 | 53.1 |

**Measured.** The priory runs were e3-deck/20261226-190637-slot1 (on)
and 190902-slot1 (off). Discard the market leg of that pair. The screenshots
show sun with OBNG and rain without, and the positions differ by seven units.
The [market repeat](../tools/hand-scripts/obng-reloaded-market-fps.txt)
entered the district directly and set weather, hour, position and heading
after arrival in both runs, e3-market/20261226-191202-slot1 (off) and
191422-slot1 (on). The market table uses only this new view.

**Measured.** Oblivion.ini matched across all four runs (8152e29c10f00f4b).
The xOBSE plugin list differed only by OBNG. E3's logged shader and effect
loads matched within each pair. With E3, OBNG logged draw instancing and
Lighting30 kinds off. Positions and headings matched in the retained views.
The market screenshots show sunshine in both runs but different NPC placement.

**Derived.** No 10 FPS drop reproduced in the retained windows. No frame
took 100 ms and every full second contained at least 36 frames. One pair
per view cannot establish a small speed change. **Unverified.** Travel,
other presets, Windows and the reporting player's mod list and save.

**Measured 2026-12-31** in the same MangoHud logs: the market runs had the GPU
at 91 to 93 %. So they do not show what OBNG gains where the main thread is
the limit: [two towns](#towns-beside-reloaded-e3-with-the-main-thread-as-the-limit-2026-12-31).

### Why Reloaded E3 was slow near people: the managed head buffers (2026-12-28)

**Reported** (KillerHell on Nexus, Windows, RTX 2070, no DXVK, OBNG 0.1.5, E3 3.6.0mc): 70 FPS without OBNG, often under
10 with it, everywhere people are; three people in Bruma's chapel took it from 70 to 25. With `[Route] VolatilePack=0`
the chapel holds 70 with and without people. Bruma itself stays at 35 FPS, and that is not OBNG:
[the answer and a measurement](#towns-beside-reloaded-e3-with-the-main-thread-as-the-limit-2026-12-31).

**Read.** The game packs a head into its dynamic group's ring, locked with DISCARD (0x0077E430). VolatilePack moved every
head to NiUnsharedGeometryGroup, whose buffer is D3DPOOL_MANAGED and write-only (0x0077DE40) and is locked without flags.
0x00776C90 then copies the whole buffer back into its staging block before the pack, and 0x00776D80 writes it again. So a
skipped pack is free, and a pack that runs is dearer than the game's own.

**Measured.** [Bruma's chapel](../tools/hand-scripts/obng-reloaded-chapel.txt), nobody added, then three Blades, then
twelve, on Steam Deck (Proton 11.0, DXVK, 1280 x 800, `--exclusive`, the E3 base package and game settings of the section
above). `[Log] SummaryTimer=1`, `SummaryEverySeconds=5`; the packs are the last 5 s window with twelve people.

| Build and mode | E3 skin shaders | Packs into managed buffers in 5 s | Three people, mean ms | Twelve, mean ms |
|---|---|---:|---:|---:|
| no OBNG | E3 | - | 12.14 | 19.17 |
| 0.1.5, `VolatilePack=1` | E3 | 6,652 | 12.39 | 19.00 |
| 0.1.5, `VolatilePack=0` | E3 | 0 | 12.20 | 19.65 |
| main 0274ae8, mode 2 | E3 | 379 | 12.16 | 18.92 |
| fixed, mode 2 | E3 | 104 | 12.13 | 17.77 |
| fixed, mode 1 | E3 | 0 | 12.40 (marks) | 18.83 (marks) |
| main 0274ae8, mode 2, two runs | game's | 436 (first) | 12.10, 12.36 | 17.79, 18.10 |
| fixed, mode 2, three runs | game's | 95 (first) | 11.95, 12.36, 12.23 | 17.96, 18.30, 18.53 |

With three people 0.1.5 packed about 2,550 times in 5 s, six times a frame; about 95 % of them because the declaration had
changed. Mode 2's equivalent layouts (`32bdfe2`, not in 0.1.5) already remove those in this scene.

**Measured.** They do not remove the change between 88 and 72 bytes. [Vilverin's fire](../tools/hand-scripts/obng-vilverin-faces.txt)
with `UseVanillaShaders = 1` and `VolumetricLight = 1` on the base package, whole run: main 21,403 packs into managed buffers
(19,673 for the declaration, 1,723 for the source, 7 first), fixed 245 (51, 141, 53), and 37,350 packs left to the game.
None of the 26 orbit pictures of the fixed run shows stretching.

**Fixed, class A.** A head earns its buffers (`src/engine/render/VolatilePackCredit.h`): it starts in the ring, packed by the
original; 64 packs that would have been skipped move it out; a pack that must run costs sixteen of them, and at nothing it
goes back through the engine's own unregister and register to the dynamic group (singleton 0x00B428A4: read at 0x0077EA10,
and tes4decomp's NiDynamicGeometryGroup.h). A head whose layout keeps changing never leaves the ring. The shadow run
(`[Shadow] VolatilePack=2`, chapel, game's skin shaders) compared 83,832 packs, zero mismatches.

**The Deck does not show the slowness.** Every row above is within the noise of its neighbours, also for 0.1.5; so was a
WineD3D pair (`PROTON_USE_WINED3D=1`, 0.1.5 with mode 1 and 0: 19.72 and 20.05 ms with twelve, by the marks). The fix is
proved by the count of managed packs and by the player's own comparison, not by a frame time here. One fixed run had an
81.5 ms frame 5.2 s after a mark; two repeats did not (worst 29.6 and 37.1 ms), and 0.1.5 had 47.8 ms at the same place.
**Derived.** Reading a write-only managed buffer back, or waiting for the GPU to finish with it, is dear in Windows' own D3D9
and cheap where DXVK keeps the buffer in cached memory. **Unverified.** Which of the two it is, the gain on Windows, and the
credit's price of sixteen.

**On `main` with `GeometryPackSkip` beside it (measured 2026-12-31, Deck, DLL f3aec95955e59274 before, fad5569aa0d16559
with the fix).** The two routes share the move to the unshared group and nothing else. The chapel as above, each run
`--exclusive`, order fixed, before, before, fixed:

| | Packs into managed buffers, whole run | Packs left to the game | Empty, mean ms | Three people | Twelve |
|---|---:|---:|---:|---:|---:|
| before | 4,252 and 4,228 | 0 | 9.51, 9.52 | 12.32, 12.05 | 18.48, 18.34 |
| fixed | 1,036 and 997 | 23,024 and 22,596 | 9.57, 9.50 | 12.08, 12.10 | 19.20, 18.02 |

No frame time differs beyond the spread. A first pair that was not exclusive had the fixed build at 24.63 ms against 12.22
with three people, with two other games running beside it; the runs above say that was the load. Vilverin's fire with
`UseVanillaShaders = 1` and `VolumetricLight = 1`: 23,310 packs into managed buffers before (20,117 for the declaration), 254
and 1,013 with the fix (two test builds that only add counters); no stretching in the 26 orbit pictures. The parts of a face
went there too until the same day: [the parts' credit](skinned-vertex-streams.md#a-part-earns-its-buffers-as-a-head-does-2026-12-31).

### Towns beside Reloaded E3, with the main thread as the limit (2026-12-31)

**Reported** (KillerHell, the same save and view in Bruma, now with DXVK 3.2.1 beside E3): 40 FPS with OBNG and without it,
the graphics card never above 70 %. So Bruma's low FPS is not OBNG's doing, and they see no gain from it there either.

**Measured.** [Bruma and Chorrol](../tools/hand-scripts/obng-reloaded-city.txt) with Better Cities 6.6.0 and Unique
Landscapes at noon, everybody's AI on, four views a town, the first 1.5 s after each turn left out, on Steam Deck (Proton
11.0, DXVK, 640 x 480, HDR on, VSync off, `--exclusive`). OBNG is `release-0.1.6` at 5ace612 (DLL 17b10dac04071e0f) with the
players' INI, Reloaded the E3 base package of the sections above. OBVR's DLL was loaded on every side, its picture off. The
sides took turns, 16 runs, no crash. In brackets the mean of each run:

| Reloaded | OBNG | Bruma, mean ms | FPS | Chorrol, mean ms | FPS |
|---|---|---:|---:|---:|---:|
| none | no | 15.29 (15.28, 15.46, 15.13) | 65.4 | 13.77 (14.00, 13.64, 13.67) | 72.6 |
| none | yes | 12.35 (12.40, 12.05, 12.58) | 81.0 | 12.43 (12.41, 12.58, 12.31) | 80.4 |
| E3, its default settings | no | 31.03 (30.98, 30.73, 31.37) | 32.2 | 31.35 (31.73, 31.29, 31.03) | 31.9 |
| E3, its default settings | yes | 28.56 (29.22, 28.01, 28.46) | 35.0 | 28.86 (28.47, 28.73, 29.39) | 34.6 |
| E3 without its outdoor shadows | no | 18.69 (19.18, 18.20) | 53.5 | 16.69 (16.78, 16.60) | 59.9 |
| E3 without its outdoor shadows | yes | 16.06 (16.02, 16.10) | 62.3 | 16.18 (16.28, 16.08) | 61.8 |

- Beside E3 with its default settings OBNG takes 2.5 ms off a frame in both towns, 8 %. Each of the eight views gains, 4 to
  13 %, and in none of them does a run of one side reach into the other's. Without Reloaded it is 2.9 and 1.3 ms, 19 and 10 %.
- The main thread was busy 92 to 98 % of the time on every side. The GPU stood at 79 to 90 % with Reloaded and at 30 to 45 %
  without.
- E3's outdoor shadows are the largest part of the frame: 12.3 of 31.0 ms in Bruma and 14.7 of 31.4 ms in Chorrol, without
  OBNG. The rest of E3 costs about 3 ms. Off means `Enabled=0` in the five `[Exteriors...]` sections of its `Shadows.ini` and
  `bEnabled=0` under `[DefaultExterior]` in its `ShadowPointLights.ini`.
- In Bruma with the shadows the busiest core ran at 2.97 GHz, on the other sides at 3.2 to 3.5. So a part of those 12.3 ms is
  the Deck's lower clock and not work. In Chorrol it was no lower with the shadows (3.44 GHz) than without (3.27).

**Derived.** Reloaded does not take OBNG's gain away, it makes the frame around it longer. At 40 FPS, 8 % is about 3 FPS.

**Read** in KillerHell's log of 2026-12-26 (0.1.5): every address OBNG patched on the Deck was patched there too, except
0x00465130, which is new in 0.1.6, and its 13 step hooks were in. So no part that ran on the Deck was missing there, and
[Stutter Remover at the main loop's call](frame-clock.md#beside-oblivion-stutter-remover-4137-and-other-limits-read-and-measured-2026-12-31)
is not the reason.

**Unverified.** Why KillerHell sees none of the gain: their game is on Windows, with other plugins beside OBNG (the same log
lists Oblivion Stutter Remover, Proto Engine Refinements and OblivionPerformanceRuntime). Which of E3's outdoor shadow maps
costs the most, and how much they cost on a desktop PC.
