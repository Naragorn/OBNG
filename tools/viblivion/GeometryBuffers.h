#pragma once

#include "GrassTrimLogic.h"
#include "TerrainLayerLogic.h"
#include <atomic>
#include <memory>
#include <new>

namespace benchgeo {
bool useLand();
bool useGrass();
bool proofEnabled();
namespace land = obng::engine::render::terrain_layer;
namespace grass = obng::engine::render::grass_trim;
using land::Word;
using land::Mask;
using Byte = std::uint8_t;
constexpr Word kLandStride = 104, kGrassStride = 52;

struct Strip {
    std::uint64_t id;
    land::Index indices[land::kStrip + 2];
};

struct Selection {
    land::Triangle faces[land::kFaces];
    Mask mask{};
    Word count{};
};

// One binding per vertex resource. No driver handles, global pointer keys or
// worker references. The command stream takes a copy before the next draw.
struct Landscape {
    float weights[land::kVertices * land::kLayers];
    land::Block block;
    std::uint64_t strip{};
    bool valid{};
    Selection slots[3];
    unsigned next{};

    const Selection* select(const Strip& input, Mask mask) {
        if (!mask || !input.id) return nullptr;
        if (strip != input.id) {
            strip = input.id;
            valid = land::Prepare(input.indices, land::kStrip, weights, block);
            for (auto& slot : slots) slot.mask = 0;
        }
        if (!valid) return nullptr;
        for (auto& slot : slots)
            if (slot.mask == mask) return &slot;
        auto& out = slots[next++ % 3];
        out.mask = mask;
        out.count = land::Select(block, mask, out.faces);
        return &out;
    }
};

inline float extent(const Byte* src, Word n) {
    return grass::ExtentOf(n, [&](Word i) {
        float v[kGrassStride / sizeof(float)];
        std::memcpy(v, src + kGrassStride*i, sizeof v);
        return grass::Vertex{v[0], v[1], v[2], v[9], v[12]};
    });
}

struct Buffer {
    std::unique_ptr<Landscape> terrain;
    std::unique_ptr<Strip> strip;
    float radius{};
    Word groups{};

    // A partial write invalidates the entire proof, even if it missed the
    // interesting bytes. Never read a mapped GPU buffer or a stale shadow.
    void upload(bool index, const Byte* src, Word size, bool complete, bool useLand, bool useGrass) {
        terrain.reset();
        strip.reset();
        radius = 0;
        groups = 0;
        if (!complete || !src) return;
        if (useLand && !index && size == kLandStride * land::kVertices) {
            terrain.reset(new (std::nothrow) Landscape);
            if (!terrain) return;
            for (Word i = 0; i < land::kVertices; ++i)
                std::memcpy(terrain->weights + 8*i, src + kLandStride*i + 72, 32);
        } else if (useLand && index && size == sizeof(Strip::indices)) {
            static std::atomic<std::uint64_t> serial{1};
            strip.reset(new (std::nothrow) Strip);
            if (!strip) return;
            strip->id = serial.fetch_add(1, std::memory_order_relaxed);
            std::memcpy(strip->indices, src, size);
        } else if (useGrass && !index && size % kGrassStride == 0) {
            radius = extent(src, size / kGrassStride);
        } else if (useGrass && index && (size == 13680 || size == 27360)) {
            const Word vertices = grass::kCapacity * (size == 13680 ? 30 : 40);
            land::Index indices[grass::kCapacity * 20 * 3];
            std::memcpy(indices, src, size);
            if (grass::IndependentIndices(indices, grass::Layout(vertices))) groups = vertices;
        }
    }
};

enum class Shader : Byte { Other, GrassVS, GrassPS, LayerVS, LayerPS, FusedVS, FusedPS };
inline Shader program(bool pixel, const void* data, std::size_t size) {
    if (pixel ? (size != 652 && size != 844) : (size != 2248 && size != 828 && size != 528))
        return Shader::Other;
    const auto* bytes = static_cast<const Byte*>(data);
    Word hash = 2166136261u;
    for (std::size_t i = 0; i < size; ++i) hash = (hash ^ bytes[i]) * 16777619u;
    if (pixel) {
        if (size == 652 && hash == 0xf0aa0186) return Shader::GrassPS;
        if (size == 844 && hash == 0x8e8634e2) return Shader::LayerPS;
    } else {
        if (size == 2248 && hash == 0x63fe1fdc) return Shader::GrassVS;
        if (size == 828 && hash == 0xba551322) return Shader::LayerVS;
        if (size == 528 && hash == 0x5f833822) return Shader::FusedVS;
    }
    return Shader::Other;
}

inline Mask channels(Shader vs, Shader ps, Mask fused, const grass::Register* constants) {
    if (vs == Shader::FusedVS && ps == Shader::FusedPS) return fused;
    if (vs != Shader::LayerVS || ps != Shader::LayerPS || !constants) return 0;
    float selectors[land::kLayers];
    std::memcpy(selectors, constants + 3, sizeof selectors);
    const Word lane = land::Channel(selectors);
    return lane < 8 ? static_cast<Mask>(1u << lane) : 0;
}
} // namespace benchgeo
