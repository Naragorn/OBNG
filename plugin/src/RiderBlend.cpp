// [Fix] RiderBlend: see RiderBlend.h and RiderBlendLogic.h.
#include "RiderBlend.h"

#include <windows.h>

#include <cstdint>

#include "Memory.h"
#include "RiderBlendLogic.h"
#include "Types.h"

namespace obng::plugin {

namespace {

namespace rb = rider_blend;
namespace cf = crash_fix;

// Read 2026-12-07 in Oblivion.exe 1.2.0.416. All four entries: push -1; push <the frame's handler> (whole
// instructions, nothing relative), thiscall.
// NiControllerSequence::RebindMultiTargetTransformInterpolators 0x006C6910 (sequence; root), ret 4.
constexpr UInt32 kRebind = 0x006C6910;
constexpr UInt8 kRebindBytes[] = {0x6A, 0xFF, 0x68, 0x68, 0x75, 0x9C, 0x00};
// ~NiControllerSequence 0x006CA7C0, plain ret (its vtable 0x00A79A34 written only by the constructors at
// 0x006C6570 / 0x006C7FF1 and here; called by ~BSAnimGroupSequence 0x0049F724 and the deleting destructor 0x006CB093).
constexpr UInt32 kSequenceEnd = 0x006CA7C0;
constexpr UInt8 kSequenceEndBytes[] = {0x6A, 0xFF, 0x68, 0x4E, 0x77, 0x9C, 0x00};
// ~NiMultiTargetTransformController 0x006CF940, plain ret (its vtable 0x00A79984 written only by the constructors
// 0x006C5F26 / 0x006D02A6 / 0x006D0329 and here; its one caller the deleting destructor at 0x006C5F63).
constexpr UInt32 kControllerEnd = 0x006CF940;
constexpr UInt8 kControllerEndBytes[] = {0x6A, 0xFF, 0x68, 0x08, 0x75, 0x9C, 0x00};
// NiMultiTargetTransformController::ClearInterpolators 0x006CFF00, plain ret; its one caller 0x0047319A.
constexpr UInt32 kClear = 0x006CFF00;
constexpr UInt8 kClearBytes[] = {0x6A, 0xFF, 0x68, 0x2B, 0xA4, 0x9C, 0x00};
// The layout in RiderBlendLogic.h, checked where the binary uses it so a wrong build refuses:
// 0x006C6A2A: mov eax,[edi+14h]; mov esi,[esp+2Ch]; movzx ecx,cx; lea ecx,[ecx+ecx*2]; add eax,ebx; shl ecx,4;
// add ecx,[esi+3Ch]; mov [eax+8],ecx - the item array, the 0x30 stride, the controller's array, the item's +8.
constexpr UInt32 kStore = 0x006C6A2A;
constexpr UInt8 kStoreBytes[] = {0x8B, 0x47, 0x14, 0x8B, 0x74, 0x24, 0x2C, 0x0F, 0xB7, 0xC9, 0x8D, 0x0C,
                                 0x49, 0x03, 0xC3, 0xC1, 0xE1, 0x04, 0x03, 0x4E, 0x3C, 0x89, 0x48, 0x08};
// 0x006C6969: cmp [edi+0Ch],ebx - the item count. 0x006CFF26: cmp word [esi+44h],0; je; mov ecx,[esi+3Ch].
constexpr UInt32 kItemCount = 0x006C6969;
constexpr UInt8 kItemCountBytes[] = {0x39, 0x5F, 0x0C};
constexpr UInt32 kClearCount = 0x006CFF26;
constexpr UInt8 kClearCountBytes[] = {0x66, 0x83, 0x7E, 0x44, 0x00, 0x0F, 0x84, 0xC2, 0x00, 0x00, 0x00, 0x8B, 0x4E, 0x3C};

using RebindFn = void(__fastcall*)(void* sequence, void* edx, void* root);
using EndFn = void(__fastcall*)(void* object, void* edx);

cf::Mode g_mode = cf::Mode::kOff;
LogFn g_log = nullptr;
RebindFn g_rebind = nullptr;
EndFn g_sequenceEnd = nullptr;
EndFn g_controllerEnd = nullptr;
EndFn g_clear = nullptr;
// The kept sequences and the counts under one lock: sequences are made, bound and ended on the main thread and on
// the loader's; g_kept mirrors the count so the common case (nothing kept) takes no lock.
SRWLOCK g_lock = SRWLOCK_INIT;
rb::Sequences g_sequences;
rb::Counts g_counts;
volatile LONG g_kept = 0;
volatile LONG g_teardowns = 0;
UInt32 g_hits[rb::kMostItems];  // under g_lock

UInt32 ReadWord(UInt32 address) { return *reinterpret_cast<const volatile UInt32*>(static_cast<std::uintptr_t>(address)); }

UInt32 Handle(const void* object) { return static_cast<UInt32>(reinterpret_cast<std::uintptr_t>(object)); }

// Kept before the original runs: the rebind releases the controller's reference at its end (0x006C69F7), and were
// that the last one, the controller's destructor would run inside the rebind, after the items were stored.
void __fastcall Rebind(void* sequence, void* edx, void* root) {
	AcquireSRWLockExclusive(&g_lock);
	g_sequences.Add(Handle(sequence));
	++g_counts.rebinds;
	g_kept = static_cast<LONG>(g_sequences.Count());
	ReleaseSRWLockExclusive(&g_lock);
	g_rebind(sequence, edx, root);
}

void __fastcall SequenceEnd(void* sequence, void* edx) {
	if (g_kept != 0) {
		AcquireSRWLockExclusive(&g_lock);
		g_sequences.Remove(Handle(sequence));
		g_kept = static_cast<LONG>(g_sequences.Count());
		ReleaseSRWLockExclusive(&g_lock);
	}
	g_sequenceEnd(sequence, edx);
}

// Right before the controller's blend array is freed: the kept sequences' items still pointing into it.
void BeforeArrayFreed(void* controller, const char* how) {
	InterlockedIncrement(&g_teardowns);
	if (g_kept == 0) {
		return;
	}
	const rb::Range range = rb::ArrayOf(ReadWord, Handle(controller));
	if (range.Empty()) {
		return;
	}
	AcquireSRWLockExclusive(&g_lock);
	UInt32 kept[rb::Sequences::kCapacity];
	const std::size_t n = g_sequences.Snapshot(kept, rb::Sequences::kCapacity);
	for (std::size_t s = 0; s < n; ++s) {
		bool cut = false;
		const UInt32 hits = rb::Hits(ReadWord, kept[s], range, g_hits, rb::kMostItems, &cut);
		g_counts.cut += cut ? 1u : 0u;
		const rb::Action action = rb::Decide(g_mode, hits);
		if (action == rb::Action::kNone) {
			continue;
		}
		const UInt64 nth = ++g_counts.cases;
		g_counts.items += hits;
		if (action == rb::Action::kUnbind) {
			const UInt32 items = ReadWord(kept[s] + rb::kSeqItems);
			for (UInt32 i = 0; i < hits; ++i) {
				*reinterpret_cast<volatile UInt32*>(static_cast<std::uintptr_t>(items + g_hits[i] * rb::kItemSize + rb::kItemBlend)) = 0;
			}
			g_counts.unbound += hits;
		}
		if (cf::Logs(nth)) {
			g_log("Fix: rider blend - case %llu: the controller %08X's blend array %08X - %08X freed (%s) while the sequence %08X has %u items in it "
			      "(the first item %u); %s",
			      static_cast<unsigned long long>(nth), Handle(controller), range.from, range.to, how, kept[s], hits, g_hits[0],
			      action == rb::Action::kUnbind ? "unbound" : "left as they are (log only)");
		}
	}
	ReleaseSRWLockExclusive(&g_lock);
}

void __fastcall ControllerEnd(void* controller, void* edx) {
	BeforeArrayFreed(controller, "the controller's destructor");
	g_controllerEnd(controller, edx);
}

void __fastcall Clear(void* controller, void* edx) {
	BeforeArrayFreed(controller, "ClearInterpolators");
	g_clear(controller, edx);
}

bool LayoutIsTheGames() {
	return Verify(kStore, kStoreBytes, sizeof(kStoreBytes)) && Verify(kItemCount, kItemCountBytes, sizeof(kItemCountBytes)) &&
	       Verify(kClearCount, kClearCountBytes, sizeof(kClearCountBytes));
}

bool Detour(const char* name, UInt32 address, const UInt8* bytes, UInt32 length, const void* replacement, void** original, LogFn log) {
	return InstallEntryDetour(name, address, bytes, length, replacement, original, log, DetourRole::Route);
}

}  // namespace

void InstallRiderBlend(const char* iniPath, LogFn log) {
	const cf::Mode mode = iniPath != nullptr ? cf::ModeFromIni(static_cast<int>(GetPrivateProfileIntA("Fix", "RiderBlend", 0, iniPath))) : cf::Mode::kOff;
	if (mode == cf::Mode::kOff || g_mode != cf::Mode::kOff) {
		return;
	}
	if (!LayoutIsTheGames()) {
		log("Fix: rider blend - the sequence and controller layout at 0x006C6A2A / 0x006C6969 / 0x006CFF26 is not the game's own bytes; off");
		return;
	}
	g_log = log;
	g_mode = mode;
	// The ends first: a sequence is kept only once its end and the arrays' ends are watched.
	const bool ok =
	    Detour("~NiControllerSequence 0x006CA7C0", kSequenceEnd, kSequenceEndBytes, sizeof(kSequenceEndBytes), reinterpret_cast<const void*>(&SequenceEnd),
	           reinterpret_cast<void**>(&g_sequenceEnd), log) &&
	    Detour("~NiMultiTargetTransformController 0x006CF940", kControllerEnd, kControllerEndBytes, sizeof(kControllerEndBytes),
	           reinterpret_cast<const void*>(&ControllerEnd), reinterpret_cast<void**>(&g_controllerEnd), log) &&
	    Detour("NiMultiTargetTransformController::ClearInterpolators 0x006CFF00", kClear, kClearBytes, sizeof(kClearBytes),
	           reinterpret_cast<const void*>(&Clear), reinterpret_cast<void**>(&g_clear), log) &&
	    Detour("NiControllerSequence's rider rebind 0x006C6910", kRebind, kRebindBytes, sizeof(kRebindBytes), reinterpret_cast<const void*>(&Rebind),
	           reinterpret_cast<void**>(&g_rebind), log);
	if (!ok) {
		// The detours made stay (they only watch); with nothing kept they decide nothing.
		g_mode = cf::Mode::kOff;
		log("Fix: rider blend - not every patch could be made; off");
		return;
	}
	log("Fix: rider blend (%s) - a rebound sequence's items pointing into a blend array about to be freed are %s", cf::ModeName(mode),
	    mode == cf::Mode::kFix ? "unbound" : "logged");
}

void LogRiderBlendSummary() {
	if (g_mode == cf::Mode::kOff || g_log == nullptr) {
		return;
	}
	AcquireSRWLockExclusive(&g_lock);
	rb::Counts c = g_counts;
	const std::size_t kept = g_sequences.Count();
	ReleaseSRWLockExclusive(&g_lock);
	c.teardowns = static_cast<std::uint64_t>(g_teardowns);
	char line[400];
	rb::FormatSummary(c, g_mode, kept, line, sizeof(line));
	g_log("%s", line);
}

}  // namespace obng::plugin
