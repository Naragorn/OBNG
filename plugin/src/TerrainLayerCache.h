#pragma once
#include "TerrainLayerBlock.h"
#include <new>

namespace obng::plugin::terrain_layer {

template<class T>
inline T Field(Word base, Word offset) {
    T value;
    std::memcpy(&value, reinterpret_cast<const void*>(std::uintptr_t(base) + offset), sizeof(T));
    return value;
}

// NiGeometryData +0x34, as in GrassTrim. The land setup at 0x007D80E9
// attaches the two float4 streams (0x007260B0, 0x007262A0).
inline Word Weights(Word data) {
    if (!data || Field<UInt16>(data, 8) != tl::kVertices) return 0;
    const auto extra = Field<Word>(data, 0x34);
    if (!extra || Field<UInt16>(extra, 0xc) != tl::kVertices || Field<Word>(extra, 0x10) != 4 ||
        Field<UInt16>(extra, 0x26) != 4) return 0;
    const auto streams = Field<Word>(extra, 0x14), blocks = Field<Word>(extra, 0x20);
    if (!streams || !blocks) return 0;
    // 0x00726BDA passes the constructor 0x0053D910. Its store at
    // 0x0053D926 touches one byte. Ignore the padding at +1..+3.
    for (Word i = 0; i < 2; ++i) {
        const auto stream = Field<tl::Stream>(streams, (i + 2)*sizeof(tl::Stream));
        if (!stream.IsWeight(i)) return 0;
    }
    const auto block = Field<Word>(blocks, 12);
    if (!block || Field<Word>(block, 4) != 32*tl::kVertices) return 0;
    return Field<Word>(block, 8);
}

template<UINT Bytes, DWORD Expected, class T>
inline bool Program(T* shader) {
    unsigned char code[Bytes];
    UINT length{};
    if (FAILED(shader->GetFunction(nullptr, &length)) || length != Bytes ||
        FAILED(shader->GetFunction(code, &length)) || length != Bytes) return false;
    DWORD hash = 2166136261u;
    for (const auto value : code) hash = (hash ^ value) * 16777619u;
    return hash == Expected;
}

inline bool Declaration(Layout* layout) {
    constexpr D3DVERTEXELEMENT9 expected[] = {
        {0, 0, 2, 0, 0, 0}, {0,12, 2, 0, 3, 0}, {0,24, 3, 0,10, 0}, {0,40, 1, 0, 5, 0},
        {0,48, 2, 0, 6, 0}, {0,60, 2, 0, 7, 0}, {0,72, 3, 0, 5, 1}, {0,88, 3, 0, 5, 2},
        D3DDECL_END()
    };
    D3DVERTEXELEMENT9 actual[MAXD3DDECLLENGTH + 1]{};
    UINT n = MAXD3DDECLLENGTH + 1;
    return SUCCEEDED(layout->GetDeclaration(actual, &n)) && n == 9 &&
           !std::memcmp(expected, actual, sizeof(expected));
}

struct Bindings {
    Ref<Buffer> index;
    Ref<Vertex> vs;
    Ref<Pixel> ps;
    Ref<Layout> layout;

    bool Get(Device* d) {
        return SUCCEEDED(d->GetIndices(&index.p)) && index.p &&
               SUCCEEDED(d->GetVertexShader(&vs.p)) && vs.p &&
               SUCCEEDED(d->GetPixelShader(&ps.p)) && ps.p &&
               SUCCEEDED(d->GetVertexDeclaration(&layout.p)) && layout.p;
    }
};

// Attach to the *lifetime* of the managed VB. Do not retain the VB
// itself. Retain the immutable programs and strip to prevent address reuse.
inline constexpr GUID key{0xe4c551b1, 0xc48e, 0x4c0e, {0xbf,0x04,0xe1,0x5e,0x79,0xa0,0x32,0xc3}};
struct Owner final : IUnknown {
    LONG refs{1};
    Word data{}, weights{};
    Bindings bound;
    Ref<Buffer> packed;
    Plan plan;
    bool valid{};

    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID id, void** out) override {
        if (!out) return E_POINTER;
        *out = nullptr;
        if (!IsEqualGUID(id, IID_IUnknown)) return E_NOINTERFACE;
        *out = static_cast<IUnknown*>(this);
        AddRef();
        return S_OK;
    }
    ULONG STDMETHODCALLTYPE AddRef() override { return InterlockedIncrement(&refs); }
    ULONG STDMETHODCALLTYPE Release() override {
        const auto n = InterlockedDecrement(&refs);
        if (!n) delete this;
        return n;
    }

    bool Build(Device* d, Vertices* vb, const Bindings& b, Word source) {
        D3DVERTEXBUFFER_DESC vd{};
        data = source;
        if (FAILED(vb->GetDesc(&vd)) || vd.Pool != D3DPOOL_MANAGED ||
            vd.Usage != D3DUSAGE_WRITEONLY || vd.Size != tl::kVertices * 104 ||
            !Declaration(b.layout.p) || !Program<828,0xba551322>(b.vs.p) ||
            !Program<844,0x8e8634e2>(b.ps.p)) return false;
        weights = Weights(data);
        if (!weights || !PrepareBlock(d, b.index.p, reinterpret_cast<const float*>(std::uintptr_t(weights)),
                                       plan, &packed.p)) return false;
        (bound.index.p = b.index.p)->AddRef();
        (bound.vs.p = b.vs.p)->AddRef();
        (bound.ps.p = b.ps.p)->AddRef();
        (bound.layout.p = b.layout.p)->AddRef();
        return true;
    }

    bool Matches(const Bindings& b, Word source) const {
        return valid && data == source && bound.index.p == b.index.p && bound.vs.p == b.vs.p &&
               bound.ps.p == b.ps.p && bound.layout.p == b.layout.p && weights == Weights(source);
    }
};
}  // namespace obng::plugin::terrain_layer
