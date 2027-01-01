#include "LightListIndex.h"

#include <windows.h>

#include <atomic>
#include <cstdint>
#include <cstring>

#include "Memory.h"
#include "engine/render/LightGeometryIndexLogic.h"

namespace obng::plugin {

namespace {

namespace li = obng::engine::render::light_geometry_index;

// Read 2026-12-18 in Oblivion.exe 1.2.416 (objdump) and tes4decomp (ShadowSceneLight.cpp:1200, 757, 176, 151, 1023):
// lea ecx,[edi+0xE4]; call 0x007D5F80 - RemoveTriGeom's remove from lGeomList; the callee is
// __thiscall(list, NiPointer* out, const NiPointer* key) -> out, RET 8 (0x007D605C). It is one body for three list
// types (the linker folded them), so the patch is this one call, not its entry.
constexpr UInt32 kRemoveSite = 0x007D69D8;
constexpr UInt8 kRemoveSiteBytes[] = {0xE8, 0xA3, 0xF5, 0xFF, 0xFF};
constexpr UInt32 kRemove = 0x007D5F80;
// The two AddHead calls on lGeomList: AddTriGeom's (lea ecx,[ebp+0xE4] before it) and InsertUnusedFence's
// (lea ecx,[edi+0xE4]). NiTPointerList::AddHead 0x00749800, __thiscall(list, const NiPointer* element); the new
// node is the list's head after it (mov eax,[edi+0xE8] at 0x007D5F56 reads it so).
constexpr UInt32 kAddSite = 0x007D5935, kFenceSite = 0x007D5F51;
constexpr UInt8 kAddSiteBytes[] = {0xE8, 0xC6, 0x3E, 0xF7, 0xFF};
constexpr UInt8 kFenceSiteBytes[] = {0xE8, 0xAA, 0x38, 0xF7, 0xFF};
constexpr UInt32 kAddHead = 0x00749800;
// NiTPointerList::RemovePos, __thiscall(list, NiPointer* out, node** position) -> out, RET 8 (0x007C182E): unlinks
// the node, frees it and hands its element to *out with one reference; Remove's own call of it at 0x007D5FE4.
constexpr UInt32 kRemovePos = 0x007C17D0;
// ShadowSceneLight::RemoveAllTriShapes, __thiscall(light), the one place besides the remove that frees the list's
// nodes (lGeomList.RemoveAll; the destructor 0x007D54B0 calls it first). The entry: push ebx; mov ebx,ecx; push edi;
// mov edi,[ebx+0xE8].
constexpr UInt32 kRemoveAll = 0x007D21F0;
constexpr UInt8 kRemoveAllBytes[] = {0x53, 0x8B, 0xD9, 0x57, 0x8B, 0xBB, 0xE8, 0x00, 0x00, 0x00};
constexpr UInt32 kLightList = 0xE4;  // ShadowSceneLight::lGeomList
constexpr UInt32 kListHead = 0x04;   // mov eax,[ecx+4] at 0x007D5FAD
constexpr UInt32 kListCount = 0x0C;  // add dword ptr [esi+0xC],1 at 0x00749865 (AddHead), -1 at 0x007C189B (RemovePos)
// A node: the next at +0 (mov eax,[eax] at 0x007D5FC8), the element at +8 (cmp edi,[eax+8] at 0x007D5FC0).
constexpr UInt32 kNodeNext = 0x00, kNodeElement = 0x08;
constexpr UInt32 kReferences = 0x04;  // NiRefObject's count: add eax,4; InterlockedIncrement at 0x007D6002

using RemoveFn = UInt32*(__thiscall*)(void* list, UInt32* out, const UInt32* key);
using RemovePosFn = UInt32*(__thiscall*)(void* list, UInt32* out, UInt32* position);
using AddHeadFn = UInt32(__thiscall*)(void* list, const UInt32* element);
using RemoveAllFn = void(__thiscall*)(void* light);

LogFn g_log = nullptr;
li::Mode g_mode = li::Mode::Off;
void* g_removeAll = nullptr;
li::Index* g_index = nullptr;
// The game has no lock on these lists; this one keeps the index whole when a light is torn down on another thread.
std::atomic_flag g_busy = ATOMIC_FLAG_INIT;
std::atomic<unsigned long long> g_removes{0}, g_byIndex{0}, g_walks{0}, g_walked{0}, g_notHeld{0}, g_notHeldWalked{0}, g_disagreed{0}, g_added{0}, g_notKept{0},
    g_emptied{0};

UInt32 At(UInt32 address) {
	return *reinterpret_cast<const UInt32*>(static_cast<std::uintptr_t>(address));
}

UInt32 HandleOf(const void* pointer) {
	return static_cast<UInt32>(reinterpret_cast<std::uintptr_t>(pointer));
}

struct Nodes {
	UInt32 next(UInt32 node) const { return At(node + kNodeNext); }
	UInt32 element(UInt32 node) const { return At(node + kNodeElement); }
};

struct Hold {
	Hold() {
		while (g_busy.test_and_set(std::memory_order_acquire)) {
			YieldProcessor();
		}
	}
	~Hold() { g_busy.clear(std::memory_order_release); }
};

UInt32* __fastcall Remove(void* list, void* /*edx*/, UInt32* out, const UInt32* key) {
	const UInt32 handle = HandleOf(list);
	g_removes.fetch_add(1, std::memory_order_relaxed);
	{
		const Hold hold;
		const UInt32 head = At(handle + kListHead);
		li::Found found;
		if (g_mode == li::Mode::Route) {
			found = li::Locate(*g_index, handle, head, At(handle + kListCount), *key, Nodes{});
		} else {
			found = li::Walk(head, *key, Nodes{});
			const UInt32 kept = li::NodeOf(*g_index, handle, *key);
			const bool answers = kept != 0 || li::HoldsAll(*g_index, handle, At(handle + kListCount));
			found.byIndex = answers && kept == found.node;
			if (answers && kept != found.node) {
				g_disagreed.fetch_add(1, std::memory_order_relaxed);
			}
		}
		if (found.byIndex) {
			g_byIndex.fetch_add(1, std::memory_order_relaxed);
		} else {
			g_walks.fetch_add(1, std::memory_order_relaxed);
			g_walked.fetch_add(found.walked, std::memory_order_relaxed);
		}
		if (found.node != 0) {
			li::Removing(*g_index, handle, *key, found.node);
			UInt32 position = found.node;
			return reinterpret_cast<RemovePosFn>(static_cast<std::uintptr_t>(kRemovePos))(list, out, &position);
		}
		g_notHeld.fetch_add(1, std::memory_order_relaxed);
		if (!found.byIndex) {
			g_notHeldWalked.fetch_add(1, std::memory_order_relaxed);
		}
	}
	if (g_mode == li::Mode::Check) {
		return reinterpret_cast<RemoveFn>(static_cast<std::uintptr_t>(kRemove))(list, out, key);
	}
	// Not in the list: the key handed back with a reference, as the game's remove does it (0x007D5FF4 - 0x007D6006) -
	// without its walk, which would be the second one here.
	*out = *key;
	if (*key != 0) {
		InterlockedIncrement(reinterpret_cast<volatile LONG*>(static_cast<std::uintptr_t>(*key + kReferences)));
	}
	return out;
}

UInt32 __fastcall AddHead(void* list, void* /*edx*/, const UInt32* element) {
	const Hold hold;
	const UInt32 result = reinterpret_cast<AddHeadFn>(static_cast<std::uintptr_t>(kAddHead))(list, element);
	const UInt32 handle = HandleOf(list);
	g_added.fetch_add(1, std::memory_order_relaxed);
	if (!li::Added(*g_index, handle, *element, At(handle + kListHead))) {
		g_notKept.fetch_add(1, std::memory_order_relaxed);
	}
	return result;
}

void __fastcall RemoveAll(void* light, void* /*edx*/) {
	{
		const Hold hold;
		const UInt32 list = HandleOf(light) + kLightList;
		li::Emptying(*g_index, list, At(list + kListHead), Nodes{});
	}
	g_emptied.fetch_add(1, std::memory_order_relaxed);
	reinterpret_cast<RemoveAllFn>(g_removeAll)(light);
}

const char* ModeName() {
	return g_mode == li::Mode::Route ? "route" : "check";
}

bool Retarget(UInt32 site, const void* replacement) {
	UInt8 patch[5] = {0xE8};
	const UInt32 rel = HandleOf(replacement) - (site + 5);
	std::memcpy(patch + 1, &rel, 4);
	return SafeWrite(site, patch, sizeof(patch));
}

}  // namespace

void InstallLightListIndex(const char* iniPath, LogFn log) {
	static bool s_done = false;
	if (s_done || iniPath == nullptr) {
		return;
	}
	s_done = true;
	const li::Mode mode = li::ModeOf(static_cast<int>(GetPrivateProfileIntA("Route", "LightListIndex", li::Shipped(), iniPath)));
	if (mode == li::Mode::Off) {
		log("Route: light list index - off in OBNG.ini; a geometry is taken out of a light's list by a walk from the head, as the game does it");
		return;
	}
	if (!Verify(kRemoveSite, kRemoveSiteBytes, sizeof(kRemoveSiteBytes)) || !Verify(kAddSite, kAddSiteBytes, sizeof(kAddSiteBytes)) ||
	    !Verify(kFenceSite, kFenceSiteBytes, sizeof(kFenceSiteBytes))) {
		log("Route: light list index - a call at %08X, %08X or %08X is not the game's own; left as it is", kRemoveSite, kAddSite, kFenceSite);
		return;
	}
	g_index = new li::Index();
	// The emptying's detour first: without it an entry could outlive its node, so the calls stay the game's if it is refused.
	if (!InstallEntryDetour("ShadowSceneLight::RemoveAllTriShapes 0x007D21F0 (light list index)", kRemoveAll, kRemoveAllBytes,
	                        sizeof(kRemoveAllBytes), reinterpret_cast<const void*>(&RemoveAll), &g_removeAll, log, DetourRole::Route)) {
		return;
	}
	g_log = log;
	g_mode = mode;
	// The remove first: with it alone the index is empty and every remove walks, as the game does.
	if (!Retarget(kRemoveSite, reinterpret_cast<const void*>(&Remove))) {
		g_mode = li::Mode::Off;
		log("Route: light list index - the call at %08X could not be written; left as it is", kRemoveSite);
		return;
	}
	if (!Retarget(kAddSite, reinterpret_cast<const void*>(&AddHead)) || !Retarget(kFenceSite, reinterpret_cast<const void*>(&AddHead))) {
		log("Route: light list index - an AddHead call could not be written; its geometries are found by the walk");
	}
	log("Route: light list index (%s) at %08X - a geometry's node in a light's list is %s", ModeName(), kRemoveSite,
	    mode == li::Mode::Route ? "the one kept from its AddHead, and found by the walk only when the index does not name every node of the list"
	                            : "found by the walk, as the game does it, and the kept node compared with it");
}

void LogLightListIndexSummary() {
	if (g_mode == li::Mode::Off) {
		return;
	}
	g_log("Route: light list index (%s) - since the start %llu removes: %llu answered by the index, %llu by a walk over %llu nodes, %llu not in the "
	      "list, %llu of those after a walk; %llu of the index's answers were not the walk's; %llu adds, %llu of them not kept (index full); %llu lists emptied",
	      ModeName(), g_removes.load(std::memory_order_relaxed), g_byIndex.load(std::memory_order_relaxed), g_walks.load(std::memory_order_relaxed),
	      g_walked.load(std::memory_order_relaxed), g_notHeld.load(std::memory_order_relaxed), g_notHeldWalked.load(std::memory_order_relaxed), g_disagreed.load(std::memory_order_relaxed),
	      g_added.load(std::memory_order_relaxed), g_notKept.load(std::memory_order_relaxed), g_emptied.load(std::memory_order_relaxed));
}

}  // namespace obng::plugin
