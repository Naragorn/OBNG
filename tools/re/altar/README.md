# Altar single-actor experiment

Where the work stands and what comes next: [altar-status](../../../knowledge/altar-status.md).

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

## Live experiment

The [December 21 report](../../../knowledge/altar-live.md) covers the simultaneous
runs. This diagnostic can change game state. Keep it out of both installations.
The adapter assumes the exact shipping hash above. A matching OBSE runtime
version alone cannot check the addresses. Use the same private mirror setup
as above with a fresh prefix, no existing AltarLive files and the live DLL
alone. Keep the receiver's working path short and ASCII.

1. With the same SDK and compiler flags, substitute `Live.cpp`, `Live.obj` and
   `AltarLive.dll` in the two build commands. Check the shipping EXE first.
   Place the live DLL in the mirror's OBSE/Plugins. Set `bin` to that mirror's
   Win64 directory. Create `AltarLive.private` there before starting the game.
   It contains one fresh nonzero little-endian uint32 run ID.
2. Launch with the private OBSE loader. Load the disposable save, enter
   WeynonPrioryHouse, bring the existing actor to the player and verify the
   pair in `AltarLive.log`. Check the global AI state and use `tai` if needed.
   For F and G, use AI off, position the NPC near (340, 475), set the player
   heading to 160 and close the console. Keep both actors in this room.
3. Use a new empty source directory for each run. Prepare a private copy
   of the Viblivion runner using that directory as `run` and the OBNG root
   as `root`. Omit the cleanup of the fixed work directory and saves. Use
   1280×720 at 45 Hz, disable bFPSLog and bFPSLogFrames, set iMaxFPS to 45
   and use the same save, plugins, binary, audio and shot method as above.
   Set sHarnessShots to 11,12,13,14,15,16 and the quit time to 19 seconds.
   The receiver used a second private headless display capped at 15 Hz.
4. Send freeze. Wait for mode 2, reasons 4 and 0, linked state 6, unchanged
   binding 1 and a stationary GameHour. Start the follower **before** the
   source writes its log. Start Viblivion in another shell with the output
   of `--scene` as its console script. Keep the source and receiver running
   together. Save screenshots independently.
5. Release after the follower exits, including on failure. Close the console
   first. Verify mode 1, empty reasons and advancing GameHour. Restore AI,
   quit without saving and retain the evidence outside the game folders.

```bash
python3 -B tools/re/altar/live.py --scene > "$out/scene.txt"
python3 -B tools/re/altar/live.py "$bin" freeze
python3 -B tools/re/altar/live.py "$bin" "$LIVE_SOURCE/bin/Harness.log" > "$out/sent.txt"
python3 -B tools/re/altar/live.py "$bin" release
```

[The sender](live.py) publishes numbered files atomically using hard links
within Win64. Keep one writer. Each request is 24 bytes, little-endian
uint32 run, sequence, operation and three floats. Only XYZ is forwarded.
The file transport and nominal 100 ms timer are deliberately limited to
this short diagnostic. The follower has an 80 second deadline. After 90
seconds the receiver attempts release on its owning thread when it still
owns the controller and sees reason 4 followed by 0. A blocked thread or
additional pause can delay release. Discard the private session if the
hold cannot be cleared. Never force a different pause off.

[The receiver](Live.cpp) logs tick, mode, first two reasons, GameHour,
state, actor and player cell IDs, NPC XYZ, unchanged binding, player XYZ,
request sequence, action and requested XYZ. The row precedes dispatch.
[Actions](Live.h) are 0 reject, 1 freeze, 2 send, 3 release and 4 idle.
A release can proceed after losing the actor. A move requires the original
binding and the same room. The scope is one unbroken pairing lifetime.
A matching address after reuse would be insufficient.

### Recheck the live captures

```bash
for test in Sample Live Observation; do
  clang++ -std=c++20 -Wall -Wextra -Werror "tools/re/altar/${test}Test.cpp" -o "$out/$test"
  "$out/$test"
done
export ALTAR_LIVE="$PWD/artifacts/altar/20261221"
(cd "$ALTAR_LIVE" && sha256sum --check --quiet sha256.txt)
python3 -B -m unittest discover -s tools/re/altar -v
```

[Capture tests](test_live_capture.py) check A–G against their own source logs,
numbered requests and the last hold in each cumulative receiver log. They
include the failed floor check and both AI controls. The camera, AI console
response and health values require visual checks. The SHA-256 values below
identify the original files. The read-only Watch probe now shares its layout
reader with Live. Its earlier recording used the build at `2b57a9a`.

