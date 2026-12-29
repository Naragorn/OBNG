// Diagnostic for one exclusive process. Read only the pinned shaders, never substitute them.
#include "FoliageWords.h"
#include "FoliageParts.h"

namespace coverage {
using Total = unsigned long long;
struct Counts {
    UINT draws{}, chosen{}, refused{}, ready{}, bad{};
    UINT empty{}, masked{}, covered{}, mixed{};
    Total primitives{}, invisiblePrimitives{}, invisibleArea{};
    Total raw{}, alpha{}, depth{}, both{}, live{};
    UINT lists{}, strips{}, parents{}, shortened{}, runs{};
    Total splitArea{}, splitPrimitives{}, extraArea{}, extraPrimitives{};
};

struct Sample {
    IDirect3DQuery9* query[13]{};
    parts::Plan plan{};
    bool strip{};
    Counts* counts{};
    UINT primitives{};
    void Add(const DWORD* v) const {
        auto& c = *counts;
        ++c.ready;
        const Total area = v[0], a = v[1], z = v[2], az = v[3], live = v[4];
        if (a > area || z > area || az > a || az > z || a+z > area+az || live > az || (!live && az))
            ++c.bad;
        c.primitives += primitives;
        c.raw += area;
        c.alpha += a;
        c.depth += z;
        c.both += az;
        c.live += live;
        if (plan.valid) {
            const auto part = parts::Compare(plan, v[0], v[3], v+5, v+9);
            if (!part.valid) ++c.bad;
            ++(strip ? c.strips : c.lists);
            c.splitArea += area;
            c.splitPrimitives += primitives;
            c.parents += live != 0;
            c.shortened += part.extraPrimitives != 0;
            c.runs += part.runs;
            c.extraArea += part.extraArea;
            c.extraPrimitives += part.extraPrimitives;
        }
        if (live) return;
        c.invisiblePrimitives += primitives;
        c.invisibleArea += area;
        if (!area) ++c.empty;
        else if (!a) ++c.masked;
        else if (!z) ++c.covered;
        else ++c.mixed;
    }
};

struct Window {
    LONGLONG start{}, end{};
    Counts counts[2]{};
    void Report() const {
        for (UINT i = 0; i != 2; ++i) {
            const auto& c = counts[i];
            g_log("FoliageArea: %lld %lld %u hits %u chosen %u refused %u ready %u bad %u "
                  "zero %u %u %u %u primitives %llu %llu area %llu %llu %llu %llu %llu %llu",
                  start, end, i, c.draws, c.chosen, c.refused, c.ready, c.bad,
                  c.empty, c.masked, c.covered, c.mixed, c.primitives, c.invisiblePrimitives,
                  c.raw, c.alpha, c.depth, c.both, c.live, c.invisibleArea);
            g_log("FoliageParts: %lld %lld %u lists %u strips %u parents %u shortened %u runs %u "
                  "area %llu %llu primitives %llu %llu", start, end, i, c.lists, c.strips,
                  c.parents, c.shortened, c.runs, c.splitArea, c.extraArea, c.splitPrimitives, c.extraPrimitives);
        }
    }
};

// A small ring of queries persists for this test process. Never wait for the GPU.
static constexpr UINT capacity = 256;
static Sample pending[capacity]{};
static UINT head{}, used{};
static bool failed{};
static Window spans[4]{};
static UINT current{};
static LONGLONG rate{};

static void Fail(const char* reason) {
    if (!failed) g_log("FoliageAreaError: %s", reason);
    failed = true;
}

static void Drain() {
    while (used) {
        const auto& sample = pending[head];
        DWORD v[13]{};
        const UINT n = sample.plan.valid ? 13u : 5u;
        for (UINT j = 0; j != n; ++j) {
            const HRESULT r = sample.query[j]->GetData(&v[j], sizeof(DWORD), 0);
            if (r == S_FALSE) return;
            if (r != S_OK) return Fail("query read");
        }
        sample.Add(v);
        head = (head + 1) % capacity;
        --used;
    }
}

static void Advance() {
    if (failed) return;
    Drain();
    LARGE_INTEGER tick{};
    if (!rate) {
        LARGE_INTEGER frequency{};
        if (!QueryPerformanceFrequency(&frequency) || frequency.QuadPart <= 0) return Fail("frequency");
        rate = frequency.QuadPart;
    }
    if (!QueryPerformanceCounter(&tick)) return Fail("clock");
    auto& w = spans[current];
    if (!w.start) w.start = tick.QuadPart;
    if (tick.QuadPart - w.start < rate) return;
    w.end = tick.QuadPart;
    current = (current + 1) % 4;
    auto& next = spans[current];
    if (next.start) {
        for (const auto& c : next.counts)
            if (c.ready + c.refused != c.chosen) return Fail("late query");
        next.Report();
    }
    next = {};
    next.start = w.end;
}

static int Program(IDirect3DDevice9* device) {
    static IDirect3DPixelShader9* known[2]{};
    IDirect3DPixelShader9* ps{};
    if (FAILED(device->GetPixelShader(&ps))) Fail("shader");
    if (!ps) return -1;
    const int cached = ps == known[0] ? 0 : ps == known[1] ? 1 : -1;
    if (cached >= 0) {
        ps->Release();
        return cached;
    }
    UINT bytes{};
    if (FAILED(ps->GetFunction(nullptr, &bytes))) Fail("shader size");
    const int index = bytes == sizeof(grassSource) ? 0 : bytes == sizeof(leafSource) ? 1 : -1;
    if (index >= 0) {
        static_assert(sizeof(grassSource) > sizeof(leafSource));
        DWORD words[sizeof(grassSource)/sizeof(DWORD)]{};
        const auto expected = bytes;
        if (FAILED(ps->GetFunction(words, &bytes)) || bytes != expected) Fail("shader code");
        else if (!std::memcmp(words, index ? leafSource : grassSource, bytes)) {
            if (known[index]) known[index]->Release();
            known[index] = ps;
            return index;
        }
    }
    ps->Release();
    return -1;
}

static bool Accept(IDirect3DDevice9* d, DWORD& colour) {
    D3DVIEWPORT9 vp{};
    if (FAILED(d->GetViewport(&vp))) return false;
    if (!((vp.Width == 1280 && vp.Height == 800) || (vp.Width == 4036 && vp.Height == 3376))) return false;
    auto matches = [&](D3DRENDERSTATETYPE key, DWORD expected) {
        DWORD v{};
        return SUCCEEDED(d->GetRenderState(key, &v)) && v == expected;
    };
    if (!matches(D3DRS_ZENABLE, D3DZB_TRUE) || !matches(D3DRS_ZWRITEENABLE, TRUE) ||
        !matches(D3DRS_ZFUNC, D3DCMP_LESSEQUAL) || !matches(D3DRS_STENCILENABLE, FALSE) ||
        !matches(D3DRS_ALPHATESTENABLE, TRUE) || !matches(D3DRS_ALPHAFUNC, D3DCMP_GREATER) ||
        FAILED(d->GetRenderState(D3DRS_COLORWRITEENABLE, &colour)) || !colour) return false;
    IDirect3DSurface9* other{};
    const auto hr = d->GetRenderTarget(1, &other);
    if (other) other->Release();
    return !other && (hr == D3DERR_NOTFOUND || SUCCEEDED(hr));
}

template<class Draw>
static bool Count(IDirect3DQuery9* q, const Draw& draw, HRESULT& result) {
    if (FAILED(q->Issue(D3DISSUE_BEGIN))) return false;
    result = draw();
    return SUCCEEDED(q->Issue(D3DISSUE_END)) && SUCCEEDED(result);
}

template<class Draw, class Part>
static HRESULT Route(IDirect3DDevice9* d, D3DPRIMITIVETYPE type, UINT start, UINT primitives,
                     const Draw& draw, const Part& part) {
    if (failed || !spans[current].start) return draw();
    const int id = Program(d);
    if (id < 0) return draw();
    auto& c = spans[current].counts[id];
    ++c.draws;
    static UINT random = 0x5B8C96F3u;
    random ^= random << 13;
    random ^= random >> 17;
    random ^= random << 5;
    if (random & 63u) return draw();
    ++c.chosen;
    DWORD colour{};
    if (!Accept(d, colour)) {
        ++c.refused;
        return draw();
    }
    if (used == capacity) Fail("query capacity");
    if (failed) return draw();
    auto& item = pending[(head + used) % capacity];
    for (auto& q : item.query) {
        if (!q && FAILED(d->CreateQuery(D3DQUERYTYPE_OCCLUSION, &q))) {
            Fail("query allocation");
            return draw();
        }
    }
    item.counts = &c;
    item.primitives = primitives;
    item.strip = type == D3DPT_TRIANGLESTRIP;
    item.plan = item.strip || type == D3DPT_TRIANGLELIST ? parts::Split(item.strip, start, primitives) : parts::Plan{};
    auto set = [&](D3DRENDERSTATETYPE key, DWORD value) {
        if (FAILED(d->SetRenderState(key, value))) Fail("render state");
    };
    // Read the same depth buffer four times before the ordinary draw. Never clear it.
    set(D3DRS_COLORWRITEENABLE, 0);
    set(D3DRS_ZWRITEENABLE, FALSE);
    HRESULT hr{};
    for (UINT i = 0; i != 4 && !failed; ++i) {
        set(D3DRS_ZFUNC, i & 2 ? D3DCMP_LESSEQUAL : D3DCMP_ALWAYS);
        set(D3DRS_ALPHAFUNC, i & 1 ? D3DCMP_GREATER : D3DCMP_ALWAYS);
        if (!failed && !Count(item.query[i], draw, hr)) Fail("replay");
        if (item.plan.valid && (i == 0 || i == 3)) {
            const UINT base = i == 0 ? 5 : 9;
            for (UINT j = 0; j != 4 && !failed; ++j) {
                const auto& r = item.plan.ranges[j];
                if (!Count(item.query[base+j], [&] { return part(r.offset, r.count); }, hr)) Fail("part");
            }
        }
    }
    set(D3DRS_ALPHAFUNC, D3DCMP_GREATER);
    set(D3DRS_ZFUNC, D3DCMP_LESSEQUAL);
    set(D3DRS_ZWRITEENABLE, TRUE);
    set(D3DRS_COLORWRITEENABLE, colour);
    if (failed || FAILED(item.query[4]->Issue(D3DISSUE_BEGIN))) {
        Fail("real draw begin");
        return draw();
    }
    hr = draw();
    if (FAILED(item.query[4]->Issue(D3DISSUE_END)) || FAILED(hr)) Fail("real draw end");
    else ++used;
    return hr;
}
}  // namespace coverage
