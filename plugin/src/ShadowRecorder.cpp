#include "ShadowRecorder.h"
#include "ArchiveInflate.h"
#include "AssetOptimizer.h"
#include "NativeCaches.h"

#include <windows.h>

#include "Probes.h"
#include "RouteRangeWalk.h"
#include "OcclusionCull.h"
#include "FastSceneUpdate.h"
#include "FastVolatilePack.h"
#include "ActorBatch.h"
#include "HeapProbe.h"
#include "LockProbe.h"
#include "ActorCensus.h"
#include "ActorFarUpdate.h"
#include "DrawInstancing.h"
#include "GpuPassTimer.h"
#include "ReferenceAnimRate.h"
#include "CellAnimList.h"
#include "CellScriptList.h"
#include "ActorShadowRest.h"
#include "WaterReflectionRest.h"
#include "CellListAhead.h"
#include "DecalTriangle.h"
#include "CellListFar.h"
#include "CullPrefetch.h"
#include "SelectedPrefetch.h"
#include "PaletteRows.h"
#include "PathQueueProbe.h"
#include "PathPoll.h"
#include "TreeNodeCull.h"
#include "TreeUpdateTurns.h"
#include "PassListKeep.h"
#include "PassListCull.h"
#include "ShadowReceiverFilter.h"
#include "ActorThreads.h"
#include "ScaledTime.h"
#include "ProcessProbe.h"
#include "VoiceDecode.h"
#include "VoiceProbe.h"
#include "CodePatchProbe.h"
#include "ContactDedup.h"
#include "FaceGenCacheBudget.h"
#include "FaceGenLoad.h"
#include "SoundFileCache.h"
#include "AnimationNameArena.h"
#include "FileFindCache.h"
#include "PoolPageRelease.h"
#include "LooseFileList.h"
#include "ArchiveLooseCheck.h"
#include "TextureLockSkip.h"
#include "TextureUploadAhead.h"
#include "LoaderWaitProbe.h"
#include "BodyTexturePreload.h"
#include "BodyTexturePremake.h"
#include "SlowCallProbe.h"
#include "AnimationLazyAppend.h"
#include "EquipReloadOnce.h"
#include "LightListIndex.h"
#include "ShadowListByDistance.h"
#include "FogPassFold.h"
#include "PoolScan.h"
#include "Lighting30Kind.h"
#include "PassMaskAlternate.h"
#include "AnimationPauseBatch.h"
#include "MusicAsync.h"
#include "GridMoveDefer.h"
#include "FarGridDefer.h"
#include "QuestTargetDefer.h"
#include "CellEvictionSpread.h"
#include "TaskEndProbe.h"
#include "UnloadRefProbe.h"
#include "CellEvictSplit.h"
#include "PluginFlushSkip.h"
#include "LightAttachSpread.h"
#include "SceneOrderCheck.h"
#include "CreatureAnimPreload.h"
#include "DeferredSleep.h"
#include "PowerAttackAnimKeep.h"
#include "FormCastCache.h"
#include "OwnerScanHint.h"
#include "TopicSort.h"
#include "LoadingBarWait.h"
#include "MenuFileCache.h"
#include "SaveRefIdIndex.h"
#include "TrapListener.h"
#include "TrackingBones.h"
#include "HorseFade.h"
#include "InventoryScriptWalk.h"
#include "RiderBlend.h"
#include "TaskMapGuard.h"
#include "CancelWaitProbe.h"
#include "HeadCancelNoWait.h"
#include "WavFill.h"
#include "WavGuard.h"
#include "SoundBufferShare.h"
#include "StreamCleanupNoWait.h"
#include "EquipModelKeep.h"
#include "SoundAttachSpread.h"
#include "MenuTextureKeep.h"
#include "AttachBoundBatch.h"
#include "AttachBoundReuse.h"
#include "AttachWorld.h"
#include "PropertyArray.h"
#include "HeadTurnBounds.h"
#include "NodeByName.h"
#include "GrassChunkIndex.h"
#include "GrassCache.h"
#include "GridMovePauseAhead.h"
#include "ScriptRunProbe.h"
#include "TreeLodKeyIndex.h"
#include "DrawSize.h"
#include "WanderGiveUp.h"
#include "AlphaGeometryIndex.h"
#include "CullWarm.h"
#include "DeviceCallCensus.h"
#include "DirectDrawCensus.h"
#include "DrawKindCensus.h"
#include "WanderSearch.h"
#include "CellScripts.h"
#include "FadeNodeExtraData.h"
#include "SoundCommit.h"
#include "TimedCalls.h"
#include "FastConstantArrange.h"
#include "RouteStereoDraw.h"
#include "ShadowRangeWalk.h"

