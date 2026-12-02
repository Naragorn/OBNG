# What the decompiled source makes possible (spec, 2026-12-02)

`re/tes4decomp-public/` holds Oblivion.exe 1.2.0416 as reconstructed C++ with real names (AGENTS.md, "Reading
Oblivion.exe"). This spec lists what it lets OBNG, OBVR and Oblivion Walkers build, with cost, gain and the model to
use. Nadi asked for it on 2026-12-02 ("alle diese in eine spec").

## Rules that stay

- **Read only.** No code from tes4decomp goes into OBNG, OBVR or Walkers. It has no licence and derives from
  Bethesda's and Havok's code.
- **The bytes are the evidence.** A finding from the source is checked against the shipped instructions
  (`re/export/rea-all`, objdump of Oblivion.exe, md5 `cdd2f0c5eff198d4f26b7b5b54ce4930`) before it goes into a
  header or a rebuild. Where the two disagree, the instructions win.
- **The source says nothing about cost.** Every lever is measured before it is built and after (AGENTS.md,
  "Performance").
- **Building on the source** (compiling the EXE from it) is Nadi's decision, once it is clear the repository stays up.
- OBNG does not edit OBVR or Walkers. The items for them are proposals their own sessions pick up.

## What it changes in the work

1. **Algorithms are read, not guessed from profiles.** A loop that grows with n x m shows in the source at once; a
   profile shows it only in a scene that triggers it. First case: `BSShaderAccumulator::RenderAlphaGeometry`
   0x007ACF40 walks the whole particle pass list for every sorted blended geometry - 2.6 ms a frame in the heavy
   headings of Anvil's harbour with Walkers' crowd (perf, run obng-profile-anvil-harbour/20261202-124406), read and
   understood in minutes. Rebuilt as `[Route] AlphaGeometryIndex` (class A, built 2026-12-02, gate pending).
2. **Side effects are known before a rebuild.** Which fields a function writes and who reads them is in the source:
   rebuilds get cheaper and safer, and the read/write map that decides what may run on another thread is a reading
   job, not a probing one.
3. **Engine bugs are visible.** First case: the same function takes the same item again for ever when its shade
   property's type is -1 (0x007AD01B -> 0x007AD137 with the item unchanged); it never happens in a running game, but
   such paths are the candidates for hangs and crashes.
4. **Profiles carry names.** A link map made from `re/symbols/tes4decomp.csv` names Oblivion.exe's functions in
   `tools/re/perf-pass.py --map` (knowledge/render-thread-hardware-profile.md).

## The levers

### OBNG

| # | Lever | Gain | Cost | Model | First step |
|---|---|---|---|---|---|
| N1 | **Audit for loops of n x m** in everything that runs every frame: the render (accumulation, pass lists, alpha, shadows), the cull walk, the process manager's AI update, the Havok glue. Agents read; every find is measured, then rebuilt as class A with a verify mode | one find so far: 2.6 ms in heavy frames; how many more is open | medium: reading in several rounds, then small to medium per find | reading: Sonnet 5.5 medium; judging and building: Opus 5.5 high | list the per-frame call trees from the profiles (perf with names), read them in that order |
| N2 | **Pack geometry ahead of its first draw**, in the slack before OBVR's pose wait (about 4 ms a frame on Linux): the first look in a new direction costs 29 - 42 ms (Linux, with Walkers) and 13.7 - 55 ms (Windows, OBVR-run-logs/2026-12-01-turn), with msvcrt, kernel32, DXVK and `NiDX9Renderer::PackGeometryBuffer` in those frames | the single long frames, which stutter most in the headset | medium | Opus 5.5 high | perf on the passes over 25 ms (`perf-pass.py --min-ms 25`) to name the packing path; read what it needs from the source |
| N3 | **One draw for both eyes** (backlog lever b): the source shows every place the engine sets a view-dependent constant, the largest unknown so far | about a quarter of the scene pass (derived 2026-11-25) | large | Opus 5.5 xhigh | the list of view-dependent constant writes, read |
| N4 | **Crash and hang candidates**: the 534 functions tes4decomp marks as differing, and paths like the endless item above, checked against the crash logs | stability | small a find | Sonnet 5.5 high | match the crash captures (OBVR-run-logs/2026-11-29-crash) to source paths |

### OBVR (proposals for the OBVR session)

| # | Lever | Gain | Cost | Model |
|---|---|---|---|---|
| V1 | **Hands and arms fixed at the root**: the engine's order of animation, bone update and IK (NiControllerManager, the update passes). If OBVR sets its hand pose at the wrong place in that order, the arms flicker or trail. OBNG's part is being measured on Nadi's replay of 2026-12-01 21:53 (the culler hid no near skinned draw in 25 windows, run obng-hand-flicker-replay/20261202-124046) | Nadi's hand flicker (guessed) | medium | Opus 5.5 high |
| V2 | **Menus by the tiles' real rectangles**: the UI's Tile system is in the source; the laser hits what is drawn, not an estimate | fewer missed clicks | small to medium | Sonnet 5.5 high |
| V3 | **Physics through the engine's Havok glue** (bhk classes, the character controller): grabbing, weapon collision and throwing over the engine's own paths | sturdier grabbing | medium to large | Opus 5.5 high |

### Oblivion Walkers (proposals for the Walkers session)

| # | Lever | Gain | Cost | Model |
|---|---|---|---|---|
| W1 | **The engine's own AI**: packages, PathBuilder, the process levels (high / mid / low). Walkers steered through the engine's mechanisms, and far walkers kept at a lower level | less CPU with large crowds, fewer special cases | medium | Opus 5.5 medium |
| W2 | **A spawn's cost**: FaceGen, the body build, the animation setup (OBNG measured them: 0x0052D2C0, 0x004E3490; knowledge/npc-arrival.md); the source shows what a walker really needs of them | fewer hitches when walkers spawn | medium | Opus 5.5 medium |

### All

| # | Lever | Gain | Cost | State |
|---|---|---|---|---|
| A1 | **The EXE built from the source** (a modern compiler, later x64 and threads) | possibly the largest of all | huge, and the licence | Nadi's decision; not to be started without it |

## Order

1. N1, the audit: the first find was larger than any lever of the days before it, and each find is a class A rebuild
   with a clear gate.
2. V1 for the OBVR session, once OBNG's runs say whether OBNG plays a part in the hand flicker.
3. N2 after the AlphaGeometryIndex gate, as the cause of the single long frames.
4. W1 offered to the Walkers session; it decides.
