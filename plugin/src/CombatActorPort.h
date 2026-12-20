#pragma once

#include <cstdint>

namespace obng::plugin {
struct CombatActorId {
	std::uint32_t ref, base;
};

// Classic-only diagnostic port. Offsets from ActorCensus.cpp, checked against
// xOBSE GameForms.h and GameObjects.h. Never retain or log engine addresses.
static_assert(sizeof(CombatActorId) == 8);

template<class Read>
CombatActorId ReadClassicActor(std::uint32_t ref, Read word) {
	if (!ref) return {};
	const auto base = word(ref + 0x1C);
	return {word(ref + 0x0C), base ? word(base + 0x0C) : 0u};
}

}  // namespace obng::plugin
