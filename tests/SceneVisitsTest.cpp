#include "engine/diagnostics/SceneVisits.h"

#include <cassert>
#include <cstdint>

namespace scene = obng::engine::diagnostics;

int main() {
	using scene::Visit;
	scene::SceneVisits<std::uint32_t, 4, std::uint8_t> small;
	for (unsigned frame = 0; frame < 513; ++frame) {
		small.Reset();
		for (unsigned key = 1; key <= 4; ++key) {
			assert(small.Add(key * 64, 1) == Visit::Local);
			assert(small.Add(key * 64, 1) == Visit::Local);
		}
		assert(small.Add(320, 2) == Visit::Overflow);
		assert(small.Add(64, 2) == Visit::OtherRoot);
		assert(small.Add(64, 2) == Visit::Local);
		assert(small.Add(0, 3) == Visit::Overflow);
	}
	static scene::SceneVisits<std::uint64_t> large;
	for (unsigned frame = 0; frame < 2; ++frame) {
		large.Reset();
		for (unsigned i = 0; i < 11208; ++i) {
			const auto key = (std::uint64_t{1} << 40) + i * 512;
			assert(large.Add(key, 1) == Visit::Local);
			assert(large.Add(key, 2) == Visit::OtherRoot);
		}
	}
}
