#pragma once
#include "TerrainLayer.h"
#include "TerrainLayerBlock.h"

namespace obng::plugin::terrain_layer {

struct Submission {
    Device* device;
    Buffer* original;
    Buffer* filtered;
    Range range;
    bool restored{true};

    bool Full() const {
        return SUCCEEDED(device->DrawIndexedPrimitive(D3DPT_TRIANGLESTRIP, 0, 0, tl::kVertices, 0, tl::kStrip));
    }

    bool DrawLayer() {
        if (!range.count) return true;
        if (!filtered || FAILED(device->SetIndices(filtered))) return false;
        const auto hr = device->DrawIndexedPrimitive(D3DPT_TRIANGLELIST, 0, 0, tl::kVertices, range.start, range.count);
        restored = SUCCEEDED(device->SetIndices(original));
        return SUCCEEDED(hr);
    }

    bool Check(grass_replay::Pixels& pixels, Pixel* shader) {
        Ref<IDirect3DSurface9> target;
        D3DSURFACE_DESC desc{};
        if (FAILED(device->GetRenderTarget(0, &target.p)) || !target.p || FAILED(target.p->GetDesc(&desc)) ||
            desc.Format != D3DFMT_A16B16G16R16F || desc.MultiSampleType != D3DMULTISAMPLE_NONE) return false;
        const bool ok = grass_replay::Replay(device, target.p, shader, pixels, [&](unsigned i) {
            return i ? DrawLayer() : Full();
        });
        Ref<Buffer> now;
        return ok && restored && SUCCEEDED(device->GetIndices(&now.p)) && now.p == original;
    }
};

}  // namespace obng::plugin::terrain_layer
