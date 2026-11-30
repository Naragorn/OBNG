# An NPC's wander: the frame's one decision, the furniture search, a choice that never gets its path

What the high process's wander package does each frame for every actor on it, why one actor can stop all the others
in Anvil's harbour, and the two routes OBNG has for it. Marks as in AGENTS.md: read, measured, derived, guessed,
unverified. Names are tes4decomp-public's (`re/tes4decomp-public`, OR PDB names), addresses 1.2.0416's; every
offset used by a route was read in the bytes with dumpbin as well. Where it sits in the actor's frame:
`knowledge/actor-frame-map.md`. The cost measured in the harbour: `docs/performance-backlog.md` row 19.

## The frame's one wander decision (2026-11-30, read)

- **Read.** `HighProcess::bWanderStarted`, the byte 0x00B3B935: cleared once a frame at the start of the high
  actors' loop `ProcessLists::UpdateHighList` 0x00677EC0 (`W [0x00B3B935] = 0` at 0x00677ECD), set by the first
  actor of the frame that takes a wander decision in `HighProcess::ProcessWander` 0x006384B0. Every actor that would
  decide after it returns without doing so (the furniture branch at 0x00638881: `cmp byte [0x00B3B935],0; jne
  0x006397A8`; the decomp's other wander branches, ~9769, ~9814, ~9854, the same way - not read in the bytes).
- **Read.** Before that test the wander searches for furniture within 500 units (0x00446B90 at 0x0063910A with the
  callback 0x0062EAA0) for every actor whose timer has run out, decision or not. `[Route] WanderSearch=2` leaves out
  the searches after the frame's decision (WanderSearchLogic.h; measured: 7 - 8 searches a frame, 0.35 - 0.40 ms, in
  the harbour).

## The furniture branch: a choice that is never dropped (2026-11-30, read)

The branch (0x006387F1 .. 0x006388DE; the decomp's `HighProcess.cpp` around line 9587):

- **Read.** With the movement complete (`bCompleteMovement`, the byte `+0xD0` tested at 0x006387F1), the sit state (`+0x11D`, the getter
  0x0064B090 at vtable `+0x36C`) 0, a chosen furniture `pCurrentFurniture` (`+0x120`) and the actor farther than 60
  units (the double 60.0 at 0x00A2FCC8) from `FurnitureMarker.Position` (`+0x128`, three floats): if the frame's
  decision is taken, return; else take it (`mov byte [0x00B3B935],1` at 0x0063888E) and call `SetupPathFinding`
  through vtable `+0x3DC` (`call edx` at 0x006388D0, back at 0x006388D2) with the actor, the marker's position, the
  furniture's cell and worldspace. `test al,al; je 0x006397A8`: a false return returns from the wander.
- **Read.** Nothing on that path clears `pCurrentFurniture`. For a wander package with a location radius of 60 or more
  `bSkipTimer` is set and the 20 s acquire timer (`fEvaluateAquireTimer`, which would end the movement and restart the
  package) is never run down (decomp ~9547 .. 9585; not read in the bytes).
- **Derived.** An actor whose path to its chosen furniture never comes takes the frame's decision in every frame for
  as long as it stays in the high list, and every wandering actor after it in the loop stands. This is the actor the
  harbour's measurements showed: 7 - 8 actors a frame all after the decision, in every frame.
- **Read (decomp, `MiddleHighProcess::SetupPathFinding` 0x0064CD60, ~3161).** With `bUseBackgroundPathing` the call
  queues the request (`PathBuilder::BuildPathForActor` 0x006836E0) and asks for the answer
  (`PathBuilder::CheckPathForActor` 0x00682820): false while it is pending; once it is finished, true for a good path,
  else `InitiateMovementBlockedPackage` and false - the next frame queues a fresh one. With a path system already
  there and the destination in the same space it extends the path and returns true. **Unverified:** which of
  "pending for ever" and "fails, asked again, fails" happens in the harbour; `[Route] WanderGiveUp=1` counts the false
  returns but does not tell the two apart.
- **Read.** The game's own reset of a choice, when the actor is at the marker but cannot sit (`!SitOrSleep`, vtable
  `+0x1B4`, 0x006388E0 .. 0x00638935): `FurnitureMarker.SetHeading(0.0f)` (0x006FAEE0, it stores the word
  `+0x134`), `cNumber` `+0x136` = 0, `Position` = `NiPoint3::ZERO` (0x00B3F9A8), then
  `SetSitSleepState(actor, 0, null, 0x7F)` (vtable `+0x370`, 0x00654D00), whose last writes are the sit state
  `+0x11D`, `pCurrentFurniture` `+0x120` and its index `+0x124`.
- **Derived (decomp).** For an actor already at sit state 0, the rest of `SetSitSleepState` changes nothing: the
  physics count moves only on a change to or from sitting / sleeping, the two bones it shows are shown on a standing
  actor (**unverified** in the game), and `SetLooking(GetAngleX())` (0x0065A650) clamps a pitch the actor already has.
- **Derived (decomp).** A marker is reserved on the furniture (`SetMarkerUsed(.., 1)`) only when the actor sits
  (`SitOrSleep` 0x00650030, MiddleHighProcess.cpp ~4304), at a load and in travel; the wander's choice
  (`GetClosestFreeSitMarker`, ~9779) reserves nothing, so dropping a choice before arrival leaks no reservation.

## Which table: HighProcess's, not MiddleHighProcess's (2026-11-30, read)

