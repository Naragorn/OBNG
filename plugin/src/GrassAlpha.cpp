#include "GrassAlpha.h"

#include "GrassReplay.h"
#include "engine/render/GrassAlphaLogic.h"

namespace obng::plugin::grass_alpha {
namespace {
namespace ga = engine::render::grass_alpha;
using Device = IDirect3DDevice9;
using Shader = IDirect3DPixelShader9;
using Surface = IDirect3DSurface9;

using grass_replay::Ref;

struct Totals : grass_replay::Pixels {
    UInt64 draws{}, tried{}, errors{};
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
        const auto pair = [&](unsigned i) {
            return SUCCEEDED(d->SetPixelShader(i ? alt.p : original.p)) && Issue(d, draw);
        };
        if (!grass_replay::Replay(d, surface.p, original.p, totals, pair)) ++totals.errors;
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
