# Grass fade: by the distance, not by the clip-space length

`[Fix] GrassFade` (default 1), `[Fix] GrassFadeReach` (game | ini). Code:
`plugin/src/GrassFadePatchLogic.h` (the decisions and the patch),
`plugin/src/GrassFadeFix.cpp` (the device side). Tests:
`plugin/tests/GrassFadePatchLogicTest.cpp`,
`plugin/tests/GrassFadePatchPackageTest.cpp` (against the installed game's
shader packages).

## The fault

Nadi, Windows headset, 2026-11-05: "the distance at which grass is still
drawn shrinks and grows as I look left or right."

**Read** (shader package 019, the 24 `GRASS20xx.vso`, disassembled with
`vkd3d-compiler -x d3dbc -b d3d-asm`): the blade's fade is taken from the
length of its clip-space position, `dp4 r, clip, clip`, against AlphaParam
c5 (`(len - c5.x) / c5.y` and `(len - c5.z) / c5.w`). In view-space terms
that length is sqrt((x / tanW)^2 + (y / tanH)^2 + z^2 + w^2): 1.41 times the
distance to the camera in the middle of the view, sqrt(3 / (1 + tanW^2))
times at the picture's horizontal edge - 1.22 at the game's 75 degrees,
1.14 at the Linux harness's frustum (tangent 1.152), 1.01 at the Windows
headset's (1.402).

**Measured** (the grass probe, `[Probe] Grass`: the device's c5, c9..c12 and
blade positions c20..c42 read back at every grass draw of the world pass,
the shader's fade computed from them; Nadi's save 15 at Vilverin,
fGrassEndDistance 8000 / start 7000, the head turned all around; runs
`obng-sewer-exit-single/20261106-111726` and
`obng-sewer-exit-dual/20261106-111906`): between 5000 and 6000 units the
mean fade is 0.53 to 0.57 in the middle third of the picture and 0.99 to
1.00 in the third beside it, the single pass and the dual pass alike. A
clump there comes and goes as the head turns. Not a fault of the single
pass.

## The fix

OBNG replaces each grass vertex shader, as the game binds it, by a twin
that takes the length of the view-space position. The twin needs no
constant of its own: the first two rows of ModelViewProj (c9, c10) carry
the projection's two scales as the length of their xyz, so

    mov rA.xyz, c9      dp3 rA.x, rA, rA      ; P11^2
    mov rB.xyz, c10     dp3 rA.y, rB, rB      ; P22^2
    rsq rA.x, rA.x      rsq rA.y, rA.y
    mul rA.xy, rClip, rA                      ; view x, view y
    mov rA.z, rClip.w                         ; view depth
    dp3 rLen, rA, rA                          ; in place of dp4 rLen, rClip, rClip
    add rLen, rLen, rLen                      ; the game's reach only

Twice the squared distance is what the game has in the middle of the view,
so with the add (`GrassFadeReach=game`, the default) grass reaches as far
as the game has it straight ahead - about 0.71 x fGrassEndDistance - and
now as far everywhere else in the picture. Without it (`ini`) the two INI
values are distances in units and grass reaches 41 % further.

A grass vertex shader is known by structure, not by a byte image: version
2.0 or later, a constant table naming AlphaParam, ModelViewProj,
InstanceData and WindData, exactly one dp4 of a temp register with itself
into one component, and that register moved to oPos. The distant trees'
`DISTLOD2002/2003.vso` name the first three constants too and are left
alone (no WindData, no such dp4).

The device side: CreateVertexShader (slot 91) and SetVertexShader (slot 92)
in the device's method table, hooked on the main thread as the game's call of
NiDX9Renderer::Create (0x0076BD40, at 0x00498519 in the renderer setup
0x00498340) returns - or at once when the device is already there at the
plugin's load, or before the first update step when that call is not the
game's own (`GrassFadeInstallLogic.h`, tested by GrassFadeInstallLogicTest).
Until 2026-12-05 a thread of the fix's own polled for the device and wrote the
two entries from there: the startup crash below. A shader bound for the first time is asked for its byte
code; a twin is created through the method table (FoliageAA, hooked there
too, sees it and knows it as a grass shader by its constant table, which
the twin keeps); a bind of the shader binds the twin. A direct-mapped table
without a lock stands in front of the record, since the hook runs for every
bind of a frame.

## The startup crash of the polling thread (2026-12-05)

Read in OBVR's crash report (Windows, OBVR.log of alchemy-bench-menu-up
20261205-210424) against the OBNG.map of the build that crashed (a158787):
"access violation writing 5775E9BC at OBNG.dll+99A73" is `SafeWrite` + 0xA3
(Memory.cpp), the stack `WaitForDevice` (the poller) -> `SafeWrite`, the
address D3D9.DLL+69E9BC, an entry of DXVK's device method table. The poller
wrote as soon as [0x00B3F928]+0x280 held the device, which is while the main
thread is still inside the renderer's creation - where OBVR's CreateDevice hook
and DXVK write entries on the same page. SafeWrite opens the page, writes and
puts the old protection back; with two writers one puts it back to read-only
while the other writes. Seen at about 2 of 25 game starts that day
(reins-off 20261205-120442 too). [R: the report, the map, the code; D: the
interleaving.] Since then nothing of the fix runs off the main thread.

## What did not work first

The first twin scaled the clip vector by a constant of its own in c245,
uploaded at the bind. **Measured**, run
`obng-single-pass-meadow/20261106-120731`: at the grass draw c245 held
(56802.4, 88956.4, 627.97, 1.42) - an instance's position. The engine
uploads the instances' data from c20 far beyond the two registers the
shader's table gives InstanceData and the 23 its constant map lists, and
twelve of the 24 grass shaders name every float register below c20 (table
and literals together), so there is no register to have. The pictures of
that state showed grass missing near the middle of the view (runs
`obng-single-pass-meadow/20261106-114007` against `-114156`).

## Checked

- **The twin's arithmetic**: `GrassFadePatchLogicTest` runs the patched
  byte code of a hand-written grass shader in a small machine - twice the
  squared distance in the middle, at the edge and in a corner of the
  picture, the squared distance for `ini`, the position and every other
  register as the original leaves them.
- **The game's shaders**: `GrassFadePatchPackageTest` over all 19 shader
  packages of the installed game - every GRASS*.vso of version 2.0 or later
  patched (24 a package; package 001 has twelve 1.1 shaders, left alone),
  no other vertex shader patched, every twin its original with the patch at
  the dp4. All 24 twins of package 019 disassemble, each with the one dp4
  replaced by the ten instructions above.
