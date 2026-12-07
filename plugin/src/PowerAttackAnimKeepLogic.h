#pragma once
// [Route] PowerAttackAnimKeep: a power attack's animation file stays in the model loader's KF map when its last
// reference goes, as the loading purge already keeps it - the decisions over plain values (PowerAttackAnimKeep.cpp
// is the caller).
//
// Read 2026-12-07 (bytes of Oblivion.exe.Backup, md5 cdd2f0c5eff198d4f26b7b5b54ce4930; tes4decomp
// TESShared/ModelLoader.cpp:2571 and :697, Animation.h:579):
//  - ModelLoader::ReleaseKF 0x00438540 (__thiscall(loader, name, abDeleteIfUnreferenced), RET 8) looks the name up
//    in the KF map (the loader's +4), decrements the entry's count (+0x0C), and when abDelete is set and the count
//    is 0 removes the entry from the map and deletes it.
//  - ~AnimSequenceSingle 0x00471760 (and 0x00471840, 0x004729F0, 0x00474070) call it with abDelete = 1, so an NPC's
//    power attack file is gone with the NPC's animation and is read again - on the main thread - for the next one.
//  - The loading purge ClearUnusedModels 0x0043BEB0 frees an entry with count 0 unless its group (the entry's +8,
//    a TESAnimGroup) has a type from 0x16 to 0x1A (the type is the byte at +8 of the group, getter 0x0051AC70:
//    0F B6 41 08 C3). So after a loading screen the game keeps these at count 0 for good; between loading screens it
//    deletes them. The route makes ReleaseKF keep them the same way.
//  - Memory (derived): an entry is kept once per file name; the set of power attack files is the set on disk (the
//    prior art counted at most about 6 MB of KF). The purge keeps them as well, so a session that has crossed one
//    loading screen holds them already.
//
//   0 off: nothing patched.   1 observe: the game's call; the power attack entries it deletes are counted and their
//   names noted, and a name met again at a later release is a file that was loaded again.
//   2 keep: abDelete is passed as 0 for an entry whose group is a power attack; the others as before.
// Class B: an entry the game would have freed stays. 64-bit clean: no engine pointer here.

#include <cstddef>
#include <cstdint>
#include <cstdio>

namespace obng::plugin::power_attack_anim_keep {

enum class Mode { kOff, kObserve, kKeep };

constexpr Mode ModeFromIni(int value) {
	return value == 1 ? Mode::kObserve : value == 2 ? Mode::kKeep : Mode::kOff;
}

constexpr const char* ModeName(Mode mode) {
	return mode == Mode::kObserve ? "observe" : mode == Mode::kKeep ? "keep" : "off";
}

constexpr std::uint32_t kReleaseKF = 0x00438540;
constexpr std::uint32_t kGroupTypeGetter = 0x0051AC70;  // __thiscall(group) -> movzx eax, byte [ecx+8]; ret
constexpr std::uint32_t kFirstGroup = 0x16;
constexpr std::uint32_t kLastGroup = 0x1A;

// The purge's test: 0x15 < type < 0x1B, on the byte the getter returns.
constexpr bool IsPowerAttackGroup(std::uint32_t type) {
	return type >= kFirstGroup && type <= kLastGroup;
}

enum class Verdict { kNoDelete, kNoGroup, kOtherGroup, kPowerAttack };

// abDelete as the caller gave it; hasGroup: the entry's group pointer is not null; type: the byte the getter returns
// (the caller reads the byte, so a value above 255 never comes in; it is not a power attack here either).
constexpr Verdict Classify(bool abDelete, bool hasGroup, std::uint32_t type) {
	return !abDelete ? Verdict::kNoDelete : !hasGroup ? Verdict::kNoGroup : IsPowerAttackGroup(type) ? Verdict::kPowerAttack : Verdict::kOtherGroup;
}

// The value passed on for abDeleteIfUnreferenced. A power attack gets 0 whatever its count is: another thread's
// reference may go between the look and the decrement, and a 0 never deletes.
constexpr std::uint32_t DeleteArgument(Mode mode, Verdict verdict, bool gameDelete) {
	return (mode == Mode::kKeep && verdict == Verdict::kPowerAttack) ? 0u : (gameDelete ? 1u : 0u);
}

// The game deletes when the decrement takes the count from 1 to 0.
constexpr bool WouldDelete(std::int32_t countBefore) {
	return countBefore == 1;
}

// The names of the power attack files that were kept (mode 2) or would have been (mode 1), as case-insensitive 64-bit
// hashes: the game's map is case-insensitive. A hash clash would only make a count too small by one.
constexpr std::size_t kNamesMax = 512;

enum class AddResult { kNew, kKnown, kFull, kIgnored };

class NameSet {
public:
	AddResult Add(const char* name) {
		if (name == nullptr) {
			return AddResult::kIgnored;
		}
		const std::uint64_t h = Hash(name);
		if (Find(h)) {
			return AddResult::kKnown;
		}
		if (count_ >= kNamesMax) {
			return AddResult::kFull;
		}
		hashes_[count_++] = h;
		return AddResult::kNew;
	}

