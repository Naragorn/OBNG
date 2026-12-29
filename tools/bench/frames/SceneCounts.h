#pragma once

// Read-only harness observer. No render hooks or device queries.
// Steam 1.2.0416, independently BSShaderAccumulator.cpp in PC1.2.1.
// Main::Swap 0x0040D4D0 clears these at 0x0040D4F3. RegisterObject
// 0x007AD270 and RenderPassList 0x007AC9A0 increment the two pairs.
#include <cstddef>
#include <cstdint>

namespace obng::bench::scene {
using Handle = std::uint32_t;
using Byte = std::uint8_t;
constexpr Handle kObjects = 0x00B42CD0, kTriangles = 0x00B42CC4;
constexpr Handle kBatches = 0x00B42CBC, kPassTriangles = 0x00B42CB4;

struct Counts {
    Handle objects, triangles, batches, passTriangles;
};
static_assert(sizeof(Counts) == 16 && offsetof(Counts, batches) == 8);

template<class Verify>
bool Supported(Verify verify) {
    constexpr Byte call[]{0xE8, 0xA8, 0xC4, 0x39, 0x00};
    constexpr Byte reset[]{
        0x33, 0xC0, 0x38, 0x05, 0xDB, 0x2C, 0xB4, 0x00,
        0xA3, 0xD0, 0x2C, 0xB4, 0x00, 0xA3, 0xB8, 0x2C, 0xB4, 0x00,
        0xA3, 0xC4, 0x2C, 0xB4, 0x00, 0xA3, 0xBC, 0x2C, 0xB4, 0x00,
        0xA3, 0xB4, 0x2C, 0xB4, 0x00
    };
    return verify(0x0040D4F3, call, sizeof(call)) && verify(0x007A99A0, reset, sizeof(reset));
}

template<class Read>
Counts Snapshot(Read read) {
    return {read(kObjects), read(kTriangles), read(kBatches), read(kPassTriangles)};
}
}  // namespace obng::bench::scene
