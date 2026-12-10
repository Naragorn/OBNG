# Two notes on long scripts, for the authors of xOBSE and of Maskar's Oblivion Overhaul

Written 2026-12-10 for Nadi to post (an xOBSE issue, a comment on MOO's page). Everything was measured on one
install: Oblivion 1.2.0.416, xOBSE 22.13, 109 plugins, on a fast flight round the Imperial City at 90 Hz.
The details are in `knowledge/cell-change-hitches.md` and `docs/subsystems/script-spread.md`.

## For xOBSE

**Subject: a script that runs longer than a frame - what an engine plugin can and cannot do about it**

Hello. While working on stutter in Oblivion I looked at where long script frames come from and tried to spread a
long script over several frames from an engine plugin. It did not work, and I think it can only work inside xOBSE.
In case it is useful:

- With a mod that builds content in script (Maskar's Oblivion Overhaul: its loot for new containers, 12 to 16 ms in
  one frame; a generated dungeon, 30 to 150 ms in one frame) the time is spread: about a third inside xOBSE, a
  quarter in the heap under `operator new` / `delete`, the rest in the game's interpreter. There is no single hot
  spot left once the variable lookups are indexed.
- The game's own lookup of a quest variable (0x004FA110) walks the whole variable list on every read, like the
  walk in `ScriptToken::ReadFrom`. With a quest script of 3532 variables that was a quarter of the dungeon's frame.
  An index by variable id answers both.
- I ran the frame's script pass on a fiber and paused a quest script between two lines when it had used its
  budget. It ran, and the long frame was gone, but it crashed twice in fourteen sessions:
  - a script paused over a frame goes on with temporaries (strings, arrays) that the per-frame cleanup has freed;
  - `GetFirstRef` / `GetNextRef` keep a pointer to a cell's list entry between calls;
  - the executing command's context is found by thread id, so a paused script cannot be finished from inside
    another script's command.
- So a yield has to be something xOBSE itself knows about. A small form of it would already help mods: a command
  that ends the script for this frame and continues it at the same line in the next one, with xOBSE keeping that
  script's temporaries and loop state alive until it ends.

Thank you for xOBSE.

## For Maskar's Oblivion Overhaul

**Subject: two long frames from MOO's scripts, and what would shorten them**

Hello, and thank you for the mod. I measured where the game stutters while travelling fast with a large load
order. Two of the remaining long frames are MOO's:

- `MOOInitContainersDynamicExteriorFunctionScript` fills every new container of the loaded cells in one run: 12 to
  16 ms in one frame when new cells come in, and 2 to 8 ms every few seconds otherwise. At 90 Hz a frame has 11 ms.
- `MOOOutpostCreateFunctionScript` builds a whole outpost in one run: 30 to 150 ms in one frame, once for each
  outpost.

What would help, if you ever touch these:

- Do a few containers per run instead of all of them: stop after, say, five and let the next run go on. The token
  already marks which ones are done.
- Build an outpost in steps over several runs (the cell, the layout, the contents), before the entrance is placed
  in the world.
- Outside OBSE expressions the game searches MOOScript's 3532 variables from the start on every read. Reading a
  quest variable once into a local before a loop, or inside a `let` / `eval` expression, avoids most of that.

None of this is a bug in MOO; it only shows at high frame rates and in VR, where one long frame is felt.

## Reply to Maskar's answer of 2026-12-10

Thanks for looking at it. To your questions:

**What I measure with.** My own OBSE plugin, OBNG (source at github.com/Naragorn/OBNG, on Nexus soon). Two of its
log switches in `OBNG.ini` are all it takes:

- `[Probe] ScriptRuns=10` writes a line for every script run of 10 ms or more: "slow script - script 006B62D3 on
  ... took 14.2 ms". That is where the container numbers come from.
- `[Probe] HitchWatch=30` samples the main thread during every frame step of 30 ms or more and writes where the
  game stood. That is how I saw what the time inside a long script run is spent on.

I can send you a build if you want to try it before the release.

**The containers.** You are right that it is small in normal play. My test is a fast flight round the Imperial
City (much faster than a horse), so many cells come in at once: there the run took 12 to 16 ms. Between cell
changes it was 2 to 8 ms every few seconds. On foot I would not expect anyone to notice it at 60 fps; at 90 Hz in
VR a frame has 11 ms, so a 14 ms run is one dropped frame.

**The outposts.** Yes, once per outpost, and that is fine for most players. In VR the 30 to 150 ms is a visible
hitch at the moment the outpost is placed, so splitting the levels' build over a few frames would remove it.

**The 3532 variables.** Not the start-up work in GetGameLoaded - doing that up front is right. I mean reads during
play. MOOScript (the quest script, 000ED4) has 3532 variables. Each time any script reads or writes one of them
as `MOO.someVariable`, the game looks the variable up by walking the quest's variable list from its start until
the index matches (the function at 0x004FA110 in Oblivion.exe 1.2.0.416). For a variable far down the list that
is thousands of steps for one read. In the frame that built an outpost, a quarter of the samples were inside that
walk. xOBSE's own lookup for expressions walks the same list.

**let / eval - I was wrong there.** You are right that `let` is slower than `set`, and since xOBSE walks the same
list, an expression does not avoid the walk. Please ignore that part of my note.

**What I meant with a local.** Only this: when a loop reads the same quest variable on every pass, read it once
before the loop.

    ; every pass looks MOO.outpostWidth up in the list of 3532
    while x < MOO.outpostWidth
        ...
        set x to x + 1
    loop

    ; one lookup, then a local of the function script (a short list)
    set width to MOO.outpostWidth
    while x < width
        ...
        set x to x + 1
    loop

It only pays in loops with many passes, like the tunnel diggers. (`MOO.outpostWidth` is a made-up name for the
example.)

My Frame Fixes plugin will answer these lookups from an index in its next version, but that only helps players who
install it. A change in the script helps everyone who plays MOO.
