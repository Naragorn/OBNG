#pragma once
#include <array>
#include <atomic>
#include <cstdint>
#include <span>

namespace obng::engine::stripcache {
using Id = std::uint32_t;
constexpr Id Missing = 0xffffffffu;
constexpr Id MaxStrips = 4096;
struct Key {
	Id data, lengths, points, revision;
	bool operator==(const Key&) const = default;
};

// Each finished strip contributes two more indices than triangles. Store
// exclusive triangle ends, never vertices, pointers or Havok result objects.
class Entry {
	Key key_{};
	Id size_ = 0, count_ = 0;
	std::array<std::uint16_t, MaxStrips> ends_{};

	bool Prepare(Key key, std::span<const std::uint16_t> lengths, Id count) {
		size_ = 0;
		Id sum = 0;
		for (Id i = 0; i < lengths.size(); ++i) {
			const auto len = lengths[i];
			if (len < 3) return false;
			sum += len - 2;
			if (sum > count) return false;
			ends_[i] = static_cast<std::uint16_t>(sum);
		}
		if (sum != count) return false;
		key_ = key;
		count_ = count;
		size_ = static_cast<Id>(lengths.size());
		return true;
	}

public:
	Id Find(Key key, std::span<const std::uint16_t> lengths, Id count, Id triangle) {
		if (triangle >= count || count > 65535 || lengths.empty() || lengths.size() > MaxStrips) return Missing;
		if ((key != key_ || lengths.size() != size_ || count != count_) && !Prepare(key, lengths, count))
			return Missing;
		Id first = 0, last = size_;
		while (first < last) {
			const Id mid = first + (last - first) / 2;
			if (triangle < ends_[mid]) last = mid;
			else first = mid + 1;
		}
		return triangle + 2 * first;
	}
};

// Physics can run on a different thread from plugin installation. A busy
// bucket costs one fallback to the game walk, never a wait or allocation.
class alignas(64) Slot {
	std::atomic<Id> revision_{};
	std::atomic_flag busy_{};
	Entry cache_;

public:
	void Invalidate() { revision_.fetch_add(1, std::memory_order_release); }

	Id Find(Id data, Id lengths, Id points, std::span<const std::uint16_t> runs, Id count, Id triangle) {
		if (busy_.test_and_set(std::memory_order_acquire)) return Missing;
		const auto version = revision_.load(std::memory_order_acquire);
		const auto answer = cache_.Find({data, lengths, points, version}, runs, count, triangle);
		busy_.clear(std::memory_order_release);
		return answer;
	}
};
}  // namespace obng::engine::stripcache
