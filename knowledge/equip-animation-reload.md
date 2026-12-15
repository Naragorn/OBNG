# An equip that reloads the actor's animation targets (the bow case)

Found 2026-12-15 through the one stutter the Waterfront flight keeps with OBNG (knowledge/scripted-flights.md): a frame
every 19 s whose update takes 7 - 15 ms more. Marks as in AGENTS.md.

## What the engine does (read, tes4decomp and the EXE's entry bytes)

- `Animation::ReloadTargets(false)` 0x00473200 binds every sequence of an actor again: it clears the whole-body group,
  refills the object palette from the scene graph (`NiDefaultAVObjectPalette::ResetAndFillFromScenegraph` 0x00716690),
  takes the NiMultiTargetTransformController off the root, deactivates all sequences and then calls, for every
  sequence but "__TempBlendSequence__", `BSAnimGroupSequence::ValidateTargetsFromPalette` 0x0049F880 (one palette
  lookup by name for every tag) and `NiControllerSequence::ResolveTransformInterpolators` 0x006C8220 (a second lookup
  for every transform tag, the target's controller found by RTTI, its place in the multi-target controller found by
  a walk over the targets).
- `Actor::ReloadTargets` 0x005E13D0 calls it for the actor's animation (both of the player's, and the horse's).
- It has 14 callers. Two of them make the bow case cost double:
  - `TESObjectREFR::RemoveWeapon` 0x004DC5B0 ends with `ReloadTargets(false)` when the actor's current weapon is a bow
    (the bow's own nodes leave the scene graph).
  - `Actor::AddWornItem` 0x005F3140, for a weapon: it notes whether the current weapon is a bow, unequips it
    (`UnEquipObject` 0x005F2E70 -> RemoveWornItem -> RemoveWorn -> RemoveWeapon, the reload above) and then calls
    `ReloadTargets(false)` itself. Derived: the second reload binds against the scene graph the first one saw, unless
    the unequip took more off the actor after RemoveWeapon returned.
- `Script::EquipItemFunction` 0x005162B0 (the script command EquipItem) calls `Actor::EquipObject` 0x005FAEA0 only
  when the item is not worn yet.

## Who asks for it every 19 s (read in the plugin, measured)

The Unofficial Oblivion Patch's quest script `UOPAOEScript` sets `fQuestDelayTime` to 19 and, outside combat and
outside the Shivering Isles, moves a caster to the player and casts one of six area spells. Their script effect
`UOPGuardBowAOEScript` (form 0x0100B425 in the plugin) runs on every actor hit: a living guard who has a fine steel
or a silver bow equipped and is not in combat gets `UnequipItem Arrow3Silver`, `EquipItem WeapSilverLongSword` and
ten shields' `EquipItem`. It is the patch's fix for city guards carrying bows instead of swords.

## Measured (the Waterfront flight with OBNG.dll 40845074, probes on; runs `obng-profile-ic-waterfront-quiet/20261215-12*`)

- `[Probe] ScriptRuns=3` (run 20261215-120622): script 0500B425 at 8.65, 46.64, 65.65, 65.66 and 84.65 s of the
  flight, 6.4 - 8.2 ms a run, each on another guard (5D110712, 03003223, 5D110713, 00009C5B, 5D110717). No other
  script run of 3 ms or more in the flight.
- The stack samples of the long steps (`[Probe] HitchWatchFrom=2`, run 20261215-120038): every sample inside the long
  update stands under EquipItemFunction -> Actor::EquipObject -> AddWornItem, in ReloadTargets - first below
  RemoveWeapon, then below AddWornItem itself.
- Timed (`[Timed]` lines on the functions above, run 20261215-121201), a guard's switch from bow to sword:

  | | calls | ms |
  | --- | --- | --- |
  | the script's run | 1 | 6.9 - 9.8 |
  | Actor::EquipObject | 10 | 6.7 - 7.2 |
  | Actor::AddWornItem | 1 | 6.7 - 7.2 |
  | Actor::ReloadTargets | 2 | 6.6 - 7.2 (3.3 - 3.8 each) |
  | ResolveTransformInterpolators | 580 | 3.6 - 4.0 |
  | ValidateTargetsFromPalette | 580 | 2.8 - 3.0 |
  | the palette's refill | 2 | under 0.1 each |

  A guard has 290 sequences; one reload is 290 x (4.9 us of Validate + 6.2 us of Resolve). At 46.4 s two guards are
  switched in one frame: 13.1 ms of equip, the frame's update 14.5 ms against 1.9 ms - with 6.8 - 8.7 ms of drawing
  the frame is over two beats of 11.1 ms and takes three.
- The time is inside ProcessLists::UpdateProcessLists 0x00678510 but in none of its low, middle low and middle high
  lists, the dead actors' removal, the temp effects or the detection (run 20261215-115240, together under 1 ms in
  those frames): the scripted effect runs from the high actors' update.

