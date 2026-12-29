# Engine modernization on Steam Deck, 2026-12-29

This is the evidence index for the [engine objective](engine-objective.md).
The working branch is `codex/obng-engine-modernization`. Its starting
point 866c552 adds the objective to b3ad056. The detailed findings,
including negative results, addresses, switches, test inputs and run
IDs, live in the links below and the [function ledger](../re/ledger.md).
Times are milliseconds unless a row says otherwise. Maxima are observations. Future frames may be longer.

## What changed

**Measured** in separate, focused comparisons. Read each line within
its own experiment. The individual savings cannot be added to predict FPS.

| Work and implementation | Local result | Effect outside the operation |
| --- | --- | --- |
| [Grass patch search](subsystems/grass-fade.md#one-index-per-camera-update), a901ecf | 524,718 + 46,507 answers checked, no differences. One index per camera update. Mean cost per build 2.635 → 1.122. No isolated maximum for that operation. | Four mounted runs. Work mean / maximum 12.554 / 35.338 → 12.560 / 32.818. |
| [Full-rate reference animation](../knowledge/cell-script-pass.md#full-rate-animation-lookahead-on-deck-2026-12-28), 038778e | 3,409,675 block heads agreed. Mean cost 1.0712 → 0.5635 in 31 adjacent pairs. | Four separate desktop runs. Interval mean / maximum 7.795 / 17.034 → 7.491 / 20.568. Worse peak. |
| [Actor skeleton statistics](subsystems/scene-update.md#leave-actor-statistics-dormant-when-there-is-no-consumer-2026-12-28), 255cefe | Skip optional counting with no summary consumer. 213,739 calls checked, no differences. 2.5255 → 2.1499 in 25 pairs. | 16 of 25 pairs improved the frame. Pooled mean / maximum 34.149 / 45.631 → 33.744 / 45.109. |
| [Bone palettes](../knowledge/bone-palettes.md#four-lanes-for-three-register-bone-palettes-2026-12-29), 2d2c25d | SIMD on three-register palettes. 3,009,511 palettes and 28,956,557 bones checked, no mismatches. Mean 0.7966 → 0.5983 per step. | In the same fight, frame mean / maximum 34.5592 / 44.4074 → 34.7528 / 76.7978. |
| [Free block order](../knowledge/memory-and-address-space.md#ordering-free-blocks-before-decommit-2026-12-29), 05bc28c | Release mean / maximum 20.412 / 205.622 → 7.125 / 68.618. | A shorter release did not establish faster steady play. |
| [Batch adjacent pages](../knowledge/memory-and-address-space.md#batching-adjacent-pool-pages-2026-12-29), e361922 | With ordered blocks, 32,991 pages in 1,401 calls. Separate comparison 7.293 / 67.193 → 2.102 / 14.941 per release. | Move to resumed frame mean / maximum 2781.23 / 2967.92 → 2784.50 / 3000.38. |
| [Completed paths](../knowledge/threading.md#a-second-opportunity-for-completed-paths-2026-12-29), 1e33ee5 | A bounded extra check cut the time from a path request to its first successful check from 154.53 / 4830.78 to 81.41 / 2512.74. | Frame mean / maximum 8.653 / 26.923 → 8.890 / 26.921. PathPoll stays opt-in. |

**Derived** a pass that costs one millisecond can matter for a VR
frame, yet the measured saving can fall outside the limiting part
of the frame. For whole-game tests, separate the original engine,
the starting plugin and the changed plugin.

## Failure handling and compatibility

**Measured** on mapped original instructions or isolated game runs,
as indicated in the linked evidence. A successful scenario does not
establish that a rare fault occurred naturally.

- [Missing skeleton and face bones](../knowledge/actor-head-tracking.md#missing-tracking-bones-2026-12-29).
  Nine failure cases faulted in the original oracle. The guarded
  cases returned safely and valid outputs matched. The battle did
  not reproduce the missing bone condition.
- [Sound buffer ownership and PCM duration](../knowledge/menu-open.md#pcm-duration-and-directsound-failure-cleanup-2026-12-29)
  and [cache allocation failure](../knowledge/menu-open.md#wav-cache-ownership-when-an-allocation-fails-2026-12-29).
  The guards preserve the owner's file on refusal and release failed
  buffers. The existing background music route removed two large
  main-thread graph builds in the [timer experiment](../knowledge/combat-fifty.md#two-music-transitions-inside-the-audio-update-2026-12-29).
  [Worker startup](../knowledge/threading.md#music-worker-startup-and-graph-failure-2026-12-29)
  now fails back to the original factory. An isolated lookup failure
  sent all four requests directly to it.
- [Archive reads](subsystems/mod-assets.md#validate-the-archive-buffers-before-decode-2026-12-29).
  Reject invalid ranges, overlap and wrapping capacity before fast
  decode. 5,008 in-game outputs agreed with zlib. Most measured
  large map reads were at startup or a menu boundary, so an extra
  decoded texture cache did not merit its memory cost here.
- [Cell unloading](../knowledge/threading.md#thread-ownership-during-a-split-cell-eviction-2026-12-29).
  Only the owner thread reads or changes the live held list and
  budget. Workers see a diagnostic copy. A matching worker lookup
  did not occur on the flight. The concurrent reader test covers
  publication independently.
- [Model lifetime](../knowledge/deletion-queue.md#count-the-references-from-sound-registration-to-the-old-model-2026-12-29).
  Sound registrations explained the outstanding counts on two traced
  models. The existing Engine Crash Fixes route owns the queue fix.
  OBNG now leaves its frame call intact, with a conservative fallback
  for a returning wrapper. The two projects remain separate.

**Derived** keep the harness observers OBNGFrames, OBNGHeap and the
one-time arena fixture OBNGArena out of player installations.
No changes to actual game folders, saves, the Windows checkout,
OBVR or Engine Crash Fixes are part of this branch.

## Results that did not justify enabling a route

- **Measured** the [grass pixel shader trial](../knowledge/render-thread-hardware-profile.md#moving-a-grass-discard-before-shadow-reads-2026-12-29)
  matched the isolated pixel comparisons. The closer pose pair gave
  mean GPU scene time 57.603 → 57.577 and worst frame work
  69.329 → 76.115. No shader substitution ships from that experiment.
- **Measured** selected scene lookahead, a second grass boundary
  check and the rebuilt decal classification each had a narrower
  local result than the frame comparison. See [scene updates](subsystems/scene-update.md),
  [grass](subsystems/grass-fade.md) and the [ledger](../re/ledger.md).
  They remain optional.
- **Measured** [Havok contact matching](../knowledge/character-controller-contacts.md#contact-matching-at-full-actor-rates-2026-12-29)
  accounted for about 0.11 ms per frame in the 50-actor sample.
  The controller and scene were much larger. No contact was removed
  to buy frame time.

## Which changes are in the player example

**Read** against 866c552, the only new settings in
[OBNG-player.ini](../plugin/OBNG-player.ini) are the seven below.
The DLL reads zero for each missing key. Each can also be disabled
explicitly with zero. These are repository defaults for that
example. No installed INI was updated.

| Section | Key | Value | What it controls |
| --- | --- | ---: | --- |
| Route | GrassSweep | 2 | Per-camera patch index |
| Route | PaletteRows | 2 | Three-register skin matrices |
| Route | WavGuard | 2 | Invalid PCM and failed sound buffers |
| Route | SoundReserve | 1 | Bounded first reservation in the WAV cache |
| Route | PoolOrder | 2 | Free block ordering before releasing pages |
| Route | PoolBatch | 2 | Adjacent pages from the same pool |
| Fix | TrackingBones | 2 | Missing nodes in actor tracking |

**Derived** use [the ledger](../re/ledger.md) for individual gates.
A passing original-output comparison on supported data and an injected
fault test answer different questions. Verify any mod-specific skeleton,
sound, asset or loader interaction on a private copy of that load order.
In particular, the page release tests used PoolPageRelease=1,
and SoundReserve only applies with SoundFileCache. No second copy of
the sound model queue fix is installed by OBNG.
