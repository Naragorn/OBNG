// The DLL's exports and real side effects; the decisions live in PluginEntry
// and ShadowLogic.

#include "GrassFadeFix.h"
#include "ArchiveInflate.h"
#include "AssetOptimizer.h"
#include "NativeCaches.h"
#include "GrassFadePatchLogic.h"
#include "OcclusionCull.h"
#include "OcclusionCullLogic.h"
#include "OcclusionProbeLogic.h"
#include "PluginEntry.h"
#include "Probes.h"
#include "FastSceneUpdate.h"
#include "FastSqrt.h"
#include "FastVolatilePack.h"
#include "ActorBatch.h"
#include "HeapProbe.h"
#include "LockProbe.h"
#include "LogKeepLogic.h"
#include "ActorCensus.h"
#include "DetectionProbe.h"
#include "ActorFarUpdate.h"
#include "DrawInstancing.h"
#include "GpuPassTimer.h"
#include "ReferenceAnimRate.h"
#include "CellAnimList.h"
#include "CellScriptList.h"
#include "ActorShadowRest.h"
#include "WaterReflectionRest.h"
#include "CellListAhead.h"
#include "CellListFar.h"
#include "CullPrefetch.h"
#include "TreeNodeCull.h"
#include "TreeUpdateTurns.h"
#include "PassListKeep.h"
#include "PassListCull.h"
#include "ShadowReceiverFilter.h"
#include "ActorThreads.h"
#include "OcclusionCullDepthTrace.h"
#include "ScaledTime.h"
#include "ProcessProbe.h"
#include "VoiceDecode.h"
#include "VoiceProbe.h"
#include "CodePatchProbe.h"
#include "ContactDedup.h"
#include "SweepCache.h"
#include "FaceGenCacheBudget.h"
#include "FaceGenLoad.h"
#include "GeometryPackSkip.h"
#include "SoundFileCache.h"
#include "AnimationNameArena.h"
#include "HangWatch.h"
#include "FileFindCache.h"
#include "PoolPageRelease.h"
#include "LooseFileList.h"
#include "ArchiveLooseCheck.h"
#include "TextureLockSkip.h"
#include "LoaderWaitProbe.h"
#include "BodyTexturePreload.h"
#include "BodyTexturePremake.h"
#include "SlowCallProbe.h"
#include "AnimationLazyAppend.h"
#include "EquipReloadOnce.h"
#include "FogPassFold.h"
#include "PoolScan.h"
#include "Lighting30Kind.h"
#include "PassMaskAlternate.h"
#include "AnimationPauseBatch.h"
#include "MusicGraphProbe.h"
#include "MusicAsync.h"
#include "GridMoveDefer.h"
#include "FarGridDefer.h"
#include "QuestTargetDefer.h"
#include "CellEvictionSpread.h"
#include "UnloadRefProbe.h"
#include "CellEvictSplit.h"
#include "TaskEndBudget.h"
#include "TaskEndProbe.h"
#include "SceneOrderCheck.h"
#include "CrashReport.h"
#include "CreatureAnimPreload.h"
#include "DeferredSleep.h"
#include "PowerAttackAnimKeep.h"
#include "FormCastCache.h"
#include "FrameClock.h"
#include "FrameLimit.h"
#include "OwnerScanHint.h"
#include "TopicSort.h"
#include "LoadingBarWait.h"
#include "MenuFileCache.h"
#include "SaveRefIdIndex.h"
#include "TrapListener.h"
#include "HorseFade.h"
#include "InventoryScriptWalk.h"
#include "RiderBlend.h"
#include "EditorIdKeys.h"
#include "TaskMapGuard.h"
#include "CancelWaitProbe.h"
#include "HeadCancelNoWait.h"
#include "WavFill.h"
#include "SoundBufferShare.h"
#include "StreamCleanupNoWait.h"
#include "EquipModelKeep.h"
#include "SoundAttachSpread.h"
#include "MenuTextureKeep.h"
#include "AttachBoundBatch.h"
#include "HeadTurnBounds.h"
#include "NodeByName.h"
#include "GrassChunkIndex.h"
#include "GrassAllAround.h"
#include "GridMovePauseAhead.h"
#include "ArchiveNamesKeep.h"
#include "PluginFlushSkip.h"
#include "CellAttachOnce.h"
#include "LightAttachSpread.h"
#include "TreeLodKeyIndex.h"
#include "ScriptRunProbe.h"
#include "DrawSize.h"
#include "WanderGiveUp.h"
#include "WanderNearDelay.h"
#include "AlphaGeometryIndex.h"
#include "CullWarm.h"
#include "DeviceCallCensus.h"
#include "TextureUploadAhead.h"
#include "DirectDrawCensus.h"
#include "DrawKindCensus.h"
#include "WanderSearch.h"
#include "CellScripts.h"
#include "FadeNodeExtraData.h"
#include "SoundCommit.h"
#include "TimedCalls.h"
#include "FastConstantArrange.h"
#include "RouteRangeWalk.h"
#include "RouteStereoDraw.h"
#include "ShadowRangeWalk.h"
#include "AddressSpaceProbe.h"
#include "DistantLodProbe.h"
#include "DistantViewUnload.h"
#include "LodLists.h"
#include "LodMerge.h"
#include "LodMergeLook.h"
#include "LightListIndex.h"
#include "NewCellsHoldBack.h"
#include "FurnitureList.h"
#include "GridLoadSpread.h"
#include "ShadowListByDistance.h"
#include "ShadowRecorder.h"
#include "ShadowTimeInfo.h"
#include "UpdateNotice.h"
#include "WaterReflectionMap.h"

#include <windows.h>

#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

