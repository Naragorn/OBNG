#include "GrassCompact.h"
#include "GrassReplay.h"

#include <memory>
#include <new>

namespace obng::plugin::grass_compact {
bool enabled{};
namespace {
namespace gc = engine::render::grass_compact;
using grass_replay::Device;
using grass_replay::Ref;
using gt::Word;

struct Totals : grass_replay::Pixels {
    UInt64 draws{}, triangles{}, changed{}, removed{}, skipped{}, writes{}, issued{}, complete{}, errors{};
    UInt64 before{}, after{}, alpha{}, differentCoverage{}, checked{}, live{};
} counts;
std::unique_ptr<gc::Cache> cache;
UInt64 calls{}, hits{}, checks{};
LogFn logLine{};
bool compare{};

struct Batch {
    Device* d;
    const Draw& draw;
    const gt::Register* constants;
    const gt::Register* packed;
    gc::Change plan;
    Word kept;

    bool Original(Word triangles) const {
        return !triangles || SUCCEEDED(d->DrawIndexedPrimitive(D3DPT_TRIANGLELIST, 0, 0, draw.numVertices,
                                                               draw.startIndex, triangles));
    }

    bool Packed() const {
        if (!plan.shifted) return Original(kept);
        const Word first = 20 + plan.first;
        const auto upload = [&](const float* data) {
            return SUCCEEDED(d->SetVertexShaderConstantF(first, data, plan.shifted));
        };
        if (!upload(packed[plan.first])) return false;
        const bool ok = Original(kept);
        // Even if restoration fails after a successful draw, never resubmit.
        if (!upload(constants[first])) ++counts.errors;
        return ok;
    }

    bool Restored() const {
        if (!plan.shifted) return true;
        gt::Register readback[gt::kCapacity];
        const Word first = 20 + plan.first;
        return SUCCEEDED(d->GetVertexShaderConstantF(first, readback[0], plan.shifted)) &&
               !std::memcmp(readback, constants + first, plan.shifted * sizeof(gt::Register));
    }