- **Read.** HighProcess's vtable is 0x00A71814 (the locator 0x00AC39B4 before it names `.?AVHighProcess@@`; the
  constructors 0x00628EE0 / 0x00634A30 write it; OBVR's `GameAddresses.h` has it from the RTTI too); its `+0x3DC` slot
  is 0x00A71BF0. MiddleHighProcess's is 0x00A72684 (`.?AVMiddleHighProcess@@`), its `+0x3DC` slot 0x00A72A60. Both
  slots hold 0x0064CD60 (`ret 18h` at 0x0064CDA8 and 0x0064CFAB: `this` in ECX, six dwords on the stack). The brief of
  2026-11-30 had the two tables the other way round; the bytes decide.

## `[Route] WanderGiveUp` (2026-11-30, built, not measured)

- HighProcess's slot 0x00A71BF0 holds a wrapper (`bool __fastcall`, `ret 18h` in the compiled code) that calls
  0x0064CD60 unchanged and acts only when it returns to 0x006388D2 (and the bytes 0x006388CE .. 0x006388D9 are the
  game's). Class B: the actor drops a furniture choice it could not reach; the game keeps it for ever.
- `1` counts per actor and piece of furniture the false returns in a table of 32 runs (no allocation; the run seen
  longest ago is reused); a run breaks on a true, on another piece, or on a gap over 1 s, and one longer than 3 s is
  logged once and kept. `2` drops the choice at the first false past 3 s: the marker as the reset above leaves it,
  `pCurrentFurniture` 0 and the index 0x7F, the sit state checked to be 0 first; the wander has returned and decides
  anew the next frame. `3` takes the summary's windows in turn as 1 and 2.
- **Derived (decomp ~9740 .. 9790), unverified in the game:** what the actor does after the drop. Its wander timer
  `fDelayTimer` is set only when a path starts, so it is still run out and the actor searches again the next frame
  it gets the decision; the chair it dropped went into its ring of the last four objects (`pArraylastFourObjects`,
  `+0x1BC .. +0x1C8`) when it was chosen, and the search passes over the ring, so it takes another piece or a random
  point. Should that one be unreachable too, the route lets it go again after 3 s - the slot is then held for 3 s a
  choice instead of for ever.
- **Guessed:** the 3 s limit (a background path normally answers within frames - **unverified** in this build) and
  the 1 s gap (a stuck actor asks every frame).
- The log lines (OBNG's log): `Route wander give-up: on (<rule>, the limit 3.0 s) - ...` at the start, per actor
  `Route: wander give-up - actor <ref> (base <base>) has had no path to its furniture <ref> for <s> s (<n> tries);
  kept` (1) or `... gives up its furniture <ref> after <s> s (<n> tries) without a path` (2), and per summary window
  `Route: wander give-up (<rule>) - <x> path setups a frame at the furniture branch, <y> of them false; <a> runs past
  the 3.0 s limit, <b> choices given up; <c> actors stuck now, the longest run now <s> s, since the start <s> s`.

## What a modern engine does instead

- One decision a frame across all actors is a 2006 budget; a modern AI scheduler gives each agent a slice on its own
  timer (or a job), so one agent cannot starve the rest. A path request that fails or stays pending is a state the
  agent's behaviour handles - a timeout and a new goal - not a retry every frame (**unverified** against a named
  engine: no source looked at for this file).

## Who holds the decision in Anvil's harbour (measured 2026-11-30 17:33, Linux)

Run obng-profile-anvil-harbour/20261130-173255 (Nadi's harbour save at night as played, the Windows mod list, 90 Hz,
OBNG.dll a6fa9871 with `[Route] WanderGiveUp=1` and the path setups counted by the address they return to):
**not the furniture branch** - 0 path setups at 0x006388D2 in every window - but the outdoor random point: exactly
1.00 path setup a frame returning to 0x00639599, every one of them true, in every summary window, while 8.0 wander
searches a frame came after the frame's decision. So one actor takes the frame's decision in every frame and gets a
path every time. Derived from tes4decomp's ProcessWander (the exterior branch): after a true setup the delay is
`GetDistanceFromPoint(pointB) < 50.0 ? 0.0 : ComputeTimeTillNextWander(...)` - an actor whose random point (snapped
to the path grid by GetaPointOnThePathGrid) lies within 50 units gets the delay 0 and wanders again the next frame,
for ever. Not read yet: which actor, and whether its point lands within 50 units because the path grid's nearest
point is where it stands. Each of those setups is a path request to the PathBuilder thread every frame, which is also
what makes the process manager ask for its millisecond of sleep every frame (`[Route] DeferredSleep`, backlog).
WanderGiveUp as built (the furniture branch) does nothing here.

### The holder named, and the fix measured (2026-11-30 17:54 - 18:04, Linux)

- Run obng-profile-anvil-harbour/20261130-175402 (OBNG.dll 5465e94c, the actor and its distance logged at the outdoor
  point): 439 - 450 of 450 setups a window with the actor within 50 units, every time actor **0004E9A8,
  HorseSaleWhiteAnvilRef** (base 0001F11B HorseWhite, the white horse for sale at Anvil's stable), **0.0 units** from
  its point. Its point is where it stands; the delay 0 brings it back the next frame.
- `[Route] WanderNearDelay=1` (OBNG.dll 5885f0a7, class C: the two jumps take the normal delay, WanderNearDelayLogic.h)
  against 0, the same build, one run each (175829 off, 180142 on): path setups at 0x00639599 1.00 a frame -> 0.00;
  wander searches after the frame's decision 8.0 a frame -> 0 (nobody waits for the decision any more: the eight
  wanderers that stood got theirs); the update standing 2.70 -> 2.51 ms at the median, the work 7.13 -> 6.77 ms; the
  walk on the quay 3.71 % -> 0.76 % late beats; the head turns 2.02 -> 1.83 %. One run a side; the AI's choices differ
  between runs.
- Behaviour: the horse waits a normal wander delay where it re-wandered every frame; the actors that had stood for
  want of the decision wander again. Nadi's look open.
