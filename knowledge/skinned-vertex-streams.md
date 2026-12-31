# Skinned bodies' vertex streams, and where a scene pass goes

Status: knowledge, written 2026-10-25 from OBVR (`../OBVR`,
docs/performance-spec.md sections 0, 1, 4 and 5; `src/render/StreamCopy*`,
`src/render/StreamReuse*`). Nothing of this is built in OBNG. OBVR built
two of the levers named below.

Marks: **read** = read in Oblivion.exe 1.2.0.416 (Ghidra/REA, the function
starts exported in `../OBVR/tools/oblivion-1.2.0.416-functions.tsv.gz`),
**measured** = measured in the game, **derived**, **unverified**.

Machine for every measurement: Linux, Proton, DXVK, RTX 4090, OBVR's dual
pass (the scene rendered once per eye), 75 Hz, headless harness. A monitor
player renders one pass a frame.

## What a person costs (measured)

- The opening's five people (the Emperor, three Blades, Valen Dreth), in
  view under the dual pass, measured on 2026-10-19:
  - A scene pass takes 2.85 ms with them and 0.72 ms with nobody in view.
    That is about **0.43 ms of engine CPU per person and pass**.
  - A person in armour costs about twice a monk. Three Blades draw 20
    skinned draws each.
- Interiors are cheap without people. Weynon Priory's house runs a 3.5 ms
  scene pass with its 95 skinned draws, and its people are behind the
  player.

## Where a pass with five people goes, by engine function (measured)

OBVR's render sampler took the render thread's eip and stack about every
millisecond: 11396 in-pass samples, a scene pass of 3.22 ms with the sampler
on (run of 2026-10-23 14:59).

| Share of a pass | What |
|---:|---|
| 24.0 % | the CRT's `memcpy` (0x009812C0): 79 % of it called per vertex from the indexed stream copy 0x0076E610, 19 % from the buffer unlock 0x00776D80 |
| 7.9 % | the stream copy's own loops, called from the copier 0x0076F590 |
| 2.5 % | 0x0076F3B0, the copier's memset loop |
| 13.1 % | DXVK: draws, constants, the unlock |
| 4.6 % | OBVR.dll |
| 3.8 % | 0x0047DA70, a sphere against a plane (culling, from 0x007D2EA0; the roles corrected 2026-10-30, knowledge/bone-palettes.md) |
| 40 % | the rest of the engine's render walk: 0x0077A1F0 on the stack in 49 % of samples, 0x00767520 in 40 % (corrected 2026-10-30: 0x0077A1F0 is NiD3DShader::SetupShaderPrograms, slot 14, called per partition and pass from the draws - program binding and constant maps, not a walk; 0x00767520 is NiDX9Renderer::DrawSkinnedPrimitive; knowledge/culling-and-draw-setup.md) |
| 4 % | ntdll and kernel32: locks (0x006FF9C0 is NiObjectNET::GetExtraData, a critical section on 0x00B3F600 - read 2026-10-30), file reads |

The allocator and the critical sections together take **under 0.5 %** of a
pass (measured). A heap replacement or lock hooks, the approach of Oblivion
Stutter Remover, find nothing to speed up here (derived).

## The stream packing: what the engine does (read)

**Every pass, the engine copies every skinned body's vertex streams into
its dynamic vertex buffers again.** Whether it also transforms them on the
CPU is unverified (see the end). These figures are for five people (measured):
- 3.7 MB copied per pass.
- 135 dynamic-buffer unlocks per pass, against 6 with nobody in view.

- **The stream packer** is 0x00763130,
  `thiscall(renderer, record, geometry, a3, desc, custom, force)`. It
  returns al=1.
- It reaches **the copier** 0x0076F590 (read 2026-10-30: NiDX9ShaderDeclaration::PackEntry,
  `__stdcall` with seven arguments, called once per declaration entry from
  the declaration's vtable slot +0x6C = 0x0076FE20 - there is no direct call
  from 0x00763130; the earlier note that 0x00771790 / 0x00773330 reach
  0x0076FE20 through that slot was a sampler artefact - 0x00773330 is
  TextureStageGroup::ApplySamplerStates and touches no stream, see
  re/functions/0x00773330.md and OBVR's performance-spec.md:743 - the second
  entry is the whole-geometry arm 0x00767B40 under 0x0077A310). PackEntry builds the descriptor and calls **the stream copy**
  0x0076E610 only with a non-null source, so the zero-fill path below is
  not reached from it. The stream copy has three paths:
  - **zero-fill**, the copier's memset loop 0x0076F3B0;
  - **straight runs**, with unrolled 8, 12 and 16-byte copies;
  - **indexed**, the path skinned bodies take. Its loop at 0x0076E690
    reads the partition's index, computes the source and **calls `memcpy`
    once per vertex for 8 or 12 bytes**. That loop is the single largest
    item in the table above.