	bool Has(const char* name) const { return name != nullptr && Find(Hash(name)); }
	std::size_t Count() const { return count_; }

private:
	static std::uint64_t Hash(const char* name) {
		std::uint64_t h = 1469598103934665603ull;
		for (const char* p = name; *p != '\0'; ++p) {
			const char c = (*p >= 'A' && *p <= 'Z') ? static_cast<char>(*p + ('a' - 'A')) : *p;
			h = (h ^ static_cast<unsigned char>(c)) * 1099511628211ull;
		}
		return h;
	}
	bool Find(std::uint64_t h) const {
		for (std::size_t i = 0; i < count_; ++i) {
			if (hashes_[i] == h) {
				return true;
			}
		}
		return false;
	}
	std::uint64_t hashes_[kNamesMax] = {};
	std::size_t count_ = 0;
};

struct Counts {
	std::uint64_t releases = 0;     // calls that came to the verdict
	std::uint64_t noDelete = 0;
	std::uint64_t noGroup = 0;
	std::uint64_t otherGroup = 0;
	std::uint64_t powerAttack = 0;  // a delete asked for a power attack entry
	std::uint64_t powerAtZero = 0;  // of them the last reference: the game would have deleted it
	std::uint64_t names = 0;        // distinct file names of those
	std::uint64_t again = 0;        // observe: such a name met again at a release (loaded again); keep: the kept entry met again
	std::uint64_t setFull = 0;
};

inline void Note(Counts& c, Verdict verdict, std::int32_t countBefore) {
	++c.releases;
	switch (verdict) {
		case Verdict::kNoDelete: ++c.noDelete; break;
		case Verdict::kNoGroup: ++c.noGroup; break;
		case Verdict::kOtherGroup: ++c.otherGroup; break;
		case Verdict::kPowerAttack:
			++c.powerAttack;
			c.powerAtZero += WouldDelete(countBefore) ? 1u : 0u;
			break;
	}
}

inline int FormatSummary(const Counts& c, Mode mode, char* out, std::size_t size) {
	const bool keep = mode == Mode::kKeep;
	return std::snprintf(out, size,
	                     "Route: power attack anim keep (%s) - since the start %llu releases of animation files: %llu power-attack deletes asked for (%llu of "
	                     "them the last reference), %llu other, %llu without a group, %llu without a delete; %llu file names%s; %llu %s%s",
	                     ModeName(mode), static_cast<unsigned long long>(c.releases), static_cast<unsigned long long>(c.powerAttack),
	                     static_cast<unsigned long long>(c.powerAtZero), static_cast<unsigned long long>(c.otherGroup), static_cast<unsigned long long>(c.noGroup),
	                     static_cast<unsigned long long>(c.noDelete), static_cast<unsigned long long>(c.names), keep ? " kept" : " seen",
	                     static_cast<unsigned long long>(c.again), keep ? "found again (a kept entry reused or released again)" : "loaded again after the game deleted them",
	                     c.setFull != 0 ? " (the name list was full)" : "");
}

}  // namespace obng::plugin::power_attack_anim_keep
