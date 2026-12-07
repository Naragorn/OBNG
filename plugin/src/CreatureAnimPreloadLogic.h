#pragma once
// [Route] CreatureAnimPreload: the files of a returning creature's animation folder are queued with the creature,
// as they were for the first of its kind - the decisions over plain values (CreatureAnimPreload.cpp is the caller).
//
// Read 2026-12-07 (bytes of Oblivion.exe.Backup, md5 cdd2f0c5eff198d4f26b7b5b54ce4930, and tes4decomp
// TESShared/ModelLoader.cpp:3605 / :4195): QueuedCreature::QueueModels 0x0043DD80 calls
// ModelLoader::QueueAnimations 0x0043D000 (__thiscall(loader), RET 0x18, six arguments: the TESModel, the priority,
// the parent task, the reference, abCreature = 1, abForceAnimationLoad = 0) with the call at 0x0043DDC0. For a
// reference that is alive the function queues the creature's folder of KF files only when
// (the model map does not hold the skeleton and the model's leaf starts with "Skeleton") || abForceAnimationLoad.
// So the second horse, or any creature of a kind seen before, queues nothing: its files are read on the main thread
// at its animation set up (0x00439FF0, one miss after the other). A dead reference takes the Idle / Death branch,
// which does not look at the flag.
//
// The route passes abForce = 1 for exactly the call the game leaves out - alive, a skeleton by its leaf, already in
// the model map - so the files are queued as they were the first time. Nothing else changes: a model that is no
// skeleton by its leaf is still never queued, as before. Files already loaded cost a map look up and a task object
// without a read (tes4decomp QueueKF 0x0043B840 and QueuedKF::Run 0x00439940: the KF map is asked first).
//
//   0 off: nothing patched.   1 observe: the call is the game's own, counted by kind.
//   2 force: the flag is 1 for a returning creature.
// Class B: the queue's content is different on purpose; the files are the ones the first sight queues anyway.
// 64-bit clean: no engine pointer here.

#include <cstddef>
#include <cstdint>
#include <cstdio>

namespace obng::plugin::creature_anim_preload {

enum class Mode { kOff, kObserve, kForce };

constexpr Mode ModeFromIni(int value) {
	return value == 1 ? Mode::kObserve : value == 2 ? Mode::kForce : Mode::kOff;
}

constexpr const char* ModeName(Mode mode) {
	return mode == Mode::kObserve ? "observe" : mode == Mode::kForce ? "force" : "off";
}

constexpr std::uint32_t kQueueModels = 0x0043DD80;
constexpr std::uint32_t kQueueAnimations = 0x0043D000;
constexpr std::uint32_t kCallSite = 0x0043DDC0;  // E8 3B F2 FF FF: call 0x0043D000, inside 0x0043DD80 (offset 0x40)
constexpr std::size_t kCallSiteLength = 5;

// The five bytes of the game's call at the site.
inline void CallSiteBytes(unsigned char out[5]) {
	const std::uint32_t distance = kQueueAnimations - (kCallSite + 5);
	out[0] = 0xE8;
	out[1] = static_cast<unsigned char>(distance);
	out[2] = static_cast<unsigned char>(distance >> 8);
	out[3] = static_cast<unsigned char>(distance >> 16);
	out[4] = static_cast<unsigned char>(distance >> 24);
}

// _strnicmp(after the last backslash, "Skeleton", 8) == 0, false without a backslash, as the game tests it.
inline bool LeafIsSkeleton(const char* path) {
	if (path == nullptr) {
		return false;
	}
	const char* slash = nullptr;
	for (const char* p = path; *p != '\0'; ++p) {
		slash = *p == '\\' ? p : slash;
	}
	if (slash == nullptr) {
		return false;
	}
	const char word[] = "skeleton";
	for (std::size_t i = 0; i < 8; ++i) {
		const char c = slash[1 + i];
		if (c == '\0') {
			return false;
		}
		const char lower = (c >= 'A' && c <= 'Z') ? static_cast<char>(c + ('a' - 'A')) : c;
		if (lower != word[i]) {
			return false;
		}
	}
	return true;
}

struct Query {
	bool dead = false;            // the reference is dead (vtable +0x198 with 0)
	bool creature = false;        // abCreature
	bool force = false;           // abForceAnimationLoad as the caller gave it
	bool leafIsSkeleton = false;  // LeafIsSkeleton(the model's path)
	bool cached = false;          // the model map holds the path
};

enum class Kind { kNotCreature, kDead, kForcedByCaller, kNoSkeletonLeaf, kFirstSight, kReturning };

inline Kind Classify(const Query& q) {
	if (!q.creature) {
		return Kind::kNotCreature;
	}
	if (q.dead) {
		return Kind::kDead;
	}
	if (q.force) {
		return Kind::kForcedByCaller;
	}
	if (!q.leafIsSkeleton) {
		return Kind::kNoSkeletonLeaf;
	}
	return q.cached ? Kind::kReturning : Kind::kFirstSight;
}

// The value the call carries for abForceAnimationLoad.
inline std::uint32_t ForceArgument(Mode mode, Kind kind, bool gameForce) {
	return (mode == Mode::kForce && kind == Kind::kReturning) || gameForce ? 1u : 0u;
}

struct Counts {
	std::uint64_t calls = 0;
	std::uint64_t notCreature = 0;
	std::uint64_t dead = 0;
	std::uint64_t forcedByCaller = 0;
	std::uint64_t noSkeletonLeaf = 0;
	std::uint64_t firstSight = 0;
	std::uint64_t returning = 0;  // the game queues nothing for these
	std::uint64_t forced = 0;     // of them with the flag put in
};

inline void Note(Counts& c, Kind kind, bool forcedHere) {
	++c.calls;
	switch (kind) {
		case Kind::kNotCreature: ++c.notCreature; break;
		case Kind::kDead: ++c.dead; break;
		case Kind::kForcedByCaller: ++c.forcedByCaller; break;
		case Kind::kNoSkeletonLeaf: ++c.noSkeletonLeaf; break;
		case Kind::kFirstSight: ++c.firstSight; break;
		case Kind::kReturning:
			++c.returning;
			c.forced += forcedHere ? 1u : 0u;
			break;
	}
}

inline int FormatSummary(const Counts& c, Mode mode, char* out, std::size_t size) {
	return std::snprintf(out, size,
	                     "Route: creature anim preload (%s) - since the start %llu creature queues: %llu first sight (the game queues the animation files), %llu "
	                     "returning (skeleton already loaded: the game queues none; %llu forced), %llu dead, %llu without a skeleton leaf, %llu forced by the caller",
	                     ModeName(mode), static_cast<unsigned long long>(c.calls), static_cast<unsigned long long>(c.firstSight),
	                     static_cast<unsigned long long>(c.returning), static_cast<unsigned long long>(c.forced), static_cast<unsigned long long>(c.dead),
	                     static_cast<unsigned long long>(c.noSkeletonLeaf), static_cast<unsigned long long>(c.forcedByCaller));
}

}  // namespace obng::plugin::creature_anim_preload
