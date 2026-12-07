#pragma once
// What the dangling-pointer fixes share ([Fix] TrapListener, InventoryScriptWalk, HorseFade, RiderBlend): the mode
// read from the INI and which of a kind's cases get a full log line. Plain values only (64-bit clean, no Windows).
//
//   0 off: no patch is installed.
//   1 log: each case the fix would have mended gets a line; the game goes on exactly as it would without OBNG
//     (to learn whether and how often a case happens).
//   2 fix: the case is mended, and still logged, rate-limited.
//
// The four fixes come from OblivionPerfFix (knowledge/remastered-perf-fix-prior-art.md, items 9 - 12); each one's
// logic header says what was read and where the pointer is born.

#include <cstddef>
#include <cstdint>

namespace obng::plugin::crash_fix {

enum class Mode { kOff, kLog, kFix };

constexpr Mode ModeFromIni(int value) { return value == 1 ? Mode::kLog : value == 2 ? Mode::kFix : Mode::kOff; }

constexpr const char* ModeName(Mode mode) { return mode == Mode::kLog ? "log only" : mode == Mode::kFix ? "fixed" : "off"; }

// The cases of a kind that get a full line: the first kFullLines, then the 16th, 32nd, 64th ... (n counts from 1).
// A case that happens every frame then costs a line a doubling, not a line a frame; the summary has the counts.
constexpr std::uint64_t kFullLines = 8;

constexpr bool Logs(std::uint64_t n) { return n != 0 && (n <= kFullLines || (n & (n - 1)) == 0); }

// A set of engine objects as 32-bit handles, kept from their construction (or first sighting) to their destruction,
// so a fix can reach every live one. Fixed room, no allocation; beyond the room an object is counted, not kept.
// Not locked: the caller holds its lock around every call.
template <std::size_t N>
class HandleSet {
public:
	static constexpr std::size_t kCapacity = N;

	// False when the handle could not be kept (null, or no room); a second add of the same handle keeps one.
	bool Add(std::uint32_t handle) {
		if (handle == 0) {
			return false;
		}
		for (std::size_t i = 0; i < count_; ++i) {
			if (items_[i] == handle) {
				return true;
			}
		}
		if (count_ == N) {
			++overflow_;
			return false;
		}
		items_[count_++] = handle;
		return true;
	}

	// False when the handle was not kept.
	bool Remove(std::uint32_t handle) {
		for (std::size_t i = 0; i < count_; ++i) {
			if (items_[i] == handle) {
				items_[i] = items_[--count_];
				return true;
			}
		}
		return false;
	}

	// Copies the kept handles into `out` (at most `capacity`); returns how many.
	std::size_t Snapshot(std::uint32_t* out, std::size_t capacity) const {
		const std::size_t n = count_ < capacity ? count_ : capacity;
		for (std::size_t i = 0; i < n; ++i) {
			out[i] = items_[i];
		}
		return n;
	}

	std::size_t Count() const { return count_; }
	std::uint64_t Overflow() const { return overflow_; }

private:
	std::uint32_t items_[N] = {};
	std::size_t count_ = 0;
	std::uint64_t overflow_ = 0;
};

}  // namespace obng::plugin::crash_fix
