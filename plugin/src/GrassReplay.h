#pragma once

#include <windows.h>
#include <d3d9.h>
#include <cstdint>
#include <cstring>

namespace obng::plugin::grass_replay {
using Device = IDirect3DDevice9;
using Shader = IDirect3DPixelShader9;
using Surface = IDirect3DSurface9;

struct Pixels {
    std::uint64_t pairs{}, different{}, painted{}, pixels{}, native{};
};

template<class T>
struct Ref {
    T* p{};
    Ref() = default;
    Ref(const Ref&) = delete;
    Ref& operator=(const Ref&) = delete;
    ~Ref() { if (p) p->Release(); }
};

// Readback is confined to the explicit comparison mode. Compare every
// byte, including the fourth channel, on a separate cleared HDR surface.
inline bool ComparePixels(Pixels& totals, Surface* a, Surface* b, UINT width, UINT height) {
    D3DLOCKED_RECT left{}, right{};
    if (FAILED(a->LockRect(&left, nullptr, D3DLOCK_READONLY))) return false;
    if (FAILED(b->LockRect(&right, nullptr, D3DLOCK_READONLY))) {
        a->UnlockRect();
        return false;
    }
    const auto* bg = static_cast<const unsigned char*>(left.pBits);
    std::uint64_t diff = 0, paint = 0;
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
    totals.pixels += std::uint64_t(width) * height;
    ++totals.pairs;
    return true;
}

template<class DrawPair>
bool Replay(Device* d, Surface* current, Shader* original, Pixels& totals, DrawPair draw) {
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
             draw(i) &&
             SUCCEEDED(d->GetRenderTargetData(target.p, captures[i].p));
    }
    if (FAILED(d->SetDepthStencilSurface(nullptr))) ok = false;
    if (FAILED(d->SetRenderTarget(0, current))) ok = false;
    if (FAILED(d->SetDepthStencilSurface(depth.p))) ok = false;
    if (FAILED(d->SetPixelShader(original))) ok = false;
    if (FAILED(d->SetViewport(&vp))) ok = false;
    if (FAILED(d->SetScissorRect(&rect))) ok = false;
    if (FAILED(d->SetRenderState(D3DRS_SCISSORTESTENABLE, scissor))) ok = false;
    if (!ok || !ComparePixels(totals, captures[0].p, captures[1].p, w, h)) return false;
    if (native) ++totals.native;
    return true;
}
}  // namespace obng::plugin::grass_replay
