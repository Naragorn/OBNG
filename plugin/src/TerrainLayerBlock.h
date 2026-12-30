#pragma once

#include <windows.h>
#include <d3d9.h>
#include <cstddef>
#include <cstring>

#include "GrassReplay.h"
#include "engine/render/TerrainLayerLogic.h"

namespace obng::plugin::terrain_layer {

namespace tl = engine::render::terrain_layer;
using tl::Word;
using grass_replay::Ref;
using Device = IDirect3DDevice9;
using Buffer = IDirect3DIndexBuffer9;
using Vertices = IDirect3DVertexBuffer9;
using Vertex = IDirect3DVertexShader9;
using Pixel = IDirect3DPixelShader9;
using Layout = IDirect3DVertexDeclaration9;

struct Range {
    Word start{}, count{};
};

// One immutable snapshot of a managed block. Never write the original
// strip. Use the same triangle order for every retained terrain layer.
struct Plan {
    Range levels[tl::kLayers]{};
    Word indices{};

    void Size(const tl::Block& block) {
        for (Word i = 0; i < tl::kLayers; ++i) {
            auto& lane = levels[i];
            lane.start = indices;
            for (auto mask : block.used) lane.count += (mask >> i) & 1;
            if (lane.count < tl::kFaces) indices += 3 * lane.count;
        }
    }

    bool Write(const tl::Block& block, Buffer* dest) const {
        void* memory{};
        if (FAILED(dest->Lock(0, 0, &memory, 0))) return false;
        auto* const out = static_cast<tl::Index*>(memory);
        tl::Triangle triangles[tl::kFaces];
        bool ok = true;
        for (Word i = 0; i < tl::kLayers; ++i) {
            const auto& lane = levels[i];
            if (!lane.count || lane.count == tl::kFaces) continue;
            const auto n = tl::Select(block, static_cast<tl::Mask>(1u << i), triangles);
            if (n != lane.count) { ok = false; break; }
            std::memcpy(out + lane.start, triangles, n * sizeof(tl::Triangle));
        }
        return SUCCEEDED(dest->Unlock()) && ok;
    }
};

inline bool PrepareBlock(Device* d, Buffer* strip, const float* weights, Plan& plan, Buffer** out) {
    D3DINDEXBUFFER_DESC id{};
    if (FAILED(strip->GetDesc(&id)) || id.Format != D3DFMT_INDEX16 || id.Pool != D3DPOOL_MANAGED ||
        id.Usage || id.Size != (tl::kStrip+2)*sizeof(tl::Index)) return false;
    void* memory{};
    if (FAILED(strip->Lock(0, 0, &memory, D3DLOCK_READONLY))) return false;
    tl::Block block;
    const auto valid = tl::Prepare(static_cast<const tl::Index*>(memory), tl::kStrip, weights, block);
    if (FAILED(strip->Unlock()) || !valid) return false;
    plan.Size(block);
    if (!plan.indices) return true;
    return SUCCEEDED(d->CreateIndexBuffer(plan.indices*sizeof(tl::Index), D3DUSAGE_WRITEONLY,
                                          D3DFMT_INDEX16, D3DPOOL_MANAGED, out, nullptr)) &&
           *out && plan.Write(block, *out);
}

}  // namespace obng::plugin::terrain_layer
