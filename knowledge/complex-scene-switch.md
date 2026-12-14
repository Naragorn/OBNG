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
  AiFormulas::GetActorDispositiontoTarget 0x00546260) gain about 1.1 samples a frame from 0 to 100 walkers.
- M, not valid as a gain: with the byte set every frame and every place reading it, 190 walkers took 28.5 ms and 100
  a steady 22 ms (`crowd-cx-keep`, 17:59) - but DisableExcessDeadActors took the walkers that were down out of the
  world (92 placed were 65 ten seconds later), and from about 17:58 another game ran on the machine.
- M, by kind of reader (2026-12-14 18:53 to 20:05, the quiet machine, 15 runs of `perf-crowd.txt` to the end, one
  run a setting unless more are named; frame means in ms at 50 / 100 / 200 walkers; Walkers at 4810a53 sets the byte
  every frame and points the readers of every kind that is off at a byte never set; the whole table with the runs'
  names in Walkers' `docs/walkers-spec.md`, "What the cuts gain"):
  - byte never set, three runs: 22.1 / 23.3 / 33.8, 22.2 / 27.4 / 43.8, 22.3 / 41.5 / 58.1.
  - the AI readers alone 21.6 / 22.3 / 33.6; the three CombatController readers alone 17.2 / 29.8 / 35.9.
  - **the quick simulation's readers alone (0x00605734, 0x0065B95A, the projectiles', the tracking limit): 18.4 /
    37.5 / 112.0.** Against the combat-only run the 200-walker phase has +41 ms a frame in 0x007D5F80 (the light's
    geometry list Remove, `shadow-light-list-remove.md`) and +19 ms in capsule contacts and the solver (0x008D0290,
    0x008FA180, 0x00921A40, 0x0094FEF0). D: with one controller step a frame the crowd stands in one heap (spacing
    not read). Every run with these readers on is the slowest of its count (51.6 to 112 ms at 200).
  - AI and the eight seen and heard kinds: 12.0 / 22.3 / 35.0; every kind: 12.0 / 22.4 / 51.6. The scene pass is
    about a millisecond shorter with them (4.2 to 4.3 ms against 5.2 to 6.1 at 50 walkers), which shows only where
    the frame stands at the edge of the headset's beat (50 walkers: 90 frames a second with, 45 without).
    AI with the shadows' reader 15.6 / 25.9 / 39.6, with the fade distances' 22.3 / 36.5 / 45.3, with the other six
    16.0 / 22.3 / 33.7.
  - D: outside the quick simulation no kind moves a 100- or 200-walker frame beyond the spread, and the spread
    follows the spot's own fight (24 to 30 other actors stand there, some cast frost at the walkers: 16 to 199
    deaths a run), above all the same list Remove: 0.02, 3.97 and 12.63 ms a frame in the three runs with the byte
    never set, 0.00 where the Effects readers are on (no casting art's light) - the heap of the every-kind run
    included.
  - Not measured: the avoid boxes' byte alone (two runs ended early - one silent end, one crash, both unexplained
    and not tied to the byte by anything shown).
  - The crash (Walkers' run `perf-horde/q-avoid-2/perf-crowd/20261214-195102-slot1`, as 100 more walkers were
    placed; read by the OBNG session the same evening): eip 0 with 0x0077AD25 on the stack's top. Nothing is
    patched there (R: 0x0077AD1C is `8B 06 8B 50 04 8B CE FF D2`, the game's own bytes): it is the texture
    prepare's first use of a texture's renderer data, `data->GetWidth()` through vtable slot 1
    (NiDX9TextureManager::PrepareTextureForRendering 0x0077AC90, T). The texture handed in is 0x1604F86F, an odd
    address and so no object; its +0x24 read F1C98400, whose first word 03292EAC is no vtable of the EXE and holds
    0 in slot 1. The caller chain (R the return addresses, T the names): OBNG's RouteDrawSkinned ->
    Lighting30Shader::SetupRenderingPass 0x007FB400 -> NiD3DShader::SetupRenderingPass -> NiD3DPass's stage setup
    0x0075FDFF -> NiD3DTextureStage::ConfigureStage -> ApplyTexture 0x007721E0, for a skinned NiTriShape with a
    Lighting30ShaderProperty; the stage's texture is written for each draw from the property's
    GetDiffuseTexture(0) / GetNormalTexture(0) (T, Lighting30Shader.cpp). D: the bad pointer comes out of the
    drawn body part's texture array, not out of the prepare. D: [Route] TextureLockSkip took its way without the
    lock (edi is a stack address, not the lock) and is not the cause - the game's own way reads the same +0x24
    under the lock and makes the same call. U: who left the bad pointer in the property. No run under OBNG's
    `artifacts/shadow` or `artifacts/release` has this stack top (grep over every OBVR.log, 2026-12-14).
    The last model event before it (Walkers' log of the run, told by its session): a person-looking walker
    FF001244 (NPC record 2B000945) placed on a dead bandit, killed as soon as its model stood, then the 100
    creature walkers. Walkers itself touches no texture, property or texture array and starts no thread (its
    session's grep). So the freshly built NPC body is the first suspect (U that it is the shape drawn): its body
    textures come through 0x0052D2C0, which Blockhead hooks and which [Route] BodyTexturePremake also calls on the
    loader's thread (`BodyTexturePremakeLogic.h`). If it comes again: the same scenario with BodyTexturePremake=0,
    and the property's texture array read at the crash.
- Walkers ships the feature off since (`[Crowd] ComplexScene=0`) and never makes the quick simulation's readers see
  the byte.

## For a modern engine

A crowd's cost is budgeted per system, each with its own level of detail by distance and by how many are in view,
not one global flag: AI perception by time slice and spatial grid, physics by sleeping and simplified proxies,
audio by voice limit and priority, shadows by caster importance. The one flag here ties quality cuts the player
sees (shadows, fade distance, water) to bookkeeping nobody sees (the spectator events), and removes the dead from
a battle - fine for Bruma's script, wrong for anything else that wants only the cheap part. Measured here: the
cheap part is worth nothing by itself in a crowd of walkers, and the quick simulation costs more than all of it saves.
