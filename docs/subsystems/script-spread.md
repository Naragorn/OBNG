# A long script over several frames (spec, 2026-12-10)

Nadi, 2026-12-10: "warum können wir die letzten stutter nicht auch noch tackeln" - and, on the answer, "ja bau den
nach der messung ... und die idee dazu in die specs". The last stutters of the flight round the Imperial City are
single script runs of a mod that take longer than a frame. This spec is the idea of pausing such a run between two
of its lines and going on with it in the next frame, what it needs to be safe, and the order of the work.

## Why (measured, knowledge/cell-change-hitches.md, "2026-12-10")

| Run | Length | How often | What it is |
|---|---:|---|---|
| Maskar's Oblivion Overhaul, containers | 12 - 16 ms | every flight, 27 s | the loot of every new container, in one loop over the loaded cells |
| Maskar's Oblivion Overhaul, outpost | 30 - 78 ms (148 ms seen in October) | 3 of about 10 flights on 2026-12-09 | a whole dungeon built in one run |

- A frame at 90 Hz has 11.1 ms; update and draw take about 9 of them here. Nothing longer than 2 ms fits without a
  missed beat, nothing longer than 13 ms without a stutter (a frame of 33.3 ms or more).
- Making the interpreter faster does not get there: the time is spread over xOBSE, the system's heap and the game's
  interpreter; the one place that held a quarter of the outpost's frame (the engine's variable walk) is answered
  from an index since Oblivion Frame Fixes 07ebcc5. The outpost would have to lose 60 %.
- The engine runs a script from its first line to its last in one call. Everything OBNG smoothed so far could be
  moved to other frames or done ahead; a running script cannot - unless its run itself is paused.

## What the engine and xOBSE do (read 2026-12-10)

- **The frame's script pass**: TES::RunScripts 0x004402F0 - a flag against re-entry, then every enabled quest's
  script (TESQuest::RunScript 0x00529AA0 -> Script::Run 0x004FBE00 -> ScriptRunner::Run 0x00517330), then the
  loaded cells' reference scripts (TESObjectCELL::RunScripts 0x004CB8C0, under the object lock 0x00B35C80), then the
  run-once list. (tes4decomp TES.cpp:3035; addresses from re/symbols/tes4decomp.csv, the instructions not yet
  checked for the two quest functions.)
- **A run**: ScriptRunner::Run loops over the script's lines - ScriptRunner::GetNextLine 0x00516830, then
  ScriptRunner::EvaluateLine 0x005169A0. Its state is in the runner object and on the C stack. A runner that is
  busy is not used again: Script::Run takes a new one, so runs nest.
- **A user function** (xOBSE `Call`; obse/obse/FunctionScripts.cpp, UserFunctionManager::Call and
  FunctionContext::Execute): a context with a new event list is pushed on the function manager's stack, the nest
  depth counted, and the function's script run through the game's Script::Run inside the caller's line. So a paused
  function has xOBSE's and the game's frames below it on the C stack.
- **xOBSE's state while scripts run** (obse/obse/ThreadLocal.h): the top expression evaluator, the function manager
  and the loop manager are per thread, through TlsGetValue - shared by every fiber of the thread - and each is a
  stack. They stay right as long as whatever runs in between has ended before the paused run goes on.
- **The cell scan** (GetFirstRef / GetNextRef; obse/obse/Commands_MiscReference.cpp, CellScan): one record a
  calling script, holding `prev`, a pointer to the entry of a cell's reference list that was returned last, and the
  cell's pointer. MOO's container loop is such a scan. A reference list that changes, or a cell that leaves,
  between two GetNextRef calls leaves that pointer dangling.

## The idea

The frame's script pass runs on a fiber of the main thread (CreateFiber / SwitchToFiber; same thread, so the same
thread id, the same TLS, the same locks' owner). A hook between two lines - at ScriptRunner::GetNextLine's entry -
looks at the clock: when the pass has had its budget for this frame and the line belongs to a quest's script, the
fiber switches back, and the frame goes on as if the pass had returned. In the next frame the pass's call switches
into the fiber again, and the script goes on at its next line. When the pass returns on the fiber, the fiber rests
until the next frame's pass.

Rules that make this the same game, only later:

1. **No script runs while one is paused.** The paused pass holds the quests and cells that have not had their turn;
   they run when it goes on. Any other run (a spell's script, an activation, a dialogue result, an xOBSE event
   handler, the console) first lets the paused pass run to its end, without a budget. So neither xOBSE nor a mod
   ever sees two runs interleaved; they only see the world a few frames older between two lines.
2. **Only a quest's script is paused.** A reference's script runs under the object lock; a pause there would hold
   the lock over frames against the loader's thread.
3. **The paused pass ends before the world changes under it:** before a cell's reference list changes on the main
   thread outside the paused run (TESObjectCELL::AddReference 0x004D35D0, RemoveReference 0x004CECD0, and whatever
   else writes the list - to be read), before the grid moves or a cell is detached, before a save and a load, and
   when the game leaves game mode (a menu, a loading screen).
4. **Floating point state is not switched** (no FIBER_FLAG_FLOAT_SWITCH): the fiber computes with the control word
   the thread has at that place of the frame, as the run does today.
5. **A budget that keeps the pause short.** While a run is paused no other script runs, so a small budget turns a
   freeze of 56 ms into scripts standing still for half a second. First value: what keeps the frame at one missed
   beat (about 6 ms), to be tuned in the flight.

Class C (a script's lines run in other frames than in the original, on purpose). `[Route] ScriptSpread`, off by
default; `ScriptSpreadBudgetMs`.

## What is not known

- Whether every writer of a cell's reference list is found (rule 3). A missed one is a crash in GetNextRef.
- How often rule 1 and rule 3 end a pause early in play: every actor that crosses a cell border and every event
  handler does. In a busy place the spread may hardly ever get through; the flight will say.
- Whether another plugin (34 OBSE plugins in Nadi's list) keeps state that a pause breaks - a hook on the script
  runner that expects a run to end in the frame it began.
- The fiber under Wine and under Windows with a crash logger's handlers, and the stack a deep `Call` chain needs.
- What a mod sees: a reference its variables name can be gone after a pause. A reference variable holds a form id
  and is looked up again on every use, so a gone one is a failed command, not a stale pointer (derived, not run).
- The save: a run paused over a save would be written half done - hence rule 3; whether xOBSE's own save step runs
  before the game's entry is to be read.

## The order of the work

1. **The spike** (branch `script-spread`, off by default): the pass on a fiber, the pause at GetNextLine, rules 1,
   2, 4, 5, and of rule 3 the grid's move, the two list functions, save, load and menu mode. A count of every
   pause, every early end and its cause. Flights with MOO: do the container run and an outpost get through spread,
   how often do they end early, does anything crash. Cost: medium to write, the risk in what is not known above.
2. **Read the rest of rule 3** (every writer of the list, the loader's thread, xOBSE's save and load hooks) and
   close what the spike's counts show.
3. **A long session** in a town, a dungeon and a fight with the route on, with Engine Crash Fixes' logs read, before
   it is thought of for players. Not for 0.1.0.

## What it is not

- Not a faster script: the same lines run, the sum of their time stays.
- Not for a reference's script or a spell's.
- Not a way round a mod that needs its run to be one frame: none is known, and rule 1 keeps the mod's own runs in
  order.