namespace {

constexpr const char* kLogFile = "OBNG.log";
constexpr const char* kIniFile = "OBNG.ini";
// A harness run's settings, written next to the DLL for the run and removed
// after it, so the player's OBNG.ini is never touched (the shape of OBVR's
// OBVR-test.ini). When it exists it replaces OBNG.ini entirely.
constexpr const char* kTestIniFile = "OBNG-test.ini";

HMODULE g_module = nullptr;
SRWLOCK g_logLock = SRWLOCK_INIT;

// The log's file stays open for the session (under the lock). Until 2026-12-09 every line opened, wrote and closed
// it: [Probe] HitchWatch found the main thread inside that open in frames of 22 to 33 ms at every summary (run
// obng-profile-ic-flight/20261209-090111). A line is formatted outside the lock and written with one WriteFile, so
// the system has it at once - a crash loses nothing. Lines end in CR LF as the text-mode file wrote them.
HANDLE g_logFile = INVALID_HANDLE_VALUE;

void OpenLogLocked(DWORD disposition) {
	if (g_logFile != INVALID_HANDLE_VALUE) {
		CloseHandle(g_logFile);
	}
	g_logFile = CreateFileA(kLogFile, FILE_APPEND_DATA, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, disposition,
	                        FILE_ATTRIBUTE_NORMAL, nullptr);
}

void AppendLine(const char* format, va_list args) {
	char local[2048];
	va_list again;
	va_copy(again, args);
	const int length = std::vsnprintf(local, sizeof(local) - 2, format, args);
	std::string large;
	char* text = local;
	if (length >= static_cast<int>(sizeof(local)) - 2) {
		large.resize(static_cast<std::size_t>(length) + 3);
		std::vsnprintf(large.data(), static_cast<std::size_t>(length) + 1, format, again);
		text = large.data();
	}
	va_end(again);
	if (length < 0) {
		return;
	}
	text[length] = '\r';
	text[length + 1] = '\n';
	AcquireSRWLockExclusive(&g_logLock);
	if (g_logFile == INVALID_HANDLE_VALUE) {
		OpenLogLocked(OPEN_ALWAYS);
	}
	if (g_logFile != INVALID_HANDLE_VALUE) {
		DWORD written = 0;
		WriteFile(g_logFile, text, static_cast<DWORD>(length) + 2, &written, nullptr);
	}
	ReleaseSRWLockExclusive(&g_logLock);
}

void Log(const char* format, ...) {
	va_list args;
	va_start(args, format);
	AppendLine(format, args);
	va_end(args);
}

// The finished session's log goes to OBNG-logs under its last write's time
// (LogKeepLogic.h) before the new one starts; an empty or missing log is
// nothing to keep. Called under the log's lock.
void KeepLastLog() {
	namespace logkeep = obng::plugin::logkeep;
	WIN32_FILE_ATTRIBUTE_DATA data{};
	if (!GetFileAttributesExA(kLogFile, GetFileExInfoStandard, &data) || (data.nFileSizeLow == 0 && data.nFileSizeHigh == 0)) {
		return;
	}
	FILETIME local{};
	SYSTEMTIME t{};
	if (!FileTimeToLocalFileTime(&data.ftLastWriteTime, &local) || !FileTimeToSystemTime(&local, &t)) {
		return;
	}
	CreateDirectoryA(logkeep::kFolder, nullptr);
	const std::string folder = std::string(logkeep::kFolder) + "\\";
	const std::string kept = folder + logkeep::KeptName(logkeep::Stamp{t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute, t.wSecond});
	if (!MoveFileExA(kLogFile, kept.c_str(), MOVEFILE_REPLACE_EXISTING)) {
		return;
	}
	std::vector<std::string> names;
	WIN32_FIND_DATAA found{};
	const HANDLE find = FindFirstFileA((folder + "OBNG-*.log").c_str(), &found);
	if (find != INVALID_HANDLE_VALUE) {
		do {
			names.emplace_back(found.cFileName);
		} while (FindNextFileA(find, &found));
		FindClose(find);
	}
	for (const std::string& name : logkeep::ToRemove(names, logkeep::kKeep)) {
		DeleteFileA((folder + name).c_str());
	}
}

void ResetLog() {
	AcquireSRWLockExclusive(&g_logLock);
	if (g_logFile != INVALID_HANDLE_VALUE) {  // the last session's file is moved away: not while it is open
		CloseHandle(g_logFile);
		g_logFile = INVALID_HANDLE_VALUE;
	}
	KeepLastLog();
	const HANDLE fresh = CreateFileA(kLogFile, GENERIC_WRITE, FILE_SHARE_READ, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);  // empty
	if (fresh != INVALID_HANDLE_VALUE) {
		CloseHandle(fresh);
	}
	OpenLogLocked(OPEN_ALWAYS);
	ReleaseSRWLockExclusive(&g_logLock);
}

bool IniPath(char* path, size_t length, const char* name) {
	char module[MAX_PATH] = {};
	if (GetModuleFileNameA(g_module, module, MAX_PATH) == 0) {
		return false;
	}
	char* slash = std::strrchr(module, '\\');
	if (slash == nullptr) {
		return false;
	}
	*(slash + 1) = '\0';
	std::snprintf(path, length, "%s%s", module, name);
	return true;
}

// The route settings as last read, for the installers that are not among the host's (the constant map's
// arranging, which wants the shadow's and the route's switch together).
obng::plugin::RouteSettings g_routeAsRead;

// The INI in use: a harness run's OBNG-test.ini when it is there, else OBNG.ini.
bool ActiveIniPath(char* path, size_t length) {
	if (!IniPath(path, length, kTestIniFile) || GetFileAttributesA(path) == INVALID_FILE_ATTRIBUTES) {
		if (!IniPath(path, length, kIniFile) || GetFileAttributesA(path) == INVALID_FILE_ATTRIBUTES) {
			return false;
		}
	}
	return true;
}

void ReadVolatilePack(obng::plugin::Settings& settings, const char* path) {
	settings.shadow.volatilePack = GetPrivateProfileIntA("Shadow", "VolatilePack", 0, path);
	settings.route.volatilePack = GetPrivateProfileIntA("Route", "VolatilePack", 0, path);
}

bool ReadSettings(obng::plugin::Settings* settings) {
	char path[MAX_PATH] = {};
	if (!ActiveIniPath(path, sizeof(path))) {
		return false;
	}
	obng::plugin::ShadowSettings& s = settings->shadow;
	s.update = GetPrivateProfileIntA("Shadow", "TimeInfoUpdate", 1, path) != 0;
	s.init = GetPrivateProfileIntA("Shadow", "TimeInfoInit", 1, path) != 0;
	s.freeze = GetPrivateProfileIntA("Shadow", "TimeInfoFreeze", 1, path) != 0;
	s.unfreeze = GetPrivateProfileIntA("Shadow", "TimeInfoUnfreeze", 1, path) != 0;
	s.loadingMenuTick = GetPrivateProfileIntA("Shadow", "LoadingMenuTick", 1, path) != 0;
	s.loadingMenuCtor = GetPrivateProfileIntA("Shadow", "LoadingMenuCtor", 1, path) != 0;
	s.rangeWalk = GetPrivateProfileIntA("Shadow", "RangeWalk", 0, path) != 0;
	char order[32] = {};
	GetPrivateProfileStringA("Shadow", "RangeWalkOrder", "original-first", order, sizeof(order), path);
	bool orderKnown = false;
	s.rangeWalkOrder = obng::plugin::ParseRangeWalkOrder(order, &orderKnown);
	if (!orderKnown) {
		Log("Settings: [Shadow] RangeWalkOrder=%s is neither original-first nor rebuild-first - original-first used", order);
	}
	s.sqrt = GetPrivateProfileIntA("Shadow", "Sqrt", 0, path) != 0;
	s.actorUpdate = GetPrivateProfileIntA("Shadow", "ActorUpdate", 0, path) != 0;
	s.gridUpdate = GetPrivateProfileIntA("Shadow", "GridUpdate", 0, path) != 0;
	ReadVolatilePack(*settings, path);
	s.fpuControlWord = GetPrivateProfileIntA("Probe", "FpuControlWord", 1, path) != 0;
	s.havokPlanner = GetPrivateProfileIntA("Probe", "HavokPlanner", 1, path) != 0;
	s.callCounters = GetPrivateProfileIntA("Probe", "CallCounters", 0, path) != 0;
	s.passSteps = GetPrivateProfileIntA("Probe", "PassSteps", 0, path) != 0;
	s.packCache = GetPrivateProfileIntA("Probe", "PackCache", 0, path) != 0;
	s.constantUploads = GetPrivateProfileIntA("Probe", "ConstantUploads", 0, path) != 0;
	s.viewConstants = GetPrivateProfileIntA("Probe", "ViewConstants", 0, path) != 0;
	s.drawEntries = GetPrivateProfileIntA("Probe", "DrawEntries", 0, path) != 0;
	s.sceneUpdate = GetPrivateProfileIntA("Probe", "SceneUpdate", 0, path) != 0;
	s.actorUpdateTiming = GetPrivateProfileIntA("Probe", "ActorUpdateTiming", 0, path) != 0;
	if (s.viewConstants && !s.constantUploads) {
		s.constantUploads = true;  // the view probe keys the uploads probe's verdicts
	}
	s.occlusion = GetPrivateProfileIntA("Probe", "Occlusion", 0, path) != 0;
	s.occlusionEvery = GetPrivateProfileIntA("Probe", "OcclusionEvery", 31, path);
	s.unroutedDraws = GetPrivateProfileIntA("Probe", "UnroutedDraws", 0, path) != 0;
	s.grass = GetPrivateProfileIntA("Probe", "Grass", 0, path) != 0;
	s.memoryProbe = GetPrivateProfileIntA("Probe", "Memory", 1, path) != 0;
	s.heapCalls = GetPrivateProfileIntA("Probe", "HeapCalls", 0, path) != 0;
	s.lockCalls = GetPrivateProfileIntA("Probe", "LockCalls", 0, path) != 0;
	s.processManager = GetPrivateProfileIntA("Probe", "ProcessManager", 0, path) != 0;
	s.actorCensus = GetPrivateProfileIntA("Probe", "ActorCensus", 0, path) != 0;
	s.constantArrange = GetPrivateProfileIntA("Shadow", "ConstantArrange", 0, path) != 0;
	s.mismatchLines = GetPrivateProfileIntA("Log", "MismatchLines", 20, path);
	s.summaryEverySeconds = GetPrivateProfileIntA("Log", "SummaryEverySeconds", 10, path);
	s.summaryTimer = GetPrivateProfileIntA("Log", "SummaryTimer", 0, path) != 0;
	obng::plugin::RouteSettings& r = settings->route;
	r.rangeWalk = GetPrivateProfileIntA("Route", "RangeWalk", 0, path) != 0;
	r.sqrt = GetPrivateProfileIntA("Route", "Sqrt", 0, path) != 0;
	r.actorUpdate = GetPrivateProfileIntA("Route", "ActorUpdate", 0, path) != 0;
	r.gridUpdate = GetPrivateProfileIntA("Route", "GridUpdate", 0, path) != 0;
	r.actorBatch = GetPrivateProfileIntA("Route", "ActorBatch", 0, path) != 0;
	r.constantArrange = GetPrivateProfileIntA("Route", "ConstantArrange", 0, path) != 0;
	r.actorBatchTicks = GetPrivateProfileIntA("Route", "ActorBatchTicks", 0, path) != 0;
	r.actorBatchAlternate = GetPrivateProfileIntA("Route", "ActorBatchAlternate", 0, path) != 0;
	r.actorBatchProcessGone = GetPrivateProfileIntA("Route", "ActorBatchProcessGone", 1, path) != 0;
	r.collisionWrites = GetPrivateProfileIntA("Probe", "CollisionWrites", 0, path) != 0;
	r.actorUnusedBones = GetPrivateProfileIntA("Route", "ActorUnusedBones", 0, path) != 0;
	r.actorFarEvery = GetPrivateProfileIntA("Route", "ActorFarEvery", 1, path);
	if (GetPrivateProfileIntA("Route", "ActorFarWhole", 0, path) != 0) {
		r.actorFarEvery = 1;  // the whole update is left out instead (ActorFarUpdate.cpp): not the skeleton's a second time
	}
	r.actorFarDistance = static_cast<float>(GetPrivateProfileIntA("Route", "ActorFarDistance", 6000, path));
	r.actorFarAlternate = GetPrivateProfileIntA("Route", "ActorFarAlternate", 0, path) != 0;
	r.actorUnusedFingers = GetPrivateProfileIntA("Route", "ActorUnusedFingers", 0, path) != 0;
	r.unusedFingersAlternate = GetPrivateProfileIntA("Probe", "UnusedFingersAlternate", 0, path) != 0;
	r.unusedBonesProbe = GetPrivateProfileIntA("Probe", "UnusedBones", 0, path) != 0;
	r.stereoDraw = GetPrivateProfileIntA("Route", "StereoDraw", 0, path) != 0;
	bool eyesKnown = false;
	r.stereoEyes = obng::plugin::StereoEyesFromIni(GetPrivateProfileIntA("Route", "StereoEyes", 1, path), &eyesKnown);
	if (!eyesKnown) {
		Log("Settings: [Route] StereoEyes is neither 1 nor 2 - 1 used");
	}
	r.stereoTestOneEye = GetPrivateProfileIntA("Route", "StereoTestOneEye", 0, path) != 0;
	if (r.stereoTestOneEye) {
		Log("Settings: [Route] StereoTestOneEye=1 - A MEASUREMENT, NOT FOR PLAY: the second eye is not drawn, its half of the picture stays empty");
	}
	char shift[32] = {};
	GetPrivateProfileStringA("Route", "StereoTestEyeShift", "0", shift, sizeof(shift), path);
	r.stereoTestEyeShift = static_cast<float>(std::strtod(shift, nullptr));
	char reapply[32] = {};
	GetPrivateProfileStringA("Route", "StereoReapply", "view", reapply, sizeof(reapply), path);
	bool reapplyKnown = false;
	r.stereoReapply = obng::plugin::StereoReapplyFromIni(reapply, &reapplyKnown);
	if (!reapplyKnown) {
		Log("Settings: [Route] StereoReapply=%s is neither slot14, view nor none - view used", reapply);
	}
	if (const char* blocker = obng::plugin::occlusion::BlockedBy(s.passSteps, s.drawEntries, s.constantUploads, r.stereoDraw);
	    s.occlusion && blocker != nullptr) {
		Log("Settings: [Probe] Occlusion=1 cannot run beside %s (they share entries) - the occlusion probe is off", blocker);
		s.occlusion = false;
	}
	if (s.grass && !r.stereoDraw) {
		Log("Settings: [Probe] Grass=1 counts nothing without [Route] StereoDraw=1 (it counts through the route's detours)");
	}
	if (s.unroutedDraws && !r.stereoDraw) {
		Log("Settings: [Probe] UnroutedDraws=1 counts nothing without [Route] StereoDraw=1 (its hooks are put at the first routed draw)");
	}
	r.stereoFollowers = GetPrivateProfileIntA("Route", "StereoFollowers", 1, path) != 0;
	r.stereoRestoreDirect = GetPrivateProfileIntA("Route", "StereoRestoreDirect", 1, path) != 0;
	r.stereoParticles = GetPrivateProfileIntA("Route", "StereoParticles", 1, path) != 0;
	r.stereoCarryConstants = GetPrivateProfileIntA("Route", "StereoCarryConstants", 1, path) != 0;
	r.stereoDrawTimer = GetPrivateProfileIntA("Route", "StereoDrawTimer", 0, path) != 0;
	r.stereoTraceConstants = GetPrivateProfileIntA("Route", "StereoTraceConstants", 0, path) != 0;
	r.stereoTwin = static_cast<int>(GetPrivateProfileIntA("Route", "StereoTwin", 0, path));
	r.stereoTwinAlternate = GetPrivateProfileIntA("Route", "StereoTwinAlternate", 0, path) != 0;
	r.occlusionCull = GetPrivateProfileIntA("Route", "OcclusionCull", 0, path) != 0;
	r.occlusionCullMaxAge = obng::plugin::occlusion_cull::MaxAgeFromIni(GetPrivateProfileIntA("Route", "OcclusionCullMaxAge", 2, path));
	r.occlusionCullMargin = obng::plugin::occlusion_cull::MarginFromIni(GetPrivateProfileIntA("Route", "OcclusionCullMargin", 2, path));
	{
		r.occlusionCullBeforeBlend = static_cast<int>(GetPrivateProfileIntA("Route", "OcclusionCullBeforeBlend", 1, path));
		r.occlusionCullBeforeBlendAlternate = GetPrivateProfileIntA("Route", "OcclusionCullBeforeBlendAlternate", 0, path) != 0;
		r.occlusionCullLod = static_cast<int>(GetPrivateProfileIntA("Route", "OcclusionCullLod", 0, path));
		r.occlusionCullAct = static_cast<int>(GetPrivateProfileIntA("Route", "OcclusionCullAct", 1, path));
		r.occlusionCullQuick = static_cast<int>(GetPrivateProfileIntA("Route", "OcclusionCullQuick", 1, path));
		r.occlusionCullStandDown = static_cast<int>(GetPrivateProfileIntA("Route", "OcclusionCullStandDown", 0, path));
		const UINT every = GetPrivateProfileIntA("Route", "OcclusionCullVisibleEvery", 1, path);
		r.occlusionCullVisibleEvery = every < 1 ? 1 : every > 16 ? 16 : every;
	}
	r.occlusionCullVisibleAlternate = GetPrivateProfileIntA("Route", "OcclusionCullVisibleAlternate", 0, path) != 0;
	char cullMove[32] = {};
	GetPrivateProfileStringA("Route", "OcclusionCullMaxMove", "100", cullMove, sizeof(cullMove), path);
	r.occlusionCullMaxMove = static_cast<float>(std::strtod(cullMove, nullptr));
	char cullTurn[32] = {};
	GetPrivateProfileStringA("Route", "OcclusionCullMaxTurn", "10", cullTurn, sizeof(cullTurn), path);
	r.occlusionCullMaxTurn = static_cast<float>(std::strtod(cullTurn, nullptr));
	r.occlusionCullFlat = GetPrivateProfileIntA("Route", "OcclusionCullFlat", 0, path) != 0;
	r.occlusionCullStats = GetPrivateProfileIntA("Route", "OcclusionCullStats", 0, path) != 0;
	r.occlusionCullNodes = GetPrivateProfileIntA("Route", "OcclusionCullNodes", 0, path) != 0;
	r.occlusionCullNodeLog = static_cast<UInt32>(GetPrivateProfileIntA("Route", "OcclusionCullNodeLog", 0, path));
	r.occlusionCullEyeTarget = GetPrivateProfileIntA("Route", "OcclusionCullEyeTarget", 1, path) != 0;
	r.occlusionCullDriverLog = GetPrivateProfileIntA("Route", "OcclusionCullDriverLog", 0, path) != 0;
	r.occlusionCullTrace = static_cast<UInt32>(GetPrivateProfileIntA("Route", "OcclusionCullTrace", 0, path));
	char traceDepth[32] = {};
	GetPrivateProfileStringA("Route", "OcclusionCullTraceDepth", "-1", traceDepth, sizeof(traceDepth), path);
	r.occlusionCullTraceDepth = static_cast<float>(std::strtod(traceDepth, nullptr));
	if (const char* blocker = obng::plugin::occlusion_cull::BlockedBy(r.stereoDraw, s.passSteps, s.constantUploads, s.occlusion);
	    r.occlusionCull && blocker != nullptr) {
		Log("Settings: [Route] OcclusionCull=1 cannot run beside %s - the culler is off", blocker);
		r.occlusionCull = false;
	}
	Log("Settings: [Route] OcclusionCull=%d OcclusionCullFlat=%d OcclusionCullMaxAge=%u OcclusionCullMargin=%u OcclusionCullMaxMove=%.0f "
	    "OcclusionCullMaxTurn=%.0f OcclusionCullTrace=%u",
	    r.occlusionCull ? 1 : 0, r.occlusionCullFlat ? 1 : 0, r.occlusionCullMaxAge, r.occlusionCullMargin, static_cast<double>(r.occlusionCullMaxMove),
	    static_cast<double>(r.occlusionCullMaxTurn), r.occlusionCullTrace);
	g_routeAsRead = r;
	obng::plugin::FixSettings& f = settings->fix;
	f.grassFade = GetPrivateProfileIntA("Fix", "GrassFade", 1, path) != 0;
	char fadeReach[32] = {};
	GetPrivateProfileStringA("Fix", "GrassFadeReach", "game", fadeReach, sizeof(fadeReach), path);
	bool fadeReachKnown = false;
	f.grassFadeIniReach = obng::plugin::grass_fade::ReachFromIni(fadeReach, &fadeReachKnown) == obng::plugin::grass_fade::Reach::kIni;
	if (!fadeReachKnown) {
		Log("Settings: [Fix] GrassFadeReach=%s is neither game nor ini - game used", fadeReach);
	}
	Log("Settings: [Fix] GrassFade=%d GrassFadeReach=%s", f.grassFade ? 1 : 0, f.grassFadeIniReach ? "ini" : "game");
	Log("Settings from %s: TimeInfoUpdate=%d TimeInfoInit=%d TimeInfoFreeze=%d TimeInfoUnfreeze=%d LoadingMenuTick=%d "
	    "LoadingMenuCtor=%d RangeWalk=%d RangeWalkOrder=%s Sqrt=%d ActorUpdate=%d FpuControlWord=%d HavokPlanner=%d CallCounters=%d PassSteps=%d PackCache=%d ConstantUploads=%d ViewConstants=%d DrawEntries=%d SceneUpdate=%d Occlusion=%d OcclusionEvery=%u UnroutedDraws=%d Grass=%d Memory=%d MismatchLines=%u SummaryEverySeconds=%u "
	    "SummaryTimer=%d Route RangeWalk=%d Sqrt=%d ActorUpdate=%d StereoDraw=%d StereoEyes=%u StereoTestEyeShift=%.3f StereoReapply=%s StereoFollowers=%d StereoRestoreDirect=%d StereoParticles=%d StereoCarryConstants=%d StereoTraceConstants=%d",
	    path, s.update ? 1 : 0, s.init ? 1 : 0, s.freeze ? 1 : 0, s.unfreeze ? 1 : 0, s.loadingMenuTick ? 1 : 0,
	    s.loadingMenuCtor ? 1 : 0, s.rangeWalk ? 1 : 0, obng::plugin::RangeWalkOrderName(s.rangeWalkOrder), s.sqrt ? 1 : 0, s.actorUpdate ? 1 : 0, s.fpuControlWord ? 1 : 0, s.havokPlanner ? 1 : 0, s.callCounters ? 1 : 0,
	    s.passSteps ? 1 : 0, s.packCache ? 1 : 0, s.constantUploads ? 1 : 0, s.viewConstants ? 1 : 0, s.drawEntries ? 1 : 0, s.sceneUpdate ? 1 : 0, s.occlusion ? 1 : 0, s.occlusionEvery, s.unroutedDraws ? 1 : 0, s.grass ? 1 : 0, s.memoryProbe ? 1 : 0, s.mismatchLines, s.summaryEverySeconds, s.summaryTimer ? 1 : 0, r.rangeWalk ? 1 : 0, r.sqrt ? 1 : 0, r.actorUpdate ? 1 : 0, r.stereoDraw ? 1 : 0, static_cast<unsigned>(r.stereoEyes), static_cast<double>(r.stereoTestEyeShift), obng::plugin::StereoReapplyName(r.stereoReapply), r.stereoFollowers ? 1 : 0, r.stereoRestoreDirect ? 1 : 0, r.stereoParticles ? 1 : 0, r.stereoCarryConstants ? 1 : 0, r.stereoTraceConstants ? 1 : 0);
	return true;
}

void InitRecorderSideEffect(const obng::plugin::ShadowSettings& settings) {
	obng::plugin::InitRecorder(settings, &Log);
	obng::plugin::InstallConstantArrange(settings, g_routeAsRead, &Log);
}

uint32_t InstallShadowSideEffect(const obng::plugin::ShadowSettings& settings) {
	return obng::plugin::InstallShadowTimeInfo(settings, &Log);
}

uint32_t InstallShadowLoadingMenuSideEffect(const obng::plugin::ShadowSettings& settings) {
	return obng::plugin::InstallShadowLoadingMenu(settings, &Log);
}

uint32_t InstallShadowRangeWalkSideEffect(const obng::plugin::ShadowSettings& settings) {
	return obng::plugin::InstallShadowRangeWalk(settings, &Log);
}

uint32_t InstallRouteRangeWalkSideEffect(const obng::plugin::RouteSettings& settings) {
	return obng::plugin::InstallRouteRangeWalk(settings, &Log);
}

uint32_t InstallRouteStereoDrawSideEffect(const obng::plugin::RouteSettings& settings) {
	// The culler sits above the route (Do_RenderShape, the finish) and asks it
	// for the eye data; Load calls this only with the route on.
	const uint32_t made = obng::plugin::InstallRouteStereoDraw(settings, &Log) + obng::plugin::InstallOcclusionCull(settings, &Log);
	char path[MAX_PATH] = {};
	if (ActiveIniPath(path, sizeof(path))) {
		obng::plugin::InstallGpuPassTimer(path, &Log);  // before the instancing: its pass list hook serves the timer too
		obng::plugin::InstallDrawInstancing(path, settings, &Log);  // below the culler: its two patches are not among the counted ones
	}
	return made;
}

bool StartSummaryTimerSideEffect(const obng::plugin::ShadowSettings&) {
	return obng::plugin::StartSummaryTimer();
}

void InstallLateProbes(const char* path) {
	obng::plugin::InstallArchiveInflate(path, &Log);  // [Route] the two calls of zlib's inflate 0x007425A0
	obng::plugin::InstallAssetOptimizer(path, &Log);
	obng::plugin::InstallNativeCaches(path, &Log);
	obng::plugin::InstallActorFarUpdate(path, &Log);  // before the census: the route has the entry first
	obng::plugin::InstallReferenceAnimRate(path, &Log);  // before the [Timed] lines: the route has the entry first
	obng::plugin::InstallCellAnimList(path, &Log);       // the cells' loop over their references, the same way
	obng::plugin::InstallCellScriptList(path, &Log);     // the cells' loop over their references' scripts, before the [Timed] lines
	obng::plugin::InstallFurnitureList(path, &Log);      // [Route] TESObjectCELL::EnumReferencesCloseToPoint 0x004CBC20, its lists from the loop above
	obng::plugin::InstallActorShadowRest(path, &Log);   // call sites and two patches inside the actor shadow step, no entry
	obng::plugin::InstallTreeUpdateTurns(path, &Log);    // the tree node's update pass, before the [Timed] lines
	obng::plugin::InstallWaterReflectionRest(path, &Log);  // the reflection render's entry and the water shader's pipeline step
	obng::plugin::InstallPassListCull(path, &Log);      // four entries of the batch renderer, before the [Timed] lines
	obng::plugin::InstallTreeNodeCull(path, &Log);      // a setting of the occlusion culler's walk
	obng::plugin::InstallCullPrefetch(path, &Log);
	obng::plugin::InstallCellListAhead(path, &Log);
	obng::plugin::InstallCellListFar(path, &Log);
	obng::plugin::InstallPassListKeep(path, &Log);      // the relight's two call sites and three vtable slots, no entry
	obng::plugin::InstallShadowReceiverFilter(path, &Log);  // AddGeometry's entry (not with [Shadow] RangeWalk)
	obng::plugin::InstallActorThreads(path, &Log);           // inside the actors' batch (needs it installed: the routes come first)
	obng::plugin::InstallScaledTime(path, &Log);             // every time controller's scaled time, without its lock
	obng::plugin::InstallOcclusionCullDepthTrace(path, &Log);  // [Probe] OcclusionCullDepthTrace: which device call writes the depth the culler reads
	obng::plugin::InstallTrapListener(path, &Log);  // [Fix] TrapListener: the trap listener's constructor and destructor (entries) and ~TESObjectREFR's end (ReferenceTeardown)
	obng::plugin::InstallGrassAllAround(path, &Log);
	obng::plugin::InstallWaterReflectionMap(path, &Log);  // [Fix] WaterReflectionMapSize: the size pushed at 0x0049BFAE, written before the first step
	obng::plugin::InstallHorseFade(path, &Log);  // [Fix] HorseFade: the horse fade pointer, on ~TESObjectREFR's end (ReferenceTeardown, no patch of its own)
	obng::plugin::InstallInventoryScriptWalk(path, &Log);  // [Fix] InventoryScriptWalk: the item script call at 0x0048E89B (no entry)
	obng::plugin::InstallRiderBlend(path, &Log);  // [Fix] RiderBlend: the rider rebind, the sequence's and the multi-target controller's ends, ClearInterpolators (entries)
	obng::plugin::InstallEditorIdKeys(path, &Log);  // [Probe] EditorIdKeys: the editor-ID map's keys against their forms (a step hook, no patch)
	obng::plugin::InstallDetectionProbe(path, &Log);
	obng::plugin::InstallAllyProbe(path, &Log);
	obng::plugin::InstallPeriodicAllies(path, &Log);
	obng::plugin::InstallCombatEventTrial(path, &Log);
	obng::plugin::InstallCombatEvents(path, &Log);
	obng::plugin::InstallCombatLookup(path, &Log);
	obng::plugin::InstallCombatStop(path, &Log);
}

uint32_t InstallProbesSideEffect(const obng::plugin::ShadowSettings& settings) {
	obng::plugin::InstallHeapProbe(settings, &Log);
	obng::plugin::InstallProcessProbe(settings, &Log);
	char path[MAX_PATH] = {};
	const bool havePath = ActiveIniPath(path, sizeof(path));
	if (havePath) {
		obng::plugin::InstallCrashReport(path, &Log);  // [Log] CrashReport: the process's filter for unhandled exceptions and a step hook (no patch)
		obng::plugin::InstallVoiceDecode(path, &Log);  // before the probe: both want the voice player's entry, the route has it first
		obng::plugin::InstallVoiceProbe(path, &Log);
		obng::plugin::InstallCodePatchProbe(path, &Log);
		obng::plugin::InstallContactDedup(path, &Log);
		obng::plugin::InstallSweepCache(path, &Log);
		obng::plugin::InstallGeometryPackSkip(path, &Log);
		obng::plugin::InstallLodLists(path, &Log);  // [Route] the two pushes of the distant files' names 0x004BD57F and 0x004F2903; before the loose file listing, which would not know files written after it
		obng::plugin::InstallFileFindCache(path, &Log);  // FindFile's entry (not with a [Timed] line on 0x00431020)
		obng::plugin::InstallLooseFileList(path, &Log);  // FileFinder's search slot's entry 0x00431800
		obng::plugin::InstallTextureLockSkip(path, &Log);  // a patch inside the texture prepare 0x0077AC90 (its entry stays free)
		obng::plugin::InstallTreeLodKeyIndex(path, &Log);  // [Route] 0x007B3A40 and DistantLODShaderProperty::AddDistantLOD 0x007B4010
		obng::plugin::InstallArchiveNamesKeep(path, &Log);  // [Route] ArchiveManager::CleanupArchiveStringsAfterStartup 0x0042C970
		obng::plugin::InstallPluginFlushSkip(path, &Log);  // [Route] the OBSE plugins' imports of FlushFileBuffers, at the first update step
		obng::plugin::InstallScriptRunProbe(path, &Log);  // [Probe] ScriptRunner::Run 0x00517330
		obng::plugin::InstallGridMovePauseAhead(path, &Log);  // [Route] BSTaskManager::Pause 0x004322B0 and TES::UpdateCurrentGridCell 0x00444FB0 (before the probes on them)
		obng::plugin::InstallLoaderWaitProbe(path, &Log);  // the loader pause 0x004322B0, its IO wait 0x00431F50, CreateTextureImage 0x00442890 (not with [Timed] lines on them)
		obng::plugin::InstallSoundAttachSpread(path, &Log);  // [Route] TESObjectREFR::AttachSound's entry 0x004D9310 (not with a [Timed] line on it)
		obng::plugin::InstallAttachBoundBatch(path, &Log);  // [Route] TESObjectCELL::UpdateReferences3DandProcess 0x004CB790 and NiNode::UpdateUpwardPass 0x00709EC0
		obng::plugin::InstallHeadTurnBounds(path, &Log);  // [Route] BSBipNode::UpdateNodeButSkip 0x0047CA90
		obng::plugin::InstallNodeByName(path, &Log);  // [Route] NiNode::GetObjectByName 0x0070AC00
		obng::plugin::InstallGrassChunkIndex(path, &Log);  // [Route] TallGrassShaderProperty::ContainsChunk 0x007C2EC0 and the five writers of the chunk lists
		obng::plugin::InstallLightAttachSpread(path, &Log);  // [Route] the calls of TESObjectCELL::AttachLights at 0x004D641F and 0x004D6483 (after GridMovePauseAhead: it asks whether a move is near)
		obng::plugin::InstallCellAttachOnce(path, &Log);  // [Route] TES::GridArrayLoad 0x00444340 and seven calls in it, AttachToWorld, AttachModels and UpdateReference3D
		obng::plugin::InstallGridLoadSpread(path, &Log);  // [Route] the call 0x004443EC in TES::GridArrayLoad (after CellAttachOnce, which stands at the load's entry; its step hook runs before the next one's)
		obng::plugin::InstallNewCellsHoldBack(path, &Log);  // [Route] the roots of the cells CellAttachOnce names (before FarGridDefer: its step hook runs behind this one's)
		obng::plugin::InstallMenuTextureKeep(path, &Log);  // [Route] the tile's call of NiSourceTexture::Create at 0x0059147C
		obng::plugin::InstallEquipModelKeep(path, &Log);  // [Route] ModelLoader::LoadFile's entry 0x00439EB0 (before [Probe] SlowCalls, which then leaves its model line out)
		obng::plugin::InstallStreamCleanupNoWait(path, &Log);  // [Route] NiStream::RemoveAllObjects' entry 0x00712930 and the destructor's enter call 0x00713CC2
		obng::plugin::InstallSoundBufferShare(path, &Log);  // [Route] the WAV reader's entry 0x006AABD0 (not with a [Timed] line on it)
		obng::plugin::InstallWavFill(path, &Log);  // [Route] the WAV reader's copy loop at 0x006AAFB2
		obng::plugin::InstallHeadCancelNoWait(path, &Log);  // [Route] the child loop's cancel call at 0x0043930A
		obng::plugin::InstallAddressSpaceProbe(path, &Log);  // [Probe] no patch: a thread that reserves and frees a block
		obng::plugin::InstallDistantViewUnload(path, &Log);  // [Route] no patch: a step hook that calls 0x007B3DB0 and 0x00481E20 on the first step inside
		obng::plugin::InstallDistantLodProbe(path, &Log);  // [Probe] no patch: a step hook that counts the distant grid
		obng::plugin::InstallLodMergeLook(path, &Log);  // [Probe] no patch: a step hook that logs one distant cell's make-up once
		obng::plugin::InstallLodMerge(path, &Log);  // [Route] no patch: a step hook and a worker thread that merge settled distant cells
		obng::plugin::InstallCancelWaitProbe(path, &Log);  // [Probe] the IO manager cancel's entry 0x00432130 and its load of Sleep at 0x00432147
		obng::plugin::InstallBodyTexturePreload(path, &Log);  // the loading screen's call of the loader pause at 0x005ADADC (no entry)
		obng::plugin::InstallSlowCallProbe(path, &Log);  // the script line 0x005169A0 and the source texture 0x00701E00 (not with [Timed] lines on them)
		obng::plugin::InstallAnimationPauseBatch(path, &Log);  // the animation setup's entry 0x00475D80 and the resume's call at 0x0043A088
		obng::plugin::InstallAnimationLazyAppend(path, &Log);  // the append's call at 0x00474348 in 0x00474070 (the set up's begin and end come from the detour above)
		obng::plugin::InstallEquipReloadOnce(path, &Log);  // [Route] Animation::ReloadTargets 0x00473200 and Actor::AddWornItem 0x005F3140 (not with [Timed] lines on them)
		obng::plugin::InstallShadowListByDistance(path, &Log);  // [Route] the actors' update's call of 0x00674820 at 0x0067812C
		obng::plugin::InstallLightListIndex(path, &Log);  // [Route] the calls at 0x007D69D8, 0x007D5935 and 0x007D5F51 and RemoveAllTriShapes 0x007D21F0
		obng::plugin::InstallFogPassFold(path, &Log);  // the pass builder's call of 0x00854190 at 0x0085BA25
		obng::plugin::InstallPoolScan(path, &Log);  // a patch inside the pool allocation 0x00402480 (its entry stays free)
		obng::plugin::InstallPassMaskAlternate(path, &Log);  // no patch: the lighting pass mask 0x00B42F40 flipped at every summary
		obng::plugin::InstallLighting30Kind(path, &Log);  // the object preparation's call of the shader kind chooser at 0x007B8091
		obng::plugin::InstallMusicAsync(path, &Log);  // the music player's seven CoCreateInstance calls (before the probe, which then stays out)
		obng::plugin::InstallQuestTargetDefer(path, &Log);  // the grid's call of the quest targets at 0x004454E6, run a step later (StepHooks)
		obng::plugin::InstallFarGridDefer(path, &Log);  // the far grid's shift (0x00445454) and update (0x00444396) at a crossing, run a step later
		obng::plugin::InstallGridMoveDefer(path, &Log);  // the step's block 0x0040DD6E - 0x0040DE3E run at the step's start; after the quest targets' hook, so their call kept by this move runs a step later still
		obng::plugin::InstallCellEvictionSpread(path, &Log);  // the task pump, the cell request, the grid move's ends and the grid attach (entries), two call sites
		obng::plugin::InstallUnloadRefProbe(path, &Log);  // the unload's reference loop 0x004CB4D0 (entry)
		obng::plugin::InstallCellEvictSplit(path, &Log);  // the eviction's call 0x0043FF68 and three calls inside the unload (the loop's call goes to OBNG's walk, past UnloadRefProbe's entry), the cell lookup 0x004EFE80 (entry, not with a [Timed] line on it)
		obng::plugin::InstallTaskEndBudget(path, &Log);  // the pump's read of its budget at 0x004335D4 (no entry)
		obng::plugin::InstallTaskEndProbe(path, &Log);  // the pump's call of a task's end at 0x00433632 (after CellEvictionSpread, which takes the site when on)
		obng::plugin::InstallFaceGenCacheBudget(path, &Log);  // the FaceGen cache's two limits, written at the first update step (no patch)
		obng::plugin::InstallHangWatch(path, &Log);  // [Probe] HangWatch: a thread that dumps every thread's place when the update steps stop (no patch but a step hook)
		obng::plugin::InstallFaceGenLoad(path, &Log);  // a find's reads of a model's .egm / .egt files, timed and (routed) outside the cache's lock
		obng::plugin::InstallSoundFileCache(path, &Log);  // the WAV reader's mmio procedure (its address at 0x006AAC4A) and the sound folder's pick 0x006A9CD0: files and listings kept after the first read
		obng::plugin::InstallAnimationNameArena(path, &Log);  // the calls of 0x00435830 at 0x004E38C5 / 0x004E3B94 and the list's three frees in 0x00475D80: an actor's animation file names in a block of OBNG's own
		obng::plugin::InstallBodyTexturePremake(path, &Log);  // QueuedHead's run slot 0x00A36CE8 and the skin parts' call at 0x0047ADFF: the NPC's body textures made on the loader's thread
		obng::plugin::InstallMusicGraphProbe(path, &Log);  // the music player's seven CoCreateInstance calls (no entry)
		obng::plugin::InstallArchiveLooseCheck(path, &Log);  // the archives' loose file check's entry 0x0042C1D0 (not with a [Timed] line on it)
		obng::plugin::InstallPoolPageRelease(path, &Log);  // the purge's and the release's entries (not with [Timed] lines on 0x0043FC20 / 0x00402740)
		obng::plugin::InstallSceneOrderCheck(path, &Log);
		obng::plugin::InstallSkinnedCensus(path, &Log);
		obng::plugin::InstallSoundCommit(path, &Log);  // two call sites inside the sound update, no entry
		obng::plugin::InstallDeferredSleep(path, &Log);  // the update step's sleep for the path builder's thread
		obng::plugin::InstallCreatureAnimPreload(path, &Log);  // the call of 0x0043D000 at 0x0043DDC0 in the creature's queue 0x0043DD80: a returning creature's animation files queued
		obng::plugin::InstallPowerAttackAnimKeep(path, &Log);  // the KF release 0x00438540: a power attack's animation file kept at count 0
		obng::plugin::InstallTopicSort(path, &Log);  // TESTopic::SortTopics's entry 0x0052F6D0: the start-up data load, the save load and AddTopics sort the topic list
		obng::plugin::InstallOwnerScanHint(path, &Log);  // the call of GetOwnerTopic at 0x00530DEC in TESTopicInfo::ClearData (no entry): the topic of an overridden INFO, asked of the last topic first during the data load
		obng::plugin::InstallFormCastCache(path, &Log);  // FormComponentCollection::InitFormComponentArray's entry 0x00466E80: a form's 25 dynamic casts kept per vtable
		obng::plugin::InstallMenuFileCache(path, &Log);  // the menu XML's read at 0x00585220 and include scan at 0x00589110 (entries; observe also 0x0058DBD0)
		obng::plugin::InstallSaveRefIdIndex(path, &Log);  // the save's form id search 0x0045E0D0 (entry), kept in step through 0x00462080 and 0x0045E3D0 (entries)
		obng::plugin::InstallLoadingBarWait(path, &Log);  // LoadingMenu::WaitForBar 0x005ADB40 (entry) and its loop's call at 0x005ADBA4
		obng::plugin::InstallTaskMapGuard(path, &Log);  // [Fix] the task maps' DeleteNode entries, their inlined copies, RemoveAt's release and SetAt's replace
		obng::plugin::InstallDirectDrawCensus(path, &Log);  // what the direct draws share, a measurement
		obng::plugin::InstallDrawKindCensus(path, &Log);  // the eye pass's draws by kind, a measurement
		obng::plugin::InstallAlphaGeometryIndex(path, &Log);  // the blended geometry's particle passes by an index (0x007ACF40)
		obng::plugin::InstallTextureUploadAhead(path, &Log);  // managed textures uploaded before their first draw (a step hook, two device slots)
		obng::plugin::InstallCullWarm(path, &Log);  // geometry beside the view drawn ahead of its first look (a step hook; the culler's walk hook calls it)
		obng::plugin::InstallDeviceCallCensus(path, &Log);  // the device calls by what a device thread would do with them, a measurement
		obng::plugin::InstallDrawSize(path, &Log);  // the eye pass's draws by size on screen; [Route] OcclusionCullSmall
		obng::plugin::InstallWanderSearch(path, &Log);  // the wander's furniture search, once a frame
		obng::plugin::InstallCellScripts(path, &Log);  // the frame's script pass without the visits that do nothing
		obng::plugin::InstallFadeNodeExtraData(path, &Log);  // a fade node's "MAL" lookup without the global lock
		obng::plugin::InstallWanderNearDelay(path, &Log);  // the wander: an actor on its own wander point waits the normal delay
		obng::plugin::InstallWanderGiveUp(path, &Log);  // HighProcess's path setup slot: a furniture choice that never gets its path, dropped
		InstallLateProbes(path);
		obng::plugin::InstallUpdateNotice(path, &Log);  // [Updates] a request on a thread of its own and a step hook (no patch)
		obng::plugin::InstallFrameClock(path, &Log);  // [Display] PreciseFrameClock: the clock's one call at 0x0040D8AB (no entry)
		obng::plugin::InstallFrameLimit(path, &Log);  // [Display] FrameLimit: the wait behind the update step (StepHooks, no patch of its own)
	}
	obng::plugin::InstallActorCensus(settings, &Log);
	obng::plugin::InstallLockProbe(settings, &Log);  // its two detours are not among the counted ones
	const uint32_t made = obng::plugin::InstallProbes(settings, &Log);
	// Last of all: a timed function must not take an entry a route or another probe wants.
	if (havePath) {
		obng::plugin::InstallTimedCalls(path, &Log);
	}
	return made;
}

bool InstallFixesSideEffect(const obng::plugin::FixSettings& settings) {
	return obng::plugin::InstallGrassFadeFix(settings, &Log);
}

uint32_t InstallShadowSqrtSideEffect(const obng::plugin::ShadowSettings& settings) {
	return obng::plugin::InstallShadowFastSqrt(settings, &Log);
}

uint32_t InstallRouteSqrtSideEffect(const obng::plugin::RouteSettings& settings) {
	return obng::plugin::InstallRouteFastSqrt(settings, &Log);
}

uint32_t InstallShadowActorUpdateSideEffect(const obng::plugin::ShadowSettings& settings) {
	return obng::plugin::InstallShadowActorUpdate(settings, &Log);
}

uint32_t InstallRouteActorUpdateSideEffect(const obng::plugin::RouteSettings& settings) {
	return obng::plugin::InstallRouteActorUpdate(settings, &Log);
}

uint32_t InstallActorUpdateTimingSideEffect(const obng::plugin::ShadowSettings& settings) {
	return obng::plugin::InstallActorUpdateTiming(settings, &Log);
}

uint32_t InstallShadowVolatilePackSideEffect(const obng::plugin::ShadowSettings& settings) {
	return obng::plugin::InstallShadowVolatilePack(settings, &Log);
}

uint32_t InstallRouteVolatilePackSideEffect(const obng::plugin::RouteSettings& settings) {
	return obng::plugin::InstallRouteVolatilePack(settings, &Log);
}

uint32_t InstallRouteActorBatchSideEffect(const obng::plugin::RouteSettings& settings) {
	return obng::plugin::InstallRouteActorBatch(settings, &Log);
}

const obng::plugin::Host kHost{&ResetLog,
                               &Log,
                               &ReadSettings,
                               &InitRecorderSideEffect,
                               &InstallShadowSideEffect,
                               &InstallShadowLoadingMenuSideEffect,
                               &InstallShadowRangeWalkSideEffect,
                               &InstallRouteRangeWalkSideEffect,
                               &StartSummaryTimerSideEffect,
                               &InstallProbesSideEffect,
                               &InstallRouteStereoDrawSideEffect,
                               &InstallFixesSideEffect,
                               &InstallShadowSqrtSideEffect,
                               &InstallRouteSqrtSideEffect,
                               &InstallShadowActorUpdateSideEffect,
                               &InstallRouteActorUpdateSideEffect,
                               &InstallActorUpdateTimingSideEffect,
                               &InstallShadowVolatilePackSideEffect,
                               &InstallRouteVolatilePackSideEffect,
                               &InstallRouteActorBatchSideEffect};

}  // namespace

BOOL WINAPI DllMain(HINSTANCE instance, DWORD reason, LPVOID) {
	if (reason == DLL_PROCESS_ATTACH) {
		g_module = instance;
		DisableThreadLibraryCalls(instance);
	}
	return TRUE;
}

extern "C" {

__declspec(dllexport) bool OBSEPlugin_Query(const obng::plugin::ExtenderInterfaceHead* xse,
                                            obng::plugin::PluginInfo* info) {
	return obng::plugin::Query(*xse, info, kHost);
}

__declspec(dllexport) bool OBSEPlugin_Load(const obng::plugin::ExtenderInterfaceHead* xse) {
	return obng::plugin::Load(*xse, kHost);
}

// The stereo eye interface for OBVR (StereoEyesApi.h).
uint32_t ObngStereoPlan(void) {
	return obng::plugin::StereoPlan();
}

uint32_t ObngStereoSetEyes(const ObngStereoEyes* eyes) {
	return obng::plugin::SetStereoEyes(eyes);
}

void ObngStereoClearEyes(void) {
	obng::plugin::ClearStereoEyes();
}

}  // extern "C"
