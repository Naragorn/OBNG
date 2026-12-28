#pragma once

#include <array>
#include <bit>
#include <cstdint>
#include <cstring>

#include "SceneUpdateLogic.h"

namespace obng::engine::scene::bound_prefix {
using scene_update::Bound;

inline constexpr unsigned kLimit = 1024;
enum class Slot { Refuse, Equal, Loaded };
struct Key {
	std::uint32_t control, tolerance;
	bool operator==(const Key&) const = default;
};

inline bool Same(const Bound& a, const Bound& b) {
	return std::memcmp(&a, &b, sizeof(Bound)) == 0;
}

inline bool Usable(const Bound& b) {
	// Keep negative radii and nonfinite values on the original path.
	const auto bits = [](float x) { return std::bit_cast<std::uint32_t>(x); };
	const auto finite = [&](float x) { return (bits(x) & 0x7f800000u) != 0x7f800000u; };
	return bits(b.radius) < 0x7f800000u && finite(b.center[0]) && finite(b.center[1]) && finite(b.center[2]);
}

inline bool Empty(const Bound& b) {
	return (std::bit_cast<std::uint32_t>(b.radius) & 0x7fffffffu) == 0;
}

// One ordered fold. The index is the input position. The result at i
// depends only on the arithmetic environment, the result at i - 1 and
// that slot's live bound. Rejoin a saved suffix if the preceding result
// becomes bit-identical again. No handle or ownership survives the call.
class Memo {
public:
	template<class Port>
	bool Fold(Port& p, unsigned n, Key key, Bound& result) {
		if (!n || n > kLimit) return false;
		const unsigned previous = key == key_ ? count_ : 0;
		count_ = 0;
		Bound sum{};
		bool equal = true;
		for (unsigned i = 0; i < n; ++i) {
			Bound value;
			const auto* expected = equal && i < previous ? &input_[i] : nullptr;
			const Slot slot = p.Next(i, expected, value);
			if (slot == Slot::Refuse) return false;
			if (slot == Slot::Equal) continue;
			if (equal && i) sum = prefix_[i - 1];
			if (!Empty(value)) {
				if (!Usable(value)) return false;
				if (Empty(sum)) sum = value;
				else p.Merge(sum, value);
				if (!Usable(sum)) return false;
			}
			equal = i < previous && Same(prefix_[i], sum);
			input_[i] = value;
			prefix_[i] = sum;
		}
		key_ = key;
		count_ = n;
		// With no effective child, the old parent center survives.
		if (Empty(prefix_[n - 1])) return false;
		result = prefix_[n - 1];
		return true;
	}

private:
	std::array<Bound, kLimit> input_, prefix_;
	unsigned count_{};
	Key key_{};
};
}  // namespace obng::engine::scene::bound_prefix
