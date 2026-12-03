# Culling walk and the per-draw shader setup

Status: knowledge, written 2026-10-30 from the draw-setup slice (instruction-level
mappings held by three skeptics each: `re/functions/0x0070DFB0.md`,
`0x007D2EA0.md`, `0x007C9230.md`; the plane test itself is
`0x0047DA70.md`, knowledge/bone-palettes.md). Nothing of it is built in OBNG
yet; the plane test is being rebuilt.

Marks: **read** = read in Oblivion.exe 1.2.0.416 at instruction level,
**measured** = seen in the running game, **derived** = follows from those,
**unverified** = not checked.

## The frustum cull: NiCullingProcess::Cull 0x0070DFB0 (read)

Slot 1 of the `NiCullingProcess` vtable 0x00A7E610 (RTTI; OBVR's
GameAddresses.h names the slot the same). Ghidra split it in two
(0x0070DFB0 the entry, 0x0070DFD3 the loop, reached only by the JNZ at
0x0070DFC0): one function, `__thiscall(object)`, `RET 4`, no return value.

- Per visited scene-graph object it tests the object's world bound
  (object+0x20 centre, +0x2C radius) against the process's six frustum
  planes (this+0x2C, 16 bytes each) under the active mask at this+0x8C, in
  plane order 0..5, through 0x0047DA70 (the sphere against the plane).
- Result 2 (wholly outside) culls: the loop stops, the object is not
  visited. Result 1 (wholly inside) clears that plane's bit for the rest of
  this visit. Result 0 (straddling) changes nothing.
- When no plane said 2, or the mask was 0 on entry, the object's vtable
  slot +0x7C is called with the process (`OnVisible`, a proposal): an
  `NiNode` (0x0070AB40) walks its children through 0x007073D0 back into this
  function with the **reduced** mask; an `NiGeometry` (0x007227A0 ->
  0x0070E1A0) appends itself to the array at process+0x08 when that pointer
  is non-null and byte process+0x04 is 0; `NiAVObject` itself does nothing.
- On return the mask is restored to its entry value. So the mask is the
  hierarchical plane coherence of the walk: a child is tested only against
  the planes its parent's bound straddled (derived).
- The planes and the mask come from 0x0070E040 (copies the frustum, builds
  the planes through 0x00717A40, sets the mask to 0x3F). `TESWaterCullingProcess`
  (vtable 0x00A3F380) overrides slot 1 with 0x0049CBF0: an extra-data scan,
  one plane at its +0x90, then this function.
- Cost shape (derived): at most six plane tests and one virtual call per
  visit; fewer tests deeper in the tree when parents lie inside planes.
  BSFadeNode's +0x7C override 0x004A0920 (distance fade) is unread and
  decides what most game objects do once visible.
- One read of it (2026-12-03): every fade node on every cull walk looks up
  its "MAL" extra data (0x00A3FA90) through NiObjectNET::GetExtraData
  0x006FF9C0, called at 0x004A0B65 (`E8 56 EE 25 00`, `mov ecx,esi` before
  it); the result multiplies the fade. The lookup takes the global critical
  section 0x00B3F600 (owner thread id +0x78, count +0x7C) through the
  imports EnterCriticalSection [0x00A2806C], GetCurrentThreadId
  [0x00A2808C] and LeaveCriticalSection [0x00A28074], then binary-searches
  the object's entries (array +0x10, 16-bit count +0x14, an entry's name at
  +0x08; signed 16-bit bounds, the names compared as unsigned bytes).
  Measured in Nadi's Windows harbour capture of 2026-12-03: the system
  libraries' time under GetExtraData 0.056 ms a frame - for all its
  callers (SetupShaderPrograms 0x0077A1F0 and ApplyConstants 0x009A8E30
  look a name up for every draw), not for this call site alone. `[Route]
  FadeNodeExtraData` (class B: the same search without the lock; `=1`
  compares it with the original on every call and counts the calls during
  which another thread held the lock) - tests/ExtraDataFindOracleTest.cpp
  checks it against the real 0x006FF9C0 on 40 000 lookups.
- Measured in the game (2026-12-03, docs/decomp-audit-2026-12-03.md block
  4): OnVisible runs about 390 times a frame in Anvil's harbour, 0.71 -
  0.79 us a call with its subtree's culling inside (about 0.29 ms a frame);
  346 of those calls look up "MAL", and in the harbour and five interiors
  no fade node had it (2.7 million lookups, all not found, 0 mismatches,
  the lock never held by another thread meanwhile). Without the lock
  OnVisible was not measurably faster on Linux (the two runs of one build
  differ by more), so the route stays off.

## The shadow light's range test: ShadowSceneLight::IsInRange 0x007D2EA0 (read)

`__thiscall(object, sourceLight)`, `RET 8`, bool in AL. Null light: false.
A light whose RTTI is `NiRTTI_NiDirectionalLight` (0x00B3FCFC): true. Otherwise
the object's bound, copied to the stack, goes one of two ways by this+0x14C:

- **+0x14C != 0, the plane path**: the six planes at this+0x150 under the mask
  at this+0x1B0, same layout as the culling process's; a 2 makes the result
  false **but the loop goes on**, a 1 clears the bit, a 0 does nothing.
- **+0x14C == 0, the distance path**: `light+0xF8 > sqrt(|light.pos(+0x88) -
  centre|^2) - radius`, every step rounded to single, false on equality and
  NaN; the mask is untouched. The square root is the CRT's 0x00982C30.

The constructor sets +0x14C = 0 and the mask to 0x3F (read), so a new light
takes the distance path. The recursive walk 0x007D59E0 saves the mask before
the call and writes it back on every exit; the per-geometry caller
0x007C6100 does **not** restore it. Derived: if any light reached through
0x007C6100 ever has +0x14C != 0, its cleared bits persist across geometries
and later objects are tested against fewer planes - an engine defect, or a
reset that sits in an unread writer (0x00717A40 called with the planes'
address at 0x007D4D11 is the candidate). **Finding for OBVR's shadow work,
unverified in the game.** What +0x14C points to and who sets it non-zero is
unread.

The 3.8 % "culling" share OBVR's sampler attributed to this caller is a
measurement without a per-caller split (unverified which of 0x0070DFB0 and
0x007D2EA0 carries it); a counter on 0x0047DA70 split by the return addresses
0x007C61C7 and 0x007D5A10 (and 0x0070DFFC) would settle it. A batched
rebuild of either loop must keep its own handling of result 2: early exit in
the culling process, continue in the range test.

## The per-draw shader setup: ShadowLightShader::SetupTransformations 0x007C9230 (read)

Vtable slot 13 (+0x34) of `ShadowLightShader`, `ParallaxShader`, `SkinShader` and
`SpeedTreeBranchShader` (COLs, read); `HairShader`'s own slot 13 (0x0080B7A0)
calls it last. `__thiscall` with **eight** stack arguments (`RET 0x20`; the
decompiler shows seven), of which only 2 (the skin instance record), 3 (the
partition), 5 (the property state) and 7 (the world NiTransform) are read;
returns 0 always. The method name is a proposal (Gamebryo's NiShader slot
with that signature is recalled, not read).

Per drawn geometry, in order:

1. Skin gate: when the shader property (`[arg5+0x18]`) has bit 1 of its +0x1C
   flags, a missing partition ends the call; otherwise
   **BuildBonePalette** runs on the object at `[0x00B43104]` with
   `(skin = arg2, world = arg7, rowTranslation = 0, mode = 3,
   separateSkinToWorld = 1)` unless this+0x34 is set, then
   `[[this+0x18]]+0x30(partition.+0x24)`.
2. Model transform `0x00765480(world, 0)` on this+0x14 (packs the transform
   into renderer+0x940; pseudocode).
3. Three early-out pass kinds (render mode `[0x00B42EAC]` 5 with g = 0; pass
   id `[0x00B42E90]` 6..9) write only the vec4 at 0x00B44FD8 and return.
4. The inverse world `Minv`: D3DXMatrixInverse of the skin's +0x28 matrix with
   the offset vector 0x00B3F92C added (skinned), or the NiTransform inverse
   0x00718A80 of `world` rebuilt as a 4x4 (not skinned).
5. Two object-space light directions into 0x00B454D8 (descriptor 0x00B45030).
6. **UpdateLightPositionConstants(&Minv, world.scale, passId, skin)** - on
   every draw that reaches here. The seed's "scale +0x0C of a transform
   record" was wrong: it is the NiTransform's scale at +0x30.
7. The point constant 0x00B44F08 (and 0x00B44F18 in passes 0x180..0x187), the
   shadow projection 0x00B45498, the packed world 0x00B45560, the transposed
   skin matrix 0x00B44F98 - each behind its descriptor byte +0x08.
8. Passes 0x177..0x17A: six `SetClipPlane` calls (device slot +0xDC) with
   planes computed once per shadow light and cached at light+0x1B4/+0x214.

What is per draw and what is not (derived): the skin, the partition count,
the property, the world transform and `this` (+0x14, +0x18, +0x34) change per
draw; pass id, render mode, g (0x00B44EE4), the offset vector, the light
tables, P (0x00B46658) and the shadow light are globals or per light whose
writers are unread, so "constant per frame" is **unverified** for each. A
per-draw cache of Minv, the directions, the point constant and 0x007C9140's
output pays off only when the same object is drawn again in another pass
with unchanged globals; it never repeats across objects. The palette call is
already gated by its own stamp. The lever this leaves: the call count of
slot 13 per frame (who calls it per geometry is not in the export) and the
cost split inside 0x007C9140 (three D3DX transforms) - neither measured.

## The world into a texture: RenderScene's argument (read 2026-11-28, OBVR docs/mirror-spec.md)

Read in the rea-all pseudocode (`0x40c830.c`, `0x40d160.c`, `0x411b70.c`); the instructions not
checked. For OBVR's mirror study (a second world render from another camera into a texture).

