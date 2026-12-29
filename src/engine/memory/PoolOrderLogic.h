#pragma once

// Class A. Order exactly the free blocks in a pool by unsigned address.
// Build a read-only index first. No links are written on a refused input.
// The caller owns a single workspace for the duration of a locked purge.
#include <algorithm>
#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>

namespace obng::engine::memory::pool_order {

using Handle = std::uint32_t;
inline constexpr unsigned kPage = 4096;
inline constexpr unsigned kMaxPages = 16384;  // 64 MiB reservation per pool
inline constexpr unsigned kWords = 65536;
inline constexpr unsigned kMinimum = 64;

struct Pool {
	Handle base;
	std::uint32_t pages;
	std::uint32_t step;
	std::uint32_t count;
};

struct Links {
	Handle previous;
	Handle next;
};
static_assert(sizeof(Links) == 8 && offsetof(Links, next) == 4);

enum class Status { Ready, Small, Shape, Chain, Capacity };

struct Workspace {
	// Only pages seen in the input get words. Each row begins at a
	// 16-bit word index. Stale rows are unreachable after clearing present.
	std::array<std::uint32_t, kMaxPages / 32> present;
	std::array<std::uint16_t, kMaxPages> row;
	std::array<std::uint32_t, kWords> bits;
};
static_assert(sizeof(Workspace) == 296960);

struct Index {
	Pool pool;
	unsigned groups;
	unsigned perPage;
	unsigned words;
	unsigned multiplier;

	explicit Index(Pool shape) : pool(shape), groups(0), perPage(0), words(0), multiplier(0) {}

	Status Begin(Workspace& w) {
		if (pool.count < kMinimum) return Status::Small;
		if (!pool.base || (pool.base & (kPage-1)) || !pool.pages || pool.pages > kMaxPages ||
		    (pool.base >> 12) + pool.pages > (1u << 20) ||
		    pool.step < sizeof(Links) || pool.step > kPage || (pool.step & 3)) return Status::Shape;
		perPage = kPage / pool.step;
		if (pool.count > pool.pages * perPage) return Status::Shape;
		words = (perPage + 31) / 32;
		groups = (pool.pages + 31) / 32;
		multiplier = (65536u + pool.step-1) / pool.step;
		std::fill_n(w.present.begin(), groups, 0u);
		return Status::Ready;
	}

	template<class Port>
	Status Build(Workspace& w, const Port& input, Handle head) {
		const auto status = Begin(w);
		if (status != Status::Ready) return status;
		unsigned used = 0;
		Handle item = head;
		for (unsigned n = 0; n != pool.count; ++n) {
			const auto offset = item - pool.base;
			const auto page = offset >> 12;
			if (page >= pool.pages) return Status::Chain;
			const auto local = offset & (kPage-1);
			// Rounding up the reciprocal overestimates by less than
			// 4096 / 65536. Every exact multiple gives its original
			// quotient. The reverse multiply rejects all nonmultiples.
			const auto slot = (local * multiplier) >> 16;
			if (slot >= perPage || slot * pool.step != local) return Status::Chain;
			auto& present = w.present[page >> 5];
			const auto mask = 1u << (page & 31);
			if (!(present & mask)) {
				if (!input.Committed(page)) return Status::Chain;
				if (used + words > w.bits.size()) return Status::Capacity;
				present |= mask;
				w.row[page] = static_cast<std::uint16_t>(used);
				std::fill_n(w.bits.begin() + used, words, 0u);
				used += words;
			}
			const auto bit = 1u << (slot & 31);
			auto& word = w.bits[w.row[page] + (slot >> 5)];
			if (word & bit) return Status::Chain;  // cycle
			word |= bit;
			item = input.Next(item);
		}
		return item == 0 ? Status::Ready : Status::Chain;
	}

	// Emit both links of a block together when its successor is known.
	template<class Write>
	Handle Ordered(const Workspace& w, Write write) const {
		Handle first = 0, prior = 0, last = 0;
		for (unsigned g = 0; g != groups; ++g) {
			for (auto pages = w.present[g]; pages; pages &= pages-1) {
				const auto page = g * 32 + std::countr_zero(pages);
				const Handle base = pool.base + page * kPage;
				const auto row = w.row[page];
				for (unsigned j = 0; j != words; ++j) {
					for (auto slots = w.bits[row+j]; slots; slots &= slots-1) {
						const Handle item = base + (j * 32 + std::countr_zero(slots)) * pool.step;
						if (last) write(last, Links{prior, item});
						else first = item;
						prior = last;
						last = item;
					}
				}
			}
		}
		if (last) write(last, Links{prior, 0});
		return first;
	}

	template<class Port>
	bool Same(const Workspace& w, const Port& original, Handle first) const {
		bool same = true;
		const Handle head = Ordered(w, [&](Handle item, Links want) {
			const Links got = original.Read(item);
			same &= got.previous == want.previous && got.next == want.next;
		});
		return same && head == first;
	}
};

}  // namespace obng::engine::memory::pool_order
