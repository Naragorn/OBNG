# The blended geometry's draw (BSShaderAccumulator::RenderAlphaGeometry 0x007ACF40)

## What it does (read, 2026-12-02)

Called about 15 times a frame in Anvil's harbour (measured, the route's line). It draws the accumulator's sorted
blended geometry back to front (+0x28 the items, +0x2C their depths, +0x30 the current index), the fade groups
farther than each item first (+0x4C list, a group's depth +0x14), and for each item:
- no shade property: drawn at once (slot +0x84) when the render-effects byte +0x21E3 is set;
- a shade property of type -1: drawn at once outside render mode 6 - and then the same item again, for ever
  (0x007AD01B jumps to 0x007AD137 with the item unchanged); never seen in a running game;
- otherwise: the particle pass list (+0x21C0, head +0x21C4, count +0x21CC) walked from its head for the first pass
  whose geometry is the item; its shader's constants enabled (ShadowLightShader 0x007D1320 for types 1 - 5,
  Lighting30Shader 0x007FD260 for 0x1B, both maps' SortByEnabled), DrawPass 0x007A9820, RemovePos 0x007AA860, and on
  to the next item.
At the end the item list (+0x1C when set, else +0x0C) is emptied. tes4decomp's BSShaderAccumulator.cpp names the
fields; the instructions (objdump, 0x007ACF40 - 0x007AD1BD) are the evidence.

## What it costs with a crowd (measured 2026-12-02)

The walk is items x passes. In Anvil's harbour with Oblivion Walkers (DLL a38e4971 / 69708723, Mode=2) a heavy
frame lists up to 316 particle passes for 113 items a call: 57 000 walk steps a call (run
obng-profile-anvil-harbour/20261202-130846). perf on the scene passes over 12 ms (run -124406): the function 2.6 ms a
frame, 77 % of it on one instruction after the dependent load of `pass->geometry` (0x007AD066). Without Walkers
(run 20261201-112010) it was 0.05 ms a frame.

## Rebuilt with an index (`[Route] AlphaGeometryIndex`, class A, 2026-12-02)

The list indexed by geometry once a call, in the list's order; each item takes its first pass from its bucket.
- Mode 1 (both searches, the walk's pass drawn): 0 mismatches over the whole run (-130846).
- Mode 2 against the original in every second frame (run -131707): calls with over 100 passes 3.26 -> 1.96 ms and
  1.85 -> 1.02 ms in the two heavy windows (about 3 such calls a frame: derived 2.5 - 3.9 ms a frame less there),
  1 - 15 % less in the other windows (0.36 -> 0.36 ms a frame at the quietest).
- What is left of a heavy call is the drawing itself (about 100 blended passes a call). The headings -45 and -90
  still cost 11 - 15 ms of scene pass with the rebuild: the walk was a part of them, not the whole.
