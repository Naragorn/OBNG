#pragma once
// [Fix] TrapListener=0|1|2 (CrashFixLogic.h has the modes): a destroyed reference left in a trap listener's lists.
//
// Read 2026-12-07 in Oblivion.exe 1.2.0.416 (llvm-objdump of the original) and tes4decomp-public
// (TESShared/Havok/TESTrapListener.{h,cpp}, TESShared/TESObjectREFR.cpp, Oblivion/AI/MobileObject.cpp):
// - There is one TESTrapListener per Havok world: the exterior's and each interior cell's. It is made only by its
//   constructor 0x00536E10 (called from TESObjectCELL::InitHavok at 0x004D4B4F and CreateWorld at 0x004D5197) and
//   ended only by its destructor 0x00537480: the class's vtable 0x00A56350 is written at 0x00536E23 and 0x005374AA
//   and nowhere else in the binary, so no copy of either is inlined.
// - Layout (the constructor 0x00536E10, RemoveTarget 0x005374F0, RemoveTrapEntry 0x00536D30): +0x18 the trap list,
//   +0x1C the trigger list. A trap node (TrapEntry): +0x04 next, +0x0C the trap's reference, +0x10 its target list.
//   A target node (TargetEntry): +0x04 next, +0x0C the actor.
// - An actor touching a trap is added as (trap, actor) (TrapAddedCallback 0x005376E0, AddTrapTargetPair
//   0x00536C30). TESTrapListener::Update 0x00537630 calls Actor::DoTrap (0x005ECCD0) through every listed actor's
//   pointer, and DoTrap reads the trap reference's script; both pointers are raw.
// - The ways out: the contact ending (0x005375F0), the actor's Havok entity leaving the world (0x00537580, layer
//   0x14), and the reference's clean-up CleanUpTraps 0x004E1F80. That one reaches only the listener of the world
//   of the reference's parent cell (+0x40), and ~TESObjectREFR 0x004E2920 and ~MobileObject 0x00659F90 call it
//   only for references without the temporary flag (0x4000; ~MobileObject also not while the data handler clears
//   its data, 0x00659FE2).
// So a reference destroyed while it is listed where its parent cell does not lead - no cell, a cell of another
// world, or a temporary reference - stays there as a freed pointer, and the next Update calls through it (derived;
// OblivionPerfFix's crash of 2026-10-12 in the Remastered build is this case: a clannfear thrown by the Kvatch
// bridge's rocks, then destroyed).
//
// The fix, where the pointer is born: every live listener is known (the constructor and the destructor keep a
// list of them, Listeners below), and after every reference's destructor ~TESObjectREFR - the game's own clean-up
// done - the reference is looked for in each listener (Find). Where it is still listed, as a trap or as a target,
// mode 2 takes it out with the game's own removals (RemoveTrapEntry 0x00536D30, RemoveTarget 0x005374F0), which
// compare pointers and never read the reference; mode 1 only logs it. Class: a fix (no rebuild).

#include <cstddef>
#include <cstdint>
#include <cstdio>

#include "CrashFixLogic.h"

namespace obng::plugin::trap_listener {

constexpr std::uint32_t kTraps = 0x18;    // listener: the first trap node
constexpr std::uint32_t kNext = 0x04;     // node: the next node
constexpr std::uint32_t kRef = 0x0C;      // node: its reference (the trap's, or the target actor's)
constexpr std::uint32_t kTargets = 0x10;  // trap node: its first target node

// More nodes than this in one listener are taken as a broken list: the walk stops (Found::cut).
constexpr std::uint32_t kMostNodes = 4096;

struct Found {
	std::uint32_t asTrap = 0;     // trap nodes of the reference
	std::uint32_t asTarget = 0;   // target nodes of the reference, under any trap
	std::uint32_t firstTrap = 0;  // the first trap node of the reference, 0 for none
	bool cut = false;             // the walk stopped at kMostNodes
	constexpr bool Any() const { return asTrap != 0 || asTarget != 0; }
};

// Where `ref` stands in the listener's lists. `read(address)` returns the 32-bit value at an address of the game.
template <class Read>
Found Find(const Read& read, std::uint32_t listener, std::uint32_t ref) {
	Found f;
	if (listener == 0 || ref == 0) {
		return f;
	}
	std::uint32_t nodes = 0;
	for (std::uint32_t trap = read(listener + kTraps); trap != 0; trap = read(trap + kNext)) {
		if (++nodes > kMostNodes) {
			f.cut = true;
			return f;
		}
		if (read(trap + kRef) == ref) {
			++f.asTrap;
			f.firstTrap = f.firstTrap != 0 ? f.firstTrap : trap;
		}
		for (std::uint32_t target = read(trap + kTargets); target != 0; target = read(target + kNext)) {
			if (++nodes > kMostNodes) {
				f.cut = true;
				return f;
			}
			f.asTarget += read(target + kRef) == ref ? 1u : 0u;
		}
	}
	return f;
}

enum class Action { kNone, kLog, kRemove };

// What to do with a reference found in a listener after the game's own clean-up ran.
constexpr Action Decide(crash_fix::Mode mode, const Found& f) {
	if (mode == crash_fix::Mode::kOff || !f.Any()) {
		return Action::kNone;
	}
	return mode == crash_fix::Mode::kFix ? Action::kRemove : Action::kLog;
}

// The live listeners: added by the constructor, removed by the destructor. A world's listener lives as long as the
// world; a session has the exterior's and the interiors' of the cell buffer, a handful. Beyond the room a listener
// is not tracked (counted in Overflow).
using Listeners = crash_fix::HandleSet<64>;

struct Counts {
	std::uint64_t made = 0;          // listeners constructed
	std::uint64_t ended = 0;         // listeners destructed
	std::uint64_t references = 0;    // reference destructors seen
	std::uint64_t cases = 0;         // references still listed after the game's clean-up
	std::uint64_t asTrap = 0;        // their trap nodes
	std::uint64_t asTarget = 0;      // their target nodes
	std::uint64_t removed = 0;       // cases taken out (mode 2)
	std::uint64_t stillListed = 0;   // cases still found after the removal (should stay 0)
	std::uint64_t cut = 0;           // walks stopped at kMostNodes
};

inline int FormatSummary(const Counts& c, crash_fix::Mode mode, std::size_t live, char* out, std::size_t size) {
	return std::snprintf(out, size,
	                     "Fix: trap listener (%s) - %zu live listeners (%llu made, %llu ended); %llu references destroyed, %llu still "
	                     "listed after the game's clean-up (%llu as a trap, %llu as a target), %llu taken out, %llu still listed after "
	                     "that, %llu walks cut",
	                     crash_fix::ModeName(mode), live, static_cast<unsigned long long>(c.made), static_cast<unsigned long long>(c.ended),
	                     static_cast<unsigned long long>(c.references), static_cast<unsigned long long>(c.cases),
	                     static_cast<unsigned long long>(c.asTrap), static_cast<unsigned long long>(c.asTarget),
	                     static_cast<unsigned long long>(c.removed), static_cast<unsigned long long>(c.stillListed),
	                     static_cast<unsigned long long>(c.cut));
}

}  // namespace obng::plugin::trap_listener