- **In the game** (Linux, single pass): the twins are made and bound (two
  at the meadow, one at the sewer exit), also with FoliageAA 2 installed,
  whose log still reports its grass supersampling (run
  `obng-sewer-exit-single/20261106-122545`). The probe's fade with the twin
  bound, meadow, 5000 to 6000 units: 0.27 / 0.14 / 0.44 for the middle /
  between / outer third where the game's shader has 0.41 / 0.70 / 0.99, and
  0.00 everywhere from 6000 on where the game's shader has up to 0.36 (runs
  `obng-single-pass-meadow/20261106-121800` and `-121951`). These are the
  probe's computation of what the twin does with the device's constants,
  not pixels.
- **Not shown in pictures**: the eye pictures with and without the fix
  differ by noise only at the sewer exit (under one percent of the pixels,
  spread over the picture) and are not comparable at the meadow (the
  weather differs between runs). In the harness's quarter-size pictures and
  its narrower frustum the grass in the fade zone is a few pixels. The
  headset is the check.

## Limits

- A symmetric frustum and a world matrix without scale are assumed (rows 0
  and 1 of ModelViewProj then have the lengths P11 and P22); the game's and
  OBVR's frusta are symmetric, the grass's world matrix has no scale
  (measured on one shader: |c9.xyz| 0.868 with P11 0.8684).
- The fog of the same shaders is the three-component length of the clip
  position and has the same kind of dependence; not changed.
- The tree leaves' vertex shaders (`STLEAF000..003.vso`, version 1.1) take
  a four-component length too; what it feeds is unread, and they are not
  touched.

## Keeping grass in place through a turn

