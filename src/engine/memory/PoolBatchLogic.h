#pragma once

// Class B. Delay only consecutive, ascending, one-page decommits
// inside one pool. Flush before the next request or the lock release.
// No links, data pages or allocation sites are touched here.
#include <cstdint>

namespace obng::engine::memory::pool_batch {
using Handle = std::uint32_t;
inline constexpr Handle kPage = 4096;
inline constexpr Handle kDecommit = 0x4000;

struct Counts {
	std::uint32_t pages{}, singles{}, ranges{}, calls{}, refused{}, retries{}, failed{};
	void Add(const Counts& c) {
		pages += c.pages;
		singles += c.singles;
		ranges += c.ranges;
		calls += c.calls;
		refused += c.refused;
		retries += c.retries;
		failed += c.failed;
	}
};

struct Pending {
	Handle base, pages;
	Handle first{}, bytes{};
	Counts counts{};

	bool Eligible(Handle start, Handle size, Handle type) const {
		if (size != kPage || type != kDecommit || !base || ((start | base) & (kPage-1))) return false;
		const auto page = base / kPage;
		return pages <= (1u << 20) - page && start >= base && (start-base)/kPage < pages;
	}

	template<class Port>
	bool Issue(Port& port, Handle address, Handle length, Handle type) {
		++counts.calls;
		return port(address, length, type);
	}

	template<class Port>
	void Flush(Port& port) {
		const auto start = first;
		const auto size = bytes;
		if (!size) return;
		bytes = first = 0;
		if (size == kPage) ++counts.singles;
		else ++counts.ranges;
		if (Issue(port, start, size, kDecommit)) return;
		if (size == kPage) {
			++counts.failed;
			return;
		}
		// Decommitting an already reserved page is allowed. A failed
		// range falls back to the original requests in original order.
		++counts.retries;
		for (Handle offset = 0; offset < size; offset += kPage) {
			if (!Issue(port, start+offset, kPage, kDecommit)) ++counts.failed;
		}
	}

	template<class Port>
	bool Push(Port& port, Handle start, Handle size, Handle type) {
		if (!Eligible(start, size, type)) {
			Flush(port);
			++counts.refused;
			const bool ok = Issue(port, start, size, type);
			if (!ok) ++counts.failed;
			return ok;
		}
		++counts.pages;
		if (bytes && start-first != bytes) Flush(port);
		if (!bytes) first = start;
		bytes += kPage;
		return true;  // 0x004026F8 discards the return value.
	}
};
}  // namespace obng::engine::memory::pool_batch
