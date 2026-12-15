#pragma once
// [Route] EquipReloadOnce: inside one equip the second, redundant reload of an actor's animation targets is left
// out - the decisions over plain values (the plugin's EquipReloadOnce.cpp).
//
// Read 2026-12-15 (knowledge/equip-animation-reload.md): Actor::AddWornItem 0x005F3140, for a weapon put on an
// actor whose current weapon is a bow, unequips the bow - TESObjectREFR::RemoveWeapon 0x004DC5B0 ends with
// Actor::ReloadTargets(false) - and then calls ReloadTargets(false) itself. Animation::ReloadTargets 0x00473200
// clears the animation's groups, refills the object palette from the scene graph and binds every sequence again
// (ValidateTargetsFromPalette, ResolveTransformInterpolators); nothing in it reads anything but the animation
// object, its controller manager's sequences and the palette's scene.
//
// Measured 2026-12-15 (run obng-profile-ic-waterfront-quiet/20261215-121201): a guard has 290 sequences, one reload
// is 3.3 - 3.8 ms, the two of a switch from bow to sword 6.6 - 7.2 ms in one frame.
//
// The route keeps, for each animation reloaded inside an AddWornItem call, a print of what the reload works on, taken
// right after it: the animation object's own bytes, the manager's sequence pointers and every object of the
// palette's scene with its name. A further reload(false) of the same animation inside the same call whose print,
// taken right before it, is the same would bind the same sequences to the same objects and reset the same fields to
// the values they hold - it is left out. Anything that moved in between (an object added or taken off, a sequence
// added, a group started) changes the print and the reload runs.
// Class B: a computation left out, not a different one. 64-bit clean: objects as 32-bit handles behind the caller's
// reads.
#include <cstddef>
#include <cstdint>

namespace obng::engine::animation::equip_reload_once {

// What OBNG runs with when OBNG.ini has no key.
constexpr int Shipped() {
	return 0;
}

// 1 leaves the redundant reload out; 2 checks in the game: every reload runs, and for each one the route would have
// left out the print after it is compared with the print before it (a redundant reload changes neither).
enum class Mode { Off, Route, Check };

constexpr Mode ModeOf(int ini) {
	return ini == 1 ? Mode::Route : ini == 2 ? Mode::Check : Mode::Off;
}

// A running hash (FNV-1a, 64 bit) over what a reload works on, and how many scene objects went into it.
struct Print {
	std::uint64_t hash = 14695981039346656037ull;
	std::uint32_t objects = 0;
	std::uint32_t sequences = 0;
};

constexpr bool Same(const Print& a, const Print& b) {
	return a.hash == b.hash && a.objects == b.objects && a.sequences == b.sequences;
}

constexpr void MixByte(Print& print, std::uint8_t byte) {
	print.hash = (print.hash ^ byte) * 1099511628211ull;
}

constexpr void MixWord(Print& print, std::uint32_t value) {
	for (int shift = 0; shift < 32; shift += 8) {
		MixByte(print, static_cast<std::uint8_t>(value >> shift));
	}
}

// The animation object's own bytes.
inline void MixBytes(Print& print, const std::uint8_t* bytes, std::size_t count) {
	for (std::size_t i = 0; i < count; ++i) {
		MixByte(print, bytes[i]);
	}
}

// One sequence of the controller manager's array (an empty slot is 0).
constexpr void MixSequence(Print& print, std::uint32_t sequence) {
	MixWord(print, sequence);
	++print.sequences;
}

constexpr std::size_t kNameAtMost = 96;

// One object of the palette's scene, in the order the palette's fill walks it: the object, and its name as the
// palette would key it (null: the fill leaves the object out, the walk still goes into its children).
constexpr void MixObject(Print& print, std::uint32_t object, const char* name) {
	MixWord(print, object);
	if (name == nullptr) {
		MixByte(print, 0xFF);
	} else {
		for (std::size_t i = 0; i < kNameAtMost && name[i] != '\0'; ++i) {
			MixByte(print, static_cast<std::uint8_t>(name[i]));
		}
		MixByte(print, 0);
	}
	++print.objects;
}

// One thread's AddWornItem in progress (they nest: an unequip inside may equip): the animations reloaded in it so far,
// each with the print taken right after its last reload(false).
constexpr std::size_t kKeptAtMost = 4;  // an actor's, the player's two, a horse's

struct Kept {
	std::uint32_t animation = 0;
	Print print;
};

struct Scope {
	unsigned depth = 0;
	std::size_t count = 0;
	Kept kept[kKeptAtMost] = {};
};

// The outermost call's begin and end forget everything: a print is only good inside the call that took it.
constexpr void Begin(Scope& scope) {
	if (scope.depth == 0) {
		scope.count = 0;
	}
	++scope.depth;
}

constexpr void End(Scope& scope) {
	if (scope.depth != 0) {
		--scope.depth;
	}
	if (scope.depth == 0) {
		scope.count = 0;
	}
}

enum class Step { Run, LeaveOut };

// A reload is asked for. `storing` is ReloadTargets' argument: true stores the targets anew (another computation,
// never left out). `readable` says the print before the reload could be taken.
constexpr Step StepOf(const Scope& scope, std::uint32_t animation, bool storing, bool readable, const Print& before) {
	if (scope.depth == 0 || storing || !readable || animation == 0) {
		return Step::Run;
	}
	for (std::size_t i = 0; i < scope.count; ++i) {
		if (scope.kept[i].animation == animation) {
			return Same(scope.kept[i].print, before) ? Step::LeaveOut : Step::Run;
		}
	}
	return Step::Run;
}

// A reload ran. Its print after it is kept for the animation (replacing an older one); a reload that stored the
// targets, or one whose print could not be taken, takes the animation's kept print away.
constexpr void Ran(Scope& scope, std::uint32_t animation, bool storing, bool readable, const Print& after) {
	if (scope.depth == 0 || animation == 0) {
		return;
	}
	std::size_t at = scope.count;
	for (std::size_t i = 0; i < scope.count; ++i) {
		if (scope.kept[i].animation == animation) {
			at = i;
			break;
		}
	}
	if (storing || !readable) {
		if (at < scope.count) {
			scope.kept[at] = scope.kept[scope.count - 1];
			--scope.count;
		}
		return;
	}
	if (at == scope.count) {
		if (scope.count == kKeptAtMost) {
			return;  // a fifth animation in one equip: not kept, so its next reload runs
		}
		++scope.count;
	}
	scope.kept[at].animation = animation;
	scope.kept[at].print = after;
}

}  // namespace obng::engine::animation::equip_reload_once