| Local file | SHA-256 |
|---|---|
| AltarLive.dll | `d58d720983b2171716a186616eaafd396e0500fae7f2453d3a996f95fb4a206f` |
| session.log | `faba6dcefa77894611ec024d4f694e8e2b018def62500b1ee6f85b1c8809acdb` |
| freeze-g/source/bin/Harness.log | `b4509844970758fea68f462a03f5bae7b1b683566d4e54f484c7c1089ef88032` |
| freeze-g/sent.txt | `f04be24cff65a4d53da0e156e13edbacf42111a018c0dbbf43b83dd21ce23691` |
| freeze-g/AltarLive.log | `c0186dbc576fedb7232b28f18eff62ae9de984fdfadf8b0ada7bd4223c7603c2` |

## Trace a single melee hit

See [the hit study](../../../knowledge/altar-hit.md) for addresses, capture
IDs, controls, and limits. Use the same environment as the complete checks
above, plus the installed master. No debugger or game is needed for these
checks. The unit tests with private inputs skip if their variables are absent.

```bash
export ALTAR_ESM="/path/to/OblivionRemastered/Content/Dev/ObvData/Data/Oblivion.esm"
clang++ -std=c++20 -Wall -Wextra -Werror tools/re/altar/HitSampleTest.cpp -o "$out/hit"
"$out/hit"
python3 -B -m unittest discover -s tools/re/altar -p 'test_hit*.py' -v
```

[hit.py](hit.py) executes two short, independent ranges of the hash-checked
image on synthetic objects. Delivery stops before the computation. A separate
run starts after scaling and checks the modifier write and readback. A cleanup
check counts calls with stubbed releases. [hit_gate.py](hit_gate.py) models
one outstanding decision. It does not communicate with a simulation.

For the private live diagnostic, use the live build above with
`/DALTAR_HIT` and name the DLL `AltarHit.dll`. Use it alone. The same opt-in
file and freeze/release commands apply. This build rejects movement requests.
Use the OBVR gate and runs locks for the entire game lifetime. Use a new
private game folder, prefix, display, source directory and disposable test
save. Leave installations alone. Keep the executable, plugin, captures and
logs private. Do not mix the resulting log with the earlier capture suite.

The extra row immediately before each ordinary sample starts with `hit`.
It holds tick, then generation, current HP and process AV 8 modifier for
Valen and again for Brother Piner, then Piner XYZ, Windows timer thread ID,
image base and four addresses per actor (reference, entry, host, process).
Join by tick. Generation zero means unavailable. Ignore that actor's remaining
fields, including cached addresses. HP −1 also marks a failed getter check.
The addresses only identify objects within this private process. A change or
a sampled invalid link ends an observed lifetime. A sample can miss reuse
between ticks. Only freeze a linked pair and always release after the window.

To recheck this specific capture set, set `ALTAR_HIT` to its private root.
Each `trialN` directory holds its own `AltarLive.log`, `events.txt` and
the two-row snapshots `<label>.before` and `<label>.after`. The latter
give the inclusive window ticks. Trial 4 also retains `D.used` (session
number, sampled generation and manually assigned swing number). The event
rows use monotonic nanoseconds, most recent sample tick, Linux thread ID,
hexadecimal RVA, event name and the operands listed in the study. The
capture tests use the recorded tick IDs and cannot be applied unchanged
to another launch. Keep this directory outside Git.

## Relay one live contact

