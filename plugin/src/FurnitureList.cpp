#include "FurnitureList.h"

#include <windows.h>

#include <cfloat>
#include <cstdint>
#include <memory>

#include "EntryDetour.h"
#include "ReferenceTeardown.h"
#include "StepHooks.h"

namespace obng::plugin {

namespace {

namespace fl = obng::engine::world::furniture_list;

// Read 2027-01-02 in Oblivion.exe 1.2.416 (objdump), 0x004CBC20 - 0x004CBD28 and 0x006505D0 - 0x006506B4.
constexpr UInt32 kEnum = 0x004CBC20;  // __thiscall(cell, point 1, radius 1, point 2, radius 2, filter, data), al: go on; RET 18h
constexpr UInt8 kEnumBytes[] = {0x83, 0x7C, 0x24, 0x14, 0x00};  // cmp dword [esp+14h],0
constexpr UInt32 kFilter = 0x006505D0;       // MiddleHighProcess::EvaluateReferenceforSitSleep, cdecl(reference, actor), al: always 0
constexpr UInt32 kLengthCheck = 0x00480520;  // cdecl(a, b, radius): below 0 when nearer
constexpr UInt32 kCellLock = 0x00B35C80, kLockEnter = 0x00496EA0, kLockLeave = 0x00496F50;
constexpr UInt32 kCellList = 0x48;  // the first place: the item, then the next place at +4
constexpr UInt32 kRefBase = 0x1C, kRefParentCell = 0x40;
constexpr UInt32 kSlotBase = 0x170, kSlotLocation = 0x174, kFormType = 0x04;

using EnumFn = bool(__fastcall*)(UInt32 cell, void* edx, const float* point1, float radius1, const float* point2, float radius2, UInt32 filter, UInt32 data);
using LockFn = void(__thiscall*)(UInt32 lock, UInt32 cell);
using GetFn = UInt32(__thiscall*)(UInt32 self);
using LengthFn = SInt32(__cdecl*)(UInt32 a, const float* b, float radius);
using FilterFn = bool(__cdecl*)(UInt32 reference, UInt32 data);

struct Search {
	const float* point1;
	float radius1;
	const float* point2;
	float radius2;
	UInt32 data;
};

LogFn g_log = nullptr;
void* g_original = nullptr;
fl::Mode g_mode = fl::Mode::Off;
std::unique_ptr<fl::Lists> g_lists;
// The main thread's alone, as the counts.
DWORD g_thread = 0;
UInt32 g_frame = 0;
fl::Counts g_counts;
double g_ticksPerMs = 1.0;

UInt32 Dword(UInt32 address) { return *reinterpret_cast<const UInt32*>(static_cast<std::uintptr_t>(address)); }
template <typename Fn>
Fn At(UInt32 address) { return reinterpret_cast<Fn>(static_cast<std::uintptr_t>(address)); }
UInt32 CallSlot(UInt32 reference, UInt32 slot) { return At<GetFn>(Dword(Dword(reference) + slot))(reference); }

bool IsFurniture(UInt32 reference) {
	return Dword(reference + kRefBase) != 0 &&
	       *reinterpret_cast<const UInt8*>(static_cast<std::uintptr_t>(CallSlot(reference, kSlotBase) + kFormType)) == fl::kFurniture;
}

bool Within(UInt32 reference, const float* point, float radius) {
	return radius == FLT_MAX || At<LengthFn>(kLengthCheck)(CallSlot(reference, kSlotLocation), point, radius) < 0;
}

// The loop's body (0x004CBC60 - 0x004CBCF6) for a piece of furniture.
void Ask(UInt32 reference, const Search& s) {
	++g_counts.asked;
	const bool onePlace = s.radius1 == s.radius2 && s.point1[0] == s.point2[0] && s.point1[1] == s.point2[1] && s.point1[2] == s.point2[2];
	if (Within(reference, s.point1, s.radius1) && (onePlace || Within(reference, s.point2, s.radius2))) {
		At<FilterFn>(kFilter)(reference, s.data);
	}
}

void Walk(UInt32 cell, const Search& s) {
	for (UInt32 place = cell + kCellList; place != 0;) {
		const UInt32 reference = Dword(place);
		place = Dword(place + 4);
		if (reference != 0 && IsFurniture(reference)) {
			Ask(reference, s);
		}
	}
}

// Mode 2: the walk's furniture against the list's, in order.
void Compare(UInt32 cell, const fl::Lists::Cell& list) {
	UInt32 at = 0, standing = 0, met = 0;
	for (UInt32 i = 0; i < list.count; ++i) {
		const UInt32 reference = list.reference[i].load(std::memory_order_relaxed);
		standing += reference != 0 && Dword(reference + kRefParentCell) == list.parent[i] ? 1u : 0u;
	}
	for (UInt32 place = cell + kCellList; place != 0; place = Dword(place + 4)) {
		const UInt32 reference = Dword(place);
		if (reference == 0 || !IsFurniture(reference)) {
			continue;
		}
		++g_counts.checked;
		UInt32 i = at;
		while (i < list.count && list.reference[i].load(std::memory_order_relaxed) != reference) {
			++i;
		}
		if (i == list.count) {
			++g_counts.missed;
		} else {
			at = i + 1;
			++met;
		}
	}
	g_counts.extra += standing > met ? standing - met : 0u;
}

bool __fastcall Enum(UInt32 cell, void*, const float* point1, float radius1, const float* point2, float radius2, UInt32 filter, UInt32 data) {
	if (filter != kFilter || g_thread == 0 || GetCurrentThreadId() != g_thread) {
		return reinterpret_cast<EnumFn>(g_original)(cell, nullptr, point1, radius1, point2, radius2, filter, data);
	}
	LARGE_INTEGER t0, t1;
	QueryPerformanceCounter(&t0);
	const Search search{point1, radius1, point2, radius2, data};
	At<LockFn>(kLockEnter)(kCellLock, cell);
	const fl::Lists::Cell* list = g_lists->Find(cell, {Dword(cell + kCellList), Dword(cell + kCellList + 4)}, g_frame);
	if (list != nullptr) {
		++g_counts.listed;
		for (UInt32 i = 0; i < list->count; ++i) {
			const UInt32 reference = list->reference[i].load(std::memory_order_relaxed);
			if (reference != 0 && Dword(reference + kRefParentCell) == list->parent[i]) {
				Ask(reference, search);
			}
		}
		if (g_mode == fl::Mode::Check) {
			Compare(cell, *list);
		}
	} else {
		++g_counts.walked;
		Walk(cell, search);
	}
	At<LockFn>(kLockLeave)(kCellLock, cell);
	QueryPerformanceCounter(&t1);
	const double ms = static_cast<double>(t1.QuadPart - t0.QuadPart) / g_ticksPerMs;
	g_counts.ms += ms;
	g_counts.longestMs = ms > g_counts.longestMs ? ms : g_counts.longestMs;
	return true;  // the filter never ends the walk
}

void Gone(UInt32 reference) { g_lists->Forget(reference); }

void Step() {
	g_thread = GetCurrentThreadId();
	++g_frame;
}

}  // namespace

void FurnitureWalkBegins(UInt32 cell, fl::Head head) {
	if (g_mode != fl::Mode::Off) {
		g_lists->Begin(cell, head, g_frame);
	}
}

void FurnitureSeen(UInt32 reference, UInt32 parent) {
	if (g_mode != fl::Mode::Off) {
		g_lists->Note(reference, parent);
	}
}

void FurnitureWalkEnds(bool whole) {
	if (g_mode != fl::Mode::Off) {
		whole ? g_lists->End() : g_lists->Abort();
	}
}

void InstallFurnitureList(const char* iniPath, LogFn log) {
	const fl::Mode mode = fl::ModeOf(static_cast<int>(GetPrivateProfileIntA("Route", "FurnitureList", fl::Shipped(), iniPath)));
	if (g_lists != nullptr || mode == fl::Mode::Off) {
		return;
	}
	g_log = log;
	LARGE_INTEGER frequency;
	QueryPerformanceFrequency(&frequency);
	g_ticksPerMs = static_cast<double>(frequency.QuadPart) / 1000.0;
	g_lists = std::make_unique<fl::Lists>();
	// The end of every reference first: without it a list could name one that is gone.
	if (!AddReferenceTeardownHook(&Gone, "the furniture lists", log) || !AddStepHook(&Step, "the furniture lists' frame count", log)) {
		return;  // a hook that is there finds empty lists
	}
	if (!InstallEntryDetour("TESObjectCELL::EnumReferencesCloseToPoint 0x004CBC20 (furniture list)", kEnum, kEnumBytes, sizeof(kEnumBytes),
	                        reinterpret_cast<const void*>(&Enum), &g_original, log, DetourRole::Route)) {
		return;  // the teardown hook stays and finds empty lists
	}
	g_mode = mode;
	log("Route: furniture lists (%s) - a person's search for a bed or a chair asks the cells' furniture, not every reference",
	    mode == fl::Mode::Check ? "check" : "on");
}

void LogFurnitureListSummary() {
	const fl::Counts c = g_counts;
	if (g_mode == fl::Mode::Off || c.listed + c.walked == 0) {
		return;
	}
	g_log("Route: furniture lists (%s) - since the start the searches asked %llu cells from their list and walked %llu: %llu pieces of furniture, %.1f ms in "
	      "all, the longest cell %.2f ms; checked %llu, missed %llu, %llu too many",
	      g_mode == fl::Mode::Check ? "check" : "on", c.listed, c.walked, c.asked, c.ms, c.longestMs, c.checked, c.missed, c.extra);
}

}  // namespace obng::plugin