**Read** (Oblivion 1.2.416, camera call at 0x0066C162, corroborated by
OBVR's GrassCone.h). GrassFade controls the shader. Before that shader
can draw anything the game has to keep the patch. The camera only updates
distant patches after moving or turning far enough, so grass can be missing
on the leading side of a turn. At the next update entire patches appear.

`[Fix] GrassAllAround=1` widens the camera's angle argument to at least
1.6 radians. The engine compares twice the angle with acos of a dot
product, so every heading qualifies. This leaves the player's fade
distances, grass density, drawing cull and update cadence alone. The
load and script calls stay unchanged. A different call instruction
disables this patch. OBVR can still hook the function entry in either
load order. To compare against the original cone turn both settings off
(OBVR's is in [Render]).

**Measured** on Steam Deck, SteamOS, Proton 11, 1280x800 flat, VSync off.
Use the isolated slot with the game slider maximum (start 7000, end 8000,
iMinGrassSize 80). Keep GrassFade=1, GrassFadeReach=game. Use the same
plugin INI with only GrassAllAround changed. OBVR's stand-in drives the
camera and logs the builds with its own fix off. The renderer is flat,
so the runner reports missing VR eye textures and IPD. Check the script
finish, camera headings, settings and build counts separately. No headset
or manual play was tested. Screenshots are asynchronous.

In `obng-grass-max` (20261226-191640-slot1 off, 191516-slot2 on), 16
rapid side changes and a return to centre cost 108.20 / 27.01 ms in
grass updates in total, 6.36 / 1.59 ms mean, 8.91 / 1.94 ms worst.
Patch counts ranged from 27 to 59 off and stayed at 135 on. The
initial load still used the game's cone on both sides.

**Measured** in `obng-grass-sustained` (20261226-191745-slot2 off,
191913-slot1 on, both using test DLL SHA256 prefix e1c5bd3318320efa
with the key explicitly set). 33 updates through 24 s of turns and a
return to centre, 26 s of forward input. The first ten-second FrameClockTrace
line after a mark spans the transition. The next two full windows give
the frame results below, excluding the transition on both sides.

| Time in ms | Off mean / worst | On mean / worst |
|---|---:|---:|
| Grass update while turning | 6.46 / 11.54 | 1.52 / 1.70 |
| Frame while turning | 8.79 / 23.21 | 8.77 / 15.08 |
| Frame walking | 9.32 / 14.82 | 9.12 / 16.80 |

During turns 27 to 58 patches became a steady 136. Movement costs more
in the grass builder. Four updates totalled 14.6 / 23.2 ms from the
mark counters. The first after moving east across the cell edge took
8.30 / 14.22 ms. The frame window containing the change from turning
to walking (including the mark capture) peaked at 42.68 / 33.27 ms.
Only four movement updates were observed. Frame means are close enough
that these runs do not establish an overall FPS improvement.

## Skipping empty grass grids

The supplied OBNG.ini uses `[Route] GrassEmpty=2` and `GrassChunkIndex=0`.
This works with `GrassCache=0`. It allocates no placement table and reads
no placement file. In an existing INI a missing GrassEmpty key means 0
and leaves this shortcut off. To check a setup use 1 and enable the
summary timer in [Log]. The original game handles each prediction while
OBNG counts unexpected submissions and changes to any of the nine weights.

**Derived** from [the sampler](../../knowledge/cell-change-hitches.md#empty-grass-grids).
The shortcut requires nine exact positive zeros, a loaded LAND, normal
x87 rounding and a sample grid of at most six per axis. The cap or the
grass model's spacing must prove that bound. Seven or more samples can
round past the last density index. Those requests keep the normal path,
even with all weights zero. No unsuccessful roll is remembered. The
decision is made afresh whenever the game asks for a patch.

## Preparing the terrain for grass

**Read** in Steam 1.2.0416, checked against tes4decomp. CreateGrass
0x004EA8A0 draws random numbers at 0x004EABD4, 0x004EABEA and
0x004EAC02. AddGrass 0x007C4F50 reseeds at 0x007C4FE4 and draws at
0x007C5000 and 0x007C5074. At 0x004EAC9E the builder calls
TESObjectLAND::GetCoordData 0x004C3030. At 0x004EACB5 it asks
TES::GetLandHeight 0x00440590 about the same point. On a miss that
lookup changes the last cell at TES+0x30 (0x00440641..0x00440646).
On a loaded cell the call at 0x00440670 reaches 0x004C5B50, which
calls 0x004C3030 again at 0x004C5B64 before interpolating the height
through 0x004C44C0 at 0x004C5B8C.

**Read** 0x004C3181..0x004C33CF splits a cell into four 2048-unit
quadrants. Each has 16 by 16 tiles with alternating diagonals on a
17 by 17 vertex grid. The search reads each corner through GetVertex
0x004C1DD0 at 0x004C3401, takes a square root at 0x004C345E and
reads the winner again at 0x004C34B7.

**Derived** Moving placement to an earlier cell risks changing the
random sequence. Class A route `[Route] GrassTerrain` (daa59d5)
prepares only the shared triangle indices at compile time (2 KiB).
It selects the nearest corner from live vertices, then passes that
same triangle to the original height interpolation. There is no
per-cell allocation, engine reference kept across calls, worker,
change to the grass distances or change to the order of submissions.

**Derived** The shortcut requires the same loaded exterior LAND in
the last cell, ordinary rounding and masked exceptions. A miss,
an edge, an uncertain diagonal or nearest corner, or an unexpected
vertex distance keeps both original queries. This preserves cache
updates and lazy LAND creation through GetLand 0x004CE3C0. The hook
checks the argument setup, both calls and the four function entries
before installation. Only the grass call site changes.

The supplied INI enables GrassTerrain=2. Use 0 or omit the key to
keep the original queries. With 1, the game keeps its own outputs
and OBNG compares the success flag, all 78
written coordinate bytes and the four height bytes. With 2, the game
uses the prepared result on a hit. Enable the summary timer in
`[Log]` for the hit and fallback counts.

### Mounted test on 2026-12-28

**Measured** [Weynon Priory ride](../../knowledge/cell-change-hitches.md#2026-12-28--mounted-ride-east-from-weynon-priory),
the same 30 s gallop and full grass settings (end 8000, fade 7000,
minimum 80). Deck, exclusive headless slot, no SteamVR, Dream Air
stand-in at 72 Hz and 1536 by 1536 per eye. Stock ESM and ten
official plugins. GrassAllAround in OBNG only, GrassEmpty=2,
GrassCache=0 and GrassChunkIndex=0.

**Measured** 174206-slot2 (408f0b6 tree, DLL 8e50029a65f1d18d)
with [nested timers](../../tools/hand-scripts/obng-priory-gallop-grass.ini).
In the step ending at tick 258520840152, nine UpdateGrassForCell
0x004EB3F0 calls cost 27.658 ms, including 354 CreateGrass
0x004EA8A0 calls at 23.332 ms. AddGrass 0x007C4F50 took 8.097 ms,
19,678 coordinate calls took 5.695 ms and 9,707 world height calls
took 4.417 ms. The timers add overhead and the height calls include
coordinate calls. Exclude this capture from speed comparisons.

**Measured** Class A verification, daa59d5 (DLL bfa8c4ef3ec96c6e),
175430-slot2. The mounted pass covered 6,395 and 6,162 units.
The last summary reported 62,948 comparisons with zero coordinate
or height mismatches and 5,680 original pairs. Counts include setup.
The four 32-bit tests for terrain, empty grids, the placement cache
and chunk lookup passed. The terrain test also passed with ASan and
UBSan at 64 bits, including 12,288 probes across three cell origins.

**Measured** Same DLL, script, INIs and settings as the comparison
above, with only GrassTerrain changed. The OBVR grass counters from
gallop to finish include the screenshot windows. The frame columns
omit those windows as in the original ride. Times in ms. Work is
render through present plus update to the next pose wait. Interval
is the time between pose wait ends. A late interval exceeds 20.83 ms.
Work and interval show mean / worst.

| Run | Route | Builds | Grass total | Per build | Late / total | Work | Work p99 | Interval |
|---|---:|---:|---:|---:|---:|---:|---:|---:|
| 180010-slot2 | 0 | 185 | 510.7 | 2.761 | 320 / 1403 (22.81%) | 12.72 / 41.33 | 21.09 | 17.10 / 41.68 |
| 180232-slot2 | 2 | 185 | 478.7 | 2.588 | 315 / 1410 (22.34%) | 12.59 / 30.74 | 19.59 | 17.01 / 41.67 |
| 180505-slot2 | 2 | 185 | 457.9 | 2.475 | 299 / 1426 (20.97%) | 12.63 / 31.53 | 20.84 | 16.81 / 41.67 |
| 180932-slot2 | 0 | 185 | 503.8 | 2.723 | 349 / 1374 (25.40%) | 12.88 / 38.35 | 20.25 | 17.45 / 41.67 |

**Measured** The active runs served 62,730 and 62,874 queries with
5,728 and 5,743 original pairs respectively. Both controls had the
route off. The rides covered 12,522 to 12,597 units and finished
with 373 to 375 patches. The grass counter's running maximum already
held its final value before gallop in all four runs, so it cannot
give the worst grass build during the ride.

**Measured** Maximum update in a 0.45 s radius around each spike
from the earlier instrumented rides. Use the start of each interval
relative to gallop in `tools/re/ride-frame-split.py`. These windows
include any coincident work. The 23.45 s window covers a grid move.

| Run | Route | 9.40 s | 18.75 s | 23.45 s | 29.13 s |
|---|---:|---:|---:|---:|---:|
| 180010-slot2 | 0 | 15.10 | 20.06 | 20.87 | 29.69 |
| 180232-slot2 | 2 | 12.88 | 13.28 | 19.63 | 21.56 |
| 180505-slot2 | 2 | 15.58 | 13.15 | 17.04 | 21.94 |
| 180932-slot2 | 0 | 17.10 | 16.45 | 24.39 | 28.79 |

**Derived** Across 370 builds per mode, the grass total fell from
1,014.5 to 936.6 ms (7.7%). The reductions were 6.3% and 9.1% with
the order reversed. Pooling intervals, work mean / worst went from
12.80 / 41.33 to 12.61 / 31.53 ms, p99 from 20.31 to 20.28 ms.
Interval mean / worst went from 17.27 / 41.68 to 16.91 / 41.67 ms.
Late intervals fell from 669 of 2,777 (24.09%) to 614 of 2,836
(21.65%). The longest interval still spanned three refreshes.

**Unverified** How much of the change in late intervals is due to
terrain alone. Even the grid window varied by several milliseconds.
The clean runs cannot separate sound creation, model loading and
grass within a frame. Player mods and actual SteamVR pacing remain
untested.

## One index per camera update

**Measured** A timer run on 866c552 (DLL 2371a47939016370, private
INI 49863523388636c7), obng-priory-gallop/20261228-215728-slot1.
The three busy reports with 558, 594 and 432 calls to UpdateGrassForCell
0x004EB3F0 totalled 475.808 ms. They included 486,504 calls to
ContainsChunk 0x007C2EC0 at 344.663 ms. On the 39.481 ms update
ending at tick 410404333933, nine cells took 21.204 ms. Of those,
3,230 membership queries took 3.532 ms and 354 CreateGrass calls
at 0x004EA8A0 took 16.682 ms including 9.772 ms in AddGrass
0x007C4F50. Updating group bounds at 0x008126D0 took 0.540 ms in
427 calls. Short calls pay the timer overhead thousands of times.
These are inclusive diagnostics, excluded from the comparison.

**Read** In Steam 1.2.0416 the camera call at 0x0066C162 enters
0x004EBDA0. Each of up to nine cells queries the same grass map.
At 0x004EB89D..0x004EB8A6 the caller passes a grass kind and seed
to 0x007C2EC0. It uses GetAt 0x0055E000 on 0x00B2CBC4, then walks
the list at result +0x34, starting at +0x38. Nodes store next at
+0 and seed at +8 (0x007C2EF0..0x007C2EFC). Cross-checks include
TESTerrainLODManager.cpp and TallGrassShaderProperty.cpp.

**Read** AddGrass 0x007C4F50 looks up that map at 0x007C5144, takes
the same list at 0x007C517D and appends at 0x007C5180. The target
0x005B1E20 maintains first, last and count at list +4, +8 and
+12, consistent with NiTListBase.h. Removal by chunk at 0x007C3A8F
or by cell at 0x007C3BB4 calls 0x007AA860 which decrements the
count at 0x007AA893.

**Derived** Class A, `[Route] GrassSweep` in a901ecf. Mode 0 or a
missing key leaves the lookup alone. Mode 1 compares and returns the
game's answer. Mode 2 indexes the exact seeds once per stable list in
one synchronous camera call. Every query still starts with the game's
live map. No saved list address is dereferenced. Invalidate before
the append even if a removal could balance the count. Without an
insertion, removal shrinks the list. Rebuilding at a recycled address
also requires an insertion. Endpoints and count must still match.
This reasoning assumes the shipped writers. An external plugin that
changes seeds in place during this call is untested.

**Derived** Leave short, changing or malformed lists, exhausted
storage and long collision chains to the game. Fail closed on
changed call bytes or a requested GrassChunkIndex. A nested camera
call interrupts reuse. Only the owner touches the 75,780-byte fixed
index. No allocation, tracking of seeds across camera calls, change
to grass placement, density, cone selection or draw order. The
older persistent GrassChunkIndex stays off.

**Measured** Class A comparison on a901ecf, DLL bdfb83316462653f,
obng-priory-gallop/20261228-220544-slot1. 524,718 compared,
14,917 direct fallbacks, zero differences. The run covered
6,413.6 and 6,186.1 units. Both 32-bit test suites passed
(138 engine and 81 plugin tests). GrassSweepTest also passed with
ASan and UBSan at 64 bits, including recycled addresses, collisions,
inconsistent endpoints, cycles, insertions and capacity limits.

**Measured** A separate comparison at shorter range, with both
GrassAllAround options off, passed obng-grass-cache/20261228-223708-slot1.
Two cells, return and fast traversal at end 3000 and fade start 2000.
46,507 answers compared, zero differences and 27,370 direct
fallbacks. The cone stayed at 0.701 at the stop mark. Functionality
only. These timings do not enter the full-range comparison.

**Measured** Same DLL and ride, script 3c03f1140297fb19, 2026-12-28,
Deck on AC. Exclusive headless slots, Dream Air stand-in at 72 Hz,
1536 by 1536 per eye, OBVR 16f19d0903a2b857 and INI 93178bc12b9f1cde,
stock ESM, ten official plugins, sound on. Grass end 8000, fade
start 7000, minimum size 80. Base OBNG.ini 32ac86b1df7b19b8 is
the 866c552 player example with update checks off, a 10 s summary
timer, GrassAllAround=1 in OBNG only, GrassTerrain, GrassEmpty,
AttachBoundReuse and BirdPreload at 2, GrassCache and GrassChunkIndex
off. Only GrassSweep varied. These controls use the game's original
membership check with the other routes unchanged.

**Measured** Grass counters span all 30 seconds. Frame work, in ms,
includes render through present and the update up to the next pose
wait. Exclude menus and three seconds after each mark with
`tools/re/ride-frame-split.py --hz 72 --skip-after 3 --from gallop --to finish --lines 0`
(b070e9c). Over budget means work above 13.89 ms, late means two
pose wait ends more than 20.83 ms apart. Numbers below use the
unrounded thresholds.

| Run | Route | Builds | Grass total / mean | Work mean / p95 / p99 / worst | Over / late / total | Interval mean / worst |
|---|---:|---:|---:|---:|---:|---:|
| 221017-slot1 | 0 | 182 | 474.0 / 2.604 | 12.374 / 16.180 / 19.795 / 31.354 | 243 / 244 / 1480 | 16.188 / 41.663 |
| 221240-slot1 | 2 | 183 | 201.7 / 1.102 | 12.578 / 15.812 / 19.077 / 30.850 | 259 / 259 / 1465 | 16.363 / 41.669 |
| 221503-slot1 | 2 | 183 | 209.0 / 1.142 | 12.541 / 15.711 / 18.183 / 32.818 | 269 / 270 / 1455 | 16.476 / 41.668 |
| 221725-slot1 | 0 | 185 | 493.0 / 2.665 | 12.742 / 16.288 / 19.938 / 35.338 | 310 / 310 / 1414 | 16.944 / 41.667 |

**Measured** All four rides passed, with 12,337.8 to 12,555.9 units
travelled and 370 to 374 patches at finish. Active runs served
520,229 and 515,691 queries with 14,819 and 14,703 direct fallbacks.
The maximum grass time had already been set before gallop. No
isolated worst grass call can be read from these summaries.

**Derived** Grass cost per build fell 57.7% in one order and 57.1%
in the other. The pooled totals were 967.0 ms for 367 builds and
410.7 ms for 366 (2.635 to 1.122 ms per build, down 57.4%).
Across 2,894 control and 2,920 active intervals the update mean
went from 3.486 to 3.278 ms and the render mean from 9.069 to
9.281 ms. Combined work mean / worst was 12.554 / 35.338 versus
12.560 / 32.818 ms. P95 went from 16.240 to 15.731, p99 from
19.938 to 18.610. Late intervals went from 554 to 529. The longest
interval still spanned three refreshes in both cases.

**Unverified** A net frame rate gain. The two control rides differ
by more than the change in mean work. Full player load orders,
compositor behaviour and real headset timing remain open.

## Reusing ordered grass bounds

**Read** In Steam 1.2.0416, AddGrass (0x007C4F50) updates groups
(0x007C511C to 0x008126D0), loads the parent at 0x007C512C and calls
its virtual slot +0x78 at 0x007C5130 before the terrain operation
at 0x007C5144. NiNode::UpdateWorldBound (0x0070A360) zeros only the
radius, visits the +0xB0 array in +0xB6 slot order, ignores holes
and either signed zero radius, copies the first live child bound
(+0x20 through +0x2C) and calls 0x0072A6B0 at 0x0070A3BA for each
remaining one. The tolerance comes from 0x00B27520 at 0x0072A764.
Cross-checks are SkyShaderProperty.cpp, NiNode.cpp, NiBound.h and
NiBound_Win32.cpp in the matching decompilation and the [existing
scene walk](../../re/functions/0x0070A0D0.md).

**Measured** a901ecf, 222933-slot1, same ride as above with
GrassSweep=2, AttachBoundReuse=0 and nested timers (809e68572863a2ea).
One 42.577 ms update ending at tick 429663429405 included 9 grass
calls totalling 17.623 ms, 354 placements at 14.030 ms and additions
at 7.562 ms. All 1,081 node bounds in the scene took 2.792 ms, the
429 grass group bounds 0.519 ms. Times overlap. The earlier 222722
driver stopped before completion with status 143. Exclude that run.

**Derived** Class A. Use only the virtual call at 0x007C5130 and
only when it still resolves to 0x0070A360. The [ordered fold](../../src/engine/scene/BoundPrefixLogic.h)
keeps the previous inputs and results by value, no scene handles.
A result is reusable only with identical input, previous result,
arithmetic controls and tolerance. A changed input can rejoin
the old sequence once the result matches bit for bit. Call the
game's own merge, in order, and publish the result immediately.
The all-empty case needs the old center. It goes to the game, as
do unusual bounds, self-links, nested calls, sizes outside 8 to
1,024 and unmasked x87 exceptions. Refuse changed instruction
signatures at installation. Scratch size is 32,780 bytes.
[Route] GrassBound=0 or absent retains the original, 1 compares
and leaves its result, 2 uses the fold.

**Measured** e01abe9, DLL 751e8a7e0e89fe96, 223215-slot1 missed
the ride (316.1 / 0.0 units). Excluded. Repeat 223445-slot1 passed,
2,524 comparisons, 33 fallbacks, zero mismatches, 485,020 slots,
5,175 merges. Original / fold sums were 10.238 / 6.426 ms.
737940a, DLL c6a6d980f39e8a4f, compares live values in place before
copying them. 223910-slot1 passed, 6,430.9 / 6,220.9 units, 2,524
comparisons, 33 fallbacks, zero mismatches, 483,435 slots and
5,319 merges. Original / fold sums were 9.287 / 2.288 ms. The fold
runs first and warms the inputs. These are diagnostic totals.
Both revisions passed 139 engine and 81 plugin tests at 32 bits
and the 64-bit BoundPrefixTest with ASan and UBSan.

**Measured** Same four-run procedure, 737940a, 2026-12-28,
c6a6d980f39e8a4f and 32ac86b1df7b19b8 with GrassSweep=2 held
constant. Vary only GrassBound. All four passed. Distances covered
12,430 to 12,701 units. Both mode 2 runs served 2,524 requests
and fell back 33 times each.

| Run | Mode | Builds | Grass total / mean ms | Work mean / p95 / p99 / worst ms | Over / late / total | Interval mean / worst ms |
|---|---:|---:|---:|---:|---:|---:|
| 225646-slot1 | 0 | 182 | 209.2 / 1.149 | 12.517 / 15.809 / 18.267 / 30.555 | 242 / 244 / 1480 | 16.197 / 41.667 |
| 225908-slot1 | 2 | 184 | 200.1 / 1.087 | 12.560 / 15.537 / 19.171 / 36.979 | 269 / 269 / 1456 | 16.464 / 41.665 |
| 230131-slot1 | 2 | 186 | 210.1 / 1.130 | 12.704 / 15.862 / 18.519 / 29.488 | 276 / 279 / 1445 | 16.580 / 41.669 |
| 230353-slot1 | 0 | 184 | 208.6 / 1.134 | 12.633 / 16.105 / 18.476 / 31.333 | 269 / 269 / 1456 | 16.464 / 41.667 |

**Derived** Grass builds pooled at 417.8 / 366 = 1.142 versus
410.2 / 370 = 1.109 ms, down 2.9%. As above, the maximum grass
call predates gallop. Update mean / worst was 3.301 / 21.885
versus 3.322 / 27.571 ms. Combined work mean / p95 / p99 / worst
was 12.574 / 15.955 / 18.267 / 31.333 versus
12.632 / 15.771 / 18.710 / 36.979 ms. Late intervals went from
513 of 2,936 to 548 of 2,901.

**Unverified** A whole-frame improvement. The higher maximum in
225908 did not repeat, but the active pair had more late intervals.
Retain the verified implementation behind its INI switch pending
stronger performance evidence. Leave GrassBound absent in the
examples for now.

## Optional grass placement cache

Use this after the final texture, mesh and plugin changes, including the
Bashed Patch. Landscape meshes and distant trees can be prepared separately.
The grass route changes placement in loaded exterior cells. The game still
decides what is in range and renders every blade. No ESP or save edit.

In the existing OBNG.ini under `[Route]` leave `GrassChunkIndex=0`.
`GrassCache=0` is the default. Set GrassEmpty, GrassTerrain and GrassCache
to 0 to leave the placement and terrain calls untouched. With GrassCache
at 1 the original builder always runs, GrassEmpty at 2 becomes comparison only, and the
cache summary counts possible reuse. With
2 a hit submits the first successful placement again. Both modes collect
new results. `GrassCacheDisk=1` loads OBNG-Grass.bin next to the DLL at
startup and refreshes it on a worker after changes, at most once per ten
seconds. Exiting early can lose the latest additions. Set it to 0 for
memory only. Mode 2 of **GrassCacheDisk** is reserved for the isolated
preparation tool below. To start over, move the bin file aside with the
game closed. Do not copy caches between profiles or machines.

**Derived** from the placement calls in [cell change hitches](../../knowledge/cell-change-hitches.md).
A successful result can persist across revisits and starts until eviction.
The game's original random sequence can differ on a hit. Unsuccessful
rolls are retried by the game. A snapshot holds at most 8,192 patches of
up to 64 blades each. Larger submissions pass through intact. The live
table takes about 9.2 MiB. A read or write can temporarily take up to
another 9.2 MiB. A changed call instruction or enabled GrassChunkIndex
disables this route. Read OBNG.log for the mode, preloaded count, hits
and fallbacks. For periodic totals use SummaryTimer=1 in [Log].

The profile checks the active ESM/ESP names, load order, master flags,
sizes, timestamps, file IDs and volume IDs. Missing profile information
disables persistence. Placement settings including iMinGrassSize, terrain
form, position, density grid, slope and water rules are checked on each
request. Fade distances affect which patches are requested. They do not
require regenerating already sampled patches. These are metadata checks.
If a tool edits terrain in place while preserving all checked metadata,
or another plugin changes terrain at runtime, clear the file or leave the
route off. The payload checksum detects accidental corruption only.

### Preparing an area before launch

This optional shortcut uses the same OBVR harness and stand-in as the
[tree tool](tree-lod.md). Use a working Linux runner, harness save and
the **same** game data, load order, grass mods and spacing as for play.
Supply a new output directory. With a matching build and game INI run

```sh
python3 tools/grass/prepare.py --dll build-grass-dll/OBNG.dll \
  --ini "$DATA/OBSE/Plugins/OBNG.ini" --output build-grass/meadow \
  --cell -13 21 --cell -26 -2 --minimum 64 --fade 7000 --end 8000 \
  --runner ../OBVR/tools/hand-script-run.py
```

Append any slot-specific runner arguments after its path. The default
world is Tamriel. Repeat --cell for up to 16 stops. Each stop samples the
surrounding loaded cells within grass range. This uses the game's own
placement calls in a separate instance. The worker in the player process
only writes snapshots. It never runs terrain or scene code. A partial
route is useful. Unvisited areas and omitted samples use the original
builder when first seen. The output reports the actual sampled cell
count. Review the run log for skipped destinations. Test the file via
`--plugin build-grass/meadow/OBNG-Grass.bin` with GrassCache=2 and
GrassCacheDisk=1 in a fresh slot. The tool never installs its output.

## A mounted dual-pass comparison on Deck, 2026-12-29

**Measured** [release controls](../engine-results-2026-12-29.md#reproduce-the-final-comparisons)
A B C, script 22a06214338e5ceb, slot 1, all three passed.
1536×1536 per eye, Dream Air stand-in at 72 Hz. Same 8000 end
and 7000 fade start. The used cone was 0.701 at every mark, with
GrassAllAround off on both sides. The previous sweep experiment
used 1.600 and different settings. Keep the two series separate.
B logs GrassTerrain and GrassEmpty. C also logs GrassSweep serving.

**Measured** checked against [two independent readers](../../tools/bench/frames/README.md)
at 5901065. `stereo.py RUN gallop:halfway --also halfway:finish --cpu-only`
checks complete CPU profiler captures, pose coverage, frame IDs,
two scene passes and two eye copies. Omit the first three seconds
of each half. The counts, work means and maxima also agree with
`ride-frame-split.py --hz 72 --skip-after 3 --from gallop --to finish`.
Work spans pose wait end through the start of the next wait including
driver stalls. Intervals use both wait ends. Over and late mean
work above one period and interval above 1.5 periods respectively.

| Run CET | Beats | Work mean / p95 / p99 / worst ms | Through Present / after mean ms | Over / late | Interval mean / worst ms |
| --- | ---: | --- | --- | ---: | --- |
| A original 072350 | 898 | 18.438 / 24.784 / 35.984 / 51.343 | 13.769 / 4.669 | 803 / 803 | 26.680 / 55.556 |
| B 866c552 072618 | 903 | 17.752 / 22.218 / 26.369 / 38.674 | 13.609 / 4.143 | 813 / 813 | 26.501 / 41.668 |
| C c735047 072843 | 893 | 17.643 / 22.476 / 26.378 / 36.876 | 13.713 / 3.930 | 825 / 825 | 26.813 / 41.669 |

**Measured** from gallop through finish, including the two guards,
179 grass builds on each. All cumulative maxima predate gallop.
No maximum for just the 179 calls. Counts are patches under the
Grass node. Host samples over the same span reported no VmSwap.

| Arm | Distance by half, units | Grass total / mean ms | Patches gallop / halfway / finish | Device busy mean | Peak sampled RSS / VRAM MiB |
| --- | --- | --- | --- | ---: | ---: |
| A | 6460.9 / 6062.2 | 612.9 / 3.424 | 139 / 154 / 166 | 66.23% | 483.3 / 630.3 |
| B | 6443.4 / 6035.4 | 403.5 / 2.254 | 139 / 153 / 165 | 69.40% | 520.4 / 632.9 |
| C | 6468.4 / 6114.3 | 414.4 / 2.315 | 149 / 164 / 178 | 67.47% | 514.2 / 633.5 |

**Measured** at mount all three had 63 patches. At pressed, before
the scripted repositioning, there were 63 / 63 / 67 and the logged
feet were up to 64.08 units apart. At gallop feet differed by at
most 0.1 unit and cumulative builds were 14 / 15 / 16. At halfway
and finish the widest separations were 25.71 and 107.05 units.

**Derived** C recorded lower mean and worst work than A but had
more late intervals and a slightly longer mean interval. The B to C
change did not repeat the isolated saving per grass build here.
The extra patches in C were present before the timed ride.
**Unverified** their cause, visual equivalence, an FPS gain or
GPU pass times. One ride per build with different traversal and
mount history cannot distinguish these effects.

## Trimming grass before rasterization on Deck, 2026-12-29

**Read.** Class A, logic 236635e, plugin b186f14 and shader cache 0ee2209. The whole indexed arm
of DrawShapeDirect 0x007694F0 reaches the device at 0x007696A6. The opt-in
route checks the geometry's TallGrassShader (vtable 0x00A9202C), the active
shader pair, the vertex declaration, frequency and static managed buffers.
It repeats the decision after the eye switch. It leaves the engine's
counters, transforms, shaders, constants and vertex range alone. A fully
rejected draw issues no draw call. Otherwise it issues the usual one
draw with possibly fewer triangles and a shifted start index. It keeps
any holes between retained groups. No query or history is used in mode 2.

**Read.** PackEntry 0x0076F590 reads the count at data +0x08, positions
+0x1C, four-float colors +0x24 and extra data +0x34. The stream lookup
at 0x00726320 uses +0x0C for vertex count, +0x10/+0x14 for stream count
and descriptors (28 bytes each), +0x20 for blocks and +0x26 for their
limit. 0x00726376..0x0072639C resolves the block index and byte offset.
See [pack evidence](../../re/functions/0x0076F590.md). The route checks
the CPU source and saves an extent on the resource. It never locks the
[write-only vertex buffer](https://learn.microsoft.com/en-us/windows/win32/direct3d9/d3dusage).
Only the readable INDEX16 buffer is locked once for a range check.
Resource destruction also discards its validation data.

**Measured.** Private inspections 20261229-150847 and 151227, slot 1,
found four grass meshes. All had 228 consecutive groups. Three had
40 vertices and 20 triangles per group, one had 30 and 10. Every
index stayed within its group. The float selector in the single extra
stream was exactly the group number throughout, 0 to 227. Declared
stream 0 used offsets 0/12/24/40/48 with stride 52. This is a gate,
not an inference from the draw's triangle count.

**Read.** Stock package 017, GRASS2030.vso (2248 bytes, FNV-1a
63fe1fdc), GRASS2004.pso (652 bytes, f0aa0186). Vertex words 195..205
take the selector's integer part into the [address register](https://learn.microsoft.com/en-us/windows/win32/direct3dhlsl/mova---vs)
and read c20 plus that index. Words 205..398 build a basis, rotate and
scale local coordinates, add wind proportional to squared color alpha,
then add the instance position. Words 453..545 project with c9..c12
and apply the far ramp to the four-component clip length, including w.
Pixel word 155 multiplies the binary texture decision by that fade.

**Derived.** The basis has a unit vector, its perpendicular cross product
with a vector of components in [-1,1], and that last vector. The cross
product length is at most sqrt(3). A conservative per-axis extent is
twice the local XY length plus absolute Z. Bound this over all vertices,
allow for instance scale, wind and rounding and propagate through each
projection row by its absolute coefficient sum. Require the entire box
outside a common clip plane or its nearest possible clip length beyond
the end of the fade with margin. All vertices then have zero far fade
in the latter case and zero fails GREATER. Check both readings of c22
because the shader also defines it locally. Keep doubtful groups.

**Unverified.** This assumes the engine's static managed buffers retain
the validated content for their lifetime. In-place modifications by a
third party after validation, other scenes, other drivers and a live
headset are untested. The switch defaults to 0. Unknown layouts and
changed programs, including the distance-based GrassFade twin, keep
the original ranges. Do not disable a player's fade fix to enable this
experiment. The comparison uses the previous stock-shader profile.

### GPU check

**Measured.** The first replay build 8a56638d8b3c4986 ran the discarded
ranges with the original alpha test and depth comparison ALWAYS. Among
completed queries the desktop reported zero survivors on 144,039,630
triangles (151701), VR zero on 84,674,410 (151847). Slot 1 on 2026-12-29
throughout. These diagnostics do not enter any timing comparison.

**Measured.** First release DLL 357bdbae7e3c9041, [Route] GrassTrim=1 in
d7c3c5fd59226486. For each changed range replay both discarded ends,
first with the live alpha test and then without it to measure coverage.
No color or depth writes, stencil off, one render target, depth ALWAYS.
Restore state and submit the original full draw. Cumulative through
the last logged summary, including setup and other views. Only completed
query pairs contribute triangles and samples. No query errors.

| Build | Mode | Slot time | Completed / issued | Checked triangles | Raw samples | Passed alpha |
|---|---|---|---:|---:|---:|---:|
| b186f14 | Desktop | 152150 | 81,410 / 81,438 | 139,897,370 | 2,264,556,213 | 0 |
| b186f14 | VR | 152336 | 72,537 / 72,550 | 93,965,110 | 8,110,576,709 | 0 |
| 0ee2209 (battery) | Desktop | 153419 | 150,094 / 150,094 | 235,475,460 | 3,870,577,582 | 0 |
| 0ee2209 (battery) | VR | 153606 | 84,552 / 84,688 | 104,007,000 | 8,935,793,751 | 0 |
| 0ee2209 (AC) | Desktop | 155659 | 143,292 / 143,292 | 241,947,680 | 3,892,583,525 | 0 |
| 0ee2209 (AC) | VR | 155846 | 93,198 / 93,306 | 119,312,150 | 10,819,301,863 | 0 |

**Derived.** The discarded spans did cover the target, but contributed
no alpha survivors even without scene depth rejection in these checks.
Coverage counts repeated samples and overdraw. It does not measure
unique pixels, shader invocations, GPU time or a percentage of all grass
pixels. Queries outstanding at the last summary are unverified.

**Measured.** GrassTrimLogicTest passed with 32-bit and 64-bit clang++.
It covers all 8,190 masks of lengths 1 through 12, incomplete groups,
overflow, stream mismatches, wind, scale, the two readings of c22, eye
changes, fade margin and invalid data. The release build passed 164
engine and 86 plugin tests. There was no deployment.

### Cost of validation

**Measured.** The first timed desktop pass fell from 85.070 FPS (150145)
to 52.596 (152554), mean/worst 11.755/18.867 to 19.013/83.308 ms.
A separate call timer in f685633ff89743cb (152959) split the validation
steps. AC disconnected in this diagnostic. Over 30,996 calls in its last report the vertex and pixel shader
getters plus bytecode checks took 67.633 and 64.271 microseconds per
draw. All other state checks together took 0.507, vertex and index
checks 0.399 and 0.197, constants 0.314 and the range plan 0.935.
The diagnostic run is excluded from FPS comparisons.

**Read.** 0ee2209 keeps one accepted and one refused identity per
shader stage on the vertex buffer through Direct3D's
[private COM data](https://learn.microsoft.com/en-us/windows/win32/api/d3d9/nf-d3d9-idirect3dresource9-setprivatedata).
The driver owns the stored references. The route releases each
[reference returned by the getter](https://learn.microsoft.com/en-us/windows/win32/api/d3d9/nf-d3d9-idirect3dresource9-getprivatedata)
and checks an unfamiliar object again. Buffer and shader replacements
cannot inherit a match just by reusing an address. The proof and
timing DLL for this build are both d8f0ed276dc78a04.

### Three-way measurements

**Measured.** Same [forest setup](../../knowledge/render-thread-hardware-profile.md)
as the stock foliage work. Deck AC, 15 W, exclusive parallel slots,
no SteamVR, OBVR 16f19d0903a2b857, save OBVRHarness, clear noon, HDR,
grass shadows on, fade from 7000 to 8000, full mips. All 19 private
shader package hashes matched. A is the game without OBNG. B is the
previous combined OBNG build c735047 (1cbd16157c8cd585), asset profile
801599053141a83e. C is 0ee2209 with only GrassTrim=2 added to that
profile (465acd5d8768987c). No query work in timings. No change to
density, draw distance, simulation, shaders or quality settings.

**Measured.** Desktop 1280×800 VSync off, frame observer fda64c146b060421.
The raw runner marks desktop FAIL solely for three missing headset fields
when rendering without VR. The desktop validator requires the expected
reason, full trace, correct size and script completion. VR used dual
4036×3376 passes with a 90 Hz Dream Air stand-in, IPD 63 mm. GPU times
sum both scene passes without the eye copies. No SteamVR compositor,
headset presentation or reprojection was measured. Intervals use main
loop completions on desktop and pose waits in VR. Forest to finish
excludes the first three seconds after the screenshot. Script hashes
3ba7edd4ce04321d and 4c8f7ea585d96a2a. Align twice and check logged
positions within 0.2 per axis, exact logged VR direction and a stable
grass count at both marks. The desktop log gives eye height only.

**Measured.** The first implementation without shader identity caching
was slow on both desktop runs (152554 and 154926, 52.596 and 53.58 FPS,
mean/worst 19.013/83.308 and 18.663/28.476 ms). Its first VR run
152741 gave 14.872 FPS, mean/worst 67.238/111.112 ms, GPU scenes
62.228/99.240 ms. The second VR slot 153146 finished the scenario,
then the local shell wrapper failed after writing the timing and pose.
That run was on battery. Also exclude the first cached desktop 153822
(battery) and VR 154011 (AC returned during the scenario). Repeated
both validation and timed runs on AC. The power check on host.csv and
the default AC requirement stayed unchanged. Earlier A and B pairs
145954/150145 and 150332/150601 preceded the power change. They remain
separate from the two complete series after reconnection.

**Read.** Recheck with tools/bench/frames/grass_trim.py using the base
INI and the proof, A, B and C slot folders as arguments. A reverse C B A
may follow. Supply the original sha256sum listing of the 19 packages
as shaders.sha256 beside host.csv for each run. The checker verifies
the DLL and the single INI insertion against the proof, shader files,
load order, save, settings, power, camera, coverage and zero queries in C.
By default it also requires equal patch counts across timed runs. Use
--allow-patch-variation to report the complete series with varying
counts, still requiring a fixed count within each run.

**Measured.** Two complete series on AC per mode, C B A then A B C.
Pool all intervals per arm, irrespective of patch count. See the
[individual results and host readings](grass-trim-2026-12-29.tsv).
Milliseconds are mean / p99 / worst. Budget uses 60 Hz desktop and
90 Hz VR.

| Mode | Arm | Frames | FPS | Interval | Over budget | GPU scenes |
|---|---|---:|---:|---|---:|---|
| Desktop | A | 3293 | 78.468 | 12.744 / 16.602 / 31.436 | 30 | — |
| Desktop | B | 3426 | 81.634 | 12.250 / 15.944 / 19.699 | 14 | — |
| Desktop | C | 3527 | 84.057 | 11.897 / 15.644 / 22.298 | 13 | — |
| VR | A | 647 | 15.425 | 64.829 / 77.782 / 78.522 | 647 | 60.129 / 64.439 / 67.265 |
| VR | B | 636 | 15.175 | 65.898 / 77.782 / 88.892 | 636 | 61.177 / 66.067 / 67.916 |
| VR | C | 636 | 15.175 | 65.898 / 77.781 / 77.784 | 636 | 61.156 / 67.217 / 69.183 |

**Measured.** C counters below sum the last complete log summaries
from the two timed processes per mode. They include loading and other
views and stop at the last summary. The denominator is all routed
whole indexed TallGrassShader draws entering the check, including
fallbacks. No diagnostic queries or replays. In a separate negative
control with the GrassFade replacement active (161324), all 298,555
grass draws retained their original ranges.

| Mode | Input triangles | Removed | Reduction | Input draws | Omitted | Reduction |
|---|---:|---:|---:|---:|---:|---:|
| Desktop | 1,776,374,740 | 472,281,340 | 26.59% | 615,794 | 78,060 | 12.68% |
| VR | 1,124,112,610 | 190,141,640 | 16.91% | 384,946 | 26,556 | 6.90% |

**Measured.** Equal patch count checks use the same controls. These
are subsets or extra runs, never additional weight in the pooled data.
At 78 patches, VR A/B/C 154701/160852/154226 gave 15.613/15.016/15.604
FPS and GPU means 59.373/61.913/59.305 ms. At 77 patches,
150332/150601/161109 gave 14.618/15.511/14.745 FPS and GPU means
63.739/59.678/63.115 ms. The B to C difference changed sign.
Both desktop C slots had 59 patches, both B slots 60. The original
had 60 or 61. Extra desktop trials stop at the first C with 60 patches
or three attempts, independently of timing.

**Measured.** The first extra C matched. At 60 patches desktop
A/B/C 160103/160253/161520 gave 78.584/79.844/85.551 FPS,
mean/worst 12.725/21.531, 12.524/19.699 and 11.689/20.144 ms.
Intervals above 16.67 ms numbered 11/11/2. Background activity varied
even at equal counts. Another 60-patch B (155303) gave 83.424 FPS.

**Derived.** The geometry and draw reductions are real in this setup.
Desktop C had a lower mean in these comparisons, but B varied and had
a shorter worst frame. The matched triad is one observation. VR showed
no repeatable frame or GPU scene improvement. Clipping and zero fade
are only part of invisible work. Do not extrapolate to all alpha holes
or occluded grass. Leave GrassTrim opt-in pending more scenes and
support for the distance-based fade shader.

**Unverified.** Equal patch counts do not guarantee identical plants,
actor activity or clock frequencies. No claim of identical whole-frame
images, general FPS improvement, compatibility with arbitrary runtime
buffer mutation or a result on real VR hardware.
