# The complex scene: the game's own switch for a battle (2026-12-14)

Found by the Oblivion Walkers session while measuring a horde's frame (its `docs/walkers-spec.md`, "A horde's frame
with OBVR, OBNG and Walkers together"). Marks as in AGENTS.md: **R** read in the shipped bytes (Steam's Oblivion.exe,
sha1 42b5268a3dc9), **T** read in `../tes4decomp-public` only (the names and what a place does), **M** measured,
**D** derived, **U** unverified.

## What it is

- The byte 0x00B333B8 is `Main::bSceneIsComplex` (T, Main.cpp; the name from Oblivion Remastered's PDB). The notes
  that carried it without a name: `actor-shadows.md` ("a request"), `frame-clock.md` (two physics steps instead of
  three), `actor-frame-map.md`, `blood-on-hits.md`.
- The script command `SetSceneIsComplex <0|1>` at 0x0050E9D0 writes it, and with it the avoid boxes' byte 0x00BA7A04
  (`bhkAvoidBox::bNoAvoidance`): `A2 B8 33 B3 00 A2 04 7A BA 00` for 1, `88 0D ..` twice for 0 (R).
- The frame 0x0040D800 clears four one-frame bytes in a row at 0x0040DBB9 (`88 1D` with bl = 0): 0x00BA7A04,
  0x00B3C089 (`PathHigh::bAllPointsReachable`, T), 0x00B3B77C (`Actor::bAllPointsVisible`, T) and, at 0x0040DBCB,
  0x00B333B8; then it calls `Script::ClearCachedValues` 0x004F5DB0 from 0x0040DBD1, runs the scripts 0x004402F0 and
  the process manager (R the bytes, T the names). So a script has to say it every frame, and what it says holds from
  the scripts of one frame to the clear of the next: the process manager and the render of that frame see it, and the
  start of the next frame (the physics step count, the fade distances, the audio update).
- xOBSE's tasks run at 0x0040F19D in the main loop, before the call of 0x0040D800 at 0x0040F270 (R the call; the hook's
  address from xOBSE's source through DeepWiki).

## Who reads it

44 places hold the address (R: every `B8 33 B3 00` in the code section): the three writers above and 41 readers.
What each reader does with it is T; the instruction before the address is R.

| reads at (address bytes) | function (T) | with the byte set (T) |
|---|---|---|
| 0x00640C9C | HighProcess::DetectActor 0x00640900 | no `GetHighestDispositionToTargets`; a verdict by "evil factions only" instead |
| 0x006412AB | HighProcess::RunDetection 0x006411E0 | the walk over the combatants left out |
| 0x0064C137 | MiddleHighProcess::EnterCombat 0x0064BBC0 | no spectator events looked up |
| 0x0067CF53 | AllSpectatorEvents::IsEventinSpectatorList 0x0067CF50 | returns at once |
| 0x005EA0AB | Actor::GetShouldAttackActor 0x005EA050 | no dispositions to the fighters, no spectator events |
| 0x004F6BE7 | the GetShouldAttack condition 0x004F6B50 | the same |
| 0x005F3B56 | Actor::GetBootWeight 0x005F3B50 | returns 5 |
| 0x006160F0, 0x0061CC86, 0x00621558 | CombatController::StopMoving, HandleStandoff, HandleDodge | the movement restrictions' distance checks left out |
| 0x0040D8B9 | the frame, `bhkWorld::SetDeltaTime(delta, complex)` | at most 2 physics steps, not 3 (`frame-clock.md`) |
| 0x00605734 | Actor::Update 0x00603CA0 | the character controller's quick simulation: one step however fast it moves (bhkCharacterController.cpp) |
| 0x0065B95A | MobileObject::InitHavok | a new controller starts with it |
| 0x0060A457, 0x0069606D, 0x006986C7, 0x0069D3F9 | the arrow's, ball's, bolt's and fog's InitHavok | the same for projectiles |
| 0x00612933 | MagicProjectile::GetProjectileTrackingLimit | `fMagicTrackingLimitComplex` |
| 0x006AF460, 0x006AF522, 0x006AF55A | AudioManager::UpdateAudio 0x006AE860 | a positioned sound's reach a quarter unless its type has bit 4; no fade back in; type 0x1000 sounds stopped |
| 0x006AF919, 0x006B084A, 0x006B0D4F, 0x006B126E | ImpactMixer: hit, equip, collision and footstep sounds | only within half of `fMaxFootstepDistance` |
| 0x00600A48 | Actor::Kill 0x006005F0 | a creature's death sound only within `fDeathSoundMaxDistance` of the player |
| 0x005E7053 | Actor::CombatVocalization 0x005E7010 | 7 of 8 left out |
| 0x004749EB | Animation::StartGroup 0x00474530 | a new group activated at once, no blend from the pose (as for an actor out of view) |
| 0x0055D313 | BSFaceGenNiNode::UpdateAllChildrenMorphData 0x0055D1B0 | the faces' expression and speech distances a quarter |
| 0x004073DC | Main::DrawWorld_UpdateOffscreenBuffers 0x004073D0 | actor shadows off: the pass bit cleared, the maps released (`actor-shadows.md`) |
| 0x0040D8DF | the frame | `fLODFadeOut{Object,Item,Actor}MultComplex` instead of the player's fade multipliers |
| 0x0049E9A9 | TESWaterSystem::UpdateWaterSystem 0x0049E880 | the water group's stencil render left out |
| 0x005EEDCB | Actor::HitMe 0x005EE760 | blood only when the player hits or is hit (`blood-on-hits.md`) |
| 0x0069DA29 | MagicHitEffect::InstantiateHitEffects | no hit effect NIF |
| 0x005EDD95, 0x00602D7B | Actor::AttachCastingArt, FinishInitLoadGame | no light with a casting art |
| 0x006785F9, 0x00678624 | ProcessLists::UpdateProcessLists 0x00678510 | the low and the middle low list not updated |
| 0x0067763F | ProcessLists::DisableExcessDeadActors 0x00677500 | with 25 actors or more: the "Complex" time and counts (game settings: 2.5 s, 3 dead, 20 actors against 10 s, 15, 20; the values U), and every dead one over the count faded and disabled at once instead of the oldest |
| 0x0061EC6D, 0x006A9189 | two debug texts | "C" or "N" |

## Measured

- M (Linux, the stand-in Dream Air at 90 Hz, DSOAL, the routes as played; Walkers' `harness/perf-crowd.txt`, run
  `crowd-1` of 2026-12-14 17:49): 100 walkers attacking the player take 27.0 ms a frame, 190 take 48.4 ms. In the
  horde at Anvil's gate (`dsoal-1`) the walk DetectActor -> IsEventinSpectatorList -> SpectatorPackage::IsEventStillActive
  0x0067CC60 -> 0x005E6CD0 is 4.2 % of the main thread's samples and a quarter of those in frames over 60 ms; the
  dispositions under CombatController::CheckAddAlly 0x00614F80 (GetDisposition 0x005EA800,
  AiFormulas::GetActorDispositiontoTarget 0x00546260) gain about 1.2 samples a frame from 0 to 100 walkers.
- M, not valid as a gain: with the byte set every frame and every place reading it, 190 walkers took 28.5 ms and 100
  a steady 22 ms (`crowd-cx-keep`, 17:59) - but DisableExcessDeadActors took the walkers that were down out of the
  world (92 placed were 65 ten seconds later), and from about 17:58 another game ran on the machine.
- Not measured: which reader carries how much. Walkers' `[Crowd]` (its `CrowdLogic.h`) sets the byte behind the
  frame's clear from 40 actors in high process and has a switch per kind of reader - the readers of a kind that is
  off are pointed at a byte that is never set; the series by kind waits for a quiet machine.

## For a modern engine

A crowd's cost is budgeted per system, each with its own level of detail by distance and by how many are in view,
not one global flag: AI perception by time slice and spatial grid, physics by sleeping and simplified proxies,
audio by voice limit and priority, shadows by caster importance. The one flag here ties quality cuts the player
sees (shadows, fade distance, water) to bookkeeping nobody sees (the spectator events), and removes the dead from
a battle - fine for Bruma's script, wrong for anything else that wants only the cheap part.
