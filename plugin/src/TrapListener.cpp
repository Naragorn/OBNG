// [Fix] TrapListener: see TrapListener.h and TrapListenerLogic.h.
#include "TrapListener.h"

#include <windows.h>

#include <cstdint>

#include "Memory.h"
#include "ReferenceTeardown.h"
#include "TrapListenerLogic.h"
#include "Types.h"

namespace obng::plugin {

namespace {

namespace tl = trap_listener;
namespace cf = crash_fix;

// Read 2026-12-07 in Oblivion.exe 1.2.0.416 (TrapListenerLogic.h has the rest):
// TESTrapListener::TESTrapListener 0x00536E10: push esi; push 0; mov esi,ecx (then the base's constructor); returns
// this in eax, plain ret.
constexpr UInt32 kConstructor = 0x00536E10;
constexpr UInt8 kConstructorBytes[] = {0x56, 0x6A, 0x00, 0x8B, 0xF1};
// ~TESTrapListener 0x00537480: push -1; push 0x009B9358; plain ret.
constexpr UInt32 kDestructor = 0x00537480;
constexpr UInt8 kDestructorBytes[] = {0x6A, 0xFF, 0x68, 0x58, 0x93, 0x9B, 0x00};
// RemoveTrapEntry 0x00536D30, thiscall(listener; trap node), ret 4: unlinks the node from +0x18 and frees it with its
// targets. Its first bytes: push esi; mov esi,[esp+8]; test esi,esi.
constexpr UInt32 kRemoveTrapEntry = 0x00536D30;
constexpr UInt8 kRemoveTrapEntryBytes[] = {0x56, 0x8B, 0x74, 0x24, 0x08, 0x85, 0xF6};
// RemoveTarget 0x005374F0, thiscall(listener; reference), ret 4: frees the reference's target node under every trap
// and a trap node left without targets. Its first bytes: push ecx; push ebp; mov ebp,[esp+0Ch]; test ebp,ebp.
constexpr UInt32 kRemoveTarget = 0x005374F0;
constexpr UInt8 kRemoveTargetBytes[] = {0x51, 0x55, 0x8B, 0x6C, 0x24, 0x0C, 0x85, 0xED};

using ConstructorFn = void*(__fastcall*)(void* listener, void* edx);
using DestructorFn = void(__fastcall*)(void* listener, void* edx);
using RemoveFn = void(__fastcall*)(void* listener, void* edx, UInt32 what);

cf::Mode g_mode = cf::Mode::kOff;
LogFn g_log = nullptr;
ConstructorFn g_constructor = nullptr;
DestructorFn g_destructor = nullptr;
// The live listeners and the counts, under one lock: listeners are made and ended as cells load, references are
// destroyed on whichever thread ends them.
SRWLOCK g_lock = SRWLOCK_INIT;
tl::Listeners g_listeners;
tl::Counts g_counts;

UInt32 ReadWord(UInt32 address) { return *reinterpret_cast<const volatile UInt32*>(static_cast<std::uintptr_t>(address)); }

void* Object(UInt32 handle) { return reinterpret_cast<void*>(static_cast<std::uintptr_t>(handle)); }

void* __fastcall Constructor(void* listener, void* edx) {
	void* made = g_constructor(listener, edx);
	AcquireSRWLockExclusive(&g_lock);
	g_listeners.Add(static_cast<UInt32>(reinterpret_cast<std::uintptr_t>(listener)));
	++g_counts.made;
	ReleaseSRWLockExclusive(&g_lock);
	return made;
}

void __fastcall Destructor(void* listener, void* edx) {
	AcquireSRWLockExclusive(&g_lock);
	g_listeners.Remove(static_cast<UInt32>(reinterpret_cast<std::uintptr_t>(listener)));
	++g_counts.ended;
	ReleaseSRWLockExclusive(&g_lock);
	g_destructor(listener, edx);
}

// The game's removals, as CleanUpTraps does them (TESTrapListener::RemoveTrap: the reference's trap node, then the
// reference under every trap); the trap loop is bounded for a reference listed as several traps.
void TakeOut(UInt32 listener, UInt32 reference, UInt32 firstTrap) {
	const RemoveFn removeTrap = reinterpret_cast<RemoveFn>(static_cast<std::uintptr_t>(kRemoveTrapEntry));
	const RemoveFn removeTarget = reinterpret_cast<RemoveFn>(static_cast<std::uintptr_t>(kRemoveTarget));
	for (int i = 0; firstTrap != 0 && i < 16; ++i) {
		removeTrap(Object(listener), nullptr, firstTrap);
		firstTrap = tl::Find(ReadWord, listener, reference).firstTrap;
	}
	removeTarget(Object(listener), nullptr, reference);
}

// After every reference's destructor: the reference looked for in every live listener.
void Gone(UInt32 reference) {
	AcquireSRWLockExclusive(&g_lock);
	++g_counts.references;
	UInt32 live[tl::Listeners::kCapacity];
	const std::size_t n = g_listeners.Snapshot(live, tl::Listeners::kCapacity);
	for (std::size_t i = 0; i < n; ++i) {
		const tl::Found f = tl::Find(ReadWord, live[i], reference);
		g_counts.cut += f.cut ? 1u : 0u;
		const tl::Action action = tl::Decide(g_mode, f);
		if (action == tl::Action::kNone) {
			continue;
		}
		const UInt64 nth = ++g_counts.cases;
		g_counts.asTrap += f.asTrap;
		g_counts.asTarget += f.asTarget;
		bool still = false;
		if (action == tl::Action::kRemove) {
			TakeOut(live[i], reference, f.firstTrap);
			++g_counts.removed;
			still = tl::Find(ReadWord, live[i], reference).Any();
			g_counts.stillListed += still ? 1u : 0u;
		}
		if (cf::Logs(nth) || still) {
			g_log("Fix: trap listener - case %llu: reference %08X destroyed while listed in the listener %08X (%u as a trap, %u as a target)%s",
			      static_cast<unsigned long long>(nth), reference, live[i], f.asTrap, f.asTarget,
			      action == tl::Action::kLog ? "; left as it is (log only)" : still ? "; STILL LISTED after the removal" : "; taken out");
		}
	}
	ReleaseSRWLockExclusive(&g_lock);
}

}  // namespace

void InstallTrapListener(const char* iniPath, LogFn log) {
	const cf::Mode mode = iniPath != nullptr ? cf::ModeFromIni(static_cast<int>(GetPrivateProfileIntA("Fix", "TrapListener", 0, iniPath))) : cf::Mode::kOff;
	if (mode == cf::Mode::kOff || g_mode != cf::Mode::kOff) {
		return;
	}
	if (!Verify(kRemoveTrapEntry, kRemoveTrapEntryBytes, sizeof(kRemoveTrapEntryBytes)) || !Verify(kRemoveTarget, kRemoveTargetBytes, sizeof(kRemoveTargetBytes))) {
		log("Fix: trap listener - the game's removals 0x00536D30 / 0x005374F0 are not the game's own bytes; off");
		return;
	}
	g_log = log;
	g_mode = mode;
	const bool made = InstallEntryDetour("TESTrapListener's constructor 0x00536E10", kConstructor, kConstructorBytes, sizeof(kConstructorBytes),
	                                     reinterpret_cast<const void*>(&Constructor), reinterpret_cast<void**>(&g_constructor), log, DetourRole::Route);
	const bool ended = made && InstallEntryDetour("TESTrapListener's destructor 0x00537480", kDestructor, kDestructorBytes, sizeof(kDestructorBytes),
	                                              reinterpret_cast<const void*>(&Destructor), reinterpret_cast<void**>(&g_destructor), log,
	                                              DetourRole::Route);
	if (!made || !ended || !AddReferenceTeardownHook(&Gone, "the trap listener fix", log)) {
		// A constructor detour without the rest only counts listeners; nothing is decided or removed.
		g_mode = cf::Mode::kOff;
		log("Fix: trap listener - not every patch could be made; off");
		return;
	}
	log("Fix: trap listener (%s) - a destroyed reference still listed in a live trap listener is %s", cf::ModeName(mode),
	    mode == cf::Mode::kFix ? "taken out" : "logged");
}

void LogTrapListenerSummary() {
	if (g_mode == cf::Mode::kOff || g_log == nullptr) {
		return;
	}
	AcquireSRWLockExclusive(&g_lock);
	const tl::Counts c = g_counts;
	const std::size_t live = g_listeners.Count();
	ReleaseSRWLockExclusive(&g_lock);
	char line[480];
	tl::FormatSummary(c, g_mode, live, line, sizeof(line));
	g_log("%s", line);
}

}  // namespace obng::plugin
