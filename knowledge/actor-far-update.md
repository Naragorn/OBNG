# The far actors' whole update ([Route] ActorFarWhole): what it may sum

Status: one finding, 2026-12-19. The route's design is in src/engine/scene/ActorFarUpdateLogic.h and
ActorFarGlideLogic.h; its measurements in docs/performance-backlog.md.

## A ridden horse leapt at the dismount (read and measured 2026-12-19, fixed in 0.1.2)

A player's report for 0.1.1: when the player or an NPC gets off a horse, rider and horse jump forward a short
distance; `ActorFarWhole=0` stops it. Nadi's own ride of 2026-12-07 on Windows had the same and worse: the horse moved
about 6350 units along its heading in one step at the dismount and the game began a load that never ended (OBVR
docs/riding-reins-spec.md 9.1; unexplained there until now).

**Read.** The route hooks Actor::Update 0x00603CA0 and acts on the high loop's call only (time 0, the high process).
A ridden horse is not updated by that call: its rider's update calls it with the frame's seconds (tes4decomp
PlayerCharacter.cpp `pHorse->Update(afDelta)`, HighProcess.cpp `apActor->GetHorse()->Update(appTimer.GetSeconds())`),
which the hook passes through without a look at the actor's entry. The animation's update 0x00476D10 still came by
every frame and its steps were summed into the entry. At the first high-loop call after the ride `Decide` saw more
than one frame since the last run and took that for calls it had left out itself: the update ran with up to half a
second and every animation step of the ride. The same went for any actor the engine leaves out by itself
(Actor::CanSkipActorUpdate 0x005F1330: no package or a wander or travel package, and its fade node not to be updated).

**Measured** (OBVR's tools/hand-scripts/horse-dismount-moving.txt, a gallop of three seconds and the dismount,
parallel slots, the as-played OBNG.ini, one run each; runs in OBVR artifacts/hand-script/horse-dismount-moving/):
- 20261219-192551-slot1, the rule until 0.1.2: OBVR's dismount guard (DismountDelta, in OBVR since 2026-12-09) logs
  "the horse's animation handed out a step of -0.0 1390.9 0.0 units ... dropped" - the whole gallop. With the guard
  the horse stays; a player without OBVR has no guard.
- -slot3, `ActorFarWhole=0`: no such line.
- -slot2 and 20261219-193044-slot1, the fix: no such line. OBNG's own line there: "actor 6501A108 (form 0002008C,
  ..., near) is called again after 1567 frames without a call here; it runs with the frame's 0.0136 s. Until 0.1.2:
  0.500 s and the animation's steps since, -0.0 1392.7 0.0".
- The first pair of that day (20261219-191722-slot1 / -slot2) measured nothing: a parallel slot takes the Linux
  game's OBNG.ini, which has no ActorFarWhole line, so both sides were off. A slot run of a route the Windows INI
  switches on needs `--plugin <as-played OBNG.ini>` (tools/as-played-ini.py).

**The fix** (release-0.1.2 7bbb1af, main fb1c598; class C as the route): an entry notes every call that comes by
(`seenFrame`) and counts the calls the route left out (`leftOut`). `NoteCall` finds a call after frames without one
and starts the entry again there - no time, no steps, no glide offset; `Decide` sums only after calls it left out.
The summaries count such calls and, with the summary timer on, name six a window with what the old rule would have
handed them.

Not checked: the dismount without OBVR (flat), Windows, an NPC rider's dismount, a far rider.