- **Read:** RenderScene 0x0040C830 has three callers: 0x0040D4D0 (the frame, argument 0),
  0x0040D160 (argument `DAT_00B333E8`, a texture of kind 5 made by 0x007C23C0(renderer, 5)) and
  0x00411B70 (the save game's screenshot; the argument is lost in the decompile).
- **Read:** 0x0040D160 sets the main camera's port ([0x00B333CC]+0xDC, +0x110..+0x11C) to
  0, w-ratio, h-ratio, 0 when the texture is smaller than the current target (its width and height
  through vtable +0x4C/+0x50 against the target's), calls RenderScene(texture), and puts the port
  back to 0, 1, 1, 0. That is the engine's own recipe for the world in a smaller texture.
- **Read:** inside RenderScene the argument changes only the target and the end: with image space
  (byte 0x00B42F3E) the world goes into a frame-sized texture of kind 4 and 0x007B48E0(renderer,
  frameTexture, argument) writes the argument; without it and with `1 < DAT_00B34FC0`, the world is
  drawn into the current target and copied into the argument's surface through device vtable +0x88
  (IDirect3DDevice9::StretchRect, slot 34 - derived from the interface's order); without it and one
  sample, 0x007D7280(7, ...) sets a target (not read further).
- **Derived:** on the multisampled route without image space a texture render overwrites the back
  buffer first. Everything else in the pass runs as for the frame: the water pre-pass 0x0049E880,
  the actor shadow maps 0x004073D0, the first-person pass. A second camera's render costs a whole
  world pass unless those are shared.
- **Modern engine:** a render graph with a view per camera (eyes, mirrors, portals), shadow maps and
  culling shared or done per view by choice, and the target a parameter of the view.

### The routes read further (2026-11-28, OBVR's mirror stage 2, docs/mirror-spec.md 12.2)

Read in the rea-all pseudocode of the callees and in `re/functions/0x0040C830.md` (B8, B9, B17,
B18, B43-B48); the callees' instructions not checked.

- **Read:** `0x007D7280(flags, group)` begins an offscreen frame when none is open (renderer
  +0x200 and +0x204 both 0: vtable +0x130, then +0x204 := 1) and sets the group through
  `0x007D70A0` -> `0x007D6A80(group, flags)` (a null group is the renderer's default, vtable +0x7C);
  `0x007D71C0(flags, 0)` is the same for the default group and the onscreen frame (+0x200 := 1).
  `0x007D72D0` pops the group stack (`0x007D7150`) and ends an offscreen frame (+0x204 == 1 and
  +0x200 == 0: vtable +0x134, then +0x204 := 0). `0x007D6FE0` (thiscall on a rendered texture)
  returns its group, `[this+8]`, or one indexed through its +0x20 object when that carries the RTTI
  at 0x00BAA880.
- **Read:** RenderScene calls them with flags 7 for the main scene and 0 for the first-person pass
  (no clear), and the first-person pass clears through renderer vtable +0x13C(0, 4) at 0x0040CE14
  when +0x200 or +0x204 is 1 and the byte +0x20C is 1. That 7 is colour, depth and stencil and 4
  the depth is Gamebryo's ClearFlags as recalled (**unverified** against a header).
- **Read:** the image-space plain copy `0x00803E40` begins its output group (`0x007D71C0(1, 0)` for
  a null target, else `0x007D7280(1, target)`) only while +0x200 and +0x204 are both 0; otherwise it
  draws into whatever is bound. OBVR's game/SceneFrame.h read the same gate at 0x008040AA.
- **The four routes of a texture argument (read):** image space on with 2 or more samples - the
  world into the back buffer (the multisampled branch 0x0040CA36), the whole back buffer copied
  into a frame-sized kind-4 texture (0x0040CF5D), image space from it into the argument; image
  space on with one sample - the world into the kind-4 texture, image space into the argument;
  off with 2 or more - the back buffer, then StretchRect into the argument (0x0040D043); off with
  one - the argument's own group, nothing after. **Correction** to the derived line above: the
  image-space route also overwrites the back buffer when antialiasing is on, and image space maps
  the whole frame into the argument, so a texture smaller than the frame needs the world drawn over
  the whole frame (or a port cut and a crop, which this route does not do).
- **Measured (OBVR.log, Nadi's Windows session 2026-11-28 08:27):** that machine runs the first
  route (back buffer 8072x3376, 2 samples; the scene's target set from 0x0040CA48, image space from
  0x0040CF73).
- **What OBVR built from it (derived):** a second world render from another camera on the frame's
  own route (argument 0) with the main camera's port cut to a corner, copied out with StretchRect
  after the eyes' pictures were taken - the back buffer is drawn over on every route with
  antialiasing, so the extra render waits for the eye copies. Not run yet.
- **Modern engine:** the view's target and its size are the view's own; nothing renders into the
  swap chain's image but the final composite.

## The scene pass as a boundary (read 2026-10-30, scene-pass slice, six mappings held)

From the world render down to the draw, the chain is (every hop read at
instruction level except where marked):

1. **OSGlobals::RenderScene 0x0040C830** (`__thiscall(BSRenderedTexture*)`,
   RET 4): guard byte 0x00B33395, a water pre-pass for interior cells with
   water, the actor shadow maps 0x004073D0 (unconditional, before the
   scene), the first-person node hidden, the follower roots updated, the
   render target chosen (texture manager with a scaled port when byte
   0x00B42F3E is set), then **the main scene through
   `0x0070C0B0(camera, sceneGraph, cullingProcess = [sceneGraph+0xE4], 0)`**,
   a gated first-person pass with a swapped accumulator, the device copy,
   image space 0x007B48E0, port reset, release. It issues no draw itself.
2. **NiDrawScene 0x0070C0B0** (read 2026-10-30, draw-hop slice):
   `__cdecl(camera, scene, cullingProcess, visibleArray)`. SetCameraData
   0x00701970 hands the camera's rotation, translation, frustum and
   viewport to the renderer's slot 80 (the view/projection builder,
   unread); then `process->Process(camera, scene, array)` (slot 2,
   0x0070E0A0) runs the culling walk (NiCullingProcess::Cull per object,
   above). With an array (never on the world pass: all nine call sites
   pass 0 and OBVR measured process+0x08 null there) NiDrawVisibleArray
   0x0070C000 draws it between the accumulator's +0x4C and +0x50; **on the
   world pass each geometry that reaches 0x0070E1A0 is registered with the
   accumulator [renderer+0x08] (+0x58) or rendered at once through its own
   slot 33** (+0x84, the renderer as argument -> Do_RenderShape below). Where
   the accumulator's finish (+0x50) drains its registered geometries into
   slot 33 is the one hop still unread (BSShaderAccumulator per OBVR's
   wording).
3. Per geometry, through NiDX9Renderer vtable slots 88/89:
   **Do_RenderShape 0x007693E0** - early out on renderer byte +0x6F0 or a
   zero vertex count, the world bound and transform copied to the stack,
   0x00768890 decides "by skin partitions", 0x00778DB0 builds missing
   renderer data (per partition at +0x28, or data+0x38), then
4. **DrawSkinnedPrimitive 0x00767520** (skinned) or 0x007672F0 (whole
   geometry): shader = geometry+0xBC (NiD3DShaderInterface) or the default
   at renderer+0xA94; slots 10/11 open the pipeline; **per pass (slots
   18..19) and per partition: slot 13 SetupTransformations 0x007C9230 (the
   per-draw constants and the bone palette), slot 15 (the buffer record;
   null aborts), slot 14 SetupShaderPrograms 0x0077A1F0, the
   [[renderer+0x8AC]+0xFF0] slot-1 call, one DrawIndexedPrimitive per strip
   or array, slot 16**; slot 17 closes, then [renderer+0x8AC] slot +0xFC(0).
   Slot 15 is **PrepareGeometryForRendering 0x0077A310** (read 2026-10-30):
   it decides whether to pack, calls PackSkinnedGeometryBuffer (record =
   [partition+0x28]) or the whole-geometry pack 0x00767B40, then binds the
   record on the device (SetStreamSource per stream, SetIndices) and
   returns it - so the pack sits inside the draw, per partition and pass.
5. **SetupShaderPrograms 0x0077A1F0** is slot 14 of NiD3DShader, inherited by
   30 shader classes - **not the "render walk" OBVR's sampler table named**
   (correction to knowledge/skinned-vertex-streams.md): it resets the
   `__NDL_SCMData` extra data (through NiObjectNET::GetExtraData 0x006FF9C0,
   whose critical section is the "lock" of that table), forwards the
   arguments and the pass index to the pass object's slot 1 (binds the
   programs - pseudocode) and applies the constant maps through their slot
   16 (the constant uploads - unverified). Its 49 % on-stack share is the
   inclusive time of those virtual calls, i.e. of program binding and
   constant upload per partition.
6. Packing, on the shader side: shader slot +0x3C (0x0077A310, 32 vtables)
   calls **PackSkinnedGeometryBuffer 0x00763130** with the record loaded
   from partition+0x28; when the dirty mask has a bit other than 0x10 it
   re-packs every vertex stream through the declaration's slot +0x6C
   (0x0076FE20, NiDX9ShaderDeclaration), which calls **PackEntry 0x0076F590**
   once per declaration entry (`__stdcall`, seven arguments): destType
   picks the routine row and element size (tables [0x00B42700]+4 and
   0x00B42708), the selector picks the source array and format column,
   the 0x28-byte descriptor is built on the stack and the routine
   (CopyVertexStreamElements 0x0076E610 for the same-format case) is
   called once. **PackEntry never passes a null source** (read): the
   zero-fill path of 0x0076E610 is unreachable from here, so OBVR's
   zero-fill size difference cannot matter on this path. Static geometry
   (consistency 0x4000) with all buffers present returns at once; volatile
   (0x8000) or forced repacks everything. **PackStream 0x0076FE20** (slot
   +0x6C, read 2026-10-30) packs one stream per call: validates or
   reallocates the chip (a volatile geometry always reallocates, dirty =
   0xFFF after it), **locks once** (0x00776C90, the staging block), runs
   PackEntry per declaration entry the dirty mask lets through by selector
   group, **unlocks once** (0x00776D80: memcpy staging -> mapped, D3D
   Unlock). So the 135 unlocks a pass are one per packed stream, and a
   volatile body repacks every stream every pass by construction - the
   structural reason OBVR's StreamReuse gained nothing. Which consistency
   nibble the skinned bodies carry per frame (0x8000, or mutable with dirty
   bits) is still the one runtime fact to log; it decides whether a
   replacement may keep packed streams across passes at all.

What the boundary's output is (derived from 4 and 6): per visible skinned
geometry, per pass, per partition one constant setup, one program bind,
one stream pack when dirty, one indexed draw. A replacement of the pass
can be checked at exactly these points: the constants written
(0x00B44FD8 and its siblings), the packed bytes, the draw-call sequence.

## Measured in the game (2026-10-30, OBNG.dll's call counters, Linux, 75 Hz, OBVR dual pass)

Run `artifacts/shadow/obng-scene-pass/20261030-101556` (prison empty for
30 s, then eighteen Walkers standing round the player for 45 s; counts per
10-second summary, frames from OBVR's "frames shown since the last mark":
75 a second empty, 70 with the Walkers; every number is calls per frame,
both eyes and the shadow passes together):

| function | empty prison | 18 Walkers | from where |
|---|---:|---:|---|
| shader slot 13 `SetupTransformations` 0x007C9230 | ~670 | ~2 500 | 0x007673C6 (in the skinned draw 0x00767520) and 0x007676A1 |
| `NiCullingProcess::Cull` 0x0070DFB0 | ~1 080 | ~2 800 | 0x0070AB73 (the NiNode child walk) 99.7 %, 0x0070E145 the rest |
| `ShadowSceneLight::IsInRange` 0x007D2EA0 | ~400 | ~7 400 | 0x007D5A10 (the recursive walk) and 0x007C61C7 (per geometry) about half each |
| `NiBound::WhichSide` 0x0047DA70 | ~2 840 | ~20 900 | **0x007D2F2B, IsInRange's plane path, 70 %**; the frustum culler 0x0070DFFE 28 %; 0x0047F889 and 0x007D647F the rest |

Read off that (measured, derived where said):

- **IsInRange's plane path runs - from the shadow-map walk, not from the
  per-geometry caller** (corrected 2026-10-30 by the range-callers
  skeptics against the same log): 0x007D2F2B is its WhichSide call site,
  so lights with `+0x14C != 0` exist; but in the windows where every
  IsInRange call came from 0x007C61C7 (the empty prison, ~277 000 calls a
  window) there were **zero** plane-path tests, and with the Walkers the
  plane-path count never exceeds six times the 0x007D5A10 count
  (10 202 994 against 2 412 800 x 6). So the data fits every plane test
  coming through 0x007D59E0 (the walk, which saves and restores the mask)
  and the per-geometry caller 0x007C6100 taking the distance path
  (`+0x14C == 0`). **Settled by the counter (measured 2026-10-30 14:50,
  `artifacts/shadow/obng-scene-pass/20261030-145038`, IsInRange split by
  `[this+0x14C]` and return site): the plane path's 1.8-1.95 million calls
  per 10 s come entirely from the walk 0x007D5A10; the per-geometry caller
  0x007C61C7 makes 2.8-3.0 million calls per 10 s, every one on the
  distance path.** The unrestored mask under 0x007C6100 is dead in this
  scene; whether any scene gives a relit geometry's light planes is not
  shown. Derived: with eighteen bodies the shadow
  lights' range test still costs more plane tests than the frustum cull
  itself - in the shadow-map pass.
- The per-frame counts scale with the bodies: slot 13 and IsInRange about
  four and eighteen times the empty prison, WhichSide seven times. The
  3.8 % "culling" of OBVR's sampler is therefore mostly 0x007D2EA0's loop,
  as the sampler said, not the frustum walk.
- Slot 13 is called about twice per OBVR's draw count (1186 a pass): the
  shadow passes draw the casters again (derived from the counts and the
  mapping; a split by pass id would settle it).
- `CopyVertexStreamElements` could not be counted: OblivionFrameFixes'
  `FastStreamCopy=1` holds that entry (and `PreciseFrameClock=1` holds
  TimeInfo::Update's) on the Linux install, independent of OBVR's own
  switches; a count needs that plugin's switch off for the run.

## The two callers of the range test (read 2026-10-30, range-callers slice, both held)

- **ShadowSceneNode::RelightGeometry 0x007C6100** (`__cdecl(geometry P,
  ShadowSceneNode* node or null)`, plain RET, AL): finds the node from P's
  type-4 property when none is given, detaches P from its lights
  (0x007C5750; a 0 ends the call), then walks the node's light list
  (+0xE4/+0xE8) and for every light with data calls
  `light->IsInRange(P, sourceLight)` with a temporary NiPointer copy of
  light+0x100, releases it, and `light->AddGeometry(P)` (0x007D5790) when in
  range. ~4 000 IsInRange calls a frame with the Walkers (lower bound on
  lights x relit geometries). It never saves or restores the mask - which
  only matters if one of these lights ever has `+0x14C != 0` (see above).
- **ShadowSceneLight::CollectGeometryInRange 0x007D59E0** (`__thiscall(light;
  object)`, RET 4, AL = 1 unless the gate [0x00B42F48] is 0): the recursive
  walk the per-light shadow draw 0x007D6900 starts at the scene root (and
  at the caster with self-shadowing): saves +0x1B0, tests IsInRange(object,
  light+0x100), skips the subtree when out of range; an in-range node
  recurses - an exact NiSwitchNode (RTTI 0x00B3FD70) only into its active
  child (0x007C59E0, 0x0049FFC0), any other node into every non-null child
  with radius +0x2C != 0.0 and flags bit 0 clear - and an in-range geometry
  goes to AddGeometry 0x007D5790; the mask is written back on every exit.
  So the children start with the parent's narrowed mask and the narrowing
  is undone per subtree: a hierarchical plane cull per light over the
  scene, ~2.0-2.4 M visits per 10 s with the Walkers. **This walk is where
  the plane tests are, and it is the unit of the batched rebuild**: one
  light, one scene walk, six planes - the same shape as
  NiCullingProcess::Cull, so one batched plane test serves both.

## Open

- Which render-loop function calls slot 13 per geometry, and how often per
  pass (the count is the lever).
- What 0x00B42E90 (pass ids 6..9, 0x77, 0x85, 0x177..0x17A, 0x180..0x187) and
  0x00B42EAC (mode 5) enumerate, and who writes them.
- The table at 0x00B465A8: a w per slot (0x007C9140) or direction vectors
  (0x007C9230, entries 0 and 1) - one layout, two readers; its writer decides.
- Whether `[0x00B43104]`, the shader's this+0x14 and OBVR's renderer
  0x00B3F928 are one object.
- +0x14C of a ShadowSceneLight and the unrestored mask under 0x007C6100.

## Where a scene pass goes on the fixed Walkers scene (measured 2026-10-30)

OBVR's render sampler (`../OBVR/tools/perf-functions.py <run>/OBVR-samples.csv
<run> settled watched --in-pass only`) over OBNG's fixed-scene run
`artifacts/shadow/obng-walkers-original/20261030-151727` (ImperialDungeon01,
eighteen Walkers standing, dual pass, scene_pass mean 2.68 ms of a 13.3 ms
vsync-held frame; 21 666 in-pass samples in the sixty seconds watched).
Exclusive, by module and function: engine code 51.7 %, spread - no single
function above 2.4 % (NiBound::WhichSide 0x0047DA70 2.4 %, 72 % of it from
IsInRange 0x007D2EA0 and 27 % from Cull 0x0070DFD3; 0x0077B140 2.4 %;
0x007732B0 1.9 %; 0x0076F3B0 1.8 %; the bone compose 0x0053D7A0 1.5 %);
D3D9.DLL 16.7 % (30 % of it called from the light-constant upload 0x007C9140,
16 % from the inverse 0x00718A80, 12 % from the palette builder 0x007655F0);
OBVR.dll 11.2 % (42 % under 0x007655F0, 30 % under 0x007C9140: OBVR's own
detours there); Oblivion Frame Fixes' fast copy 6.8 %; the CRT memcpy 4.4 %
(91 % from the unlock 0x00776D80); d3dx9 2.6 %. Inclusive (on the stack):
Do_RenderShape 0x007693E0 44 %, DrawSkinnedPrimitive 0x00767520 36 %,
0x0077A1F0 31 % (SetupShaderPrograms plus the packing: the function table
has no start between 0x0077A1F0 and 0x0077A4A0), 0x009A56D0 27 %,
0x007A9820 26 %, 0x007830C0 23 %, 0x00717690 23 %, 0x007AC9A0 21 %,
PackStream 0x0076FE20 13 %, PackSkinnedGeometryBuffer 0x00763130 12 %, the
range walk 0x007D59E0 3.1 %. Over the whole frame 52 % of the render
thread's samples are in vrclient.dll (the pose wait).

The unnamed frames were mapped on 2026-10-30 (slice pass-drivers,
re/functions/0x009A56D0.md, 0x007A9820.md, 0x007830C0.md, 0x007AC9A0.md,
0x007AD270.md, 0x00773330.md; names are proposals that held their refutation
rounds). The chain of the pass, as read there:

1. ShadowSceneNode's render 0x007C78D0 calls the shader accumulator's begin
   (+0x4C), then the cull walk 0x0070AB40, which registers every visible
   geometry through **BSShaderAccumulator::RegisterGeometry 0x007AD270**
   (slot +0x58): classification by shader id and property type, relight
   against the shadow scene node, the property's pass list filed into one
   list per pass id at accumulator+0x104+0x14*pass (opaque) or the blended
   lists; an 0x18-byte FormHeap allocation per multi-pass geometry with a
   morpher controller.
2. The accumulator's finish (+0x50) is **0x007AE070**, unmapped and missing
   from the sampler's function table (its frames are filed under
   0x007AD270: 3806 of the 4419 samples); it draws the lists pass by pass
   through **RenderPassList 0x007AC9A0** (begin the shader state, per item
   **DrawRenderPass 0x007A9820**: pass id to 0x00B42E90, light constants,
   the geometry's slot 33 -> Do_RenderShape 0x007693E0 -> DrawSkinnedPrimitive
   0x00767520; end the state, retire the list).
3. Per partition under the draw: slot 13 SetupTransformations 0x007C9230 (with
   the light-constant upload 0x007C9140), slot 15 PrepareGeometryForRendering
   0x0077A310 (the packing), slot 14 SetupShaderPrograms 0x0077A1F0, whose
   constant-map apply loop 0x009A8E30 calls **NiD3DSCM_Vertex::SetDefinedConstant
   0x009A56D0** per "defined" entry (world / view / projection products,
   inverses and transposes through D3DX, the bone matrices through
   0x00783180 as **one SetVertexShaderConstantF per bone**, texture
   transforms, material colours) and **NiD3DVertexShader::SetVertexShaderConstant
   0x007830C0** per entry (one device call each, no compare, no cache; OBVR's
   SetVsConstantF hook sits below it).
4. **TextureStageGroup::ApplySamplerStates 0x00773330** is five cached
   sampler-state calls per stage and no stream work; its 15.9 % is a stale
   return word (every one of its 4748 samples carries 0x00773369 with the
   eip in memcpy or the copier), real share 1.5 to 3.5 %.

What the maps say about the cost (measured in the same run): the engine's own
instructions are 1.1 % per frame everywhere the maps looked, the D3DX matrix
math about 0.7 %; the inclusive numbers are device calls (one per constant
entry, one per bone, the draws) and the packing's memcpy. And the sampler's
inclusive table over-reports through stale return words (0x009A56D0's 27.2 %
is an upper bound, 3481 of its 5870 samples have no caller word above it), so
the next subsystem is chosen from a direct measurement of the candidate steps
(call counts plus a timer on 0x009A8E30, 0x00783180, 0x007830C0, 0x007AE070),
not from this table.

### The steps timed in the game (measured 2026-10-30 19:01)

OBNG.dll's pass-steps probe ([Probe] PassSteps=1, Probes.cpp: one RDTSC pair
per call, inclusive and nested, calibrated against the performance counter
per 10 s summary window) on the fixed Walkers scene, nothing routed or
shadowed (`artifacts/shadow/obng-walkers-steps/20261030-190102`; OBVR's
capture of the same run: 4497 frames in the 60 s watched, 75.0 a second,
frame 13.34 ms, scene_pass 2.85 ms against 2.78 ms in the run without the
probe - the probe's own cost is inside the run-to-run spread). The steady
windows (the 5th to 11th of the run; 750 frames each):

| Step | Calls per frame | ms per frame | us per call | Share of the finish |
|---|---:|---:|---:|---:|
| FinishAccumulating 0x007AE070 (every draw of every pass) | 18.0 | 5.17 | 287 | 100 % |
| NiD3DShaderConstantMap::ApplyConstants 0x009A8E30 (per partition per pass, vertex and pixel maps; re/functions/0x009A8E30.md) | 4 548 | 1.17 | 0.26 | 23 % |
| SetVertexShaderConstantArray 0x00783180 (the per-bone upload loop, inside the above) | 1 623 | 0.52 | 0.32 | 10 % |
| SetVertexShaderConstant 0x007830C0 (one device call per entry, inside the above) | 2 320 | 0.07 | 0.03 | 1.4 % |

What that settles:

- The accumulator's finish holds 5.17 ms of the 13.34 ms frame - about three
  quarters of the frame's CPU work once the 6.3 ms pose wait is taken out -
  over eighteen finishes a frame (two eyes, the actor-shadow and other passes;
  which finish costs what is the next probe's question: return sites and
  time per site).
- The constant maps are 1.17 ms a frame, 23 % of the finish: 4 548 applies a
  frame in this round (4 564 in the second round, the same 1.17 ms). Inside them the per-bone upload loop is 0.52 ms (1 623 partitions
  with bones a frame, 0.32 us each with N device calls per partition) and the
  plain uploads 0.07 ms (2 320 device calls at 30 ns each - D3D9's client-side
  set is cheap; the "uncached constant upload" lever is worth 0.07 ms, not
  the 16.7 % the sampler's module table suggested for D3D9.DLL). The other
  0.58 ms are the apply loop itself and SetDefinedConstant's matrix work
  (D3DX multiply / inverse / transpose per entry, the pass-constant ones
  included) and the pixel-map uploads.
- What is left (about 4.0 ms a frame) sits below DrawRenderPass outside the
  constant maps; the second round below splits it.

### Round two: the draw side split (measured 2026-10-30 19:44)

The same probe with nine steps and the finish summed per return address
(`artifacts/shadow/obng-walkers-steps/20261030-194432`, 4485 frames in the
60 s watched, 74.8 a second, scene_pass 3.04 ms against 2.78 without any
probe: nine detours on about 19 000 timed calls a frame cost about 0.25 ms,
which sits inside the outer sums). Medians of the steady windows (the 3rd to
9th), per frame:

| Step | Calls per frame | ms per frame | us per call |
|---|---:|---:|---:|
| FinishAccumulating 0x007AE070 | 18 | 5.36 | 297 |
| Do_RenderShape 0x007693E0 (every shape draw) | 2 291 | 4.92 | 2.15 |
| DrawSkinnedPrimitive 0x00767520 (the skinned ones) | 1 588 | 3.50 | 2.20 |
| slot 13 SetupTransformations 0x007C9230 | 2 230 | 0.43 | 0.19 |
| slot 15 PrepareGeometryForRendering 0x0077A310 (the packing) | 2 331 | 1.00 | 0.43 |
| slot 14 SetupShaderPrograms 0x0077A1F0 (the constant maps inside) | 2 331 | 1.42 | 0.61 |
| ApplyConstants 0x009A8E30 | 4 564 | 1.17 | 0.26 |
| SetVertexShaderConstantArray 0x00783180 | 1 628 | 0.53 | 0.33 |
| SetVertexShaderConstant 0x007830C0 | 2 328 | 0.07 | 0.03 |

The finish by return site (per frame): 0x007C7D56 in ShadowSceneNode's
render 0x007C78D0, 2 calls, **4.98 ms** - the two eye passes hold 93 % of
the finish, about 2.5 ms each; 0x0070E152 in 0x0070E0A0, 10 calls, 0.38 ms -
the actor-shadow map passes, 38 us each; 0x0040CE6D in RenderScene
0x0040C830 and 0x007D4EA1 in 0x007D46C0, 2 and 4 calls, empty.

Derived from the table (the probe's 0.25 ms inside the outer numbers):

- Per partition the three shader slots take 2.85 ms a frame: the programs
  with the constant maps 1.42, the packing 1.00, the transformations 0.43.
- Do_RenderShape minus the three slots is 2.07 ms: the device draws (about
  2 330 DrawIndexedPrimitive a frame, so under 0.9 us each with the driver),
  the bone palette build (OBVR's detour sits there) and the dispatch.
- The finish minus Do_RenderShape is 0.44 ms: the accumulator's list walk,
  DrawRenderPass's per-light writes, the shader state begin and end.
- The eye pass is the unit that holds everything: 2.5 ms of CPU per eye.
  Single-pass stereo's ceiling on this scene is one of them.

## Outdoors on Windows: the cull walk stays small, the draw side scales with the draws (measured 2026-11-02)

OBVR's render sampler on Nadi's live Windows session (Pimax, 90 Hz, dual pass,
capture `OBVR-performance-1-23`, 142 s in Tamriel cells 0000AC08 and 00005EFB,
no Walkers, 33 183 in-pass samples; against the interior capture `1-22` of the
same evening, 19 502 samples; the sampler's rows now land in the capture's
folder, OBVR 81de7e8). Read with the stale-return caveat above (0x007AE070's
frames file under 0x007AD270):

- Exclusive by module, outdoors: Oblivion.exe 52-54 %, D3D9 (DXVK) 15-18 %,
  OBVR.dll 7-10 %, Oblivion Frame Fixes' copy 4.5 % overall but 11 % in the
  frames with 5 000+ dynamic-stream draws, FoliageAA 2.5 %. The shares are
  the same in frames with few and with many draws (OBVR 0.27 -> 0.51 ms a
  frame, DXVK 0.47 -> 1.06): nothing in the mod stack grows faster than the
  engine's own draw path. (measured)
- On the stack: the cull walk 0x0070AB40 without the accumulator's finish or
  Do_RenderShape under it is 5 % of the pass, indoors and outdoors alike;
  the finish/dispatch side 69-72 %; the rest 23-27 %. Culling the second eye
  again is therefore not the dual pass's cost - drawing it again is. (derived
  from the sampler; the cull walk's own frames may be under-counted by stale
  words like every inclusive number here)
- Per 1 000 dynamic-stream draws a pass the two passes together cost about
  1.5 ms of CPU (fit over 76 heartbeat windows, r 0.76; 1 400 to 10 000 draws
  a pass in this session) and the compositor's app GPU time about 1.8 ms
  (r 0.66). In the heavier Unique-Landscapes sessions of 2026-10-29/30
  (15 000-73 000 draws a pass, no sampler kept) the passes reached 4.7-6 ms
  each and the frame was CPU-bound at 90 Hz. (measured; the draw counter is
  OBVR's dynamic-buffer draw count, not every draw)
- What a modern engine does instead: one culling and one draw list for both
  eyes (multiview / single-pass stereo), instancing for the vegetation that
  makes up those tens of thousands of draws, and a per-draw cost of
  nanoseconds in a command buffer rather than the 2 us per shape measured
  under Do_RenderShape on 2026-10-30. (reference: the engine behaviour notes
  in ../OBVR/docs/vr-modding; source for the 2 us: round two above)

### The two redundancy probes (measured 2026-11-04 08:31)

Run `artifacts/shadow/obng-walkers-probes/20261104-083110` on the fixed
Walkers scene, nothing routed, per frame (medians of the steady windows):

- **Packing** (docs/subsystems/stream-packing.md, "The cross-frame probe,
  run"): 14 volatile packs a frame of 4.15 MB, 71 % byte-identical to the
  previous pack of the same stream; 1 610 static early-outs.
- **Constant uploads** through the program's slots 0x007830C0 and
  0x00783180: 14 046 uploads a frame (2 320 single entries, all of type 2
  "defined"; 1 629 bone palettes with 11 717 bones, 7.2 a palette, 77 % of
  the palettes with one consecutive index run), 0.68 MB; **39 % of the
  uploads (41 % of the bytes) carry what the register already held, every
  one of them within the same pass** - the previous upload to that register
  by another partition of the same pass. So a check of the inputs before
  computing an entry could skip about four in ten of the constant maps'
  1.17 ms, the single call per palette needs a gather for 23 % of them, and
  a per-pass cache of the view and projection ids is not what repeats here
  (those repeat across partitions, which the register check already sees).

## What the frustum cull lets through: the occlusion probe (measured 2026-11-05)

The engine culls against the frustum only (0x0070DFB0 above). How much of
what it then draws lies wholly behind other geometry was measured with
`[Probe] Occlusion` (plugin/src/OcclusionProbe.cpp, the measure's reasoning
in OcclusionProbeLogic.h): one eye pass in 31 is sampled (the finish
0x007AE070 called from 0x007C78D0), and every geometry drawn in it through
Do_RenderShape 0x007693E0, DrawShapeDirect 0x007694F0 or DrawTriStripsDirect
0x00769700 gets four occlusion queries - the screen rectangle of its world
bound (geometry+0x20) at the bound's nearest depth right before the draw
(A), the draw itself (B), the rectangle again on the pass's finished depth
buffer (C) and the same rectangle at depth 0 as a control (D).

Run `artifacts/shadow/obng-occlusion/20261105-091608` (Linux, DXVK, OBVR's
dual pass at 2568x2568 an eye, the save OBVRHarnessMOO with its mods, the
head turned through eight directions for 20 s a place; the places confirmed
by the cell ids and eye positions in OBVR.log). Per sampled eye pass:

| place | draws | bound hidden at the pass's end (of the testable) | of the draw time | draw time | hidden | without a pixel |
|---|---:|---:|---:|---:|---:|---:|
| Market District (coc ICMarketDistrict01) | 589 | 50.4 % | 33.8 % | 1.67 ms | 0.57 ms | 1.09 ms |
| Talos Plaza (coc ICTalosPlazaDistrict01) | 328 | 53.8 % | 33.3 % | 0.79 ms | 0.26 ms | 0.47 ms |
| dungeon (coc ImperialDungeon01) | 510 | 59.5 % | 39.2 % | 1.72 ms | 0.67 ms | 1.33 ms |
| house (coc WeynonPrioryHouse) | 540 | 54.3 % | 38.7 % | 1.52 ms | 0.59 ms | 1.24 ms |
| Gold Road (cow Tamriel -27 -3) | 822 | 58.4 % | 39.4 % | 1.05 ms | 0.41 ms | 0.80 ms |

- **The gates held (measured):** 0 contradictions (a bound hidden at the
  draw whose geometry drew pixels) in 83 905 bounds hidden at the draw, and
  0 failed controls. So the rectangle encloses the geometry as drawn: world
  positions are relative to the origin global 0x00B3F92C, the view at
  renderer+0x980 has a zero translation row in the dual pass (logged: "view
  row 4 -0.000 -0.000 -0.000"), the projection at +0x9C0 is the one the
  draws use. This settles re/functions/0x00762640.md C4 for the eye pass:
  camera-relative rendering, measured.
- **What the number is:** an upper bound for a culler that tests bounding
  spheres - it uses the same frame's finished depth at full resolution. A
  culler working from an earlier frame's coarse depth with margins reaches
  less (how much less: unverified). 17 to 27 % of the draws have a bound
  that reaches the near plane (large objects around the camera) and cannot
  be tested by a bound at all.
- **Between the two columns:** 50 to 73 % of the draws put no pixel down at
  the draw (query B), more than the bounds show hidden. The difference is
  draws whose sphere is visible or untestable while the geometry is not:
  flat or long geometry in a large sphere, objects around the camera. What
  share a tighter bound would recover is unverified.
- **The time columns are from disturbed passes** (a state block applied
  before every testable draw makes the device re-emit its state): the shares
  are the finding, the milliseconds an indication. They cover the three draw
  entries only, not the cull walk or the accumulator's lists for the same
  geometries.
- **Skinned draws** are 24 to 49 % of the draw time and mostly put no pixel
  down (53 to 96 %): 0.21 to 0.71 ms a pass. About 10 to 32 of them a pass
  have a bound around the camera or none (the player's own body, by their
  count and place - unverified by name); on the Gold Road with the head
  level those are nearly all of the 0.25 ms. **For OBVR:** the body's parts
  are drawn while none of them is in view.
- Repeat (run 20261105-085711, the same places without the control query):
  dungeon 60.6 %, house 65.4 %, Gold Road 59.9 % of the testable; the save's
  start cell 000231AD (an interior) 30.8 %. `coc ICMarketDistrict` (the
  worldspace's id, not a cell's) leaves the player where he is.

`tools/occlusion-summary.py <run>` sums the probe's lines per place. The
probe shares entries with PassSteps, DrawEntries, ConstantUploads and the
stereo route and is off beside them; its queries are never released, so it
is a measurement and never on in play.

### Where the draws without a pixel come from (measured 2026-11-05, run 20261105-095111)

The probe classifies every sampled draw by the shader pass id it ran under
([0x00B42E90]), the bound's radius, the geometry's name (+0x08) and its
owner - the player's third-person node ([[0x00B333C4]+0x3C]) or first-person
node (+0x5D0) among its ancestors (+0x1C) - and a draw without a pixel by
why its bound did or did not show it. Third run, the same five places, the
gates clean again (0 contradictions, 0 failed controls). Per sampled eye
pass, the time in the three draw entries:

| place | draw time | without a pixel | bound hidden at the draw | bound seen | bound at the near plane or none | of that the player's body |
|---|---:|---:|---:|---:|---:|---:|
| Market District | 1.86 ms | 0.92 ms | 0.28 ms | 0.30 ms | 0.34 ms | 0.15 ms |
| Talos Plaza | 0.79 ms | 0.42 ms | 0.12 ms | 0.07 ms | 0.23 ms | 0.16 ms |
| dungeon | 1.74 ms | 1.35 ms | 0.60 ms | 0.13 ms | 0.62 ms | 0.54 ms |
| house | 1.45 ms | 1.17 ms | 0.49 ms | 0.11 ms | 0.57 ms | 0.51 ms |
| Gold Road | 0.95 ms | 0.69 ms | 0.30 ms | 0.15 ms | 0.24 ms | 0.18 ms |

- **The player's own body** (owner: the third-person node; no draw was owned
  by the first-person node): 13 draws a pass outdoors and in the cities, 54
  in the two interiors (more passes a geometry under more lights), 95 % and
  more of them without a pixel while the head is level - 0.15 to 0.56 ms an
  eye pass. Most of it is the head: `FaceGenFace` (skinned) alone 0.06 to
  0.37 ms a pass at 45 to 78 us a draw, then `FaceGenEyeLeft/Right`,
  `FaceGenEars`, `FaceGenMouth`, `FaceGenTeethUpper/Lower`, `FaceGenTongue`,
  `FaceGenHair`; the listed FaceGen parts sum to 0.08 to 0.45 ms a pass
  (a lower bound: the probe lists its 16 costliest names a summary). A head
  the first-person view can never show is drawn in every eye pass. Its cost
  per draw fits the volatile pack of the packing probe (36 us a pack,
  docs/subsystems/stream-packing.md) - derived, not shown to be the same
  draws. **For OBVR:** leaving the player's head geometries out of the eye
  passes (not out of the shadow pass) is worth up to about 0.45 ms an eye
  pass indoors; how OBVR hides the head today is not read here.
- **Bound hidden at the draw** (what a sphere test against the depth drawn
  so far finds; the end-of-pass figure above adds the draws covered later):
  0.12 to 0.60 ms a pass.
- **Bound seen** (the sphere is larger than what the geometry covers; a
  tighter bound would be needed): 0.07 to 0.30 ms a pass, largest in the
  Market District.
- NPC heads are the costliest hidden draws of the others (`FaceGenFace`
  0.12 to 0.16 ms a pass in the interiors); distant-tree `Billboard`s on the
  Gold Road are 83 draws a pass, 78 without a pixel, 0.04 ms.
- The Market District's hidden share moved between the runs (50.4 % of the
  testable in the second, 37.6 % in the third; people walk there); the other
  places repeat within three points.
- The times are from disturbed passes (see above); draws with an untestable
  bound, the body's among them, have no state block applied right before
  them and are the least disturbed.

### OBVR's head cull, counter-measured (2026-11-05)

OBVR 6d055dd (DLL e3bf3e61) sets the app-cull bit on the player's two
FaceGen nodes for each world render (`[Body] CullHiddenHead`, default 1).
The same DLL with the key 0 and 1, the probe's scenario in both (runs
`obng-occlusion-headcull-off/20261105-104658` and
`obng-occlusion-headcull/20261105-103457`), per sampled eye pass:

| place | the player's draws, off / on | their time, off / on | all draw entries, off / on |
|---|---:|---:|---:|
| Market District | 16.4 / 5.9 | 0.168 / 0.017 ms | 1.43 / 1.44 ms |
| Talos Plaza | 17.2 / 6.1 | 0.192 / 0.021 ms | 0.87 / 0.65 ms |
| dungeon | 53.6 / 25.0 | 0.538 / 0.073 ms | 1.45 / 1.01 ms |
| house | 56.0 / 20.3 | 0.517 / 0.059 ms | 1.36 / 0.96 ms |
| Gold Road | 13.3 / 6.0 | 0.178 / 0.018 ms | 0.96 / 0.86 ms |

With the key on no FaceGen geometry of the player is drawn in an eye pass
(the name table lists none); 0.15 to 0.47 ms an eye pass are gone, in the
two interiors about 30 % of the time in the draw entries. What is left of
the body (6 draws a pass outdoors, 20 to 25 indoors, most still without a
pixel while the head is level) is 0.02 to 0.07 ms. The gates were clean in
both runs. Not equal between the two runs: the off run had the NPCs' AI off
(`tai`, added after a passer-by's greeting opened the Dialog menu and ended
run 20261105-103908 in the Market District); the player's own draws do not
depend on it (derived). The times are from probe passes, an indication.

### View-dependent constants are not uploaded for every draw (2026-11-06)

A pass may draw with a matrix an earlier setup left on the device.
**Measured** (OBNG's eye constants trace, run
`obng-grass-turn-single/20261106-084429`, single pass, Linux): a terrain
block ("Block (0, 0)", ShadowLightShader, through the renderer's direct
entry) is drawn several times in a frame; at its first draw the shader's
vertex constant map (`shader+0x30`, NiD3DSCM_Vertex) holds the live entries
`c19 c20 c21 c0x4 (defined id 23, ModelViewProj) c13 c28x4 c33 c32`, at the
later draws `c19 c20 c21` only - the later texture passes draw with the
c0..c3 of the first. **Unread**: where the map's entries are switched per
pass. Whoever draws a geometry a second time with another view (a second
eye inside one pass) cannot rely on the current map alone; OBNG's eye
switch remembers the pair of values per register
(`plugin/src/StereoEyeSwitchLogic.h`, RegisterPairs).

The shader classes by vtable, **read** from each vtable's Complete Object
Locator in the EXE: 0x00A896EC NiD3DDefaultShader, 0x00A90634
ShadowLightShader, 0x00A9170C WaterShader, 0x00A91E4C ParticleShader,
0x00A9202C TallGrassShader (slot 13 0x007E6710, not a function in the
Ghidra export), 0x00A92844 SpeedTreeLeafShader, 0x00A930C4
Lighting30Shader, 0x00A93F2C GeometryDecalShader, 0x00A9405C
ParallaxShader, 0x00A941AC SkinShader, 0x00A9459C SpeedTreeBranchShader,
0x00A946B4 DistantLODShader.

### The grass fades by the length of the clip-space position (2026-11-06)

**Read** (shader package 019, all 24 `GRASS20xx.vso`, disassembled with
`vkd3d-compiler -x d3dbc -b d3d-asm`): the blade's alpha fade is
`dp4 r2.w, r0, r0` on r0 = ModelViewProj (c9..c12) x position, the square
root of it against AlphaParam c5 (`(len - c5.x) / c5.y`, `(len - c5.z) /
c5.w`, the product of the first and one minus the second to oT5.w). The fog
of the same shaders is the three-component length of the same vector
against FogParam c15. **Derived**: the fade depends on the projection and
on the blade's place in the picture - straight ahead the length is 1.41
times the distance, at the horizontal edge sqrt(3 / (1 + tanW^2)) times
(1.22 at the game's 75 degrees, 1.01 at a headset frustum of tangent 1.4),
so in a wide frustum grass reaches about 40 % further at the edge of the
view than in its middle and clumps in between come and go as the view
turns. **Measured** (OBNG's grass probe: the device's c5, c9..c12 and the blade
positions c20..c42 read back at every grass draw and the shader's fade
computed from them; runs `obng-sewer-exit-single/20261106-111726` and
`obng-sewer-exit-dual/20261106-111906`, frustum tangent 1.152,
fGrassEndDistance 8000 / start 7000): between 5000 and 6000 units from the
camera the mean fade is 0.53 to 0.57 in the middle third of the picture and
0.99 to 1.00 in the third beside it; 1.00 everywhere nearer, 0.00
everywhere beyond 6000 - the single pass and the dual pass alike.
**Unverified**: c5's four values themselves were not printed. The tree leaves' vertex shaders
(`STLEAF000..003.vso`) take the same four-component length of a vector;
what it feeds there is unread.

### The grass's instance data runs far beyond its constant-map entry (2026-11-06)

**Measured** (run `obng-single-pass-meadow/20261106-120731`): a value
written to vertex register c245 right after a grass vertex shader was bound
was gone at the grass draw - the register held (56802.4, 88956.4, 627.97,
1.42), an instance's position and packed fourth float. The grass shader's
constant table gives InstanceData two registers from c20 and the shader's
constant map lists `c20 x 23`; the engine's upload of the instances goes
well past both (**unread**: where it is made and how many instances a draw
carries). Twelve of the 24 grass vertex shaders name every float register
below c20, table and literals together. A grass vertex shader has no
register to spare; OBNG's grass fade fix takes what it needs from the rows
of ModelViewProj instead (`docs/subsystems/grass-fade.md`).

### The grass's settings: where they live and when they are read (2026-11-06)

The `[Grass]` settings of Oblivion.ini are static setting objects of eight
bytes, the value first and the name's pointer after it. **Read** (the name
strings and the one reference to each in the EXE's data; the defaults from
the data section):

| setting | value at | default | read by |
|---|---|---|---|
| bDrawShaderGrass | 0x00B09B00 | 1 | 0x004EBDA0 |
| fGrassStartFadeDistance | 0x00B09B10 | 2000.0 | 0x004EBDA0, 0x005DF160 |
| fGrassEndDistance | 0x00B09B18 | 3000.0 | 0x004EA750, 0x004EBDA0, 0x005DE2E0, 0x005DF160 |
| iMinGrassSize | 0x00B09B20 | 80 | 0x004EA450, 0x004EA8A0 |
| iGrassDensityEvalSize | 0x00B08B64 | 2 | 0x004C0640 |

What the readers do. **Read at the instructions** by OBVR (objdump, OBVR
fd5a3d8, reported to OBNG 2026-11-06) after OBNG's first reading in the
Ghidra pseudocode; OBNG checked five of the places against the EXE itself
(0x004EBE12, 0x004EBECC, 0x004EA4D0..D6, 0x005DF3E6..F2, 0x004EA7D8) and
they agree:

- 0x004EBDA0, the grass's update (the function OBVR's GrassCone watches):
  every build loads the end distance (`fld [0x00B09B18]` at 0x004EBDFC) and
  the start distance (`fld [0x00B09B10]` at 0x004EBE12) and hands them on,
  `call 0x007C2960(0, 0, start, end)` at 0x004EBECC; it makes the "Grass"
  node [0x00B36094] when there is none. 0x004EA750, the setting up, runs
  only while [0x00B3608D] is 0.
- 0x004EA750: an end distance below 400.5 becomes 0, and the smaller of
  the setting and `[0x00B06A2C] << 12` (a count of 4096-unit cells) is
  stored to [0x00B36090] at 0x004EA7D8. No direct reader of [0x00B36090]
  was found in .text (OBVR).
- 0x005DF160 (0x005DF3E1..0x005DF458), the game's own video options: end =
  slider / 100 x 7600 + 400 (the doubles at 0x00A6DD08 and 0x00A6BEA0),
  start = end - 1000 (0x00A2FC70) and not below 0; an end of 400.5
  (0x00A47A30) or less sets both to 0 and calls 0x007C4CE0, which removes
  the grass. Nothing else is called to refresh. 0x005DE2E0 shows the slider
  from the end distance, kept within 400..8000. So 8000 is the most the
  game's own menu sets.
- 0x004EA450, a constructor (this in ecx): only when the use count
  [0x00B360A0] is 0, n = 0x800 / iMinGrassSize (`idiv [0x00B09B20]` at
  0x004EA4D6), [0x00B36098] = alloc(n x n x 12) when null, [0x00B3609C] =
  alloc(n x n x 4) when null; then the count goes up by one. The second
  division by iMinGrassSize is at 0x004EA9B8, in 0x004EA8A0.

**Measured by OBVR** (its `grass-settings` runs of 2026-11-06; the run ids
are in OBVR's repo): the distance set while the game runs holds from the
next grass build on - 39 patches under the Grass node at 2000, 49 at 3000,
146 at 8000, after a turn of the head. In the main menu the two buffers
are not allocated yet (count 0, both null): iMinGrassSize set there holds
for the save's grass. **Derived**: a smaller iMinGrassSize set after the
buffers exist would ask more of them than they hold; OBVR lets a density
asked for later wait for the next start.

With OBNG's grass fade fix the end distance means 0.71 times its value in
units everywhere in the picture (`[Fix] GrassFadeReach=game`), or its value
(`ini`); `docs/subsystems/grass-fade.md`.

### The occlusion culler, measured (2026-11-08)

OBNG's culler ([Route] OcclusionCull, plugin/src/OcclusionCull.cpp, the
reasoning and the runs in docs/subsystems/occlusion-cull.md) skips, in the
single-pass eye pass, every geometry whose bound rectangle an occlusion
query of the last two frames found behind the drawn depth in both eyes, and
tests every geometry again each frame. Over the probe's five places (Linux
harness, 75 Hz, 2568 px an eye) it skipped 27 to 51 % of the draws a pass,
the scene pass fell by 12 to 37 % of its mean and the GPU's work before
submit by 4 to 15 %, at 0.10 to 0.28 ms of its own work a pass (measured,
runs artifacts/shadow/obng-cull/20261108-15*, obng-cull-late/20261108-15*).
Of the skips 0.0 to 0.1 % were left unconfirmed by the same pass's test,
the popping's upper bound (measured). The Gold Road held vsync only with
the culler (1 340 against 1 496 frames in 20 s). A skipped shape cannot be
drawn again after the pass: Do_RenderShape 0x007693E0 reads the pass's
record state, gone by then (crash at 0x007FB4F2 reading a null record, run
obng-cull/20261108-152718; read from the crash line, the field unverified).
A skip decided one step earlier, at DrawRenderPass 0x007A9820 (the record
returns after publishing the pass id and itself, before its light
constants), took 0.02 to 0.08 ms a pass more off the finish at the five
places (run obng-cull/20261108-174227, measured); the record's light
constants (0x007ECB20, 0x007EE390 per light) are that cheap per draw.



### A pass list's first record is drawn inside the shader state's bracket (2026-11-09)

**Read** (re/functions/0x007AC9A0.md steps 2 and 5): RenderPassList
0x007AC9A0 begins the pass's shader state from the first item's shader
(0x007D1320 for shader types 1..5, 0x007FD260 for 0x1B), draws the list's
first record through DrawRenderPass 0x007A9820, ends the state (0x007D1800
or the stub 0x0060D0A0), and only then draws the rest of the list.
**Measured** (the occlusion culler's trace, docs/subsystems/occlusion-cull.md,
runs obng-cull-texture-turn/20261109-134743 and obng-cull-places-dump/
20261109-12*): when the culler left the first record out, the records
drawn after it in the same list came out pure blue (0, 0, 255) - opaque
draws with the colour mask on, at the right depth, without their
textures; the Market District's walls when looking left, the Gold Road's
log and rocks. Drawing the first record whatever the verdict ended it. So
whatever the first draw does inside the bracket (its shader pipeline open,
slots 10/11, is the candidate) is state the later records of the list
rely on; a renderer that leaves records out must keep the list leader.
What the state is, is unread.


### The reflection pass takes the eye pass's finish (2026-11-09)

**Measured** (the occlusion culler's counters, runs obng-cull-flat/20261109-173055
and obng-cull-texture-turn/20261109-134743): outdoors, where there is water,
the accumulator's finish 0x007AE070 returns to the eye-pass site 0x007C7D56
twice a frame - once for the frame's pass and once for a pass into a 1024 by
1024 target with its own (mirrored) camera, 6-13 draws, every one of them
outside the eye viewport: the water's reflection render goes through
ShadowSceneNode::Render like the frame. Indoors (the Imperial Prison) and in
the Market District without water in view, once a frame. A hook on that site
that keeps state by frame must tell the two apart (OBNG's culler: the eye
data's viewports in the single pass, the render target's size against the
back buffer's in the flat game).

## A geometry's render passes: built per property, cached by +0x24, rebuilt on every light change (read 2026-11-12)

Read in the rea-all pseudocode (re/export/rea-all/functions, a reading aid; the instructions not yet checked), the
vtables by their RTTI names in the EXE's data (2026-11-12). Names are proposals.

- **The list and its key.** A lit shader property keeps its render passes in the list at +0x28 (xOBSE's
  `BSShaderProperty::passes`, `RenderPass` records of 0x10 bytes: +0x00 the geometry, +0x04 the pass id (u16),
  +0x08 the light count, +0x0C a heap array of that many ShadowSceneLight pointers; re/functions/0x007A9820.md C5).
  Vtable slot +0x5C, `GetRenderPasses` 0x007D85D0 in BSShaderPPLightingProperty (vtable 0x00A91384),
  SpeedTreeBranchShaderProperty and SpeedTreeShaderPPLightingProperty, returns the list at once when +0x24 equals
  `(render mode [0x00B42EAC] << 8) | flags` and the call may keep it; otherwise it frees the records (0x007E24C0),
  stores the key and builds anew through slot +0x98 (shader level 1) or +0x9C (above 1: 0x0085AE20 in
  BSShaderPPLightingProperty, SpeedTree*, Lighting30ShaderProperty, HairShaderProperty). Render modes 5 and 6 keep
  their own lists (+0x38, +0x48).
- **What clears the key** (+0x24 = 0, "the light set changed"; knowledge/shadow-light-list-remove.md): a light
  added to the property (0x007EE330 from AddGeometry 0x007D5790), a light removed (0x007EE720 from RemoveGeometry
  0x007D6940), a light whose fade or view changed (0x007D6390 walks the light's geometry list), the shadow scene's
  reset of a light's pending list (0x007D5320). RelightGeometry 0x007C6100 detaches a moving geometry from all its
  lights and attaches it again, so a moving actor's shapes lose their passes every frame, and so does every
  geometry under a light inside its fade band (fLightLOD1/2 for lights, fShadowLOD1/2 for actor shadows) while the
  camera or the light moves (derived).
- **What a rebuild makes** (0x0085AE20): one base pass with no, one or two lights (0x00856D60 - pass ids
  0x76..0x8x and 0x17B, 0x84 = 132 among them -, 0x008580E0 - 0xAC..0xBF, 185 among them -, 0x00855E80,
  0x00856510, 0x00857750, 0x008588E0, 0x00852150); further light passes of two or three lights for the lights
  beyond (0x00859160 0xE8..0xEE, 0x00859430 0xF6..0xFC) after 0x00853720 (0xE2..0xE7); one pass per light for
  flag 8 (0x00859880, 0x115..0x11F, 287 among them); effect passes (0x0085A010 0x184..0x187, 0x00859720
  0x10D/0x10E, 0x00854190 0x190..0x194, 0x0085A200, 0x0085ACC0, 0x00854FF0, 0x00855170, a fog-like pass 3 for
  more than two lights); and **one pass per actor-shadow light on the geometry** (+0xF4 set: 0x177..0x17A, 375 =
  0x177 among them). Each pass is three heap allocations (the record, its light array, the list node); the
  list's old records are freed first.
- **Measured, first from the sampler and then counted - the count wins.** The render sampler's stack words
  (run obng-profile-market/20261112-195635) put GetRenderPasses on the stack of 8.3 % of the eye pass's samples, the
  builder 0x0085AE20 on 4.3 % and the record constructor 0x007E2370 on 3.7 %, read then as "the passes are rebuilt
  for much of the town every frame". Counted by OBNG's `[Route] PassListKeep=1` (run
  obng-profile-market/20261112-205225, the routes as played): in the steady windows the getter is called about
  1 000 times a frame (400 000-550 000 calls in 10 s) and **builds only 300-3 400 times in 10 s - one to seven
  builds a frame, 3-6 us each, under 0.05 ms a frame**; 1 300-1 480 relights in 10 s, nearly all of them leaving
  the key as it was (the geometry had no light the relight drops and adds back). The stack words above were stale
  return addresses (knowledge/render-thread-outside-the-pass.md warns of them); the 4.3 % and 3.7 % are not
  builds. The getter's own cost a call (its two interlocked calls through 0x00405760, the LOD fades with a square
  root when the flags ask for them) is not measured.
- Correction: 0x007D21F0 (a hidden shadow light) does not leave its geometry list intact - after dropping itself
  from each geometry's property it empties the lists at +0xE4 and +0x134 (0x00573880, read 2026-11-12), so a light
  that stays hidden drops its geometry once (knowledge/shadow-light-list-remove.md says otherwise).

## The tutorial dungeon: the eye pass is draws, and a third to a half of them are the specular pass (2026-11-23, measured and read)

**Correction (2026-11-23): the numbers of this section and of the FogPassFold section below it are without the
occlusion culler.** Their measuring INIs were copies of the Linux game's OBNG.ini, which has far fewer routes on
than Nadi's Windows OBNG.ini (no OcclusionCull, DrawInstancing, VolatilePack, ActorFar*, ActorShadowEvery,
ReferenceAnimEvery). With the Windows INI itself (tools/as-played-ini.py, fSpecularLOD 500/800, the same phase
"still"):

| run (obng-profile-prison-tutorial/) | OBNG.ini | records a frame, all finishes | scene pass ms (p90) | work a frame ms |
|---|---|---:|---:|---:|
| 20261123-120715 | Nadi's Windows INI | 1 308 | 4.1 (4.5) | 5.9 |
| 20261123-120930 | the same, OcclusionCull=0 | 2 266 | 8.5 (9.0) | 10.6 |
| 20261123-093642 | the Linux game's routes | 2 360 | 9.7 (10.4) | 11.9 |

**The occlusion culler halves this place's scene pass** (per pass 1 767 objects visited, 75 of 84 candidate nodes
left out). As played the pass is Oblivion.exe 1.5 ms, D3D9 1.0, OBNG.dll 0.8 (the culler's own work in it), OBVR.dll
0.3, FoliageAA.dll 0.15, OblivionFrameFixes.dll 0.05; the pass without lights 253 records of the 1 308. On Linux
the place has 8 ms to spare at 72 Hz and would hold 90 Hz; Nadi's Windows captures of 2026-11-22 show 5.7 - 10 ms
for the same pass with the same INI, at 4x MSAA. **That gap is not Windows' (corrected 2026-11-24, the section
below):** the Windows game runs DXVK too, its calm stretches show the same pass as Linux, and the 5.7 - 10 ms are
another scene - the tutorial's fight, which this save does not hold. The pass ids' meaning and what was read stand.

Nadi's Windows session of 2026-11-22 ran at half rate through the Imperial Prison (ImperialDungeon01). The same
place under Linux: `tools/hand-scripts/obng-profile-prison-tutorial.txt` loads a copy of that session's autosave
(the tutorial's NPCs as they stood), Windows mod list, the Dream Air's frame size, stand-in headset at 72 Hz, the
routes as in the game; the measuring INI has more probes on than the game ([Probe] LockCalls about 0.3 ms of the
pass, the sampler, GpuPasses). Read with `tools/re/phase-frames.py still done`, `pass-phase.py`, `[Probe] GpuPasses`.

**Measured, looking the way the save looks (the phase "still"):**

| run (obng-profile-prison-tutorial/) | Oblivion.ini | records a frame, all finishes | scene pass ms | work a frame ms | frames |
|---|---|---:|---:|---:|---|
| 20261122-230053, 20261123-092504 | Linux: fSpecularLOD1/2 1000/1300 | 3 240 | 11.6 - 12.0 | 13.7 - 14.4 | a quarter to most of them two intervals long |
| 20261123-093642 | fSpecularLOD1/2 500/800 (Nadi's Windows values) | 2 360 | 9.7 | 11.9 | one interval (13.9 ms) |
| 20261123-093341 | bDoSpecularPass=0 | 1 760 | 7.9 | 10.0 | one interval |

Looking away from the scene the pass is 0.6 - 2.4 ms. The pass's samples by module (run -230053): Oblivion.exe 4.5 ms,
D3D9 (DXVK) 2.6, OBNG.dll 1.5 (the eye switch a third of it, the draw route, LockCalls's replacements a quarter),
OblivionFrameFixes.dll 1.0, OBVR.dll 1.0, FoliageAA.dll 0.4. No function stands out: about 3.7 us a record for both
eyes, the cost is the count. The Market District's eye pass has 860 records.

**Records a frame by pass id (summed over the finishes, run -092504):** 291 + 294 (0x123, 0x126) 974; 400 + 402
(0x190, 0x192) 512; the base passes 96, 146, 101, 118 (0x60, 0x92, 0x65, 0x76) 650; 264, 260, 263 (0x108, 0x104,
0x107) 490; the further lights 232, 235, 246 (0xE8, 0xEB, 0xF6) 250; the actor shadows' receivers 375 (0x177) 180.

**Read (pseudocode of 0x00406950, 0x007D85D0, 0x0085AE20, 0x00859880, 0x00854190; the instructions not checked):**
- The pass mask 0x00B42F40 is bDoAmbientPass (1) | bDoDiffusePass (2) | bDoTexturePass (4) | bDoSpecularPass (8).
  GetRenderPasses 0x007D85D0 fades a property's specular by its distance to the camera between fSpecularLOD1 and
  fSpecularLOD2 (copies at 0x00B4308C / 0x00B43090; the video menu's "Specular Distance" slider sets them through
  0x00497D20, LOD2 = LOD1 + 300).
- With flag 8 the builder adds **one pass per light on the geometry** through 0x00859880: 0x123..0x129 for a light
  with +0xFC set, 0x115..0x122 else. That is 291 / 294: 974 records at 1000/1300, 175 at 500/800.
- When all four flags are set (`(flags & 0xF) == 0xF`), 0x00854190 adds **a pass without lights, 0x190..0x194, to
  every such geometry**; when one flag is missing the builder instead sets byte +7 of the list's last record. That
  is 400 / 402: 510 records, there at any specular distance, gone with bDoSpecularPass=0. What the pass draws and
  what byte +7 makes the last pass do is not read yet.

**Derived.** On Windows (500/800) the per-light specular passes are mostly out of range already; the specular
setting still costs the 510 records of 0x190 / 0x192, about 1.8 ms of the pass here. Levers, none built: fold
0x190 into the last pass the way the builder does it itself with a flag missing (if the picture is the same);
fewer passes for a geometry with more than two lights (490 + 250 records are the chain behind the base pass);
the plugins' own time inside the pass (3.9 ms of 11.6).

## Nadi's Windows session of 2026-11-23: 2x MSAA halves the GPU's time, the fight is the CPU's pass (measured)

Windows 11, SteamVR, Pimax Dream Air at 90 Hz, single pass, RTX 4090, the game's Direct3D 9 through **DXVK v3.1.1
gplasync** (`Oblivion_d3d9.log` in the game folder - the same translation layer as under Linux), iMultiSample 2
(4 the day before), OBNG.dll 0a9ef089, OBVR's captures with `Sampler=1`: OBVR-performance-1-50 (saved by itself
after 30 s at half rate), 2-4 (saved by hand), 3-3 (at the quit). The whole session in ImperialDungeon01.
Read with `tools/re/capture-row.py --period 11.11`, `capture-frames.py`, `pass-shares.py` and
`tools/re/window-shares.py` (two time windows of one capture side by side).

- **The session**: 20 episodes at half rate, 2 575 of about 53 000 world frames (4.9 %); the day before 81 episodes,
  6 868 of about 44 000 (15.6 %). Not the same walk, so the two shares are not an A/B.
- **2x against 4x MSAA at equal load** (world frames by their scene pass's length, compositor.csv's GPU time before
  submit, medians): pass 0 - 3 ms 2.3 against 4.4 - 6.4 ms; 3 - 5 ms 2.7 - 2.9 against 4.8 - 5.8; 5 - 8 ms
  2.9 - 3.6 against 5.0 - 7.1. About half; outside the fight the GPU has 7 ms to spare at 90 Hz.
- **The calm stretches are Linux's numbers**: capture 1-50's 32nd to 60th second, scene pass 4.33 ms - Oblivion.exe
  1.80, D3D9 0.88, OBNG.dll 0.73, OBVR.dll 0.31, FoliageAA.dll 0.13; the Linux run 20261123-120715 (3.9 ms): 1.45,
  0.91, 0.75, 0.26, 0.13.
- **The fight** (the assassins' ambush, capture 1-50 from its 88th second; OBVR's log has five people in combat near
  the player at about -8 2238 to -295 2744): the scene pass 9 - 12.6 ms (4-second medians), 11.2 ms over the 90th
  to 120th second, the frame's own work 15.6 ms against a period of 11.1 - 1 532 frames at half rate in one
  episode. Every module grows by the same factor, about 2.6 (Oblivion.exe 4.22 ms, D3D9 2.45, OBNG.dll 1.91,
  OBVR.dll 0.96, ntdll 0.61, FoliageAA.dll 0.47), and so do the draw functions: **more records, not slower ones**
  (derived from the even factor; the records were not counted on Windows). The compositor's GPU time reads
  8.6 - 10.4 ms there, but only in frames shown twice - what it holds at half rate is not known, so the GPU's
  share in the fight is unverified. The CPU alone keeps the frame over the period.
- **After the fight** (capture 2-4): 15 short episodes in about 32 s, 22 to 76 frames apiece (22 is SteamVR's
  shortest), the frame's own work p90 11.1 ms - single frames over the period, each paid with a quarter second at
  half rate. The slow frames there are waiting (ntdll 46 % of their samples), not work. The last three and a half
  minutes (capture 3-3): 0.1 % of the frames shown again, own work p95 9.7 ms.
- **The small-block pool's page scan (read 0x00402480, measured)**: `MemoryHeap`'s pool takes a block from its
  free list (+0x44); with the list empty it walks the pool's page table (+0x108, a 16-bit use count a page, +0x10C
  entries) from the first entry for one that is 0xFFFF (a page not committed) - 0x004024A3 to 0x004024B6, no
  shortcut when every page is committed - and returns 0 when there is none. That loop is the top Oblivion.exe
  function of the pass on Windows: 0.35 ms a frame in the calm stretch, 0.72 ms in the fight (1 733 of the
  capture's 1 771 in-pass samples of the function sit on the loop's two branches), against 0.10 ms in the Linux
  run. Its callers by the stack words (which can be stale): the allocation 0x00401F00 from 0x007E23BB under the
  pass builder 0x0085AE20 (0x00859880's per-light passes, 0x00859160's, 0x0085A200's) under GetRenderPasses
  0x007D85D0 - pass lists built anew during the pass, each record an allocation. Whether the walks end at a free
  page or run the whole table in vain (the pool full) was not measured there; under Linux it is in vain
  (`[Route] PoolScan`, knowledge/background-loading.md "A full pool walks its whole page table").
- **OBVR's `GpuTiming` gives nothing there**: in all 92 161 rows of the three gpu_samples.csv start and end are the
  same value, one to three distinct values a capture (told to OBVR).
- **The fight under Linux (measured 2026-11-24)**: the session's autosave of 22:21 (copied as OBNGPrisonFight)
  lies just before the ambush - the player at 253 1665, the scene pass 0.5 - 1.8 ms in every direction, 84 - 420
  records (`obng-profile-prison-fight.txt`). `tools/hand-scripts/obng-profile-prison-fight-walk.txt` walks the
  player a second west and 1.3 s north to -55 2197 (WalkDirection=head: a head yaw of -77 turns the walk from
  heading 282.7 to 0; a second of the left stick is about 350 units), tgm on; the fight begins as the player
  arrives. Run obng-profile-prison-fight-walk/20261124-084557, the routes as played, the stand-in at 72 Hz:
  **2 200 - 2 550 records a frame** (110 - 170 in the corridor before, 1 308 in the tutorial's first room), the
  scene pass 7 - 10 ms by stretch (7.9 over the fight: Oblivion.exe 2.81, D3D9 1.88, OBNG.dll 1.64, OBVR.dll 0.61,
  FoliageAA.dll 0.31), work 9.3 - 13.4 ms a frame.
- **What the fight's records are** (`[Probe] GpuPasses`, records a frame over all finishes, one summary in the
  fight): 0x123 (the specular pass of one light) about 470, 0x60 (base, two lights) 310, 0x108 (texture) 275,
  0x190 (the pass without lights) 250, 0x177 170, 0xE8 (further lights) 145, 0x92 (base, one light) 120, 0x126
  110; the actors' shadow maps about 40. No single culprit and nothing the corridor does not have: it is the
  room's lit geometry times its lights, at the usual 3.1 - 3.7 us of CPU a record. The specular light passes and
  the pass without lights are 36 % of the records. The occlusion culler leaves out 9 % of the draws there
  (2 263 drawn, 209 skipped).
- **OBNG.dll inside that pass** (run -085249, `tools/re/dll-samples.py`, 1.43 ms of 7.3): the eye switch 22 %,
  the draw route (RoutedDevice, RouteDrawPrimitive, IssueDraws, the ports) about 30 %, the occlusion culler about
  17 %, draw instancing about 8 % - with no group drawn instanced in this place ("0 of 0 groups"; every record
  goes at once: more passes, not predicted, skinned), so about 0.1 ms a frame for nothing indoors.
- The window pictures of a headless single-pass run (`NN-<mark>-game.png`) are black, and `dump` writes nothing
  without SteamVR; a film (`--record`) is the way to a picture there (confirmed by OBVR).

## What the specular setting costs in the fight: `[Probe] PassMaskAlternate` (measured 2026-11-24)

The question: would the fight hold the period with a third fewer draws - the ceiling of any rebuild that takes the
specular light passes and the pass without lights out of the pass lists. Runs against runs cannot answer it (the
fight's scene pass differs by 2 ms from run to run), so the comparison is made inside one run:
`[Probe] PassMaskAlternate=<bits>` (plugin/src/PassMaskAlternate.cpp, src/engine/render/PassMaskAlternateLogic.h,
tests/PassMaskAlternateLogicTest.cpp) flips bits of the lighting pass mask 0x00B42F40 at every summary; the mask is
part of every pass list's key, so each list builds anew under the other mask. 8 is bDoSpecularPass, 64 a bit nothing
reads (the control). `tools/hand-scripts/obng-profile-prison-fight-hold.txt` walks into the ambush and holds the head
on the fight for 66 s; `tools/re/alternate-phases.py <run> --from arrived --to done` reads the phases. The game's
mask reads 0x3F in this place. Runs obng-profile-prison-fight-hold/, the routes as played (OBNG.dll b48ba404), the
stand-in headset at 72 Hz, Oblivion.ini's [Display] at Nadi's Windows values (fSpecularLOD 500/800,
iActorShadowCountInt 4), a summary every 5 s, the first second after a switch left out:

| run | what alternates | phases | records a frame | scene pass ms | own work ms |
|---|---|---|---:|---:|---:|
| 20261124-130042 | the game's mask | 6 | 1 869 | 6.57 | 8.54 |
| | bit 8 off (no specular pass) | 6 | 1 093 | 4.45 | 6.32 |
| 20261124-130308 (control) | the game's mask | 6 | 2 086 | 7.11 | 8.92 |
| | bit 0x40 set (lists rebuilt, none changed) | 5 | 2 071 | 7.01 | 8.81 |
| 20261124-125730 | bDoSpecularPass=0 in Oblivion.ini, no switching | - | 1 040 (steady) | 4.8 (arrived - h06) | 6.9 |

- **Without the specular pass: 776 records fewer (41.5 %), the scene pass 2.13 ms shorter (32 %), the frame's own
  work 2.22 ms** - 2.7 us a record. Every pair of neighbouring phases shows it (1.9 - 2.6 ms). The control's
  difference is 0.09 ms with the fight's own drift in it (the records fall from 2 370 to 1 930 over the run and
  the control has one phase more on the early side): building every list anew every 5 s costs nothing that shows.
- **The mask's bit is the setting**: the run with bDoSpecularPass=0 in Oblivion.ini has the flipped phases' record
  count (1 040 against 1 035 - 1 065).
- **What goes** (`[Probe] GpuPasses`, records a frame by pass id, a phase late in the run): the specular light
  passes 0x123 / 0x126 400 + 45, the pass without lights 0x190 / 0x192 240 + 37, 0xC6 33; 0x92 (base, one light)
  grows from 115 to 160. So about 57 % of the saving is the specular light passes (1.2 ms), 36 % the pass without
  lights (0.75 ms; derived from the shares). At 500/800 the fight's lit geometry is inside the specular distance:
  the room is small.
- **For Windows (derived, not measured there)**: the fight's own work was 15.6 ms against 11.1. If the records'
  mix is the same, a pass 32 % shorter is 11.2 -> 7.6 ms and the work about 12.0 ms: still over the period by
  itself, at the period with PoolScan (0.35 - 0.72 ms) and OBVR's draw hooks, with nothing to spare. And that is the
  ceiling - no specular at all and the fog changed (the section below); a rebuild that keeps the picture gets less.
- Two runs taken first (20261124-125235, -125502) had another session's Blade & Sorcery beside them and are not
  used; the first of them shows the same difference (2.38 ms) at a higher level (8.96 against 6.58 ms).
- The summary writes its switch line before the window's record count: a count after a switch line belongs to
  the phase that switch ended. OBVR's `StartAfterSeconds` counts from the plugin's start, about 24 s before the
  hand script's clock.

## `[Route] FogPassFold` (class C, built 2026-11-23, off, rejected by its picture gate) and an A/B inside one run

`plugin/src/FogPassFold.{h,cpp}`, `src/engine/render/FogPassFoldLogic.h`, tests/FogPassFoldLogicTest.cpp. The
builder's two endings, now read in the instructions (0x0085B99C - 0x0085BA2A): with the byte at [esp+0x16] clear
the last record's byte +7 is set (unless it is a 0x190 / 0x192); with it set, 0x00854190 is called at 0x0085BA25
(ECX the property; the list's last node at +0x30, its count at +0x34, a node {next, prev, record}). The route
replaces that call: for a list without a specular light pass (0x115..0x129) and without the object at +0x8C it
leaves the pass out and marks the last record, as the builder does with the specular pass off. 2 is a census, 1
folds lists of one record only, 3 every such list.

**Census** (run obng-profile-prison-tutorial/20261123-102546, the Linux INI): of 220 407 lists built with the pass
asked for, 57 % have a specular light pass, 42 % have several records and none, 0.2 % one record; the builder never
only counts there. So the fold that is exact by construction (one record) has nothing to take.

**The gate inside one run.** `[Route] FogPassFoldAlternate=1` switches the route at every summary and flips bit
0x40 of the pass mask 0x00B42F40: the mask is part of every list's key (0x007D85D0, the flags as 0x007AD270 passes
them), so every list builds anew; the builder reads bits 1, 2, 4, 8 and 0x007D85D0 bit 0x10 (read). Runs against
runs do not work here: after a `coc` two runs' pictures differ in half of their pixels (the camera), and the
tutorial's fight differs run by run. `tools/hand-scripts/obng-prison-tutorial-alternate.txt` (AI off, time stopped,
both eyes dumped every 2 s over nine switches), `tools/re/fold-pictures.py`:
- run obng-prison-tutorial-alternate/20261123-104142: pictures inside a phase differ in 0.41 % of their pixels
  (median, 17 pairs, max 0.99), across a switch in 1.12 % (9 pairs, max 1.73). The difference is one place: the lit
  room at the end of the corridor is warmer and clearer with the route - **the far geometry loses fog**
  (artifacts/evidence/fog-fold-game-vs-route.png). So the pass without lights is the fog, and the marked last
  pass of a list of several records does not give the same picture.
- run obng-prison-tutorial-alternate-timing/20261123-105003 (no dumps, the machine quiet): the eye pass 4 375
  records with the game's ending, 4 215 with the route's; the scene pass 18.73 -> 18.06 ms mean (710 / 596 frames),
  -0.7 ms, 3.6 %.

**Rejected**: a visible change for 0.7 ms. The route stays in the DLL, off (OBNG.dll 0a9ef089 in both games). Also
learnt: **bDoSpecularPass=0 changes the fog the same way for every geometry**, not only the highlights (derived:
it is the builder's same ending). The alternation with the rebuild bit is the tool for any route that changes
what a pass list holds.

**A second source for the fog pass (read 2026-11-23, github.com/llde/TESReloaded10 at its commit of 2026-11-10).**
Oblivion Reloaded names 0x00B46688 `Toggles` (a vector; `Toggles->y` is 0x00B4668C, set per pass in its hook of
SetupShaderPrograms: "supposed to make the shader render the fog color on objects, however it lacks depth, causing
a washed out effect; not all shaders consider this Toggle") and has `RemoveFogPass`: a jump at 0x007AE6F5 in the
accumulator's walk over the pass lists that steps over list 0x190 (`cmp edi,0x190 / add edi,1`), with its own
VolumetricFog screen effect drawing the fog instead (Core/Hooks/Oblivion/Render.cpp, Framework/Oblivion/Base.h; its
changelog: removed in 10.0.2 "restore the proper fog behaviour", back as an option in 10.1.0). It does not touch
the pass builder: its shader replacement is one program for one engine pass, the lists and their draws stay the
engine's. Derived: the fog as one screen pass (from depth, or from a fog factor kept in the target's alpha) would
take all 510 records of 0x190 / 0x192, not the 160 the fold took - not built; reading the depth of a multisampled
target is the open point (their notes: INTZ on NVIDIA, RESZ on DXVK).
The forks, for the same question (2026-11-23): Oblivion Reloaded E3 (github.com/mcstfuerson/TES-Reloaded, a fork of
OR 8.3, last commit 2024-07-07, read) writes nothing into the pass builder or the accumulator's walk - its code
patches in 0x007A0000 - 0x0085FFFF are the two shader object sizes (0x00801BCB, 0x008023A1), the water map size and
the anisotropy - and its shader repository holds 115 files named after the engine's own SLS2 programs: one program
for one engine pass; its "up to 12 point lights" are lights that cast shadows. Oblivion Reloaded Combined
(nexusmods.com/oblivion/mods/51927): no public source found, so not read; its changelog names culling, shadows,
memory and "most calculations moved from render pass" (3.0.0), nothing about fewer passes (unverified beyond that).
None of the three merges a geometry's lighting passes.

**Do mods make the lights reach further there? (2026-11-23, read and measured.)** `tools/re/esm-lights.py` over
Nadi's 87 active plugins: no plugin changes the radius of a light another plugin made (Torch02 0002CF9F stays 768
through the Unofficial Patch, Ascension and the Bashed Patch). `tools/re/cell-lights.py`: ImperialDungeon01 has 19
light references, all Oblivion.esm's. Maskar's Oblivion Overhaul adds 40 lights of its own (its NPC torches 768
like the game's, MOODungeonTorchOn 512) and lowers the dungeons' ambient light by script (its INI), which costs no
draw. SnusDungeons.esp has ambient lights of a radius up to 3 000 in its own cells - not looked at in the game. The
tutorial save without MOO (OBNG_WITHOUT_PLUGINS, run obng-profile-prison-tutorial/20261123-122830): scene pass
5.4 ms against 4.1 with it (-120715) - not cheaper; one run each and the save's scene is not the same without the
mod's forms. Lights that scripts place while the game runs are not in these counts.

## What is left on the draw side, with the decomp's names (study 2026-11-30, read and derived, no run)

Nadi asked what is most worth modernising now that the whole EXE is readable (re/tes4decomp-public). The candidate
"fewer passes a geometry" turned out to be done already:

- **The passes are merged.** `[Probe] Lighting30Kinds=1` (on as played since 2026-11-25) draws ShadowLightShader's
  geometry with the game's own one-pass Lighting30Shader (knowledge/lighting-passes.md). In the Market District it
  changed nothing on the CPU (measured 2026-11-26: 2.74 us a draw with either lighting, the render's difference the
  crowd's), and at noon in town there was no pass of two or three further lights to merge (L3's census 2026-11-12).
  Skin and parallax through the one pass (kinds 3 / 5) gained nothing a run could show.
- **A draw's cost is spread** (measured 2026-11-12 at Anvil's docks, `[Route] StereoDrawTimer`, 2.57 us a whole draw):
  NiD3DShader::SetupRenderingPass 0x0077A1B0 0.51 us (of it NiD3DPass::SetupRenderingPass 0x0075FD90, two thirds in
  NiD3DTextureStage::ConfigureStage 0x00772400), NiD3DShader::SetupShaderPrograms 0x0077A1F0 0.40, the device's draws
  for both eyes 0.38, OBNG's eye switch 0.35, NiD3DShader::PrepareGeometryForRendering 0x0077A310 0.29,
  ShadowLightShader::UpdatePipeline 0x007C9F30 0.28, SetupTransformations 0.11, the rest small. The path is
  NiDrawScene 0x0070C0B0 -> NiDX9Renderer::Do_RenderShape 0x007693E0 -> NiDX9Renderer::DrawPrimitive 0x007672F0
  (OBNG's RouteDrawPrimitive rebuild). No step is more than a fifth.
- **The levers left, by what they reach** (all derived from those measurements):
  1. *Fewer draws.* (a) Instancing: a third to two fifths of the eye pass's draws share mesh and pass (U1), about
     0.9 - 1.1 ms in town, but the merged draw needs its own vertex and pixel programs taking per instance what the
     engine uploads per draw (V1) - and since the one pass, draw instancing groups nothing (its SM3 programs are not
     instanced). (b) Actor shadows' receivers: 20 % of the Market District's records (L3), about 1.5 ms derived; the
     receiver filter (B) is built and off. (c) Precombined statics - a cell's static meshes that share textures and
     shader merged into few draws at the cell's load, as later Bethesda engines do: not counted; its catch is the
     lights, chosen per geometry (a merged mesh spans many lights' reach).
  2. *A cheaper draw.* An own draw loop from the scene's list to the device in place of Do_RenderShape's chain:
     state caching across draws, the constants in one upload, the texture stages set only when they change. Every
     step above is readable now. Guessed target about 1 us a draw against 2.6: about 1.5 - 2 ms in town at 1 200
     draws. Class C (another order of the same device calls; the picture must stay), large to huge.
- **The cheapest next step** before choosing: a census of an eye pass's draws by kind of object (static, actor,
  clutter, tree, land, water) and, for the statics, how many share mesh, textures and shader within a cell - it says
  whether precombining could reach the draws, and how much of the draw time the own loop would have to carry.

### The census: what an eye pass draws (measured 2026-11-30 19:46 - 19:52, `[Probe] DrawKindCensus`)

OBNG.dll 411ad938 (`plugin/src/DrawKindCensus*`), as played, one census frame in 30, Linux, 90 Hz. Runs
obng-profile-anvil-harbour/20261130-194613 (Nadi's harbour save, steady windows) and obng-profile-market/20261130-194927.
"Still": unskinned, moved less than half a unit since the census frame before (a third of a second).

| a frame | Anvil's harbour | Market District |
|---|---:|---:|
| eye draws | 1 620 - 1 654 | 697 - 799 |
| skinned (actors, creatures, worn parts) | 56 - 71 | 52 - 69 |
| moved | 34 - 53 | 2 - 32 |
| still | 1 524 - 1 541 (93 %) | 618 - 704 (88 %) |
| distinct meshes among the still | 826 - 834 | 313 - 323 |
| by shader class | Lighting30Shader 1 350, ShadowLightShader 100, ParallaxShader 79, SkinShader 25, DistantLODShader 23, WaterShader 13, 0x00A8F654 10 | Lighting30Shader 520 - 600, ShadowLightShader 55, SkinShader 38, DistantLODShader 11, 0x00A8F654 8 |

- **Nine draws in ten are still geometry** in both places: what a precombine or an own draw loop would carry; the
  actors are 4 - 9 %.
- **The still draws use a mesh about twice each** (harbour 1 530 draws of 830 meshes, market 650 of 320): drawing each
  mesh's copies in one draw would leave 46 - 51 % fewer still draws - the instancing ceiling for statics, about
  1.8 ms in the harbour at 2.6 us a draw (derived), if the instanced draw had its own programs (V1).
- **The textures, read right** (OBNG.dll d3240db2, runs obng-profile-anvil-harbour/20261130-202947 and
  obng-profile-market/20261130-203259): the first runs keyed by the texturing property's pointer, then by its base map -
  both wrong. After the load the base map is empty for almost every lit geometry (13 base textures among 1 520 still
  draws); the diffuse texture is the shader property's: property state slot 4, BSShaderPPLightingProperty (0x00A91384)
  or the one pass's Lighting30ShaderProperty (0x00A9576C, derived from it), `pspDiffuseTextures` at +0xBC (tes4decomp
  BSShaderProperty.h). With it:

  | a frame | Anvil's harbour | Market District |
  |---|---:|---:|
  | still draws | 1 520 - 1 580 | 748 - 753 |
  | distinct meshes | 824 - 834 | 348 - 353 |
  | distinct diffuse textures | 238 - 243 | 116 |
  | distinct (shader class, texture) pairs | 242 - 247 | 119 |

- **What that says** (derived): instancing (the same mesh once) could leave about 830 / 350 still draws, 46 - 53 %
  fewer; precombining (all still geometry of one shader and texture merged) about 245 / 120, 84 % fewer - in the
  harbour (1 550 - 245) x 2.6 us = about 3.4 ms a frame at the very most. That floor ignores what keeps draws apart in
  a real precombine: the cells (a merge stays within a cell or a block of cells), the lights chosen per geometry (up
  to eight in the one pass), alpha and decals, LOD and the culler (a merged draw is culled whole). So the reachable
  gain lies between instancing's ~1.8 ms and the floor's 3.4 ms, nearer to which is not measured.

- **The actor shadows' receiver filter acts on nothing as played now** (measured 2026-11-30, Market District, runs
  obng-profile-market/20261130-195339 without, -195651 with `ActorShadowReceiverMaxGap=256`): "AddGeometry 175 463
  calls, 175 463 for other lights; left out 0" - no call for an actor shadow light reached the filter's entry in 448
  frames. The 1.5 ms derived from L3's census of 2026-11-12 is not there to take with this route; why no actor
  shadow light reaches 0x007D5790 now (ActorShadowEvery=4, the one pass, the Windows shadow counts) was not read.
  The two runs' frame times differ by the crowd (standing 6.95 against 9.24 ms) and say nothing about the filter.
- **Within a cell and a light set** (OBNG.dll 0707b045, runs obng-profile-anvil-harbour/20261130-204804 and
  obng-profile-market/20261130-205116; the cell from the draw's translation on the 4096-unit grid, the lights an
  order-free hash of the shader property's light list):

  | a frame | Anvil's harbour (night) | Market District (noon) |
  |---|---:|---:|
  | still draws | 1 604 - 1 623 | 694 - 708 |
  | distinct meshes (instancing's floor) | 821 - 830 | 325 - 335 |
  | (shader, texture) pairs | 241 - 243 | 111 - 113 |
  | the same within one cell | 475 - 481 | 197 - 200 |
  | the same within one cell and one set of lights | 861 - 869 | 256 - 258 |

- **Derived**: a precombine that keeps each geometry's lights (merging only what lies in one cell under the same
  lights) leaves about 865 draws in the harbour - as many as instancing's 830 - and 258 in the market (63 % fewer):
  (1 615 - 865) x 2.6 us = about 2.0 ms in the harbour, (705 - 258) x 2.6 = 1.2 ms in the market. The harbour at night
  is split by its lanterns; only lighting that no longer hangs on the geometry (a light list per pixel or per tile)
  would reach the cells' floor of 480 (about 3.0 ms). Instancing reaches about the same as the light-keeping
  precombine (2.0 / 1.0 ms) if each instance carries its own lights (V1), keeps the culler per object and builds no
  merged meshes at a cell's load - the cheaper road to the same gain.
