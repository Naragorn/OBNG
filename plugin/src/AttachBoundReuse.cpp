#include "AttachBoundReuse.h"
#include "AttachWorld.h"

#include <windows.h>
#include <atomic>

#include "CodeWriter.h"
#include "Memory.h"
#include "engine/scene/AttachBoundReuseLogic.h"
#include "engine/scene/SceneUpdate.h"

namespace obng::plugin {
namespace {
namespace reuse = engine::scene::attach_bound_reuse;
namespace su = engine::scene::scene_update;
namespace eng = su::engine;
using su::Handle;
using su::Bound;

// Steam 1.2.0416 disassembly checked against tes4decomp TESObjectREFR.cpp,
// NiAVObject.cpp and NiNode.cpp. Only UpdateReference3D's Update(0,false).
constexpr UInt32 kSite = 0x004DC207;
constexpr UInt32 kUp = 0x00709EC0;
constexpr UInt8 kCall[] = {0xe8,0x64,0xb1,0x22,0x00};

struct Scene {
	bool Plain(Handle h) const {
		return eng::Slot(h, eng::kSlotUpdateUpwardPass) == kUp &&
		       eng::Slot(h, eng::kSlotUpdateWorldBound) == su::kNiNodeUpdateWorldBound;
	}
	Handle Parent(Handle h) const { return eng::Dword(h, eng::kParentOffset); }
	unsigned Count(Handle h) const { return eng::Word(h, eng::kChildSlotsOffset); }
	Handle Slots(Handle h) const { return eng::Dword(h, eng::kChildrenOffset); }
	Handle Child(Handle slots, unsigned i) const { return eng::Dword(slots, 4 * i); }
	Bound Read(Handle h) const { return eng::BoundAt(h, eng::kWorldBoundOffset); }
	void Write(Handle h, const Bound& b) const { eng::Port{}.WriteBound(h, b); }
	void OriginalBound(Handle h) const {
		reinterpret_cast<eng::NoArgFn>(su::kNiNodeUpdateWorldBound)(eng::Pointer(h));
	}
	void OriginalUpward(Handle h) const {
		reinterpret_cast<eng::NoArgFn>(eng::Slot(h, eng::kSlotUpdateUpwardPass))(eng::Pointer(h));
	}
};

using UpdateFn = void(__thiscall*)(Handle, UInt32, UInt32);
reuse::Memo g_memo{};
std::atomic_flag g_busy{};
DWORD g_startThread = 0;
bool g_compare = false;
LogFn g_log = nullptr;
std::atomic<UInt32> g_hits{}, g_original{}, g_diff{};
std::atomic<UInt32> g_otherThread{}, g_busyCalls{}, g_noParent{}, g_otherPath{};

void __fastcall Update(Handle root, void*, UInt32 time, UInt32 flag) {
	if (time || flag) {
		reinterpret_cast<UpdateFn>(eng::kNiAVObjectUpdateAddress)(root, time, flag);
		return;
	}
	// 0x00707387..0x0070739C. Even on a hit every downward update runs.
	// Only read the parent after the virtual call, which may reparent root.
	if (attach_world::enabled) attach_world::ReferenceDown(root);
	else reinterpret_cast<eng::UpdateDownwardFn>(eng::Slot(root, eng::kSlotUpdateDownwardPass))(eng::Pointer(root), 0.0f, 0);
	Scene scene;
	const Handle parent = scene.Parent(root);
	if (!parent) {
		if (g_compare) ++g_noParent;
		return;
	}
	if (g_compare && GetCurrentThreadId() != g_startThread) ++g_otherThread;
	// A nested update or a second thread takes the normal chain without
	// waiting for the current walk to give up the scratch space.
	if (g_busy.test_and_set(std::memory_order_acquire)) {
		if (g_compare) ++g_busyCalls;
		scene.OriginalUpward(parent);
		return;
	}
	UInt16 control = 0;
	__asm fnstcw control
	const auto counts = g_memo.Walk(scene, parent, control, g_compare);
	g_busy.clear(std::memory_order_release);
	if (g_compare && !(counts.hits + counts.original)) ++g_otherPath;
	g_hits.fetch_add(counts.hits, std::memory_order_relaxed);
	g_original.fetch_add(counts.original, std::memory_order_relaxed);
	if (counts.mismatches) g_diff.fetch_add(counts.mismatches, std::memory_order_relaxed);
}

bool Compatible() {
	constexpr UInt8 args[] = {0xd9,0xee,0x6a,0,0x51,0xd9,0x1c,0x24};
	constexpr UInt8 update[] = {0xd9,0x44,0x24,0x04,0x56,0x8b,0xf1};
	constexpr UInt8 up[] = {0x8b,0x01,0x8b,0x50,0x78,0x56,0x8b,0x71,0x1c,0xff,0xd2};
	constexpr UInt8 bound[] = {0xd9,0xee,0x56,0x57,0x8b,0xf1,0x33,0xff,0xd9,0x56,0x2c};
	constexpr UInt8 merge[] = {0x83,0xec,0x20,0x56,0x8b,0xf1};
	return Verify(kSite, kCall, sizeof(kCall)) && Verify(kSite - sizeof(args), args, sizeof(args)) &&
	       Verify(eng::kNiAVObjectUpdateAddress, update, sizeof(update)) && Verify(kUp, up, sizeof(up)) &&
	       Verify(su::kNiNodeUpdateWorldBound, bound, sizeof(bound)) && Verify(eng::kBoundMergeAddress, merge, sizeof(merge));
}
}  // namespace

void InstallAttachBoundReuse(const char* iniPath, LogFn log) {
	if (!iniPath || g_log) return;
	const auto mode = GetPrivateProfileIntA("Route", "AttachBoundReuse", 0, iniPath);
	if (!mode) return;
	if (mode > 2 || GetPrivateProfileIntA("Route", "AttachBoundBatch", 0, iniPath) == 2 || !Compatible()) {
		log("AttachBoundReuse: off, unsupported mode, batching or changed scene code");
		return;
	}
	g_compare = mode == 1;
	g_startThread = GetCurrentThreadId();
	UInt8 bytes[sizeof(kCall)];
	CodeWriter code(bytes, sizeof(bytes), kSite);
	code.CallRelative(reinterpret_cast<UInt32>(&Update));
	if (code.Overflowed() || code.Size() != sizeof(bytes) || !SafeWrite(kSite, bytes, sizeof(bytes))) {
		log("AttachBoundReuse: off, could not redirect UpdateReference3D");
		return;
	}
	g_log = log;
	log("AttachBoundReuse: %s", g_compare ? "compare" : "reuse");
}

void LogAttachBoundReuseSummary() {
	if (g_log && g_compare)
		g_log("AttachBoundReuse checks: off startup thread %u, busy %u, no parent %u, other path %u",
		      g_otherThread.load(), g_busyCalls.load(), g_noParent.load(), g_otherPath.load());
	if (g_log)
		g_log("AttachBoundReuse: %s %u, original %u, mismatches %u", g_compare ? "compared" : "served",
		      g_hits.load(), g_original.load(), g_diff.load());
}
}  // namespace obng::plugin
