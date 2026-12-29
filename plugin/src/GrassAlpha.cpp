#include "GrassAlpha.h"

#include <cstring>
#include "engine/render/GrassAlphaLogic.h"

namespace obng::plugin::grass_alpha {
namespace {
namespace ga = engine::render::grass_alpha;
using Device = IDirect3DDevice9;
using Shader = IDirect3DPixelShader9;
using Surface = IDirect3DSurface9;

template<class T>
struct Ref {
    T* p{};
    Ref() = default;
    Ref(const Ref&) = delete;
    Ref& operator=(const Ref&) = delete;
    ~Ref() { if (p) p->Release(); }
};

struct Totals {
    UInt64 draws{}, tried{}, errors{}, pairs{}, different{}, painted{}, pixels{}, native{};
    unsigned made{};
} totals;
LogFn report{};
bool compare{};

constexpr GUID key{0xe0b71512, 0x9d37, 0x44b4, {0xa1,0x68,0x39,0x65,0xac,0x88,0xde,0x43}};

bool Replacement(Device* d, IDirect3DVertexBuffer9* vb, Shader* original, Ref<Shader>& alt) {
    DWORD size = sizeof(Shader*);
    if (SUCCEEDED(vb->GetPrivateData(key, &alt.p, &size))) return alt.p != nullptr;
    DWORD program[ga::kOriginal], changed[ga::kPatched];
    UINT length{};
    if (FAILED(original->GetFunction(nullptr, &length)) || length != sizeof(program) ||
        FAILED(original->GetFunction(program, &length)) || length != sizeof(program) ||
        !ga::Build(program, changed) || FAILED(d->CreatePixelShader(changed, &alt.p)) || !alt.p ||
        FAILED(vb->SetPrivateData(key, alt.p, sizeof(IUnknown*), D3DSPD_IUNKNOWN))) return false;
    ++totals.made;
    return true;
}

bool Issue(Device* d, const Draw& draw) {
    return SUCCEEDED(d->DrawIndexedPrimitive(D3DPT_TRIANGLELIST, 0, 0, draw.numVertices, draw.startIndex, draw.primitiveCount));
}

// Readback is confined to the explicit comparison mode. Compare every
// byte, including the fourth channel, on a separate cleared HDR surface.
bool ComparePixels(Surface* a, Surface* b, UINT width, UINT height) {
    D3DLOCKED_RECT left{}, right{};
    if (FAILED(a->LockRect(&left, nullptr, D3DLOCK_READONLY))) return false;
    if (FAILED(b->LockRect(&right, nullptr, D3DLOCK_READONLY))) {
        a->UnlockRect();
        return false;
    }
    const auto* bg = static_cast<const unsigned char*>(left.pBits);
    UInt64 diff = 0, paint = 0;
    for (UINT y = 0; y < height; ++y) {
        const auto* p = bg + y * left.Pitch;
        const auto* q = static_cast<const unsigned char*>(right.pBits) + y * right.Pitch;
        for (UINT i = 0; i < width * 8; i += 8) {
            diff += std::memcmp(p + i, q + i, 8) != 0;
            paint += std::memcmp(p + i, bg, 8) != 0;
        }
    }
    const auto l = a->UnlockRect(), r = b->UnlockRect();
    if (FAILED(l) || FAILED(r)) return false;
    totals.different += diff;
    totals.painted += paint;
    totals.pixels += UInt64(width) * height;
    ++totals.pairs;
    return true;
}

bool Replay(Device* d, const Draw& draw, Surface* current, Shader* original, Shader* alt) {
    Ref<Surface> depth, second, target, scratch, captures[2];
    D3DVIEWPORT9 vp{};
    D3DSURFACE_DESC ds{};
    RECT rect{};
    DWORD scissor{};
    const auto hr = d->GetRenderTarget(1, &second.p);
    if ((FAILED(hr) && hr != D3DERR_NOTFOUND) || second.p ||
        FAILED(d->GetDepthStencilSurface(&depth.p)) || !depth.p || FAILED(depth.p->GetDesc(&ds)) ||
        FAILED(d->GetViewport(&vp)) || FAILED(d->GetScissorRect(&rect)) ||
        FAILED(d->GetRenderState(D3DRS_SCISSORTESTENABLE, &scissor))) return false;
    const bool native = totals.pairs % 8 == 3;
    const UINT w = native ? vp.Width : 880, h = native ? vp.Height : 736;
    constexpr auto format = D3DFMT_A16B16G16R16F;
    if (w > 4096 || h > 4096 ||
        FAILED(d->CreateRenderTarget(w, h, format, D3DMULTISAMPLE_NONE, 0, FALSE, &target.p, nullptr)) ||
        FAILED(d->CreateDepthStencilSurface(w, h, ds.Format, D3DMULTISAMPLE_NONE, 0, FALSE, &scratch.p, nullptr))) return false;
    for (auto& s : captures)
        if (FAILED(d->CreateOffscreenPlainSurface(w, h, format, D3DPOOL_SYSTEMMEM, &s.p, nullptr))) return false;
    const D3DVIEWPORT9 viewport{0, 0, w, h, vp.MinZ, vp.MaxZ};
    bool ok = SUCCEEDED(d->SetDepthStencilSurface(nullptr)) && SUCCEEDED(d->SetRenderTarget(0, target.p)) &&
              SUCCEEDED(d->SetDepthStencilSurface(scratch.p)) && SUCCEEDED(d->SetViewport(&viewport)) &&
              SUCCEEDED(d->SetRenderState(D3DRS_SCISSORTESTENABLE, FALSE));
    for (unsigned i = 0; i < 2 && ok; ++i) {
        ok = SUCCEEDED(d->Clear(0, nullptr, D3DCLEAR_TARGET | D3DCLEAR_ZBUFFER, 0xff682acdu, 1, 0)) &&
             SUCCEEDED(d->SetPixelShader(i ? alt : original)) && Issue(d, draw) &&
             SUCCEEDED(d->GetRenderTargetData(target.p, captures[i].p));
    }
    if (FAILED(d->SetDepthStencilSurface(nullptr))) ok = false;
    if (FAILED(d->SetRenderTarget(0, current))) ok = false;
    if (FAILED(d->SetDepthStencilSurface(depth.p))) ok = false;
    if (FAILED(d->SetPixelShader(original))) ok = false;
    if (FAILED(d->SetViewport(&vp))) ok = false;
    if (FAILED(d->SetScissorRect(&rect))) ok = false;
    if (FAILED(d->SetRenderState(D3DRS_SCISSORTESTENABLE, scissor))) ok = false;
    if (!ok || !ComparePixels(captures[0].p, captures[1].p, w, h)) return false;
    if (native) ++totals.native;
    return true;
}
}  // namespace

void Install(const char* iniPath, LogFn log) {
    const auto mode = GetPrivateProfileIntA("Route", "GrassEarlyAlpha", 0, iniPath);
    if (mode != 1 && mode != 2) return;
    report = log;
    compare = mode == 1;
    log("GrassEarlyAlpha: %s, stock GRASS2004 only", compare ? "compare" : "discard");
}

void Summary() {
    if (!report) return;
    const auto& t = totals;
    report("GrassEarlyAlpha: eligible %llu drawn %llu shaders %u errors %llu pairs %llu native %llu "
           "pixels %llu different %llu nonuniform %llu",
           t.tried, t.draws, t.made, t.errors, t.pairs, t.native, t.pixels, t.different, t.painted);
}

bool Submit(Device* d, IDirect3DVertexBuffer9* vb, const Draw& draw) {
    if (!report || totals.errors || !draw.primitiveCount) return false;
    Ref<Surface> surface;
    D3DSURFACE_DESC desc{};
    if (FAILED(d->GetRenderTarget(0, &surface.p)) || !surface.p || FAILED(surface.p->GetDesc(&desc)) ||
        desc.MultiSampleType != D3DMULTISAMPLE_NONE || desc.Format != D3DFMT_A16B16G16R16F) return false;
    ++totals.tried;
    if (compare && (totals.pairs >= 96 || (totals.tried % 2039 != 1))) return false;
    Ref<Shader> original, alt;
    if (FAILED(d->GetPixelShader(&original.p)) || !original.p || !Replacement(d, vb, original.p, alt)) {
        ++totals.errors;
        return false;
    }
    if (compare) {
        if (!Replay(d, draw, surface.p, original.p, alt.p)) ++totals.errors;
        return false;
    }
    if (FAILED(d->SetPixelShader(alt.p))) {
        ++totals.errors;
        return false;
    }
    const bool drawn = Issue(d, draw);
    if (FAILED(d->SetPixelShader(original.p)) || !drawn) ++totals.errors;
    if (drawn) ++totals.draws;
    return drawn;
}
}  // namespace obng::plugin::grass_alpha
