# OBNG - Oblivion Next Generation

Working name for a community modernisation of Oblivion.exe (2006, 1.2.0.416):
read the hot functions with Ghidra, rebuild them in C++, test them against
the original, route the game through them. Separate from [OBVR](https://github.com/Naragorn/OBVR) (VR) and from
the mods.

The binary is the Steam GOTY build, md5 `cdd2f0c5eff198d4f26b7b5b54ce4930`,
ImageBase 0x00400000. Nothing here modifies it on disk.

## For players

Download: [OBNG on Nexus Mods](https://www.nexusmods.com/oblivion/mods/56922).

OBNG.dll makes the game faster, on a normal screen and in VR with [OBVR](https://github.com/Naragorn/OBVR), which
ships it: in VR, in a crowded
town a frame takes less than half the time (Anvil's harbour with Better Cities: 17.4 ms without OBNG, 7.3 ms with
it, at a Pimax Dream Air's picture size and 90 Hz; measured 2026-11-30, `docs/nexusmods-page.md` says how). It goes
into `Data/OBSE/Plugins` as `OBNG.dll` and `OBNG.ini`; every part has a line in `OBNG.ini` and 0 switches it off.
On a normal screen it does not need OBVR; that was measured on Linux with DXVK, not yet on Windows without DXVK.

## What is here

- `knowledge/` - one file per engine topic: what was read in the EXE
  (addresses), what was measured in the game, and what a modern engine does
  instead, with sources. The long-lived findings; most come from OBVR's work.
- `re/` - the reverse-engineering work in progress: seed symbols, slices,
  one file per analysed function, the ledger. See `re/README.md`.
- `src/engine/` - the rebuilt code, by subsystem.
- `tests/` - its tests, one executable per `*Test.cpp`, built 32-bit with
  clang:

  ```
  cmake -B build-tests tests -DCMAKE_CXX_COMPILER=clang++ -DCMAKE_CXX_FLAGS=-m32 -G Ninja
  cmake --build build-tests
  ctest --test-dir build-tests --output-on-failure
  ```

- `tools/ghidra/` - headless Ghidra scripts: `import.sh` creates the project
  once, `apply-symbols.sh` seeds the names from `re/symbols/`, `export.sh`
  writes a slice's functions to `re/export/` (ignored by Git),
  `headless.sh ReferencesTo.java <addr>` finds who uses an address,
  `headless.sh CreateFunction.java <addr>` defines a function Ghidra missed.
  Needs Ghidra 12.1.4 and a JDK 21; paths in `tools/ghidra/headless.sh`.
- `tools/workflows/re-slice.js` - the agent workflow that works one slice;
  `docs/re-workflow.md` is its contract.
- `tools/difftest/` - the emulator side of the differential test: the
  original's exported bytes run in Unicorn on the image's constants, the
  results become the rebuild's expected bit patterns.
- `plugin/` - `OBNG.dll`, the [xOBSE](https://github.com/llde/xOBSE) plugin for shadow mode: the original and
  the rebuild run side by side in the game, compared bit for bit, the game
  keeps the original's result. `tools/build-plugin.sh` builds, tests and
  deploys it; `tools/shadow-run.sh` runs the scenario through OBVR's
  harness and reads `OBNG.log`. Needs clang-cl with an xwin winsysroot
  (`plugin/cmake/toolchain-linux-clang-cl.cmake`).
- `tools/release/` - a release: `measure.sh` runs the places without and with OBNG.dll, `charts.py` makes the
  numbers and charts, `make-video.py` the side-by-side films, `package.py` the archive `dist/OBNG-<version>.zip`
  (`plugin/OBNG-player.ini` shipped as `OBNG.ini`). `docs/nexusmods-page.md` is the release page's text and checklist.
- `AGENTS.md` - the rules: evidence marks, two sources per address, what
  stays out of Git.

## How a slice gets worked

The architect picks the slice and exports it, workers map each function,
three skeptics try to refute each mapping, confirmed functions are rebuilt
tests first, two reviewers try to reject each rebuild, one build runs
everything. A rebuilt function is *reconstructed* when its tests are green
and *verified* only after the in-game differential check. Details in
`docs/re-workflow.md`.
