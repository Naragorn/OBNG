// Diagnostic for a short isolated harness process only. No player hook.
// FoliageWords.h is generated locally from the pinned user package.
#include "FoliageWords.h"

namespace cycle {

struct Target {
    const DWORD* source;
    UINT bytes;
    const DWORD* trial;
    UINT bit;
    IDirect3DPixelShader9* current{};
    IDirect3DPixelShader9* pair[2]{};
    UINT draws{};
};

// Keep all three COM references until process exit so identities remain valid.
static Target targets[] = {
    {grassSource, sizeof(grassSource), grassTrial, 1},
    {leafSource, sizeof(leafSource), leafTrial, 2}
};

static constexpr UINT order[16] = {0,1,3,2, 1,2,0,3, 2,3,1,0, 3,0,2,1};
static UINT errors{}, refused{}, mask{};
static LONGLONG period{}, first{}, number{};

static void Advance() {
    LARGE_INTEGER tick{};
    if (!period) {
        LARGE_INTEGER frequency{};
        if (!QueryPerformanceFrequency(&frequency) || frequency.QuadPart <= 0) {
            ++errors;
            return;
        }
        period = frequency.QuadPart * 2;
    }
    if (!QueryPerformanceCounter(&tick)) {
        ++errors;
        return;
    }
    if (first && tick.QuadPart / period == number) return;
    if (first) {
        g_log("FoliageCycle: %lld %u %lld %lld grass %u leaf %u refused %u errors %u",
              number, mask, first, tick.QuadPart, targets[0].draws, targets[1].draws, refused, errors);
    }
    number = tick.QuadPart / period;
    first = tick.QuadPart;
    mask = order[number % 16];
    targets[0].draws = targets[1].draws = refused = 0;
}

static Target* Identify(IDirect3DDevice9* d, IDirect3DPixelShader9* shader) {
    for (auto& t : targets) if (t.current == shader) return &t;
    UINT size{};
    if (FAILED(shader->GetFunction(nullptr, &size))) {
        ++errors;
        return nullptr;
    }
    for (auto& t : targets) {
        if (size != t.bytes) continue;
        DWORD words[sizeof(grassSource)/sizeof(DWORD)];
        static_assert(sizeof(grassSource) >= sizeof(leafSource));
        if (FAILED(shader->GetFunction(words, &size)) || size != t.bytes) {
            ++errors;
            return nullptr;
        }
        if (std::memcmp(words, t.source, size)) continue;
        // A separate reference shader keeps the same two Set calls in every arm.
        for (UINT i = 0; i != 2; ++i) {
            if (!t.pair[i] && FAILED(d->CreatePixelShader(i ? t.trial : t.source, &t.pair[i]))) {
                ++errors;
                return nullptr;
            }
        }
        if (t.current) t.current->Release();
        shader->AddRef();
        t.current = shader;
        return &t;
    }
    return nullptr;
}

template<class Draw>
static HRESULT Route(IDirect3DDevice9* d, const Draw& draw) {
    IDirect3DPixelShader9* ps{};
    if (FAILED(d->GetPixelShader(&ps))) {
        ++errors;
        return draw();
    }
    if (!ps) return draw();
    auto* t = Identify(d, ps);
    ps->Release();
    if (!t) return draw();
    DWORD enabled{}, func{};
    if (FAILED(d->GetRenderState(D3DRS_ALPHATESTENABLE, &enabled)) ||
        FAILED(d->GetRenderState(D3DRS_ALPHAFUNC, &func)) || !enabled || func != D3DCMP_GREATER) {
        ++refused;
        return draw();
    }
    if (FAILED(d->SetPixelShader(t->pair[(mask & t->bit) != 0]))) {
        ++errors;
        return draw();
    }
    const HRESULT hr = draw();
    if (FAILED(d->SetPixelShader(ps)) || FAILED(hr)) ++errors;
    ++t->draws;
    return hr;
}
}  // namespace cycle
