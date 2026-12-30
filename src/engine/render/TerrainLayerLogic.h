#pragma once

#include <cstring>
#include <cstddef>
#include <cstdint>

namespace obng::engine::render::terrain_layer {

using Word = std::uint32_t;
using Index = std::uint16_t;
using Mask = std::uint8_t;
constexpr Word kSide = 17, kVertices = kSide * kSide, kLayers = 8;
constexpr Word kFaces = (kSide - 1) * (kSide - 1) * 2;
constexpr Word kStrip = 1019;
static_assert(kVertices * kLayers * sizeof(float) == 0x2420);
static_assert((kStrip + 2) * sizeof(Index) == 2042);

// Only the first byte is initialized before the six words at +4.
// The three padding bytes can differ between otherwise identical blocks.
struct Stream {
    Mask flag, padding[3];
    Word components, size, bytes, stride, block, offset;

    bool IsWeight(Word lane) const {
        return flag == 2 && components == 4 && size == 16 && bytes == kVertices*16 &&
               stride == 32 && block == 3 && lane < 2 && offset == 16*lane;
    }
};
static_assert(sizeof(Stream) == 28 && offsetof(Stream, components) == 4 && offsetof(Stream, offset) == 24);

// C++17 hosts also share this kernel. Copy the representation, including subnormals.
inline Word FloatBits(const float& value) {
    static_assert(sizeof(Word) == sizeof(float));
    Word bits;
    std::memcpy(&bits, &value, sizeof bits);
    return bits;
}

// SLS2049 computes alpha from two four-channel dot products with
// pixel constants c3 and c4. Support an exact one-hot selector only.
inline Word Channel(const float (&constants)[kLayers]) {
    Word found = kLayers;
    for (Word i = 0; i < kLayers; ++i) {
        const auto bits = FloatBits(constants[i]);
        if (!(bits & 0x7fffffffu)) continue;
        if (bits != 0x3f800000u || found != kLayers) return kLayers;
        found = i;
    }
    return found;
}

struct Triangle {
    Index a, b, c;
};
static_assert(sizeof(Triangle) == 6);

struct Block {
    Triangle faces[kFaces];
    Mask used[kFaces];
};

// Reject non-finite, negative and out-of-range shares. Use bits so
// positive subnormals cannot get lost under a host's flush-to-zero mode.
inline bool VertexMasks(const float* weights, Mask (&masks)[kVertices]) {
    if (!weights) return false;
    for (Word i = 0; i < kVertices; ++i) {
        Word mask = 0;
        for (Word j = 0; j < kLayers; ++j) {
            const Word bits = FloatBits(*weights++);
            if (bits == 0 || bits == 0x80000000u) continue;
            if (bits > 0x3f800000u) return false;
            mask |= 1u << j;
        }
        masks[i] = static_cast<Mask>(mask);
    }
    return true;
}

// The original strip index, including degenerate connectors, determines
// winding. Never infer diagonals from coordinates or reorder surviving faces.
inline bool Prepare(const Index* strip, Word count, const float* weights, Block& out) {
    Mask masks[kVertices];
    if (!strip || count != kStrip || !VertexMasks(weights, masks)) return false;
    Word n = 0;
    for (Word i = 0; i < count; ++i) {
        const Index a = strip[i], b = strip[i+1], c = strip[i+2];
        if (a >= kVertices || b >= kVertices || c >= kVertices) return false;
        if (a == b || b == c || a == c) continue;
        if (n == kFaces) return false;
        out.faces[n] = (i & 1) ? Triangle{b,a,c} : Triangle{a,b,c};
        out.used[n++] = static_cast<Mask>(masks[a] | masks[b] | masks[c]);
    }
    return n == kFaces;
}

// Only for a known source-alpha overlay. An absent bit proves that
// all three vertices have exactly zero weight in that channel.
inline Word Select(const Block& block, Mask channels, Triangle (&out)[kFaces]) {
    Word n = 0;
    for (Word i = 0; i < kFaces; ++i)
        if (block.used[i] & channels) out[n++] = block.faces[i];
    return n;
}
}  // namespace obng::engine::render::terrain_layer
