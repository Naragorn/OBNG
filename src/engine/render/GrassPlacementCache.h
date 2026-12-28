#pragma once

// A patch is a value. No LAND, scene node, game array or texture pointer survives the call.
#include <array>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <type_traits>

namespace obng::engine::render::grass_cache {

using Word = std::uint32_t;
struct Point { float x, y, z; };
using Density = std::array<float, 9>;
constexpr Word kBlades = 64;

struct Key {
	Word land, kind, seed;
	std::int32_t cellX, cellY;
	Word quadrant, evaluation, minimum;
	Point origin;
	float spacing;
	Word lighting, slopeFit, waterRule, waterLimit;
	float waterLevel;
	Word minSlope, maxSlope;
	Density density;
};

struct Patch {
	Key key;
	Density after;
	Word count;
	Point positions[kBlades];
	float shades[kBlades];
};
static_assert(sizeof(Point) == 12 && sizeof(Key) == 112 && sizeof(Patch) == 1176);
static_assert(std::is_trivially_copyable_v<Patch>);

inline bool Same(const Key& a, const Key& b) {
	return std::memcmp(&a, &b, sizeof(a)) == 0;
}

inline bool Finite(const Density& values) {
	for (float value : values)
		if (!(value >= 0 && value <= 65535)) return false;
	return true;
}

inline bool PointInWorld(Point p) {
	return std::abs(p.x) < 1.e7f && std::abs(p.y) < 1.e7f && std::abs(p.z) < 1.e7f;
}

inline bool Eligible(const Key& key) {
	return key.land && key.land < 0xff000000 && key.kind && key.quadrant < 4 &&
	       (key.evaluation == 1 || key.evaluation == 2 || key.evaluation == 4 || key.evaluation == 8) &&
	       key.minimum && key.spacing > 0 && key.spacing <= 2048 && PointInWorld(key.origin) &&
	       std::isfinite(key.waterLevel) && Finite(key.density);
}

// A failed density roll is not evidence that the grass can never grow here.
inline bool Valid(const Patch& p) {
	if (!p.count || p.count > kBlades || !Eligible(p.key) || !Finite(p.after)) return false;
	const float reach = float(256 * p.key.evaluation) + p.key.spacing + 2;
	for (Word i = 0; i < p.count; ++i) {
		const auto& v = p.positions[i];
		if (!PointInWorld(v) || std::abs(v.x - p.key.origin.x) > reach || std::abs(v.y - p.key.origin.y) > reach ||
		    !(p.shades[i] >= 0 && p.shades[i] <= 2)) return false;
	}
	return true;
}

inline Word BucketHash(const Key& key) {
	Word h = key.land ^ (key.kind * 0x9e3779b9u) ^ key.seed;
	h = (h ^ (h >> 16)) * 0x7feb352du;
	h = (h ^ (h >> 15)) * 0x846ca68bu;
	return h ^ (h >> 16);
}

inline void Copy(Patch& to, const Patch& from) {
	to.key = from.key;
	to.after = from.after;
	to.count = from.count;
	std::memcpy(to.positions, from.positions, from.count * sizeof(Point));
	std::memcpy(to.shades, from.shades, from.count * sizeof(float));
}

// Replay only a validated cache hit. Restore the caller's grid before it can observe the submission.
template<class Submit>
void Replay(const Patch& patch, float* density, Submit submit) {
	std::memcpy(density, patch.after.data(), sizeof(Density));
	submit(patch.positions, patch.shades, patch.count);
}

// The game never waits for the snapshot writer. Contention costs a normal build.
template<Word Sets = 2048, Word Ways = 4>
class Table {
	static_assert(Sets && !(Sets & (Sets - 1)) && Ways);
	struct Bucket {
		std::atomic_flag busy = ATOMIC_FLAG_INIT;
		Word used = 0, hand = 0;
		Patch patches[Ways];
	};
	Bucket buckets[Sets];

public:
	static constexpr Word capacity = Sets * Ways;
	bool Find(const Key& key, Patch& result) {
		Bucket& b = buckets[BucketHash(key) & (Sets - 1)];
		if (b.busy.test_and_set(std::memory_order_acquire)) return false;
		bool found = false;
		for (Word i = 0; i < b.used; ++i) {
			if (!Same(key, b.patches[i].key)) continue;
			Copy(result, b.patches[i]);
			found = true;
			break;
		}
		b.busy.clear(std::memory_order_release);
		return found;
	}

	bool Keep(const Patch& patch) {
		if (!Valid(patch)) return false;
		Bucket& b = buckets[BucketHash(patch.key) & (Sets - 1)];
		if (b.busy.test_and_set(std::memory_order_acquire)) return false;
		for (Word i = 0; i < b.used; ++i) {
			if (Same(b.patches[i].key, patch.key)) {
				b.busy.clear(std::memory_order_release);
				return false;
			}
		}
		Copy(b.patches[b.hand], patch);
		if (b.used < Ways) ++b.used;
		b.hand = (b.hand + 1) % Ways;
		b.busy.clear(std::memory_order_release);
		return true;
	}

	// Worker only. Copy under the guard, release before any checksum or file operation.
	template<class Write>
	bool Snapshot(Write write) {
		Patch batch[Ways];
		for (auto& b : buckets) {
			if (b.busy.test_and_set(std::memory_order_acquire)) return false;
			const Word n = b.used;
			for (Word i = 0; i < n; ++i) Copy(batch[i], b.patches[(b.hand + Ways - n + i) % Ways]);
			b.busy.clear(std::memory_order_release);
			for (Word i = 0; i < n; ++i)
				if (!write(batch[i])) return false;
		}
		return true;
	}
};

}  // namespace obng::engine::render::grass_cache