- **The stream copy 0x0076E610 at instruction level** (read 2026-10-30,
  `re/functions/0x0076E610.md`, held by three skeptics; proposed
  `CopyVertexStreamElements`): cdecl with one argument, the copier's 0x28-byte
  descriptor (OBVR's `StreamCopyDesc` layout confirmed field for field; the
  type code at +0x00 is never read; `count` and `sourceWords` are words);
  ECX is not an input; six plain `RET`; returns the running total. Path
  order: a null source (+0x10) takes the zero-fill **before** the index test;
  then an index table (+0x0C) takes the indexed gather; otherwise the
  straight run, inline dword moves for exactly 8, 12 and 16 bytes and a
  `memcpy` loop for every other size (also 4). The 8/12/16 paths return
  `count * countedBytes` from one 32-bit IMUL, the other paths sum it per
  element (equal modulo 2^32). Count 0 returns 0 and writes nothing; `dest`
  is never null-tested. The function reads no global and no clock.
  Ghidra had no function here (it is reached through the routine table that
  0x00771300 fills, pseudocode: the same-format copy for formats 1-4);
  created 2026-10-30.
  - **Finding for OBVR** (`StreamCopyLogic.h`, `StreamCopyFast` and
    `StreamCopyReference`): on the **zero-fill path the engine memsets
    `countedBytes` (+0x1C) per element, not `elementBytes`** (read:
    0x0076E642/0x0076E64E load [EDI+0x1C] as memset's size; +0x14 is not read
    on that path). OBVR's reference and fast copy memset `elementBytes`.
    The in-game check (202000 copies, 0 mismatches) cannot see this when
    `countedBytes >= elementBytes` (the engine's extra zeroes survive or lie
    outside the compared span), and the zero-fill path may never run from
    0x0076F590 (its pseudocode calls the routine only with a non-null source,
    unverified). It matters only if a caller passes a null source with
    `countedBytes != elementBytes` - open. Every other path matches OBVR's
    reference (source address, size, dest step, total, path order); OBVR's
    extra inline size-4 case is an optimisation, not a difference.
  - The line above calling 0x0076F3B0 "the copier's memset loop" is doubtful:
    in the decompiled table filler it is another table routine with the
    same descriptor shape whose null-source path memsets **0xFF**, not 0
    (unverified, pseudocode of 0x0076F3B0 and 0x00771300). OBVR's
    performance-spec carries the same wording.
- **A second entry into the packing** comes from the shape render
  0x00767B40 (the whole-geometry arm under 0x0077A310, read by OBVR
  2026-10-30; the earlier attribution to 0x00771790 / 0x00773330 was a stale
  return word, re/functions/0x00773330.md C16-C18). Measured: another 0.5 to
  0.6 MB a pass, in 210 small copies.
- **A staging copy at every unlock.** Every dynamic buffer is written
  through a system-memory staging copy:
  - The lock wrapper 0x00776C90 hands out `[this+0x40]`.
  - The unlock 0x00776D80 copies that staging memory into the mapped D3D
    pointer `[this+0x48]` with `rep movsd` at 0x00776D8F.
  - Every byte packed is therefore written twice.
- **The dynamic-buffer ring** is 0x007829A0 (DynamicVertexBufferRing::Reserve,
  proposal; re/functions/0x007829A0.md, read 2026-11-04),
  `thiscall(ring; bytes, ...)`, ret 14h, called only from
  NiDynamicGeometryGroup's allocate slot 0x0077E430. It hands out a slice of
  the ring's one vertex buffer from the cursor +0x14 and returns the lock
  flags for it: NOOVERWRITE (0x1000) while appending, DISCARD (0x2000)
  forced at offset 0 (the wrap). It does not lock. It creates every dynamic
  vertex buffer the engine makes, 2048 to 120384 bytes, at 0x00782A08.
  - The ring's capacity at +0x08 is the **largest single request seen**,
    rounded to 16, plus 32.
  - A bigger request frees the buffer and creates a new one of that size,
    with usage 0x208 or 0x218.
  - A request that fits behind the used mark at +0x14 locks with
    NOOVERWRITE (0x1000). One that does not fit resets the mark and locks
    with DISCARD (0x2000).

### What the staging copy does under DXVK (measured, partly unverified)

- In one run the unlock's `rep movsd` took 1.2 ms a pass; in others it
  took 0.15 ms.
- OBVR's spec explains this with DXVK: it places a WRITEONLY dynamic
  buffer in device-local, host-visible memory when it can (DXVK's
  `D3D9CommonBuffer::CreateBuffer`, from deepwiki on doitsujin/dxvk). A
  dword copy into VRAM over the BAR then runs at PCIe speed.
- Which placement a run gets varied from start to start. This was read from
  the copy rates, not from a DXVK log (unverified beyond that).
- `d3d9.cachedWriteOnlyBuffers = True` in dxvk.conf keeps those buffers in
  cached system memory and removes the 1.2 ms case (measured).

## What OBVR changed, and what it gained (measured)

- **The fast stream copy** (OBVR `[Render] FastStreamCopy=1`, also in the
  plugin "Oblivion Frame Fixes"). An entry detour on 0x0076E610 with the
  same contract; the element size is decided once per call, not per vertex.
  - Checked against the engine's routine in the game: 202000 copies,
    0 mismatches.
  - The memcpy-per-vertex plus the loop went from 27 % of a pass to 10 %.
  - Together with the dxvk.conf line, the scene pass went from 3.22 ms to
    2.13–2.57 ms.
  - Flat, one pass a frame like a monitor player: 5.43 ms down to 5.06 ms
    a frame (7 % of the work).
