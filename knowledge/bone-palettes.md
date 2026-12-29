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

## Four lanes for three-register bone palettes, 2026-12-29

**Read.** The 1.2.416 implementation at 0x007655F0 agrees with
NiDX9Renderer::CalculateBoneMatrices in the PC1.2.1 source. The draw
at 0x007C9288 passes three registers with a separate skin transform.
Its first compose at 0x00765820 calls NiTransform::operator* at
0x0053D7A0. The matrix and point routines at 0x007100A0 and 0x007101F0
sum the first two products before adding the third. The scale test at
0x00765828 would need one scale below 0.99 and above 1.01 to write the
normalize flag. Unordered input does not set the flag.
Skin data +0x08, bones +0x14, count +0x40, records +0x44 and their 0x4C
stride agree with 0x0072BB30. The palette uses the current world
transforms at node+0x64. Origin reads at 0x0076592B..45 agree with
OBVR's mirror work at 0x00762640.

**Measured.** The [tracking run](actor-head-tracking.md#missing-tracking-bones-2026-12-29)
on ba14607 included ten timers. In ten full one-second summaries with
50 active (284 steps, 48–49 targeting the player), 0x007655F0 averaged
766.76 calls and 0.8319 ms per step, largest one-second mean 0.9366.
Geometry preparation at 0x0077A310 averaged 3.6986 ms, program setup
at 0x0077A1F0 1.4125 ms. The timer includes palette stamp hits and
misses. Some of these costs are nested. This branch excludes
1422bd5 on the other branch. That face pack is a separate change.

**Derived.** Class A 2d2c25d. Keep the stamp, allocation, root transform
and final state call. At 0x007657FA each of three rows multiplies
three rotation components and one translation lane. Multiply rotation
by the composed scale and translation by world scale, add world position
and subtract the current origin. Preserve rotation zero signs when
adding and subtracting the translation. No transform survives this
call. Keep the original loop for other modes, modified helpers, overlap,
unexpected counts or FP modes other than 24-bit round-to-nearest.
Restore MXCSR and repeat on exceptional inputs before the first
consumer at 0x0076596A. Use integer exponent tests since a floating
comparison on a NaN could itself set an exception after restoration.

**Measured.** The native 32-bit test executes the whole preallocated
0x007655F0 with a synthetic renderer virtual. 1,800 cases per mode
compared all destination words and guards, root scratch, stamp and
normalize calls. Both the after-loop shadow and the route matched,
1,790 eligible palettes / 117,629 bones, with three exceptional replays.
Tests also covered a stamp hit, zero count, the four-register path,
per-bone root composition, FP modes, input aliasing and changed code.
200,000 transforms matched the scalar reference. The 64-bit sanitizer
build caught the NaN exception flag before its fix and passed afterward.

**Measured.** Deck, isolated 32-bit process, 30,000 calls per size
with changed manager stamp and hot inputs. Mean ns per call / largest
1,500-call block mean from PaletteRowsOracleTest with
`OBNG_PALETTE_BENCH=1`. No timing of individual maxima here.

| Bones | EXE | Route |
|---:|---:|---:|
| 8 | 418.6 / 425.5 | 238.9 / 246.9 |
| 40 | 1620.9 / 1755.9 | 590.5 / 593.0 |
| 128 | 5068.8 / 5474.0 | 1576.3 / 1611.3 |

**Measured.** Exclusive 1280x800 desktop pal_gate
20261229-025409-slot1 (DLL 23c71941ed33d5ea built at 2d2c25d,
full-rate INI 73d83567723b3444, PaletteRows=1, SoundFileCache=2,
BirdPreload=1). Across 3,009,511 eligible palettes, 28,956,557
bones, zero mismatches, unsupported calls or exceptional replays
in completed summaries. The ten marks and script finish were present.
Only the stand-in headset assertion failed with VR disabled.
[Route] PaletteRows=0 keeps the game, 1 compares after the original
loop and 2 replaces the loop for supported inputs.

**Measured.** pal_switch 20261229-030820-slot1, same exclusive script
and DLL, INI 6297c62338514a15 plus PaletteRows=2 and
PaletteRowsAlternate=1. The desktop script completed with only the
headset assertion missing. The on periods routed 1,444,378 palettes /
13,950,946 bones. No unsupported or exceptional calls. Three timers,
step 0x0040D800, palette 0x007655F0, draw 0x0070C0B0.
`pairs.py RUN return50:reverse50 PaletteRows step --also reverse50:front
--also front:rear --also rear:check50 --skip-after 3 --allow-missing-eyes
--exclude-delays`. No delayed pairs, four unpaired periods left out,
27 complete on/off pairs. 49–50 active, 47–48 targeting the player.

| Metric | Game loop | SIMD loop | Paired SE | Faster pairs |
| --- | ---: | ---: | ---: | ---: |
| Palette ms/step, mean | 0.7966 | 0.5983 | 0.0102 | 27 |
| Largest one-second palette mean | 0.9947 | 0.7341 | — | — |
| Palette calls/step, pooled | 706.64 | 707.63 | — | — |
| Draw ms/step | 15.5563 | 15.5331 | 0.1350 | 16 |
| Step ms | 34.6756 | 34.8283 | 0.3126 | 13 |
| Mean interval ms across windows | 34.7065 | 34.9056 | 0.3234 | 13 |

**Measured.** Pooled intervals, mean / p95 / p99 / max in ms,
717 of 717 over 60 Hz with the game loop, 34.5592 / 40.7580 / 43.5660 /
44.4074, and 715 of 715 with SIMD, 34.7528 / 41.3334 / 44.5449 /
76.7978. The latter peak was 5.094 s after reverse50, 38.1321 in
Swap and 38.6657 outside. The one-second summary including the peak
reported 15.164 ms in all 16,376 palette calls across 28 steps.

**Derived.** The palette timer fell 24.9% with similar call counts.
The paired interval difference (+0.1992 ms) was smaller than its
standard error. There is no demonstrated gain in frame rate.
**Unverified.** Cause of the 76.8 ms interval.

### Second paired view and example setting

**Measured.** Repeated on aa06a5a in ICArena, arena_probe
20261229-033250-slot1. Full-rate INI 6297c62338514a15, same
PaletteRows and alternate settings and timings as pal_switch, plus
ArchiveInflate=1, PathQueue=1 and Memory=1. The script ended, with
only the desktop headset check missing. 896,602 palettes / 9,513,240
bones routed, no unsupported or exceptional calls. Main four views
had 39–45 active and targeting the player. In 27 pairs, four trailing
periods left out and no delayed pairs, 25 were faster for palettes.
Calls per step were 665.67 off and 693.07 on. Mean palette time per
step fell from 0.6967 to 0.5430 ms (paired SE 0.0278), largest
one-second mean from 1.0118 to 0.7644. Mean paired interval was
30.8740 to 31.1554 ms (SE 0.5157). Pooled ms mean / p95 / p99 /
maximum 30.3755 / 37.9546 / 42.1367 / 46.5216 off and
30.6995 / 38.5452 / 42.1686 / 49.5430 on. All 821 and 803 missed
60 Hz. The earlier 76.8 ms peak did not recur here.

**Derived.** The verified class A loop cut local cost in both
locations. Select PaletteRows=2 in the repository's example player INI.
An existing configuration without the key keeps the original. No
deployment. **Unverified.** Net frame effect, including the small
increases in both paired means and both interval maxima.