#include <cstdio>

namespace obng::plugin {
namespace {

const char* const kNames[] = {"TimeInfo::Update", "TimeInfo::Init", "TimeInfo::Freeze", "TimeInfo::Unfreeze",
                              "LoadingMenu::Tick", "LoadingMenu::LoadingMenu",
                              "ShadowSceneLight::CollectGeometryInRange", "_CIsqrt",
                              "NiAVObject::Update (ApplyAnimData)", "NiAVObject::UpdateSelected (cells)", "PackSkinnedGeometryBuffer (volatile, unchanged)"};
static_assert(sizeof(kNames) / sizeof(kNames[0]) == static_cast<int>(Shadowed::Count), "one name per shadowed function");

SRWLOCK g_lock = SRWLOCK_INIT;
shadow::Counter g_counters[static_cast<int>(Shadowed::Count)];
UInt64 g_skipped[static_cast<int>(Shadowed::Count)];
shadow::SummaryClock g_summary;
shadow::PlannerSample g_planner;
ShadowSettings g_settings;
LogFn g_log = nullptr;

}  // namespace

const char* ShadowName(Shadowed which) {
	return kNames[static_cast<int>(which)];
}

void InitRecorder(const ShadowSettings& settings, LogFn log) {
	g_settings = settings;
	g_log = log;
}

LogFn RecorderLog() {
	return g_log;
}

void RecordCall(Shadowed which, bool mismatch, const char* detail, const char* inputs) {
	const int i = static_cast<int>(which);
	AcquireSRWLockExclusive(&g_lock);
	const bool write = g_counters[i].Record(mismatch, g_settings.mismatchLines);
	ReleaseSRWLockExclusive(&g_lock);
	if (write) {
		g_log("Shadow MISMATCH %s (%s):%s", kNames[i], inputs, detail);
	}
}

void RecordSkipped(Shadowed which, const char* why) {
	const int i = static_cast<int>(which);
	AcquireSRWLockExclusive(&g_lock);
	++g_counters[i].calls;
	const UInt64 skipped = ++g_skipped[i];
	ReleaseSRWLockExclusive(&g_lock);
	if (skipped <= 3) {
		g_log("Shadow %s: comparison skipped - %s", kNames[i], why);
	}
}

shadow::PlannerSample& Planner() {
	return g_planner;
}

static void LogAssetSummaries() {
	LogLooseFileListSummary();
	LogArchiveLooseCheckSummary();
	LogTextureLockSkipSummary();
	LogAssetOptimizerSummary();
	LogArchiveInflate();
	LogNativeCaches();
}

static void LogWavSummaries() {
	LogWavFillSummary();
	LogSoundBufferShareSummary();
	LogWavGuardSummary();
}

static void LogSceneSummaries() {
	LogPaletteRowsSummary();
	LogPathQueueSummary();
	LogPathPollSummary();
	LogTrackingBonesSummary();
	LogDecalTriangleSummary();
	LogCullPrefetchSummary();
	LogSelectedPrefetchSummary();
	LogCellListAheadSummary();
}

static void LogCellAttachmentSummaries() {
	LogLightAttachSpreadSummary();
	LogGrassChunkIndexSummary();
	LogGrassCacheSummary();
	LogAttachBoundBatchSummary();
	LogAttachBoundReuseSummary();
	attach_world::Summary();
	property_array::Summary();
}

void SummaryIfDue(UInt32 tick, const shadow::PlannerSample* planner, bool resetPlanner) {
	AcquireSRWLockExclusive(&g_lock);
	const bool due = g_summary.Due(tick, g_settings.summaryEverySeconds * 1000);
	shadow::Counter counters[static_cast<int>(Shadowed::Count)];
	UInt64 skipped[static_cast<int>(Shadowed::Count)];
	shadow::PlannerSample sample;
	if (due) {
		for (int i = 0; i < static_cast<int>(Shadowed::Count); ++i) {
			counters[i] = g_counters[i];
			skipped[i] = g_skipped[i];
		}
		if (planner != nullptr) {
			sample = *planner;
			if (resetPlanner) {
				g_planner.Reset();
			}
		}
	}
	ReleaseSRWLockExclusive(&g_lock);
	if (!due) {
		return;
	}
	// The summary's clock: QueryPerformanceCounter, the counter of OBVR's hand script marks ("tick N") and of its
	// profiler capture, so a window can be cut by the marks (tools/re/gpu-summaries.py --from/--to).
	LARGE_INTEGER now{};
	QueryPerformanceCounter(&now);
	g_log("Log: summary at tick %lld", static_cast<long long>(now.QuadPart));
	char line[640];
	int at = std::snprintf(line, sizeof(line), "Shadow:");
	for (int i = 0; i < static_cast<int>(Shadowed::Count) && at < 600; ++i) {
		if (counters[i].calls == 0) {
			continue;
		}
		if (skipped[i] != 0) {
			at += std::snprintf(line + at, sizeof(line) - at, " %s %llu calls %llu mismatches %llu skipped;", kNames[i],
			                    static_cast<unsigned long long>(counters[i].calls),
			                    static_cast<unsigned long long>(counters[i].mismatches),
			                    static_cast<unsigned long long>(skipped[i]));
		} else {
			at += std::snprintf(line + at, sizeof(line) - at, " %s %llu calls %llu mismatches;", kNames[i],
			                    static_cast<unsigned long long>(counters[i].calls),
			                    static_cast<unsigned long long>(counters[i].mismatches));
		}
	}
	g_log("%s", line);
	LogProbeSummary();
	LogSkinnedCensusSummary();
	LogSoundCommitSummary();
	LogDeferredSleepSummary();
	LogCreatureAnimPreloadSummary();
	LogPowerAttackAnimKeepSummary();
	LogTopicSortSummary();
	LogOwnerScanHintSummary();
	LogFormCastCacheSummary();
	LogMenuFileCacheSummary();
	LogSaveRefIdIndexSummary();
	LogLoadingBarWaitSummary();
	LogTrapListenerSummary();
	LogHorseFadeSummary();
	LogInventoryScriptWalkSummary();
	LogRiderBlendSummary();
	LogTaskMapGuardSummary();
	LogDrawSizeSummary();
	LogDrawKindCensusSummary();
	LogDirectDrawCensusSummary();
	LogDeviceCallCensusSummary();
	LogAlphaGeometryIndexSummary();
	LogTextureUploadAheadSummary();
	LogCullWarmSummary();
	LogWanderSearchSummary();
	LogCellScriptsSummary();
	LogFadeNodeExtraDataSummary();
	LogWanderGiveUpSummary();
	LogRangeWalkSummary();
	LogRouteSummary();
	LogStereoDrawSummary();
	LogActorUpdateSummary();
	LogSceneOrderCheckSummary();
	LogVolatilePackSummary();
	LogActorBatchSummary();
	LogHeapProbeSummary();
	LogLockProbeSummary();
	LogProcessProbeSummary();
	LogVoiceProbeSummary();
	LogCodePatchSummary();
	LogContactDedupSummary();
	LogFileFindCacheSummary();
	LogPoolPageReleaseSummary();
	LogAssetSummaries();
	LogLoaderWaitSummary();
	LogCancelWaitSummary();
	LogHeadCancelNoWaitSummary();
	LogWavSummaries();
	LogStreamCleanupNoWaitSummary();
	LogEquipModelKeepSummary();
	LogSoundAttachSpreadSummary();
	LogMenuTextureKeepSummary();
	LogGridMovePauseAheadSummary();
	LogScriptRunProbeSummary();
	LogTreeLodKeyIndexSummary();
	LogBodyTexturePreloadSummary();
	LogSlowCallSummary();
	LogAnimationPauseBatchSummary();
	LogMusicAsyncSummary();
	LogQuestTargetDeferSummary();
	LogFarGridDeferSummary();
	LogGridMoveDeferSummary();
	LogCellEvictionSpreadSummary();
	LogUnloadRefSummary();
	LogCellEvictSplitSummary();
	LogPluginFlushSkipSummary();
	LogCellAttachmentSummaries();
	LogHeadTurnBoundsSummary();
	LogNodeByNameSummary();
	LogTaskEndSummary();
	LogFaceGenCacheSummary();
	LogFaceGenLoadSummary();
	LogSoundFileCacheSummary();
	LogAnimationNameArenaSummary();
	LogBodyTexturePremakeSummary();
	LogAnimationLazyAppendSummary();
	LogEquipReloadOnceSummary();
	LogShadowListByDistanceSummary();
	LogLightListIndexSummary();
	LogFogPassFoldSummary();
	LogPoolScanSummary();
	LogPassMaskAlternateSummary();
	LogLighting30KindSummary();
	LogVoiceDecodeSummary();
	LogActorCensusSummary();
	LogActorFarUpdateSummary();
	LogReferenceAnimRateSummary();
	LogCellAnimListSummary();
	LogCellScriptListSummary();
	LogActorShadowRestSummary();
	LogWaterReflectionRestSummary();
	LogTreeUpdateTurnsSummary();
	LogPassListKeepSummary();
	LogPassListCullSummary();
	LogTreeNodeCullSummary();
	LogSceneSummaries();
	LogCellListFarSummary();
	LogShadowReceiverFilterSummary();
	LogActorThreadsSummary();
	LogScaledTimeSummary();
	LogTimedCallsSummary();
	LogConstantArrangeSummary();
	LogOcclusionCullSummary();
	LogDrawInstancingSummary();
	LogGpuPassTimerSummary();
	if (planner != nullptr && g_settings.havokPlanner && sample.frames != 0) {
		const float stepSeconds = *reinterpret_cast<volatile float*>(0x00BA790C);
		g_log("Probe: Havok planner over %u frames - update type %u, steps per frame 0:%u 1:%u 2:%u 3+:%u, last step %.6f s",
		      sample.frames, sample.lastType, sample.stepCounts[0], sample.stepCounts[1], sample.stepCounts[2],
		      sample.stepCounts[3], stepSeconds);
	}
}

namespace {

DWORD WINAPI SummaryTimer(LPVOID) {
	for (;;) {
		Sleep(1000);
		SummaryIfDue(GetTickCount(), nullptr, false);
	}
}

}  // namespace

bool StartSummaryTimer() {
	static bool s_started = false;
	if (s_started) {
		return true;
	}
	HANDLE thread = CreateThread(nullptr, 0, &SummaryTimer, nullptr, 0, nullptr);
	if (thread == nullptr) {
		return false;
	}
	CloseHandle(thread);
	s_started = true;
	return true;
}

void DescribeStateDifferences(const shadow::State& before, const shadow::State& original,
                              const shadow::State& rebuild, UInt32 mask, char* out, UInt32 capacity) {
	int at = 0;
	out[0] = '\0';
	for (std::uint8_t i = 0; i < static_cast<std::uint8_t>(shadow::Field::Count) && at + 100 < static_cast<int>(capacity); ++i) {
		if ((mask & (1u << i)) == 0) {
			continue;
		}
		const auto f = static_cast<shadow::Field>(i);
		at += std::snprintf(out + at, capacity - at, " %s before %08X original %08X rebuild %08X;", shadow::FieldName(f),
		                    shadow::Bits(before, f), shadow::Bits(original, f), shadow::Bits(rebuild, f));
	}
}

}  // namespace obng::plugin