- **Skipping the second eye's packing** (lever 2, `[Render]
  StreamReuse`, off by default). The second pass reuses the first pass's
  packed streams when no DISCARD has hit the buffers since:
  - 98539 packs compared, 0 mismatches.
  - 92 % of the second pass's packs skipped; its copies fell from 1.37 MB
    a frame to nothing.
  - **No measurable gain.** After the fast copy, those copies were worth
    only about 0.14 ms a frame, and the second entry 0x0076FE20 stays
    unseen.
  - Lesson (derived): after the fast copy, the remaining cost is the
    engine's render walk, not the bytes.

## What a modern engine does instead

- **Skin on the GPU.** The bind-pose vertices stay in static GPU buffers;
  only the bone matrices change per frame. They are uploaded to a constant
  or structured buffer, and the vertex shader or a compute pass does the
  skinning. Nothing of the mesh is repacked on the CPU.
  - Unreal Engine's `FGPUSkinCache` dispatches compute work per skinned
    section into GPU read-write position and tangent buffers (`Dispatch`,
    `GetPositionBuffer`, `GetPreviousPositionBuffer`, `GetTangentBuffer`).
    Read in the API listing
    https://dev.epicgames.com/documentation/en-us/unreal-engine/API/Runtime/Engine/FGPUSkinCache;
    the general skeletal paths are on
    https://dev.epicgames.com/documentation/unreal-engine/skeletal-mesh-rendering-paths-in-unreal-engine
    (not read beyond the title).
- **Write dynamic data straight into persistently mapped upload memory**,
  once, not through a staging copy. Size the rings to a frame's volume, not
  to the largest single request (derived from the ring manager above; not
  sourced from an engine).
- For OBNG (derived): Oblivion already sends bone palettes to the vertex
  shader as constants, and OBVR's bone lock hooks exactly those
  `SetVertexShaderConstantF` rows. Whether the engine's skinned shaders
  skin on the GPU and the CPU copy only re-packs streams, or whether the
  CPU also transforms the vertices, is **unverified**. Settle that first by
  reading the skinned draw path from 0x00767B40.

## A crowd's pass is the volatile packing (2026-11-09 21:50, runs obng-actors-count/20261109-183942 and -215051)

Measured on the actor-count scenario (Gold Road spot 2, then 20 / 40 / 60 of
the opening's cast placed in view; Linux, DXVK, single pass, Oblivion Frame
Fixes' fast copy on):

- **OBVR's render sampler cut by the marks** (tools/re/sampler-phases.py,
  run -183942): the in-pass samples go from 3.6 to 15.2 a frame (about ms)
  between the empty road and 60 placed NPCs. Of the 11.6 gained: Oblivion
  Frame Fixes' stream copy +3.7, the CRT memcpy 0x009812C0 +1.5 (the
  unlock's staging copy and the copier), 0x0076F3B0 +0.45, D3D9 (DXVK)
  +1.3, OBNG.dll +0.4, OBVR.dll +0.3; everything else of the engine's draw
  walk together under 2. Half of a crowd's pass is copying vertex bytes.
- **The pack-cache probe** ([Probe] PackCache, run -215051; the probe's
  hashing slows the run, the counts stand): no volatile pack at all on the
  road with its 64 actors (the Walkers' bodies and the creatures are
  static data: 1 180 early-outs a frame); with the cast placed, **one
  volatile pack per placed NPC and frame** - 61 packs a frame at 60 NPCs,
  each a 0.3 MB staging block, 18 MB a frame, every one reserved at the
  ring's offset 0 and locked with DISCARD (the slice the same every time).
  40-90 % of the packs carry the bytes of that key's previous pack (90 %
  right after a spawn, 40-45 % with all 60 moving and talking).
- So the opening's cast carries one volatile geometry each that the road's
  actors do not (the FaceGen head is the candidate: unread), and each costs
  a 0.3 MB pack plus the staging copy every frame, about 90 us an NPC
  (derived: 5.6 ms of copy samples over 61 packs).

What follows for the lever (docs/subsystems/stream-packing.md, L3): its
ceiling was 0.4 ms on the Walkers scene and is 2-5 ms a frame in a crowd of
named NPCs. Two separate gains: (a) skipping the pack whose source did not
change - needs the change signal (who writes a volatile geometry's vertex
arrays: the head's morph, unread) and a buffer that survives between
frames (the ring's DISCARD renames the bytes every pack: the route must
own those chips); (b) the size of a pack - 0.3 MB for one head is more
than its vertices should need (unread: whether the whole chip is copied at
the unlock whatever was written).

### What a volatile pack is, and a change signal that does not hold (2026-11-09 21:57-22:05, runs -215701, -220046)

- **The pack's size is the mesh's** (run -215701, the probe's description
  of the first volatile packs): every one is a geometry data of 3 515
  vertices with a skin of 5 bones, stream 0, 309 320 bytes locked - 88 bytes
  a vertex, the whole chip; packed under two declarations (0x12004188 and
  0x120007E0 in that run). The unlock copies exactly the locked bytes (read,
  re/functions/0x00776D80.md). So nothing is over-copied: the block is one
  mesh per named NPC, the same vertex count for every one of the cast (the
  head is the candidate; the name is unread).
- **BSFaceGenNiNode's gated morph 0x0055D1B0 is not the change signal**
  (run -220046: the probe stamped every child geometry's data when
  0x0055D1B0 ran and compared with the packs' verdicts): with 60 NPCs,
  3 500-4 600 morph calls a window against 12 000-14 000 volatile packs, and
  of the packs whose data was *not* stamped since their last pack, 5 400-
  6 500 were the same and **700-6 900 changed**. Either the volatile data is
  not a direct child's of the head node, or another writer changes it (the
  gate of 0x0055D1B0 lets only near or important actors through; the
  animation step vfunc_DC / vfunc_8C runs for all), or the changes are not
  the source's (the two declarations sharing one staging block: a pack under
  one layout leaves the other's bytes behind). Unread; the signal needs the
  writers of that data's vertex array found by reading, not by guess.
- **The modify bracket 0x00728AB0 is not the signal either** (run -220731:
  the probe stamped the bracket's object and the one at its +0x34 on every
  opening, 18 000-22 000 a window): unstamped packs 5 000-6 700 same and
  1 100-6 600 changed, the same picture as with the morph. In both runs
  the unchanged packs stay near 6 000 a window (24 a frame) whatever the
  NPC count, and the changed ones grow with it (20 -> 60 NPCs: 1 100 ->
  6 500). Neither guess names the writer. What settles it without another
  guess: hash the source arrays (the data's vertex and normal pointers) at
  the packer's entry beside the packed bytes - a pack that changes with an
  unchanged source is the packer's own doing (a skinned blend on the CPU
  for this 5-bone mesh, or stale staging bytes), one that changes with the
  source has a writer still to find.

### The changed packs are 16 bytes of the vertex the source does not explain (2026-11-09 22:11-22:20, runs -221154, -221500)

- **Source against packed bytes** (run -221154: the data's vertex and normal
  arrays hashed at the packer's entry, compared with the unlock's verdict,
  per 10 s window at 20 / 40 / 60 NPCs): with the source as at the key's
  last pack, 4 900-6 900 packs the same and **700-7 300 changed**; with a
  changed source 80-260 packs, every one changed. So the head's vertices
  really change in about one pack a frame (the morph), and thousands of
  packs change with an unchanged source.
- **Which bytes** (run -221500: the last staging block kept per key, the
  changed packs compared byte by byte, per 88-byte vertex): 27 % of the
  vertices differ, and nearly all of it at **offsets 40..55** (25-32
  million byte differences a window in each of the four dwords there)
  against 0.1-0.2 million at offsets 0..11 (the position: the real morphs);
  nothing anywhere else - not the normal, not the rest.
- Derived, to be read: a 16-byte element at +40 that one of the two
  declarations does not write (or writes from another array), so the
  staging block's leftovers from the previous pack - another NPC's head,
  the same topology with another face - stay in it; OBVR's spec noted
  "staging garbage in the gaps" for this path. If the declaration that
  leaves them does not read them either, 98 % of a crowd's volatile packs
  write nothing new that is used.
- **What this makes of lever L3**: a pack is redundant when the source
  arrays did not change; that is knowable for the price of hashing 84 KB
  (about a tenth of the pack) until a writer-side signal is read. Open
  before a build: the two declarations' entries (which element is +40, who
  reads it), and that the chip's buffer keeps its bytes while its pack is
  skipped (the probe saw one buffer per key and the slice never moving).

### The declarations, the gap named, and why a skip alone cannot work (2026-11-09 22:21-22:40, runs -222143, -222808, -223128, -223414)

- **Both declarations of the head have one layout** (run -222143, stride
  88): position +0 (selector 0), blend weights +12 (1), blend indices +24
  (2), normal +28 (3), **colour +40 (4, 16 bytes)**, texture coordinates +56
  (5), two extra-data entries +64 and +76 (negative selectors). The data has
  no colour array (+0x24 null) and PackEntry writes an entry only from a
  non-null source, so the colour entry is never written: the 16 bytes that
  differ between packs are the staging block's leftovers. Gate on that:
  29 377 changed packs with unchanged positions and normals, **0 with a
  difference outside bytes 40..55**. A head's pack is redundant whenever
  its positions and normals did not change - 98 % of a crowd's.
- **But a volatile pack's bytes do not survive the next one** (the route's
  gate, [Shadow] VolatilePack, runs -222808 and -223414: every unlock of a
  dynamic buffer names its writer): of 21 000-23 000 volatile packer calls
  a window, 20 993-22 920 found their record's vertex buffer written by
  another record since their own last pack. All heads of one stride share
  the dynamic ring's one vertex buffer, each pack takes offset 0 with
  DISCARD and is drawn before the next one overwrites it. (The earlier
  "one buffer per key" of the pack-cache probe was the keys' count, not
  proof of separate buffers.) Presenting the data to the packer as mutable
  instead of volatile does not change it: the record's chips still come
  from the dynamic group (run -223414, the same counts).
- So the skip needs buffers of its own: either the head's record moved to
  a static group (where that is decided is unread), or the route gives each
  such record a private vertex buffer and lets the engine's own mutable
  pack fill it (the chip's buffer pointer swapped; the device's Reset must
  release them - the occlusion culler's reset handling is the pattern).
  Medium, with the risk in the lifetime of those buffers; the gain is the
  5-6 ms of a 60-head crowd (1-2 ms with 10-20 named NPCs in view) on
  Linux, unmeasured on Windows.
- The gate's comparison itself held where it applied: 471 and 952
  would-skip packs verified, 0 mismatches. [Route] VolatilePack stays off:
  as built it skips next to nothing.
- The actor-count scenario still fails to draw the crowd in about one run
  of four (run -223128: 8 000 skinned draws a window against 160 000).

### Built: the heads moved to the unshared geometry group, their unchanged packs skipped (2026-11-09 22:41-22:50)

- **The engine has the buffers the skip needs** (read in the instructions):
  NiUnsharedGeometryGroup (vtable 0x00A8AF88, the singleton at 0x00B428A0,
  alive in the game with its device) allocates one vertex buffer per record
  and stream (0x0077DE40: CreateVertexBuffer, write only, D3DPOOL_MANAGED,
  bytes = stride x the record's vertex count) and releases it with the chip
  (0x0077DEE0). A record changes group with the engine's own unregister
  0x00782930 (counter down, owner cleared, every stream's chip released
  through the old group, the index buffer released) and register 0x00782910
  (counter up, owner set).
- **The route** (plugin/src/FastVolatilePack.cpp, [Route] VolatilePack; the
  decisions in src/engine/render/VolatilePackLogic.h): at the packer's
  entry a volatile record still in the dynamic group is moved to the
  unshared one; a pack that must run is run as a mutable one with every
  dirty bit (the record's chip is kept and its own buffer filled); a pack
  whose positions and normals equal the kept ones, with every buffer last
  written by this record, takes the packer's static early-out.
- **Gate** ([Shadow] VolatilePack, run obng-actors-count/20261109-224126):
  18 records moved, then no buffer written by another record; 114 305
  packs that the route would skip were run and compared with the record's
  last pack outside the unwritten colour entry: **0 mismatches**.
- **Routed** (run obng-actors-count-eyedump/20261109-224408, 60 heads):
  21 600-22 400 packs a window skipped (99.8 %), 6.4 GB a window not
  copied. The sampler by phase, 60 NPCs against the empty road: Oblivion
  Frame Fixes' copy +0.62 samples a frame (+3.7 without the route), the CRT
  memcpy +0.31 (+1.5), 0x0076F3B0 gone (+0.45); OBNG.dll +1.36 (+0.42
  without) - the comparison of 84 KB of positions and normals twice a head
  and frame, about 1 ms at 60 heads, the next thing to cut (once a frame
  per data, or a writer-side signal). In-pass 12.2 samples a frame against
  15.2 (with the eye dumps on in this run): about 3-4 ms of the 5.6 gone.
- **The picture** (eye dumps, run obng-heads-near/20261109-224701: three of
  the cast 90-170 units ahead, route on): bodies, armour, helmets and the
  one bare head seen from behind look as expected; no face is in view in
  the dumps, so the faces are **not checked** - a look in the game decides
  before the switch becomes a default.
- Open: OBVR's hooks on the same entries (asked), the device reset with
  moved records (managed buffers survive it by the pool's contract;
  untested), the comparison's cost, Windows.
- **A face in the picture** (2026-11-09 22:52-22:55, tools/hand-scripts/
  obng-heads-face.txt: Valen Dreth 80 units from the camera, facing it; run
  obng-heads-face/20261109-225212 with the route, -225343 without; the
  left eye's dumps at four marks, cropped side by side in
  artifacts/shadow/obng-heads-face/faces-route-on-above-off-below.png):
  face, eyes, ears, hair and body look the same with and without the route
  - a picture impression at 642 px, the head about 50 px, one NPC, not a
  measurement. With the route 1 961-2 257 packs a window skipped and 71-79
  packed for a changed source (the face still animates). [Route]
  VolatilePack=1 was set in the Windows OBNG.ini on Nadi's word for the
  look in the headset; the shipped default stays 0 until then.

## The source check's compare was the C runtime's memcmp (measured 2026-11-24)

In the tutorial's fight (obng-profile-prison-fight-hold, five people near the player, the routes as played)
`_memcmp` was the second function of OBNG.dll inside the scene pass: 729 of 29 381 in-pass samples, 0.18 ms a
frame, all of it under the volatile pack's `SameSource` (the sampler's stack words: `PackerReplacement` +0x67F and
+0x836, positions and normals) - about 245 KB compared a frame, 1.4 GB/s. The DLL's memcmp is the static 32-bit C
runtime's. `memory::EqualBytes` (src/engine/memory/EqualBytesLogic.h, tests/EqualBytesLogicTest.cpp: every length to
300 bytes at four alignments, a difference at every place) compares sixteen bytes a step with SSE2 and answers
equality only; `SameSource` uses it. No key: the answer is memcmp's.

| run (obng-profile-prison-fight-hold/) | OBNG.dll | the compare and its caller, in-pass samples | ms a frame |
|---|---|---:|---:|
| 20261124-130308 | b48ba404 | `_memcmp` 729 + `PackerReplacement` 18 of 29 381 (2.54 %) | 0.18 |
| 20261124-140820 | 0a50152f | `EqualBytes` 105 + `PackerReplacement` 111 of 29 128 (0.74 %) | 0.05 |

About 0.13 ms a frame in this place (by the sampler's shares; the pass's own time differs by more than that from
run to run). The share grows with the heads in view. OBNG.dll 7a21897b in both games.

## Reusing an equivalent head declaration

2026-12-21 · Class A · OBNG `32bdfe2`. Follow-up to the
[combat profile](combat-render.md#classic-geometry-and-shader-costs)
and the [E3 fix](other-plugins-code-patches.md#stretched-faces-at-the-vilverin-fire-with-reloaded-e3-2026-12-20).

**Measured.** Gold Road layout probe 122218, slot 4, DLL SHA-256 prefix
`5a7badd4cc530f0f`. The two observed declarations had different handles
and different device declarations. At the first full pack for each
they referred to the same partition, record and 3,515-vertex data.
Both had the vtable at 0x00A89C74, one stream, stride 88 and flag zero.
All seven words in each of the eight entries matched, including the
two extra-data selectors. The geometry had no colour array. These
are the values recorded in [kHead](../src/engine/render/VolatileLayout.h).

**Read.** The [stream packer](../re/functions/0x0076FE20.md) at
0x0076FE20 calls declaration slot +0x70. At 0x00770120 this calls
slot +0x74, which reaches 0x00771150. The instruction at 0x00771157
loads the device declaration at +0x30 and 0x0077115F checks the modified
flag at +0x28. Changed declarations need regeneration. At 0x007780D0
the renderer transfers the existing reference to the requested device
declaration (record +0x0C) and clears the FVF at +0x08. The instructions
agree with the local NiDX9ShaderDeclaration.cpp and NiGeometryBufferData.cpp.

**Read.** In [the plugin](../plugin/src/FastVolatilePack.cpp),
`[Route] VolatilePack=1` retains the same-handle rule. Mode 2 adds one
case for different nonzero handles. A successful full pack must have
produced the exact head layout in an unshared buffer. The incoming
declaration must independently match that layout, with the same live
stride and binding. A failed or incompatible full pack clears eligibility.
The existing force, allocation, source-byte and last-writer checks stay
in force. The plugin binds the incoming device declaration through
0x007780D0 before taking the static early return at 0x0076317C.
The extra state is 17 32-bit words per record. No extra vertex buffers
or retained declaration references are needed.

**Derived.** A second buffer would duplicate the same stream on this
workload. An E3 change from 88 to 72 or back still needs a full pack.
Neither stride alone nor a repeated handle pair is proof of equivalence.
Mode 2 inherits mode 1's assumption that the auxiliary mesh arrays are
stable. It also checks their identities when changing declarations.
**Unverified.** Mods editing those auxiliary arrays in place, device
resets, Windows and headset performance.

**Read.** `[Shadow] VolatilePack=2` runs the original full pack on every
candidate. It compares the written stream bytes, excluding the existing
unwritten colour gap, and checks the resulting binding including the
expected device declaration. The count of equivalent declarations is
a subset of the skip count.

**Measured.** Gold Road shadow 123259, slot 4, DLL `275830fd4eb97c84`,
INI `f7bf3ea548894ce9` (SHA-256 prefixes). The short check ends 26 s
after wave50. Through the last summary, 190,709 comparisons had zero
mismatches. The interval counters reported 142,934 changes of declaration
that qualified. This includes the approach and the start of the fight.
Use the separate comparison below for the steady-state frame budget.

**Measured.** The [Vilverin camera turn](../tools/hand-scripts/obng-vilverin-faces.txt)
used OBVRHarness, Reloaded E3 DLL `d312e404f763a936` and the
[same preset and overrides](other-plugins-code-patches.md#stretched-faces-at-the-vilverin-fire-with-reloaded-e3-2026-12-20)
as the original regression, including `UseVanillaShaders = 1`.
Both exclusive runs used the DLL above and INI `7124c29877905816`
(the earlier fixed test INI with route mode 2). Set SummaryTimer to 1
and SummaryEverySeconds to 10 in the slot. Both loaded VolumetricLight
and 21 SkinVanilla shaders. The stand-in's missing eye texture and
IPD lines were the only runner problems in these flat tests.

| Run, slot 1 | Equivalent switches | Repacked on declaration change | Result through last summary |
|---|---:|---:|---|
| 124918, Shadow VolatilePack=2 | 73,115 | 38,383 | 142,239 proposed skips compared, zero mismatches |
| 125704, Route VolatilePack=2 | 71,337 | 34,899 | No stretching visible in any of 26 orbit pictures |

**Measured.** The routed pictures were reviewed as full scenes and
head crops. This is the scene where 0.1.4 had 14 stretched pictures.
The images sample the camera turn. They do not cover every frame.

### Comparing the two modes

**Read.** The [private builder](../tools/viblivion/pack-compare.sh)
relinks the current build with a combat census and a [switch](../tools/viblivion/PackCompare.inc)
that changes only the layout optimization in the same fight. A is the
old same-handle decision, B allows the new reuse. Each A/B/B/A group
has four blocks of 12 updates. A full reference pack invalidates the
saved layout so the candidate cannot use stale evidence. No per-draw
timers or shadow copies. Use the original player settings on both arms.

**Read.** The [report](../tools/viblivion/pack_compare.py) starts one
second after each late heading change and stops at the next heading
or the combat display. Keep only complete groups with a continuous
count of 50 combat controllers. Within each block, omit the transition
step and any MangoHud frame that crosses a boundary. Mean FPS is
1,000 divided by mean frame ms. Also compare elapsed time over all
12 updates including the transition. Hit counts include all 12.

```bash
root="$PWD/artifacts/combat/pack-$(date +%s)"
bash tools/build-plugin.sh --no-deploy
bash tools/viblivion/pack-compare.sh "$root" "$PWD/build-plugin"
COMBAT_PLUGIN_DIR="$root" bash tools/viblivion/combat-run.sh classic fifty-hold
python3 -B tools/viblivion/pack_compare.py "$capture_directory"
```

**Read.** Pass the inner slot directory. Follow the [harness rules](../AGENTS.md).
Check exclusive execution and the runner summary. The flat tests
disable VR rendering and report missing mock headset textures, rate
and IPD. Do not accept another failure. Omit the light preset to keep
the rendering workload. The [Gold Road settings](combat-fifty.md#conditions-and-controls)
use official data, sound off and 2560×1440. No deployment.

**Measured.** Gold Road, 2026-12-21, Classic `32bdfe2`, Linux/Proton,
OBVRHarnessTall, slot 1, private comparison DLL `840bb57605f89ce5`,
INI `c597a03660914cb5`. All three fights ran exclusively in flat mode.
Each runner verdict was FAIL solely for the missing headset lines
above. Attempts 124013 (stopped while waiting) and 124430 (another
game running) supplied no samples. Run IDs use the outer directory
time. The inner directory for 130651 starts at 130652.

**Measured.** Every row covers 50 active combat controllers. PC is the
number targeting the player throughout those groups. Values read
mode 1 → mode 2, milliseconds per frame unless specified.

| Run and heading | PC | Groups | Frames | Mean | FPS | Saved ms |
|---|---:|---:|---:|---:|---:|---:|
| 124450 0° | 48 | 1 | 20 → 20 | 22.255 → 16.923 | 44.93 → 59.09 | 5.333 |
| 130651 180° | 49 | 9 | 180 → 180 | 19.684 → 15.326 | 50.80 → 65.25 | 4.358 |
| 131914 0° | 50 | 16 | 322 → 320 | 22.917 → 16.714 | 43.64 → 59.83 | 6.203 |
| 131914 180° | 50 | 16 | 320 → 319 | 20.713 → 16.579 | 48.28 → 60.32 | 4.134 |

| Run and heading | p95 | p99 | Worst | Frames over 1/60 s |
|---|---:|---:|---:|---:|
| 124450 0° | 25.018 → 18.354 | 25.018 → 18.354 | 25.018 → 18.354 | 20 → 10 |
| 130651 180° | 21.340 → 16.902 | 22.378 → 21.823 | 23.108 → 22.857 | 180 → 15 |
| 131914 0° | 27.845 → 21.753 | 30.630 → 25.556 | 33.699 → 28.914 | 322 → 108 |
| 131914 180° | 25.746 → 21.920 | 27.793 → 24.471 | 30.091 → 28.377 | 319 → 123 |

**Measured.** No complete group qualified at 180° in 124450 or 0° in
130651. In 131914 the eligible intervals covered 18251.138440–18266.356607
and 18268.015031–18282.335373 s. All 32 groups improved. Including
transition updates gave 22.934 → 16.697 and 20.771 → 16.521 ms per
step, with 70.75 and 49.21 equivalent switches per candidate step.

**Derived.** With all 50 targeting the player, mean frame time fell
27.1% and 20.0%. The average is near 60 FPS, but 33.8% and 38.6% of
candidate frames still exceeded the budget. The alternating blocks
sample a moving fight. They isolate this switch in one build, without
replaying identical frames. The earlier 14.080 ms scene profile used
a different fight and instrumentation. The comparison with 0.1.5 under the
player's mod list and the causes of the long frames are in
[combat-tail.md](combat-tail.md), stereo in [combat-vr.md](combat-vr.md).

## The parts of a face without a skin: packed at every draw, and left out (2026-12-28)

Class A, verified. `[Route] GeometryPackSkip` (src/engine/render/GeometryPackLogic.h, plugin/src/GeometryPackSkip.cpp; test
tests/GeometryPackLogicTest.cpp). Chorrol with Better Cities and Unique Landscapes, 25 against 25, Steam Deck, flat, 1280x800.

- **Read.** Eyes, mouth, teeth, tongue and ears are geometry without a skin, each with a morph controller, marked volatile (0x8000 in the
  data's word +0x2E). For such data NiDX9Renderer::PackGeometryBuffer 0x00767B40 sets every dirty bit at every draw (0x00767CE9-0x00767CF7)
  and packs all of it, entry by entry of the declaration (0x0076F590), into the ring all volatile geometry shares. The mark a morph leaves
  (bit 0) therefore decides nothing.
- **Measured** in the check (`GeometryPackSkip=2`, the game packs, the bytes of two packs with the same sources are compared where the
  declaration writes): 86 to 95 % of these packs repeat the one before. 0 of 347 624 streams differ in a fight, 0 of 61 766 in Chorrol and Skingrad
  (fightCp/20261228-173622, city2p/20261228-173414), 0 of 232 203 in stereo with the stand-in headset (fightCv/20261228-181409).
- **The route** does for them what VolatilePack does for the skinned heads: after two equal packs the record moves to the unshared group,
  and an equal pack is left out. 25 000 packs in 5 s of the fight, 500 to 600 are made because the part moved. Sources that are not
  understood (24 packs a frame in every view, **unverified**: the HUD) get the engine's pack.
- **Comparing everything eats most of the gain.** The first form compared all sources, 11 KB a part: PrepareGeometryForRendering
  1.60 -> 1.54 ms early in the fight; late 2.01 and 2.80 -> 1.64 and 1.86, too far apart to tell (two runs a side).
  The form that is in compares the arrays' addresses and counts, takes no mark but the positions' for an answer, and compares the
  positions' bytes: about one part in a hundred has its positions written without a mark, so these have to be looked at. That the other
  arrays never change without a mark is **measured**, not read: the short question agreed with the full comparison in 225 648 packs of a
  fight and 45 751 of the cities, 0 wrong (fightCp/20261228-181910-slot2, city2p/20261228-181910-slot1).

**Measured**, `GeometryPackSkip` 0 / 1, three runs a side in turn, alone in the harness, stopwatches on two functions, ms a frame:

| | off | on | off, the runs | on, the runs |
|---|---:|---:|---|---|
| PrepareGeometryForRendering, fight early | 1.71 | 1.10 | 1.54 1.86 1.74 | 1.18 1.08 1.03 |
| the same, late | 1.89 | 1.31 | 2.05 1.98 1.65 | 1.23 1.30 1.40 |
| the same, nobody fighting | 0.67 | 0.66 | 0.66 0.64 0.71 | 0.65 0.66 0.67 |
| the whole frame, early | 21.00 | 20.70 | 20.72 21.27 21.02 | 20.39 20.57 21.15 |
| the whole frame, late | 17.52 | 17.72 | 18.04 16.56 17.97 | 18.01 17.62 17.53 |

So the function is 0.6 ms a fight's frame shorter; **the whole frame does not show it**, the fights differ by more than that from run to run.
Runs: fightCp/20261228-182142, -182825, -183040 (on), -182357, -182611, -183254 (off), DLL f7d9133449ea. None with a crash.

### A part earns its buffers, as a head does (2026-12-31)

Class A. What [made E3 slow near people](other-plugins-code-patches.md#why-reloaded-e3-was-slow-near-people-the-managed-head-buffers-2026-12-28)
held for these parts too: a part got buffers of its own after two equal packs and kept them, whatever it cost. Reloaded E3
draws a part in turn with two declarations, and every change was packed into a managed buffer.

- **The rule** is the heads' (`src/engine/render/VolatilePackCredit.h`): a part starts in the ring, packed by the engine; 64
  packs that repeat move it out; a pack that must run costs sixteen of them, and at nothing it goes back to the dynamic
  group. In the ring the short question is enough to count a repeat. A part that changes at every pack is back in the ring
  before it rests (four packs, against eight).
- **Going back is safe.** A record in the ring must stay volatile, or the engine would draw what others wrote there since.
  **Read.** The only code that turns a face's geometry static, BSFaceGenManager::PrecacheGeometry 0x00551140, asks the byte
  0x00B39D80 first, which is zero at the start (behind .data's initialised part) and named nowhere else in the EXE. The other
  calls of SetConsistency in tes4decomp set a new geometry's or make it volatile. **Derived.** Volatile stays volatile.
- **Measured**, the summary line's new counters, Steam Deck, E3 base package, DLL d0c5777a5a942d46 (main 2cb2bb4) before and
  3b1d398c0f32f0e9 after; the first two rows before are a build of 5bd26d1 with the heads' fix and a counter:

| Whole run | Packs into managed buffers, before | after | Left out, before | after |
|---|---:|---:|---:|---:|
| Vilverin's fire, E3 as it comes | 20,229 | 1,060 | 94.7 % | 87.4 % |
| the same, `UseVanillaShaders = 1`, `VolumetricLight = 1` | 17,591 and 28,896 | 797 | 95.1 and 95.8 % | 89.1 % |
| Bruma's chapel, E3 as it comes, two runs | 1,952 and 1,912 (changed and moved) | 1,612 and 1,540 | 99.6 % | 98.5 and 97.9 % |

  Before, 10,942 (E3 as it comes) and 15,476 (the run of 28,896) had another declaration, 2,803 and 5,700 other bytes,
  6,336 and 7,552 were resting. An earlier version of this note gave 23,123 for the second row: read before that run had
  ended. The packs that are neither left out nor managed go to the ring. No stretching in the 26 orbit pictures of either run.
- **Measured**, the fight of the section above without E3, two runs a side in turn, `--exclusive`, a frame:

| | before | after | before, the runs | after, the runs |
|---|---:|---:|---|---|
| managed packs, early / late | 7.3 / 3.7 | 0.5 / 0.3 | 8.4 6.3 / 3.3 4.2 | 0.5 0.5 / 0.3 0.2 |
| PrepareGeometryForRendering, early, ms | 1.38 | 1.44 | 1.40 1.36 | 1.42 1.46 |
| the same, late | 1.03 | 1.14 | 1.01 1.05 | 1.28 1.00 |
| the whole frame, early | 20.67 | 20.03 | 20.88 20.45 | 20.48 19.57 |
| the whole frame, late | 16.45 | 16.45 | 16.58 16.31 | 16.90 15.99 |
| nobody fighting | 12.20 | 12.18 | 12.11 12.28 | 12.06 12.30 |

  The chapel with E3, `--exclusive`, two runs before (fad5569aa0d16559, the same code without the smaller water) and after:
  empty 9.57, 9.50 / 9.41, 9.47 ms; three people 12.08, 12.10 / 12.11, 12.06; twelve 19.20, 18.02 / 17.64, 18.95.
  About 16 packs a frame go to the ring early in the fight that were left out or managed before. On the Deck that costs up to
  0.1 ms of PrepareGeometryForRendering, within the runs' spread; the whole frame shows nothing.
- **Unverified.** What a managed pack costs on Windows, so the gain there, and the price of sixteen; the Deck shows neither.
- **Measured**, the check (`GeometryPackSkip=2`) in the same fight: 347,074 streams with the same sources, 0 differ; the short
  question 0 wrong in as many. The check packs in the ring only; the way out and back is in the test's model
  (`GeometryPackLogicTest`) and in the pictures: a face up close in Chorrol, 60 parts back in the ring in that run.

`GeometryPackSkip=0` still turns the route off.

**A dead end before it:** taking back the mark after a face update that changed nothing (0x0055D1B0 resets each part to its base and sets
bit 0). It saves no pack, because volatile data is packed whatever the mark says.
