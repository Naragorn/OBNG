#include "TerrainLayerSubmission.h"
#include "TerrainLayerCache.h"
#include "engine/render/Lighting30SpecularLogic.h"

namespace obng::plugin::terrain_layer {
bool enabled{};
namespace {
LogFn report{};
bool compare{};
Word sampleEvery{};
struct Counts {
    std::uint64_t draws{}, accepted{}, changed{}, empty{}, saved{}, blocks{}, rejected{}, errors{};
    grass_replay::Pixels pixels;
} totals;

bool StandardBlend(Device* d) {
    auto state = [d](D3DRENDERSTATETYPE key_, DWORD value) {
        DWORD current{};
        return SUCCEEDED(d->GetRenderState(key_, &current)) && current == value;
    };
    return state(D3DRS_ZWRITEENABLE, FALSE) && state(D3DRS_STENCILENABLE, FALSE) &&
           state(D3DRS_ALPHABLENDENABLE, TRUE) && state(D3DRS_SRCBLEND, D3DBLEND_SRCALPHA) &&
           state(D3DRS_DESTBLEND, D3DBLEND_INVSRCALPHA) && state(D3DRS_BLENDOP, D3DBLENDOP_ADD) &&
           state(D3DRS_COLORWRITEENABLE, 7) && state(D3DRS_FILLMODE, D3DFILL_SOLID) &&
           state(D3DRS_SHADEMODE, D3DSHADE_GOURAUD) && state(D3DRS_ALPHATESTENABLE, FALSE) &&
           state(D3DRS_FOGENABLE, FALSE);
}

bool Find(Device* d, const Bindings& b, Word data, Ref<Owner>& item) {
    Ref<Vertices> vb;
    UINT offset{}, stride{}, frequency{};
    if (FAILED(d->GetStreamSource(0, &vb.p, &offset, &stride)) || !vb.p || offset || stride != 104 ||
        FAILED(d->GetStreamSourceFreq(0, &frequency)) || frequency != 1) return false;
    DWORD size = sizeof(IUnknown*);
    const auto hr = vb.p->GetPrivateData(key, &item.p, &size);
    if (SUCCEEDED(hr)) return size == sizeof(IUnknown*) && item.p && item.p->Matches(b, data);
    if (hr != D3DERR_NOTFOUND) return false;
    item.p = new (std::nothrow) Owner;
    if (!item.p) return false;
    item.p->valid = item.p->Build(d, vb.p, b, data);
    if (FAILED(vb.p->SetPrivateData(key, static_cast<IUnknown*>(item.p), sizeof(IUnknown*), D3DSPD_IUNKNOWN))) return false;
    if (item.p->valid) ++totals.blocks;
    else ++totals.rejected;
    return item.p->valid;
}
}  // namespace

void Install(const char* iniPath, LogFn log) {
    const auto mode = GetPrivateProfileIntA("Route", "TerrainLayer", 0, iniPath);
    if (mode != 1 && mode != 2) return;
    report = log;
    enabled = true;
    compare = mode == 1;
    report("TerrainLayer: mode %u", mode);
}

void Summary() {
    if (!enabled) return;
    const auto& t = totals;
    const auto& p = t.pixels;
    report("TerrainLayer: draws %llu accepted %llu changed %llu empty %llu saved %llu blocks %llu rejected %llu "
           "pairs %llu native %llu painted %llu pixels %llu different %llu errors %llu",
           t.draws, t.accepted, t.changed, t.empty, t.saved, t.blocks, t.rejected, p.pairs, p.native,
           p.painted, p.pixels, p.different, t.errors);
}

bool Submit(const Draw& c, UInt32 data) {
    constexpr auto pass = engine::render::lighting30_specular::kCurrentPass;
    if (c.primitiveType != D3DPT_TRIANGLESTRIP || c.baseVertexIndex || c.minVertexIndex ||
        c.startIndex || c.numVertices != tl::kVertices || c.primitiveCount != tl::kStrip ||
        !c.device || !data || *reinterpret_cast<const volatile Word*>(pass) != 367) return false;
    auto& t = totals;
    ++t.draws;
    if (t.errors || t.pixels.different) return false;
    auto* const d = reinterpret_cast<Device*>(std::uintptr_t(c.device));
    float selector[tl::kLayers];
    if (FAILED(d->GetPixelShaderConstantF(3, selector, 2))) return false;
    const auto lane = tl::Channel(selector);
    Bindings b;
    Ref<Owner> item;
    if (lane == tl::kLayers || !b.Get(d) || !Find(d, b, data, item) || !StandardBlend(d)) return false;
    ++t.accepted;
    const auto range = item.p->plan.levels[lane];
    if (range.count == tl::kFaces) return false;
    ++t.changed;
    if (!range.count) ++t.empty;
    t.saved += tl::kFaces - range.count;
    Submission job{d, b.index.p, item.p->packed.p, range};
    if (compare) {
        if (!sampleEvery) {
            D3DVIEWPORT9 vp{};
            sampleEvery = SUCCEEDED(d->GetViewport(&vp)) && vp.Width > 2000 ? 3803 : 12503;
        }
        if (t.pixels.pairs < 96 && t.changed % sampleEvery == 1 && !job.Check(t.pixels, b.ps.p)) ++t.errors;
        return false;
    }
    const bool drawn = job.DrawLayer();
    if (!drawn || !job.restored) ++t.errors;
    return drawn;
}
}  // namespace obng::plugin::terrain_layer
