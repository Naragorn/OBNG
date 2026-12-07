#pragma once
// [Fix] RiderBlend=0|1|2 (CrashFixLogic.h has the modes): a horse's animation items left pointing into a rider's
// freed blend interpolators.
//
// Read 2026-12-07 in Oblivion.exe 1.2.0.416 (llvm-objdump) and tes4decomp-public
// (Gamebryo2.0/CORELIBS/NiAnimation/NiControllerSequence.cpp, NiMultiTargetTransformController.cpp,
// TESShared/Animation.cpp:1770):
// - NiControllerSequence::StoreTargets 0x006C9590 binds a sequence's items. When the model's palette has "Bip01"
//   and "Bip02" (a horse with its rider attached), it ends with RebindMultiTargetTransformInterpolators 0x006C6910
//   (its only caller, 0x006C9B8F) on Bip01's parent: for every item whose target is one of that node's
//   NiMultiTargetTransformController's targets, item +8 (m_pkBlendInterp) = the controller's array +0x3C plus the
//   target's index * 0x30 (0x006C6A2A - 0x006C6A3F). The controller's own reference is released at the end
//   (0x006C69F7); the item keeps no reference to it (its +4 m_spInterpCtlr stays what it was).
// - That array is freed in two places: the controller's destructor 0x006CF940 (delete[] of +0x3C at 0x006CF97D) and
//   ClearInterpolators 0x006CFF00 (delete[] then a new array, 0x006CFF31 - 0x006CFF7B), whose only caller is
//   Animation::ClearControllersInterpolators 0x00473120 (at 0x0047319A) - the strip run by Animation::Revert at a
//   load (0x00473BCD), by TESObjectREFR::ClearInterpolators at a death (0x004DC590) and by
//   PlayerCharacter::CloneInventory3D (0x00668E5E). Neither looks at the sequences that point into the array. So a
//   rider's skeleton torn down or stripped (a load, the rider's death in the saddle) while the horse's sequences
//   still hold its blend interpolators leaves those items pointing into freed memory; the horse's next
//   SetInterpsWeightAndTime 0x006C6DC0, or its Deactivate, writes through them (derived). The same class as OBVR's orb crash at 0x006C6E0E (docs/controls-spec.md), there through a
//   NiSingleInterpController's interpolator.
// - Null is a state every reader handles: StoreTargets leaves items without a target null and binds only null
//   items (cmp dword [item+8],0 at 0x006C96B3), SetInterpsWeightAndTime skips a null item (test at 0x006C6DF0;
//   its write through a bound one at 0x006C6E0E is OBVR's orb crash), and Activate and Deactivate test it too
//   (tes4decomp NiControllerSequence.cpp:343, 360; not rechecked in the binary).
//
// The fix, where the pointer would dangle: every sequence 0x006C6910 rebinds is kept (Sequences, until its
// destructor 0x006CA7C0), and right before a NiMultiTargetTransformController's array is freed (at the entry of
// 0x006CF940 and of 0x006CFF00) each kept sequence's items are checked against that array (Hits). Mode 2 sets the
// items still pointing into it to null - unbound, as StoreTargets leaves an item without a target and as it binds
// again next time; mode 1 only logs them. Class: a fix (no rebuild).
//
// Not covered (unverified whether it happens): a copy of such a sequence made by cloning
// (NiControllerSequence::ProcessClone copies an item's pointer when the clone map has no clone of it) is not kept,
// since it does not pass 0x006C6910.

#include <cstddef>
#include <cstdint>
#include <cstdio>

#include "CrashFixLogic.h"

