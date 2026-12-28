#pragma once

// The first touches in NiNode::UpdateSelectedDownwardPass (0x0070A190).
// Only request cache lines. Selection, calls and the bound fold stay live.
#include <cstdint>

namespace obng::engine::scene::selected_prefetch {

using Handle = std::uint32_t;
constexpr std::uint32_t kMaxSlots = 512;

constexpr bool Allowed(std::uint32_t mode, std::uint32_t limit) {
	return (mode == 1 || mode == 2) && limit != 0 && limit <= kMaxSlots;
}

struct Slots {
	Handle data;
	std::uint32_t size;
	bool operator==(const Slots&) const = default;
};

struct Check {
	std::uint32_t slots{};
	std::uint32_t changes{};
};

template<bool Verify, class Port>
inline Check Warm(Port& port, Handle node, std::uint32_t limit) {
	const Slots view = port.Children(node);
	if (!view.data || view.size < 2) return {};
	const auto end = view.size < limit ? view.size : limit;
	Check result{end, 0};
	for (std::uint32_t i = 0; i < end; ++i) {
		const Handle child = port.Child(view.data, i);
		if (child) port.Ask(child);
		if constexpr (Verify) result.changes += port.Child(view.data, i) != child;
	}
	if constexpr (Verify) result.changes += !(port.Children(node) == view);
	return result;
}

}  // namespace obng::engine::scene::selected_prefetch
