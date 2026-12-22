#include "CollisionTree.h"

#include <windows.h>
#include <atomic>
#include <cstring>

#include "Memory.h"

namespace obng::plugin {
namespace {
// 1.2.0416, bhkMoppBvTreeShape::Init(cinfo). Read at 0x008C3A54: a null code at cinfo+8 is
// built from the collection at cinfo+4 by hkMoppUtility::buildCode 0x00914160. The loader
// 0x008C3640 always makes a code object, so one from a file is never null, only empty.
constexpr UInt32 kInit = 0x008C3A10, kInitSlot = 0x00A9908C;
constexpr UInt8 kStart[] = {0x55, 0x8b, 0xec, 0x83, 0xe4, 0xf0, 0x6a, 0xff};
constexpr UInt8 kTest[] = {0x83, 0x7f, 0x08, 0x00, 0x75, 0x35};
constexpr UInt32 kTestAt = 0x008C3A54;

struct Code {
	void(__thiscall* const* vtable)(Code*, UInt32);
	UInt16 size, references;
	UInt8 info[0x18];
	void* data;
	UInt32 count;
};
static_assert(offsetof(Code, references) == 6 && offsetof(Code, data) == 0x20 && offsetof(Code, count) == 0x24);
struct Info {
	void* vtable;
	void* collection;
	Code* code;
	float scale;
};
using Init = void(__thiscall*)(void*, Info*);

// The builder's table of 13 directions (0x00BA9810) is shared: hkMoppDefaultAssembler's constructor
// 0x009554E0 writes it anew for every tree and only then makes the entries unit length. Two
// loading threads may be here at once; models that bring a tree never are.
SRWLOCK g_building = SRWLOCK_INIT;
thread_local unsigned t_failed = 0;
bool g_pretend = false;  // [Probe] MeshCollisionFail: every tree counts as empty, to try the way back.
std::atomic<unsigned> g_built{}, g_failed{}, g_waited{};
std::atomic<long long> g_ticks{}, g_longest{};

// As the loader itself lets go of a code at 0x008C368A.
void Release(Code* code) {
	if (code->size && !--code->references) code->vtable[0](code, 1);
}

void __fastcall SetUp(void* shape, void*, Info* info) {
	const auto original = reinterpret_cast<Init>(kInit);
	if (!info || !info->code || info->code->count || !info->collection) return original(shape, info);
	Release(info->code);
	info->code = nullptr;
	if (!TryAcquireSRWLockExclusive(&g_building)) {
		++g_waited;
		AcquireSRWLockExclusive(&g_building);
	}
	LARGE_INTEGER from, to;
	QueryPerformanceCounter(&from);
	original(shape, info);
	QueryPerformanceCounter(&to);
	ReleaseSRWLockExclusive(&g_building);
	const auto took = to.QuadPart - from.QuadPart;
	g_ticks += took;
	for (auto seen = g_longest.load(); took > seen && !g_longest.compare_exchange_weak(seen, took);) {}
	if (info->code && info->code->count && !g_pretend) {
		++g_built;
		return;
	}
	++g_failed;
	++t_failed;
}
}  // namespace

unsigned CollisionTreesFailed() { return t_failed; }

bool InstallCollisionTree(LogFn log, bool pretend) {
	g_pretend = pretend;
	UInt8 slot[4];
	std::memcpy(slot, &kInit, sizeof(slot));
	const auto target = reinterpret_cast<UInt32>(&SetUp);
	if (Verify(kInit, kStart, sizeof(kStart)) && Verify(kTestAt, kTest, sizeof(kTest)) && Verify(kInitSlot, slot, sizeof(slot)) &&
	    SafeWrite(kInitSlot, &target, sizeof(target))) return true;
	log("MeshCollision: unknown code or another plugin's hook, no search trees");
	return false;
}

void LogCollisionTree(LogFn log) {
	LARGE_INTEGER rate;
	QueryPerformanceFrequency(&rate);
	const auto ms = [&](long long ticks) { return 1000.0 * static_cast<double>(ticks) / static_cast<double>(rate.QuadPart); };
	log("MeshCollision: %u search trees built, %u failed, %u waited for another; %.1f ms in all, longest %.2f ms", g_built.load(), g_failed.load(), g_waited.load(),
	    ms(g_ticks.load()), ms(g_longest.load()));
}
}  // namespace obng::plugin
