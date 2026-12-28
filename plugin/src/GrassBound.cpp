#include "GrassBound.h"

#include <windows.h>
#include <xmmintrin.h>
#include <atomic>
#include <cstring>

#include "CodeWriter.h"
#include "Memory.h"
#include "engine/scene/BoundPrefixLogic.h"
#include "engine/scene/SceneUpdate.h"

namespace obng::plugin {
namespace {
namespace bp = engine::scene::bound_prefix;
namespace su = engine::scene::scene_update;
namespace eng = su::engine;
using su::Bound;
using su::Handle;

// AddGrass 0x007C4F50, Steam 1.2.0416 and SkyShaderProperty.cpp.
// Only this virtual call is intercepted. No NiNode vtable change.
constexpr UInt32 kSite = 0x007C5130;
constexpr UInt32 kTolerance = 0x00B27520;  // 0x0072A764 and NiBound.h
constexpr UInt8 kCall[] = {0x8b, 0x11, 0x8b, 0x42, 0x78, 0xff, 0xd0};
static_assert(eng::kSlotUpdateWorldBound == 0x78 && eng::kChildSlotsOffset == 0xb6);
static_assert(eng::kChildrenOffset == 0xb0 && eng::kWorldBoundOffset == 0x20);

bp::Memo g_memo{};
std::atomic_flag g_busy{};
LogFn g_log = nullptr;
bool g_compare = false;
std::atomic<UInt32> g_done{}, g_original{}, g_diff{};
std::atomic<UInt64> g_originalTime{}, g_foldTime{}, g_slots{}, g_merges{};
double g_ms{};

template<bool Compare>
struct Children {
	Handle node, slots;
	unsigned merges{};

	bp::Slot Next(unsigned i, const Bound* expected, Bound& b) const {
		const Handle child = eng::Dword(slots, 4 * i);
		if (child == node) return bp::Slot::Refuse;
		static constexpr Bound empty{};
		const void* source = child ? eng::Pointer(child + eng::kWorldBoundOffset) : &empty;
		// Compare in place. Copying all 16 bytes via a temporary split
		// the load into three stores and a dependent reload on x86.
		if (expected && !std::memcmp(source, expected, sizeof(b))) return bp::Slot::Equal;
		std::memcpy(&b, source, sizeof(b));
		return bp::Slot::Loaded;
	}

	void Merge(Bound& b, const Bound& child) {
		if constexpr (Compare) ++merges;
		reinterpret_cast<eng::BoundMergeFn>(eng::kBoundMergeAddress)(&b, &child);
	}
};

UInt64 Now() {
	LARGE_INTEGER qpc{};
	QueryPerformanceCounter(&qpc);
	return qpc.QuadPart;
}

template<bool Compare>
bool Fold(Handle node, eng::NoArgFn original) {
	const UInt64 before = Compare ? Now() : 0;
	Children<Compare> list{node, eng::Dword(node, eng::kChildrenOffset)};
	const auto n = eng::Word(node, eng::kChildSlotsOffset);
	if (!list.slots || n < 8) return false;
	UInt16 cw = 0;
	__asm fnstcw cw
	if ((cw & 0x3f) != 0x3f) return false;
	const bp::Key key{cw | ((_mm_getcsr() & 0xffc0u) << 16), eng::Dword(kTolerance, 0)};
	Bound result;
	if (!g_memo.Fold(list, n, key, result)) return false;
	if constexpr (Compare) {
		const auto middle = Now();
		original(eng::Pointer(node));
		const auto end = Now();
		if (!bp::Same(result, eng::BoundAt(node, eng::kWorldBoundOffset))) ++g_diff;
		g_originalTime.fetch_add(end - middle, std::memory_order_relaxed);
		g_foldTime.fetch_add(middle - before, std::memory_order_relaxed);
		g_slots.fetch_add(n, std::memory_order_relaxed);
		g_merges.fetch_add(list.merges, std::memory_order_relaxed);
	} else {
		eng::Port{}.WriteBound(node, result);
	}
	g_done.fetch_add(1, std::memory_order_relaxed);
	return true;
}

void __fastcall Update(Handle node, UInt32) {
	const auto fn = eng::Slot(node, eng::kSlotUpdateWorldBound);
	const auto original = reinterpret_cast<eng::NoArgFn>(fn);
	if (fn == su::kNiNodeUpdateWorldBound && !g_busy.test_and_set(std::memory_order_acquire)) {
		const bool done = g_compare ? Fold<true>(node, original) : Fold<false>(node, original);
		g_busy.clear(std::memory_order_release);
		if (done) return;
	}
	g_original.fetch_add(1, std::memory_order_relaxed);
	original(eng::Pointer(node));
}

bool Compatible() {
	constexpr UInt8 arg[] = {0x8b, 0x4c, 0x24, 0x38};
	constexpr UInt8 entry[] = {0xd9,0xee,0x56,0x57,0x8b,0xf1,0x33,0xff,0xd9,0x56,0x2c};
	constexpr UInt8 mergeCall[] = {0xe8,0xf1,0x02,0x02,0x00};
	constexpr UInt8 merge[] = {0x83,0xec,0x20,0x56,0x8b,0xf1};
	constexpr UInt8 tolerance[] = {0xd9,0x05,0x20,0x75,0xb2,0x00};
	return Verify(kSite, kCall, sizeof(kCall)) && Verify(kSite - sizeof(arg), arg, sizeof(arg)) &&
	       Verify(su::kNiNodeUpdateWorldBound, entry, sizeof(entry)) && Verify(0x0070A3BA, mergeCall, sizeof(mergeCall)) &&
	       Verify(eng::kBoundMergeAddress, merge, sizeof(merge)) && Verify(0x0072A764, tolerance, sizeof(tolerance));
}
}  // namespace

void InstallGrassBound(const char* iniPath, LogFn log) {
	if (!iniPath || g_log) return;
	const auto mode = GetPrivateProfileIntA("Route", "GrassBound", 0, iniPath);
	if (!mode) return;
	LARGE_INTEGER hz{};
	if (mode > 2 || !Compatible() || (mode == 1 && (!QueryPerformanceFrequency(&hz) || !hz.QuadPart))) {
		log("GrassBound: off, unsupported mode, clock or changed engine code");
		return;
	}
	g_compare = mode == 1;
	if (g_compare) g_ms = 1000.0 / double(hz.QuadPart);
	UInt8 bytes[sizeof(kCall)];
	CodeWriter patch(bytes, sizeof(bytes), kSite);
	patch.CallRelative(reinterpret_cast<UInt32>(&Update));
	patch.Byte(0x90);
	patch.Byte(0x90);
	if (patch.Overflowed() || patch.Size() != sizeof(bytes) || !SafeWrite(kSite, bytes, sizeof(bytes))) {
		log("GrassBound: off, could not redirect the AddGrass virtual call");
		return;
	}
	g_log = log;
	log("GrassBound: %s, scratch %u bytes", g_compare ? "compare" : "reuse", UInt32(sizeof(g_memo)));
}

void LogGrassBoundSummary() {
	if (!g_log) return;
	if (g_compare) {
		g_log("GrassBound: compared %u, original %u, mismatches %u, slots %llu, merges %llu, original %.3f ms, fold %.3f ms",
		      g_done.load(), g_original.load(), g_diff.load(), g_slots.load(), g_merges.load(),
		      double(g_originalTime.load()) * g_ms, double(g_foldTime.load()) * g_ms);
	} else {
		g_log("GrassBound: served %u, original %u", g_done.load(), g_original.load());
	}
}
}  // namespace obng::plugin
