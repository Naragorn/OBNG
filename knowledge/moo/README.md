# Maskar's Oblivion Overhaul 5.0.7 on Oblivion Remastered

Phase 0, 2026-12-20. OBNG starting revision `8bd6550`. The report, tables and generator
share one commit. **Read** denotes local file or upstream source evidence. **Derived**
denotes static counts, matches or inferences from that evidence. **Unverified** denotes
runtime behaviour, proposed engineering work or estimates. No game was run or changed.

## Decision

**Derived.** Treat this as a runtime port with a separate presentation and asset project.
The installed master matches and every direct function name resolves. The stock extender
cannot execute the main quest as supplied. Start with two real functions and prove the
runtime boundary before budgeting a full port. Rewriting 1,899 scripts individually would
duplicate a great deal of shared work.

**Derived.** [Command inventory](commands.csv), [dependency matrix](matrix.csv) and
[coverage by implementation order](coverage.csv) are the decision tables. Counts are
distinct script opcodes from 0x1000 upwards unless a column says sites. A site is a
static occurrence, including optional and potentially dead branches. No frequency,
latency or in-game compatibility follows from these counts.

| Source | Used opcodes | Present in target tables | Absent | SCPT sites |
|---|---:|---:|---:|---:|
| Original game | 170 | 170 | 0 | 5,111 |
| Classic OBSE / xOBSE | 442 | 16 | 426 | 27,501 |
| MenuQue | 4 | 0 | 4 | 22 |
| NorthernUI controller path | 2 | 0 | 2 | 2 |
| Total | 618 | 186 | 432 | 32,636 |

**Derived.** 1,780 of 1,899 SCPT records directly contain at least one absent opcode.
Even the 119 without a missing slot include 68 function blocks. A registration says
nothing about expression parsing, return types, object identity, save/load or UI behaviour.
The 432 include two compiler-inserted helpers and the two optional controller commands.
They are a backlog for the observed bytecode, neither a minimum to start a new game nor
an estimate of how many independent C++ implementations are needed.

## Where startup fails

**Read.** Form IDs below are file-local to this ESP. `MOOScript` 01000ED4 starts its
GameMode block with `GetGameLoaded` 14E7. On load it uses `Call` 1883 to enter
`MOOGetGameLoadedFunctionScript` 01000ED5. Both commands are absent. The main script
also needs `IsAnimGroupPlaying` 16C1. Its source is 85,327 bytes. The XXXX field
at body offset 529 supplies the real SCTX length even though the next 16-bit length is
zero. Ignoring it loses all 13 calls here and 350 array declarations. The corrected
SCPT count is 6,124 calls. There are 366 array_var and 273 string_var tokens across
the scanned sources.

**Read.** The load function returns early for a reported OBSE major below 21, or 21
with revision below 4. OBSE64 exposes 1438 but reports 6. Revision 16B7 and
`IsPluginInstalled` 15BE are absent. The next check returns if
`OBSE_Kyoma_MenuQue` is missing. Initialization calls the UI path, checks leveled
data, attempts to run the main INI from Data or Data/ini and returns if neither exists.
The function itself contains 24 absent opcodes and 107 calls. Faking a version or
plugin flag cannot supply the subsequent behaviour.

**Derived.** Selected scopes from the [matrix](matrix.csv) follow every direct Call
recursively, including both sides of branches. Each row counts its roots once.
Rows overlap. A callback registration does not invoke its handler. Event callbacks and
INI-driven quest stages therefore have separate rows. The load row is a potential
dependency set, not a trace of a particular boot.

| Starting point | Scripts incl. callees | Distinct commands | Absent |
|---|---:|---:|---:|
| Main quest MOOScript | 1,008 | 440 | 311 |
| Load function | 481 | 274 | 198 |
| 29 INI stage targets | 32 | 23 | 18 |
| 32 event and menu callback targets | 524 | 344 | 227 |
| MOOCompanionScript | 114 | 166 | 114 |
| MOOCraftScript | 28 | 66 | 48 |
| MOOTameScript | 19 | 78 | 52 |
| MOOMenuScript | 25 | 98 | 65 |
| OnHit callback | 79 | 117 | 73 |
| All script attachments, embedded fragments and callbacks | 1,925 | 615 | 429 |

**Derived.** The last row seeds SCRI and SCIT references, all embedded fragments
and all statically registered callbacks. The three extra opcodes in the full scan are
162C FactionHasSpecialCombat, 164A SetActorValueC and 1974 GetAVForBaseActorC.
Dynamic script reassignment and optional paths make it unsafe to classify the 46 scripts
outside that row as dead. The matrix includes all 16 quest-type scripts, attachments
by record type, each callback and each configured stage target.

