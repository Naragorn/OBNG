#pragma once

// Class A stability guard. Preserve every complete PCM header for which
// both integer divisions in the original duration calculation are defined.
#include <cstddef>
#include <cstdint>

namespace obng::engine::sound::wav_guard {

struct Pcm {
	std::uint16_t tag, channels;
	std::uint32_t rate, bytesPerSecond;
	std::uint16_t align, bits;
};
static_assert(sizeof(Pcm) == 16 && offsetof(Pcm, tag) == 0);
static_assert(offsetof(Pcm, rate) == 4 && offsetof(Pcm, bits) == 14);

enum class Decision : std::uint8_t { Pass, Unsupported, Incomplete, ZeroWidth, ZeroRate };

constexpr Decision Inspect(std::int32_t count, const Pcm& pcm) {
	if (count != sizeof(Pcm)) return Decision::Incomplete;
	if (pcm.tag != 1) return Decision::Unsupported;
	if (pcm.bits < 8) return Decision::ZeroWidth;
	if (pcm.rate < 1000) return Decision::ZeroRate;
	return Decision::Pass;
}

constexpr bool Reject(Decision reason) {
	return reason != Decision::Pass && reason != Decision::Unsupported;
}

// The port owns the output slot and COM references. Clear the slot before
// Release can call back into the engine. A changed slot is no longer ours.
template <class Port>
inline bool Discard(Port& port, std::uint32_t slot, std::uint32_t buffer) {
	if (!slot || !buffer || port.Load(slot) != buffer) return false;
	port.Clear(slot);
	port.Release(buffer);
	return true;
}

}  // namespace obng::engine::sound::wav_guard
