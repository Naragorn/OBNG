# Altar single-actor experiment

These are diagnostics for the [December experiment](../../../knowledge/altar-proxy.md).
The OBNG plugin, release package and Viblivion build do not load these tools.
Use a private test copy and a disposable save. The replay changes a quest NPC
and console use can affect achievements. Keep screenshots, saves, binaries and
raw logs local.

## Check the recording without running a game

Run from the OBNG root. The C++ classifier and synthetic replay tests work
with just a C++20 compiler and Python 3.10+. The optional suites report skips
when their inputs are absent.

```bash
out=$(mktemp -d)
clang++ -std=c++20 -Wall -Wextra -Werror tools/re/altar/ObservationTest.cpp -o "$out/check"
"$out/check"
python3 -B -m unittest discover -s tools/re/altar -v
```

For the complete check use a Python environment with Unicorn 2.1.4 and set
`ALTAR_EXE` to the local shipping executable. The emulator checks the SHA-256
and reads the required pages from that file. No PE code is stored here.
`ALTAR_EVIDENCE` selects the exact recorded log pair by directory. Its regression
tests reference the original ticks and cannot be used unchanged for a new run.

```bash
export ALTAR_EXE="/path/to/OblivionRemastered-Win64-Shipping.exe"
export ALTAR_EVIDENCE="$PWD/artifacts/altar/20261220/evidence"
(cd "$ALTAR_EVIDENCE" && sha256sum --check sha256.txt)
python3 -B -m unittest discover -s tools/re/altar -v
python3 -B tools/re/altar/replay.py "$ALTAR_EVIDENCE/Harness.log" > "$out/plan.json"
cmp "$out/plan.json" "$ALTAR_EVIDENCE/plan.json"
```

## Repeat the source capture

**Measured.** The source used the [Viblivion runner](../../viblivion-run.sh)
with a fresh working directory, an invisible gamescope cursor and the shared
exclusive harness locks. Use the project's harness rules. Supply the following
values to the isolated runner. The console argument is one string.

- Use a fresh run name, 28 seconds, `SAVE=OBVRHarnessTall`,
  `VIBLIVION_PLUGINS=$PWD/tools/viblivion/official-plugins.txt` and the settings
  build listed below as `VIBLIVION_EXE`.
- Join the [source script](scene.txt) with `paste -sd ';' tools/re/altar/scene.txt`.
- Set `General:bDisplayMissingContentDialogue=0 General:iHarnessShotMethod=1`,
  `General:sHarnessShots=12,15,20,23,26 Audio:bSoundEnabled=0 Display:iMaxFPS=65`.

Run [replay.py](replay.py) on the resulting Harness.log. It checks ordered
getter output, finite coordinates, the health change, disabled flags and exit.
It emits selected commands only. An earlier attempt with named references and
`damageav` exited successfully despite invalid console input.

## Observe Remastered

Build the [sampler](Watch.cpp) separately with an x64 xwin SDK and
[OBSE64](https://github.com/ianpatt/obse64/tree/09bdc6155032c19045feba876886465de0c71743)
headers. Set `sdk` and `obse` to those roots. Check the shipping hash below
before using any hard-coded offset. The DLL itself checks the OBSE runtime
version and an opt-in file.

```bash
clang-cl --target=x86_64-pc-windows-msvc /winsysroot "$sdk" -fms-compatibility-version=19.44 \
  /std:c++20 /EHsc /MT /O2 /W4 /WX /D_CRT_SECURE_NO_WARNINGS /DNOMINMAX \
  "/I$obse/obse64" /c tools/re/altar/Watch.cpp "/Fo$out/Watch.obj"
lld-link "/winsysroot:$sdk" /dll "/out:$out/AltarWatch.dll" "$out/Watch.obj" kernel32.lib user32.lib
```

1. In a separate mirror use OBSE64 with the matching loader and core. Use a
   private prefix, no cloud saves, the game's content read-only and a separate
   nested display. Put only AltarWatch.dll in the mirror's OBSE/Plugins.
   In its Win64 working directory create an empty `AltarWatch.private` file.
   Use a new directory without an existing AltarWatch.txt. Launch via
   `obse64_loader.exe -waitforclose`. An early build crashed on report creation.
   The measured build uses an absolute path, CreateFileW with CREATE_NEW and WriteFile.
2. Load a disposable save. Run the scene command, wait for the cell, issue
   `tai` once from AI on and check that processing is off. Apply the pair,
   first and second groups from the plan. Close the console between groups.
   Camera directions 77 and 160 worked for the two views. The plan contains
   the replay steps only. Camera, AI, health reads and extra controls are manual.
3. Check `"0001FC43".getav health` before and after the single health command.
   Compare the same camera before and after hide. Run return. Repeat the three
   return coordinates with `"0001FC43".tcl` reporting collision off, then run
   the [controls](../../../knowledge/altar-proxy.md#replay-and-controls). Restore
   collision before the attack. Leave via `coc ImperialDungeon01`, return to
   Weynon, recheck health, run retire and quit without saving.

**Read.** OBSE64 GameForms.cpp and the shipping lookup at 0x1466114B0 agree.
GameObjects.h and AltarSync.h place the pair pointer at +0x38 + 0x10,
base at +0x50, position at +0x64 and cell at +0x80. See the [second checks
in the executable](../../../knowledge/altar-pairing.md). The disabled indicator
is the 0x800 bit only. The game has another check after the flag test at
0x1468C8775. The timer samples on the DataLoaded listener thread and records
at most 3,600 rows. Treat these reads as build-specific diagnostics.

Each whitespace-separated row holds tick, state, reference, base, actor cell,
player cell, actor XYZ, backlink, non-null host, active, pending, flags and
player XYZ. IDs and flags are hexadecimal. [Observation.h](Observation.h)
defines the state order from 0 to 6. A linked row establishes the three
indicators and cell match. Verify appearance independently in the captures.

## Local SHA-256 fingerprints

| File used in the run | SHA-256 |
|---|---|
| Viblivion OblivionSettings | `0bf793eed7da904d53c982470e9fb98bb6e653c6c6034fecf69b5e6016ec8177` |
| Remastered shipping EXE | `b7be7e6ebe9424f6fdf274f5e7a59372de103e043ab5b66c60e021c0c89df457` |
| AltarWatch.dll | `049af68f6cd828d1de292f9c86c8af3dc3b495a03a34d7684f8890e8045949c5` |
| Harness.log | `67f894237469fb6d00863ddb09925c27c36730d6cbadece58bb16376dcb1b07c` |
| AltarWatch.txt | `83784089dad6f0686ebc2223849858941f970b9e930f481f76e53c2f3a0e210d` |
