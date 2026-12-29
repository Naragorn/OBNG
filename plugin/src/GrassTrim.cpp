#include "GrassTrim.h"

#include <windows.h>
#include <d3d9.h>
#include "GrassAlpha.h"
#include "GrassCompact.h"
#include <cstring>

#include "engine/render/GrassTrimLogic.h"

namespace obng::plugin::grass_trim {
bool enabled{};
namespace {
namespace gt = engine::render::grass_trim;
namespace gc = engine::render::grass_compact;
using Draw = engine::render::draw_shape_direct::DrawIndexedCall;
using Device = IDirect3DDevice9;
using gt::Word;

LogFn report{};
bool compare{};
struct Counts {
    Word draws{}, programs{}, streams{}, accepted{}, cut{}, empty{}, errors{};
    UInt64 input{}, saved{}, queries{}, completed{}, samples{}, area{}, tested{};
} totals;

template<class T>
struct Ref {
    T* p{};
    ~Ref() { if (p) p->Release(); }
};

// Shader objects are immutable. Let the managed buffer own a reference
// to each verified object until the buffer is destroyed or the shader is
// replaced. GetPrivateData returns an AddRef'd pointer for D3DSPD_IUNKNOWN.
// A raw address cache would accept an unrelated shader at a reused address.
constexpr GUID vertexKey{0xaba2840d, 0x7d12, 0x4016, {0xa8,0x53,0x84,0x9b,0x61,0xce,0x4e,0x59}};
constexpr GUID pixelKey{0x04736b45, 0x33e8, 0x49ef, {0xa8,0x53,0x84,0x9b,0x61,0xce,0x4e,0x59}};

bool Same(IDirect3DVertexBuffer9* vb, const GUID& key, IUnknown* shader) {
    Ref<IUnknown> cached;
    DWORD size = sizeof(cached.p);
    return SUCCEEDED(vb->GetPrivateData(key, &cached.p, &size)) && cached.p == shader;
}

template<UINT Bytes, DWORD Digest, class T>
bool Match(IDirect3DVertexBuffer9* vb, const GUID& key, T* shader) {
    if (!shader) return false;
    if (Same(vb, key, shader)) return true;
    // Cache one refusal as well. A replacement program (including the
    // GrassFade twin) should not incur another bytecode read at every draw.
    GUID refused = key;
    refused.Data4[7] ^= 1;
    if (Same(vb, refused, shader)) return false;
    unsigned char code[Bytes];
    UINT length{};
    if (FAILED(shader->GetFunction(nullptr, &length))) return false;
    bool match = false;
    if (length == Bytes) {
        if (FAILED(shader->GetFunction(code, &length)) || length != Bytes) return false;
        DWORD hash = 2166136261u;
        for (auto b : code) hash = (hash ^ b) * 16777619u;
        match = hash == Digest;
    }
    const HRESULT result = vb->SetPrivateData(match ? key : refused, static_cast<IUnknown*>(shader),
                                              sizeof(IUnknown*), D3DSPD_IUNKNOWN);
    return SUCCEEDED(result) && match;
}

bool Supported(Device* d, IDirect3DVertexBuffer9* vb) {
    Ref<IDirect3DVertexShader9> vs;
    Ref<IDirect3DPixelShader9> ps;
    Ref<IDirect3DVertexDeclaration9> decl;
    constexpr D3DVERTEXELEMENT9 layout[] = {
        {0, 0, D3DDECLTYPE_FLOAT3, 0, D3DDECLUSAGE_POSITION, 0},
        {0, 12, D3DDECLTYPE_FLOAT3, 0, D3DDECLUSAGE_NORMAL, 0},
        {0, 24, D3DDECLTYPE_FLOAT4, 0, D3DDECLUSAGE_COLOR, 0},
        {0, 40, D3DDECLTYPE_FLOAT2, 0, D3DDECLUSAGE_TEXCOORD, 0},
        {0, 48, D3DDECLTYPE_FLOAT1, 0, D3DDECLUSAGE_TEXCOORD, 1},
        D3DDECL_END()
    };
    D3DVERTEXELEMENT9 actual[MAXD3DDECLLENGTH + 1];
    UINT n = MAXD3DDECLLENGTH + 1, frequency{};
    DWORD alpha{}, func{}, clip{};
    return SUCCEEDED(d->GetVertexShader(&vs.p)) && Match<2248, 0x63fe1fdc>(vb, vertexKey, vs.p) &&
           SUCCEEDED(d->GetPixelShader(&ps.p)) && Match<652, 0xf0aa0186>(vb, pixelKey, ps.p) &&
           SUCCEEDED(d->GetVertexDeclaration(&decl.p)) && decl.p &&
           SUCCEEDED(decl.p->GetDeclaration(actual, &n)) && n == 6 && !std::memcmp(layout, actual, sizeof(layout)) &&
           SUCCEEDED(d->GetStreamSourceFreq(0, &frequency)) && frequency == 1 &&
           SUCCEEDED(d->GetRenderState(D3DRS_CLIPPING, &clip)) && clip &&
           SUCCEEDED(d->GetRenderState(D3DRS_ALPHATESTENABLE, &alpha)) && alpha == TRUE &&
           SUCCEEDED(d->GetRenderState(D3DRS_ALPHAFUNC, &func)) && func == D3DCMP_GREATER;
}

// Steam 1.2.0416, Pack 0x0076F590 and the extra stream lookup at
// 0x00726320. Accept a single tightly packed float in block zero only.
template<class T>
T Field(Word base, Word offset) {
    T value;
    std::memcpy(&value, reinterpret_cast<const void*>(std::uintptr_t(base) + offset), sizeof(T));
    return value;
}

struct Source {
    Word data, vertices, xyz, rgba, ids, normals, uv;
};
static_assert(sizeof(Source) == 28);

Source Streams(Word data, Word vertices) {
    if (!data || Field<UInt16>(data, 8) != vertices || Field<UInt16>(data, 0x2c) != 1) return {};
    const auto extra = Field<Word>(data, 0x34);
    if (!extra || Field<UInt16>(extra, 0xc) != vertices || Field<Word>(extra, 0x10) != 1 ||
        Field<UInt16>(extra, 0x26) != 1) return {};
    const auto desc = Field<Word>(extra, 0x14), blocks = Field<Word>(extra, 0x20);
    if (!blocks || !desc || Field<Word>(desc, 0) != 2 || Field<Word>(desc, 4) != 1 ||
        Field<Word>(desc, 8) != 4 || Field<Word>(desc, 12) != 4 * vertices ||
        Field<Word>(desc, 16) != 4 || Field<Word>(desc, 20) || Field<Word>(desc, 24)) return {};
    const auto block = Field<Word>(blocks, 0);
    if (!block || Field<Word>(block, 4) != vertices * 4) return {};
    // Same NiGeometryData layout as LodMerge.cpp (NiTriShapeData
    // 0x0071FB40) and the attribute sources of PackEntry 0x0076F590.
    return {data, vertices, Field<Word>(data, 0x1c), Field<Word>(data, 0x24), Field<Word>(block, 8),
            grass_compact::enabled ? Field<Word>(data, 0x20) : 0,
            grass_compact::enabled ? Field<Word>(data, 0x28) : 0};
}

// Resource-local validation belongs to the static managed buffer, not
// its address. Never read or lock the game's WRITEONLY vertex buffer.
constexpr GUID tag{0x9ca4304b, 0x78ed, 0x4bdd, {0xa8,0x53,0x84,0x9b,0x61,0xce,0x4e,0x59}};
struct Bound {
    Source key;
    float extent;
    bool repeated;
};

float VertexBound(IDirect3DVertexBuffer9* vb, const Source& source, bool& repeated) {
    if (!source.ids || !source.xyz || !source.rgba) return 0;
    Bound b{};
    DWORD bytes = sizeof(b);
    if (SUCCEEDED(vb->GetPrivateData(tag, &b, &bytes))) {
        if (bytes != sizeof(b) || std::memcmp(&b.key, &source, sizeof(Source))) return 0;
        repeated = b.repeated;
        return b.extent;
    }
    D3DVERTEXBUFFER_DESC desc{};
    if (FAILED(vb->GetDesc(&desc)) || desc.Pool != D3DPOOL_MANAGED ||
        desc.Usage != D3DUSAGE_WRITEONLY || desc.Size != source.vertices * 52) return 0;
    auto floats = [](Word address) { return reinterpret_cast<const float*>(std::uintptr_t(address)); };
    b.key = source;
    b.extent = gt::Extent(source.vertices, floats(source.xyz), floats(source.rgba), floats(source.ids));
    const auto stride = gt::Layout(source.vertices).vertices;
    b.repeated = grass_compact::enabled && b.extent && gc::Repeated(floats(source.xyz), stride, 12) &&
                 gc::Repeated(floats(source.normals), stride, 12) && gc::Repeated(floats(source.rgba), stride, 16) &&
                 gc::Repeated(floats(source.uv), stride, 8);
    repeated = b.repeated;
    return SUCCEEDED(vb->SetPrivateData(tag, &b, sizeof(b), 0)) ? b.extent : 0;
}

bool Indices(Device* d, gt::Shape shape, bool& repeated) {
    Ref<IDirect3DIndexBuffer9> ib;
    if (FAILED(d->GetIndices(&ib.p)) || !ib.p) return false;
    struct Check { Word step; bool repeated; } check{};
    DWORD bytes = sizeof(check);
    if (SUCCEEDED(ib.p->GetPrivateData(tag, &check, &bytes))) {
        repeated = repeated && check.repeated;
        return bytes == sizeof(check) && check.step == shape.triangles;
    }
    D3DINDEXBUFFER_DESC desc{};
    if (FAILED(ib.p->GetDesc(&desc)) || desc.Format != D3DFMT_INDEX16 || desc.Pool != D3DPOOL_MANAGED ||
        desc.Usage || desc.Size != 6 * shape.triangles * gt::kCapacity) return false;
    void* memory{};
    if (FAILED(ib.p->Lock(0, 0, &memory, D3DLOCK_READONLY))) return false;
    const auto* indices = static_cast<const UInt16*>(memory);
    const bool ok = gt::IndependentIndices(indices, shape);
    check.repeated = grass_compact::enabled && ok && gc::SameIndices(indices, shape);
    repeated = repeated && check.repeated;
    if (FAILED(ib.p->Unlock())) return false;
    check.step = ok ? shape.triangles : 0;
    return SUCCEEDED(ib.p->SetPrivateData(tag, &check, sizeof(check), 0)) && ok;
}

// Compare mode alone replays the discarded ends without depth rejection.
// No color, depth or stencil writes. Never wait for the GPU.
struct Pending {
    IDirect3DQuery9* query[2]{};
    Word triangles{};
};
constexpr Word capacity = 512;
Pending ring[capacity]{};
Word head{}, used{};

void Drain() {
    while (used && !totals.errors) {
        auto& item = ring[head];
        DWORD value[2]{};
        for (Word i = 0; i < 2; ++i) {
            const HRESULT result = item.query[i]->GetData(value + i, sizeof(DWORD), 0);
            if (result == S_FALSE) return;
            if (result != S_OK) { ++totals.errors; return; }
        }
        totals.samples += value[0];
        totals.area += value[1];
        totals.tested += item.triangles;
        ++totals.completed;
        head = (head + 1) % capacity;
        --used;
    }
}

bool Probe(Device* d, const Draw& draw, gt::Range keep) {
    if (used == capacity) return false;
    auto& q = ring[(head + used) % capacity];
    for (auto& query : q.query)
        if (!query && FAILED(d->CreateQuery(D3DQUERYTYPE_OCCLUSION, &query))) return false;
    DWORD color{}, z{}, write{}, stencil{};
    Ref<IDirect3DSurface9> other;
    const auto hr = d->GetRenderTarget(1, &other.p);
    if (other.p || (FAILED(hr) && hr != D3DERR_NOTFOUND) ||
        FAILED(d->GetRenderState(D3DRS_COLORWRITEENABLE, &color)) ||
        FAILED(d->GetRenderState(D3DRS_ZFUNC, &z)) ||
        FAILED(d->GetRenderState(D3DRS_ZWRITEENABLE, &write)) ||
        FAILED(d->GetRenderState(D3DRS_STENCILENABLE, &stencil)) || stencil) return false;
    auto range = [&](Word first, Word count) {
        return !count || SUCCEEDED(d->DrawIndexedPrimitive(D3DPT_TRIANGLELIST, 0, 0, draw.numVertices, first, count));
    };
    auto measure = [&](IDirect3DQuery9* query) {
        if (FAILED(query->Issue(D3DISSUE_BEGIN))) return false;
        const Word end = keep.start / 3 + keep.count;
        const bool drawn = range(0, keep.start / 3) && range(3 * end, draw.primitiveCount - end);
        return SUCCEEDED(query->Issue(D3DISSUE_END)) && drawn;
    };
    bool ok = SUCCEEDED(d->SetRenderState(D3DRS_COLORWRITEENABLE, 0)) &&
              SUCCEEDED(d->SetRenderState(D3DRS_ZWRITEENABLE, FALSE)) &&
              SUCCEEDED(d->SetRenderState(D3DRS_ZFUNC, D3DCMP_ALWAYS)) &&
              measure(q.query[0]) &&
              SUCCEEDED(d->SetRenderState(D3DRS_ALPHATESTENABLE, FALSE)) &&
              measure(q.query[1]);
    if (ok) {
        q.triangles = draw.primitiveCount - keep.count;
        ++totals.queries;
        ++used;
    }
    if (FAILED(d->SetRenderState(D3DRS_ALPHATESTENABLE, TRUE))) ok = false;
    if (FAILED(d->SetRenderState(D3DRS_ZFUNC, z))) ok = false;
    if (FAILED(d->SetRenderState(D3DRS_ZWRITEENABLE, write))) ok = false;
    if (FAILED(d->SetRenderState(D3DRS_COLORWRITEENABLE, color))) ok = false;
    return ok;
}
}  // namespace

void Install(const char* iniPath, LogFn log) {
    if (!iniPath || enabled) return;
    const auto mode = GetPrivateProfileIntA("Route", "GrassTrim", 0, iniPath);
    if (mode != 1 && mode != 2) return;
    report = log;
    compare = mode == 1;
    if (!compare) {
        grass_alpha::Install(iniPath, log);
        grass_compact::Install(iniPath, log);
    }
    enabled = true;
    log("GrassTrim: %s, stock GRASS2030/2004 only", compare ? "compare" : "trim");
}

void Summary() {
    if (!enabled) return;
    if (compare) Drain();
    grass_alpha::Summary();
    grass_compact::Summary();
    const auto& t = totals;
    report("GrassTrim: draws %u programs %u streams %u accepted %u changed %u empty %u triangles %llu saved %llu "
           "queries %llu complete %llu tested %llu samples %llu raw %llu errors %u",
           t.draws, t.programs, t.streams, t.accepted, t.cut, t.empty, t.input, t.saved,
           t.queries, t.completed, t.tested, t.samples, t.area, t.errors);
}

void Adjust(Draw& draw, UInt32 data) {
    ++totals.draws;
    totals.input += draw.primitiveCount;
    auto shape = gt::Layout(draw.numVertices);
    if (draw.primitiveType != D3DPT_TRIANGLELIST || draw.baseVertexIndex || draw.minVertexIndex ||
        draw.startIndex || !shape.triangles || !draw.primitiveCount || draw.primitiveCount % shape.triangles ||
        draw.primitiveCount > shape.triangles * gt::kCapacity) return;
    auto* d = reinterpret_cast<Device*>(std::uintptr_t(draw.device));
    Ref<IDirect3DVertexBuffer9> vb;
    UINT offset{}, stride{};
    if (!d || FAILED(d->GetStreamSource(0, &vb.p, &offset, &stride)) || !vb.p || offset || stride != 52 ||
        !Supported(d, vb.p)) return;
    ++totals.programs;
    bool repeated = false;
    shape.extent = VertexBound(vb.p, Streams(data, draw.numVertices), repeated);
    if (!shape.extent || !Indices(d, shape, repeated)) return;
    ++totals.streams;
    gt::Register c[20 + gt::kCapacity];
    const auto n = draw.primitiveCount / shape.triangles;
    if (FAILED(d->GetVertexShaderConstantF(0, c[0], 20 + n))) return;
    ++totals.accepted;
    const auto* decision = repeated ? grass_compact::Prepare(draw.primitiveCount, shape, c) : nullptr;
    const auto keep = decision ? decision->keep : gt::Plan({0, draw.primitiveCount}, shape, c);
    if (keep.count != draw.primitiveCount) {
        ++totals.cut;
        if (!keep.count) ++totals.empty;
        totals.saved += draw.primitiveCount - keep.count;
        if (compare) {
            Drain();
            if (!totals.errors && !Probe(d, draw, keep)) ++totals.errors;
            return;
        }
        draw.startIndex = keep.start;
        draw.primitiveCount = keep.count;
    }
    if (decision) {
        if (grass_compact::Submit(d, draw, shape, c, *decision)) draw.primitiveCount = 0;
    } else if (!compare && grass_alpha::Submit(d, vb.p, draw)) {
        draw.primitiveCount = 0;
    }
}
}  // namespace obng::plugin::grass_trim