Use only in the isolated lab described above. See [the follow-up
experiment](../../../knowledge/altar-hit.md#one-live-round-trip) for the
settings, addresses and limits. Both games must share the same lock
lifetime. Take a shared lock on `exclusive-gate.lock` then `runs.lock`
under `~/.local/share/obvr-harness`, close the gate and keep the runs
lock until both private wrappers and games have exited. Use exclusive
locks for any performance work. Do not mix the plugins or game directories.

* Build [Live.cpp](Live.cpp) with **only** `/DALTAR_LOOP` added to the
  original Live command. This includes the hit sampler and [LoopView.inl](LoopView.inl).
  Use a fresh nonzero session in the four-byte opt-in file.
* In an isolated source copy of Viblivion at bb00a7d, put
  `#include "LoopSource.inl"` immediately before the definition of
  `FpsUnlock::HarnessTick` in src/FpsUnlock.cpp. Add
  `altar::loop::update();` just before the local static s_iConsoleDone in
  the RUNNING branch. Add this tools directory to the include path. Compile
  that unit and relink in private storage with the matching Linux objects.
  Do not invoke the normal install or post-build commands. No changes to
  the Vulkan renderer. Start with a disposable harness save.
* Use [loop.py](loop.py) to `create(path, session)` once for AltarLoop.bin
  in that binary's working directory before launch. Open
  `with Bridge(path, session) as b` from **one** controller. The local
  little-endian Linux x86-64 channel is an eight-byte header plus 128
  single-use slots, 212 bytes each. Publish the command word last and
  wait for a matching completion sequence. Stop on timeout. No retry
  while in flight. Screenshots use the zero-based slot index.
* In WeynonPrioryHouse use `b.send(1)` to sample, then `b.send(2)` to
  reserve one ID before the actual attack. Other controls turn the player
  (4, 5, 10), retire the bindings and change cell (6, 7), request quit
  (8), position the one target (9, 11, 12, 13), let the player fall (14) or
  step after the target (15, 16). All run on the source thread. The manual setup commands are separate from hit validation.
* Freeze a linked pair as above. Read the local session, epoch and actor
  serials from AltarLive.view. Send `packet(local, key, 1)` with
  `publish_reply(win64, seq, data)`. Advance the sequence from 1 without
  gaps. Wait for event 2. Associate the exact armed packet with one input.
  At the verified retail consumer, check both live entries, references,
  host, process and current binding before omitting just the matching
  call. Retain the record's normal cleanup. Capture the nine key words,
  actual attacker and victim IDs, then each actor's HP and XYZ as eight
  floats in total. The private debugger and desktop driver stay local.
* Pass these bytes through `receive(data, key)` and submit the result
  with `b.send(3, body)`. For a decision (4, 5 or 6) publish
  `packet(local, key, status, pose, loss)` using the **original** tokens.
  A second report uses the same body, a repeated reply uses the same
  bytes at a new sequence. Release the hold before loading another room.
  Never feed a stale result back with newly sampled tokens.

AltarLive.view rows are tick, local binding (four words), packet sequence,
event (0 idle, 1 consumed without display, 2 armed, 3 dispatched), total
dispatches, swing ID, Prior Maborel generation, reply HP and immediate loss,
Prior HP and XYZ, player reference and entry addresses, player HP. A reply
field is a diagnostic sample, not the retail AV. Join to AltarLive.log by
tick. Only the supplied test cell and live, nonlethal outcomes inside the
existing volume with positive damage can display. The eight-swing session
does not recycle decisions. Start a new experiment on exhaustion.
Status 6 means the attack ran but no settled pose was obtained. It
consumes the reservation without presenting an unconfirmed transform.
Set `ALTAR_NATIVE_ESM` to the classic Oblivion.esm and `ALTAR_LOOP`
to the private round-trip evidence root to include both master checks
and the live channel, duplicate, cell and control assertions.

```bash
clang++ -std=c++14 -Wall -Wextra -Werror tools/re/altar/RoundTripTest.cpp -o "$out/round"
"$out/round"
python3 -B -m unittest discover -s tools/re/altar -p 'test_loop*.py' -v
```

The study's third run is a negative control. To reproduce it in a
separate private build of cc69565, omit only the call to `forward` in
LoopView.inl. In LoopSource.inl, at the beginning of `control`, for
operation 4 with a valid player, call the player's `StopVanityMode()`
and `SetFirstPerson(true)` before turning. Zoom into first person in
the other game. Hold one genuine contact beyond the 135-update window
and submit the next one promptly. Leave the normal builds unchanged.
The private recordings use three subdirectories named trial1 to trial3,
each with AltarLive.log, AltarLive.view, AltarLive.private, numbered
AltarLive.reply files, contact-<swing>, events.txt and source/bin
(AltarLoop.bin and Harness.log). One pair of identical, pre-arm idle
samples in trial3 shares a timer value. The check joins by row order
first and refuses conflicting samples or repeated dispatches at a tick.

### Separate the melee pose

Use the same pinned image, disposable roots, runtime checks, locks,
native first-person control build and receiver as above. Keep these
variants out of deployed builds. Add /DALTAR_POSE to /DALTAR_LOOP
for the timer sampler. This omits the transform and records only during
a valid owned hold. AltarLive.bones contains repeated little-endian
<QQQII3d> headers (tick, UE host, mesh, offset, count, root XYZ) followed
by count transforms of 12 doubles. [pose.py](pose.py) reads the active
buffer and compares normalized rotations modulo quaternion sign.
The maximum joint distance is in component space. Compare root positions
separately. Never join across a lifetime change. The sampled arrays
can change while read. The reader rechecks index, data and count,
which cannot guarantee an atomic snapshot.

For the first two comparisons use private, single-event hardware stops
with a fresh local marker at each armed decision. Match current session,
epoch, both lifetimes, reference, entry, host, target process, positive
health, freeze and cell, and check zero flag and the expected magnitude
before taking the fall-through at 0x14485DB11. Leave the data intact.
For the split at 0x144865997 check GameThread identity, target, attacker
and magnitude again. Take 0x144865A7F for the pawn only or 0x144865A19
for the listeners only. In the latter case omit the call at 0x144865AAB.
[pose_gates.py](pose_gates.py) bounds these choices in the image with
stub destinations. These are one-event lab controls.

For the isolated receiver also define /DALTAR_CUE. Keep the paired
setup and the contact observer at 0x1448527DA as in the round trip.
Do not intervene on presentation. Observe delivery at 0x1465AC32A,
the active listener at 0x1447C6758 and the push site 0x14485EBAC.
The event count in the view is a submission count. Confirm actual
playback from the listener stops and the separate pose trace.
The local payload never crosses processes. It can expire before receipt.

Set ALTAR_POSE to the private directory with trial1 to trial6 to include
[test_pose_capture.py](test_pose_capture.py). Use the same log names
as the earlier round trip, plus AltarLive.bones. Trials 1 and 4 are receiver
only. Trial 6 additionally records AltarLive.cue from the private
diagnostic build. It logs the two weak resolutions before playback,
one row per slot in the order `anim ADDRESS outer MESH meshOwner PAWN
cached CACHED ACTIVE target EXPECTED`. The checked-in receiver omits
that temporary logging. The other controls used the earlier gates
described in the findings. Build CueTest.cpp with C++20 as for HitSampleTest.cpp. Python
3.12 or later is required for math.sumprod.

## Trace a cell change

See [the cell study](../../../knowledge/altar-cell.md) for addresses, results
and limits. Same private mirror, disposable save and OBVR run lock as above. No
debugger. The plugin replaces the operand of 18 fixed call sites and seven table
entries, after it has checked every original value. Otherwise it changes nothing
and stops recording.

| Build option | Needs | Effect |
|---|---|---|
| /DALTAR_CELL | /DALTAR_HIT or /DALTAR_LOOP | writes AltarLive.cell, passes every call on |
| /DALTAR_HOLD | ALTAR_CELL | refuses a delayed release while the next change is dark |
| /DALTAR_OWN | ALTAR_CELL, ALTAR_LOOP | ends falls and blows of the bound actors in the plugin |

AltarLive.cell rows start with their kind, then the tick:

- `ready`: cell, level shown, verdict for the player, verdict for all, level
  object, +0xB9, +0xC0, +0x150, +0x1F1, +0x200, +0x210, phase, binding allowed.
  Verdict 0 ready, 1 no paired cell, 2 level, 3 link, 4 other cell, 5 floor,
  6 position, 7 still counting, 8 change not finished.
- `body`: actor, cell, active, mode, floor bits, distance, fall timer, vertical
  speed, TES position, UE root, health modifier, supported and agreeing, objects.
- `level` h, l, s, u: hidden, loaded, shown, unloaded. `change`, `detach`,
  `detached`: TES requests. `fade` a, m, b, g, o: steps of the fade, x and y: the
  delayed releases, X and Y: refused. Then hold before, hold after, phase.
- `fall`: thread, actor, entry, seconds, modifier before and after, Z. `kept` is a
  report that was not passed on. `lost`: rescue from below, Z before and after.
- `place`: thread, grant, verdict (6 taken, 1 refused).
- `glide`: Viblivion's update, verdict (see [Place.h](Place.h), 7 following), moved
  actors (1 player, 2 Valen), shown X, Y, heading of player and Valen, the same six
  from Viblivion, then both pawns' yaw in degrees. Written when something moves or
  the verdict changes. The next row shows the result.
- `act`: thread, Valen's swing, animation group, weapon out, then two digits: 1 if
  the weapon was drawn or put away, 1 if the swing was started.
- `blow`: thread, swing, 1 if the contact was sent. Swing 0 is a repeated contact.
- `hurt`: thread, blow, health it cost in Viblivion, share of the health before it,
  then two digits: 1 if the plain reaction was sent (0 for a blow on a guard), 1 if the HUD was found.
- `bar`: thread, the game's own part of the health bar, the part shown, 1 if that is
  Viblivion's, the part the widget's model holds. `hud`: 1 shown again during the
  hold, 0 hidden.
- `guard`: thread, raised guards (1 the player's, 2 Valen's), blows so far on the
  player's and on Valen's, the part stopped of the latest on each, whether its attacker
  recoiled (two digits), sent now (1 for the player's, 2 for Valen's).
- `spot`: thread, pawn, 1 if its place is Viblivion's, wanted and used UE X, Y.
- `melee`, `bash`: thread, attacker, victim, power, route (0 passed on, 1 dropped,
  2 captured), victim's modifier, hand.

Leave a cell only when the player's verdict is 0. Bind only when the last column
is 1.

```bash
clang++ -std=c++14 -Wall -Wextra -Werror tools/re/altar/SwingTest.cpp -o "$out/Swing" && "$out/Swing"
clang++ -std=c++14 -Wall -Wextra -Werror tools/re/altar/HarmTest.cpp -o "$out/Harm" && "$out/Harm"
clang++ -std=c++14 -Wall -Wextra -Werror tools/re/altar/GuardTest.cpp -o "$out/Guard" && "$out/Guard"
for t in Body Ready Own Stream Gait Place; do
  clang++ -std=c++20 -Wall -Wextra -Werror "tools/re/altar/${t}Test.cpp" -o "$out/$t" && "$out/$t"
done
python3 -B -m unittest discover -s tools/re/altar -p 'test_[cg]*.py' -v
```

test_cell.py checks the site list against `ALTAR_EXE`. `ALTAR_CELL` selects the
private recordings trial4 to trial28, `ALTAR_CELL_GATED` the tick at which the
gated rounds of trial 8 began.

### One hit without a debugger

Build with `/DALTAR_LOOP /DALTAR_CUE /DALTAR_CELL /DALTAR_OWN` and Viblivion as
in [Relay one live contact](#relay-one-live-contact). Once `create()` has made
the channel, `share(channel, win64)` gives the plugin the stream and the file for
Valen's blows under its own names. Hold the pair, then:

```python
with Bridge(channel, session) as bridge:
    relay = Relay(win64, bridge)
    relay.join()  # Remastered's pair follows Viblivion's from here on.
    result = relay.swing(attack)
```

`attack` sends one click to the private window. Hold it for about 180 ms at
15 FPS, shorter clicks were lost. The relay reserves, arms, waits for
AltarLive.contact.<swing>, submits it and publishes the reply. A miss is
reported too and uses up the swing. It never retries.

`join()` holds until the cell, one of the actors or the hold changes, or until a
frame is too far away. Then call it again. It raises if the grant was refused. For
tests operation 15 lets Viblivion's player walk to the target, 16 stops him, 18
frees Valen to fight and 19 restrains him.

### Valen's own swings

Same build. Link Viblivion with
`-Wl,--wrap=_ZN5Actor14AttackHandlingEbP15ArrowProjectilePS_`, so that
[LoopSource.inl](LoopSource.inl) sees every hit moment. After `join()` and operation
18 nothing else is needed. [Swing.h](Swing.h) holds the rules, Harness.log one line
for each decision (`Altar blow N ...`). See
[the target's own swings](../../../knowledge/altar-cell.md#the-targets-own-swings).

### The player's health and reaction

Same build, nothing else to do after `join()`. [Harm.h](Harm.h) holds the rules,
[Harm.inl](Harm.inl) the Remastered side. The bar returns to the game's own health
when the pair is released. See
[what the player lost](../../../knowledge/altar-cell.md#what-the-player-lost).

### Blows on a guard

Same build on both sides, nothing else to do after `join()`. [Guard.h](Guard.h) holds the
rules, [Guard.inl](Guard.inl) the Remastered side. For tests operation 20 lets
Viblivion's player draw his weapon and hold the block key, 21 lets go. 22 is meant to
keep Valen's guard up and 23 to lower it, 22 had no effect in trial 28. Harness.log has
one line for each blow on a guard (`Altar parry by ...`). See
[blows on a guard](../../../knowledge/altar-cell.md#blows-on-a-guard).
