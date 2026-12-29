# OBNG with Stewie and Psycho already installed

29 December 2026 · Fallout New Vegas PC 1.4.0.525 · desktop · OBNG 4cff570

**Decision.** Defer a standalone port. Of the original three pilot ideas, Psycho
already copies WAV data in blocks. The completion budget can first be tested as a
setting. Only the animation-list change still merits consideration as new pilot code.
Reopen for a reproducible slowdown with both mods active. Start with one measured
bottleneck and check whether it belongs in an existing project.

## Baseline and evidence

- **Unverified in game.** Assume [Stewie's Engine Optimizations](https://www.nexusmods.com/newvegas/mods/80993)
  with [Tweaks 10.05](https://www.nexusmods.com/newvegas/mods/66347?tab=files) and its
  dependencies, plus [Psycho Engine Fixes 2.1.7](https://www.nexusmods.com/newvegas/mods/96882).
  Use the [shipped Psycho configuration](https://github.com/acidpointer/psycho/blob/d30b302a2053db1cc6fddd403a60f2f8243e86d0/psycho-engine-fixes/config/psycho_engine_fixes.toml#L221-L345)
  including two loading workers, scene updates and occlusion planes. Psycho's optional
  multithreaded rendering switch is off. Oh My Vegas and Atom are separate mods.
- **Unverified locally.** Follow [Psycho's compatibility note](https://github.com/acidpointer/psycho/blob/d30b302a2053db1cc6fddd403a60f2f8243e86d0/README.md#L58-L62)
  for this comparison. Setting `[Inlines] bMisc = 0` in `nvse_stewie_tweaks.ini`
  gives Psycho both decompression paths and disables the other miscellaneous inlines.
  With 1, Stewie takes over plugin record decoding while Psycho retains the archive
  calls. The Helper can then report decompression inactive. [The call breakdown](https://github.com/acidpointer/psycho/blob/d30b302a2053db1cc6fddd403a60f2f8243e86d0/docs/zlib_stream_ownership.md#L232-L247)
  explains why both configurations can work. No user settings were changed.
- **Derived scope.** Used the 27 Reuse/Adapt groups in the [original matrix](fnv-portability.md)
  plus SweepCache and GeometryPackSkip from the [Stewie comparison](fnv-stewie.md).
  The other 43 original groups already needed research or had no port case.
  Compared 65 distinct FNV function ranges from the decompilation manifest against
  hexadecimal address literals in 227 Rust files under `psycho-engine-fixes/src`
  at tag v2.1.7 (`d30b302`). Checked relevant implementations, startup conditions,
  defaults and upstream notes. A literal may describe a test or a caller. Indirect
  calls, changes at other sites and unavailable Stewie code limit negative results.
- **Unverified** applies to all FNV addresses, overlap and priorities below. The priorities
  are engineering judgments. No local FNV binary, loaded mod combination, FPS or
  frame-time comparison was tested. Configured features can decline installation.
  Psycho's [scene benchmarks](https://github.com/acidpointer/psycho/blob/d30b302a2053db1cc6fddd403a60f2f8243e86d0/docs/fnv_location_performance_static_audit.md#L10205-L10226)
  time specific operations on fixed inputs. They cannot establish a frame-rate gain.

## Five groups to drop under these assumptions

| OBNG group | Existing mechanism |
|---|---|
| WavFill | Psycho [copies each readable PCM span](https://github.com/acidpointer/psycho/blob/d30b302a2053db1cc6fddd403a60f2f8243e86d0/psycho-engine-fixes/src/mods/audio/mod.rs#L39-L105) within the same WAV loop at 0x00AEBE0B. The game retains refill and error handling. |
| ArchiveInflate, plugin records | Psycho [uses Sirocco](https://github.com/acidpointer/psycho/blob/d30b302a2053db1cc6fddd403a60f2f8243e86d0/psycho-engine-fixes/src/mods/zlib/mod.rs#L1-L9) for complete records. Stewie can own 0x004742AC and 0x0047434F instead. |
| ArchiveInflate, BSA reads | Psycho [covers the archive calls](https://github.com/acidpointer/psycho/blob/d30b302a2053db1cc6fddd403a60f2f8243e86d0/psycho-engine-fixes/src/mods/zlib/impl.rs#L87-L96) including 0x00AFC1F4 and keeps state per continuing stream. |
| PoolScan | The [default allocator 2](https://github.com/acidpointer/psycho/blob/d30b302a2053db1cc6fddd403a60f2f8243e86d0/psycho-engine-fixes/config/psycho_engine_fixes.toml#L18-L32) supplies a replacement game heap and scrap heap. [Native pool setup is suppressed](https://github.com/acidpointer/psycho/blob/d30b302a2053db1cc6fddd403a60f2f8243e86d0/psycho-engine-fixes/src/mods/heap_replacer/manifest.rs#L77-L91). Revisit only on a native allocator profile. |
| AssetOptimizer | Psycho [caches resized and mip-generated textures](https://github.com/acidpointer/psycho/blob/d30b302a2053db1cc6fddd403a60f2f8243e86d0/psycho-engine-fixes/src/mods/perf/textures/cache/mod.rs#L1-L39) at 0x00E68DCD. OBNG's offline preparation could change first-load work. A second cache lacks a demonstrated payoff. |

## Seven groups with a narrower remaining question

| OBNG group | Why a direct port is unattractive |
|---|---|
| TaskEndBudget | Psycho [checks the existing deadline](https://github.com/acidpointer/psycho/blob/d30b302a2053db1cc6fddd403a60f2f8243e86d0/psycho-engine-fixes/src/mods/engine_fixes/lod/service.rs#L118-L151) between completed model attachments. It [reads the allowance](https://github.com/acidpointer/psycho/blob/d30b302a2053db1cc6fddd403a60f2f8243e86d0/psycho-engine-fixes/src/mods/engine_fixes/lod/service.rs#L174-L212) from 0x00C3DBF0's frame. OBNG would shorten the outer budget. First compare effective ordinary `iPostProcessMilliseconds` at 5 and 1 while leaving queued priority alone. Check queue age, pop-in and long frames. |
| ActorUpdate | Psycho 2.1.7 [prefetches children in the downward update at 0x00A5DD70 and accelerates world transforms](https://github.com/acidpointer/psycho/blob/d30b302a2053db1cc6fddd403a60f2f8243e86d0/psycho-engine-fixes/src/mods/perf/scene/updates/mod.rs#L130-L194). Stewie also changes actor processing. No reason yet to reschedule actors, controllers or collision. |
| CullPrefetch | Visibility runs in a different loop from downward updates. Psycho [uses the child call at 0x00A5DC1E and checks it again at runtime](https://github.com/acidpointer/psycho/blob/d30b302a2053db1cc6fddd403a60f2f8243e86d0/psycho-engine-fixes/src/mods/perf/occlusion_planes/visibility.rs#L373-L437). Stewie [also changes visibility traversal](https://github.com/acidpointer/psycho/blob/d30b302a2053db1cc6fddd403a60f2f8243e86d0/docs/fnv_location_performance_static_audit.md#L2924-L2934). This does not establish a conflict or guarantee both paths execute. Avoid a third owner. |
| LightListIndex | Psycho [indexes membership when adding geometry](https://github.com/acidpointer/psycho/blob/d30b302a2053db1cc6fddd403a60f2f8243e86d0/psycho-engine-fixes/src/mods/perf/object_lighting/membership.rs#L1-L8) and [wraps native removal](https://github.com/acidpointer/psycho/blob/d30b302a2053db1cc6fddd403a60f2f8243e86d0/psycho-engine-fixes/src/mods/perf/object_lighting/membership.rs#L462-L491). OBNG targets removal by key. Only the residual fallback search might benefit. |
| TextureLockSkip | Psycho [moves eligible creation outside the renderer lock](https://github.com/acidpointer/psycho/blob/d30b302a2053db1cc6fddd403a60f2f8243e86d0/psycho-engine-fixes/src/mods/perf/textures/creation/mod.rs#L1-L21). OBNG would avoid locking on hits. Preserve the existing publication protocol unless contention on hits is demonstrated. |
| OcclusionCull | Psycho [generates occlusion planes and can reject hidden exterior statics](https://github.com/acidpointer/psycho/blob/d30b302a2053db1cc6fddd403a60f2f8243e86d0/psycho-engine-fixes/src/mods/perf/occlusion_planes/mod.rs#L1-L34). OBNG's depth queries have different costs and mixed results on desktop Oblivion. Check actual rejection and remaining draw cost first. |
| PassListCull | Psycho [reduces pass setup costs](https://github.com/acidpointer/psycho/blob/d30b302a2053db1cc6fddd403a60f2f8243e86d0/psycho-engine-fixes/src/mods/perf/render_passes/mod.rs#L1-L34) and already rejects some objects earlier. OBNG would omit passes and needs its own visibility proof. |

## Four distinct ideas to keep on file

**Unverified.** These have a specific mechanism to check. None has a measured
incremental benefit with both mods active.

| Candidate | Trigger for reopening |
|---|---|
| AnimationLazyAppend | NPC spawning still spends time repeatedly [walking the delayed KF list](https://github.com/momusdigital/fnv_decomp/blob/9b5571ae87237612ecf9f84b9de5b4f12fe0d106/src/bscore/bssimplelist.inl#L20) from [0x00490500](https://github.com/momusdigital/fnv_decomp/blob/9b5571ae87237612ecf9f84b9de5b4f12fe0d106/src/fallout_shared/animation.cpp#L5057). Stewie's known list improvement targets quests. Count tail walks per setup with actual animation mods. |
| SweepCache | A combat profile shows [actor sight checks](https://github.com/momusdigital/fnv_decomp/blob/9b5571ae87237612ecf9f84b9de5b4f12fe0d106/src/fallout/ai/actor_magic.cpp#L6893-L6947) spending significant time in [the three axis sorts at 0x00D13950](https://github.com/momusdigital/fnv_decomp/blob/9b5571ae87237612ecf9f84b9de5b4f12fe0d106/src/havok/physics/collide/broadphase/3axissweep/hkp3axissweep.cpp#L1578-L1620). Stewie can reduce detection frequency. Psycho's [Havok guards](https://github.com/acidpointer/psycho/blob/d30b302a2053db1cc6fddd403a60f2f8243e86d0/psycho-engine-fixes/src/mods/engine_fixes/havok.rs#L1-L16) address invalid state. OBNG would lower cost per query. Verify the virtual target and equal-value ordering. |
| GeometryPackSkip | A profile finds repeated identical facial streams. Check [0x00E76770](https://github.com/momusdigital/fnv_decomp/blob/9b5571ae87237612ecf9f84b9de5b4f12fe0d106/src/gamebryo2.2/corelibs/niconsolerenderer/niconsolerenderer_rtm_variant.cpp#L25103) and confirm the caller. Psycho [protects static vertex-buffer lifetime](https://github.com/acidpointer/psycho/blob/d30b302a2053db1cc6fddd403a60f2f8243e86d0/psycho-engine-fixes/src/mods/engine_fixes/io/vertex_buffers.rs#L1-L7). Measure how often dynamic streams could be reused. |
| FaceGenLoadOutside | Cold EGM/EGT reads still block the main thread. Psycho [breaks a cleanup lock cycle](https://github.com/acidpointer/psycho/blob/d30b302a2053db1cc6fddd403a60f2f8243e86d0/psycho-engine-fixes/src/mods/engine_fixes/io/head_parts.rs#L68-L99). OBNG would shorten the separate cache lock during reads. Check ownership with two workers before any change. |

## Thirteen lower-priority groups

**Unverified.** These remain open. No direct replacement has been established.
An expensive trace in the corresponding scenario would change the decision.

- Startup with a large load order — FormCastCache, EnableChildIndex, OwnerScanHint,
  FileFindCache, LooseFileList / ArchiveLooseCheck and ArchiveNamesKeep (6).
  Check repeated type layouts, list walks and lookup misses after Stewie.
- Saving — SaveRefIdIndex (1). Psycho protects save integrity and Stewie accelerates
  map loading. The frequency and risk of changing numeric-ID insertion remain open.
- Streaming — CreatureAnimPreload / PowerAttackAnimKeep, EquipModelKeep / MenuTextureKeep
  and SoundAttachSpread / LightAttachSpread (3). Check repeat loads and visible
  attachment bursts after parallel I/O before retaining more resources.
- Scene content — MeshTidy / MeshMerge, HavokStripCache and TreeUpdateEvery (3).
  Mesh format work, shape lifetime and changing visual update cadence require
  separate validation on FNV assets.

**Decision rule.** Revisit one candidate only when it consumes material time on a
repeatable route with both mods active. Confirm which functions actually run. Compare
the same save, camera, mod list and cache state with one change. Record mean and worst
frame, load time and visual or gameplay regressions. Use the existing pair as baseline.
