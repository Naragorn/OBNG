#pragma once

// [Fix] WaterReflectionMapSize: how many texels a side the water's reflection
// is rendered with. The game makes the texture on the first run of its
// reflection pass 0x0049BEF0, square, with the size as an immediate:
//   0049BFAC 6A 00           push 0
//   0049BFAE 68 00 01 00 00  push 0x100
//   0049BFB3 50              push eax      ; the renderer
//   0049BFB4 E8 67 64 32 00  call 0x007C2420
// read in the EXE; OBVR (WaterReflectionMapSize) and Oblivion Reloaded
// (ReflectionMapSize) write the same immediate at 0x0049BFAF.
//
// A map larger than the screen gets a depth buffer of its own: the target's
// constructor 0x007D6BD0 takes the shared one only when it is large enough.

#include <cstdint>
#include <cstring>

namespace obng::plugin::water_map {

constexpr std::uint32_t kSite = 0x0049BFAC;
constexpr std::uint32_t kSizeAt = 0x0049BFAF;
constexpr std::uint8_t kSiteBytes[] = {0x6A, 0x00, 0x68, 0x00, 0x01, 0x00, 0x00, 0x50, 0xE8, 0x67, 0x64, 0x32, 0x00};
constexpr std::uint32_t kSizeOffset = kSizeAt - kSite;

constexpr std::uint32_t kEngineSize = 256;
constexpr std::uint32_t kLargestSize = 4096;
constexpr std::uint32_t kDefaultSize = 1024;

enum class Action : std::uint8_t {
	kKeep,         // 0 or 256: the game's own
	kPatch,        // the immediate is replaced
	kNotASize,     // not a power of two from 256 to 4096
	kOthersSize,   // another plugin has set a size: its setting counts
	kUnknownCode,  // the code around the size is not the game's
};

constexpr bool IsSize(std::uint32_t size) {
	return size >= kEngineSize && size <= kLargestSize && (size & (size - 1)) == 0;
}

// `site`: the bytes at kSite as they are when every plugin has loaded.
inline Action Decide(std::uint32_t wanted, const std::uint8_t (&site)[sizeof(kSiteBytes)]) {
	if (wanted == 0 || wanted == kEngineSize) {
		return Action::kKeep;
	}
	if (!IsSize(wanted)) {
		return Action::kNotASize;
	}
	constexpr std::uint32_t kAfter = kSizeOffset + 4;
	if (std::memcmp(site, kSiteBytes, kSizeOffset) != 0 || std::memcmp(site + kAfter, kSiteBytes + kAfter, sizeof(kSiteBytes) - kAfter) != 0) {
		return Action::kUnknownCode;
	}
	return std::memcmp(site + kSizeOffset, kSiteBytes + kSizeOffset, 4) == 0 ? Action::kPatch : Action::kOthersSize;
}

}  // namespace obng::plugin::water_map
