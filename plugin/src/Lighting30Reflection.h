#pragma once

// BSShaderAccumulator::RegisterObject (0x007AD270) filters cached records at submission.
// Read in the PC 1.2.416 instructions and checked against tes4decomp's RegisterObject.
// TESWaterSystem::RenderWaterGroupStencil (0x0049BEF0) sets 0x00B42CE8 at 0x0049C4CC
// and clears it at 0x0049C809. RenderPassList (0x007AC9A0) tests the same flag
// and remaps the land passes. The normal view jumps straight to 0x007ADA44.
//
// The game omits its actor shadows (0x177..0x17A) in reflections. OBNG adds their
// Lighting30 equivalents (0x14E..0x151). Those replace the water clip plane with
// the shadow frustum (0x007FC536, 0x007FC752, 0x007FC7A2). Skip them here too.
// Changing the builder would leave the next view with the wrong cached list.

#include "Memory.h"

namespace obng::plugin::lighting30_reflection {

inline constexpr UInt32 kGuard = 0x007ADA04;
inline constexpr UInt32 kSite = 0x007ADA11;
inline constexpr UInt32 kSkip = 0x007ADA32;
inline constexpr UInt32 kKeep = 0x007ADA44;

// Verify the flag, zero-extension of the pass into ESI, bypass, whole filter and both exits.
inline constexpr UInt8 kExpected[] = {
    0x80, 0x3D, 0xE8, 0x2C, 0xB4, 0x00, 0x00, 0x0F, 0xB7, 0x75, 0x04, 0x74, 0x33,
    0x8D, 0x86, 0x98, 0xFE, 0xFF, 0xFF, 0x66, 0x3D, 0x12, 0x00, 0x77, 0x0E,
    0x66, 0x81, 0xFE, 0x6E, 0x01, 0x74, 0x07, 0x66, 0x81, 0xFE, 0x6F, 0x01, 0x75, 0x07,
    0x66, 0x81, 0xFE, 0x7B, 0x01, 0x75, 0x12, 0x85, 0xD2,
};
inline constexpr UInt8 kKeepBytes[] = {0x66, 0x81, 0xFE, 0x90, 0x01};

// Three unsigned range tests fit in the original 33 bytes. Each is
// lea eax,[esi-first] / cmp eax,last-first / jbe skip (last test: ja keep).
// Only EAX and flags change. Keep 0x16E and 0x16F and the original EAX on the keep path.
inline constexpr UInt8 kFilter[] = {
    0x8D, 0x86, 0x90, 0xFE, 0xFF, 0xFF, 0x83, 0xF8, 0x0B, 0x76, 0x16,  // 0x170..0x17B
    0x8D, 0x86, 0xB2, 0xFE, 0xFF, 0xFF, 0x83, 0xF8, 0x03, 0x76, 0x0B,  // 0x14E..0x151
    0x8D, 0x86, 0x98, 0xFE, 0xFF, 0xFF, 0x83, 0xF8, 0x05, 0x77, 0x12,  // 0x168..0x16D
};
static_assert(kGuard + sizeof(kExpected) == kSkip + 2);
static_assert(kSite + sizeof(kFilter) == kSkip);

inline bool Install() {
	return Verify(kGuard, kExpected, sizeof(kExpected)) && Verify(kKeep, kKeepBytes, sizeof(kKeepBytes)) &&
	       SafeWrite(kSite, kFilter, sizeof(kFilter));
}

}  // namespace obng::plugin::lighting30_reflection
