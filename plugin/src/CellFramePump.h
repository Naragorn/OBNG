#pragma once

#include <cstdint>

namespace obng::plugin::cell_pump {
using H = std::uint32_t;
using Byte = std::uint8_t;

// Steam 1.2.416, independently Main::OnIdle 0x0040D800 and
// IOManager::UpdateQueue 0x00433590 in PC1.2.1. The instruction before
// the call loads the IO manager. The next one compares a byte at 0x00B333B8.
// Engine Crash Fixes DeletionQueue also uses this call. Never write it.
// A different destination is fine. Only a pump reached with this exact
// continuation can acquire frame privileges.
constexpr H kPump = 0x00433590;  // __thiscall(io), no stack arguments
constexpr Byte kPumpBytes[] = {0x6A, 0xFF, 0x68, 0x90, 0xBF, 0x9A, 0x00};
constexpr H kCall = 0x0040D8D8;
constexpr H kReturn = kCall + 5;
constexpr Byte prefix[]{0x8B, 0x0D, 0x10, 0x3A, 0xB3, 0x00, 0xE8};
constexpr Byte suffix[]{0x38, 0x1D, 0xB8, 0x33, 0xB3, 0x00};
static_assert(sizeof(prefix) == 7 && sizeof(suffix) == 6);

template <class Verify>
bool Compatible(Verify verify) {
	return verify(kCall - 6, prefix, sizeof(prefix)) && verify(kReturn, suffix, sizeof(suffix));
}
}  // namespace obng::plugin::cell_pump