## Work by subsystem

**Derived.** The workstream column in [commands.csv](commands.csv) assigns one
primary owner per absent slot using the xOBSE implementation file and explicit exceptions
in `report.py`. The categories are planning choices. The first group has the best
prospects for reuse across engines, even though its bindings need game state.

| Workstream | Slots | First behaviour to prove |
|---|---:|---|
| Runtime | 37 | Nested functions, arrays, strings, short-circuit evaluation, loop context, plugin/version checks |
| Script and engine integration | 20 | Script locals, form lookup, load events, callbacks, batch files and runtime script compilation |
| Actors, AI and factions | 109 | Actor values, packages, services, animation state and creature templates |
| Inventory, forms and leveled lists | 107 | List changes, ownership, instances, CloneForm, equipment and persistence |
| World and physics | 56 | Reference iteration, loaded cells, path nodes, weather and Update3D |
| Magic and active effects | 52 | Mutating spell effects, visuals and lifetime of summoned references |
| Other engine access | 18 | Quest text and state, settings, names, model paths and sound |
| UI and input | 27 | Menu selection and traits, input text, messages and control events |
| MenuQue | 4 | Menu events, XML injection, generic windows, map door lookup |
| Controller integration | 2 | NorthernUI detection and button state |

**Derived.** The 37 runtime slots account for 19,027 SCPT sites, including 8,192
Let, 6,124 Call and 678 SetFunctionValue sites. Adding them to the 186 present
slots covers the direct opcode sets of 822 scripts, falling to 534 when every callee
must also be covered. Adding integration and items next raises the latter number to
923. [Coverage](coverage.csv) repeatedly removes callers of uncovered scripts until
the remaining set is closed. This deliberately excludes event delivery, loading,
asset availability, block types and data dependencies. It cannot certify playability.

**Read.** MenuQue slots in the installed classic log under MenuQue.dll match
25E4 InsertXML (1 site), 26B2 ShowGenericMenu (9), 26B6 SetMenuEventHandler (10)
and 26C0 GetWorldMapDoor (2). The ten registrations span mouse-over, open and click
on 1002, 1008, 1023 and 1037. See 016417FA and 01784F73. The 24 gameplay
registrations in 014BF476 include a health-damage option and a LootMenu-dependent
event. Some include reference or object filters. Test ordering and repeated loads.
**Derived.** In 017939F7 the two remaining operands 28D5 and 28D0 align in order
with XXNIsGamepadConnected and XXNIsGamepadKeyPressed. Their caller tests
MOO.controllersupport, set from NorthernUI.dll detection. This attribution uses
MOO source and bytecode. Independent NorthernUI registration and behaviour are
**unverified**. A loader still needs a policy for parsing unused branches.

## Data beyond SCPT

**Read / derived.** All 1,899 SCPT records have SCTX and SCDA. There are 1,839
object, 44 magic and 16 quest headers. The 1,740 Function or _Function definitions
overlap these header classes. All begin with block type 7 in SCDA. 28 scripts have no
counted command, including 11 with only the four-byte script header.
[Scripts A](scripts-1.csv) and [scripts B](scripts-2.csv) are sorted by editor ID
and split at 950 rows. Each row carries the bytecode length, distinct absent count,
hex opcode counts, unique direct target FormIDs and unmatched source tokens.
The [72 additional fragments](embedded.csv) comprise 41 INFO and 31 QUST results,
adding 72 Call, 33 GetSelf and one SetFactionRank site without adding a new opcode.
There are 6,196 total Call sites to 1,678 distinct named targets. All targets and all
callbacks have corresponding SCRO references within their own fragment.

**Read / derived.** [Conditions](conditions.csv) cover 779 CTDA records using 31
distinct condition indices, including nine outside the 170 regular vanilla commands.
All have a nonzero Remastered condition pointer. These use a different handler from
ordinary execution. For instance 104F GetQuestVariable has 129 conditions and
condition VA 0x1468CB120. Test these separately.

**Read / derived.** 52 RunBatchScript sites resolve by basename to the [24 installed
INIs](batch.csv). They contain 8,244 set lines, 2,123 SetStage calls spanning
[29 of 31 result stages](stages.csv), 2,051 sv_Construct and 884 GetFormFromMod
tokens. The latter two overlap set lines. Two other bare tokens are recorded in
batch.csv. These files are local settings. Lookup success, optional mods, the seven
RunScriptLine sites and generated strings are **unverified**. A compatible runtime
must support text execution even when the ESP supplies compiled code.

