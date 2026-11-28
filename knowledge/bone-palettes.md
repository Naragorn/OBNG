# Bone palettes: how the renderer uploads skinned bodies, and what a crowd costs

Status: knowledge, written 2026-10-26 from OBVR (`../OBVR`: `src/render/BoneRebase.h`,
`src/render/InterfaceRenderHook.cpp` HookedSetVsConstantF, docs/performance-spec.md section 7;
the Walkers session's capture `../OblivionWalkers/artifacts/hand-script/perf-walkers-in-view/20261026-141551`
and OBVR's `artifacts/hand-script/perf-walkers-fight/20261026-145000` and `-145514`). Ghidra 12.1.4
decompilation through REA. Corrected 2026-10-30 from the perf-levers slice (instruction-level
mappings held by three skeptics each: `re/functions/0x007655F0.md`, `0x007C9140.md`, `0x0047DA70.md`).
Nothing of it is built in OBNG.

Marks: **read** = read in Oblivion.exe 1.2.0.416 (Ghidra decompiler), **measured** = measured in the game
(OBVR's hand-script harness, the render sampler), **derived** = follows from the two,
**unverified** = not checked.

## The palette builder 0x007655F0 (read; proposed `Renderer::BuildBonePalette`)

A thiscall on the renderer (`ecx` carries the renderer; `[ecx+0x8ac]` is an object whose vtable slot
+0xfc is called at the end with a flag) with **five** stack arguments, `RET 0x14` (read 2026-10-30;
the earlier "one argument" was the decompiler's): `(skin, world, rowTranslation, mode,
separateSkinToWorld)` - arg2 a 13-float transform composed into the bones, arg3 a byte that picks
the mode-4 layout and packer, arg4 the mode compared with 3 and 4 and stored at +0x24, arg5 a byte
that routes the skin-to-world matrix into the record's scratch matrix instead of every bone. The
callers (pseudocode, unverified): 0x00779710 passes `(skin, _, 0, 4, 0)`, 0x007C9230 `(skin, _, 0, 3, 1)`.
`param_1` is a skin instance record:

| Field | Meaning |
|---|---|
| +0x08 | the skin data; its +0x40 is the bone count, its +0x44 the per-bone bind transforms, 0x4c bytes each (a 3x3 rotation, a translation, a scale: thirteen floats, then the bound) |
| +0x14 | the bone node array (per bone a pointer; the node's +0x94 is its world scale) |
| +0x18 | the build stamp: the value 0x00422DE0 returns on the object at renderer+0x8B0 (read: compared for **equality** at 0x00765614, any other value rebuilds; written back from a second call at 0x00765638). That the value is a frame counter is **unverified** - OBVR's GameAddresses.h:1463 calls 0x00422DE0 the `+0x3C` niNode getter, and its body is `return [ecx+0x3C]`; what object sits at renderer+0x8B0 decides whether the stamp is a counter or an identity key. **OBVR should pick this up** (performance-spec section 7 says "frame stamp") |
| +0x1c / +0x20 / +0x24 | the palette buffer's capacity, pointer and mode; reallocated through 0x00401F00 / 0x00401F20 when the bone count grows or the mode changes |
| +0x28 | a 0x40-byte scratch transform, allocated on first use, filled by 0x00761BE0 |

Per bone the builder composes the bone's world transform with the bind transform (0x0053D7A0,
`T = node.world ∘ bind[i]`, 0x00765810; when arg5 is 0 once more with the skin's transform `U`,
0x0076585D) and writes a 4x3 row of twelve floats (read 2026-10-30, 0x007658D1-0x0076594B): the
rotation **as stored, not transposed, every entry multiplied by the composed transform's own scale
T[12]**, and floats 3, 7, 11 the translation **not scaled**, minus the global vector at
0x00B3F92C/30/34 (0.0 in the file image; its runtime writer is unverified - if it is a world-origin
rebase it matters to OBVR's BoneRebase.h). The earlier "scaled by the skin's world scale" was wrong:
no world scale of the skin is read; s is the per-bone composed scale (node scale times bind scale,
times U's scale when arg5 is 0). In mode 4 the same four values go to the packers
0x00761B60 (arg3 set) / 0x00761AE0 (arg3 clear) as `(dest, &R, &t, s)`, cdecl; mode 3 takes the
4x3 path like every mode other than 4. The buffer is reallocated only when the bone count grows past
the capacity or the mode changes (unsigned compare, 0x0076565A-0x00765660), never shrunk. The rows go to the GPU
as vertex shader constants, three float4 registers a bone, in three register classes (OBVR's
census, read from the uploads): skin shaders at c42 upward (rows on registers divisible by 3),
hair at c31 (1 mod 3), head parts - eyes, teeth, some hair - at c14 (2 mod 3). The flag handed to the
renderer slot +0xfc is **always 0 as a byte** (read 2026-10-30: the two writes of 1 at 0x0076578A and
0x0076584E need the tested scale to be below 0.99 and above 1.01 at once, NaN takes the parity
jump; the pushed dword's upper three bytes are stale stack contents). The earlier reading of a live
"non-uniform scale flag" was wrong; **OBVR should pick this up** (performance-spec section 7). What
the slot does with a flag that is always 0 is unverified.

Cost shape (derived from the loop): per bone one 0x0053D7A0 call when arg5 is set, two plus a
13-dword copy when it is not, and one x87 compare that can never change the flag; per build one
inverse (0x00718A80), two composes, two copies and, with arg5, one 0x00761BE0. The callees worth
their own slice for a bit-exact rebuild: 0x0053D7A0 (the hot compose, its x87 order decides every
palette float), the three packers 0x00761AE0/0x00761B60/0x00761BE0 and the inverse 0x00718A80.

## What a body costs the render thread (measured)

ImperialDungeon01, the Beyond at 75 Hz under Proton, dual pass (two world renders a frame), the
sampler on the render thread (about one sample a millisecond):

| | empty prison | 18 Walkers standing (AI off) | 18 Walkers fighting |
|---|---:|---:|---:|
| SetVertexShaderConstantF calls a pass | 2178 | 13222 | - |
| draws a pass | 261 | 1186 | - |
| bone rows a render (OBVR's count of replaced rows) | 616 | 5200 to 5700 | 5176 to 5264 |
| render thread inside the passes, samples a frame | 1.6 | 7.5 | 10.4 |
| of them Oblivion.exe | 1.0 | 3.6 | 4.6 |
| of them D3D9 (DXVK) | 0.3 | 0.9 | 1.1 |
| scene pass (OBVR's span, ms a pass) | 0.84 to 0.89 | 4.17 | 5.6 to 5.9 |

Derived: a Walker costs the engine itself about 0.14 ms a pass standing (the Oblivion.exe share
alone: 2.6 samples over 18 bodies and two passes) and about 290 bone rows a render; fighting adds
about 1.5 ms a pass over standing (combat AI, hit reactions, animation blending - not separated).
The engine's share is spread over the pass: palette building, shader constant uploads (0x007C9140,
below), culling (0x0047DA70, below; the sphere against a plane), the stream packer
(knowledge/skinned-vertex-streams.md).

## The light constants per draw 0x007C9140 (read 2026-10-30; proposed `UpdateLightPositionConstants`; rebuilt and verified in the emulator, 27 cases)

`__stdcall(const D3DXMATRIX* matrix, float scale, int passId, int skipAdjust)`, `RET 0x10`, no
`this`, one callee (D3DXVec3TransformCoord, D3DX9_27.DLL), three callers (0x007F6FC0, 0x007C9230,
0x007F7EE0). For each of three slots: when the record at `[0x00B45040 + 4i]` has a non-zero byte at
+0x08, the three floats at `0x00B46528 + 0x10i` are transformed as a point by the matrix, a fourth
float comes from `0x00B465A8 + 0x10i`, and - only when arg4 is 0 - either the point is multiplied
by arg2 (arg3 in 0x177..0x179) or the fourth float is divided by it (any other arg3); the four
floats are stored as one vec4 at `0x00B44FD8 + 0x10i`. A slot whose byte is 0 keeps its previous
vec4. Correction to the earlier wording: the records at 0x00B45040 are only **gated** on; the
positions come from 0x00B46528/0x00B465A8. No clock, no device call, no allocation.

Lever (derived): the output is a function of (slot flags, the two tables, the 64 bytes of the
matrix, arg2, whether arg3 is in range, arg4 != 0) plus the previous vec4 of a disabled slot - so
a per-draw cache keyed on those values is exact, under three preconditions: the x87 control word
is the same between calls (the body has no FLDCW), D3DXVec3TransformCoord is pure (unverified,
D3DX not read), and the matrix does not alias the constant block. If the matrix is the drawn
object's inverse world matrix (0x007C9230 pseudocode, unverified), the xyz part changes with every
object and only the w part (lightW, unchanged while arg4 != 0 or arg3 in range) is per-frame. The
per-draw constant setup 0x007C9230 (3320 bytes) decides the arguments and is the slice to map next;
the writers of the two tables and the uploader of 0x00B44FD8 are unknown.

## Sphere against plane 0x0047DA70 (read 2026-10-30; proposed `NiBound::WhichSide`, name unverified; rebuilt and verified in the emulator, 24 cases, plus 94 million inputs against the original bytes on a host x87 with 0 mismatches)

`__thiscall(this = sphere {centre +0x00..+0x08, radius +0x0C}; const plane* {normal +0x00..+0x08,
constant +0x0C})`, `RET 4`, no callees, no globals. Correction: the earlier "plane against sphere"
had the roles reversed - the instructions subtract `[arg]+0x0C` (0x0047DA90) and compare against
`[ECX]+0x0C` (0x0047DA9B, 0x0047DAB3), and the call sites confirm it. It computes
`d = ((n.y*c.y) + (n.x*c.x)) + n.z*c.z` in exactly that order (the decompiler's `(z + x) + y` is
wrong and can differ arbitrarily under cancellation), rounds the sum to single through [ESP+4],
subtracts the plane constant, rounds again, and returns 2 when `d <= -r` (wholly on the negative
side), 1 when `d >= r`, 0 otherwise (straddling, or NaN). A bit-exact rebuild computes in single
precision in that order; at the game's 24-bit precision control the two stores change nothing
in range, and only overflow/underflow at the stores differ from the x87 registers. Source for
that (read 2026-10-30, Intel SDM vol. 1 section 8.1.5.2 "Precision Control Field", mirror
https://xem.github.io/minix86/manual/intel-x86-and-64-manual-vol1/o_7281d5ea06a5b67a-197.html
and archive.org 325462-sdm-vol-1): "The double precision and single precision settings reduce
the size of the significand to 53 bits and 24 bits, respectively. [...] When reduced precision
is specified, the rounding of the significand value clears the unused bits on the right to
zeros. The precision-control bits only affect the results of the following floating-point
instructions: FADD, FADDP, FIADD, FSUB, FSUBP, FISUB, FSUBR, FSUBRP, FISUBR, FMUL, FMULP,
FIMUL, FDIV, FDIVP, FIDIV, FDIVR, FDIVRP, FIDIVR, and FSQRT." So the significand is single
after every FMUL/FADDP/FSUB here, the exponent keeps the register's range (the SDM reduces
only the significand), and FLD/FSTP/FCOMP are untouched by the setting: a product beyond
FLT_MAX stays finite in the register and becomes infinite at the store; one below FLT_MIN is
rounded again to a denormal at the store (derived from the quote).

Lever: the 3.8 % sit in the callers' six-plane loops, not here. 0x0070DFB0 (frustum planes at
+0x2C under the mask +0x8C; 0x0070DFD3 is a branch target inside it, not a second caller) leaves
its loop on result 2; 0x007D2EA0 (the shadow light's range test, planes at this+0x150, mask
+0x1B0) clears its return byte on 2 and **keeps looping**, still clearing mask bits on later
1-results. A batched rebuild of either must keep that difference. 0x0049CBF0 tests a single plane.

The rest of the measured cost was OBVR's own bone lock (the dual pass pairs the second render's
rows with the first render's), 2.2 to 3.8 samples a frame with eighteen bodies until 2026-10-26,
when its log was sized for crowds and indexed; it is OBVR's, not the engine's (performance-spec
section 7).

## The palette's origin, and a skin built again inside a later render (read and measured 2026-11-28, OBVR's mirror)

Source: OBVR's mirror pass (`../OBVR` branch mirror-3-1128, `docs/mirror-spec.md` 12.9 and 13.1), a
third world render a frame from a camera behind a hand mirror, after both eyes' renders.

- **The origin 0x00B3F92C/30/34 is the render's camera position (read).** Its writer is 0x00762640,
  the renderer's camera setter (vtable +0x140, slot 80): `DAT_00B3F92C = *param_1` and the next two,
  when `[this+0x6F0]` is 0 (`0x762640.c` lines 36-38). Its caller SetCameraData 0x00701970 passes
  `camera + 0x88` as `param_1` - the NiCamera's world translation (world transform at +0x64, its
  translation at +0x88) - with the camera's world axes, the frustum (+0xEC) and the port (+0x110),
  when the renderer has a frame open (`[this+0x200]` or `[this+0x204]` is 1) and the byte +0x20C is 1
  (`0x701970.c`). So every palette row built in a render is relative to that render's camera; this
  closes the "runtime writer unverified" of the table above.
- **Measured:** in the owner's run (OBVR.log 2026-11-28 12:28, log lines 9634, 9641, 9648) a
  hair-class row (c31) built inside the mirror's render sat exactly the camera's move from its row in
  the eye render (delta -34.2 -58.7 47.7 against a camera move of 34.2 58.7 -47.7): the builder ran
  again for that skin inside the third render of the frame, so the stamp at skin +0x18 did not hold
  it to one build a frame for every skin. What the stamp source `[renderer+0x8B0]+0x3C` counts stays
  **unverified**.
- **Derived, used by OBVR:** a pass that wants a skin's rows from transforms changed after the
  frame's first build turns the skin's stamp (any value but the renderer's; OBVR flips the top bit)
  before the render and again after it, so the builder makes the rows from the changed transforms in
  that render and from the original ones at the next draw. OBVR shows the player's collapsed head
  this way for its mirror only (`src/game/MirrorHead.cpp`). Not yet seen working in the game.
- **For a modern engine:** a palette is a function of the pose and the camera; store poses once a
  frame and build camera-relative palettes per view (or upload world-space palettes and subtract the
  origin in the shader), with per-view visibility masks for parts like a first-person head, instead
  of per-object stamps and hidden bits flipped between renders.

## What the skin build stamp counts (read 2026-11-28 in the EXE's bytes, OBVR's mirror stage 4)

Source: Oblivion.exe 1.2.0.416 bytes (Steam copy), decoded by hand; the decompile under
`re/export/rea-all/functions/`. OBVR `docs/mirror-spec.md` 14.2, branch mirror-4-1128.

- **Read:** 0x00777A40 is `ADD dword [ECX+0x3C],1; RET` (bytes `83 41 3C 01 C3`). Its one call in
  .text is at 0x0076262B, inside 0x00762600, right after `MOV ECX,[ESI+0x8B0]` (bytes
  `8B 8E B0 08 00 00`) - so it counts up the buffer manager's word that 0x00422DE0 returns for the
  palette builder's stamp compare (the stamp source of the table above).
- **Read:** 0x00762600 is the NiDX9Renderer vtable's slot +0x134 (the vtable at file offset 0x6880A4
  - +0x140 holds 0x00762640, the camera setter of the section above; +0x134 is the only reference to
  0x00762600). It does, when `[this+0x6F0]` is 0: device `EndScene` (device vtable +0xA8); on
  success, the add; returns 1. Slots +0x128 and +0x12C are both 0x0060D0A0 (`RET`), +0x130 is
  0x0076BE00 (the begin).
- **Read:** the scene-frame helpers that call +0x130/+0x134: 0x007D71C0 (the default group, sets
  `[renderer+0x200]`), 0x007D7280 (an offscreen frame, sets `+0x204`) - each begins only when both
  flags are 0 - and 0x007D72D0, which ends through +0x134 only when `+0x204` is 1 and `+0x200` is 0.
  RenderScene 0x0040C830 with no texture argument begins with one of the first two
  (`0x40c830.c` lines 107-120) and, with image space on, calls 0x007D72D0 at its end when either flag
  is set (lines 324-326).
- **Derived:** the stamp counts the renderer's ended scene frames, not game frames: a world render
  that begins and ends its own offscreen frame counts it up once, so a later render in the same
  game frame builds every skin again. That fits OBVR's measured hair row rebuilt in a third render
  (the section above) [M]. It would not hold while `+0x200` stays set across renders (no render ends
  a frame then): unverified on the owner's route; OBVR's mirror logs the stamp before each of its
  two passes to settle it ("skin stamp moved between the two passes in N of M frames").
- **Searched, not excluded:** one other increment of a +0x3C word in the decompile, 0x00775FA0 (a
  4096-slot bit allocator's cursor, its bits at +0x40, called from 0x007763A0), not shown to be the
  same object; a plain store to the word elsewhere was not searched for.
- **For a modern engine:** a per-view build counter tied to the graphics API's scene brackets is a
  hidden coupling (every extra EndScene rebuilds every skin); a frame-graph would key palette builds
  on (pose version, view) explicitly.
- **Measured (OBVR.log 2026-11-28 14:56, two mirror renders a frame after the eyes'):** the stamp
  stands still across a world render made inside the frame: "skin stamp 79675, renderer frames open
  1 0" before both renders of scene call 3017, 79704 before both of 3018, 79733 of 3019 (about 29
  scene-frame ends a game frame, none between the two), and 0 of 4776 frames with a change between
  them. With the default group's flag +0x200 at 1 RenderScene neither begins (0x007D7280) nor ends
  (0x007D72D0) a frame [R], so the second of two back-to-back renders draws every skin the first
  built with the first's camera-relative rows. OBVR counts the word up once before its second mirror
  render (`src/game/MirrorStampLogic.h`, docs/mirror-spec.md 15) - the engine's own add.
- **Read:** a second reader of the same stamp, 0x00767B40 (a skin's geometry pack, called from
  0x00769030): it compares the skin's +0x18 with 0x00422DE0's word, and on a difference marks the
  pack dirty (`|= 3`) and writes the word into +0x18 (`0x767b40.c` lines 77-81). So the skin's +0x18
  gates both the palette and this pack; which of the two runs first in a draw is not read.

## Unverified

- 0x00802AE0: a bound over a vertex array (16-byte vertices, a count at +0xe, min/max then centre
  and radius through vtable slots +0x9c and +0xa0 of an object looked up in the list at
  0x00B47878 or the map at 0x00B4786C); it stood on the stack under OBVR's constant hook with
  eighteen Walkers. Which object, and whether it is per skin or per particle system, is not read.
- Whether the palette builder runs once a frame for both eyes (the frame stamp says once a
  frame) or once a render: OBVR's second render re-uploads the same rows, so the upload is a
  render's, the build a frame's - derived from the stamp, not traced.
- The Windows (native D3D9) cost of the same scene: Nadi's Pimax run of 2026-10-26 had 2753 to
  6645 bone rows a frame with eighteen Walkers in sight and 22 to 23 ms frames at 90 Hz; the
  sampler was not on in that stretch.