namespace obng::plugin::rider_blend {

constexpr std::uint32_t kSeqCount = 0x0C;     // NiControllerSequence: m_uiArraySize
constexpr std::uint32_t kSeqItems = 0x14;     // m_pkInterpArray
constexpr std::uint32_t kItemSize = 0x10;     // InterpArrayItem
constexpr std::uint32_t kItemBlend = 0x08;    // its m_pkBlendInterp
constexpr std::uint32_t kCtlrInterps = 0x3C;  // NiMultiTargetTransformController: m_pkBlendInterps
constexpr std::uint32_t kCtlrCount = 0x44;    // m_usNumInterps (16 bits)
constexpr std::uint32_t kInterpSize = 0x30;   // NiBlendTransformInterpolator

// A sequence with more items than this is taken as broken: its items are not read.
constexpr std::uint32_t kMostItems = 1024;

// A block of addresses [from, to).
struct Range {
	std::uint32_t from = 0;
	std::uint32_t to = 0;
	constexpr bool Empty() const { return to <= from; }
	constexpr bool Holds(std::uint32_t p) const { return p >= from && p < to; }
};

// The blend interpolator array the controller is about to free.
template <class Read>
Range ArrayOf(const Read& read, std::uint32_t controller) {
	const std::uint32_t interps = read(controller + kCtlrInterps);
	const std::uint32_t count = read(controller + kCtlrCount) & 0xFFFFu;
	if (interps == 0 || count == 0) {
		return Range{};
	}
	return Range{interps, interps + count * kInterpSize};
}

// How many of the sequence's items point into `range`; the first `capacity` of their indices go to `items`.
// *cut: the sequence's count was beyond kMostItems (nothing read).
template <class Read>
std::uint32_t Hits(const Read& read, std::uint32_t sequence, Range range, std::uint32_t* items, std::uint32_t capacity, bool* cut) {
	*cut = false;
	if (sequence == 0 || range.Empty()) {
		return 0;
	}
	const std::uint32_t count = read(sequence + kSeqCount);
	const std::uint32_t array = read(sequence + kSeqItems);
	if (count > kMostItems) {
		*cut = true;
		return 0;
	}
	if (array == 0) {
		return 0;
	}
	std::uint32_t hits = 0;
	for (std::uint32_t i = 0; i < count; ++i) {
		if (range.Holds(read(array + i * kItemSize + kItemBlend))) {
			if (hits < capacity) {
				items[hits] = i;
			}
			++hits;
		}
	}
	return hits;
}

enum class Action { kNone, kLog, kUnbind };

constexpr Action Decide(crash_fix::Mode mode, std::uint32_t hits) {
	if (mode == crash_fix::Mode::kOff || hits == 0) {
		return Action::kNone;
	}
	return mode == crash_fix::Mode::kFix ? Action::kUnbind : Action::kLog;
}

// The sequences 0x006C6910 rebound, until their destructor: a horse's few dozen per ridden horse.
using Sequences = crash_fix::HandleSet<1024>;

struct Counts {
	std::uint64_t rebinds = 0;    // calls of 0x006C6910
	std::uint64_t teardowns = 0;  // blend arrays about to be freed (destructor or ClearInterpolators)
	std::uint64_t cases = 0;      // (array, sequence) pairs with items still pointing in
	std::uint64_t items = 0;      // those items
	std::uint64_t unbound = 0;    // items set to null (mode 2)
	std::uint64_t cut = 0;        // sequences not read (a broken count)
};

inline int FormatSummary(const Counts& c, crash_fix::Mode mode, std::size_t kept, char* out, std::size_t size) {
	return std::snprintf(out, size,
	                     "Fix: rider blend (%s) - %llu rider rebinds, %zu sequences kept; %llu blend arrays freed, %llu with items "
	                     "still pointing in (%llu items), %llu unbound, %llu sequences not read",
	                     crash_fix::ModeName(mode), static_cast<unsigned long long>(c.rebinds), kept,
	                     static_cast<unsigned long long>(c.teardowns), static_cast<unsigned long long>(c.cases),
	                     static_cast<unsigned long long>(c.items), static_cast<unsigned long long>(c.unbound),
	                     static_cast<unsigned long long>(c.cut));
}

}  // namespace obng::plugin::rider_blend