**Read / derived.** The only MAST entry is Oblivion.esm. Classic and Remastered
masters have identical SHA-256 `a26e21ea8c3041f8737ffb3a266129dedb7f8a88590625ecfecd5eb7f66b4a70`.
Of 3,634 distinct zero-index SCRO IDs, 3,633 exist there. The exception 00000014
is consistent with Player in 01235F51. [Master overlap](masters.csv) shows
1,579 IDs also occur in AltarESPMain.esp, including 263 cells, 158 NPCs and
112 creatures. This is a review list by type. No field-level conflict or winning
load order is established. FormIDs in other fields and dynamically computed references
are outside this comparison.

**Read / derived.** The [four BSA directories](archives.csv) total 2,786,852,776
bytes on disk and 11,085 entries, including 3,234 NIF, 2,358 KF, 4,194 DDS and
five XML files. This is an upper inventory, including stray files. No conversion was
attempted. 33 CloneForm sites in 23 scripts, 56 Update3D sites in 29 and three
SetPlayerSkeletonPath sites make visual synchronization a separate feasibility test.
See [Altar pairing](../altar-pairing.md), especially 0x146586690 and 0x146554BD9.
A successful script return alone cannot establish that a new actor is visible,
animated and still present after reload.

## Reuse and target entry points

**Read.** [xOBSE 99930e1](https://github.com/llde/xOBSE/tree/99930e168e73843f412dcd3fdfae8a04f4d3bbad/obse/obse)
provides the reference semantics. CommandTable.cpp 1110–1166 locates the classic
table at 0x00B0C8C0 and replaces an unused block with Function. ScriptTokens.cpp
639–648 reads the command reference and opcode. ExpressionEvaluator.cpp, ArrayVar.cpp,
StringVar.cpp and FunctionScripts.cpp are useful behavioural references. FunctionScripts.cpp
346 and 444 create engine event lists. ArrayVar.cpp 1620 represents an array handle
through a UInt32 cast. EventManager.cpp 146–160 embeds classic vtables and code
addresses. InternalSerialization.cpp and Serialization.cpp need review alongside
form remapping. **Derived.** Separate VM data, typed 32-bit handles and game adapters.
Keep native pointers out of script state. No 64-bit build of these sources was proven.
[OBNG's cell script walk](../cell-script-pass.md) at 0x004402F0 and 0x004CB8C0
explains classic scheduling. Its addresses and the OBVR harness do not establish a
Remastered runtime or a working Remastered test runner.

**Read.** [OBSE64 09bdc61](https://github.com/ianpatt/obse64/tree/09bdc6155032c19045feba876886465de0c71743/obse64)
0.2.2 alpha, GameScript.cpp and GameScript.h give the command table, parameter
reader candidate 0x146630750 and default parser candidate 0x14694B810. The installed
EXE's lookup at 0x146948CA0 checks index 0x171 at 0x146948CC8, references
0x148FBA4A0 at 0x146948CD3 and computes an 80-byte stride. All 369 classic
name, alias and opcode tuples agree in the two EXEs. Remastered adds 1171
SelectCharacterArchetype. All 170 used vanilla slots have nonzero execute pointers in
[commands.csv](commands.csv), for example 0x146A13550 PlaceAtMe, 0x146A1B570
SetStage and 0x146A0CDB0 GetItemCount. These VAs apply only to the pinned PE.
Intermediate engine methods for the missing adapters remain **unverified**.

**Read / derived.** The 78 registrations in OBSE64 CommandTable.cpp match the
classic prefix through 144D. Only 16 appear in MOO. GetOBSEVersion already fails
the semantic gate. Check PrintToConsole too. MOO uses %n and %z while the target
Commands_Console.cpp forwards a format and nine numeric arguments. Hooks_Script.cpp
477–485 builds and locks the table. The public PluginAPI.h exposes messaging and
trampolines but no RegisterCommand or co-save API. Resolve this with upstream or
a separately implemented host interface before assuming a normal plugin can register
the missing slots. A private implementation must preserve opcode numbers and block
dispatch. **Unverified.** No competing third-party runtime or editor converter was
tested, and no integration agreement is assumed.

**Read.** [OBSE64's license](https://github.com/ianpatt/obse64/blob/09bdc6155032c19045feba876886465de0c71743/LICENSE)
identifies PluginAPI.h separately. Its [readme](https://github.com/ianpatt/obse64/blob/09bdc6155032c19045feba876886465de0c71743/obse64_readme.txt)
directs extenders to plugins and declines modified releases. [xOBSE's README](https://github.com/llde/xOBSE/blob/99930e168e73843f412dcd3fdfae8a04f4d3bbad/README.md)
discourages independent opcode changes and describes contributions. **Unverified.**
No right to redistribute copied engine, mod or extender code is assumed. The tables
contain derived metadata. The generator reads local inputs and does not bundle them.

## Effort and a first decision point

**Unverified planning model.** One experienced engineer, five engineering days per
week, one pinned Steam build, new games and subsequent saves on that build, existing
tools, no obligation to import classic saves, support unrelated plugins or recreate
assets by hand. Assume access to a viable registration path and a working batch
conversion pipeline after the initial investigations. The counts inform scope.
There are no measured rates for a successful port.

| Incremental work | Person-weeks | Acceptance evidence |
|---|---:|---|
| Registration, function dispatch, vertical pilot | 4–8 | Same inputs and outputs on classic and Remastered |
| Remaining VM, arrays, strings and persistent state | 8–14 | Nested calls, lifetimes, failed lookup, round-trip saves and reordered forms |
| Integration, batch scripts, events | 6–14 | Actual stage updates, filtered callbacks once after repeated loads |
| 342 engine slots across five workstreams | 17–51 | Compare grouped adapters against original state changes |
| UI, MenuQue and controller paths | 5–12 | Inventory, barter, map, spell menu, text input and optional controller |
| Asset pipeline and presentation | 8–24 | Visible cloned actor, equipment and animation across cell change and reload |
| End-to-end and regression work | 6–14 | Initialization, combat, crafting, quests and save cycles |
| Total rounded | 54–137 | Roughly 13–32 full-time months |

**Unverified.** The engine line assumes a blended 0.25–0.75 day per slot after sharing
accessors across command families. Every further 0.25 day adds about 17 weeks.
This is a sensitivity model, not a confidence interval. Unavailable runtime hooks,
manual animation work, additional game builds or unresolved permissions could invalidate
the upper end. The previous 6–12 month estimate is too optimistic for full parity
under these assumptions. Re-estimate after the first real bindings and one asset sample.

**Derived pilot choice / unverified results.** Use 0151BF49
MOOOutpostCheckTileEmptyToSidesFunctionScript and 0151BF4A
MOOOutpostCheckTileEmptyFunctionScript from the local ESP with seeded dungeonmap
and dungeonmapevent arrays. Their complete direct graph has only 1767 ar_Size, 1769
eval, 1883 Call and 1884 SetFunctionValue. Include Function block 7, ordinary
control flow, argument passing and access to quest locals. Compare both direction
groups, out-of-bounds, two free tiles, first tile occupied, second occupied and
event-only occupation. Check return values and whether the second call was skipped.
Do not start a full command port until original bytecode executes in the target.
Next, test one generated creature with gear, Update3D and save/reload on both sides.
If presentation fails, investigate pairing before expanding command coverage.

## Method and reproduction

**Read / derived.** The two installed MOO ESPs have SHA-256
`705bff0d1c2405bb25a2b22201741ce6412ff97d9c452a5fa71dd82e14d98297`.
The generator pins this ESP, both EXEs, both masters, AltarESPMain.esp and the two
command registration source files by hash. Use the exact source revisions linked
above for aliases and modules. Keep a classic obse.log containing the MenuQue
registration block (local run reports xOBSE 22.13 and MenuQue 0x10). Inputs are
read-only. Use an empty output folder for comparison.

```bash
g="$HOME/.local/share/Steam/steamapps/common/Oblivion"
python3 -m unittest discover -s tools/re/moo
python3 tools/re/moo/report.py --game "$g" \
  --remastered "$g Remastered/OblivionRemastered/Binaries/Win64/OblivionRemastered-Win64-Shipping.exe" \
  --xobse /tmp/moo-xobse --obse64 /tmp/moo-obse64 --out /tmp/moo-recheck
```

**Read / derived.** The classic instruction reader 0x00516830 reads a word at
0x00516851 and tests for a reference prefix at 0x0051685B. The analyzer walks
statement lengths and detects candidate nested X tokens using placement, reference
count and length bounds. It compares per-script counts with source identifiers after
removing strings and comments and resolving aliases. Two xOBSE internal context
commands occur twice each without source tokens. All other detected opcodes have
matching names or aliases. The 71 excess source tokens are retained per row. They
include local names such as isfemale, MenuMode blocks and a GetSelf declaration
without a corresponding opcode. Nested-token detection is heuristic, not a complete
decompiler. The method cannot prove branch execution, detect every dynamically
constructed command or establish equivalence of registered behaviour.
