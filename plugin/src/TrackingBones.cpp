#include "TrackingBones.h"

#include <windows.h>
#include "Memory.h"
#include "TrackingBonesBridge.h"

namespace obng::plugin {
namespace {
namespace b = tracking;
using b::Handle;
LogFn g_log = nullptr;
// The stubs update these with LOCK INC. Mode 2 has no counters.
alignas(4) LONG g_seen[b::Count]{}, g_missing[b::Count]{};
static_assert(sizeof(LONG) == sizeof(Handle));

void LogCounts(const char* label, LONG* counts) {
	Handle n[b::Count];
	for (Handle i = 0; i != b::Count; ++i) n[i] = static_cast<Handle>(InterlockedCompareExchange(counts+i, 0, 0));
	g_log("TrackingBones: %s nonAccum %u spine %u ancestors %u parent %u rotation %u head %u",
	      label, n[0], n[1], n[2], n[3], n[4], n[5]);
}

UInt8* MakeStubs(b::Plan& plan, bool count) {
	auto* bytes = static_cast<UInt8*>(VirtualAlloc(nullptr, b::kSize, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE));
	if (!bytes) return nullptr;
	DWORD old;
	if (plan.Emit(bytes, b::kSize, reinterpret_cast<Handle>(bytes),
	              count ? reinterpret_cast<Handle>(g_seen) : 0, count ? reinterpret_cast<Handle>(g_missing) : 0) &&
	    VirtualProtect(bytes, b::kSize, PAGE_EXECUTE_READ, &old) &&
	    FlushInstructionCache(GetCurrentProcess(), bytes, b::kSize)) return bytes;
	VirtualFree(bytes, 0, MEM_RELEASE);
	return nullptr;
}
}  // namespace

void InstallTrackingBones(const char* iniPath, LogFn log) {
	const auto mode = GetPrivateProfileIntA("Fix", "TrackingBones", 0, iniPath);
	if (!mode) return;
	if (mode > 2 || !b::OriginalBody()) {
		log("TrackingBones: invalid mode or changed body at 0x00603500 or 0x0054B010, off");
		return;
	}
	b::Plan plan;
	auto* bytes = MakeStubs(plan, mode == 1);
	if (!bytes) {
		log("TrackingBones: cannot make null guards, off");
		return;
	}
	using Result = b::Plan::Result;
	const auto result = plan.Apply(&SafeWrite);
	if (result == Result::RollbackFailed) {
		log("TrackingBones: rollback failed, some independent guards remain active");
	} else if (result != Result::Installed) {
		VirtualFree(bytes, 0, MEM_RELEASE);
		log("TrackingBones: install refused or failed, off");
	} else {
		if (mode == 1) g_log = log;
		log("TrackingBones: guarding actor and face tracking at 0x00603500 and 0x0054B010, counts %s",
		    mode == 1 ? "on" : "off");
	}
}

void LogTrackingBonesSummary() {
	if (g_log) {
		LogCounts("seen", g_seen);
		LogCounts("missing", g_missing);
	}
}
}  // namespace obng::plugin
