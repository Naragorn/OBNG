#include "GrassSweep.h"

#include <windows.h>
#include <atomic>
#include <cstddef>

#include "CodeWriter.h"
#include "Memory.h"
#include "engine/render/GrassSweepLogic.h"

namespace obng::plugin {
namespace {
namespace sweep = engine::render::grass_sweep;
using sweep::Answer;

// Steam 1.2.0416 disassembly checked against TESTerrainLODManager.cpp,
// TallGrassShaderProperty.cpp and the two ends of the calls in AddGrass.
// Neither shared NiTList code nor any entry point is detoured.
constexpr UInt32 kRead = 0x004EB8A6, kContains = 0x007C2EC0;
constexpr UInt32 kWrite = 0x007C5180, kAppend = 0x005B1E20;
constexpr UInt32 kMap = 0x00B2CBC4, kGetAt = 0x0055E000;  // 0x007C2ECA and 0x007C5144
constexpr UInt8 kReadCall[] = {0xe8,0x15,0x76,0x2d,0x00};
constexpr UInt8 kWriteCall[] = {0xe8,0x9b,0xcc,0xde,0xff};

using ContainsFn = bool(__cdecl*)(UInt32, UInt32);
using AppendFn = UInt32(__thiscall*)(UInt32, const UInt32*);
using GetFn = bool(__thiscall*)(UInt32, UInt32, UInt32*);

struct List { UInt32 vtable, head, tail, count; };
struct Link { UInt32 next, prev, seed; };
struct Cached { UInt8 prefix[0x34]; List chunks; };
static_assert(sizeof(List) == 16 && offsetof(List, count) == 12);
static_assert(sizeof(Link) == 12 && offsetof(Link, seed) == 8);
static_assert(offsetof(Cached, chunks) == 0x34 && sizeof(Cached) == 0x44);

sweep::Index g_index{};
LogFn g_log = nullptr;
bool g_compare = false;
std::atomic_flag g_busy{};
std::atomic<bool> g_interrupted{};
thread_local bool g_owner = false;
struct Counts { UInt32 served, original, differences; };
Counts g_counts{};
std::atomic<UInt64> g_served{}, g_original{}, g_walked{}, g_differences{};

sweep::Item Read(UInt32 handle) {
	const auto& link = *reinterpret_cast<const Link*>(handle);
	return {link.next, link.seed};
}

Answer Lookup(UInt32 kind, UInt32 seed) {
	UInt32 found = 0;
	if (!reinterpret_cast<GetFn>(kGetAt)(kMap, kind, &found)) return Answer::No;
	if (!found) return Answer::Original;
	const auto& list = reinterpret_cast<const Cached*>(found)->chunks;
	if (!list.head) return Answer::No;
	return g_index.Find({found + offsetof(Cached, chunks), list.head, list.tail, list.count}, seed, Read);
}

bool __cdecl Contains(UInt32 kind, UInt32 seed) {
	const auto original = reinterpret_cast<ContainsFn>(kContains);
	if (!g_owner || g_interrupted.load(std::memory_order_relaxed)) return original(kind, seed);
	const Answer answer = Lookup(kind, seed);
	if (answer == Answer::Original) {
		++g_counts.original;
		return original(kind, seed);
	}
	++g_counts.served;
	const bool present = answer == Answer::Yes;
	if (!g_compare) return present;
	const bool actual = original(kind, seed);
	if (actual != present) ++g_counts.differences;
	return actual;
}

UInt32 __fastcall Append(UInt32 list, UInt32, const UInt32* seed) {
	if (g_owner) g_index.Invalidate(list);
	else g_interrupted.store(true, std::memory_order_relaxed);
	return reinterpret_cast<AppendFn>(kAppend)(list, seed);
}

bool Compatible() {
	constexpr UInt8 readArgs[] = {0x8b,0x4c,0x24,0x10,0x8b,0x50,0x04,0x51,0x52};
	constexpr UInt8 writeArgs[] = {0x8d,0x4c,0x24,0x2c,0x51,0x8d,0x4e,0x34};
	constexpr UInt8 contains[] = {
		0x51,0x8b,0x4c,0x24,0x08,0x8d,0x04,0x24,0x50,0x51,0xb9,0xc4,0xcb,0xb2,0x00,
		0xc7,0x44,0x24,0x08,0x00,0x00,0x00,0x00,0xe8,0x24,0xb1,0xd9,0xff,0x84,0xc0,0x74,0x1e,
		0x8b,0x14,0x24,0x8b,0x42,0x38,0x85,0xc0,0x74,0x14,0x8b,0x54,0x24,0x0c,0x8b,0xff,
		0x39,0x50,0x08,0x8d,0x48,0x08,0x8b,0x00,0x74,0x08,0x85,0xc0,0x75,0xf2,
		0x32,0xc0,0x59,0xc3,0xb0,0x01,0x59,0xc3
	};
	constexpr UInt8 append[] = {0x56,0x8b,0xf1,0x8b,0x06,0x8b,0x50,0x04,0xff,0xd2};
	constexpr UInt8 get[] = {0x53,0x8b,0x5c,0x24,0x08,0x56,0x8b,0xf1};
	return Verify(kRead - sizeof(readArgs), readArgs, sizeof(readArgs)) && Verify(kRead, kReadCall, sizeof(kReadCall)) &&
	       Verify(kWrite - sizeof(writeArgs), writeArgs, sizeof(writeArgs)) && Verify(kWrite, kWriteCall, sizeof(kWriteCall)) &&
	       Verify(kContains, contains, sizeof(contains)) && Verify(kGetAt, get, sizeof(get)) &&
	       Verify(kAppend, append, sizeof(append));
}

bool Redirect(UInt32 site, UInt32 target) {
	UInt8 bytes[5];
	CodeWriter code(bytes, sizeof(bytes), site);
	code.CallRelative(target);
	return !code.Overflowed() && code.Size() == sizeof(bytes) && SafeWrite(site, bytes, sizeof(bytes));
}
}  // namespace

bool BeginGrassSweep() {
	if (g_busy.test_and_set(std::memory_order_acquire)) {
		g_interrupted.store(true, std::memory_order_relaxed);
		return false;
	}
	g_interrupted.store(false, std::memory_order_relaxed);
	g_index.Begin();
	g_counts = {};
	g_owner = true;
	return true;
}

void EndGrassSweep() {
	g_owner = false;
	g_served.fetch_add(g_counts.served, std::memory_order_relaxed);
	g_original.fetch_add(g_counts.original, std::memory_order_relaxed);
	g_walked.fetch_add(g_index.Walked(), std::memory_order_relaxed);
	if (g_counts.differences) g_differences.fetch_add(g_counts.differences, std::memory_order_relaxed);
	g_busy.clear(std::memory_order_release);
}

bool InstallGrassSweep(const char* iniPath, LogFn log, UInt32 mode) {
	if ((mode != 1 && mode != 2) || GetPrivateProfileIntA("Route", "GrassChunkIndex", 0, iniPath) || !Compatible()) {
		log("GrassSweep: off, unsupported mode, GrassChunkIndex or changed list operations");
		return false;
	}
	g_compare = mode == 1;
	if (!Redirect(kWrite, reinterpret_cast<UInt32>(&Append))) {
		log("GrassSweep: off, could not observe list insertion");
		return false;
	}
	if (!Redirect(kRead, reinterpret_cast<UInt32>(&Contains))) {
		if (!SafeWrite(kWrite, kWriteCall, sizeof(kWriteCall))) log("GrassSweep: insertion observer remains pass-through");
		log("GrassSweep: off, could not redirect list query");
		return false;
	}
	g_log = log;
	log("GrassSweep: %s, scratch %u bytes", g_compare ? "compare" : "serve", UInt32(sizeof(g_index)));
	return true;
}

void LogGrassSweepSummary() {
	if (g_log) g_log("GrassSweep: %s %llu, original %llu, nodes read %llu, mismatches %llu",
	                 g_compare ? "compared" : "served", g_served.load(), g_original.load(),
	                 g_walked.load(), g_differences.load());
}
}  // namespace obng::plugin
