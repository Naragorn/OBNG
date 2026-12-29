# What remains for OBNG alongside Stewie's Engine Optimizations?

29 December 2026 · FNV Steam 1.4.0.525 · OBNG 1a758c4 · Desktop

> **With Stewie and Psycho Engine Fixes 2.1.7 installed**, defer the port.
> [Four candidates are worth profiling if a specific problem appears.](fnv-psycho.md)

**Unverified recommendation.** Keep Stewie enabled. Measure the cost left in streaming, animation setup
and crowded fights. Drop plugin record decompression from the first build. Treat the
scene traversal as occupied until proven otherwise. The [port assessment](fnv-portability.md)
estimated the cost of building candidates. Its 9 reusable and 18 adaptable groups say
nothing about how much work remains after other mods run.

## Evidence

- **Unverified locally.** [Engine Optimizations 1.0](https://www.nexusmods.com/newvegas/mods/80993)
  advertises over 1,000 rewrites selected with VTune. The author describes algorithm
  changes as well as compiler optimizations. The companion download and
  [Tweaks](https://www.nexusmods.com/newvegas/mods/66347?tab=files) belong together.
  The latter contains the relevant inline code. A [10.00 source and installation study](https://github.com/acidpointer/psycho/blob/d30b302a2053db1cc6fddd403a60f2f8243e86d0/analysis/radare2/output/fnv_scene_light_scan_math_compatibility_contract_20261007.txt#L49-L70)
  relates the companion DLL to activation of the Tweaks code. Check installed versions
  and effective settings. A download date cannot establish the active code.
- **Unverified locally.** [The author's settings](https://www.nexusmods.com/newvegas/mods/66347?tab=docs)
  group work under `bInlineVanillaFunctions` and nine `[Inlines]` switches.
  `bMisc`, `bSaveLoad`, `bDynamicCasts`, `bAudio`, `bProcess` and `bRendering` are particularly
  relevant here. `bMenus`, `bScripts` and `bPathing` cover UI, scripting and navigation.
  The [change history](https://www.nexusmods.com/newvegas/mods/66347?tab=description)
  also mentions perk evaluation, actor lists, cell loading, UI tiles and removal of
  some save changes in 9.00. [ActorCause Save Bloat Fix](https://www.nexusmods.com/newvegas/mods/80666)
  addresses saved detection state separately.
- **Unverified** applies to all FNV addresses, inferred overlap and priorities below.
  Evidence combines the author documentation, public third-party traces and source
  audits from [Psycho](https://github.com/acidpointer/psycho/blob/d30b302a2053db1cc6fddd403a60f2f8243e86d0/analysis/ghidra/output/perf/startup_loading_speed_audit.txt#L1-L9), and the pinned FNV decompilation.
  No local Stewie source archive, DLL, game run or instruction check was available.
  The audit reports cover several versions. Silence about a function leaves overlap
  unknown. No FNV speedup, conflict-free installation or complete hook inventory is claimed.

## Where the first plan changes

| OBNG proposal | What is already covered | Decision with Stewie active |
|---|---|---|
| ArchiveInflate, plugin records | [Tweaks 10.05 with bMisc](https://github.com/acidpointer/psycho/blob/d30b302a2053db1cc6fddd403a60f2f8243e86d0/docs/zlib_stream_ownership.md#L232-L247) uses libdeflate at 0x004742AC and 0x0047434F in [TESFile::DecompressCurrentForm 0x004740A0](https://github.com/momusdigital/fnv_decomp/blob/9b5571ae87237612ecf9f84b9de5b4f12fe0d106/src/fallout_shared/tesfile.cpp#L2044). | Direct overlap. Leave the decoder alone. |
| ArchiveInflate, BSA reads | [Archive and BSFile reads](https://github.com/acidpointer/psycho/blob/d30b302a2053db1cc6fddd403a60f2f8243e86d0/analysis/ghidra/output/perf/loading_hotpath_candidate_audit.txt#L352-L358) have faster paths. The cited record decoder leaves the BSA inflate calls separate. | Measure remaining compressed members only. Check for another decoder such as Psycho. |
| CullPrefetch | [Fairfax profile, Tweaks 10.05, RVA 0x2FD30](https://github.com/acidpointer/psycho/blob/d30b302a2053db1cc6fddd403a60f2f8243e86d0/analysis/radare2/output/perf/fnv_fairfax_cpu_20261222.txt#L149-L190) walks children at +0xA0 and +0xA6, checks flag 1 at +0x30 and calls slot +0x44. Those match [NiNode 0x00A5DBE0](https://github.com/momusdigital/fnv_decomp/blob/9b5571ae87237612ecf9f84b9de5b4f12fe0d106/src/gamebryo2.2/corelibs/nimain/ninode.cpp#L421) plus [Cull 0x00A59E00](https://github.com/momusdigital/fnv_decomp/blob/9b5571ae87237612ecf9f84b9de5b4f12fe0d106/src/gamebryo2.2/corelibs/nimain/niavobject.cpp#L387). | Strong evidence of the same loop. OBNG would prefetch future children. The trace establishes neither prefetch nor the exact redirect. Skip if the original loop is bypassed. |
| SaveRefIdIndex | [Bulk loading a dictionary at 0x008480C2](https://github.com/acidpointer/psycho/blob/d30b302a2053db1cc6fddd403a60f2f8243e86d0/analysis/radare2/output/fnv_extended_plugin_1024_consumer_effects_20261010.txt#L109-L118) differs from [finding or appending a numeric ID at 0x00861B70](https://github.com/momusdigital/fnv_decomp/blob/9b5571ae87237612ecf9f84b9de5b4f12fe0d106/src/fallout_shared/tessaveloadgame.cpp#L6196). | Separate work within saves. Defer until the remaining lookup cost and all mutations are known. |
| AnimationLazyAppend | [Stewie avoids repeated tail walks when loading quests at 0x0095B9CE](https://github.com/acidpointer/psycho/blob/d30b302a2053db1cc6fddd403a60f2f8243e86d0/analysis/ghidra/output/perf/loading_hotpath_candidate_audit.txt#L1574-L1610). The [delayed animation list at 0x00490500](https://github.com/momusdigital/fnv_decomp/blob/9b5571ae87237612ecf9f84b9de5b4f12fe0d106/src/fallout_shared/animation.cpp#L5057) uses [0x00905820](https://github.com/momusdigital/fnv_decomp/blob/9b5571ae87237612ecf9f84b9de5b4f12fe0d106/src/bscore/bssimplelist.inl#L20). | OBNG retains the last node during setup. Count surviving walks per actor, especially with animation mods. |
| TaskEndBudget | [The loader sleep change near 0x00C3E105](https://github.com/acidpointer/psycho/blob/d30b302a2053db1cc6fddd403a60f2f8243e86d0/analysis/ghidra/output/perf/startup_loading_speed_audit.txt#L5-L9) concerns worker wake-up. [0x00C3DBF0](https://github.com/momusdigital/fnv_decomp/blob/9b5571ae87237612ecf9f84b9de5b4f12fe0d106/src/staging/blk_00c20000_od_ob1_variant.cpp#L4008) checks elapsed time between task completions. | Test the ordinary [5 ms setting](https://github.com/momusdigital/fnv_decomp/blob/9b5571ae87237612ecf9f84b9de5b4f12fe0d106/src/generated/setting_eh_initializers.cpp#L148) against 1 ms first. Preserve priority work. Track queue age and pop-in. A setting may suffice. |
| FormCastCache | bDynamicCasts covers type tests. [0x0047C070](https://github.com/momusdigital/fnv_decomp/blob/9b5571ae87237612ecf9f84b9de5b4f12fe0d106/src/fallout_shared/formcomponentcollection.cpp#L52) constructs a 38-slot component array. | Check for repeated full arrays after Stewie. A faster individual cast could reduce the benefit of caching the layout. |
| WavFill | bAudio covers sound. The precise [PCM copy loop at 0x00AEB270](https://github.com/momusdigital/fnv_decomp/blob/9b5571ae87237612ecf9f84b9de5b4f12fe0d106/src/staging/blk_00ae0000_od.cpp#L5588-L5621) is unresolved. | OBNG copies PCM in blocks within each MMIO window. Measure synchronous cost or waits before porting. |

## Other candidates from the original 27 groups

**Unverified.** No identical replacement was established for these rows. The question
in the last column decides whether an experiment is worthwhile.

| OBNG groups | Nearest documented work | What to check |
|---|---|---|
| FaceGenLoadOutside | Faster file reads | Do [morph 0x00650480](https://github.com/momusdigital/fnv_decomp/blob/9b5571ae87237612ecf9f84b9de5b4f12fe0d106/src/staging/blk_00640000_od.cpp#L4847) and [texture 0x00650630](https://github.com/momusdigital/fnv_decomp/blob/9b5571ae87237612ecf9f84b9de5b4f12fe0d106/src/fallout_shared/facegen/bsfacegenmanager.cpp#L3143) misses still block other threads while holding the cache lock? Measure recursion and model lifetime first. |
| EnableChildIndex, OwnerScanHint | Startup and general list operations | How often do parent membership and dialog owner scans revisit the same nodes? |
| FileFindCache, LooseFileList / ArchiveLooseCheck, ArchiveNamesKeep | File reads | Are path resolution and archive table misses expensive with the actual mod manager and load order? |
| CreatureAnimPreload / PowerAttackAnimKeep, EquipModelKeep / MenuTextureKeep | Loading, actors and UI | Do repeat loads justify retaining more 32-bit address space? |
| SoundAttachSpread / LightAttachSpread | Audio and cell loading | Do immediate attachments still cluster in long frames? |
| AssetOptimizer, MeshTidy / MeshMerge | Rendering and file I/O | Can private DDS mipmaps or FNV-specific static mesh merges cut work after other asset mods? |
| PoolScan, HavokStripCache | General optimizations | Is the original allocator still active? How often do full pools or unpacked collision strips get scanned? |
| ActorUpdate, TreeUpdateEvery | Process lists and renderer | Are transforms or visible tree updates costly after scheduling? Preserve behavior of weapons, collisions and controllers. |
| LightListIndex, TextureLockSkip | [Vector math used by lighting](https://github.com/acidpointer/psycho/blob/d30b302a2053db1cc6fddd403a60f2f8243e86d0/analysis/radare2/output/fnv_scene_light_scan_math_compatibility_contract_20261007.txt#L58-L64) and rendering | How often do light removals fall back to a search? Can texture hits avoid locking without racing a reset? |
| OcclusionCull, PassListCull | Scene traversal | Can enough draws be removed to cover query and filtering costs? The desktop runs in `docs/subsystems/occlusion-cull.md` at 1a758c4 showed a regression in the modded fight. Postpone. |

## Two newer OBNG routes

- **Unverified FNV candidate — SweepCache.** The changelog for Tweaks 8.35 records
  fewer detection updates above 50 NPCs. OBNG 0x008E5950
  (`knowledge/broad-phase-cache.md` at 1a758c4)
  reduces the cost per spatial query by using the existing axis order. The FNV
  [actor sight check 0x0088B880](https://github.com/momusdigital/fnv_decomp/blob/9b5571ae87237612ecf9f84b9de5b4f12fe0d106/src/fallout/ai/actor_magic.cpp#L6893-L6947)
  builds a box and queries through a virtual method before testing rays.
  [0x00D159A0](https://github.com/momusdigital/fnv_decomp/blob/9b5571ae87237612ecf9f84b9de5b4f12fe0d106/src/havok/physics/collide/broadphase/3axissweep/hkp3axissweep_gs_ehsc_nogs_noehsc_variant.cpp#L1981-L2085)
  feeds [0x00D13950](https://github.com/momusdigital/fnv_decomp/blob/9b5571ae87237612ecf9f84b9de5b4f12fe0d106/src/havok/physics/collide/broadphase/3axissweep/hkp3axissweep.cpp#L1557-L1620),
  which copies endpoints and sorts each of three axes. Confirm the virtual target
  and time per call in combat. Compare equal-value groups and sight results before
  changing order. No change to detection frequency is proposed.
- **Unverified FNV candidate — GeometryPackSkip.** OBNG 0x00767B40
  (`knowledge/skinned-vertex-streams.md` at 1a758c4)
  avoids repacking unchanged facial parts. FNV [0x00E76770](https://github.com/momusdigital/fnv_decomp/blob/9b5571ae87237612ecf9f84b9de5b4f12fe0d106/src/gamebryo2.2/corelibs/niconsolerenderer/niconsolerenderer_rtm_variant.cpp#L25103)
  and [0x00E8C1E0](https://github.com/momusdigital/fnv_decomp/blob/9b5571ae87237612ecf9f84b9de5b4f12fe0d106/src/gamebryo2.2/corelibs/niconsolerenderer/niconsolevbmanager.cpp#L273) are packing leads. Check for repeated identical
  streams and rediscover the actual owner before attempting reuse. Stewie's child
  traversal alone says nothing about vertex packing.

## First decision

**Unverified plan.** First test completion budgets on a cell crossing, delayed animation
appends at a crowded entrance and the three-axis sort in combat. Keep Stewie and the rest
of the load order fixed. Confirm the active implementation after plugin initialization.
Change one candidate per pair. Collect call counts, time on the critical thread, mean
and worst frame, long frames and loading latency. Reject a change that only shifts a
stall or delays visible objects. Use a Stewie-off run only for attribution. Never overwrite
a competing change or disable an entire Stewie group for one optimization.
