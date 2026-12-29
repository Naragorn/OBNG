# OBNG on Fallout New Vegas · port assessment

28 December 2026 · Desktop performance only · No executable changes

> **With Stewie and Psycho Engine Fixes 2.1.7 installed**, defer the port.
> [Four candidates are worth profiling if a specific problem appears.](fnv-psycho.md)

> **29 December update.** For an installation with Stewie's Engine Optimizations,
> [check the overlap first](fnv-stewie.md). Defer record inflation and cull prefetch.
> Test the completion budget, animation setup and combat sight checks first.

**Recommendation — start with a small xNVSE plugin and measure on an existing mod setup.**
The strongest first experiments are the WAV copy loop, the animation list append and the
background completion budget. All three have identifiable work on both sides and can be
isolated from save serialization. For steady frame rate, sample the cull walk, full memory
pools and light-list removal before attempting a renderer port. For startup, try the form
component cache and enable-parent index first.

**Unverified assessment.** Of 70 groups, 9 have a closely reusable algorithm and
18 need adaptation. Another 21 need evidence of a bottleneck or a safe way to intervene.
Leave 22 out of this port. The counts describe groups of settings and say nothing
about FPS or lines of code.

**Unverified estimates** for one developer familiar with OBNG, in person-days.

| Milestone | Increment | Cumulative | What would justify continuing |
|---|---:|---:|---|
| Baseline and xNVSE shell | 4–7 | 4–7 | Reproducible start, reload and travel, timings by thread, safe refusal of occupied sites |
| First test build | 6–13 | **10–20** | WavFill 1–2, AnimationLazyAppend 2–4, TaskEndBudget 1–3, integration and repeated scene checks 2–4 |
| Larger candidate set | 14–28 | **24–48** | FormCastCache, EnableChildIndex, OwnerScanHint, FileFindCache, ArchiveNamesKeep, CullPrefetch, record inflation only, plus 2–4 for integration |
| Frame-time work if profiles warrant it | 12–24 | **36–72** | PoolScan, LightListIndex, TextureLockSkip, plus 2–4 for integration. Drop unsafe or already replaced paths |
| Optional high-risk extension | 24–50 | 60–122 if all above are kept | ActorUpdate 10–20, flat occlusion 12–25, combined regression 2–5. Neither is required to ship |

The milestones are budgets for **selected experiments**. A usable port could be smaller.
The last line still excludes a new shader pipeline, LOD generator, mesh converter, gameplay
changes and any rewrite of combat. Budget 5–9 working days for a first go/no-go decision
(shell plus WAV) even if no route ultimately ships. No FPS or loading-time gain is assumed.

## Evidence and scope

- OBNG snapshot `27376cd69814ff8019d6e64f86f1ae8b4f6fff37` (0.2.0 development tree).
  The inventory covers every non-stereo [player INI](../plugin/OBNG-player.ini) Route and
  Fix key (106 + 7, including parameters, logging and disabled switches), plus
  `Lighting30Kinds` under Probe. The 114 keys include several controls for the same
  optimization. Older checkouts may lack recent keys, such as `CullPrefetch`.
  The [development INI](../plugin/OBNG.ini) supplies the additional experiments below.
  Generic logging, crash observation, update checks, diagnostic-only code and VR are outside
  the feature estimate. A nonzero setting does not establish that a route actually runs.