## What it means for players (derived)

Every game with the Unofficial Oblivion Patch pays about 7 ms, once, for each guard with a bow who comes within the
spell's reach outside combat, on a 19 s beat. In VR at 90 Hz that is a late frame; two guards on one beat, or one
on top of a full frame, is a frame of three beats. Any other switch away from a bow costs the same two reloads; an
equip that does not involve a bow has one reload or none.

## For a modern engine

A sequence's targets are bound when the sequence is first played on a skeleton, or kept as indices into the
skeleton's bone table that a changed attachment does not invalidate. Binding 290 sequences by name, twice, because
one attachment left the skeleton is the cost of name-keyed bindings without a dirty mark.

## `[Route] EquipReloadOnce` (class B, built 2026-12-15, accepted, on for players)

plugin/src/EquipReloadOnce.cpp, src/engine/animation/EquipReloadOnceLogic.h, tests/EquipReloadOnceLogicTest.cpp. Entry
detours on Actor::AddWornItem 0x005F3140 and Animation::ReloadTargets 0x00473200. Inside an AddWornItem call the
route takes, right after each reload(false), a print of what the reload works on - the animation object's 0xDC bytes,
the manager's sequence pointers, and every object of the palette's scene with its name, walked as the palette's fill
0x007165B0 walks it - and leaves a further reload(false) of the same animation out when the print taken right before
it is the same. A reload that stores the targets (true), one outside an AddWornItem call and one whose print cannot
be taken always run. 1 routes, 2 runs every reload and counts the redundant ones that changed the print.

Measured in the Waterfront flight, the build with the route against the same build with it off (md5 c13d3e40, the
release's sources plus the route; quiet machine, profile `performance`, the player INI, VR, no probes; runs listed in
`artifacts/release/reload-once-runs.txt`), flown in turn:

| | frames a second | stutters | longest frame | the update on the 19 s beat (8.2, 46.2, 65.2, 84.2 s) |
| --- | --- | --- | --- | --- |
| off | 89.6, 89.4 | 2, 1 | 33.3 ms, 33.3 ms | 12.0, 15.6, 9.5, 8.5 ms and 11.7, 16.1, 9.2, 8.7 ms |
| on | 89.6, 89.3 | 0, 0 | 22.2 ms, 22.2 ms | 8.9, 9.0, 5.9, 5.5 ms and 7.4, 6.3, 9.2, 5.6 ms |

- The stutter at 46.2 s is in both flights without the route and in neither with it. The frames on the beat still
  take two beats with the route: one reload of 3.4 ms is left.
- With the timed probes (runs 20261215-122159 check, -122527 routed): a guard's switch 6.5 - 6.8 ms with both
  reloads, 3.3 - 3.4 ms with one; at 46.2 s the AI update 15.2 against 8.3 ms. Check mode: 5 reloads the route would
  leave out, 0 changed the print; 0 prints that could not be taken. Routed: 5 run, 5 left out in every flight.
- Not checked: what the guards look like after the switch (the flights make no picture of them). The check compares
  what a reload works on, not what the sequences then play.

### The build with it, deployed (2026-12-15, OBNG.dll md5 21498992 in both games)

As played (the Windows OBNG.ini with `EquipReloadOnce=1`; runs in `artifacts/release/deployed-20261215-runs.txt`):

- The Waterfront flight in VR, two flights: 89.5 and 89.6 frames a second, one stutter each - at 12.1 s, the grid
  attach inside a frame of heavy drawing that comes in about every second flight (knowledge/scripted-flights.md);
  none at 46 s. Flat: 272 and 275 frames a second, no stutter (longest 19.3 and 23.1 ms; `gh` ran beside the first).
- The Imperial City flight: 88.6 frames a second, no stutter, longest 22.2 ms.
- The market, the new build against the one before it (40845074, from the backup), four runs each in turn: stutters
  in the counted stretches 6, 0, 0, 0 against 0, 2, 2, 0; the update's median while looking round 3.11, 2.56, 2.47,
  2.63 ms against 2.58, 2.68, 2.74, 2.63 ms. The route left 8 to 13 reloads out a run. Derived: no difference between
  the builds; the market itself varies that day (the release's runs of 2026-12-11 had no stutter). Two long steps of
  an old-build run stand in ProcessLists::SendActorsYellAlarm under HighProcess::CallforHelp (`[Probe] HitchWatch`,
  run 20261215-132751); what the six stutters of the first new-build run were is unverified (no probe in that run).
- No crash in fourteen runs with the route on.

## What is left to take out (not built)

| | what | gain | cost and risk |
| --- | --- | --- | --- |
| b | bind a sequence when it is activated instead of at the reload (class B) | the one reload left, 3.4 ms a switch | medium to large: needs the sequences' activation and destruction hooked, and every reader of a sequence's targets outside activation found first |
