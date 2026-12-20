#pragma once

#include <cstddef>
#include <cstdint>
#include <cstdio>

namespace obng::plugin::timed {

// For each watched step retain both the global and selected subtree totals.
// The scope can occur many times. Its outermost invocation owns nested work.
template <std::size_t N>
struct ScopeCosts {
	using Ticks = unsigned long long;
	struct Row {
		Ticks calls{}, total{}, inside{}, inclusive{}, own{};
	};
	Row rows[N]{};
	unsigned nesting{};
	bool invalid{};

	void Begin(std::size_t index, std::size_t scope) {
		if (index == scope) ++nesting;
	}

	void End(std::size_t index, std::size_t scope, Ticks ticks, Ticks children) {
		auto& r = rows[index];
		++r.calls;
		r.total += ticks;
		if (children > ticks) invalid = true;
		if (nesting) {
			++r.inside;
			r.inclusive += ticks;
			if (children <= ticks) r.own += ticks - children;
			if (index == scope) --nesting;
		}
	}

	bool Format(char* buf, std::size_t size, Ticks end, Ticks perMs, const char* const* names, std::size_t count) const {
		if (count > N || !size || !perMs) return false;
		const int head = std::snprintf(buf, size, "Scoped %llu %llu %u", end, perMs, unsigned(invalid || nesting));
		if (head < 0 || static_cast<std::size_t>(head) >= size) return false;
		std::size_t used = head;
		for (std::size_t i = 0; i < count; ++i) {
			const auto& r = rows[i];
			if (!r.calls) continue;
			const int len = std::snprintf(buf + used, size - used, " %s=%llu/%llu/%llu/%llu/%llu",
			                              names[i], r.calls, r.total, r.inside, r.inclusive, r.own);
			if (len < 0 || static_cast<std::size_t>(len) >= size - used) return false;
			used += len;
		}
		return true;
	}
};

}  // namespace obng::plugin::timed