- Oblivion PC 1.2.0416, [tes4decomp-public at 56de3ba](https://github.com/SurDno/tes4decomp-public/tree/56de3ba927dd75906d71ccd655642c3d5af9066f).
  New Vegas PC Steam 1.4.0.525, [fnv_decomp at 9b5571a](https://github.com/momusdigital/fnv_decomp/tree/9b5571ae87237612ecf9f84b9de5b4f12fe0d106).
  I indexed the PC1.2.1 markers and the [FNV build manifest](https://github.com/momusdigital/fnv_decomp/blob/9b5571ae87237612ecf9f84b9de5b4f12fe0d106/build/units.json),
  searched for each subsystem and compared selected bodies, layouts, callers and OBNG
  adapters. This is a route inventory with targeted function comparisons. There was no
  exhaustive equivalence check of all functions. Names can disagree even within one tree.
- **Read** applies only to previously documented Oblivion instruction evidence, for example
  [scene update](../re/functions/0x0070A0D0.md) and [startup](../knowledge/start-up-data-load.md).
  **Unverified** applies throughout to all decompilation observations, proposed FNV names,
  counterpart addresses, fit, estimates, compatibility and predicted benefits. Addresses
  link to source markers for inspection. A related routine can be a counterexample.
  Neither binary was disassembled for this study. No game, mod DLL, harness or profiler
  was run. No route gained a ledger status.
- The [xNVSE development guide](https://github.com/xNVSE/NVSE/blob/master/DEVELOPMENT.md)
  is the host reference. Reuse OBNG's pure decisions, comparison patterns and test fixtures.
  Replace the [xOBSE entry and version check](../plugin/src/PluginEntry.cpp), all engine
  addresses, instruction signatures, calling conventions, data views and scenario driver.
  Use the decomps as references only. Keep engine handles explicitly 32-bit behind ports.

## How to read the tables

**Reuse** means a specific OBNG algorithm has a close counterpart. **Adapt** means a
useful component survives but the surrounding logic changes. **Research** means a related
path exists and the bottleneck, safety or equivalence is open. **Skip** means leave it out
of this port unless new evidence changes the decision. A dash budgets no implementation.
For Research, the time buys an investigation and a decision only. Other ranges include
adapter work, focused tests and a first in-game comparison for that group, assuming the
shell is in place. Shared work is counted once in the milestones. Do not sum alternative
or dependent rows. Use the high end when ownership, threading or fallback is unclear.

### Startup, files and saves

| OBNG switches | Oblivion | New Vegas | Fit · days | Comparison and first check |
|---|---|---|---|---|
| FormCastCache | [0x00466E80][O466E80] | [0x0047C070][F47C070] [0x0047C540][F47C540] | Adapt · 2–4 | Both build the component array by repeated casts. FNV clears 152 bytes and fills 38 slots. Widen the null mask and compare every slot, including 32–37. |
| EnableChildIndex | [0x00424A70][O424A70] [0x00424B10][O424B10] | [0x0041DCD0][F41DCD0] [0x0041DDA0][F41DDA0] | Reuse · 2–4 | Both check membership before prepending. Index only during a proved load phase, discard on removal and leave allocation with the game. |
| OwnerScanHint | [0x0052F690][O52F690] [0x00530DB0][O530DB0] | [0x0061A310][F61A310] [0x0061CFF0][F61CFF0] | Reuse · 1–3 | Both walk topics and check INFO identity. Recheck the previous topic first with [0x00619E10][F619E10]. Verify uniqueness, overrides and invalidation on load exit. |
| TopicSort | [0x0052F6D0][O52F6D0] | [0x0061A5A0][F61A5A0] [0x0061A380][F61A380] | Research · 1–3 | Oblivion repeatedly swaps adjacent names. FNV removes and reinserts selected nodes and passes a priority mode. Check actual comparisons, tied order and node identity before proposing any replacement. |
| SaveRefIdIndex | [0x0045E0D0][O45E0D0] | [0x00861B70][F861B70] [0x00857A10][F857A10] | Adapt · 4–8 | Same linear first-match search then append. Array owner field moves from +0x74 to +0x78. Audit every writer and reset. Keep saves out of the first build. |
| LoadingBarWait | [0x005ADB40][O5ADB40] | [0x00789820][F789820] [0x0078A230][F78A230] | Skip · — | FNV updates a wheel and loading tiles. No equivalent waiting solely for the bar to catch up was established. |
| MenuFileCache (off) | [0x00585220][O585220] | [0x00A1C9B0][FA1C9B0] | Skip · — | A matching XML entry alone does not resolve the OBNG crash noted in the player INI, cache ownership or dynamic includes. |
| [FileFindCache](../src/engine/io/FileFindCacheLogic.h) | [0x00431020][O431020] [0x00431800][O431800] | [0x00456A20][F456A20] [0x00AFE0D0][FAFE0D0] [0x00AFE220][FAFE220] | Adapt · 2–4 | Wrap the actual lookup. Preserve result 0/1/2, output spelling, flags, mask, finder and search order. FNV has 260-byte buffers versus OBNG's 256. Bypass mutable paths. |
| LooseFileList, ArchiveLooseCheck | [0x00431800][O431800] [0x0042C1D0][O42C1D0] | [0x00AFE220][FAFE220] [0x00AFB190][FAFB190] | Adapt · 3–6 | The archive-first and loose-file checks survive. A startup snapshot must see the virtual Data tree. Preserve invalidation side effects, late file changes and mod precedence. |
| ArchiveNamesKeep | [0x0042C970][O42C970] [0x0042CC00][O42CC00] | [0x00AF4470][FAF4470] [0x00AFB170][FAFB170] [0x00AF96D0][FAF96D0] | Reuse · 1–2 | FNV has separate name and offset retention controls and a disk fallback. Check the effective tables first. Prefer an existing setting if sufficient and measure address-space cost. |
| [ArchiveInflate, plugin records](../src/engine/io/Inflate.h) | [0x00450550][O450550] [0x007425A0][O7425A0] | [0x004740A0][F4740A0] [0x00B44000][FB44000] | Reuse · 3–5 | Complete size-prefixed zlib input is promising. Compare output, consumed bytes and failure behavior. Keep the original decoder for unsupported streams. |
| ArchiveInflate, BSA reads | [0x0042C6F0][O42C6F0] | [0x00AFC0E0][FAFC0E0] [0x00AFC720][FAFC720] | Adapt · 4–8 | Stateful refill, partial reads, skipped output and file position require a separate adapter. Restrict the fast path to proven complete streams. |
| PluginFlushSkip | [import hook](../plugin/src/PluginFlushSkip.cpp) | External DLLs | Skip · — | A policy about the writes of other plugins. No engine counterpart or evidence of safe log-only targets here. |

### Streaming, assets and sound

| OBNG switches | Oblivion | New Vegas | Fit · days | Comparison and first check |
|---|---|---|---|---|
| WavFill | [0x006AABD0][O6AABD0] | [0x00AEB270][FAEB270] | Reuse · 1–2 | Both copy a PCM chunk byte by byte across MMIO windows. Keep FNV's pre-zeroed padding, error exit and following loop metadata. Count bytes and waiting by thread. |
| [TaskEndBudget](../src/engine/io/TaskEndBudgetLogic.h) | [0x00433590][O433590] | [0x00C3DBF0][FC3DBF0] | Reuse · 1–3 | Both select the ordinary or queued-priority time budget and check between tasks. Try only the ordinary setting. Check completion latency as well as worst frame. |
| AnimationLazyAppend | [0x00474070][O474070] [0x0067B1E0][O67B1E0] | [0x00490500][F490500] [0x00905820][F905820] | Reuse · 2–4 | FNV still walks to the tail for delayed KF clones. Cache a tail only within one owned initialization. Preserve group exclusions and order. |
| AnimationNameArena, AnimationPauseBatch | [0x00435830][O435830] [0x00475D80][O475D80] | [0x00447330][F447330] [0x0048FFD0][F48FFD0] | Research · 2–4 | Establish filename ownership, each free and wait count. A shared filename list must survive setup. No proof that the same repeated pause is present. |
| CreatureAnimPreload, PowerAttackAnimKeep | [0x0043D000][O43D000] [0x00438540][O438540] | [0x00445A10][F445A10] [0x00445370][F445370] | Adapt · 4–8 | Animation queue and release exist. Re-key for FNV skeletons, weapon sets and delayed clones. Bound retained bytes. Do not carry over Oblivion group IDs. |
| EquipModelKeep, MenuTextureKeep | [0x00439EB0][O439EB0] [0x00591360][O591360] | [0x00447080][F447080] [0x00A1FA20][FA1FA20] | Adapt · 3–6 | Reuse bounded demand history. Record actual misses, separate load orders and avoid pinning evicted resources. |
| HeadCancelNoWait | [0x00432130][O432130] [0x00523220][O523220] | [0x0044AC40][F44AC40] [0x0043ECB0][F43ECB0] | Research · 2–4 | FNV cancellation waits in multiple task states. Prove the head and task lifetimes at the caller before relaxing a wait. |
| StreamCleanupNoWait | [0x00712930][O712930] | [0x00A644F0][FA644F0] [0x00A64CA0][FA64CA0] | Research · 2–4 | Critical section also protects fixed strings and object sizes. Audit teardown and re-entry. No unconditional lock removal. |
| GridMovePauseAhead, CellEvictSplit | [0x00444FB0][O444FB0] [0x0043FED0][O43FED0] | [0x00452580][F452580] [0x00454E70][F454E70] [0x00455130][F455130] | Research · 3–6 | Locate synchronous stalls, pin the correct move direction, buffer ownership and cancellation. Splitting eviction needs the same final cell set after reversing course. |
| SoundAttachSpread, LightAttachSpread | [0x004D9310][O4D9310] [0x004CB670][O4CB670] | [0x00579AC0][F579AC0] [0x0054BA80][F54BA80] | Adapt · 4–8 | Retain scheduling ideas. Distinguish immediate gameplay objects from ambience, pair detach with attach and cancel pending work on unload. |
| QuestTargetDefer | [0x00665260][O665260] | [0x00952C30][F952C30] | Skip · — | The update can build a path and change player state. No evidence that delayed quest or Pip-Boy updates are acceptable. |
| AssetOptimizer | [0x00760DA0][O760DA0] | [0x00E68A80][FE68A80] [0x00EE6E1C][FEE6E1C] | Adapt · 4–7 | Same D3DX in-memory texture creation boundary. Reuse DDS validation and private cache. Validate mip choice, original fallback, mod overrides and competing texture hooks. |
| [MeshTidy](../src/engine/io/NifReader.h), MeshMerge | [0x00712C00][O712C00] [0x006F9980][O6F9980] | [0x00A64940][FA64940] [0x00A64740][FA64740] [0x00C3A8A0][FC3A8A0] | Adapt · 12–24 | OBNG accepts 20.0.0.4/5. FNV writes 20.2.0.7 and has object sizes. Build a new reader/writer and fixtures before static-only merges. Protect shader, segment and reference boundaries. |
| MeshCollision | [0x00914160][O914160] | [0x00D54CD0][FD54CD0] [0x00CCA0E0][FCCA0E0] | Research · 3–6 | Similar MOPP builder concept, different Havok integration. Revalidate units, material IDs, shape keys and queries before generating anything. |
| JoinBodies | [0x0043CDE0][O43CDE0] | [0x004457D0][F4457D0] [0x00A6C900][FA6C900] | Skip · — | Weapon hits and limb visibility must still work with dismemberment partitions. No transfer of the Oblivion creature allowlist. |
| BetterCitiesShapes, StripJoin (off) | [0x007120F0][O7120F0] [0x007232B0][O7232B0] | [0x00A65C60][FA65C60] [0x00A760C0][FA760C0] | Skip · — | Oblivion-specific asset list or inactive strip optimization. Revisit only after an FNV asset survey. |
| BodyTexturePreload, BodyTexturePremake | [0x0052D2C0][O52D2C0] [0x00435300][O435300] | [0x006149B0][F6149B0] [0x0043ECB0][F43ECB0] | Research · 2–4 | Texture generation has an NPC, body slot and force-create state. Determine which heads and body parts miss and how long outputs remain valid. |
| FaceGenLoadOutside | [0x005516B0][O5516B0] [0x005517F0][O5517F0] | [0x00650480][F650480] [0x00650630][F650630] | Adapt · 6–12 | Lazy morph and texture creation can reach file reads under the cache lock. Establish real contention and whether the model and path can be pinned safely. |
| SoundFileCache | [0x006A9CD0][O6A9CD0] | [0x005E3630][F5E3630] [0x00ADD1E0][FADD1E0] | Research · 1–3 | FNV already has a sound cache. Distinguish folder enumeration from decoded sound reuse and preserve variant randomness. |
| VoiceDecode, VoiceDecodeTestMissing, SoundCommit, MusicAsync | [0x006A9E00][O6A9E00] [0x006AE860][O6AE860] [0x006AB160][O6AB160] | [0x00AE7050][FAE7050] [0x00AEBFF0][FAEBFF0] [0x00ADA1D0][FADA1D0] [0x008300C0][F8300C0] | Research · 3–5 | Audio load tasks, Ogg input and media-type dispatch change ownership. Trace voice format, thread, lip sync, radio transitions and listener work separately. |

### Actors, cells, CPU and physics

| OBNG switches | Oblivion | New Vegas | Fit · days | Comparison and first check |
|---|---|---|---|---|
| [PoolScan](../src/engine/memory/PoolScanLogic.h) | [0x00402480][O402480] | [0x00AA6AA0][FAA6AA0] [0x00AA6DB0][FAA6DB0] [0x00AA6EB0][FAA6EB0] | Reuse · 2–4 | Scan still seeks the first 0xFFFF page when the free list is empty. Test the count invariant under the pool lock. Refuse replaced allocators. |
| PoolPageRelease | [0x00402740][O402740] | [0x00AA6F90][FAA6F90] [0x00452490][F452490] | Research · 1–3 | Empty-page sorting and decommit still exist. Identify callers and peak committed bytes before deferral in a 32-bit process. |
| Sqrt | 0x00982C30 [CRT dispatch](subsystems/crt-square-root.md) | No confirmed match | Skip · — | Original rationale depends on a specific CRT dispatch and x87 control word. FNV's manifest excludes some runtime code. |
| ActorUpdate | [0x00471F20][O471F20] [0x0070A0D0][O70A0D0] [0x0070C120][O70C120] | [0x00493BD0][F493BD0] [0x00A5DD70][FA5DD70] [0x00A68C60][FA68C60] | Adapt · 10–20 | Reuse the transform math and differential approach. Redo traversal, flags, collision routing, controller and bound handling. See the counterexamples below. |
| ActorFarEvery, ActorFarSeenEvery, ActorFarDistance, ActorFarWhole, ActorViewRule, ActorViewConeDegrees, ActorViewMinDistance, ActorViewHidden | [0x00603CA0][O603CA0] [0x00476D10][O476D10] | [0x00888B50][F888B50] [0x00978420][F978420] [0x00493930][F493930] | Research · 2–5 | Phase and distance rules transfer. Whole-actor throttling risks hit detection, aiming, VATS and AI. Consider only demonstrably visual work after auditing consumers. |
| ActorBatch, ActorUnusedBones, ActorUnusedFingers, GridUpdate (off) | [0x00677EC0][O677EC0] [0x0047C930][O47C930] [0x004D4970][O4D4970] | [0x0096C970][F96C970] [0x00A6C900][FA6C900] [0x00551890][F551890] | Skip · — | Reassess after an exact single-subtree path. Worker scheduling, dismemberment and managed node updates require independent proof. |
| ReferenceAnimEvery, CellAnimList | [0x004CCC50][O4CCC50] [0x004E3F30][O4E3F30] | [0x00553820][F553820] [0x00545360][F545360] [0x00567050][F567050] | Skip · — | FNV already walks a maintained map for attached cells. Count its actual entries before adding a second index or reducing update frequency. |
| CellScriptList, CellListAhead, CellListFarEvery | [0x004CB8C0][O4CB8C0] [0x004CCC50][O4CCC50] | [0x0054C740][F54C740] [0x00545560][F545560] [0x00545590][F545590] | Skip · — | FNV has scripted references plus a child-activation pass and special fallback. Replacing the list or skipping cells could delay scripts. Prefetch only if a remaining walk is expensive. |
| ContactDedup | [0x008CE770][O8CE770] [0x008AD7D0][O8AD7D0] | [0x00CAFBD0][FCAFBD0] [0x00CD32B0][FCD32B0] | Research · 3–6 | Character proxy and collision event consumer found. No proof of the same duplicate filter. Require identical contacts, ordering and enter/stay/leave events. |
| HavokStripCache (off) | [0x00915D00][O915D00] | [0x00CA45B0][FCA45B0] [0x00CA3C40][FCA3C40] | Adapt · 2–4 | Strip length traversal survives on the unpacked shape. Count it separately from packed shapes. Require the same triangle, material and lifetime invalidation. |
| DeferredSleep | [0x00683420][O683420] [0x00498F00][O498F00] | [0x006EAE40][F6EAE40] | Skip · — | FNV has a path manager with its own synchronization. The specific Oblivion main-thread millisecond sleep was not established. |
| WanderSearch, WanderGiveUp, WanderNearDelay | [0x006384B0][O6384B0] [0x00446B90][O446B90] | [0x008ED420][F8ED420] [0x0046F280][F46F280] | Skip · — | Shared vocabulary hides package and destination rules. No proof of repeated furniture scans or starvation. Avoid AI timing changes. |
| EquipReloadOnce | [0x005F3140][O5F3140] [0x00473200][O473200] | [0x0088DB20][F88DB20] [0x00499240][F499240] | Skip · — | Trace duplicate reloads first. No basis to port the Oblivion bow transition to gun and weapon-mod changes. |
| PeriodicAllies, CombatJoin, CombatActive, CombatLookup, CombatStop | [0x0067C880][O67C880] [0x0067CDB0][O67CDB0] [0x0067CC60][O67CC60] [0x005E6110][O5E6110] [0x00615010][O615010] | [0x009867D0][F9867D0] [0x009869A0][F9869A0] [0x00986410][F986410] [0x0097F930][F97F930] | Skip · — | Oblivion spectator-event and team assumptions do not establish the semantics of FNV combat group membership, targeting and removal. Measure combat separately. |

### Rendering and distant objects

| OBNG switches | Oblivion | New Vegas | Fit · days | Comparison and first check |
|---|---|---|---|---|
| CullPrefetch | [0x0070AB40][O70AB40] [0x007073D0][O7073D0] | [0x00A5DBE0][FA5DBE0] [0x00A59E00][FA59E00] | Reuse · 1–2 | Same child loop, null check and cull call. Rebuild the iterator for +0xA0 / +0xA6 instead of +0xB0 / +0xB6. Test identical visit order and whether prefetch pays for itself. |
| TreeUpdateEvery | [0x00563F20][O563F20] | [0x0066C070][F66C070] | Adapt · 2–4 | Both test tree state and the frustum before updating. Keep wind and time progression correct. Benchmark tree-heavy cells and a sparse control. |
| LightListIndex | [0x007D6940][O7D6940] [0x007D5F80][O7D5F80] | [0x00BA01A0][FBA01A0] [0x00B9F480][FB9F480] [0x00B9EF30][FB9EF30] | Adapt · 4–8 | FNV can remove directly by iterator. Only the fallback lookup can benefit. Count that branch and its walk length, maintain fence moves, clear and destruction. |
| TextureLockSkip | [0x0077AC90][O77AC90] | [0x00E90B10][FE90B10] [0x00A5F8B0][FA5F8B0] | Adapt · 4–8 | Lock precedes renderer-data lookup even for an existing texture. Require proof of publication, ownership and reset safety. If an unlocked read can race, keep the lock. |
| ConstantArrange | [0x009A97B0][O9A97B0] | [0x00B7E330][FB7E330] [0x00BBD880][FBBD880] | Research · 1–3 | Shader constant maps exist. No matching repeated sort by enabled state was established. Check call counts and input order. |
| VolatilePack | [0x00763130][O763130] [0x0076FE20][O76FE20] | [0x00E76770][FE76770] [0x00E8C1E0][FE8C1E0] | Research · 2–5 | Packing entry points are leads only. Identify repeated dynamic head packs, vertex declarations, morph revisions, buffer reuse and device resets. |
| AlphaGeometryIndex, AlphaGeometryIndexAlternate | [0x007ACF40][O7ACF40] | [0x00B64F90][FB64F90] [0x00B650C0][FB650C0] | Skip · — | Direct iteration and a depth merge appear in the FNV candidates. Neither establishes Oblivion's nested lookup. Preserve blend order. |
| OcclusionCull, OcclusionCullFlat, OcclusionCullNodes, OcclusionCullVisibleEvery, OcclusionCullQuick, OcclusionCullStandDown, OcclusionCullBeforeBlend, OcclusionCullTreeNodes, OcclusionCullNodeLog, OcclusionCullDriverLog | [0x007AE070][O7AE070] [0x007A9820][O7A9820] | [0x00B63070][FB63070] [0x00B65AE0][FB65AE0] [0x00B65C60][FB65C60] [0x00C4EE90][FC4EE90] | Adapt · 12–25 | Reuse conservative projection and history tests. Rebuild camera, depth pass and query ownership. Flat mode is off in the OBNG player file. Invalidate on cuts, teleport and device loss. |
| PassListCull | [0x007F6FC0][O7F6FC0] [0x007F8DB0][O7F8DB0] | [0x00B99E20][FB99E20] [0x00B9A120][FB9A120] | Adapt · 4–8 | Requires a proven culler. FNV uses an active pass list and map. Filter only after identifying owner, draw, cleanup and restore points. |
| DrawInstancing, DrawInstancingAlternate | [0x007AC9A0][O7AC9A0] [0x007A9820][O7A9820] | [0x00B99E20][FB99E20] [0x00B98E80][FB98E80] [0x00B99110][FB99110] | Research · 4–8 | Capture repeated opaque state-compatible draws first. OBNG's SLS2003 constants and replacement shaders are specific to Oblivion. Estimate covers grouping evidence only. |
| Lighting30Kinds (Probe) | [0x007D1920][O7D1920] | [0x00B67BE0][FB67BE0] [0x00BB4740][FBB4740] [0x00BBC050][FBBC050] | Research · 3–6 | Both per-pixel and Lighting30 pass builders exist in FNV. Establish which materials already use which passes. Reclassifying changes the image. No default shader replacement. |
| ActorShadowEvery, ActorShadowStill, ActorShadowAlternate | [0x004073D0][O4073D0] [0x007D5320][O7D5320] | [0x00871290][F871290] [0x00B9DCB0][FB9DCB0] | Research · 2–4 | Offscreen work and a shadow flag are leads only. Establish whether actor shadow maps actually redraw and how lights invalidate them. |
| WaterReflectionEvery | [0x0049BEF0][O49BEF0] | [0x004ECB60][F4ECB60] | Research · 1–3 | A stencil pass alone does not establish reflection cost. Test a dry route, shoreline, first visible water frame and rapid turns before decimation. |
| TreeLodKeyIndex, LodLists, LodMerge | [0x007B3A40][O7B3A40] [0x004F1990][O4F1990] [0x004D16D0][O4D16D0] | [0x006FDAA0][F6FDAA0] [0x006FE330][F6FE330] [0x006F8B40][F6F8B40] [0x006F5CA0][F6F5CA0] | Skip · — | Terrain node splits and separate tree/object blocks need a different design. Oblivion external cell lists and JALOD merge keys are unsuitable. Keep generated FNV LOD intact. |

### Fixes and development paths

| OBNG switches | Oblivion | New Vegas | Fit · days | Comparison and first check |
|---|---|---|---|---|
| TrapListener, InventoryScriptWalk, TaskMapGuard | [0x00536E10][O536E10] [0x0048E740][O48E740] [0x00433180][O433180] | [0x0062D5C0][F62D5C0] [0x004D2480][F4D2480] [0x0044F070][F44F070] | Skip · — | Related listener, inventory and deletion code exists. Require an FNV failure case and lifetime evidence before porting crash fixes. |
| HorseFade, RiderBlend | 0x0065F5CC [fade](../plugin/src/HorseFade.cpp), [0x006C6910][O6C6910] | No target established | Skip · — | Oblivion dismount and rider paths. |
| GrassFade, GrassFadeReach, GrassAllAround | [0x0076BD40][O76BD40] [0x004EBDA0][O4EBDA0] | [0x00B60790][FB60790] [0x0057D0A0][F57D0A0] | Skip · — | Camera and grass data paths differ. Shader replacement and extra grass coverage change visuals. The local snapshot supplies the GrassAllAround default in `plugin/src/GrassAllAround.cpp`. |
| ActorThreads, ScaledTime, ActorFarGlide, DetectionCache | [0x00677EC0][O677EC0] [0x007155A0][O7155A0] [0x006411E0][O6411E0] | [0x0096C970][F96C970] [0x00A6CD60][FA6CD60] [0x008E40D0][F8E40D0] | Skip · — | FNV already has conditional parallel work. No assumed ownership of controller state, interpolation or detection results. |
| AttachBoundBatch, HeadTurnBounds, NodeByName, FadeNodeExtraData | [0x004CB790][O4CB790] [0x0047CA90][O47CA90] [0x0070AC00][O70AC00] [0x004A0920][O4A0920] | [0x0054BC10][F54BC10] [0x00A5E560][FA5E560] [0x00B4E490][FB4E490] | Research · 2–4 | Profile repeated bound propagation and searches. Fixed string keys and mutation points need FNV validation. No exact head-turn path established. |
| RangeWalk, PassListKeep, ShadowListByDistance, ActorShadowReceiverMin | [0x007D59E0][O7D59E0] [0x007C6100][O7C6100] [0x00674820][O674820] | [0x00B9F6A0][FB9F6A0] [0x00B5B260][FB5B260] [0x0096E3C0][F96E3C0] | Research · 2–5 | Radius recursion survives. Check flags, relighting and receiver selection. The FNV nearby-actor cache uses a locked bounded array. |
| GrassChunkIndex, DistantViewUnload, FarGridDefer | [0x007C2EC0][O7C2EC0] [0x007B3DB0][O7B3DB0] [0x00483B60][O483B60] | [0x00B617B0][FB617B0] [0x00B61940][FB61940] [0x006FCA90][F6FCA90] | Skip · — | FNV grass lookup already uses nested maps. The distant block manager needs its own lifetime analysis. |
| GridMoveDefer, CellEvictionSpread, CellScripts | [0x0040D800][O40D800] [0x00433590][O433590] [0x004CB8C0][O4CB8C0] | [0x0086FBE0][F86FBE0] [0x00C3DBF0][FC3DBF0] [0x0054C740][F54C740] | Skip · — | Explore existing completion budgets and specialized lists before deferring world or script updates. |
| FaceGenCacheEgmMB, FaceGenCacheEgtMB, SoundBufferShare | [0x00553620][O553620] [0x006AABD0][O6AABD0] | [0x00651B50][F651B50] [0x00ADD1E0][FADD1E0] | Research · 1–3 | Count retained bytes, hits, evictions and duplicate immutable data before adding another cache. |

Other development controls such as comparison windows, LOD modes, query margins,
shadow receiver gaps, decoder lead time and lighting sub-options inherit the owning
row's decision. Profiling a feature requires no commitment to route it.

## What the sources change about the design

**Unverified against the executables.** The paths below explain the highest-priority
decisions. Use FNV's build symbol map to resolve aliases before relying on the C++ name.

1. **Keep the WAV fast path small.** Compare [OBNG's copy](../src/engine/sound/WavFillLogic.h)
   with [0x006AABD0][O6AABD0] and FNV [0x00AEB270][FAEB270], especially [the inner loop](https://github.com/momusdigital/fnv_decomp/blob/9b5571ae87237612ecf9f84b9de5b4f12fe0d106/src/staging/blk_00ae0000_od.cpp#L5588-L5621).
   In FNV the chunk goes into an already cleared buffer. Copy only its payload.
   Collect window counts, bytes, return status and final cursor. Test exact window
   end, empty and truncated input and failed advance. OBNG zero-fills an unexpected
   empty refill. For a class A trial preserve the original error path from the same
   cursor or refuse the fast path. Never play or submit the audio twice.
2. **Look for a repeated walk during actor creation.** FNV [0x00490500][F490500] uses
   `AddTail@List490`, mapped to [0x00905820][F905820]. The implementation follows links even
   though one local declaration calls a field “tail”. This is the same opportunity as
   [AnimationLazyAppend](../src/engine/io/AnimationLazyAppendLogic.h).
   Count delayed appends per setup, validate the cached final node against the original
   traversal and clear on re-entry, list mutation or setup exit. Keep the original KF
   allocation and reference ownership. No change to animation playback speed.
3. **Check existing knobs before adding hooks.** FNV [0x00C3DBF0][FC3DBF0] selects a budget when
   the priority field equals 6 and another otherwise. Initializers [0x00FBB7E0][FFBB7E0] and [0x00FBB880][FFBB880]
   supply 5 and 20 ms. Test ordinary 5 versus 1 ms only after confirming effective values.
   Preserve priority work. A long individual completion can still exceed the budget.
   If a supported setting alone suffices, document it and omit that patch. Similarly,
   [0x00FA2F90][FFA2F90] initializes filename retention to 1. Check actual retained tables before
   trying 2. Neither initializers nor file names prove effective user settings.
4. **Revalidate the cache shapes.** [FormCastCacheLogic](../plugin/src/FormCastCacheLogic.h)
   assumes 26 slots and a 32-bit null mask. Raising only the count would shift by
   32–37 bits. Use a 64-bit mask and a 64-bit shift operand for FNV's 38 slots,
   while keeping 32-bit handles. [0x00483720][F483720] and [0x00483870][F483870] are callers. Preserve rejection
   of foreign vtables and virtual bases and fall back on capacity exhaustion.
   [EnableChildIndex](../src/engine/loading/EnableChildIndex.h) faces a different
   extra-data tag (0x40 versus 0x38). [0x00416BE0][F416BE0] reaches [0x0041DCD0][F41DCD0], which tests [0x005F65D0][F5F65D0]
   and inserts via [0x005AE3D0][F5AE3D0]. Validate the [0x00463070][F463070] loading scope, duplicate adds,
   remove/re-add and mid-list edits. A changed head cannot detect every mutation.
5. **Leave serialization behind an extra gate.** In FNV [0x00861B70][F861B70] the apparent
   form-existence test resolves to [0x00469860][F469860], a threshold at 0xFF000000 despite a
   shader-related label. The manifest maps both the apparent swap in [0x00857A10][F857A10] and
   the lookup in [0x0085A520][F85A520] to [0x00861B70][F861B70]. Verify the active save modes and actual call
   volume. [Reuse the first-index rules](../plugin/src/SaveRefIdIndexLogic.h)
   only after tracing new game, load, cleanup, growth and every non-append mutation.
   Compare predicted index and resulting array with one real append. Require disposable
   save/load round trips with identical resolved IDs, including created and duplicate IDs.
6. **Keep actor scheduling in FNV.** The 52-byte [transform](https://github.com/momusdigital/fnv_decomp/blob/9b5571ae87237612ecf9f84b9de5b4f12fe0d106/include/NiTransform.h#L48-L51)
   matches [OBNG's value type](../src/engine/scene/SceneUpdateLogic.h) in size and
   field order ([0x0053D7A0][O53D7A0], [0x0062C250][F62C250]). In the
   [FNV object](https://github.com/momusdigital/fnv_decomp/blob/9b5571ae87237612ecf9f84b9de5b4f12fe0d106/include/NiAVObject.h#L211-L231)
   a bound at +0x20 is a pointer. [OBNG](../src/engine/scene/SceneUpdate.h) expects
   the sphere itself there. [0x0070C120][O70C120] composes before collision update. [0x00A68C60][FA68C60]
   chooses the collision path **or** [0x00A68BF0][FA68BF0], where a flag can bypass local composition.
   [0x00493BD0][F493BD0] can defer work to [0x00493930][F493930]. [0x0086F6A0][F86F6A0] branches to [0x0096C860][F96C860] or [0x0096C970][F96C970].
   Even in the latter, worker dispatch is conditional. Initializers [0x00F38360][FF38360] and
   [0x00FA9800][FFA9800] give 1 for the thread setting and 0 for tasklet actor scene updates.
   Inspect runtime values and thread IDs. Do not assume parallel execution or add a
   second pool. Compare controller order, world transforms, bounds and collision outputs
   on plain nodes first. Preserve the native route for all other cases.
7. **Trace the FaceGen calls through their aliases.** [The OBNG route](../plugin/src/FaceGenLoad.cpp)
   targets [0x00559190][O559190] and [0x00558520][O558520]. FNV [0x00650480][F650480] reaches [0x0065BF80][F65BF80] and [0x00659560][F659560] on a
   morph miss. In [0x00650630][F650630] the manifest maps the misleading `Touch` call to [0x0065C2C0][F65C2C0],
   which can create texture data via [0x00659780][F659780] and [0x00659670][F659670]. Both chains reach file
   readers within the manager's lock. Count cold misses and blocked threads before a
   separate class B experiment. Protect model and filename lifetimes, keep nested
   calls on the [original path](../src/engine/facegen/FaceGenLoadLogic.h) and recheck
   ownership on returning to the lock. Stop if another thread can observe partial data.
   This option is outside the milestone budgets.

## How to decide whether to ship

**Unverified plan.** Assume one PC Steam runtime, one repeatable machine and renderer
configuration, a licensed local installation, a reproducible load order, test saves and
access to the binaries for instruction checks. The time ranges include writing a small
xNVSE scenario driver, counters and an INI, but exclude obtaining a game, setting up
other stores, a broad Windows/Proton hardware matrix and long-term support. Existing
OBNG profiling and [shadow recording](../plugin/src/ShadowRecorder.cpp) are useful
patterns. The Oblivion runner, addresses, save files and timing results are game-specific.

- At load, verify version, instructions and an independent source for each address.
  Detect prior rewrites and late hook changes. Disable only the affected route, with an
  INI opt-out. Recheck that declining every hook leaves the original game usable.
  Compare a minimal xNVSE profile with a separate supported mod profile that includes
  [NVTF](https://github.com/carxt/New-Vegas-Tick-Fix) and
  [Stewie's Engine Optimizations](https://www.nexusmods.com/newvegas/mods/80993)
  with its dependencies. The latter advertises over 1,000 rewrites. No individual hook
  conflict was confirmed. Also distinguish compressed data from
  [pre-decompressed records](https://vivanewvegas.moddinglinked.com/decompress.html).
- First collect counts and sampled cost. Report original, already changed, never called,
  called but cheap, and expensive separately. Record per-thread local counters, aggregate
  outside the hot path and avoid per-frame allocation, log output and synchronous GPU waits.
  If WAV work is already asynchronous and never blocks, try the animation or startup index
  instead. For steady FPS the cheapest isolated experiment is CullPrefetch.
- For each profile use its **own** A/B pair. Run alone, use the same saves, path, camera,
  load order, cache state, graphics settings, cap, renderer and plugins, changing one
  switch only. Include plugin-off baseline and comparison overhead separately. Measure
  cold startup and reload separately, a fixed Freeside crowd turn, the Strip at night,
  a multi-cell walk with a reversal, and a combat replay for regressions.
  Log mean and worst frame, long-frame counts, load wall time, queue age, peak address
  space and visual errors. Repeat noisy pairs. Reject gains that move work into a stall,
  change the selected asset or cause visible streaming lag.
- Default to class A for identical outputs. Require an in-game shadow run with zero
  mismatches on exercised branches before routing. Class B for scheduling needs
  bit-identical units and a clean scenario. Class C requires an explicit tolerance
  versus the exact path and a clean scenario. Keep any unapproved visual change off.
  Record versions, both runs, mean, worst and commit in the destination project's ledger.

### Local checks at OBNG 27376cd

**Derived from local test output, 2026-12-28.** Fresh 32-bit Clang builds with the
multilib wrapper passed 17 selected [engine tests](../tests) and 7 selected
[plugin tests](../plugin/tests). These checks exercise existing OBNG logic only.

- Engine — ActorFarRateLogicTest, AnimationLazyAppendLogicTest, ArchiveLooseCheckLogicTest,
  ArchiveNamesKeepLogicTest, DdsMipmapsTest, FaceGenLoadLogicTest, FileFindCacheLogicTest,
  InflateTest, LightGeometryIndexLogicTest,
  LooseFileListLogicTest, NativeCacheTest, PoolScanLogicTest, SceneUpdateLogicTest,
  TaskEndBudgetLogicTest, TextureLockSkipLogicTest, TreeUpdateTurnsLogicTest, WavFillLogicTest.
- Plugin — DrawInstancingLogicTest, FormCastCacheLogicTest, InflateLogicTest,
  OcclusionCullLogicTest, OwnerScanHintLogicTest, SaveRefIdIndexLogicTest, TopicSortLogicTest.
- Separate 32-bit and 64-bit host runs used a temporary copy of FormCastCacheLogic with
  38 slots, a 64-bit null mask and 64-bit left shift. For each of 128 null patterns
  across slots 31–37 and two alternating patterns below them, learn a shape at handle
  0x110000 and fill at 0x222000. Slot 0 is the form. Non-null component deltas are
  +4i on even slots and −4i on odd slots. In each run all 256 reconstructed arrays matched
  the synthetic expectation. No FNV RTTI, engine object, executable or hook was tested.

[O9A97B0]: https://github.com/SurDno/tes4decomp-public/blob/56de3ba927dd75906d71ccd655642c3d5af9066f/src/Gamebryo2.0/CORELIBS/NiDX9Renderer/NiD3DShaderConstantMap.cpp#L1458
[O915D00]: https://github.com/SurDno/tes4decomp-public/blob/56de3ba927dd75906d71ccd655642c3d5af9066f/src/BSHavok/hkNiTriStripsShape.cpp#L8
[O914160]: https://github.com/SurDno/tes4decomp-public/blob/56de3ba927dd75906d71ccd655642c3d5af9066f/src/Havok/sdk/include/physics/hkcollide/shape/Mopp/hkMoppUtility.cpp#L10
[O8CE770]: https://github.com/SurDno/tes4decomp-public/blob/56de3ba927dd75906d71ccd655642c3d5af9066f/src/BSHavok/bhkCharacterPointCollector.cpp#L117
[O8AD7D0]: https://github.com/SurDno/tes4decomp-public/blob/56de3ba927dd75906d71ccd655642c3d5af9066f/src/Havok/sdk/include/physics/hkutilities/charactercontrol/characterproxy/hkCharacterProxy.cpp#L863
[O7F8DB0]: https://github.com/SurDno/tes4decomp-public/blob/56de3ba927dd75906d71ccd655642c3d5af9066f/src/BSShader/ParallaxShader.cpp#L2649
[O7F6FC0]: https://github.com/SurDno/tes4decomp-public/blob/56de3ba927dd75906d71ccd655642c3d5af9066f/src/BSShader/ParallaxShader.cpp#L2554
[O7D6940]: https://github.com/SurDno/tes4decomp-public/blob/56de3ba927dd75906d71ccd655642c3d5af9066f/src/BSShader/ShadowSceneLight.cpp#L1200
[O7D5F80]: https://github.com/SurDno/tes4decomp-public/blob/56de3ba927dd75906d71ccd655642c3d5af9066f/src/BSShader/ShadowSceneLight.cpp#L1026
[O7D59E0]: https://github.com/SurDno/tes4decomp-public/blob/56de3ba927dd75906d71ccd655642c3d5af9066f/src/BSShader/ShadowSceneLight.cpp#L364
[O7D5320]: https://github.com/SurDno/tes4decomp-public/blob/56de3ba927dd75906d71ccd655642c3d5af9066f/src/BSShader/ShadowSceneLight.cpp#L1000
[O7D1920]: https://github.com/SurDno/tes4decomp-public/blob/56de3ba927dd75906d71ccd655642c3d5af9066f/src/BSShader/BSShaderPPLightingProperty.cpp#L831
[O7C6100]: https://github.com/SurDno/tes4decomp-public/blob/56de3ba927dd75906d71ccd655642c3d5af9066f/src/BSShader/ShadowSceneNode.cpp#L204
[O7C2EC0]: https://github.com/SurDno/tes4decomp-public/blob/56de3ba927dd75906d71ccd655642c3d5af9066f/src/BSShader/TallGrassShaderProperty.cpp#L895
[O7B3DB0]: https://github.com/SurDno/tes4decomp-public/blob/56de3ba927dd75906d71ccd655642c3d5af9066f/src/BSShader/DistantLODShaderProperty.cpp#L487
[O7B3A40]: https://github.com/SurDno/tes4decomp-public/blob/56de3ba927dd75906d71ccd655642c3d5af9066f/src/BSShader/DistantLODShaderProperty.cpp#L520
[O7AE070]: https://github.com/SurDno/tes4decomp-public/blob/56de3ba927dd75906d71ccd655642c3d5af9066f/src/BSShader/BSShaderAccumulator.cpp#L1884
[O7ACF40]: https://github.com/SurDno/tes4decomp-public/blob/56de3ba927dd75906d71ccd655642c3d5af9066f/src/BSShader/BSShaderAccumulator.cpp#L1186
[O7AC9A0]: https://github.com/SurDno/tes4decomp-public/blob/56de3ba927dd75906d71ccd655642c3d5af9066f/src/BSShader/BSShaderAccumulator.cpp#L346
[O7A9820]: https://github.com/SurDno/tes4decomp-public/blob/56de3ba927dd75906d71ccd655642c3d5af9066f/src/BSShader/BSShaderAccumulator.cpp#L804
[O77AC90]: https://github.com/SurDno/tes4decomp-public/blob/56de3ba927dd75906d71ccd655642c3d5af9066f/src/Gamebryo2.0/CORELIBS/NiDX9Renderer/NiDX9TextureManager.cpp#L68
[O76FE20]: https://github.com/SurDno/tes4decomp-public/blob/56de3ba927dd75906d71ccd655642c3d5af9066f/src/Gamebryo2.0/CORELIBS/NiDX9Renderer/NiDX9ShaderDeclaration.cpp#L477
[O76BD40]: https://github.com/SurDno/tes4decomp-public/blob/56de3ba927dd75906d71ccd655642c3d5af9066f/src/Gamebryo2.0/CORELIBS/NiDX9Renderer/NiDX9Renderer.cpp#L6060
[O763130]: https://github.com/SurDno/tes4decomp-public/blob/56de3ba927dd75906d71ccd655642c3d5af9066f/src/Gamebryo2.0/CORELIBS/NiDX9Renderer/NiDX9Renderer.cpp#L3614
[O760DA0]: https://github.com/SurDno/tes4decomp-public/blob/56de3ba927dd75906d71ccd655642c3d5af9066f/src/Gamebryo2.0/CORELIBS/NiDX9Renderer/NiDX9SourceTextureData.cpp#L377
[O7425A0]: https://github.com/SurDno/tes4decomp-public/blob/56de3ba927dd75906d71ccd655642c3d5af9066f/src/SDK/zlib/zlib121/inflate.cpp#L475
[O7232B0]: https://github.com/SurDno/tes4decomp-public/blob/56de3ba927dd75906d71ccd655642c3d5af9066f/src/Gamebryo2.0/CORELIBS/NiMain/NiGeometry.cpp#L220
[O7155A0]: https://github.com/SurDno/tes4decomp-public/blob/56de3ba927dd75906d71ccd655642c3d5af9066f/src/Gamebryo2.0/CORELIBS/NiMain/NiTimeController.cpp#L109
[O712C00]: https://github.com/SurDno/tes4decomp-public/blob/56de3ba927dd75906d71ccd655642c3d5af9066f/src/Gamebryo2.0/CORELIBS/NiMain/NiStream.cpp#L435
[O712930]: https://github.com/SurDno/tes4decomp-public/blob/56de3ba927dd75906d71ccd655642c3d5af9066f/src/Gamebryo2.0/CORELIBS/NiMain/NiStream.cpp#L138
[O7120F0]: https://github.com/SurDno/tes4decomp-public/blob/56de3ba927dd75906d71ccd655642c3d5af9066f/src/Gamebryo2.0/CORELIBS/NiMain/NiStream.cpp#L291
[O70C120]: https://github.com/SurDno/tes4decomp-public/blob/56de3ba927dd75906d71ccd655642c3d5af9066f/src/Gamebryo2.0/CORELIBS/NiMain/Win32/NiAVObject_Win32.cpp#L9
[O70AC00]: https://github.com/SurDno/tes4decomp-public/blob/56de3ba927dd75906d71ccd655642c3d5af9066f/src/Gamebryo2.0/CORELIBS/NiMain/NiNode.cpp#L848
[O70AB40]: https://github.com/SurDno/tes4decomp-public/blob/56de3ba927dd75906d71ccd655642c3d5af9066f/src/Gamebryo2.0/CORELIBS/NiMain/NiNode.cpp#L733
[O70A0D0]: https://github.com/SurDno/tes4decomp-public/blob/56de3ba927dd75906d71ccd655642c3d5af9066f/src/Gamebryo2.0/CORELIBS/NiMain/NiNode.cpp#L315
[O7073D0]: https://github.com/SurDno/tes4decomp-public/blob/56de3ba927dd75906d71ccd655642c3d5af9066f/src/Gamebryo2.0/CORELIBS/NiMain/NiAVObject.cpp#L263
[O6F9980]: https://github.com/SurDno/tes4decomp-public/blob/56de3ba927dd75906d71ccd655642c3d5af9066f/src/BSShared/BSStream.cpp#L147
[O6C6910]: https://github.com/SurDno/tes4decomp-public/blob/56de3ba927dd75906d71ccd655642c3d5af9066f/src/Gamebryo2.0/CORELIBS/NiAnimation/NiControllerSequence.cpp#L221
[O6AE860]: https://github.com/SurDno/tes4decomp-public/blob/56de3ba927dd75906d71ccd655642c3d5af9066f/src/Oblivion/Audio/AudioManager.cpp#L3077
[O6AB160]: https://github.com/SurDno/tes4decomp-public/blob/56de3ba927dd75906d71ccd655642c3d5af9066f/src/Oblivion/Audio/AudioManager.cpp#L2622
[O6AABD0]: https://github.com/SurDno/tes4decomp-public/blob/56de3ba927dd75906d71ccd655642c3d5af9066f/src/Oblivion/Audio/AudioManager.cpp#L442
[O6A9E00]: https://github.com/SurDno/tes4decomp-public/blob/56de3ba927dd75906d71ccd655642c3d5af9066f/src/Oblivion/Audio/AudioManager.cpp#L283
[O6A9CD0]: https://github.com/SurDno/tes4decomp-public/blob/56de3ba927dd75906d71ccd655642c3d5af9066f/src/Oblivion/Audio/AudioManager.cpp#L230
[O683420]: https://github.com/SurDno/tes4decomp-public/blob/56de3ba927dd75906d71ccd655642c3d5af9066f/src/Oblivion/Pathfinding/PathBuilder.cpp#L313
[O67CDB0]: https://github.com/SurDno/tes4decomp-public/blob/56de3ba927dd75906d71ccd655642c3d5af9066f/src/Oblivion/AI/SpectatorPackage.cpp#L659
[O67CC60]: https://github.com/SurDno/tes4decomp-public/blob/56de3ba927dd75906d71ccd655642c3d5af9066f/src/Oblivion/AI/SpectatorPackage.cpp#L168
[O67C880]: https://github.com/SurDno/tes4decomp-public/blob/56de3ba927dd75906d71ccd655642c3d5af9066f/src/Oblivion/AI/SpectatorPackage.cpp#L863
[O67B1E0]: https://github.com/SurDno/tes4decomp-public/blob/56de3ba927dd75906d71ccd655642c3d5af9066f/src/Oblivion/AI/ProcessLists.cpp#L4040
[O677EC0]: https://github.com/SurDno/tes4decomp-public/blob/56de3ba927dd75906d71ccd655642c3d5af9066f/src/Oblivion/AI/ProcessLists.cpp#L3792
[O674820]: https://github.com/SurDno/tes4decomp-public/blob/56de3ba927dd75906d71ccd655642c3d5af9066f/src/Oblivion/AI/ProcessLists.cpp#L3968
[O665260]: https://github.com/SurDno/tes4decomp-public/blob/56de3ba927dd75906d71ccd655642c3d5af9066f/src/Oblivion/AI/PlayerCharacter.cpp#L6875
[O6411E0]: https://github.com/SurDno/tes4decomp-public/blob/56de3ba927dd75906d71ccd655642c3d5af9066f/src/Oblivion/AI/HighProcess.cpp#L10657
[O6384B0]: https://github.com/SurDno/tes4decomp-public/blob/56de3ba927dd75906d71ccd655642c3d5af9066f/src/Oblivion/AI/HighProcess.cpp#L9480
[O615010]: https://github.com/SurDno/tes4decomp-public/blob/56de3ba927dd75906d71ccd655642c3d5af9066f/src/Oblivion/AI/CombatController.cpp#L1710
[O603CA0]: https://github.com/SurDno/tes4decomp-public/blob/56de3ba927dd75906d71ccd655642c3d5af9066f/src/Oblivion/AI/Actor.cpp#L15609
[O5F3140]: https://github.com/SurDno/tes4decomp-public/blob/56de3ba927dd75906d71ccd655642c3d5af9066f/src/Oblivion/AI/Actor.cpp#L5465
[O5E6110]: https://github.com/SurDno/tes4decomp-public/blob/56de3ba927dd75906d71ccd655642c3d5af9066f/src/Oblivion/AI/Actor.cpp#L1323
[O5ADB40]: https://github.com/SurDno/tes4decomp-public/blob/56de3ba927dd75906d71ccd655642c3d5af9066f/src/Oblivion/Interface/Menus/LoadingMenu.cpp#L585
[O591360]: https://github.com/SurDno/tes4decomp-public/blob/56de3ba927dd75906d71ccd655642c3d5af9066f/src/Oblivion/Interface/TileImage.cpp#L97
[O585220]: https://github.com/SurDno/tes4decomp-public/blob/56de3ba927dd75906d71ccd655642c3d5af9066f/src/Oblivion/Interface/Menu.cpp#L379
[O563F20]: https://github.com/SurDno/tes4decomp-public/blob/56de3ba927dd75906d71ccd655642c3d5af9066f/src/TESShared/SpeedTree/BSTreeNode.cpp#L411
[O559190]: https://github.com/SurDno/tes4decomp-public/blob/56de3ba927dd75906d71ccd655642c3d5af9066f/src/TESShared/FaceGen/BSFaceGenModel.cpp#L550
[O558520]: https://github.com/SurDno/tes4decomp-public/blob/56de3ba927dd75906d71ccd655642c3d5af9066f/src/TESShared/FaceGen/BSFaceGenModel.cpp#L604
[O553620]: https://github.com/SurDno/tes4decomp-public/blob/56de3ba927dd75906d71ccd655642c3d5af9066f/src/TESShared/FaceGen/BSFaceGenManager.cpp#L1023
[O5517F0]: https://github.com/SurDno/tes4decomp-public/blob/56de3ba927dd75906d71ccd655642c3d5af9066f/src/TESShared/FaceGen/BSFaceGenManager.cpp#L238
[O5516B0]: https://github.com/SurDno/tes4decomp-public/blob/56de3ba927dd75906d71ccd655642c3d5af9066f/src/TESShared/FaceGen/BSFaceGenManager.cpp#L216
[O53D7A0]: https://github.com/SurDno/tes4decomp-public/blob/56de3ba927dd75906d71ccd655642c3d5af9066f/src/Gamebryo2.0/CORELIBS/NiMain/NiTransform.cpp#L25
[O536E10]: https://github.com/SurDno/tes4decomp-public/blob/56de3ba927dd75906d71ccd655642c3d5af9066f/src/TESShared/Havok/TESTrapListener.cpp#L278
[O530DB0]: https://github.com/SurDno/tes4decomp-public/blob/56de3ba927dd75906d71ccd655642c3d5af9066f/src/TESShared/TESTopicInfo.cpp#L508
[O52F6D0]: https://github.com/SurDno/tes4decomp-public/blob/56de3ba927dd75906d71ccd655642c3d5af9066f/src/TESShared/TESTopic.cpp#L1395
[O52F690]: https://github.com/SurDno/tes4decomp-public/blob/56de3ba927dd75906d71ccd655642c3d5af9066f/src/TESShared/TESTopic.cpp#L686
[O52D2C0]: https://github.com/SurDno/tes4decomp-public/blob/56de3ba927dd75906d71ccd655642c3d5af9066f/src/TESShared/TESRace.cpp#L1276
[O523220]: https://github.com/SurDno/tes4decomp-public/blob/56de3ba927dd75906d71ccd655642c3d5af9066f/src/TESShared/TESNPC.cpp#L1859
[O4F1990]: https://github.com/SurDno/tes4decomp-public/blob/56de3ba927dd75906d71ccd655642c3d5af9066f/src/TESShared/TESWorldSpace.cpp#L2293
[O4EBDA0]: https://github.com/SurDno/tes4decomp-public/blob/56de3ba927dd75906d71ccd655642c3d5af9066f/src/TESShared/TESTerrainLODManager.cpp#L1043
[O4E3F30]: https://github.com/SurDno/tes4decomp-public/blob/56de3ba927dd75906d71ccd655642c3d5af9066f/src/TESShared/TESObjectREFR.cpp#L2994
[O4D9310]: https://github.com/SurDno/tes4decomp-public/blob/56de3ba927dd75906d71ccd655642c3d5af9066f/src/TESShared/TESObjectREFR.cpp#L7114
[O4D4970]: https://github.com/SurDno/tes4decomp-public/blob/56de3ba927dd75906d71ccd655642c3d5af9066f/src/TESShared/TESObjectCELL.cpp#L991
[O4D16D0]: https://github.com/SurDno/tes4decomp-public/blob/56de3ba927dd75906d71ccd655642c3d5af9066f/src/TESShared/TESObjectCELL.cpp#L6389
[O4CCC50]: https://github.com/SurDno/tes4decomp-public/blob/56de3ba927dd75906d71ccd655642c3d5af9066f/src/TESShared/TESObjectCELL.cpp#L517
[O4CB8C0]: https://github.com/SurDno/tes4decomp-public/blob/56de3ba927dd75906d71ccd655642c3d5af9066f/src/TESShared/TESObjectCELL.cpp#L761
[O4CB790]: https://github.com/SurDno/tes4decomp-public/blob/56de3ba927dd75906d71ccd655642c3d5af9066f/src/TESShared/TESObjectCELL.cpp#L4186
[O4CB670]: https://github.com/SurDno/tes4decomp-public/blob/56de3ba927dd75906d71ccd655642c3d5af9066f/src/TESShared/TESObjectCELL.cpp#L4231
[O4A0920]: https://github.com/SurDno/tes4decomp-public/blob/56de3ba927dd75906d71ccd655642c3d5af9066f/src/TESShared/BSFadeNode.cpp#L323
[O49BEF0]: https://github.com/SurDno/tes4decomp-public/blob/56de3ba927dd75906d71ccd655642c3d5af9066f/src/TESShared/TESWater.cpp#L1229
[O498F00]: https://github.com/SurDno/tes4decomp-public/blob/56de3ba927dd75906d71ccd655642c3d5af9066f/src/TESShared/SleepManager.cpp#L18
[O48E740]: https://github.com/SurDno/tes4decomp-public/blob/56de3ba927dd75906d71ccd655642c3d5af9066f/src/TESShared/InventoryChanges.cpp#L2340
[O483B60]: https://github.com/SurDno/tes4decomp-public/blob/56de3ba927dd75906d71ccd655642c3d5af9066f/src/TESShared/GridDistant.cpp#L176
[O47CA90]: https://github.com/SurDno/tes4decomp-public/blob/56de3ba927dd75906d71ccd655642c3d5af9066f/src/TESShared/BSBipNode.cpp#L357
[O47C930]: https://github.com/SurDno/tes4decomp-public/blob/56de3ba927dd75906d71ccd655642c3d5af9066f/src/Gamebryo2.0/CORELIBS/NiMain/NiAVObject.inl#L339
[O476D10]: https://github.com/SurDno/tes4decomp-public/blob/56de3ba927dd75906d71ccd655642c3d5af9066f/src/TESShared/Animation.cpp#L2970
[O475D80]: https://github.com/SurDno/tes4decomp-public/blob/56de3ba927dd75906d71ccd655642c3d5af9066f/src/TESShared/Animation.cpp#L2866
[O474070]: https://github.com/SurDno/tes4decomp-public/blob/56de3ba927dd75906d71ccd655642c3d5af9066f/src/TESShared/Animation.cpp#L2260
[O473200]: https://github.com/SurDno/tes4decomp-public/blob/56de3ba927dd75906d71ccd655642c3d5af9066f/src/TESShared/Animation.cpp#L731
[O471F20]: https://github.com/SurDno/tes4decomp-public/blob/56de3ba927dd75906d71ccd655642c3d5af9066f/src/TESShared/Animation.cpp#L1874
[O466E80]: https://github.com/SurDno/tes4decomp-public/blob/56de3ba927dd75906d71ccd655642c3d5af9066f/src/TESShared/FormComponentCollection.cpp#L65
[O45E0D0]: https://github.com/SurDno/tes4decomp-public/blob/56de3ba927dd75906d71ccd655642c3d5af9066f/src/TESShared/TESSaveLoadGame.cpp#L3646
[O450550]: https://github.com/SurDno/tes4decomp-public/blob/56de3ba927dd75906d71ccd655642c3d5af9066f/src/TESShared/TESFile.cpp#L1007
[O446B90]: https://github.com/SurDno/tes4decomp-public/blob/56de3ba927dd75906d71ccd655642c3d5af9066f/src/TESShared/TESDataHandler.cpp#L400
[O444FB0]: https://github.com/SurDno/tes4decomp-public/blob/56de3ba927dd75906d71ccd655642c3d5af9066f/src/TESShared/TES.cpp#L3432
[O43FED0]: https://github.com/SurDno/tes4decomp-public/blob/56de3ba927dd75906d71ccd655642c3d5af9066f/src/TESShared/TES.cpp#L768
[O43D000]: https://github.com/SurDno/tes4decomp-public/blob/56de3ba927dd75906d71ccd655642c3d5af9066f/src/TESShared/ModelLoader.cpp#L3605
[O43CDE0]: https://github.com/SurDno/tes4decomp-public/blob/56de3ba927dd75906d71ccd655642c3d5af9066f/src/TESShared/ModelLoader.cpp#L4894
[O439EB0]: https://github.com/SurDno/tes4decomp-public/blob/56de3ba927dd75906d71ccd655642c3d5af9066f/src/TESShared/ModelLoader.cpp#L4465
[O438540]: https://github.com/SurDno/tes4decomp-public/blob/56de3ba927dd75906d71ccd655642c3d5af9066f/src/TESShared/ModelLoader.cpp#L2571
[O435830]: https://github.com/SurDno/tes4decomp-public/blob/56de3ba927dd75906d71ccd655642c3d5af9066f/src/TESShared/ModelLoader.cpp#L5667
[O435300]: https://github.com/SurDno/tes4decomp-public/blob/56de3ba927dd75906d71ccd655642c3d5af9066f/src/TESShared/ModelLoader.cpp#L4128
[O433590]: https://github.com/SurDno/tes4decomp-public/blob/56de3ba927dd75906d71ccd655642c3d5af9066f/src/TESShared/IOManager.cpp#L968
[O433180]: https://github.com/SurDno/tes4decomp-public/blob/56de3ba927dd75906d71ccd655642c3d5af9066f/src/TESShared/IOManager.cpp#L487
[O432130]: https://github.com/SurDno/tes4decomp-public/blob/56de3ba927dd75906d71ccd655642c3d5af9066f/src/TESShared/IOManager.cpp#L174
[O431800]: https://github.com/SurDno/tes4decomp-public/blob/56de3ba927dd75906d71ccd655642c3d5af9066f/src/TESShared/FileIO/FileFinder.cpp#L134
[O431020]: https://github.com/SurDno/tes4decomp-public/blob/56de3ba927dd75906d71ccd655642c3d5af9066f/src/TESShared/FileIO/FileFinder.cpp#L88
[O42CC00]: https://github.com/SurDno/tes4decomp-public/blob/56de3ba927dd75906d71ccd655642c3d5af9066f/src/TESShared/FileIO/Archive.cpp#L1698
[O42C970]: https://github.com/SurDno/tes4decomp-public/blob/56de3ba927dd75906d71ccd655642c3d5af9066f/src/TESShared/FileIO/Archive.cpp#L1077
[O42C6F0]: https://github.com/SurDno/tes4decomp-public/blob/56de3ba927dd75906d71ccd655642c3d5af9066f/src/TESShared/FileIO/Archive.cpp#L491
[O42C1D0]: https://github.com/SurDno/tes4decomp-public/blob/56de3ba927dd75906d71ccd655642c3d5af9066f/src/TESShared/FileIO/Archive.cpp#L287
[O424B10]: https://github.com/SurDno/tes4decomp-public/blob/56de3ba927dd75906d71ccd655642c3d5af9066f/src/TESShared/ExtraDataList.cpp#L5478
[O424A70]: https://github.com/SurDno/tes4decomp-public/blob/56de3ba927dd75906d71ccd655642c3d5af9066f/src/TESShared/ExtraDataList.cpp#L5765
[O40D800]: https://github.com/SurDno/tes4decomp-public/blob/56de3ba927dd75906d71ccd655642c3d5af9066f/src/Oblivion/Misc/Main.cpp#L2293
[O4073D0]: https://github.com/SurDno/tes4decomp-public/blob/56de3ba927dd75906d71ccd655642c3d5af9066f/src/Oblivion/Misc/Main.cpp#L3633
[O402740]: https://github.com/SurDno/tes4decomp-public/blob/56de3ba927dd75906d71ccd655642c3d5af9066f/src/TESShared/TES.cpp#L2551
[O402480]: https://github.com/SurDno/tes4decomp-public/blob/56de3ba927dd75906d71ccd655642c3d5af9066f/src/SDK/BSMemory/MemoryPool.cpp#L172
[FFBB880]: https://github.com/momusdigital/fnv_decomp/blob/9b5571ae87237612ecf9f84b9de5b4f12fe0d106/src/generated/setting_eh_initializers.cpp#L151
[FFBB7E0]: https://github.com/momusdigital/fnv_decomp/blob/9b5571ae87237612ecf9f84b9de5b4f12fe0d106/src/generated/setting_eh_initializers.cpp#L148
[FFA9800]: https://github.com/momusdigital/fnv_decomp/blob/9b5571ae87237612ecf9f84b9de5b4f12fe0d106/src/generated/global_object_initializers.cpp#L12188
[FFA2F90]: https://github.com/momusdigital/fnv_decomp/blob/9b5571ae87237612ecf9f84b9de5b4f12fe0d106/src/generated/global_object_initializers.cpp#L11530
[FF38360]: https://github.com/momusdigital/fnv_decomp/blob/9b5571ae87237612ecf9f84b9de5b4f12fe0d106/src/generated/global_object_initializers.cpp#L328
[FEE6E1C]: https://github.com/momusdigital/fnv_decomp/blob/9b5571ae87237612ecf9f84b9de5b4f12fe0d106/src/unmapped/d3dx9shader.cpp#L89
[FE90B10]: https://github.com/momusdigital/fnv_decomp/blob/9b5571ae87237612ecf9f84b9de5b4f12fe0d106/src/gamebryo2.2/corelibs/niconsolerenderer/niconsolepersistentsrctexturerendererdata.cpp#L2238
[FE8C1E0]: https://github.com/momusdigital/fnv_decomp/blob/9b5571ae87237612ecf9f84b9de5b4f12fe0d106/src/gamebryo2.2/corelibs/niconsolerenderer/niconsolevbmanager.cpp#L273
[FE76770]: https://github.com/momusdigital/fnv_decomp/blob/9b5571ae87237612ecf9f84b9de5b4f12fe0d106/src/gamebryo2.2/corelibs/niconsolerenderer/niconsolerenderer_rtm_variant.cpp#L25103
[FE68A80]: https://github.com/momusdigital/fnv_decomp/blob/9b5571ae87237612ecf9f84b9de5b4f12fe0d106/src/staging/blk_00e60000_o2.cpp#L9495
[FD54CD0]: https://github.com/momusdigital/fnv_decomp/blob/9b5571ae87237612ecf9f84b9de5b4f12fe0d106/src/havok/physics/internal/collide/mopp/builder/mediator/cachedshape/hkpmoppcachedshapemediator.cpp#L97
[FCD32B0]: https://github.com/momusdigital/fnv_decomp/blob/9b5571ae87237612ecf9f84b9de5b4f12fe0d106/src/staging/blk_00cc0000_o2.cpp#L23568
[FCCA0E0]: https://github.com/momusdigital/fnv_decomp/blob/9b5571ae87237612ecf9f84b9de5b4f12fe0d106/src/staging/blk_00cc0000_o2.cpp#L8015
[FCAFBD0]: https://github.com/momusdigital/fnv_decomp/blob/9b5571ae87237612ecf9f84b9de5b4f12fe0d106/src/havok/physics/utilities/charactercontrol/characterproxy/hkpcharacterproxy.cpp#L275
[FCA45B0]: https://github.com/momusdigital/fnv_decomp/blob/9b5571ae87237612ecf9f84b9de5b4f12fe0d106/src/staging/blk_00ca0000_o2_rtm_variant.cpp#L9964
[FCA3C40]: https://github.com/momusdigital/fnv_decomp/blob/9b5571ae87237612ecf9f84b9de5b4f12fe0d106/src/staging/blk_00ca0000_od_o2_nood_variant.cpp#L587
[FC4EE90]: https://github.com/momusdigital/fnv_decomp/blob/9b5571ae87237612ecf9f84b9de5b4f12fe0d106/src/fallout_shared/bgsdecalmanager_ob1_variant.cpp#L58
[FC3DBF0]: https://github.com/momusdigital/fnv_decomp/blob/9b5571ae87237612ecf9f84b9de5b4f12fe0d106/src/staging/blk_00c20000_od_ob1_variant.cpp#L4008
[FC3A8A0]: https://github.com/momusdigital/fnv_decomp/blob/9b5571ae87237612ecf9f84b9de5b4f12fe0d106/src/fallout_shared/modelloader.cpp#L12295
[FBBD880]: https://github.com/momusdigital/fnv_decomp/blob/9b5571ae87237612ecf9f84b9de5b4f12fe0d106/src/bsshader/lighting30shader.cpp#L1163
[FBBC050]: https://github.com/momusdigital/fnv_decomp/blob/9b5571ae87237612ecf9f84b9de5b4f12fe0d106/src/bsshader/lighting30shader.cpp#L2910
[FBB4740]: https://github.com/momusdigital/fnv_decomp/blob/9b5571ae87237612ecf9f84b9de5b4f12fe0d106/src/staging/blk_00ba0000_o2.cpp#L19372
[FBA01A0]: https://github.com/momusdigital/fnv_decomp/blob/9b5571ae87237612ecf9f84b9de5b4f12fe0d106/src/staging/blk_00ba0000_o2.cpp#L17047
[FB9F6A0]: https://github.com/momusdigital/fnv_decomp/blob/9b5571ae87237612ecf9f84b9de5b4f12fe0d106/src/bsshader/shadowscenelight.cpp#L193
[FB9F480]: https://github.com/momusdigital/fnv_decomp/blob/9b5571ae87237612ecf9f84b9de5b4f12fe0d106/src/bsshader/shadowscenelight.cpp#L1167
[FB9EF30]: https://github.com/momusdigital/fnv_decomp/blob/9b5571ae87237612ecf9f84b9de5b4f12fe0d106/src/bsshader/shadowscenelight.cpp#L841
[FB9DCB0]: https://github.com/momusdigital/fnv_decomp/blob/9b5571ae87237612ecf9f84b9de5b4f12fe0d106/src/bsshader/shadowscenenode.cpp#L1140
[FB9A120]: https://github.com/momusdigital/fnv_decomp/blob/9b5571ae87237612ecf9f84b9de5b4f12fe0d106/src/bsshader/bsbatchrenderer.cpp#L3749
[FB99E20]: https://github.com/momusdigital/fnv_decomp/blob/9b5571ae87237612ecf9f84b9de5b4f12fe0d106/src/bsshader/bsbatchrenderer.cpp#L3637
[FB99110]: https://github.com/momusdigital/fnv_decomp/blob/9b5571ae87237612ecf9f84b9de5b4f12fe0d106/src/bsshader/bsbatchrenderer.cpp#L2609
[FB98E80]: https://github.com/momusdigital/fnv_decomp/blob/9b5571ae87237612ecf9f84b9de5b4f12fe0d106/src/bsshader/bsbatchrenderer.cpp#L1486
[FB7E330]: https://github.com/momusdigital/fnv_decomp/blob/9b5571ae87237612ecf9f84b9de5b4f12fe0d106/src/gamebryo2.2/corelibs/niconsolerenderer/nid3dshaderconstantmap.cpp#L756
[FB67BE0]: https://github.com/momusdigital/fnv_decomp/blob/9b5571ae87237612ecf9f84b9de5b4f12fe0d106/src/bsshader/bsshaderpplightingproperty.cpp#L2953
[FB65C60]: https://github.com/momusdigital/fnv_decomp/blob/9b5571ae87237612ecf9f84b9de5b4f12fe0d106/src/bsshader/bsshaderaccumulator.cpp#L1113
[FB65AE0]: https://github.com/momusdigital/fnv_decomp/blob/9b5571ae87237612ecf9f84b9de5b4f12fe0d106/src/bsshader/bsshaderaccumulator.cpp#L1165
[FB650C0]: https://github.com/momusdigital/fnv_decomp/blob/9b5571ae87237612ecf9f84b9de5b4f12fe0d106/src/bsshader/bsshaderaccumulator.cpp#L1549
[FB64F90]: https://github.com/momusdigital/fnv_decomp/blob/9b5571ae87237612ecf9f84b9de5b4f12fe0d106/src/bsshader/bsshaderaccumulator.cpp#L817
[FB63070]: https://github.com/momusdigital/fnv_decomp/blob/9b5571ae87237612ecf9f84b9de5b4f12fe0d106/src/staging/blk_00b60000_o2.cpp#L1355
[FB61940]: https://github.com/momusdigital/fnv_decomp/blob/9b5571ae87237612ecf9f84b9de5b4f12fe0d106/src/fallout_shared/tesland_iso_variant.cpp#L31
[FB617B0]: https://github.com/momusdigital/fnv_decomp/blob/9b5571ae87237612ecf9f84b9de5b4f12fe0d106/src/fallout_shared/tes_o2_variant.cpp#L420
[FB60790]: https://github.com/momusdigital/fnv_decomp/blob/9b5571ae87237612ecf9f84b9de5b4f12fe0d106/src/staging/blk_00b60000_o2.cpp#L13362
[FB5B260]: https://github.com/momusdigital/fnv_decomp/blob/9b5571ae87237612ecf9f84b9de5b4f12fe0d106/src/bsshader/shadowscenenode.cpp#L4183
[FB4E490]: https://github.com/momusdigital/fnv_decomp/blob/9b5571ae87237612ecf9f84b9de5b4f12fe0d106/src/bsshader/bsfadenode.cpp#L994
[FB44000]: https://github.com/momusdigital/fnv_decomp/blob/9b5571ae87237612ecf9f84b9de5b4f12fe0d106/third_party/zlib-1.2.1/inflate.c#L542
[FAFE220]: https://github.com/momusdigital/fnv_decomp/blob/9b5571ae87237612ecf9f84b9de5b4f12fe0d106/src/bssystem/filefinder.cpp#L152
[FAFE0D0]: https://github.com/momusdigital/fnv_decomp/blob/9b5571ae87237612ecf9f84b9de5b4f12fe0d106/src/bssystem/filefinder.cpp#L33
[FAFC720]: https://github.com/momusdigital/fnv_decomp/blob/9b5571ae87237612ecf9f84b9de5b4f12fe0d106/src/bssystem/archive.cpp#L1469
[FAFC0E0]: https://github.com/momusdigital/fnv_decomp/blob/9b5571ae87237612ecf9f84b9de5b4f12fe0d106/src/bssystem/archive.cpp#L5873
[FAFB190]: https://github.com/momusdigital/fnv_decomp/blob/9b5571ae87237612ecf9f84b9de5b4f12fe0d106/src/staging/blk_00ae0000_od_ob1.cpp#L35
[FAFB170]: https://github.com/momusdigital/fnv_decomp/blob/9b5571ae87237612ecf9f84b9de5b4f12fe0d106/src/bssystem/archive.cpp#L420
[FAF96D0]: https://github.com/momusdigital/fnv_decomp/blob/9b5571ae87237612ecf9f84b9de5b4f12fe0d106/src/bssystem/archive.cpp#L2461
[FAF4470]: https://github.com/momusdigital/fnv_decomp/blob/9b5571ae87237612ecf9f84b9de5b4f12fe0d106/src/bssystem/archive.cpp#L297
[FAEBFF0]: https://github.com/momusdigital/fnv_decomp/blob/9b5571ae87237612ecf9f84b9de5b4f12fe0d106/src/staging/blk_00ae0000_od_ob1_variant.cpp#L3811
[FAEB270]: https://github.com/momusdigital/fnv_decomp/blob/9b5571ae87237612ecf9f84b9de5b4f12fe0d106/src/staging/blk_00ae0000_od.cpp#L5427
[FAE7050]: https://github.com/momusdigital/fnv_decomp/blob/9b5571ae87237612ecf9f84b9de5b4f12fe0d106/src/bsaudio/bsaudiomanager_ob1_variant.cpp#L4707
[FADD1E0]: https://github.com/momusdigital/fnv_decomp/blob/9b5571ae87237612ecf9f84b9de5b4f12fe0d106/src/bsaudio/bsaudiomanager_ob1_variant.cpp#L9000
[FADA1D0]: https://github.com/momusdigital/fnv_decomp/blob/9b5571ae87237612ecf9f84b9de5b4f12fe0d106/src/bsaudio/bsaudiomanager.cpp#L624
[FAA6F90]: https://github.com/momusdigital/fnv_decomp/blob/9b5571ae87237612ecf9f84b9de5b4f12fe0d106/src/bscore/memorypool.cpp#L203
[FAA6EB0]: https://github.com/momusdigital/fnv_decomp/blob/9b5571ae87237612ecf9f84b9de5b4f12fe0d106/src/bscore/memorypool.cpp#L95
[FAA6DB0]: https://github.com/momusdigital/fnv_decomp/blob/9b5571ae87237612ecf9f84b9de5b4f12fe0d106/src/bscore/memorypool.cpp#L31
[FAA6AA0]: https://github.com/momusdigital/fnv_decomp/blob/9b5571ae87237612ecf9f84b9de5b4f12fe0d106/src/bscore/memorypool.cpp#L252
[FA760C0]: https://github.com/momusdigital/fnv_decomp/blob/9b5571ae87237612ecf9f84b9de5b4f12fe0d106/src/gamebryo2.2/corelibs/nimain/nitristripsdata_o2_variant.cpp#L47
[FA6CD60]: https://github.com/momusdigital/fnv_decomp/blob/9b5571ae87237612ecf9f84b9de5b4f12fe0d106/src/gamebryo2.2/corelibs/nimain/nitimecontroller.cpp#L865
[FA6C900]: https://github.com/momusdigital/fnv_decomp/blob/9b5571ae87237612ecf9f84b9de5b4f12fe0d106/src/gamebryo2.2/corelibs/nimain/bsdismemberskininstance_o2_variant.cpp#L341
[FA68C60]: https://github.com/momusdigital/fnv_decomp/blob/9b5571ae87237612ecf9f84b9de5b4f12fe0d106/src/gamebryo2.2/corelibs/nimain/console/niavobject_console.cpp#L4
[FA68BF0]: https://github.com/momusdigital/fnv_decomp/blob/9b5571ae87237612ecf9f84b9de5b4f12fe0d106/src/gamebryo2.2/corelibs/nimain/console/nitransform.inl#L4
[FA65C60]: https://github.com/momusdigital/fnv_decomp/blob/9b5571ae87237612ecf9f84b9de5b4f12fe0d106/src/gamebryo2.2/corelibs/nimain/nistream.cpp#L3433
[FA64CA0]: https://github.com/momusdigital/fnv_decomp/blob/9b5571ae87237612ecf9f84b9de5b4f12fe0d106/src/gamebryo2.2/corelibs/nimain/nistream.cpp#L2622
[FA64940]: https://github.com/momusdigital/fnv_decomp/blob/9b5571ae87237612ecf9f84b9de5b4f12fe0d106/src/gamebryo2.2/corelibs/nimain/nistream.cpp#L2317
[FA64740]: https://github.com/momusdigital/fnv_decomp/blob/9b5571ae87237612ecf9f84b9de5b4f12fe0d106/src/gamebryo2.2/corelibs/nimain/nistream.cpp#L2235
[FA644F0]: https://github.com/momusdigital/fnv_decomp/blob/9b5571ae87237612ecf9f84b9de5b4f12fe0d106/src/gamebryo2.2/corelibs/nimain/nistream.cpp#L320
[FA5F8B0]: https://github.com/momusdigital/fnv_decomp/blob/9b5571ae87237612ecf9f84b9de5b4f12fe0d106/src/staging/blk_00a40000_o2.cpp#L4125
[FA5E560]: https://github.com/momusdigital/fnv_decomp/blob/9b5571ae87237612ecf9f84b9de5b4f12fe0d106/src/gamebryo2.2/corelibs/nimain/ninode.cpp#L123
[FA5DD70]: https://github.com/momusdigital/fnv_decomp/blob/9b5571ae87237612ecf9f84b9de5b4f12fe0d106/src/gamebryo2.2/corelibs/nimain/ninode.cpp#L236
[FA5DBE0]: https://github.com/momusdigital/fnv_decomp/blob/9b5571ae87237612ecf9f84b9de5b4f12fe0d106/src/gamebryo2.2/corelibs/nimain/ninode.cpp#L421
[FA59E00]: https://github.com/momusdigital/fnv_decomp/blob/9b5571ae87237612ecf9f84b9de5b4f12fe0d106/src/gamebryo2.2/corelibs/nimain/niavobject.cpp#L387
[FA1FA20]: https://github.com/momusdigital/fnv_decomp/blob/9b5571ae87237612ecf9f84b9de5b4f12fe0d106/src/bsmenu/tileimage.cpp#L341
[FA1C9B0]: https://github.com/momusdigital/fnv_decomp/blob/9b5571ae87237612ecf9f84b9de5b4f12fe0d106/src/bsmenu/menu.cpp#L221
[F9869A0]: https://github.com/momusdigital/fnv_decomp/blob/9b5571ae87237612ecf9f84b9de5b4f12fe0d106/src/fallout/ai/combat/combatgroup.cpp#L2180
[F9867D0]: https://github.com/momusdigital/fnv_decomp/blob/9b5571ae87237612ecf9f84b9de5b4f12fe0d106/src/fallout/ai/combat/combatgroup.cpp#L1700
[F986410]: https://github.com/momusdigital/fnv_decomp/blob/9b5571ae87237612ecf9f84b9de5b4f12fe0d106/src/fallout/ai/combat/combatgroup.cpp#L9265
[F97F930]: https://github.com/momusdigital/fnv_decomp/blob/9b5571ae87237612ecf9f84b9de5b4f12fe0d106/src/fallout/ai/combatcontroller.cpp#L1056
[F978420]: https://github.com/momusdigital/fnv_decomp/blob/9b5571ae87237612ecf9f84b9de5b4f12fe0d106/src/fallout/ai/processlists.cpp#L3868
[F96E3C0]: https://github.com/momusdigital/fnv_decomp/blob/9b5571ae87237612ecf9f84b9de5b4f12fe0d106/src/fallout/ai/processlists.cpp#L3078
[F96C970]: https://github.com/momusdigital/fnv_decomp/blob/9b5571ae87237612ecf9f84b9de5b4f12fe0d106/src/fallout/ai/processlists.cpp#L2431
[F96C860]: https://github.com/momusdigital/fnv_decomp/blob/9b5571ae87237612ecf9f84b9de5b4f12fe0d106/src/fallout/ai/processlists.cpp#L2821
[F952C30]: https://github.com/momusdigital/fnv_decomp/blob/9b5571ae87237612ecf9f84b9de5b4f12fe0d106/src/fallout/ai/playercharacter.cpp#L28883
[F905820]: https://github.com/momusdigital/fnv_decomp/blob/9b5571ae87237612ecf9f84b9de5b4f12fe0d106/src/bscore/bssimplelist.inl#L20
[F8ED420]: https://github.com/momusdigital/fnv_decomp/blob/9b5571ae87237612ecf9f84b9de5b4f12fe0d106/src/fallout/ai/highprocess.cpp#L18206
[F8E40D0]: https://github.com/momusdigital/fnv_decomp/blob/9b5571ae87237612ecf9f84b9de5b4f12fe0d106/src/fallout/ai/highprocess.cpp#L2551
[F88DB20]: https://github.com/momusdigital/fnv_decomp/blob/9b5571ae87237612ecf9f84b9de5b4f12fe0d106/src/fallout_shared/tesobjectrefr.cpp#L47406
[F888B50]: https://github.com/momusdigital/fnv_decomp/blob/9b5571ae87237612ecf9f84b9de5b4f12fe0d106/src/fallout/ai/actor.cpp#L129062
[F871290]: https://github.com/momusdigital/fnv_decomp/blob/9b5571ae87237612ecf9f84b9de5b4f12fe0d106/src/fallout/misc/main.cpp#L8879
[F86FBE0]: https://github.com/momusdigital/fnv_decomp/blob/9b5571ae87237612ecf9f84b9de5b4f12fe0d106/src/fallout/misc/main.cpp#L1600
[F86F6A0]: https://github.com/momusdigital/fnv_decomp/blob/9b5571ae87237612ecf9f84b9de5b4f12fe0d106/src/fallout/misc/main.cpp#L2955
[F861B70]: https://github.com/momusdigital/fnv_decomp/blob/9b5571ae87237612ecf9f84b9de5b4f12fe0d106/src/fallout_shared/tessaveloadgame.cpp#L6196
[F85A520]: https://github.com/momusdigital/fnv_decomp/blob/9b5571ae87237612ecf9f84b9de5b4f12fe0d106/src/fallout_shared/tessaveloadgame.cpp#L8621
[F857A10]: https://github.com/momusdigital/fnv_decomp/blob/9b5571ae87237612ecf9f84b9de5b4f12fe0d106/src/fallout_shared/tessaveloadgame.cpp#L3907
[F8300C0]: https://github.com/momusdigital/fnv_decomp/blob/9b5571ae87237612ecf9f84b9de5b4f12fe0d106/src/fallout/audio/falloutaudiomedia.cpp#L897
[F78A230]: https://github.com/momusdigital/fnv_decomp/blob/9b5571ae87237612ecf9f84b9de5b4f12fe0d106/src/fallout/interface/menus/loadingmenu.cpp#L535
[F789820]: https://github.com/momusdigital/fnv_decomp/blob/9b5571ae87237612ecf9f84b9de5b4f12fe0d106/src/fallout/interface/menus/loadingmenu.cpp#L1447
[F6FE330]: https://github.com/momusdigital/fnv_decomp/blob/9b5571ae87237612ecf9f84b9de5b4f12fe0d106/src/bgsterrainnode.cpp#L869
[F6FDAA0]: https://github.com/momusdigital/fnv_decomp/blob/9b5571ae87237612ecf9f84b9de5b4f12fe0d106/src/bgsterrainnode.cpp#L771
[F6FCA90]: https://github.com/momusdigital/fnv_decomp/blob/9b5571ae87237612ecf9f84b9de5b4f12fe0d106/src/fallout_shared/distant%20terrain%20system/bgsterrainmanager.cpp#L378
[F6F8B40]: https://github.com/momusdigital/fnv_decomp/blob/9b5571ae87237612ecf9f84b9de5b4f12fe0d106/src/fallout_shared/distant%20terrain%20system/bgsdistanttreeblock.cpp#L519
[F6F5CA0]: https://github.com/momusdigital/fnv_decomp/blob/9b5571ae87237612ecf9f84b9de5b4f12fe0d106/src/fallout_shared/distant%20terrain%20system/bgsdistantobjectblock.cpp#L865
[F6EAE40]: https://github.com/momusdigital/fnv_decomp/blob/9b5571ae87237612ecf9f84b9de5b4f12fe0d106/src/fallout_shared/pathfinding/pathmanager_ctxr_variant.cpp#L1415
[F66C070]: https://github.com/momusdigital/fnv_decomp/blob/9b5571ae87237612ecf9f84b9de5b4f12fe0d106/src/fallout_shared/speedtree/bstreenode.cpp#L626
[F65C2C0]: https://github.com/momusdigital/fnv_decomp/blob/9b5571ae87237612ecf9f84b9de5b4f12fe0d106/src/fallout_shared/facegen/bsfacegenmodel.cpp#L296
[F65BF80]: https://github.com/momusdigital/fnv_decomp/blob/9b5571ae87237612ecf9f84b9de5b4f12fe0d106/src/fallout_shared/facegen/bsfacegenmodel.cpp#L937
[F659780]: https://github.com/momusdigital/fnv_decomp/blob/9b5571ae87237612ecf9f84b9de5b4f12fe0d106/src/fallout_shared/facegen/bsfacegenmodel.cpp#L355
[F659670]: https://github.com/momusdigital/fnv_decomp/blob/9b5571ae87237612ecf9f84b9de5b4f12fe0d106/src/staging/blk_00640000_od.cpp#L5312
[F659560]: https://github.com/momusdigital/fnv_decomp/blob/9b5571ae87237612ecf9f84b9de5b4f12fe0d106/src/fallout_shared/facegen/bsfacegenmodel.cpp#L790
[F651B50]: https://github.com/momusdigital/fnv_decomp/blob/9b5571ae87237612ecf9f84b9de5b4f12fe0d106/src/fallout_shared/facegen/bsfacegenmanager.cpp#L4944
[F650630]: https://github.com/momusdigital/fnv_decomp/blob/9b5571ae87237612ecf9f84b9de5b4f12fe0d106/src/fallout_shared/facegen/bsfacegenmanager.cpp#L3143
[F650480]: https://github.com/momusdigital/fnv_decomp/blob/9b5571ae87237612ecf9f84b9de5b4f12fe0d106/src/staging/blk_00640000_od.cpp#L4847
[F62D5C0]: https://github.com/momusdigital/fnv_decomp/blob/9b5571ae87237612ecf9f84b9de5b4f12fe0d106/src/staging/blk_00620000_od.cpp#L4273
[F62C250]: https://github.com/momusdigital/fnv_decomp/blob/9b5571ae87237612ecf9f84b9de5b4f12fe0d106/src/gamebryo2.2/corelibs/nimain/console/nimatrix3.inl#L98
[F61CFF0]: https://github.com/momusdigital/fnv_decomp/blob/9b5571ae87237612ecf9f84b9de5b4f12fe0d106/src/fallout_shared/testopicinfo.cpp#L243
[F61A5A0]: https://github.com/momusdigital/fnv_decomp/blob/9b5571ae87237612ecf9f84b9de5b4f12fe0d106/src/fallout_shared/testopic.cpp#L1434
[F61A380]: https://github.com/momusdigital/fnv_decomp/blob/9b5571ae87237612ecf9f84b9de5b4f12fe0d106/src/fallout_shared/testopic.cpp#L626
[F61A310]: https://github.com/momusdigital/fnv_decomp/blob/9b5571ae87237612ecf9f84b9de5b4f12fe0d106/src/fallout_shared/testopic.cpp#L597
[F619E10]: https://github.com/momusdigital/fnv_decomp/blob/9b5571ae87237612ecf9f84b9de5b4f12fe0d106/src/fallout_shared/testopic.cpp#L425
[F6149B0]: https://github.com/momusdigital/fnv_decomp/blob/9b5571ae87237612ecf9f84b9de5b4f12fe0d106/src/fallout_shared/tesrace.cpp#L1612
[F5F65D0]: https://github.com/momusdigital/fnv_decomp/blob/9b5571ae87237612ecf9f84b9de5b4f12fe0d106/src/bscore/bssimplelist.cpp#L481
[F5E3630]: https://github.com/momusdigital/fnv_decomp/blob/9b5571ae87237612ecf9f84b9de5b4f12fe0d106/src/staging/blk_005e0000_od.cpp#L4192
[F5AE3D0]: https://github.com/momusdigital/fnv_decomp/blob/9b5571ae87237612ecf9f84b9de5b4f12fe0d106/src/bscore/bssimplelist.inl#L80
[F57D0A0]: https://github.com/momusdigital/fnv_decomp/blob/9b5571ae87237612ecf9f84b9de5b4f12fe0d106/src/fallout_shared/testerrainlodmanager.cpp#L323
[F579AC0]: https://github.com/momusdigital/fnv_decomp/blob/9b5571ae87237612ecf9f84b9de5b4f12fe0d106/src/fallout_shared/tesobjectrefr.cpp#L34357
[F567050]: https://github.com/momusdigital/fnv_decomp/blob/9b5571ae87237612ecf9f84b9de5b4f12fe0d106/src/fallout/ai/actor.cpp#L38897
[F553820]: https://github.com/momusdigital/fnv_decomp/blob/9b5571ae87237612ecf9f84b9de5b4f12fe0d106/src/fallout_shared/tesobjectcell.cpp#L1979
[F551890]: https://github.com/momusdigital/fnv_decomp/blob/9b5571ae87237612ecf9f84b9de5b4f12fe0d106/src/fallout_shared/tesobjectcell_rtti_variant.cpp#L884
[F54C740]: https://github.com/momusdigital/fnv_decomp/blob/9b5571ae87237612ecf9f84b9de5b4f12fe0d106/src/fallout_shared/tesobjectcell.cpp#L4082
[F54BC10]: https://github.com/momusdigital/fnv_decomp/blob/9b5571ae87237612ecf9f84b9de5b4f12fe0d106/src/fallout_shared/tesobjectcell.cpp#L13036
[F54BA80]: https://github.com/momusdigital/fnv_decomp/blob/9b5571ae87237612ecf9f84b9de5b4f12fe0d106/src/fallout_shared/tesobjectcell.cpp#L20376
[F545590]: https://github.com/momusdigital/fnv_decomp/blob/9b5571ae87237612ecf9f84b9de5b4f12fe0d106/src/fallout_shared/tesobjectcell.cpp#L6448
[F545560]: https://github.com/momusdigital/fnv_decomp/blob/9b5571ae87237612ecf9f84b9de5b4f12fe0d106/src/fallout_shared/tesobjectcell.cpp#L6416
[F545360]: https://github.com/momusdigital/fnv_decomp/blob/9b5571ae87237612ecf9f84b9de5b4f12fe0d106/src/fallout_shared/tesobjectcell.cpp#L5551
[F4ECB60]: https://github.com/momusdigital/fnv_decomp/blob/9b5571ae87237612ecf9f84b9de5b4f12fe0d106/src/fallout_shared/teswater.cpp#L10486
[F4D2480]: https://github.com/momusdigital/fnv_decomp/blob/9b5571ae87237612ecf9f84b9de5b4f12fe0d106/src/fallout_shared/inventorychanges.cpp#L15784
[F499240]: https://github.com/momusdigital/fnv_decomp/blob/9b5571ae87237612ecf9f84b9de5b4f12fe0d106/src/fallout_shared/animation.cpp#L7675
[F493BD0]: https://github.com/momusdigital/fnv_decomp/blob/9b5571ae87237612ecf9f84b9de5b4f12fe0d106/src/fallout_shared/animation.cpp#L6457
[F493930]: https://github.com/momusdigital/fnv_decomp/blob/9b5571ae87237612ecf9f84b9de5b4f12fe0d106/src/fallout_shared/animation.cpp#L3550
[F490500]: https://github.com/momusdigital/fnv_decomp/blob/9b5571ae87237612ecf9f84b9de5b4f12fe0d106/src/fallout_shared/animation.cpp#L5057
[F48FFD0]: https://github.com/momusdigital/fnv_decomp/blob/9b5571ae87237612ecf9f84b9de5b4f12fe0d106/src/fallout_shared/animation.cpp#L446
[F483870]: https://github.com/momusdigital/fnv_decomp/blob/9b5571ae87237612ecf9f84b9de5b4f12fe0d106/src/fallout_shared/tesform.cpp#L2019
[F483720]: https://github.com/momusdigital/fnv_decomp/blob/9b5571ae87237612ecf9f84b9de5b4f12fe0d106/src/fallout_shared/tesform.cpp#L1901
[F47C540]: https://github.com/momusdigital/fnv_decomp/blob/9b5571ae87237612ecf9f84b9de5b4f12fe0d106/src/fallout_shared/formcomponentcollection.cpp#L105
[F47C070]: https://github.com/momusdigital/fnv_decomp/blob/9b5571ae87237612ecf9f84b9de5b4f12fe0d106/src/fallout_shared/formcomponentcollection.cpp#L52
[F4740A0]: https://github.com/momusdigital/fnv_decomp/blob/9b5571ae87237612ecf9f84b9de5b4f12fe0d106/src/fallout_shared/tesfile.cpp#L2044
[F46F280]: https://github.com/momusdigital/fnv_decomp/blob/9b5571ae87237612ecf9f84b9de5b4f12fe0d106/src/fallout_shared/tesdatahandler.cpp#L1512
[F469860]: https://github.com/momusdigital/fnv_decomp/blob/9b5571ae87237612ecf9f84b9de5b4f12fe0d106/src/bsshader/bsshaderutil.cpp#L60
[F463070]: https://github.com/momusdigital/fnv_decomp/blob/9b5571ae87237612ecf9f84b9de5b4f12fe0d106/src/fallout_shared/tesdatahandler.cpp#L3022
[F456A20]: https://github.com/momusdigital/fnv_decomp/blob/9b5571ae87237612ecf9f84b9de5b4f12fe0d106/src/bssystem/filefinder.cpp#L18
[F455130]: https://github.com/momusdigital/fnv_decomp/blob/9b5571ae87237612ecf9f84b9de5b4f12fe0d106/src/fallout_shared/tes.cpp#L2513
[F454E70]: https://github.com/momusdigital/fnv_decomp/blob/9b5571ae87237612ecf9f84b9de5b4f12fe0d106/src/fallout_shared/tes.cpp#L1548
[F452580]: https://github.com/momusdigital/fnv_decomp/blob/9b5571ae87237612ecf9f84b9de5b4f12fe0d106/src/fallout_shared/teswater.cpp#L158
[F452490]: https://github.com/momusdigital/fnv_decomp/blob/9b5571ae87237612ecf9f84b9de5b4f12fe0d106/src/fallout_shared/tes.cpp#L785
[F44F070]: https://github.com/momusdigital/fnv_decomp/blob/9b5571ae87237612ecf9f84b9de5b4f12fe0d106/src/bsmain/threadsafestructures.inl#L56
[F44AC40]: https://github.com/momusdigital/fnv_decomp/blob/9b5571ae87237612ecf9f84b9de5b4f12fe0d106/src/fallout_shared/modelloader.cpp#L11404
[F447330]: https://github.com/momusdigital/fnv_decomp/blob/9b5571ae87237612ecf9f84b9de5b4f12fe0d106/src/fallout_shared/modelloader.cpp#L15134
[F447080]: https://github.com/momusdigital/fnv_decomp/blob/9b5571ae87237612ecf9f84b9de5b4f12fe0d106/src/fallout_shared/modelloader.cpp#L8200
[F445A10]: https://github.com/momusdigital/fnv_decomp/blob/9b5571ae87237612ecf9f84b9de5b4f12fe0d106/src/fallout_shared/modelloader.cpp#L14829
[F4457D0]: https://github.com/momusdigital/fnv_decomp/blob/9b5571ae87237612ecf9f84b9de5b4f12fe0d106/src/fallout_shared/modelloader.cpp#L11158
[F445370]: https://github.com/momusdigital/fnv_decomp/blob/9b5571ae87237612ecf9f84b9de5b4f12fe0d106/src/fallout_shared/modelloader.cpp#L10981
[F43ECB0]: https://github.com/momusdigital/fnv_decomp/blob/9b5571ae87237612ecf9f84b9de5b4f12fe0d106/src/fallout_shared/modelloader.cpp#L4514
[F41DDA0]: https://github.com/momusdigital/fnv_decomp/blob/9b5571ae87237612ecf9f84b9de5b4f12fe0d106/src/fallout_shared/extradatalist.cpp#L11011
[F41DCD0]: https://github.com/momusdigital/fnv_decomp/blob/9b5571ae87237612ecf9f84b9de5b4f12fe0d106/src/fallout_shared/extradatalist.cpp#L21688
[F416BE0]: https://github.com/momusdigital/fnv_decomp/blob/9b5571ae87237612ecf9f84b9de5b4f12fe0d106/src/fallout_shared/extradatalist.cpp#L22235
