#include "TaskMapGuard.h"

#include <windows.h>

#include <atomic>
#include <cstdint>

#include "Memory.h"
#include "TaskMapGuardLogic.h"

namespace obng::plugin {

namespace {

namespace tmg = obng::plugin::task_map_guard;

// The interface of a thread (read 2026-12-07 in 0x00433180 .. 0x004334A4 and their 32-bit-key twins, the same offsets):
// +0 the map, +4 / +8 / +0xC the addresses of the thread's three hazard cells (ClearReferencedNodes zeroes them),
// +0x14 Current (a marked pointer). The map: +4 the cells, +0x14 the interface manager, whose first field is the max
// thread count (the scans 0x004328B0 / 0x0043A3F0 copy max * 3 cells from +4). A task's reference count is at +8
// (InterlockedIncrement(task + 8) in the NiPointer assignment 0x004348B0); its vtable's first slot deletes it.
constexpr UInt32 kIfaceMap = 0x00;
constexpr UInt32 kIfaceCells = 0x04;
constexpr UInt32 kIfaceCurrent = 0x14;
constexpr UInt32 kMapCells = 0x04;
constexpr UInt32 kMapManager = 0x14;
constexpr UInt32 kTaskRefs = 0x08;
constexpr UInt32 kAssign = 0x004348B0;  // NiPointer<BSTask>::operator=(const NiPointer&), __thiscall(field, source)

constexpr UInt8 kDeleteNodeEntry[] = {0x53, 0x8B, 0x5C, 0x24, 0x08};  // push ebx; mov ebx,[esp+8] (both families)

// One map family's sites, each with the game's bytes (read 2026-12-07 from Oblivion.exe 1.2.416; the inlined blocks
// from `mov edi,[esi+14h]` to the instruction before the block's end, the patch written 6 bytes in).
struct Family {
	const char* name;
	UInt32 dataOffset;
	UInt32 deleteNode;
	UInt32 eagerSite, eagerEnd;
	const UInt8* eagerBytes;
	UInt32 findBlock, findEnd;
	const UInt8* findBytes;
	UInt32 findValueBlock, findValueEnd;
	const UInt8* findValueBytes;
	UInt32 replaceSite;
	const UInt8* replaceBytes;
};

constexpr UInt8 kEager64[] = {0x8B, 0x1F, 0x85, 0xDB, 0x74, 0x22, 0x8D, 0x53, 0x08, 0x52, 0xFF, 0x15, 0x7C, 0x80, 0xA2, 0x00, 0x85, 0xC0, 0x75, 0x0E,
                              0x85, 0xDB, 0x74, 0x0A, 0x8B, 0x03, 0x8B, 0x10, 0x6A, 0x01, 0x8B, 0xCB, 0xFF, 0xD2, 0xC7, 0x07, 0x00, 0x00, 0x00, 0x00};
constexpr UInt8 kFind64[] = {0x8B, 0x7E, 0x14, 0x83, 0xE7, 0xFE, 0x8B, 0x6F, 0x08, 0x85, 0xED, 0x74, 0x24, 0x8D, 0x55, 0x08, 0x52, 0xFF, 0x15, 0x7C,
                             0x80, 0xA2, 0x00, 0x85, 0xC0, 0x75, 0x0F, 0x85, 0xED, 0x74, 0x0B, 0x8B, 0x45, 0x00, 0x8B, 0x10, 0x6A, 0x01, 0x8B, 0xCD,
                             0xFF, 0xD2, 0xC7, 0x47, 0x08, 0x00, 0x00, 0x00, 0x00, 0x8B, 0x46, 0x1C, 0x89, 0x47, 0x08, 0x83, 0x46, 0x20, 0x01, 0x8B,
                             0x46, 0x20, 0x8B, 0x0E, 0x89, 0x7E, 0x1C, 0x3B, 0x41, 0x10, 0x75, 0x07, 0x8B, 0xCE, 0xE8, 0xCC, 0xFC, 0xFF, 0xFF};
constexpr UInt8 kFindValue64[] = {0x8B, 0x7E, 0x14, 0x83, 0xE7, 0xFE, 0x8B, 0x6F, 0x08, 0x3B, 0xEB, 0x74, 0x20, 0x8D, 0x55, 0x08, 0x52, 0xFF, 0x15,
                                  0x7C, 0x80, 0xA2, 0x00, 0x85, 0xC0, 0x75, 0x0F, 0x3B, 0xEB, 0x74, 0x0B, 0x8B, 0x45, 0x00, 0x8B, 0x10, 0x6A, 0x01,
                                  0x8B, 0xCD, 0xFF, 0xD2, 0x89, 0x5F, 0x08, 0x8B, 0x46, 0x1C, 0x89, 0x47, 0x08, 0x83, 0x46, 0x20, 0x01, 0x8B, 0x46,
                                  0x20, 0x8B, 0x0E, 0x89, 0x7E, 0x1C, 0x3B, 0x41, 0x10, 0x75, 0x07, 0x8B, 0xCE, 0xE8, 0xDA, 0xFA, 0xFF, 0xFF};
constexpr UInt8 kReplace64[] = {0x8B, 0x4E, 0x14, 0x83, 0xE1, 0xFE, 0x83, 0xC1, 0x08, 0xE8, 0x7F, 0x15, 0x00, 0x00};

constexpr UInt8 kEager32[] = {0x8B, 0x1F, 0x85, 0xDB, 0x74, 0x22, 0x8D, 0x4B, 0x08, 0x51, 0xFF, 0x15, 0x7C, 0x80, 0xA2, 0x00, 0x85, 0xC0, 0x75, 0x0E,
                              0x85, 0xDB, 0x74, 0x0A, 0x8B, 0x13, 0x8B, 0x02, 0x6A, 0x01, 0x8B, 0xCB, 0xFF, 0xD0, 0xC7, 0x07, 0x00, 0x00, 0x00, 0x00};
constexpr UInt8 kFind32[] = {0x8B, 0x7E, 0x14, 0x83, 0xE7, 0xFE, 0x8B, 0x6F, 0x04, 0x85, 0xED, 0x74, 0x24, 0x8D, 0x55, 0x08, 0x52, 0xFF, 0x15, 0x7C,
                             0x80, 0xA2, 0x00, 0x85, 0xC0, 0x75, 0x0F, 0x85, 0xED, 0x74, 0x0B, 0x8B, 0x45, 0x00, 0x8B, 0x10, 0x6A, 0x01, 0x8B, 0xCD,
                             0xFF, 0xD2, 0xC7, 0x47, 0x04, 0x00, 0x00, 0x00, 0x00, 0x8B, 0x46, 0x1C, 0x89, 0x47, 0x04, 0x83, 0x46, 0x20, 0x01, 0x8B,
                             0x46, 0x20, 0x8B, 0x0E, 0x89, 0x7E, 0x1C, 0x3B, 0x41, 0x10, 0x75, 0x07, 0x8B, 0xCE, 0xE8, 0x09, 0xE2, 0xFF, 0xFF};
constexpr UInt8 kFindValue32[] = {0x8B, 0x7E, 0x14, 0x83, 0xE7, 0xFE, 0x8B, 0x6F, 0x04, 0x3B, 0xEB, 0x74, 0x20, 0x8D, 0x55, 0x08, 0x52, 0xFF, 0x15,
                                  0x7C, 0x80, 0xA2, 0x00, 0x85, 0xC0, 0x75, 0x0F, 0x3B, 0xEB, 0x74, 0x0B, 0x8B, 0x45, 0x00, 0x8B, 0x10, 0x6A, 0x01,
                                  0x8B, 0xCD, 0xFF, 0xD2, 0x89, 0x5F, 0x04, 0x8B, 0x46, 0x1C, 0x89, 0x47, 0x04, 0x83, 0x46, 0x20, 0x01, 0x8B, 0x46,
                                  0x20, 0x8B, 0x0E, 0x89, 0x7E, 0x1C, 0x3B, 0x41, 0x10, 0x75, 0x07, 0x8B, 0xCE, 0xE8, 0x2A, 0xE0, 0xFF, 0xFF};
constexpr UInt8 kReplace32[] = {0x8B, 0x4E, 0x14, 0x83, 0xE1, 0xFE, 0x83, 0xC1, 0x04, 0xE8, 0x81, 0x17, 0xDF, 0xFF};

// 64-bit keys: DeleteNode 0x00432A00; RemoveAt 0x00433380's release 0x004333FC - 0x00433423; Find 0x00432A60's inlined
// DeleteNode 0x00432B95 - 0x00432BE3; FindValue 0x00432C30's 0x00432D8B - 0x00432DD5; SetAt 0x004331F0's replace call
// 0x00433323. 32-bit keys: DeleteNode 0x0043AB20; RemoveAt 0x004BD780's release 0x004BD7F7 - 0x004BD81E; Find
// 0x0043C070's 0x0043C198 - 0x0043C1E6; FindValue 0x0043C220's 0x0043C37B - 0x0043C3C5; SetAt 0x00643000's 0x00643121.
// Every caller of the two scans (0x004328B0, 0x0043A3F0) and of the two DeleteNodes is one of these (a byte scan of
// the EXE's calls and the decompiles agree), so no retirement is left out.
constexpr Family kFamilies[2] = {
    {"the IO task queue", 8, 0x00432A00, 0x004333FC, 0x00433424, kEager64, 0x00432B95, 0x00432BE4, kFind64, 0x00432D8B, 0x00432DD6, kFindValue64,
     0x00433323, kReplace64},
    {"the 32-bit-key maps", 4, 0x0043AB20, 0x004BD7F7, 0x004BD81F, kEager32, 0x0043C198, 0x0043C1E7, kFind32, 0x0043C37B, 0x0043C3C6, kFindValue32,
     0x00643121, kReplace32},
};
static_assert(sizeof(kEager64) == 0x00433424 - 0x004333FC && sizeof(kEager32) == 0x004BD81F - 0x004BD7F7, "the release blocks");
static_assert(sizeof(kFind64) == 0x00432BE4 - 0x00432B95 && sizeof(kFind32) == 0x0043C1E7 - 0x0043C198, "Find's blocks");
static_assert(sizeof(kFindValue64) == 0x00432DD6 - 0x00432D8B && sizeof(kFindValue32) == 0x0043C3C6 - 0x0043C37B, "FindValue's blocks");
static_assert(sizeof(kReplace64) == tmg::kReplaceLength && sizeof(kReplace32) == tmg::kReplaceLength, "the replace calls");
constexpr UInt32 kRedirectAt = 6;  // into an inlined block: past `mov edi,[esi+14h]; and edi,-2`

using DeleteNodeFn = void(__thiscall*)(void* iface, UInt32 node);
using AssignFn = void(__thiscall*)(void* field, void* source);
using DeleteThisFn = void(__thiscall*)(void* object, int flags);

struct AtomicCounts {
	std::atomic<unsigned long long> removals{0}, removalsRead{0}, retirements{0}, retirementsRead{0}, replaces{0}, replacesRead{0}, parked{0},
	    released{0}, kept{0};
};

tmg::Mode g_mode = tmg::Mode::kOff;
LogFn g_log = nullptr;
bool g_installed[2] = {false, false};
void* g_deleteNode[2] = {nullptr, nullptr};
AtomicCounts g_counts[2];
tmg::Counts g_last[2];

template <class T>
T At(UInt32 address) {
	return *reinterpret_cast<T*>(static_cast<std::uintptr_t>(address));
}

// Whether another thread's hazard cell of the interface's map holds the node.
bool HeldByAnother(UInt32 iface, UInt32 node) {
	const UInt32 map = At<UInt32>(iface + kIfaceMap);
	const UInt32 cells = At<UInt32>(map + kMapCells);
	const UInt32 count = At<UInt32>(At<UInt32>(map + kMapManager)) * 3;
	std::uint32_t own[3];
	for (UInt32 i = 0; i < 3; ++i) {
		const UInt32 cell = At<UInt32>(iface + kIfaceCells + 4 * i);
		own[i] = cell >= cells && cell < cells + 4 * count ? (cell - cells) / 4 : tmg::kNotOwn;
	}
	return tmg::HeldByAnother(reinterpret_cast<const volatile std::uint32_t*>(static_cast<std::uintptr_t>(cells)), count, own, node);
}

// The game's release of a counted task pointer (RemoveAt's block, DeleteNode's start): the count down, the delete at 0.
void ReleaseTask(UInt32 task) {
	if (task == 0) {
		return;
	}
	if (InterlockedDecrement(reinterpret_cast<volatile LONG*>(static_cast<std::uintptr_t>(task + kTaskRefs))) == 0) {
		reinterpret_cast<DeleteThisFn>(At<UInt32>(At<UInt32>(task)))(reinterpret_cast<void*>(static_cast<std::uintptr_t>(task)), 1);
	}
}

// One thread's waiting entries, per interface (a thread has one interface per map; the 32-bit-key family has five maps).
// The map is kept beside the interface: a map's RemoveAll (0x00433D70 / 0x00642E50) frees its interfaces, and a waiting
// node goes back only to an interface of its own map. A slot whose list empties in its outermost drain is free again.
struct ThreadParking {
	UInt32 iface = 0;
	UInt32 map = 0;
	UInt32 depth = 0;
	tmg::Parking<16> list;
};
thread_local ThreadParking t_parking[2][8];

ThreadParking* ParkingOf(int family, UInt32 iface, bool claim) {
	const UInt32 map = At<UInt32>(iface + kIfaceMap);
	for (ThreadParking& p : t_parking[family]) {
		if (p.iface == iface && p.map == map) {
			return &p;
		}
	}
	if (!claim) {
		return nullptr;
	}
	for (ThreadParking& p : t_parking[family]) {
		if (p.iface == 0) {
			p.iface = iface;
			p.map = map;
			return &p;
		}
	}
	return nullptr;
}

void Park(int family, UInt32 iface, tmg::Parked entry) {
	ThreadParking* p = ParkingOf(family, iface, true);
	if (p != nullptr && p->list.Add(entry)) {
		g_counts[family].parked.fetch_add(1, std::memory_order_relaxed);
		return;
	}
	g_counts[family].kept.fetch_add(1, std::memory_order_relaxed);  // kept for good: never released under a reader
}

void Drain(int family, UInt32 iface) {
	ThreadParking* p = ParkingOf(family, iface, false);
	if (p == nullptr || p->list.Count() == 0) {
		return;
	}
	const DeleteNodeFn deleteNode = reinterpret_cast<DeleteNodeFn>(g_deleteNode[family]);
	void* const self = reinterpret_cast<void*>(static_cast<std::uintptr_t>(iface));
	++p->depth;
	const UInt32 gone = p->list.Drain([&](std::uint32_t node) { return HeldByAnother(iface, node); },
	                                  [&](tmg::Parked e) {
		                                  if (e.task != 0) {
			                                  ReleaseTask(e.task);
		                                  } else {
			                                  deleteNode(self, e.node);
		                                  }
	                                  });
	--p->depth;
	g_counts[family].released.fetch_add(gone, std::memory_order_relaxed);
	g_counts[family].kept.fetch_add(p->list.TakeLost(), std::memory_order_relaxed);
	if (p->depth == 0 && p->list.Count() == 0) {
		p->iface = 0;
		p->map = 0;
	}
}

// DeleteNode's replacement (the inlined copies are sent here too).
template <int F>
void __fastcall Retire(void* self, void*, UInt32 node) {
	const UInt32 iface = static_cast<UInt32>(reinterpret_cast<std::uintptr_t>(self));
	const bool held = HeldByAnother(iface, node);
	g_counts[F].retirements.fetch_add(1, std::memory_order_relaxed);
	if (held) {
		g_counts[F].retirementsRead.fetch_add(1, std::memory_order_relaxed);
	}
	if (g_mode == tmg::Mode::kFixed) {
		Drain(F, iface);
	}
	if (tmg::AtRetire(g_mode, held) == tmg::Retire::kPark) {
		Park(F, iface, {node, 0});
		return;
	}
	reinterpret_cast<DeleteNodeFn>(g_deleteNode[F])(self, node);
}

// RemoveAt's release, right after the mark: the game's (observe) or none (fixed: the retirement releases).
template <int F>
void __stdcall Removal(UInt32 iface, UInt32 field) {
	g_counts[F].removals.fetch_add(1, std::memory_order_relaxed);
	if (HeldByAnother(iface, field - kFamilies[F].dataOffset)) {
		g_counts[F].removalsRead.fetch_add(1, std::memory_order_relaxed);
	}
	if (!tmg::EagerReleaseRuns(g_mode)) {
		return;
	}
	volatile UInt32* const slot = reinterpret_cast<volatile UInt32*>(static_cast<std::uintptr_t>(field));
	const UInt32 task = *slot;
	if (task != 0) {
		ReleaseTask(task);
		*slot = 0;
	}
}

// SetAt's replace of the found node's task.
template <int F>
void __stdcall Replacement(UInt32 iface, UInt32 source) {
	const UInt32 node = At<UInt32>(iface + kIfaceCurrent) & ~1u;
	const UInt32 field = node + kFamilies[F].dataOffset;
	const bool held = HeldByAnother(iface, node);
	g_counts[F].replaces.fetch_add(1, std::memory_order_relaxed);
	if (held) {
		g_counts[F].replacesRead.fetch_add(1, std::memory_order_relaxed);
	}
	if (g_mode == tmg::Mode::kFixed) {
		Drain(F, iface);
	}
	const tmg::Replace how = tmg::AtReplace(g_mode, held);
	if (how == tmg::Replace::kGame) {
		reinterpret_cast<AssignFn>(kAssign)(reinterpret_cast<void*>(static_cast<std::uintptr_t>(field)),
		                                    reinterpret_cast<void*>(static_cast<std::uintptr_t>(source)));
		return;
	}
	volatile LONG* const slot = reinterpret_cast<volatile LONG*>(static_cast<std::uintptr_t>(field));
	const UInt32 fresh = At<UInt32>(source);
	if (static_cast<UInt32>(*slot) == fresh) {
		return;  // the game's assignment does nothing for the same task
	}
	if (fresh != 0) {
		InterlockedIncrement(reinterpret_cast<volatile LONG*>(static_cast<std::uintptr_t>(fresh + kTaskRefs)));
	}
	const UInt32 old = static_cast<UInt32>(InterlockedExchange(slot, static_cast<LONG>(fresh)));
	if (old == 0) {
		return;
	}
	if (how == tmg::Replace::kExchangePark) {
		Park(F, iface, {node, old});
		return;
	}
	ReleaseTask(old);
}

bool VerifyFamily(const Family& f) {
	return Verify(f.deleteNode, kDeleteNodeEntry, sizeof(kDeleteNodeEntry)) && Verify(f.eagerSite, f.eagerBytes, f.eagerEnd - f.eagerSite) &&
	       Verify(f.findBlock, f.findBytes, f.findEnd - f.findBlock) && Verify(f.findValueBlock, f.findValueBytes, f.findValueEnd - f.findValueBlock) &&
	       Verify(f.replaceSite, f.replaceBytes, tmg::kReplaceLength);
}

template <int F>
bool InstallFamily(LogFn log) {
	const Family& f = kFamilies[F];
	if (!VerifyFamily(f)) {
		char found[64];
		DescribeBytes(f.deleteNode, found, sizeof(found));
		log("Fix: task map guard - %s: a site is not the game's own (DeleteNode %08X reads %s); left alone", f.name, f.deleteNode, found);
		return false;
	}
	UInt8 find[tmg::kRedirectLength];
	UInt8 findValue[tmg::kRedirectLength];
	UInt8 eager[tmg::kEagerLength];
	UInt8 replace[tmg::kReplaceLength];
	const UInt32 removal = static_cast<UInt32>(reinterpret_cast<std::uintptr_t>(&Removal<F>));
	const UInt32 replacement = static_cast<UInt32>(reinterpret_cast<std::uintptr_t>(&Replacement<F>));
	if (!tmg::BuildRedirectPatch(find, f.findBlock + kRedirectAt, f.deleteNode, f.findEnd) ||
	    !tmg::BuildRedirectPatch(findValue, f.findValueBlock + kRedirectAt, f.deleteNode, f.findValueEnd) ||
	    !tmg::BuildEagerPatch(eager, f.eagerSite, removal, f.eagerEnd) || !tmg::BuildReplacePatch(replace, f.replaceSite, replacement)) {
		log("Fix: task map guard - %s: a patch could not be built; left alone", f.name);
		return false;
	}
	// DeleteNode first: until it is in place every patched path still reaches the game's own.
	if (!InstallEntryDetour(F == 0 ? "the IO task queue's DeleteNode 0x00432A00" : "the 32-bit-key maps' DeleteNode 0x0043AB20", f.deleteNode, kDeleteNodeEntry,
	                        sizeof(kDeleteNodeEntry), reinterpret_cast<const void*>(&Retire<F>), &g_deleteNode[F], log, DetourRole::Route)) {
		return false;
	}
	const bool written = SafeWrite(f.findBlock + kRedirectAt, find, sizeof(find)) && SafeWrite(f.findValueBlock + kRedirectAt, findValue, sizeof(findValue)) &&
	                     SafeWrite(f.eagerSite, eager, sizeof(eager)) && SafeWrite(f.replaceSite, replace, sizeof(replace));
	if (!written) {
		log("Fix: task map guard - %s: a patch could not be written; DeleteNode's detour stays (the game's order where not written)", f.name);
	}
	return true;
}

}  // namespace

void InstallTaskMapGuard(const char* iniPath, LogFn log) {
	static bool s_done = false;
	if (s_done || iniPath == nullptr) {
		return;
	}
	s_done = true;
	const tmg::Mode mode = tmg::ModeFromIni(static_cast<int>(GetPrivateProfileIntA("Fix", "TaskMapGuard", 0, iniPath)));
	if (mode == tmg::Mode::kOff) {
		return;
	}
	g_mode = mode;
	g_log = log;
	g_installed[0] = InstallFamily<0>(log);
	g_installed[1] = InstallFamily<1>(log);
	for (int f = 0; f < 2; ++f) {
		if (g_installed[f]) {
			log("Fix: task map guard (%s) - %s: %s", tmg::ModeName(mode), kFamilies[f].name,
			    mode == tmg::Mode::kFixed ? "a removed task waits for the other threads' hazard cells to leave its node"
			                              : "removals, retirements and replaces counted with the other threads' hazard cells, the game's order kept");
		}
	}
}

void LogTaskMapGuardSummary() {
	if (g_log == nullptr) {
		return;
	}
	for (int f = 0; f < 2; ++f) {
		if (!g_installed[f]) {
			continue;
		}
		const AtomicCounts& a = g_counts[f];
		tmg::Counts now;
		now.removals = a.removals.load(std::memory_order_relaxed);
		now.removalsRead = a.removalsRead.load(std::memory_order_relaxed);
		now.retirements = a.retirements.load(std::memory_order_relaxed);
		now.retirementsRead = a.retirementsRead.load(std::memory_order_relaxed);
		now.replaces = a.replaces.load(std::memory_order_relaxed);
		now.replacesRead = a.replacesRead.load(std::memory_order_relaxed);
		now.parked = a.parked.load(std::memory_order_relaxed);
		now.released = a.released.load(std::memory_order_relaxed);
		now.kept = a.kept.load(std::memory_order_relaxed);
		char line[400];
		tmg::FormatSummary(kFamilies[f].name, tmg::Window(now, g_last[f]), g_mode, line, sizeof(line));
		g_last[f] = now;
		g_log("%s", line);
	}
}

}  // namespace obng::plugin