    bool Pixels() const {
        Ref<IDirect3DSurface9> target;
        Ref<IDirect3DPixelShader9> shader;
        D3DSURFACE_DESC desc{};
        if (FAILED(d->GetRenderTarget(0, &target.p)) || !target.p || FAILED(target.p->GetDesc(&desc)) ||
            desc.Format != D3DFMT_A16B16G16R16F || desc.MultiSampleType != D3DMULTISAMPLE_NONE ||
            FAILED(d->GetPixelShader(&shader.p)) || !shader.p) return false;
        return grass_replay::Replay(d, target.p, shader.p, counts, [&](unsigned i) {
            return i ? Packed() : Original(draw.primitiveCount);
        });
    }
};

// Check mode alone measures both submissions with scene depth disabled.
// Four independent counts per pair: before/after, with and without alpha.
struct QuerySet {
    Ref<IDirect3DQuery9> query[4];
    Word removed{};
    bool Measure(const Batch& batch, Word i) {
        auto& q = query[i].p;
        if (!q && FAILED(batch.d->CreateQuery(D3DQUERYTYPE_OCCLUSION, &q))) return false;
        if (!q || FAILED(q->Issue(D3DISSUE_BEGIN))) return false;
        const bool drawn = i & 1 ? batch.Packed() : batch.Original(batch.draw.primitiveCount);
        return SUCCEEDED(q->Issue(D3DISSUE_END)) && drawn;
    }
};
constexpr Word capacity = 32;
QuerySet ring[capacity]{};
Word head{}, used{};

void Drain() {
    while (used && !counts.errors) {
        const auto& q = ring[head];
        DWORD n[4]{};
        for (Word i = 0; i < 4; ++i) {
            const auto hr = q.query[i].p->GetData(n+i, sizeof(DWORD), 0);
            if (hr == S_FALSE) return;
            if (hr != S_OK) { ++counts.errors; return; }
        }
        ++counts.complete;
        counts.checked += q.removed;
        counts.alpha += n[0];
        counts.before += n[2];
        counts.after += n[3];
        if (n[0] != n[1] || n[2] < n[3] || n[0] > n[2] || n[1] > n[3]) ++counts.differentCoverage;
        --used;
        head = (head + 1) % capacity;
    }
}

bool Coverage(const Batch& b) {
    auto* d = b.d;
    QuerySet& q = ring[(head + used) % capacity];
    DWORD color{}, z{}, write{}, stencil{};
    Ref<IDirect3DSurface9> second;
    const auto hr = d->GetRenderTarget(1, &second.p);
    if (used == capacity || second.p || (FAILED(hr) && hr != D3DERR_NOTFOUND) ||
        FAILED(d->GetRenderState(D3DRS_COLORWRITEENABLE, &color)) ||
        FAILED(d->GetRenderState(D3DRS_ZFUNC, &z)) ||
        FAILED(d->GetRenderState(D3DRS_ZWRITEENABLE, &write)) ||
        FAILED(d->GetRenderState(D3DRS_STENCILENABLE, &stencil)) || stencil) return false;
    bool ok = SUCCEEDED(d->SetRenderState(D3DRS_COLORWRITEENABLE, 0)) &&
              SUCCEEDED(d->SetRenderState(D3DRS_ZWRITEENABLE, FALSE)) &&
              SUCCEEDED(d->SetRenderState(D3DRS_ZFUNC, D3DCMP_ALWAYS)) &&
              q.Measure(b, 0) && q.Measure(b, 1) &&
              SUCCEEDED(d->SetRenderState(D3DRS_ALPHATESTENABLE, FALSE)) &&
              q.Measure(b, 2) && q.Measure(b, 3);
    if (ok) {
        q.removed = b.draw.primitiveCount - b.kept;
        ++counts.issued;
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
    const auto mode = GetPrivateProfileIntA("Route", "GrassCompact", 0, iniPath);
    if ((mode != 1 && mode != 2) || GetPrivateProfileIntA("Route", "GrassEarlyAlpha", 0, iniPath)) return;
    cache.reset(new (std::nothrow) gc::Cache);
    if (!cache) { log("GrassCompact: cache allocation failed, retaining GrassTrim"); return; }
    enabled = true;
    compare = mode == 1;
    logLine = log;
    log("GrassCompact: %s, repeated stock groups only", compare ? "compare" : "pack");
}

void Summary() {
    if (!enabled) return;
    if (compare) Drain();
    logLine("GrassCompactCache: lookups %llu hits %llu checked %llu", calls, hits, checks);
    const auto& t = counts;
    logLine("GrassCompact: draws %llu triangles %llu changed %llu removed %llu skipped %llu writes %llu live %llu "
            "issued %llu complete %llu checked %llu before %llu after %llu alpha %llu mismatch %llu "
            "pairs %llu native %llu pixels %llu different %llu painted %llu errors %llu",
            t.draws, t.triangles, t.changed, t.removed, t.skipped, t.writes, t.live,
            t.issued, t.complete, t.checked, t.before, t.after, t.alpha, t.differentCoverage,
            t.pairs, t.native, t.pixels, t.different, t.painted, t.errors);
}

const Decision* Prepare(Word triangles, gt::Shape mesh, const gt::Register* constants) {
    if (counts.errors || !cache) return nullptr;
    ++calls;
    bool reused;
    const auto* decision = cache->FindOrBuild(triangles, mesh, constants, reused);
    if (reused) {
        ++hits;
        if (compare) {
            Decision fresh;
            fresh.Calculate(triangles, mesh, constants);
            ++checks;
            if (!decision->Same(fresh)) { ++counts.errors; return nullptr; }
        }
    }
    return decision;
}

bool Submit(Device* d, const Draw& draw, gt::Shape shape, const gt::Register* constants,
            const Decision& decision) {
    if (!draw.primitiveCount || counts.errors) return false;
    ++counts.draws;
    counts.triangles += draw.primitiveCount;
    const auto& plan = decision.plan;
    const auto removed = plan.removed * shape.triangles;
    const Batch b{d, draw, constants, decision.packed, plan, draw.primitiveCount - removed};
    if (removed) {
        ++counts.changed;
        counts.removed += removed;
        counts.writes += plan.shifted;
        if (!b.kept) ++counts.skipped;
    }
    if (compare) {
        Drain();
        if (!counts.errors && counts.draws % 127 == 1 && (!Coverage(b) || !b.Restored())) ++counts.errors;
        if (!counts.errors && plan.shifted && counts.pairs < 96 && counts.changed % 2003 == 1 &&
            (!b.Pixels() || !b.Restored()))
            ++counts.errors;
        return false;
    }
    if (!removed) return false;
    if (!b.Packed()) { ++counts.errors; return false; }
    if (b.kept) ++counts.live;
    return true;
}
}  // namespace obng::plugin::grass_compact
