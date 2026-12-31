# Repository instructions

## Quality and scope rules

- Prefer root-cause fixes over workarounds.
- Require proof where a mistake is expensive (the global CLAUDE.md, "Tests and proof: by risk", Nadi 2026-12-08); state assumptions explicitly.
- Test logic that is easy to get wrong: branch combinations, refusal paths, fallback paths. Extract it into a testable unit when that is cheap. No coverage target.
- Preserve existing behavior unless a change is explicitly intended.
- Keep changes focused and minimal.
- Do not hide unexpected failures or claim coverage that was not run.
- Code, comments, documentation, and Git commit messages must be in English.
- No giant functions or files. A new function stays at or under 100 lines and a new file at or under 1000 lines; put new logic in its own small unit (a pure logic header plus a thin caller) instead of growing a big one. Functions and files already over those limits may only shrink. (The same rule as OBVR's. OBVR enforces it with `function_sizes_test` and `tests/function-sizes.txt`; this repository has no such test yet - until it has, the rule is held by review.)

## Performance

- Build everything extremely performant, and make what already exists faster too - whatever can be optimized is optimized, new code and old (Nadi, 2026-11-13). The game runs in VR: a frame has about 11 ms for everything, and a single long frame is a stutter in the headset.
- Cost first: before writing a feature, decide what must run every frame, what once a second and what only on an event. Per frame only what has to be: no allocation, no file I/O, no console line, no lookup that can be kept, no loop over n x m.
- Measure what is claimed: an optimization that goes into a text or a release carries a number from before and one from after, under the same load; the mean and the worst frame both count. One run each is enough unless the difference is within the noise.
- Here: this is the project's purpose - profile runs under the harness with the original against the rebuilt path, the same scene and settings for both.
- Write each measured result where the project keeps its findings (the spec or the knowledge files), with the commit, so the next change can be compared against it.

## Running the harness (OBVR's)

- The harness is OBVR's runner, `../OBVR/tools/hand-script-run.py`; the rules for it live in `../OBVR/AGENTS.md` ("Running the harness on Linux") and `../OBVR/docs/hand-script-harness.md` ("Without SteamVR", "Several runs at once", "A run that measures runs alone"). Read them before a run. The short of it, since 2026-11-17:
- `--no-steamvr`: SteamVR does not have to run; OBVR loads a stand-in runtime. Its headset is the Pimax Dream Air by default (4036x3376 an eye, 72 Hz, IPD 63 mm); `--headset beyond` is the Bigscreen Beyond (2568x2568, 75 Hz) of the runs before that date.
- `--parallel` (with `--headless --no-steamvr`): the run takes a slot of its own - a mirror of the game folder and its own Proton prefix - beside the player's game and beside other runs, with no busy/free. `--plugin FILE` puts a file under test into the mirror's plugin folder (a DLL, an INI); everything else under `Data` is the player's, linked, and still needs a deploy. A deploy and a run without `--parallel` are announced with busy/free as before.
- A run that measures runs alone (Nadi, 2026-11-17): pass `--exclusive` for every load, timing or performance run - it waits until no other harness run and no other game is running and holds the others off until it ends. A scenario with `ini Performance Enabled=1` is exclusive by itself. An exclusive run fails when a game is started beside it.
- A run without SteamVR tests nothing SteamVR does itself (compositing, overlays shown, frame statistics, reprojection), and its performance numbers are not comparable with a run with SteamVR.
- Here: `--plugin <build>/OBNG.dll` (and `--plugin <its>.ini`) tests a build of OBNG in a slot without deploying it. The original-against-rebuilt comparisons are measurements: both sides `--exclusive`, the same headset and rate for both, and both with SteamVR or both without - never one of each.

## Deploying

- Every deploy goes to both games, always (Nadi, 2026-11-19): the Linux game
  (`~/.local/share/Steam/steamapps/common/Oblivion/Data/OBSE/Plugins`) and the
  Windows game (`/run/media/nadi/Programs/Steam/steamapps/common/Oblivion/Data/OBSE/Plugins`),
  the same OBNG.dll and the same INI change in both, with backups of both into
  `artifacts/backups/` first. `tools/build-plugin.sh` deploys to Linux only; copy
  to Windows in the same step. Never one game alone without saying so.

## Reading Oblivion.exe

Every function of the EXE is already decompiled in `re/export/rea-all/functions/0x<address>.c` (see `re/README.md`; on the shared disk only, not in Git). Grep it before starting a Ghidra or REA session; start one only for what the files do not answer (assembly, cross-references, data).

The whole EXE as reconstructed C++ source, with the real names, is beside it: `re/tes4decomp-public/` (a clone of https://github.com/surdno/tes4decomp-public, kept since 2026-11-30, ignored by Git; a second clone at `../tes4decomp-public/` for OBVR). A matching decompilation: by its own count 98.57 % of 1.2.0416's 37,663 functions byte-matching or proven equivalent (534 differ), and 1.2.0214, 1.1, 1.0 and the Xbox build mapped too. Class, function and global names come from Oblivion Remastered's PDB ("Name src: OR PDB"), some from Fallout New Vegas's or inferred. Every function and global carries its addresses: `grep -rn "PC1.2.1 0x<ADDRESS>" re/tes4decomp-public/src` (PC1.2.1 is 1.2.0416). Checked 2026-11-30 on eight addresses OBVR and OBNG had read: all eight there with real names (0x00446B90 TESDataHandler::EnumReferencesCloseToPoint, 0x00683420 PathBuilder::UpdateBackgroundPathing, 0x00498EE0 SleepManager::RequestSleep, 0x005EFAE0 Actor::Move, ...). Read it first for what a function does, its class layout and its fields; the rea-all files stay the evidence of the shipped bytes. Its README says the source builds a working 1.2.0416 EXE (VS2005, VS.NET 2003, DirectX SDK Oct 2005) and that x64 is possible - not built or checked here. It has no licence and is derived from Bethesda's and Havok's code: read it, never copy its code into OBNG; whether OBNG ever builds on it is Nadi's decision, once it is clear the repository stays up.

`tools/re/tes4decomp-symbols.py` turns its markers into `re/symbols/tes4decomp.csv` (27,399 names, 22,027 of them functions; 16,644 of rea-all's 21,240 function starts named), which every tool reading `re/symbols/*.csv` picks up (window-shares, pass-shares, beat-compare, pass-phase; `tools/ghidra/apply-symbols.sh` takes it as an argument), and writes `re/tes4decomp-check.md`, OBNG's and OBVR's own names at a function's start against the decomp's. Both are ignored by Git; run it again after a pull of the clone. `--lookup 0x...` names an address, inside a function too.

## What OBNG is

OBNG (Oblivion Next Generation) reverse engineers Oblivion.exe 1.2.0.416 (the
Steam GOTY build, md5 `cdd2f0c5eff198d4f26b7b5b54ce4930`, ImageBase 0x00400000)
and rebuilds its hot paths in modern C++, tested against the original, so the
game can later be routed through them. OBVR (`../OBVR`) is the VR mod and the
main source of measured engine facts; it stays a separate project.

## Evidence rules for reverse engineering

- Every claim carries one of four marks: **read** (seen in the binary, with the
  address), **measured** (seen in the running game, with the run), **derived**
  (follows from read or measured facts, say which), **unverified** (not checked).
  A claim without a mark is not a finding.
- An address goes into a header only when the disassembly of the actual binary
  and an independent source agree (xOBSE, TES Reloaded, OBVR's
  `GameAddresses.h`, or a second code path in the same binary). Say which two.
- Ghidra pseudocode is a reading aid, never the proof. When the pseudocode and
  the instructions disagree, the instructions win; say so in the finding.
- Names are proposals until a slice's refutation round confirms them. Keep the
  address next to every name, always.
- The Ghidra export under `re/export/` and the Ghidra project are local working
  copies of the binary and stay out of Git. What goes into Git is names,
  layouts, behaviour descriptions, OBNG's own code and its tests.
- A rebuilt function is **reconstructed** when its tests pass and
  **verified** only when the in-game differential check (original and rebuild
  run side by side, outputs compared) has run clean. The ledger keeps the two
  apart.
- The goal is a modernised engine, not a bit-identical one (decided
  2026-11-10). Every rebuild is one of three classes, named in its ledger
  row (the gates shortened 2026-12-08, Nadi: proof by risk, not by default):
  - **A - the same computation, faster:** one shadow run with 0 mismatches
    -> **verified**, and on for players.
  - **B - another order, or several threads:** bit-identical per unit in a
    test, then one scenario run without a crash -> **accepted**, and on for
    players.
  - **C - a different computation on purpose:** compared against an exact
    version within a stated tolerance (in the ledger row), then one scenario
    run -> **accepted**, and on for players.
  A fix for a crash whose case cannot be made to happen in a run goes on
  after one run without a crash; the ledger row says the case was not seen.
  Every route keeps its INI switch. Nadi reports what breaks in play: no
  waiting for a long session, the peer sessions' regression tests or a look
  in the headset. Say which class a rebuild is before building it.
- Every rebuild is written 64-bit clean from the first line (decided
  2026-10-30, so that each block becomes a part of a later 64-bit host without
  a rewrite): no assumption that a pointer is four bytes, engine addresses and
  engine object references only as explicit 32-bit handles (`std::uint32_t`)
  behind ports, sizes and offsets as `static_assert`ed constants, no raw
  engine pointers in the logic headers. The 32-bit engine-facing shape lives
  in the `<Name>.h` headers and the plugin, nowhere else.

## Two working copies (since 2026-12-02)

- Linux works in `~/Projects/OBNG` (btrfs), Windows in `D:\Modding\OBNG`
  (NTFS, the Games drive). They are separate clones; GitHub (`origin`) is the
  only link between them. Linux no longer builds or runs in the Windows copy:
  heavy writes through the Linux ntfs3 driver corrupted the drive's MFT
  (chkdsk 2026-12-02).
- Start of work on either side: `git pull`. End: commit and `git push`. A
  branch that the other side should see must be pushed.
- Untracked things (`artifacts/`, builds) are not shared. What the other side
  needs (a handoff, a capture's finding) goes into a committed file.
- `../OBVR` is a link to the Games drive until OBVR moves too.

## Where things live

- `knowledge/` - one file per engine topic, the long-lived findings; extend an
  existing file before starting a new one.
- `re/` - the reverse-engineering work in progress: `symbols/` (seed names
  from xOBSE and OBVR), `slices/` (one directory per worked slice with its
  manifest), `functions/` (one file per analysed function), `ledger.md`
  (state of every function touched), `export/` (Ghidra output, ignored).
- `src/engine/` - the rebuilt code, by subsystem; `tests/` - its tests, built
  32-bit with clang (`cmake -B build-tests tests -DCMAKE_CXX_COMPILER=clang++
  -DCMAKE_CXX_FLAGS=-m32`).
- `tools/ghidra/` - the headless scripts that seed names and export slices;
  `tools/workflows/` - the agent workflow that works a slice
  (`docs/re-workflow.md` is its contract).
- `docs/news.md` - how to tell every player something in the main menu without
  a release (from 0.1.6 on): `news.txt` on the branch `main`. Once pushed, all
  of them see it at their next start. It also says why another product's
  release here (Viblivion) must never be marked as the latest.

## Findings from the other projects

OBVR's and OblivionWalkers' `AGENTS.md` send engine findings here as they
come up. The same rule in reverse: when work here corrects something OBVR
relies on (an address, a layout, a cost), say so in the finding so OBVR can
pick it up; do not edit OBVR from here.
