#include "SaveRefIdIndex.h"

#include <windows.h>

#include <cstring>

#include "SaveRefIdIndexLogic.h"
#include "Types.h"

namespace obng::plugin {

namespace {

namespace sri = obng::plugin::save_ref_id_index;

// Read 2026-12-07 (Oblivion.exe.Backup, md5 cdd2f0c5...), tes4decomp TESShared/TESSaveLoadGame.cpp:3646 and TESSaveLoadGame.h:1726.
// 0x0045E0D0: __thiscall(this, id), RET 4: push ebx; mov ebx,[esp+8]; push esi; mov esi,ecx; mov ecx,[0x00B33A98]; push ebx;
// call 0x00446B80 (id >= 0xFF000000); then the walk over the array at this+0x74 - base at +4, capacity at +8, size at +0xC,
// count of nonzero entries at +0x10, grow step at +0x14 - and the inlined Add that ends at 0x0045E177.
constexpr UInt32 kAddNumericId = 0x0045E0D0;
constexpr UInt8 kAddNumericIdBytes[] = {0x53, 0x8B, 0x5C, 0x24, 0x08};  // push ebx; mov ebx,[esp+8]
// Behind them, for an entry another plugin holds (OblivionESL's ESLHooks::SaveFormID_Hook turns an ESL form id into
// its saved form and calls on; its trampoline comes back to 0x0045E0D5, the constant in its DLL, read 2026-12-08):
// push esi; mov esi,ecx; mov ecx,[0x00B33A98] - ecx is still `this` there - and what takes the entry back: pop ebx.
constexpr UInt8 kAddNumericIdNext[] = {0x56, 0x8B, 0xF1, 0x8B, 0x0D, 0x98, 0x3A, 0xB3, 0x00};
constexpr UInt8 kAddNumericIdUndo[] = {0x5B};
constexpr BehindEntry kAddNumericIdBehind = {kAddNumericIdNext, sizeof(kAddNumericIdNext), kAddNumericIdUndo, sizeof(kAddNumericIdUndo)};
// 0x00462080: __thiscall(this), plain RET: push -1; push 0x009C2A91 (the SEH handler).
constexpr UInt32 kCleanupMaps = 0x00462080;
constexpr UInt8 kCleanupMapsBytes[] = {0x6A, 0xFF, 0x68, 0x91, 0x2A, 0x9C, 0x00};
// 0x0045E3D0: __thiscall(this, file), RET 4: sub esp,118h; mov eax,[0x00B30AAC].
constexpr UInt32 kLoadArrays = 0x0045E3D0;
constexpr UInt8 kLoadArraysBytes[] = {0x81, 0xEC, 0x18, 0x01, 0x00, 0x00};
constexpr UInt32 kArrayGrow = 0x00452910;  // __thiscall(array, newCapacity), RET 4 (the call at 0x0045E11E)
constexpr UInt32 kArrayOf = 0x74;
constexpr UInt32 kBase = 0x04;
constexpr UInt32 kCapacity = 0x08;
constexpr UInt32 kSize = 0x0C;
constexpr UInt32 kCount = 0x10;
constexpr UInt32 kGrowBy = 0x14;

using AddFn = UInt32(__fastcall*)(void* self, void* edx, UInt32 id);
using VoidFn = void(__fastcall*)(void* self, void* edx);
using FileFn = void(__fastcall*)(void* self, void* edx, void* file);
using GrowFn = void(__fastcall*)(void* array, void* edx, UInt32 capacity);

AddFn g_add = nullptr;
VoidFn g_cleanup = nullptr;
FileFn g_load = nullptr;
sri::Mode g_mode = sri::Mode::kOff;
sri::Index g_index;
sri::Counts g_last;
LogFn g_log = nullptr;
bool g_installed = false;
double g_ticksPerMs = 0.0;
unsigned g_mismatchLines = 0;

UInt64 Now() {
	LARGE_INTEGER t;
	QueryPerformanceCounter(&t);
	return static_cast<UInt64>(t.QuadPart);
}

template <class T>
T& At(UInt8* base, UInt32 offset) {
	return *reinterpret_cast<T*>(base + offset);
}

void Timed(UInt64 from) {
	const UInt64 took = Now() - from;
	sri::Counts& c = g_index.Mutable();
	c.ticks += took;
	c.longest = took > c.longest ? took : c.longest;
}

// What the game's walk reads, for the observe mode (derived from its answer).
void NoteWalk(UInt32 answer, UInt32 sizeBefore) {
	sri::Counts& c = g_index.Mutable();
	++c.calls;
	if (answer < sizeBefore) {
		++c.hits;
		c.walked += static_cast<UInt64>(answer) + 1;
	} else {
		++c.misses;
		c.walked += sizeBefore;
	}
}

// The game's inlined Add (0x0045E10E - 0x0045E177) for a miss: the plan's steps in the game's order.
UInt32 Append(UInt8* array, UInt32 id) {
	const sri::AppendPlan plan = sri::PlanAppend(At<UInt32>(array, kCapacity), At<UInt32>(array, kSize), At<UInt32>(array, kGrowBy), id);
	if (plan.grow) {
		reinterpret_cast<GrowFn>(kArrayGrow)(array, nullptr, plan.growTo);
	}
	At<UInt32>(array, kSize) = plan.newSize;
	if (plan.counted) {
		At<UInt32>(array, kCount) += 1;
	}
	At<UInt32*>(array, kBase)[plan.slot] = id;
	return plan.slot;
}

void LogDisagreement(UInt32 id, UInt32 predicted, UInt32 game) {
	if (g_mismatchLines < 20) {
		++g_mismatchLines;
		g_log("Route: save ref id index - id %08X: the index said slot %u, the game's walk %u", id, predicted, game);
	}
}

UInt32 __fastcall AddReplacement(void* self, void* edx, UInt32 id) {
	sri::Counts& c = g_index.Mutable();
	UInt8* const array = At<UInt8*>(static_cast<UInt8*>(self), kArrayOf);
	if (g_mode == sri::Mode::kOn && sri::IsCreated(id)) {
		++c.created;
		return id;  // the game's own first check, as it answers
	}
	const UInt64 from = Now();
	if (sri::IsCreated(id)) {
		++c.created;
		const UInt32 result = g_add(self, edx, id);
		Timed(from);
		return result;
	}
	const UInt32 size = array != nullptr ? At<UInt32>(array, kSize) : 0;
	if (g_mode == sri::Mode::kObserve || array == nullptr) {
		const UInt32 result = g_add(self, edx, id);
		NoteWalk(result, size);
		Timed(from);
		return result;
	}
	const sri::View view{static_cast<UInt32>(reinterpret_cast<std::uintptr_t>(array)), At<const UInt32*>(array, kBase), size};
	const sri::Answer answer = g_index.Find(view, id);
	if (answer.status == sri::Status::kRefused) {
		const UInt32 result = g_add(self, edx, id);
		Timed(from);
		return result;
	}
	if (g_mode == sri::Mode::kCheck) {
		const UInt32 result = g_add(self, edx, id);
		sri::NoteCheck(c, answer.slot, result);
		if (result != answer.slot) {
			LogDisagreement(id, answer.slot, result);
		}
		Timed(from);
		return result;
	}
	// A miss for the id 0 takes the game's own function: its append of 0 lowers the +0x10 count when the slot held an
	// entry (0x0045E177 - 0x0045E18B), which Append does not repeat. The game keeps 0 at slot 0, so this is rare.
	const UInt32 result = answer.status == sri::Status::kHit ? answer.slot : id == 0 ? g_add(self, edx, id) : Append(array, id);
	Timed(from);
	return result;
}

// The two writers of the array other than the append: the index is told before and after, so nothing between them looks at it.
void __fastcall CleanupReplacement(void* self, void* edx) {
	g_index.Invalidate();
	g_cleanup(self, edx);
	g_index.Invalidate();
}

void __fastcall LoadReplacement(void* self, void* edx, void* file) {
	g_index.Invalidate();
	g_load(self, edx, file);
	g_index.Invalidate();
}

}  // namespace

void InstallSaveRefIdIndex(const char* iniPath, LogFn log) {
	const sri::Mode mode = iniPath != nullptr ? sri::ModeFromIni(static_cast<int>(GetPrivateProfileIntA("Route", "SaveRefIdIndex", 0, iniPath))) : sri::Mode::kOff;
	if (g_installed || mode == sri::Mode::kOff) {
		return;
	}
	LARGE_INTEGER frequency;
	QueryPerformanceFrequency(&frequency);
	g_ticksPerMs = static_cast<double>(frequency.QuadPart) / 1000.0;
	g_mode = mode;
	g_log = log;
	const bool needsHooks = mode == sri::Mode::kOn || mode == sri::Mode::kCheck;
	// The index follows the array only if both writers are seen: install them first, the walk's entry last.
	if (needsHooks &&
	    (!InstallEntryDetour("TESSaveLoadGame::CleanupMaps 0x00462080", kCleanupMaps, kCleanupMapsBytes, sizeof(kCleanupMapsBytes),
	                         reinterpret_cast<const void*>(&CleanupReplacement), reinterpret_cast<void**>(&g_cleanup), log, DetourRole::Route) ||
	     !InstallEntryDetour("TESSaveLoadGame::LoadNumericIDArrays 0x0045E3D0", kLoadArrays, kLoadArraysBytes, sizeof(kLoadArraysBytes),
	                         reinterpret_cast<const void*>(&LoadReplacement), reinterpret_cast<void**>(&g_load), log, DetourRole::Route))) {
		log("Route: save ref id index - a writer of the array could not be watched; not routed");
		return;
	}
	g_installed = InstallEntryDetourBehind("TESSaveLoadGame::AddNumericIDToArray 0x0045E0D0", kAddNumericId, kAddNumericIdBytes, sizeof(kAddNumericIdBytes),
	                                       kAddNumericIdBehind, reinterpret_cast<const void*>(&AddReplacement), reinterpret_cast<void**>(&g_add), log,
	                                       DetourRole::Route);
	if (g_installed) {
		log("Route: save ref id index (%s) - the form id array's search at 0x0045E0D0%s", sri::ModeName(mode),
		    mode == sri::Mode::kOn ? " answered by an index" : mode == sri::Mode::kCheck ? " answered by an index and compared with the game's walk" : ", the game's walk timed");
	}
}

void LogSaveRefIdIndexSummary() {
	if (!g_installed || g_log == nullptr) {
		return;
	}
	const sri::Counts now = g_index.Counts();
	if (now.calls == g_last.calls && now.created == g_last.created) {
		return;  // no save in this window
	}
	char line[700];
	sri::FormatSummary(now, g_last, g_mode, g_ticksPerMs, line, sizeof(line));
	g_last = now;
	g_log("%s", line);
}

}  // namespace obng::plugin
